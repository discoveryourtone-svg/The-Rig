#include "ResponseModel.h"

using namespace juce;

namespace ResponseModel
{
float hzAt (int i, int n)
{
    return minHz * std::pow (maxHz / minHz, (float) i / (float) jmax (1, n - 1));
}

namespace
{
    // Power spectrum of `ir` (first channel), zero-padded to a power of two.
    std::vector<float> powerSpectrum (const float* ir, int len, int& fftSize)
    {
        int order = 12;
        while ((1 << order) < len * 2 && order < 17) ++order;
        fftSize = 1 << order;
        std::vector<float> data ((size_t) fftSize * 2, 0.0f);
        std::copy (ir, ir + jmin (len, fftSize), data.begin());
        dsp::FFT fft (order);
        fft.performFrequencyOnlyForwardTransform (data.data(), true);
        std::vector<float> power ((size_t) fftSize / 2 + 1);
        for (size_t i = 0; i < power.size(); ++i) power[i] = data[i] * data[i];
        return power;
    }

    float energy (const AudioBuffer<float>& b)
    {
        double e = 0.0;
        auto* d = b.getReadPointer (0);
        for (int i = 0; i < b.getNumSamples(); ++i) e += (double) d[i] * d[i];
        return (float) jmax (1.0e-12, e);
    }
}

std::vector<float> compute (const CabEngine::Settings& s, const CabLibrary::IR* userIR, int numPoints)
{
    std::vector<float> out;
    const bool own = s.cab == CabLibrary::ownIR;

    // 1. The IR itself (built-in: centre and edge blended like the audio does).
    AudioBuffer<float> ir;
    double sr = 48000.0;
    if (own)
    {
        if (userIR == nullptr || userIR->buffer.getNumSamples() == 0) return out;
        ir.makeCopyOf (userIR->buffer);
        sr = userIR->sampleRate;
    }
    else
    {
        const auto& c = CabLibrary::getIR (s.cab, false);
        const auto& e = CabLibrary::getIR (s.cab, true);
        if (c.buffer.getNumSamples() == 0 || e.buffer.getNumSamples() == 0) return out;
        sr = c.sampleRate;
        const int len = jmax (c.buffer.getNumSamples(), e.buffer.getNumSamples());
        ir.setSize (1, len);
        ir.clear();
        const float gc = (1.0f - s.micPos) / std::sqrt (energy (c.buffer));
        const float ge = s.micPos / std::sqrt (energy (e.buffer));
        ir.addFrom (0, 0, c.buffer, 0, 0, c.buffer.getNumSamples(), gc);
        ir.addFrom (0, 0, e.buffer, 0, 0, e.buffer.getNumSamples(), ge);
    }

    int fftSize = 0;
    const auto power = powerSpectrum (ir.getReadPointer (0), ir.getNumSamples(), fftSize);
    const double binHz = sr / fftSize;

    // 2. Mic model (built-in cabs only), 3. low and high cut.
    const auto shape = CabEngine::micShape (s.micDist, s.ribbon);
    auto low  = dsp::IIR::Coefficients<float>::makeLowShelf  (sr, shape.lowShelfHz,  0.7f, Decibels::decibelsToGain (shape.lowGainDb));
    auto high = dsp::IIR::Coefficients<float>::makeHighShelf (sr, shape.highShelfHz, 0.7f, Decibels::decibelsToGain (shape.highGainDb));
    auto tilt = dsp::IIR::Coefficients<float>::makeHighShelf (sr, CabLibrary::positionShelfHz, 0.7f,
                                                              Decibels::decibelsToGain (-s.micPos * CabLibrary::positionTiltDb (s.cab)));

    out.resize ((size_t) numPoints);
    float peak = -200.0f;
    for (int i = 0; i < numPoints; ++i)
    {
        const float f = hzAt (i, numPoints);

        // 1/6-octave smoothing, so the line reads as a shape rather than noise.
        const int b0 = jlimit (1, (int) power.size() - 1, (int) std::floor (f * std::pow (2.0f, -1.0f / 12.0f) / binHz));
        const int b1 = jlimit (b0, (int) power.size() - 1, (int) std::ceil (f * std::pow (2.0f, 1.0f / 12.0f) / binHz));
        double sum = 0.0;
        for (int b = b0; b <= b1; ++b) sum += power[(size_t) b];
        float db = 10.0f * std::log10 ((float) jmax (1.0e-20, sum / (b1 - b0 + 1)));

        if (! own)
        {
            db += Decibels::gainToDecibels ((float) low->getMagnitudeForFrequency (f, sr));
            db += Decibels::gainToDecibels ((float) high->getMagnitudeForFrequency (f, sr));
            db += Decibels::gainToDecibels ((float) tilt->getMagnitudeForFrequency (f, sr));
            const double w = MathConstants<double>::twoPi * f * shape.reflectionMs * 0.001;
            const double re = 1.0 + shape.reflectionGain * std::cos (w), im = -shape.reflectionGain * std::sin (w);
            db += 10.0f * (float) std::log10 (re * re + im * im);
        }

        const float rl = f / s.lowCutHz, rh = f / s.highCutHz;
        db += 10.0f * std::log10 (std::pow (rl, 4.0f) / (1.0f + std::pow (rl, 4.0f)));
        db += 10.0f * std::log10 (1.0f / (1.0f + std::pow (rh, 4.0f)));

        out[(size_t) i] = db;
        peak = jmax (peak, db);
    }

    for (auto& v : out) v += 6.0f - peak;
    return out;
}
}
