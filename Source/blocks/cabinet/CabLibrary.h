#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

// The built-in cabs: names, plain-English copy, and the decoded IRs.
// Each built-in cab has two captures on the same speaker: CENTRE (bright)
// and EDGE (warm). The mic slider blends between them.
namespace CabLibrary
{
    enum Cab { oneTwelve = 0, twoTwelve, fourTwelve, oneTen, ownIR, numCabs };
    constexpr int numBuiltIn = 4;

    struct Info
    {
        const char* id;        // matches the IR file names: cab_<id>_centre.wav
        const char* name;      // shown on the card
        const char* blurb;     // one line on the card
        const char* explain;   // learn-mode hint
    };

    const Info& info (int cab);
    juce::StringArray names();

    struct Wav { const void* data = nullptr; int size = 0; };
    Wav getWav (int cab, bool edge);

    // Decoded once, mono, at its own sample rate.
    struct IR { juce::AudioBuffer<float> buffer; double sampleRate = 48000.0; };
    const IR& getIR (int cab, bool edge);

    // How much extra the mic model darkens the edge position (dB, high shelf at
    // 2.5 kHz). Zero when the cab's two captures already differ enough; up to
    // about 6 dB when they're near-identical or one file fills both slots, so the
    // mic slider always sweeps from bright to warm.
    float positionTiltDb (int cab);
    constexpr float positionShelfHz = 2500.0f;

    // Read a user IR from disk (any length/rate; mono or stereo). Returns an empty
    // buffer and fills `error` if it can't be used.
    IR readUserIR (const juce::File&, juce::String& error);
    IR readUserIR (const juce::MemoryBlock& wavData, juce::String& error);
    juce::MemoryBlock toWav (const IR&);

    constexpr double maxUserSeconds = 1.0;
}
