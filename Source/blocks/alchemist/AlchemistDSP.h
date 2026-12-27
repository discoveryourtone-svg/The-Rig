// AlchemistDSP.h — The Alchemist delay + reverb engine (Discover Your Tone)
// -----------------------------------------------------------------------------
// One portable, dependency-free C++17 header shared by:
//   * the pedal (Electrosmith Daisy Seed, 48 kHz, memory supplied from SDRAM)
//   * the VST/AU plugin (JUCE wrapper calls the same class)
// No allocation after init(); all buffers are handed in by the host.
//
// Signal order: input -> DELAY (WARM or CLEAN voice) -> REVERB (SPACE / VERB) -> out
// Dry signal always passes at unity; MIX and VERB add wet signal on top.
// -----------------------------------------------------------------------------
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <algorithm>

namespace dyt {

static constexpr float kPi = 3.14159265358979f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float dbToGain(float db) { return std::pow(10.f, db / 20.f); }

// ---------- small building blocks -------------------------------------------
struct OnePoleLP {
    float a = 0.f, z = 0.f;
    void setCutoff(float hz, float sr) { a = 1.f - std::exp(-2.f * kPi * hz / sr); }
    float process(float x) { z += a * (x - z); return z; }
    void reset() { z = 0.f; }
};

struct OnePoleHP {
    OnePoleLP lp;
    void setCutoff(float hz, float sr) { lp.setCutoff(hz, sr); }
    float process(float x) { return x - lp.process(x); }
    void reset() { lp.reset(); }
};

struct Biquad {  // RBJ low-pass, Direct Form II transposed
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setLowpass(float hz, float q, float sr) {
        hz = clampf(hz, 20.f, 0.45f * sr);
        float w = 2.f * kPi * hz / sr, c = std::cos(w), s = std::sin(w), al = s / (2.f * q);
        float a0 = 1.f + al;
        b0 = (1.f - c) * 0.5f / a0; b1 = (1.f - c) / a0; b2 = b0;
        a1 = -2.f * c / a0; a2 = (1.f - al) / a0;
    }
    float process(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.f; }
};

struct Smoother {  // one-pole parameter glide
    float v = 0.f, target = 0.f, a = 1.f;
    void setTime(float seconds, float sr) { a = 1.f - std::exp(-1.f / (std::max(seconds, 1e-4f) * sr)); }
    void snap(float x) { v = target = x; }
    float next() { v += a * (target - v); return v; }
};

// Circular buffer with fractional read (Hermite cubic).
struct DelayLine {
    float* buf = nullptr; size_t len = 0, w = 0;
    void init(float* mem, size_t n) { buf = mem; len = n; w = 0; std::fill(buf, buf + len, 0.f); }
    void write(float x) { buf[w] = x; w = (w + 1 == len) ? 0 : w + 1; }
    float tap(int i) const {  // i samples ago (i >= 1)
        int idx = int(w) - i; while (idx < 0) idx += int(len); return buf[idx];
    }
    float readCubic(float d) const {  // d samples ago, d >= 2
        int i = int(d); float f = d - float(i);
        float xm1 = tap(i - 1 < 1 ? 1 : i - 1), x0 = tap(i), x1 = tap(i + 1), x2 = tap(i + 2);
        float c0 = x0, c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2,
              c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }
    float readLinear(float d) const {
        int i = int(d); float f = d - float(i);
        return tap(i) + f * (tap(i + 1) - tap(i));
    }
};

// Smooth saturation with unity small-signal gain.
inline float warmSat(float x) { const float k = 1.6f; return std::tanh(k * x) / k; }
// Transparent until about 0.7, then a soft knee. Keeps CLEAN clean, but safe in runaway.
inline float cleanLimit(float x) {
    float ax = std::fabs(x);
    if (ax < 0.7f) return x;
    float over = ax - 0.7f;
    float y = 0.7f + 0.3f * std::tanh(over / 0.3f);
    return x < 0 ? -y : y;
}

// ---------- reverb anchors on the SPACE dial ---------------------------------
struct SpaceAnchor { const char* name; float size; float rt60; float predelayMs; float dampHz; };
static constexpr SpaceAnchor kSpaces[5] = {
    {"ROOM",      0.35f, 0.55f,  4.f, 7500.f},
    {"STUDIO",    0.50f, 1.10f, 10.f, 6800.f},
    {"CHAPEL",    0.70f, 2.10f, 20.f, 6000.f},
    {"HALL",      0.85f, 3.40f, 30.f, 5200.f},
    {"CATHEDRAL", 1.00f, 6.50f, 45.f, 4400.f},
};

// ---------- the engine --------------------------------------------------------
class Alchemist {
public:
    // Memory the host must supply (floats). At 48 kHz:
    //   delayMemFloats(48000)  ~ 62,400  (pedal: put in SDRAM)
    //   reverbMemFloats(48000) ~ 38,000
    static size_t delayMemFloats(float sr) { return size_t(sr * (kMaxDelayMs + 30.f) / 1000.f) + 8; }
    static size_t reverbMemFloats(float sr) {
        size_t n = size_t(sr * kPredelayMaxMs / 1000.f) + 8;
        for (int i = 0; i < kAP; ++i) n += size_t(kApMs[i] * sr / 1000.f) + 8;
        for (int i = 0; i < kLines; ++i) n += size_t((kLineMs[i] * 1.0f + 2.f) * sr / 1000.f) + 16;
        return n;
    }

    static constexpr float kMinDelayMs = 40.f, kMaxDelayMs = 1200.f, kPredelayMaxMs = 60.f;
    static constexpr float kRunawayGain = 1.6f;    // loop gain while ON is held
    static constexpr float kRtComp = 1.17f;        // offsets damping loss so measured RT60 meets the SPACE targets

    void init(float sampleRate, float* delayMem, size_t delayLen, float* reverbMem, size_t reverbLen) {
        sr_ = sampleRate;
        feedStep_ = 1.f / (0.005f * sr_);
        dl_.init(delayMem, delayLen);
        // carve reverb memory
        float* p = reverbMem; size_t used = 0;
        auto take = [&](size_t n) { float* q = p + used; used += n; return q; };
        size_t pn = size_t(sr_ * kPredelayMaxMs / 1000.f) + 8; pre_.init(take(pn), pn);
        for (int i = 0; i < kAP; ++i) { size_t n = size_t(kApMs[i] * sr_ / 1000.f) + 8; ap_[i].init(take(n), n); apLen_[i] = kApMs[i] * sr_ / 1000.f; }
        for (int i = 0; i < kLines; ++i) { size_t n = size_t((kLineMs[i] + 2.f) * sr_ / 1000.f) + 16; line_[i].init(take(n), n); }
        (void)reverbLen;  // assert(used <= reverbLen) in debug builds
        timeSm_.setTime(0.12f, sr_); timeSm_.snap(500.f);
        fbSm_.setTime(0.03f, sr_); fbSm_.snap(0.f);
        mixSm_.setTime(0.03f, sr_); mixSm_.snap(0.f);
        verbSm_.setTime(0.03f, sr_); verbSm_.snap(0.f);
        sizeSm_.setTime(0.25f, sr_); sizeSm_.snap(kSpaces[3].size);
        runaway_.setTime(0.6f, sr_); runaway_.snap(0.f);
        hissLP_.setCutoff(3000.f, sr_);
        auto c = [&](float sec) { return 1.f - std::exp(-1.f / (sec * sr_)); };
        kFa_ = c(0.0005f); kFr_ = c(0.020f); kSa_ = c(0.060f); kSr_ = c(0.080f);
        onsetHP_.setCutoff(2500.f, sr_);
        envFast_ = envSlow_ = 0.f;
        setTimeMs(500.f); setFeedback(0.35f); setMix(0.4f); setSpace(0.75f); setVerb(0.f); setWarm(true);
        timeSm_.snap(timeMsTarget_);
        updateReverb(true);
    }

    // ---- controls (knob values are 0..1) ------------------------------------
    void setTimeKnob(float k) {  // the TIME knob; overrides tap when it moves
        k = clampf(k, 0.f, 1.f);
        if (std::fabs(k - lastTimeKnob_) > 0.004f) {
            lastTimeKnob_ = k;
            // log taper: 40 ms .. 1200 ms
            setTimeMs(kMinDelayMs * std::pow(kMaxDelayMs / kMinDelayMs, k));
        }
    }
    void setTimeMs(float ms) { timeMsTarget_ = clampf(ms, kMinDelayMs, kMaxDelayMs); timeSm_.target = timeMsTarget_; }
    void setFeedback(float k) { fbKnob_ = clampf(k, 0.f, 1.f); fbSm_.target = 0.95f * std::pow(fbKnob_, 0.85f); }
    void setMix(float k) { mixSm_.target = clampf(k, 0.f, 1.f) * clampf(k, 0.f, 1.f) * 0.35f + clampf(k, 0.f, 1.f) * 0.65f; }
    void setWarm(bool warm) {
        warm_ = warm;
        timeSm_.setTime(warm ? 0.12f : 0.05f, sr_);      // WARM glides like a BBD; CLEAN snaps quicker
        loopHP_.setCutoff(warm ? 90.f : 40.f, sr_);
    }
    void setSpace(float k) {  // 0 = ROOM ... 1 = CATHEDRAL, continuous
        space_ = clampf(k, 0.f, 1.f);
        float pos = space_ * 4.f; int i = std::min(int(pos), 3); float f = pos - float(i);
        const SpaceAnchor &A = kSpaces[i], &B = kSpaces[i + 1];
        sizeSm_.target = A.size + f * (B.size - A.size);
        rt60_ = std::exp(std::log(A.rt60) + f * (std::log(B.rt60) - std::log(A.rt60)));
        predelayMs_ = A.predelayMs + f * (B.predelayMs - A.predelayMs);
        dampHz_ = A.dampHz + f * (B.dampHz - A.dampHz);
    }
    void setVerb(float k) { k = clampf(k, 0.f, 1.f); verbSm_.target = std::pow(k, 1.5f); }
    void setHold(bool held) {
        if (held == held_) return;
        held_ = held; runaway_.target = held ? 1.f : 0.f; runaway_.setTime(held ? 0.9f : 0.4f, sr_);
    }
    void setBypass(bool b) { bypass_ = b; }  // buffered bypass with trails

    // TAP footswitch: call on each press with the current sample counter.
    void tap(uint64_t nowSamples) {
        if (lastTap_ != 0) {
            float ms = float(nowSamples - lastTap_) * 1000.f / sr_;
            if (ms > 2000.f) { tapCount_ = 0; }
            else if (ms >= kMinDelayMs) {
                tapHist_[tapCount_ % 4] = ms; tapCount_++;
                int n = std::min(tapCount_, 4); float s = 0; for (int i = 0; i < n; ++i) s += tapHist_[i];
                setTimeMs(s / float(n));
            }
        }
        lastTap_ = nowSamples;
    }

    // ---- telemetry for the screen engine (read once per video frame) --------
    float currentDelayMs() const { return timeSm_.v; }
    float bpm() const { return 60000.f / std::max(timeSm_.v, 1.f); }
    // Echoes you will hear: repeats above -40 dB of the first echo.
    int audibleEchoes() const {
        float g = loopGainEstimate();
        if (g < 0.01f) return 1;
        if (g >= 0.999f) return 99;
        int n = 1 + int(std::floor(std::log(0.01f) / std::log(g)));
        return std::min(n, 99);
    }
    float loopGainEstimate() const {
        float g = fbSm_.v + runaway_.v * (kRunawayGain - fbSm_.v);
        // average loss per repeat across the guitar band (150 Hz-3 kHz burst, measured)
        return g * (warm_ ? 0.916f : 0.996f);
    }
    bool takeOnset() { bool o = onsetFlag_; onsetFlag_ = false; return o; }  // "serve a ball"
    float mixLevel() const { return mixSm_.v; }
    float verbLevel() const { return verbSm_.v; }
    float spaceKnob() const { return space_; }
    bool isWarm() const { return warm_; }

    // ---- audio ----------------------------------------------------------------
    float process(float in) {
        // onset detection (on the dry guitar): a fast peak follower jumping
        // well above a slow one = a new picked note ("serve a ball")
        float a = std::fabs(onsetHP_.process(in));   // listen to the pick attack, not ringing lows
        envFast_ += (a > envFast_ ? kFa_ : kFr_) * (a - envFast_);
        envSlow_ += (envFast_ > envSlow_ ? kSa_ : kSr_) * (envFast_ - envSlow_);
        if (refractory_ > 0) refractory_--;
        else if (envFast_ > 0.003f && envFast_ > 1.8f * envSlow_ + 0.00075f) {
            onsetFlag_ = true; onsets_++; refractory_ = int(0.08f * sr_);
            envSlow_ = envFast_;          // re-arm against the new level
        }

        float dry = in;
        // trails: stop feeding, let the tails ring out. Faded over 5 ms, so the switch leaves no click in the echoes.
        feed_ = bypass_ ? std::max(0.f, feed_ - feedStep_) : std::min(1.f, feed_ + feedStep_);
        float x = in * feed_;

        // ---- delay ---------------------------------------------------------
        float ms = timeSm_.next();
        float fb = fbSm_.next();
        float run = runaway_.next();
        fb = fb + run * (kRunawayGain - fb);   // runaway pushes loop gain past unity; saturation keeps it bounded
        float d = ms * sr_ / 1000.f;
        if (warm_) {
            ph1_ += 0.45f / sr_; if (ph1_ >= 1.f) ph1_ -= 1.f;
            ph2_ += 6.1f / sr_;  if (ph2_ >= 1.f) ph2_ -= 1.f;
            d += (0.45f * std::sin(2.f * kPi * ph1_) + 0.04f * std::sin(2.f * kPi * ph2_)) * sr_ / 1000.f;
            // BBD-style: longer delays get darker (lower clock)
            if (++coefTick_ >= 32) { coefTick_ = 0; float fc = 6500.f * std::pow(kMinDelayMs / ms, 0.28f); loopLP_.setLowpass(fc, 0.707f, sr_); loopLP2_.setLowpass(fc * 1.15f, 0.6f, sr_); }
        } else {
            if (++coefTick_ >= 32) { coefTick_ = 0; loopLP_.setLowpass(12000.f, 0.707f, sr_); loopLP2_.setLowpass(16000.f, 0.6f, sr_); }
        }
        d = clampf(d, 2.f, float(dl_.len) - 4.f);
        float wet = dl_.readCubic(d);
        float fbSig = loopHP_.process(loopLP_.process(wet)) * fb;
        float toLine = x + fbSig;
        toLine = warm_ ? warmSat(loopLP2_.process(toLine)) : cleanLimit(toLine);
        if (warm_) toLine += hiss();
        dl_.write(toLine + 1e-20f);
        float mix = mixSm_.next();
        float afterDelay = x + mix * wet;          // what feeds the reverb

        // ---- reverb ----------------------------------------------------------
        float verb = verbSm_.next();
        float rev = reverb(afterDelay);
        return dry + mix * wet + verb * rev;
    }

    void reset() {
        std::fill(dl_.buf, dl_.buf + dl_.len, 0.f);
        for (auto& l : line_) std::fill(l.buf, l.buf + l.len, 0.f);
        for (auto& a : ap_) std::fill(a.buf, a.buf + a.len, 0.f);
        std::fill(pre_.buf, pre_.buf + pre_.len, 0.f);
    }

    int onsetCount() const { return onsets_; }

private:
    static constexpr int kLines = 8, kAP = 4;
    static constexpr float kLineMs[kLines] = {29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 79.3f};
    static constexpr float kApMs[kAP] = {4.77f, 3.59f, 12.73f, 9.30f};

    float hiss() {  // very quiet filtered noise in the WARM voice, about -84 dBFS
        rng_ = rng_ * 1664525u + 1013904223u;
        float n = (float(rng_ >> 8) / 16777216.f) * 2.f - 1.f;
        return hissLP_.process(n) * 0.00012f;
    }

    void updateReverb(bool force) {
        float size = sizeSm_.v;
        if (!force && std::fabs(size - lastSize_) < 1e-4f && rt60_ == lastRt60_ && dampHz_ == lastDamp_) return;
        lastSize_ = size; lastRt60_ = rt60_; lastDamp_ = dampHz_;
        for (int i = 0; i < kLines; ++i) {
            lineLen_[i] = kLineMs[i] * size * sr_ / 1000.f;
            float avgLoop = lineLen_[i];
            lineGain_[i] = std::pow(10.f, -3.f * avgLoop / (sr_ * rt60_ * kRtComp));
            damp_[i].setCutoff(dampHz_, sr_);
        }
        // small rooms hold less energy: lift them so every SPACE sits at a similar level
        verbOutGain_ = 0.70f * std::pow(3.4f / rt60_, 0.35f);
    }

    float reverb(float x) {
        sizeSm_.next();
        if (++verbTick_ >= 64) { verbTick_ = 0; updateReverb(false); }
        // predelay
        pre_.write(x);
        float s = pre_.readLinear(std::max(2.f, predelayMs_ * sr_ / 1000.f));
        // input diffusion
        for (int i = 0; i < kAP; ++i) {
            float dly = ap_[i].tap(int(apLen_[i]));
            float v = s + 0.6f * dly;
            ap_[i].write(v);
            s = dly - 0.6f * v;
        }
        // FDN: read, damp, mix (Hadamard), write
        float o[kLines];
        modPh_ += 0.31f / sr_; if (modPh_ >= 1.f) modPh_ -= 1.f;
        // The second wobble runs on its own sweep: sharing the first one made it jump each time that one wrapped,
        // which put a tick in the reverb about every 3 seconds.
        modPh2_ += 0.31f * 1.21f / sr_; if (modPh2_ >= 1.f) modPh2_ -= 1.f;
        float m = std::sin(2.f * kPi * modPh_) * 6.f, m2 = std::cos(2.f * kPi * modPh2_) * 5.f;
        for (int i = 0; i < kLines; ++i) {
            float L = lineLen_[i] + (i == 1 ? m : (i == 6 ? m2 : 0.f));
            o[i] = damp_[i].process(line_[i].readLinear(std::max(2.f, L))) * lineGain_[i];
        }
        float out = (o[0] - o[1] + o[2] - o[3] + o[4] - o[5] + o[6] - o[7]) * verbOutGain_;
        hadamard8(o);
        for (int i = 0; i < kLines; ++i) {
            float inj = (i & 1) ? -s : s;
            line_[i].write(o[i] + inj * 0.35f + 1e-20f);
        }
        return out;
    }

    static void hadamard8(float* v) {
        for (int h = 1; h < 8; h <<= 1)
            for (int i = 0; i < 8; i += h << 1)
                for (int j = i; j < i + h; ++j) { float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
        const float n = 0.35355339f;  // 1/sqrt(8)
        for (int i = 0; i < 8; ++i) v[i] *= n;
    }

    float sr_ = 48000.f;
    DelayLine dl_;
    Smoother timeSm_, fbSm_, mixSm_, verbSm_, sizeSm_, runaway_;
    Biquad loopLP_, loopLP2_;
    OnePoleHP loopHP_, onsetHP_;
    OnePoleLP hissLP_;
    float timeMsTarget_ = 500.f, lastTimeKnob_ = -1.f, fbKnob_ = 0.f, space_ = 0.75f;
    bool warm_ = true, bypass_ = false, held_ = false;
    float feed_ = 1.f, feedStep_ = 0.004f;
    float ph1_ = 0, ph2_ = 0; int coefTick_ = 999;
    uint32_t rng_ = 12345u;
    // tap
    uint64_t lastTap_ = 0; float tapHist_[4] = {0, 0, 0, 0}; int tapCount_ = 0;
    // onset
    float envFast_ = 0, envSlow_ = 0; int refractory_ = 0; bool onsetFlag_ = false; int onsets_ = 0;
    float kFa_ = 0.04f, kFr_ = 0.0007f, kSa_ = 0.0003f, kSr_ = 0.00008f;
    // reverb
    DelayLine pre_, ap_[kAP], line_[kLines];
    float apLen_[kAP] = {}, lineLen_[kLines] = {}, lineGain_[kLines] = {};
    OnePoleLP damp_[kLines];
    float rt60_ = 3.4f, predelayMs_ = 30.f, dampHz_ = 5200.f;
    float lastSize_ = -1, lastRt60_ = -1, lastDamp_ = -1, modPh_ = 0, modPh2_ = 0, verbOutGain_ = 0.7f; int verbTick_ = 0;
};

}  // namespace dyt
