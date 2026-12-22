// HypnotistDSP.h — The Hypnotist modulation engine (Discover Your Tone)
// -----------------------------------------------------------------------------
// One portable, dependency-free C++17 header shared by:
//   * the pedal (Electrosmith Daisy Seed, 48 kHz)
//   * the VST/AU plugin (a JUCE wrapper calls the same classes)
//   * the RP2350 motion engine (MotionModel only)
// No allocation: every buffer lives inside the objects.
//
// Five effects, one at a time, all driven by one shared sweep (LFO):
//   CHORUS   short copy nudged in pitch, mixed with the dry note
//   VIBRATO  the same copy with no dry note: pitch wobble only
//   PHASER   four all-pass stages sweep two notches through the tone
//   FLANGER  very short copy fed back into itself: a sweeping comb
//   TREM     volume pulsing
//
// Controls: SPEED, DEPTH, LEVEL (0..1 knobs), MODE (5-way), footswitch tap
// (bypass) and hold (speed ramp). MotionModel turns the engine's telemetry
// into disc spin, glow and tip lights for the umbrella.
// -----------------------------------------------------------------------------
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace dyt {

constexpr float kTwoPi = 6.283185307179586f;

enum class Mode : int { Chorus = 0, Vibrato = 1, Phaser = 2, Flanger = 3, Trem = 4 };
constexpr int kNumModes = 5;

struct ModeSpec {
    const char* name;
    float minHz;   // SPEED fully counter-clockwise
    float maxHz;   // SPEED fully clockwise
    float fastHz;  // where the footswitch hold ramps to
};

inline const ModeSpec& modeSpec(Mode m) {
    static const ModeSpec specs[kNumModes] = {
        {"CHORUS", 0.10f, 5.0f, 5.0f},
        {"VIBRATO", 0.50f, 10.0f, 6.5f},
        {"PHASER", 0.05f, 6.0f, 4.0f},
        {"FLANGER", 0.05f, 5.0f, 3.0f},
        {"TREM", 1.00f, 12.0f, 9.0f},
    };
    return specs[static_cast<int>(m)];
}

// SPEED knob (0..1) to sweeps per second, log taper within the mode's range.
inline float speedToHz(Mode m, float knob) {
    const ModeSpec& s = modeSpec(m);
    knob = std::clamp(knob, 0.0f, 1.0f);
    return s.minHz * std::pow(s.maxHz / s.minHz, knob);
}

// LEVEL knob (0..1) to linear gain: -20 dB at 0, unity at noon, +6 dB at 1.
inline float levelToGain(float knob) {
    knob = std::clamp(knob, 0.0f, 1.0f);
    const float db = knob < 0.5f ? -20.0f + 40.0f * knob : 12.0f * (knob - 0.5f);
    return std::pow(10.0f, db / 20.0f);
}

// ---------------------------------------------------------------- helpers ----
struct Smooth {  // one-pole smoother
    float y = 0.0f, a = 0.0f;
    void setTime(float seconds, float sr) { a = std::exp(-1.0f / (seconds * sr)); }
    void reset(float v) { y = v; }
    float process(float x) { y = x + a * (y - x); return y; }
};

struct OnePoleLP {
    float y = 0.0f, a = 0.0f;
    void setCutoff(float hz, float sr) { a = std::exp(-kTwoPi * hz / sr); }
    void reset() { y = 0.0f; }
    float process(float x) { y = x + a * (y - x); return y; }
};

template <int N>
struct DelayLine {
    static_assert((N & (N - 1)) == 0, "size must be a power of two");
    float buf[N];
    int w = 0;
    void clear() { std::memset(buf, 0, sizeof(buf)); w = 0; }
    void write(float x) { buf[w] = x; w = (w + 1) & (N - 1); }
    // Value written `d` samples before the most recent write (d >= 2),
    // 4-point Hermite interpolation.
    float read(float d) const {
        const float p = static_cast<float>(w - 1) - d;
        const float fl = std::floor(p);
        const int i = static_cast<int>(fl);
        const float f = p - fl;
        const float xm1 = buf[(i - 1) & (N - 1)];
        const float x0 = buf[i & (N - 1)];
        const float x1 = buf[(i + 1) & (N - 1)];
        const float x2 = buf[(i + 2) & (N - 1)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
};

inline float softLimit(float x) {  // transparent below 0.8, never above 1.0
    const float ax = std::fabs(x);
    if (ax <= 0.8f) return x;
    const float y = 0.8f + 0.2f * std::tanh((ax - 0.8f) / 0.2f);
    return x < 0.0f ? -y : y;
}

// What the sound engine tells the motion engine, refreshed every sample.
struct Telemetry {
    float phase = 0.0f;      // sweep position, 0..1
    float rateHz = 1.0f;     // actual sweeps per second (after ramp)
    float depth = 0.5f;      // smoothed DEPTH, 0..1
    int mode = 0;            // current Mode
    float inputEnv = 0.0f;   // how hard you are playing (peak follower)
    float tremGain = 1.0f;   // TREM: current volume, 0..1 (1 in other modes)
    float tremFloor = 1.0f;  // TREM: lowest volume at this depth
    float bypass = 0.0f;     // 0 = effect on, 1 = bypassed
    float ramp = 0.0f;       // 0 = knob speed, 1 = fully ramped by the hold
};

// =========================================================== sound engine ====
class HypnotistDSP {
public:
    void init(float sampleRate) {
        sr_ = sampleRate;
        input_.clear();
        flanger_.clear();
        for (auto& s : ap_) s = AllPass{};
        phaserFb_ = 0.0f;
        flFb_ = 0.0f;
        flFbLP_.setCutoff(7000.0f, sr_);
        flFbLP_.reset();
        chorusLP_.setCutoff(7000.0f, sr_);
        chorusLP_.reset();
        logRate_.setTime(0.05f, sr_);
        depth_.setTime(0.03f, sr_);
        level_.setTime(0.03f, sr_);
        bypass_.setTime(0.008f, sr_);
        envAtt_ = std::exp(-1.0f / (0.010f * sr_));
        envRel_ = std::exp(-1.0f / (0.350f * sr_));
        rampUp_ = std::exp(-1.0f / (0.33f * sr_));    // about 1 s to 95 %
        rampDown_ = std::exp(-1.0f / (0.67f * sr_));  // about 2 s to 95 %
        xfadeLen_ = static_cast<int>(0.030f * sr_);   // 30 ms mode crossfade
        logRate_.reset(std::log(speedToHz(mode_, speedKnob_)));
        depth_.reset(depthKnob_);
        level_.reset(levelToGain(levelKnob_));
        bypass_.reset(bypassed_ ? 1.0f : 0.0f);
        phase_ = 0.0;
        ramp_ = 0.0f;
        env_ = 0.0f;
        xfade_ = 0;
        prevMode_ = mode_;
    }

    void setMode(Mode m) {
        if (m == mode_) return;
        prevMode_ = mode_;
        mode_ = m;
        resetModeState(m);
        xfade_ = xfadeLen_;
    }
    void setSpeed(float knob) { speedKnob_ = std::clamp(knob, 0.0f, 1.0f); }
    void setDepth(float knob) { depthKnob_ = std::clamp(knob, 0.0f, 1.0f); }
    void setLevel(float knob) { levelKnob_ = std::clamp(knob, 0.0f, 1.0f); }
    void setHold(bool held) { hold_ = held; }
    void setBypass(bool b) { bypassed_ = b; }

    Mode mode() const { return mode_; }
    const Telemetry& telemetry() const { return tel_; }

    float process(float in) {
        // --- controls --------------------------------------------------
        const float knobHz = speedToHz(mode_, speedKnob_);
        const float fastHz = std::max(modeSpec(mode_).fastHz, knobHz);
        const float rampTarget = hold_ ? 1.0f : 0.0f;
        const float ra = hold_ ? rampUp_ : rampDown_;
        ramp_ = rampTarget + ra * (ramp_ - rampTarget);
        const float targetLog = std::log(knobHz) + ramp_ * (std::log(fastHz) - std::log(knobHz));
        const float rate = std::exp(logRate_.process(targetLog));
        const float depth = depth_.process(depthKnob_);
        const float level = level_.process(levelToGain(levelKnob_));
        const float byp = bypass_.process(bypassed_ ? 1.0f : 0.0f);

        // --- shared sweep --------------------------------------------------
        phase_ += static_cast<double>(rate) / sr_;
        if (phase_ >= 1.0) phase_ -= 1.0;
        const float ph = static_cast<float>(phase_);
        const float s = std::sin(kTwoPi * ph);

        // --- playing level -------------------------------------------------
        const float ax = std::fabs(in);
        env_ = ax + (ax > env_ ? envAtt_ : envRel_) * (env_ - ax);

        // --- effect --------------------------------------------------------
        input_.write(in);  // shared by CHORUS and VIBRATO, always written
        float tremGain = 1.0f, tremFloor = 1.0f;
        float wet = runMode(mode_, in, s, ph, rate, depth, &tremGain, &tremFloor);
        if (xfade_ > 0) {
            const float t = static_cast<float>(xfade_) / static_cast<float>(xfadeLen_);
            float g2 = 1.0f, f2 = 1.0f;
            const float old = runMode(prevMode_, in, s, ph, rate, depth, &g2, &f2);
            wet = wet * (1.0f - t) + old * t;
            --xfade_;
        }
        float out = softLimit(wet * level);
        out = out * (1.0f - byp) + in * byp;

        // --- telemetry -----------------------------------------------------
        tel_.phase = ph;
        tel_.rateHz = rate;
        tel_.depth = depth;
        tel_.mode = static_cast<int>(mode_);
        tel_.inputEnv = env_;
        tel_.tremGain = tremGain;
        tel_.tremFloor = tremFloor;
        tel_.bypass = byp;
        tel_.ramp = ramp_;
        return out;
    }

    void processBlock(const float* in, float* out, int n) {
        for (int i = 0; i < n; ++i) out[i] = process(in[i]);
    }

    // Output gain per mode so each one sits at about bypass loudness with
    // LEVEL at noon. Set from measure.py (loudness check on the test phrase).
    float makeup[kNumModes] = {0.725f, 1.00f, 0.651f, 0.651f, 1.02f};

private:
    struct AllPass {  // first-order all-pass, y = a*x + x1 - a*y1
        float x1 = 0.0f, y1 = 0.0f;
        float process(float x, float a) {
            const float y = a * x + x1 - a * y1;
            x1 = x;
            y1 = y;
            return y;
        }
    };

    void resetModeState(Mode m) {
        switch (m) {
            case Mode::Phaser:
                for (auto& s : ap_) s = AllPass{};
                phaserFb_ = 0.0f;
                break;
            case Mode::Flanger:
                flanger_.clear();
                flFb_ = 0.0f;
                flFbLP_.reset();
                break;
            case Mode::Chorus:
                chorusLP_.reset();
                break;
            default:
                break;
        }
    }

    float runMode(Mode m, float in, float s, float ph, float rate, float depth,
                  float* tremGain, float* tremFloor) {
        const float ms = sr_ * 0.001f;
        switch (m) {
            case Mode::Chorus: {
                // Sweep width grows with DEPTH, but the pitch wobble is capped
                // (about 6 to 25 cents) so fast settings stay a chorus.
                const float widthSec = (0.3f + 3.2f * std::pow(depth, 1.2f)) * 0.001f;
                const float maxDev = 0.0035f + 0.011f * depth;
                const float capSec = maxDev / (kTwoPi * rate);
                const float D = std::min(widthSec, capSec);
                const float d = 12.0f * ms + D * sr_ * s;
                const float wetSig = chorusLP_.process(input_.read(d));
                return (in + wetSig) * makeup[0];
            }
            case Mode::Vibrato: {
                // Pitch wobble set directly in cents (about 7 to 51), so the
                // seasickness does not change with SPEED.
                const float dev = 0.004f + 0.026f * depth;
                const float D = std::clamp(dev / (kTwoPi * rate), 0.0002f, 0.006f);
                const float d = 7.0f * ms + D * sr_ * s;
                return input_.read(d) * makeup[1];
            }
            case Mode::Phaser: {
                const float octaves = 0.5f + 1.7f * depth;
                const float fc = 650.0f * std::exp2(octaves * s);
                const float t = std::tan(3.14159265f * std::min(fc, 0.45f * sr_) / sr_);
                const float a = (t - 1.0f) / (t + 1.0f);
                float x = in + 0.45f * phaserFb_;
                for (auto& st : ap_) x = st.process(x, a);
                phaserFb_ = x;
                return 0.5f * (in + x) * 2.0f * makeup[2];
            }
            case Mode::Flanger: {
                const float dmin = 0.35f;
                const float dmax = dmin + 0.6f + 6.4f * depth;
                const float u = 0.5f * (1.0f + s);
                const float dms = dmin * std::pow(dmax / dmin, u);
                const float wetSig = flanger_.read(dms * ms);
                flFb_ = flFbLP_.process(wetSig);
                // Safety limit only: set at 4x full scale so playing never
                // touches it; the 0.62 loop gain already keeps it stable.
                flanger_.write(4.0f * softLimit(0.25f * (in + 0.62f * flFb_)));
                return 0.5f * (in + wetSig) * 2.0f * makeup[3];
            }
            case Mode::Trem: {
                const float k = 1.6f;
                const float shape = std::tanh(k * s) / std::tanh(k);  // rounded
                const float dt = 0.97f * std::pow(depth, 0.9f);
                const float g = 1.0f - dt * 0.5f * (1.0f - shape);
                *tremGain = g;
                *tremFloor = 1.0f - dt;
                const float comp = 1.0f + 0.45f * dt;  // partial loudness makeup
                return in * g * comp * makeup[4];
            }
        }
        (void)ph;
        return in;
    }

    float sr_ = 48000.0f;
    Mode mode_ = Mode::Chorus, prevMode_ = Mode::Chorus;
    float speedKnob_ = 0.4f, depthKnob_ = 0.5f, levelKnob_ = 0.5f;
    bool hold_ = false, bypassed_ = false;

    double phase_ = 0.0;
    Smooth logRate_, depth_, level_, bypass_;
    float ramp_ = 0.0f, rampUp_ = 0.0f, rampDown_ = 0.0f;
    float env_ = 0.0f, envAtt_ = 0.0f, envRel_ = 0.0f;
    int xfade_ = 0, xfadeLen_ = 1;

    DelayLine<8192> input_;    // CHORUS / VIBRATO
    DelayLine<8192> flanger_;  // FLANGER feedback line
    OnePoleLP chorusLP_, flFbLP_;
    AllPass ap_[4];
    float phaserFb_ = 0.0f, flFb_ = 0.0f;

    Telemetry tel_;
};

// ============================================================ motion model ===
// Runs on the RP2350 (and in the plugin window and the listening page) at
// any frame rate. Turns telemetry into what the umbrella does.
class MotionModel {
public:
    // Outputs
    double angleTurns = 0.0;  // disc angle in turns, accumulating
    float omega = 0.0f;       // disc speed, turns per second
    float glow = 0.0f;        // rim-light brightness, 0..1
    float tipPos = 0.0f;      // 0..8: which tip is lit (fractional = crossfade)
    float tipLevel = 0.0f;    // tip brightness, 0..1
    bool jewel = false;       // on light

    static constexpr float kMaxTurnsPerSec = 3.0f;

    void update(const Telemetry& t, float dt) {
        const Mode m = static_cast<Mode>(t.mode);
        const bool off = t.bypass > 0.5f;
        jewel = !off;

        // ---- spin ------------------------------------------------------
        float target = 0.0f;
        float tau = 0.08f;  // motor follows quickly
        if (off) {
            target = 0.0f;
            tau = 0.30f;  // coasts to a stop
            rocking_ = false;
        } else if (m == Mode::Vibrato) {
            // Rock back and forth around where the disc was when VIBRATO began.
            if (!rocking_) { rockCentre_ = angleTurns; rocking_ = true; }
            const float A = (0.03f + 0.09f * t.depth) * std::min(1.0f, 2.0f / t.rateHz);
            const double pos = rockCentre_ + A * std::sin(kTwoPi * t.phase);
            const float vel = A * kTwoPi * t.rateHz * std::cos(kTwoPi * t.phase);
            target = vel + static_cast<float>(pos - angleTurns) * 12.0f;
            tau = 0.02f;
        } else {
            rocking_ = false;
            float surge = 0.0f;
            switch (m) {
                case Mode::Chorus: surge = 0.25f; break;   // calm drift
                case Mode::Phaser: surge = 0.60f; break;   // lazy surge
                case Mode::Flanger: surge = 0.85f; break;  // rush each sweep
                default: surge = 0.0f; break;              // TREM: steady
            }
            const float fade = std::clamp((kMaxTurnsPerSec - t.rateHz) / 0.5f, 0.0f, 1.0f);
            const float a = surge * t.depth * fade;
            const float base = std::min(t.rateHz, kMaxTurnsPerSec);
            target = base * (1.0f + a * std::cos(kTwoPi * t.phase));
            if (omega < 0.5f * base) tau = 0.25f;  // spin up gently from rest
        }
        omega += (target - omega) * (1.0f - std::exp(-dt / tau));
        if (off && std::fabs(omega) < 0.01f) omega = 0.0f;
        angleTurns += static_cast<double>(omega) * dt;

        // ---- glow --------------------------------------------------------
        float g = 0.0f;
        if (!off) {
            const float playing = std::sqrt(std::clamp(t.inputEnv / 0.25f, 0.0f, 1.0f));
            g = 0.45f + 0.40f * playing;  // soft idle glow, brighter on strums
            if (m == Mode::Trem && t.rateHz <= kMaxTurnsPerSec && t.tremFloor < 0.999f) {
                const float norm = (t.tremGain - t.tremFloor) / (1.0f - t.tremFloor);
                g *= 1.0f - 0.50f * t.depth * (1.0f - norm);  // breathe, narrow band
            }
        }
        // Eased: rises over ~0.15 s, falls over ~0.4 s, no snaps (DYT motion
        // rules and the no-strobe rule). Pedal off: fades out over ~0.5 s.
        const float gt = off ? 0.12f : (g > glow ? 0.15f : 0.40f);
        glow += (g - glow) * (1.0f - std::exp(-dt / gt));

        // ---- tips ----------------------------------------------------------
        tipPos = 8.0f * t.phase;
        tipLevel += ((off ? 0.0f : 1.0f) - tipLevel) * (1.0f - std::exp(-dt / 0.15f));
    }

private:
    bool rocking_ = false;
    double rockCentre_ = 0.0;
};

}  // namespace dyt
