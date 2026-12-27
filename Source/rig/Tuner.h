#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// A plain YIN pitch tracker. The audio thread only writes samples into a ring;
// the screen asks for a reading (about 30 times a second) on the message thread.
class Tuner
{
public:
    struct Reading
    {
        bool valid = false;
        float hz = 0.0f;
        int midi = 0;          // nearest note
        float cents = 0.0f;    // -50..+50 from that note
        juce::String name;     // "A"
        int octave = 0;        // scientific: A2 = 110 Hz
        float level = 0.0f;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        decim = sr > 60000.0 ? 4 : 2;                    // analyse at ~22–24 kHz
        std::fill (ring.begin(), ring.end(), 0.0f);      // same memory throughout: the screen may be reading it
        writePos.store (0);
        acc = 0.0f; accN = 0;
    }

    // Audio thread: mono guitar in.
    void push (const float* x, int n) noexcept
    {
        int w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            acc += x[i];
            if (++accN == decim) { ring[(size_t) w] = acc / (float) decim; w = (w + 1) & (kRing - 1); acc = 0.0f; accN = 0; }
        }
        writePos.store (w, std::memory_order_release);
    }

    // Message thread.
    Reading read (float referenceHz)
    {
        Reading r;
        const int w = writePos.load (std::memory_order_acquire);
        for (int i = 0; i < kWin; ++i) buf[(size_t) i] = ring[(size_t) ((w - kWin + i) & (kRing - 1))];
        float peak = 0.0f; for (int i = kWin / 2; i < kWin; ++i) peak = std::max (peak, std::abs (buf[(size_t) i]));
        r.level = peak;
        if (peak < 0.004f) { held = 0; return last.valid && held++ < 8 ? last : r; }   // ~ -48 dBFS: nothing playing

        const double fs = sr / decim;
        const int tauMin = (int) (fs / 1100.0), tauMax = std::min (kWin / 2 - 2, (int) (fs / 55.0));
        const int W = kWin / 2;
        float running = 0.0f;
        d[0] = 1.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float s = 0.0f;
            for (int j = 0; j < W; ++j) { const float e = buf[(size_t) j] - buf[(size_t) (j + tau)]; s += e * e; }
            running += s;
            d[(size_t) tau] = running > 0.0f ? s * (float) tau / running : 1.0f;
        }
        int tau = -1;
        for (int t = std::max (2, tauMin); t <= tauMax; ++t)
            if (d[(size_t) t] < 0.15f) { while (t + 1 <= tauMax && d[(size_t) t + 1] < d[(size_t) t]) ++t; tau = t; break; }
        if (tau < 0) return last.valid && held++ < 8 ? last : r;

        // parabolic interpolation
        float better = (float) tau;
        if (tau > 1 && tau < tauMax)
        {
            const float a = d[(size_t) tau - 1], b = d[(size_t) tau], c = d[(size_t) tau + 1];
            const float den = a + c - 2.0f * b;
            if (std::abs (den) > 1e-9f) better += 0.5f * (a - c) / den;
        }
        r.hz = (float) (fs / better);
        const float midiF = 69.0f + 12.0f * std::log2 (r.hz / referenceHz);
        r.midi = (int) std::lround (midiF);
        r.cents = (midiF - (float) r.midi) * 100.0f;
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        r.name = names[((r.midi % 12) + 12) % 12];
        r.octave = r.midi / 12 - 1;
        r.valid = true;
        last = r; held = 0;
        return r;
    }

private:
    static constexpr int kRing = 8192, kWin = 2048;
    double sr = 48000.0;
    int decim = 2;
    std::vector<float> ring = std::vector<float> ((size_t) kRing, 0.0f);
    std::atomic<int> writePos { 0 };
    float acc = 0.0f; int accN = 0;
    std::array<float, kWin> buf {};
    std::array<float, kWin / 2> d {};
    Reading last; int held = 0;
};
