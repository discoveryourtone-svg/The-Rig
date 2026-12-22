// SculptorDSP.h — The Sculptor multi-band compressor engine (Discover Your Tone)
//
// One file, shared word for word by the pedal firmware (Daisy Seed) and the plugin.
// Plain C++17, no dependencies. Mono in, mono out. Everything runs in float.
//
// Signal flow (rev A sound design, step 2):
//   input ─► Linkwitz-Riley 4th-order split at 250 Hz and 2.5 kHz ─► LOW | MID | HIGH
//   each band: peak detector ─► soft-knee gain computer ─► attack/release smoothing
//              ─► auto-gain (with the noise guard) ─► band level (the LOW/MID/HIGH knobs)
//   wet = sum of the three bands   dry = the same bands summed untouched (so BLEND never combs)
//   out = (dry·(1−BLEND) + wet·BLEND) · LEVEL, crossfaded with the input by ENGAGE,
//         then BOOST (+6 dB) and a soft ceiling just under full scale.
//
// Controls are knob positions, 0..1:
//   SQUEEZE  threshold −10 → −46 dBFS, mid-band ratio 1.5:1 → 8:1, knee 12 → 6 dB
//            (calibrated for guitar, which peaks around −10 dBFS on a DI or the pedal's codec)
//            (low band gets 60 % of the extra ratio, high band 40 %)
//   ATTACK   0.5 → 50 ms (log). Low band ×2, high band ×0.5
//   release  automatic: low 200 ms, mid 120 ms, high 60 ms, up to 1.5× slower under heavy squeeze
//   auto-gain gives back 3/4 of the squeeze a -18 dBFS note gets; the noise guard holds it off below about -60 dBFS
//   BLEND    0..100 % squeezed
//   LEVEL    −12 → +12 dB, unity at noon
//   LOW/MID/HIGH  −12 → +12 dB per band, flat at noon
//
// Knob-derived values update on a fixed 16-sample tick (smoothed over ~10 ms), so the output
// does not depend on how the host splits audio into blocks.
#pragma once
#include <cmath>
#include <cstdint>

namespace dyt
{
static constexpr float kPi = 3.14159265358979f;

struct SculptorTelemetry
{
    float grDb[3]    { 0, 0, 0 };   // gain reduction now, per band (positive dB)
    float levelDb[3] { -120, -120, -120 }; // detector level per band (dBFS)
    float engaged = 1.0f;           // 0..1 crossfade position of ENGAGE
    float boost = 0.0f;             // 0..1 crossfade position of BOOST
};

class SculptorDSP
{
public:
    static constexpr int kScope = 2048;   // samples kept for the screen's before/after wave
    static constexpr int kTick = 16;      // control-rate tick, in samples

    void init (float sampleRate)
    {
        sr = sampleRate;
        setupFilters();
        for (int b = 0; b < 3; ++b) { det[b] = 0.0f; gr[b] = 0.0f; ng[b] = 1.0f; }
        aDet = std::exp (-1.0f / (0.0003f * sr));
        rDet = std::exp (-1.0f / (0.030f * sr));
        aNg  = std::exp (-1.0f / (0.050f * sr));
        aSw  = std::exp (-1.0f / (0.010f * sr));
        aKnob = std::exp (-1.0f / (0.010f * sr / (float) kTick));
        sm = target;                      // start at the knob positions, no glide
        engG = target.engage ? 1.0f : 0.0f;
        boostG = target.boost ? kBoostGain : 1.0f;
        tick = 0;
        computeControls();
        for (int i = 0; i < kScope; ++i) scopeIn[i] = scopeOut[i] = 0.0f;
        scopePos = 0;
    }

    // ── Controls (knob positions 0..1) ──────────────────────────────────────
    void setSqueeze (float v) { target.squeeze = clamp01 (v); }
    void setAttack  (float v) { target.attack  = clamp01 (v); }
    void setBlend   (float v) { target.blend   = clamp01 (v); }
    void setLevel   (float v) { target.level   = clamp01 (v); }
    void setLow     (float v) { target.low     = clamp01 (v); }
    void setMid     (float v) { target.mid     = clamp01 (v); }
    void setHigh    (float v) { target.high    = clamp01 (v); }
    void setEngage  (bool on) { target.engage = on; }
    void setBoost   (bool on) { target.boost = on; }

    float process (float x)
    {
        if (tick == 0) computeControls();
        if (++tick == kTick) tick = 0;

        // Three bands. The low band also passes the 2.5 kHz LR4 all-pass so the sum stays flat.
        float lo = two (lp1, x);
        const float rest = two (hp1, x);
        const float mid = two (lp2, rest);
        const float hi = two (hp2, rest);
        lo = two (apL, lo) + two (apH, lo);
        const float band[3] = { lo, mid, hi };

        float wet = 0.0f, dry = 0.0f;
        for (int b = 0; b < 3; ++b)
        {
            const float s = band[b], a = std::fabs (s);
            det[b] = a > det[b] ? a + (det[b] - a) * aDet : a + (det[b] - a) * rDet;
            const float L = 20.0f * std::log10 (det[b] + 1.0e-9f);
            const float g = staticGain (b, L);         // dB, ≤ 0
            gr[b] = g < gr[b] ? g + (gr[b] - g) * atkC[b] : g + (gr[b] - g) * relC[b];

            // Auto-gain gives back 3/4 of the squeeze a note at -18 dBFS would get (the usual guitar level),
            // so SQUEEZE changes the feel more than the loudness. The noise guard stops it lifting hiss.
            float want = (L + 70.0f) / 15.0f;
            want = want < 0.0f ? 0.0f : (want > 1.0f ? 1.0f : want);
            ng[b] = want + (ng[b] - want) * aNg;
            wet += s * db2lin (gr[b] + makeup[b] * ng[b] + bandDb[b]);
            dry += s;
            levelDbNow[b] = L;
        }

        const float engT = target.engage ? 1.0f : 0.0f, bstT = target.boost ? kBoostGain : 1.0f;
        engG = engT + (engG - engT) * aSw;
        boostG = bstT + (boostG - bstT) * aSw;
        const float fx = (dry * (1.0f - sm.blend) + wet * sm.blend) * levelGain;
        float y = (fx * engG + x * (1.0f - engG)) * boostG;

        // Soft ceiling just under full scale. Fully off (no ENGAGE, no BOOST) is a straight wire,
        // as on the pedal, where the relay takes the circuit out.
        const float k = 0.89f, ay = std::fabs (y);
        if (ay > k && (engG > 0.0f || boostG > 1.0f))
            y = (y < 0.0f ? -1.0f : 1.0f) * (k + (1.0f - k) * std::tanh ((ay - k) / (1.0f - k)));

        scopeIn[scopePos] = x; scopeOut[scopePos] = y;
        scopePos = (scopePos + 1) & (kScope - 1);
        return y;
    }

    void processBlock (const float* in, float* out, int n)
    {
        for (int i = 0; i < n; ++i) out[i] = process (in[i]);
    }

    SculptorTelemetry telemetry() const
    {
        SculptorTelemetry t;
        for (int b = 0; b < 3; ++b) { t.grDb[b] = -gr[b]; t.levelDb[b] = levelDbNow[b]; }
        t.engaged = engG;
        t.boost = (boostG - 1.0f) / (kBoostGain - 1.0f);
        return t;
    }

    // The screen's view: the last kScope samples in and out (oldest first from scopeWrite()).
    const float* scopeInput()  const { return scopeIn; }
    const float* scopeOutput() const { return scopeOut; }
    int scopeWrite() const { return scopePos; }

    // ── Shared maps (used by the UI and the readout) ────────────────────────
    static float attackMs (float knob)   { return 0.5f * std::pow (100.0f, knob); }
    static float bandDbFor (float knob)  { return (knob - 0.5f) * 24.0f; }
    static float levelDbFor (float knob) { return (knob - 0.5f) * 24.0f; }
    static float thresholdDb (float sq)  { return -10.0f - 36.0f * sq; }
    static float midRatio (float sq)     { return 1.5f + 6.5f * sq; }
    static constexpr float kBoostGain = 1.995262f;   // +6 dB
    static constexpr float kLowSplitHz = 250.0f, kHighSplitHz = 2500.0f;
    static constexpr float kMakeupRefDb = -18.0f, kMakeupShare = 0.75f;

private:
    struct Knobs { float squeeze = 0.6f, attack = 0.4f, blend = 0.8f, level = 0.5f, low = 0.5f, mid = 0.5f, high = 0.5f;
                   bool engage = true, boost = false; };
    struct Biquad { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; };

    static float clamp01 (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
    static float db2lin (float db) { return std::pow (10.0f, db * 0.05f); }

    static float run (Biquad& q, float x)
    {
        const float y = q.b0 * x + q.z1;
        q.z1 = q.b1 * x - q.a1 * y + q.z2;
        q.z2 = q.b2 * x - q.a2 * y;
        return y;
    }
    static float two (Biquad* p, float x) { return run (p[1], run (p[0], x)); }

    Biquad design (bool lowpass, float f) const
    {
        const float w = 2.0f * kPi * f / sr, c = std::cos (w), s = std::sin (w), a = s / (2.0f * 0.70710678f);
        const float a0 = 1.0f + a;
        Biquad q;
        if (lowpass) { q.b0 = (1.0f - c) * 0.5f; q.b1 = 1.0f - c; q.b2 = (1.0f - c) * 0.5f; }
        else         { q.b0 = (1.0f + c) * 0.5f; q.b1 = -(1.0f + c); q.b2 = (1.0f + c) * 0.5f; }
        q.b0 /= a0; q.b1 /= a0; q.b2 /= a0; q.a1 = -2.0f * c / a0; q.a2 = (1.0f - a) / a0;
        return q;
    }

    void setupFilters()
    {
        for (int i = 0; i < 2; ++i)
        {
            lp1[i] = design (true, kLowSplitHz);   hp1[i] = design (false, kLowSplitHz);
            lp2[i] = design (true, kHighSplitHz);  hp2[i] = design (false, kHighSplitHz);
            apL[i] = design (true, kHighSplitHz);  apH[i] = design (false, kHighSplitHz);
        }
    }

    // The static curve: gain change (dB, ≤ 0) for a band whose detector reads L dBFS.
    float staticGain (int b, float L) const
    {
        const float over = L - T;
        if (2.0f * over < -W)                 return 0.0f;
        if (2.0f * std::fabs (over) <= W)     return slope[b] * (over + 0.5f * W) * (over + 0.5f * W) / (2.0f * W);
        return slope[b] * over;
    }

    void computeControls()
    {
        auto glide = [this] (float& v, float t) { v = t + (v - t) * aKnob; };
        glide (sm.squeeze, target.squeeze); glide (sm.attack, target.attack); glide (sm.blend, target.blend);
        glide (sm.level, target.level); glide (sm.low, target.low); glide (sm.mid, target.mid); glide (sm.high, target.high);

        T = thresholdDb (sm.squeeze);
        W = 12.0f - 6.0f * sm.squeeze;
        const float rm = midRatio (sm.squeeze);
        const float R[3] = { 1.0f + (rm - 1.0f) * 0.6f, rm, 1.0f + (rm - 1.0f) * 0.4f };
        const float atk = attackMs (sm.attack) * 0.001f;
        const float atkScale[3] = { 2.0f, 1.0f, 0.5f }, relBase[3] = { 0.200f, 0.120f, 0.060f };
        const float knobs[3] = { sm.low, sm.mid, sm.high };
        for (int b = 0; b < 3; ++b)
        {
            slope[b] = 1.0f / R[b] - 1.0f;
            makeup[b] = -kMakeupShare * staticGain (b, kMakeupRefDb);
            atkC[b] = std::exp (-1.0f / (atk * atkScale[b] * sr));
            float heavy = -gr[b] / 12.0f; heavy = heavy > 1.0f ? 1.0f : heavy;
            relC[b] = std::exp (-1.0f / (relBase[b] * (1.0f + 0.5f * heavy) * sr));
            bandDb[b] = bandDbFor (knobs[b]);
        }
        levelGain = db2lin (levelDbFor (sm.level));
    }

    float sr = 48000.0f;
    Knobs target, sm;
    Biquad lp1[2], hp1[2], lp2[2], hp2[2], apL[2], apH[2];
    float det[3] {}, gr[3] {}, ng[3] { 1, 1, 1 }, levelDbNow[3] { -120, -120, -120 };
    float slope[3] {}, makeup[3] {}, atkC[3] {}, relC[3] {}, bandDb[3] {};
    float T = 0.0f, W = 12.0f, levelGain = 1.0f;
    float aDet = 0, rDet = 0, aNg = 0, aSw = 0, aKnob = 0, engG = 1.0f, boostG = 1.0f;
    int tick = 0;
    float scopeIn[kScope] {}, scopeOut[kScope] {};
    int scopePos = 0;
};
} // namespace dyt
