#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────────
//  AmpEngine — The Powerhouse signal path.
//
//  VOLUME (1–11)  One knob drives the whole amp, the way a simple valve head
//                 works: clean at the bottom, breaking up in the middle,
//                 flat out at 11. Two soft-clipping stages (preamp, then a
//                 power stage with a little "sag") run 4x oversampled.
//  BASS / MIDDLE / TREBLE (0–10)
//                 Shelf / peak / shelf after the preamp. 5 is flat.
//  CABINET        A compact 1x12, Greenback-style speaker, made with filters: low-end
//                 resonance, a scooped low-mid, a forward upper-mid "bark"
//                 and a steep roll-off of the fizz above ~5 kHz. Off = the
//                 raw amp, harsh on purpose so you can hear what a cab does.
// ─────────────────────────────────────────────────────────────────────────────

class AmpEngine
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void setVolume (float v)  { volTarget = juce::jlimit (1.0f, 11.0f, v); }
    void setTone (float bass, float mid, float treble)
    {
        bassTarget = juce::jlimit (0.0f, 10.0f, bass);
        midTarget  = juce::jlimit (0.0f, 10.0f, mid);
        trebTarget = juce::jlimit (0.0f, 10.0f, treble);
    }
    void setCabinet (bool on) { cabTarget = on ? 1.0f : 0.0f; }

    void process (juce::AudioBuffer<float>& buffer);

    int getLatencySamples() const;

    // Output level (RMS, dBFS) for the meter.
    float getOutputRmsDb() const noexcept { return outRmsDb.load (std::memory_order_relaxed); }

    // Exposed for tests / calibration.
    static float preGainDb (float volume) noexcept;
    static float outputTrimDb (float volume) noexcept;

private:
    // Double precision: the low filters run at up to 768 kHz, where floats are too coarse to hold their tuning.
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;
        inline float tick (float x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
        void reset() noexcept { z1 = z2 = 0; }
        void copyCoeffs (const Biquad& o) noexcept { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    };

    enum class Shape { lowpass, highpass, peak, lowShelf, highShelf };
    static Biquad design (Shape s, double fs, double f, double q, double gainDb);

    static constexpr int numCab = 8;

    struct Channel
    {
        Biquad inHp, preHp, interLp, coupleHp;
        Biquad bass, mid, treb;
        std::array<Biquad, numCab> cab;
        float sag = 0.0f;
    };

    void updateToneFilters (float bass, float mid, float treb);
    void designCab();

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    std::vector<Channel> channels;
    double baseRate = 48000.0, osRate = 192000.0;

    // Prototype filters (coefficients only); copied into each channel.
    Biquad protoBass, protoMid, protoTreb;
    std::array<Biquad, numCab> protoCab;
    float cabMakeup = 1.0f;

    float volTarget = 7.0f, bassTarget = 5.0f, midTarget = 5.0f, trebTarget = 5.0f, cabTarget = 1.0f;
    juce::SmoothedValue<float> volSmoothed, cabMix;
    float lastBass = -1, lastMid = -1, lastTreb = -1;
    float sagAttack = 0, sagRelease = 0;

    std::atomic<float> outRmsDb { -100.0f };
};
