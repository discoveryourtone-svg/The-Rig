#include "CabLibrary.h"
// BinaryData: included by the Rig wrapper
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <mutex>

namespace CabLibrary
{
namespace
{
    const Info kInfo[numCabs] =
    {
        { "1x12", "1x12 Open Back",   "Airy and open. Lovely for cleans.",
          "1x12 open back: one speaker, open at the back. Airy and loose, like a small combo on a clean setting." },
        { "2x12", "2x12 Open Back",   "Fuller and wider. Start here.",
          "2x12 open back: two speakers give a fuller, wider sound. The all-rounder, and the best place to start." },
        { "4x12", "4x12 Closed Back", "Tight low end. Built for drive.",
          "4x12 closed back: a sealed box, so the low end is tight and punchy. The classic sound for heavier drive." },
        { "1x10", "1x10 Small Combo", "Boxy and mid-heavy. Vintage feel.",
          "1x10 small combo: a small speaker with less bass and a strong middle. Think vintage practice amp." },
        { "own",  "Your Own IR",      "Load a .wav you already love.",
          "Your own IR: load an impulse response file you already have. It replaces the built-in cabs completely." },
    };

    const char* resourceFor (const juce::String& fileName, int& size)
    {
        for (int i = 0; i < CabinetAssets::namedResourceListSize; ++i)
            if (fileName == CabinetAssets::getNamedResourceOriginalFilename (CabinetAssets::namedResourceList[i]))
                return CabinetAssets::getNamedResource (CabinetAssets::namedResourceList[i], size);
        size = 0;
        return nullptr;
    }

    IR decode (std::unique_ptr<juce::InputStream> stream, juce::String& error)
    {
        IR ir;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream.release(), true));
        if (reader == nullptr) { error = "That file isn't a WAV this can read."; return ir; }
        if (reader->sampleRate < 8000.0 || reader->lengthInSamples < 16)
        { error = "That file is too short to be an impulse response."; return ir; }

        const int maxLen = (int) (reader->sampleRate * maxUserSeconds);
        const int len = (int) juce::jmin ((juce::int64) maxLen, reader->lengthInSamples);
        const int ch = juce::jmin (2, (int) reader->numChannels);
        ir.buffer.setSize (ch, len);
        reader->read (&ir.buffer, 0, len, 0, true, ch > 1);
        ir.sampleRate = reader->sampleRate;

        if (ir.buffer.getMagnitude (0, len) < 1.0e-6f) { error = "That file is silent."; ir.buffer.setSize (0, 0); }
        return ir;
    }

    // Power spectrum of an IR (first channel), with its bin spacing.
    struct Spectrum { std::vector<double> power; double binHz = 1.0; };
    Spectrum spectrum (const IR& ir)
    {
        Spectrum sp;
        const int n = ir.buffer.getNumSamples();
        if (n == 0) return sp;
        int order = 12;
        while ((1 << order) < n && order < 17) ++order;
        const int size = 1 << order;
        std::vector<float> data ((size_t) size * 2, 0.0f);
        std::copy (ir.buffer.getReadPointer (0), ir.buffer.getReadPointer (0) + juce::jmin (n, size), data.begin());
        juce::dsp::FFT (order).performFrequencyOnlyForwardTransform (data.data(), true);
        sp.binHz = ir.sampleRate / size;
        sp.power.resize ((size_t) size / 2 + 1);
        for (size_t k = 0; k < sp.power.size(); ++k) sp.power[k] = (double) data[k] * data[k];
        return sp;
    }

    // Spectral centroid (Hz) after a high shelf of `shelfDb` at the position shelf.
    float centroidHz (const Spectrum& sp, double sampleRate, float shelfDb)
    {
        if (sp.power.empty()) return 0.0f;
        auto shelf = juce::dsp::IIR::Coefficients<double>::makeHighShelf (sampleRate, positionShelfHz, 0.7,
                                                                          juce::Decibels::decibelsToGain ((double) shelfDb));
        double num = 0.0, den = 0.0;
        for (size_t k = 1; k < sp.power.size(); ++k)
        {
            const double f = (double) k * sp.binHz;
            if (f > 16000.0) break;
            const double m = std::sqrt (sp.power[k]) * (shelfDb == 0.0f ? 1.0 : shelf->getMagnitudeForFrequency (f, sampleRate));
            num += m * f;
            den += m;
        }
        return (float) (num / juce::jmax (1.0e-20, den));
    }
}

const Info& info (int cab) { return kInfo[juce::jlimit (0, (int) numCabs - 1, cab)]; }

juce::StringArray names()
{
    juce::StringArray s;
    for (auto& i : kInfo) s.add (i.name);
    return s;
}

static Wav findWav (int cab, bool edge)
{
    const juce::String base = juce::String ("cab_") + kInfo[cab].id + "_";
    int size = 0;
    auto* data = resourceFor (base + (edge ? "edge" : "centre") + ".wav", size);
    if (data == nullptr)   // only one position supplied: use it for both
        data = resourceFor (base + (edge ? "centre" : "edge") + ".wav", size);
    return { data, size };
}

Wav getWav (int cab, bool edge)
{
    // Looked up by name once, when the first cab is built. After that it's a plain table, because
    // the audio thread asks too and must never wait for memory.
    static const auto table = []
    {
        std::array<Wav, numBuiltIn * 2> t;
        for (int c = 0; c < numBuiltIn; ++c)
            for (int e = 0; e < 2; ++e) t[(size_t) (c * 2 + e)] = findWav (c, e == 1);
        return t;
    }();
    return juce::isPositiveAndBelow (cab, numBuiltIn) ? table[(size_t) (cab * 2 + (edge ? 1 : 0))] : Wav {};
}

const IR& getIR (int cab, bool edge)
{
    static std::array<IR, numBuiltIn * 2> cache;
    static std::once_flag once;
    std::call_once (once, []
    {
        for (int c = 0; c < numBuiltIn; ++c)
            for (int e = 0; e < 2; ++e)
            {
                auto w = getWav (c, e == 1);
                juce::String err;
                if (w.data != nullptr)
                    cache[(size_t) (c * 2 + e)] = decode (std::make_unique<juce::MemoryInputStream> (w.data, (size_t) w.size, false), err);
            }
    });
    static const IR empty;
    return juce::isPositiveAndBelow (cab, numBuiltIn) ? cache[(size_t) (cab * 2 + (edge ? 1 : 0))] : empty;
}

float positionTiltDb (int cab)
{
    // From centre to edge, the cab's brightness (spectral centroid) should drop by at
    // least this much, like the designed stand-ins. Where the two captures don't get
    // there on their own, solve for the shelf that does.
    static constexpr float targetRatio = 0.80f, maxTilt = 12.0f;
    static std::array<float, numBuiltIn> tilt;
    static std::once_flag once;
    std::call_once (once, []
    {
        for (int c = 0; c < numBuiltIn; ++c)
        {
            const auto& centre = getIR (c, false);
            const auto& edge   = getIR (c, true);
            const auto sc = spectrum (centre), se = spectrum (edge);
            const float wanted = centroidHz (sc, centre.sampleRate, 0.0f) * targetRatio;
            float lo = 0.0f, hi = maxTilt;
            if (centroidHz (se, edge.sampleRate, 0.0f) <= wanted) hi = 0.0f;   // already far enough apart
            for (int i = 0; i < 24 && hi - lo > 0.05f; ++i)
            {
                const float mid = 0.5f * (lo + hi);
                if (centroidHz (se, edge.sampleRate, -mid) > wanted) lo = mid; else hi = mid;
            }
            tilt[(size_t) c] = hi;
        }
    });
    return juce::isPositiveAndBelow (cab, numBuiltIn) ? tilt[(size_t) cab] : 0.0f;
}

IR readUserIR (const juce::File& f, juce::String& error)
{
    if (! f.existsAsFile()) { error = "Couldn't find that file."; return {}; }
    if (! f.hasFileExtension ("wav;wave")) { error = "Load a .wav file."; return {}; }
    return decode (f.createInputStream(), error);
}

IR readUserIR (const juce::MemoryBlock& data, juce::String& error)
{
    return decode (std::make_unique<juce::MemoryInputStream> (data, true), error);
}

juce::MemoryBlock toWav (const IR& ir)
{
    juce::MemoryBlock mb;
    if (ir.buffer.getNumSamples() == 0) return mb;
    juce::WavAudioFormat wav;
    {
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::MemoryOutputStream (mb, false),
                                                                         ir.sampleRate, (unsigned) ir.buffer.getNumChannels(),
                                                                         24, {}, 0));
        if (w != nullptr)
            w->writeFromAudioSampleBuffer (ir.buffer, 0, ir.buffer.getNumSamples());
    }
    return mb;
}
}
