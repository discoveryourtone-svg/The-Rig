#include "AmpEngine.h"
#include <cmath>

namespace
{
    constexpr int kOversamplingFactor = 2;   // 2^2 = 4x

    // Volume 1..11 -> output trim (dB), measured so that turning the amp up
    // gets louder gently (about +7 dB from 1 to 11) instead of exploding.
    // Index 0 = volume 1, index 10 = volume 11. See Tests/RenderMain.cpp.
    constexpr float kTrim[11] = { 6.8f, 5.8f, 4.0f, 1.8f, -0.6f, -2.9f, -6.9f, -9.6f, -11.3f, -12.0f, -12.2f };

    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

    // Preamp: asymmetric soft clip (a little even-harmonic warmth), slope 1 at rest.
    inline float preStage (float x) noexcept
    {
        constexpr float bias = 0.15f;
        constexpr float t0 = 0.148885034f;   // tanh (bias)
        constexpr float norm = 1.0f / (1.0f - t0 * t0);
        return (std::tanh (x + bias) - t0) * norm;
    }

    // Power stage: smoother knee, harder ceiling.
    inline float powerStage (float x) noexcept
    {
        constexpr float p = 2.5f;
        return x / std::pow (1.0f + std::pow (std::abs (x), p), 1.0f / p);
    }
}

float AmpEngine::preGainDb (float v) noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, (v - 1.0f) / 10.0f);
    return -4.0f + 40.0f * std::pow (t, 1.35f);
}

float AmpEngine::outputTrimDb (float v) noexcept
{
    const float pos = juce::jlimit (0.0f, 10.0f, v - 1.0f);
    const int i = juce::jmin (9, (int) pos);
    const float f = pos - (float) i;
    return kTrim[i] + (kTrim[i + 1] - kTrim[i]) * f;
}

AmpEngine::Biquad AmpEngine::design (Shape s, double fs, double f, double q, double gainDb)
{
    // RBJ audio-EQ cookbook
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, fs * 0.45, f) / fs;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * q);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

    switch (s)
    {
        case Shape::lowpass:
            b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2;
            a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Shape::highpass:
            b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2;
            a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Shape::peak:
            b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
            a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
        case Shape::lowShelf:
        {
            const double sq = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + sq);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - sq);
            a0 = (A + 1) + (A - 1) * cw + sq;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - sq; break;
        }
        case Shape::highShelf:
        {
            const double sq = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + sq);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - sq);
            a0 = (A + 1) - (A - 1) * cw + sq;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - sq; break;
        }
    }

    Biquad b;
    b.b0 = b0 / a0; b.b1 = b1 / a0; b.b2 = b2 / a0;
    b.a1 = a1 / a0; b.a2 = a2 / a0;
    return b;
}

void AmpEngine::designCab()
{
    // A compact 1x12 with a Greenback-style 12" speaker, built from filters
    // rather than an impulse response: a cabinet bump in the low end, scooped
    // low-mids, the speaker's upper-mid bark, a notch where the cone breaks
    // up, then a steep fall above ~5 kHz.
    const double fs = baseRate;
    protoCab[0] = design (Shape::highpass, fs,   78.0, 0.80, 0.0);
    protoCab[1] = design (Shape::peak,     fs,  110.0, 1.40, 3.5);
    protoCab[2] = design (Shape::peak,     fs,  420.0, 0.90, -2.5);
    protoCab[3] = design (Shape::peak,     fs, 1600.0, 1.20, 1.5);
    protoCab[4] = design (Shape::peak,     fs, 2600.0, 1.40, 4.0);
    protoCab[5] = design (Shape::peak,     fs, 4200.0, 2.00, -3.0);
    protoCab[6] = design (Shape::lowpass,  fs, 5000.0, 0.70, 0.0);
    protoCab[7] = design (Shape::lowpass,  fs, 6400.0, 0.60, 0.0);
    cabMakeup = dbToGain (0.0f);   // calibrated in Tests/RenderMain.cpp
}

void AmpEngine::updateToneFilters (float bass, float mid, float treb)
{
    auto toDb = [] (float v, float range) { return (v - 5.0f) / 5.0f * range; };
    protoBass = design (Shape::lowShelf,  baseRate,  120.0, 0.70, toDb (bass, 12.0f));
    protoMid  = design (Shape::peak,      baseRate,  700.0, 0.80, toDb (mid, 9.0f));
    protoTreb = design (Shape::highShelf, baseRate, 2800.0, 0.70, toDb (treb, 12.0f));
    for (auto& c : channels)
    {
        c.bass.copyCoeffs (protoBass);
        c.mid.copyCoeffs (protoMid);
        c.treb.copyCoeffs (protoTreb);
    }
    lastBass = bass; lastMid = mid; lastTreb = treb;
}

void AmpEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    baseRate = sampleRate;
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        (size_t) numChannels, (size_t) kOversamplingFactor,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) maxBlockSize);
    osRate = baseRate * (double) oversampler->getOversamplingFactor();

    channels.assign ((size_t) numChannels, {});
    for (auto& c : channels)
    {
        c.inHp     = design (Shape::highpass, baseRate, 30.0, 0.707, 0.0);
        c.preHp    = design (Shape::highpass, osRate,   90.0, 0.707, 0.0);   // tight lows into the clipper
        c.interLp  = design (Shape::lowpass,  osRate, 9000.0, 0.707, 0.0);
        c.coupleHp = design (Shape::highpass, osRate,   40.0, 0.707, 0.0);
    }

    designCab();
    for (auto& c : channels)
        for (int i = 0; i < numCab; ++i)
            c.cab[(size_t) i].copyCoeffs (protoCab[(size_t) i]);

    updateToneFilters (bassTarget, midTarget, trebTarget);

    volSmoothed.reset (baseRate, 0.05);
    volSmoothed.setCurrentAndTargetValue (volTarget);
    cabMix.reset (baseRate, 0.03);
    cabMix.setCurrentAndTargetValue (cabTarget);

    sagAttack  = 1.0f - std::exp (-1.0f / (0.005f * (float) osRate));
    sagRelease = 1.0f - std::exp (-1.0f / (0.150f * (float) osRate));
    reset();
}

void AmpEngine::reset()
{
    if (oversampler) oversampler->reset();
    for (auto& c : channels)
    {
        c.inHp.reset(); c.preHp.reset(); c.interLp.reset(); c.coupleHp.reset();
        c.bass.reset(); c.mid.reset(); c.treb.reset();
        for (auto& b : c.cab) b.reset();
        c.sag = 0.0f;
    }
}

int AmpEngine::getLatencySamples() const
{
    return oversampler ? (int) std::round (oversampler->getLatencyInSamples()) : 0;
}

void AmpEngine::process (juce::AudioBuffer<float>& buffer)
{
    const int numCh = juce::jmin (buffer.getNumChannels(), (int) channels.size());
    const int n = buffer.getNumSamples();
    if (numCh == 0 || n == 0) return;

    // Tone controls: recompute only when they move.
    if (std::abs (bassTarget - lastBass) > 1e-3f || std::abs (midTarget - lastMid) > 1e-3f
        || std::abs (trebTarget - lastTreb) > 1e-3f)
        updateToneFilters (bassTarget, midTarget, trebTarget);

    volSmoothed.setTargetValue (volTarget);
    cabMix.setTargetValue (cabTarget);

    // Gains at the start and end of the block; in between they glide, so turning VOLUME never steps.
    struct Gains { float pre, powerDrive, sag, trim; };
    auto gainsFor = [] (float vol) -> Gains
    {
        return { dbToGain (preGainDb (vol)), dbToGain (juce::jmax (0.0f, vol - 6.0f) * 2.0f),
                 0.10f + 0.25f * (vol - 1.0f) / 10.0f, dbToGain (outputTrimDb (vol)) };
    };
    const bool volMoving = volSmoothed.isSmoothing();
    const Gains g0 = gainsFor (volSmoothed.getCurrentValue());
    const Gains g1 = volMoving ? gainsFor (volSmoothed.skip (n)) : g0;

    // 1. Input high-pass (DC / rumble)
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        auto& c = channels[(size_t) ch];
        for (int i = 0; i < n; ++i) d[i] = c.inHp.tick (d[i]);
    }

    // 2. Oversampled preamp + power stage
    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
    auto os = oversampler->processSamplesUp (block);
    const int osN = (int) os.getNumSamples();
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = os.getChannelPointer ((size_t) ch);
        auto& c = channels[(size_t) ch];
        for (int i = 0; i < osN; ++i)
        {
            const float t = volMoving ? (float) (i + 1) / (float) osN : 0.0f;
            const float pre = g0.pre + (g1.pre - g0.pre) * t;
            const float powerDrive = g0.powerDrive + (g1.powerDrive - g0.powerDrive) * t;
            const float sagAmount = g0.sag + (g1.sag - g0.sag) * t;

            float x = c.preHp.tick (d[i]) * pre;
            x = preStage (x);
            x = c.interLp.tick (x);
            x = c.coupleHp.tick (x);

            const float driveIn = x * powerDrive / (1.0f + sagAmount * c.sag);
            float y = powerStage (driveIn);
            const float a = std::abs (y);
            c.sag += (a > c.sag ? sagAttack : sagRelease) * (a - c.sag);
            d[i] = y;
        }
    }
    oversampler->processSamplesDown (block);

    // 3. Tone stack, cabinet, output
    const bool cabInUse = cabMix.isSmoothing() || cabMix.getTargetValue() > 0.0f;   // never, inside The Rig
    double sumSq = 0.0;
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        auto& c = channels[(size_t) ch];
        auto mix = cabMix;   // same ramp for every channel
        for (int i = 0; i < n; ++i)
        {
            float x = c.treb.tick (c.mid.tick (c.bass.tick (d[i])));
            if (cabInUse)
            {
                float cabbed = x;
                for (auto& b : c.cab) cabbed = b.tick (cabbed);
                cabbed *= cabMakeup;
                x += (cabbed - x) * mix.getNextValue();
            }
            x *= g0.trim + (g1.trim - g0.trim) * (volMoving ? (float) (i + 1) / (float) n : 0.0f);
            x = std::tanh (x);   // gentle safety ceiling
            d[i] = x;
            sumSq += (double) x * x;
        }
        if (ch == numCh - 1) cabMix = mix;
    }

    const double rms = std::sqrt (sumSq / (double) (n * numCh));
    outRmsDb.store ((float) juce::Decibels::gainToDecibels (rms, -100.0), std::memory_order_relaxed);
}
