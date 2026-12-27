#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// A true safety limiter. Anything under the ceiling passes through untouched. It looks 1 ms ahead,
// so it is already turning down when a peak arrives, and both sides turn down together.
class CleanLimiter
{
public:
    static constexpr float ceilingDb = -0.5f;

    void prepare (double sr)
    {
        look = juce::jmax (2, juce::roundToInt (sr * 0.001));
        for (auto& d : delay) d.assign ((size_t) look, 0.0f);
        box.assign ((size_t) look, 1.0f);
        lows.assign ((size_t) look, {});
        release = (float) std::exp (-1.0 / (0.12 * sr));
        ceiling = juce::Decibels::decibelsToGain (ceilingDb);
        pos = 0; head = count = 0; now = 0; env = 1.0f; sum = (double) look;
    }

    int latency() const { return look - 1; }

    void process (float* l, float* r, int n, float gain)
    {
        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i] * gain, inR = r[i] * gain;
            const float peak = juce::jmax (std::abs (inL), std::abs (inR));
            const float need = peak > ceiling ? ceiling / peak : 1.0f;

            // the lowest gain needed by any sample still waiting in the delay
            if (count > 0 && lows[(size_t) head].at <= now - look) { head = (head + 1) % look; --count; }
            while (count > 0 && lows[(size_t) ((head + count - 1) % look)].gain >= need) --count;
            lows[(size_t) ((head + count) % look)] = { now, need }; ++count; ++now;
            const float low = lows[(size_t) head].gain;

            // down at once, back up slowly; then averaged over the look-ahead, so it glides down
            env = low < env ? low : low + (env - low) * release;
            if (env > 0.99999f) env = 1.0f;
            sum += (double) env - (double) box[(size_t) pos]; box[(size_t) pos] = env;
            if (env >= 1.0f) { if (++open >= look) sum = (double) look; } else open = 0;   // no rounding drift
            const float g = (float) (sum / (double) look);

            delay[0][(size_t) pos] = inL; delay[1][(size_t) pos] = inR;
            pos = (pos + 1) % look;                                       // now the oldest sample
            l[i] = juce::jlimit (-ceiling, ceiling, delay[0][(size_t) pos] * g);
            r[i] = juce::jlimit (-ceiling, ceiling, delay[1][(size_t) pos] * g);
        }
    }

private:
    struct Low { juce::int64 at = 0; float gain = 1.0f; };
    int look = 48, pos = 0, head = 0, count = 0, open = 0;
    juce::int64 now = 0;
    std::array<std::vector<float>, 2> delay;
    std::vector<float> box;
    std::vector<Low> lows;
    double sum = 1.0;
    float env = 1.0f, release = 0.999f, ceiling = 0.944f;
};
