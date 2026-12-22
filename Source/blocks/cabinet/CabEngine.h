#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include "CabLibrary.h"

// The signal path:
//
//   in ─┬─ [centre IR] ─┐
//       │               ├─ blend by mic position ─ mic model ─┐
//       ├─ [edge IR] ───┘                                     ├─ low cut ─ high cut ─ room ─ output
//       └─ [your own IR] ─────────────────────────────────────┘
//
// Built-in cabs: two captures of the same speaker (centre and edge). Moving the
// mic crossfades between them. The mic model then adds what the captures can't:
// ribbon vs dynamic character, and distance (proximity bass, air loss, and the
// floor reflection that arrives a moment later when the mic is further back).
class CabEngine
{
public:
    struct Settings
    {
        int   cab       = CabLibrary::twoTwelve;
        float micPos    = 0.45f;   // 0 = centre of the cone, 1 = edge
        float micDist   = 0.2f;    // 0 = right on the grille, 1 = backed off
        bool  ribbon    = false;
        float lowCutHz  = 80.0f;
        float highCutHz = 8000.0f;
        float room      = 0.15f;   // 0..1
        float outputDb  = 0.0f;
    };

    // What the mic model does for a given distance and mic type. Shared with the
    // response curve on screen, so the picture always matches the sound.
    struct MicShape
    {
        float lowShelfHz = 170.0f, lowGainDb = 0.0f;
        float highShelfHz = 4500.0f, highGainDb = 0.0f;
        float reflectionMs = 0.4f, reflectionGain = 0.0f;
    };
    static MicShape micShape (float micDist, bool ribbon);

    void prepare (const juce::dsp::ProcessSpec&);
    void reset();

    // Any thread except the audio thread. These only REQUEST a load: JUCE's convolution
    // must only be loaded where it can't overlap prepare() or processing, so the engine
    // carries out requests itself at the start of each block and in prepare(). Loading
    // then finishes in the background and crossfades in.
    void requestBuiltInCab (int cab) noexcept { requestedCab.store (cab); }
    void requestUserIR (const CabLibrary::IR&);
    void requestClearUserIR();   // no IR: "your own IR" passes the signal through untouched

    CabEngine() { requestClearUserIR(); }
    ~CabEngine();

    // Audio thread (also safe in prepare). Never allocates.
    void applyPendingLoads() noexcept;

    // Audio thread.
    void setSettings (const Settings&) noexcept;
    void process (juce::AudioBuffer<float>&) noexcept;

    // Makes cab-on about as loud as cab-off on a guitar.
    static constexpr float makeupDb = 14.0f;

private:
    void updateMicFilters (bool force);
    void updateCutFilters();
    void updatePositionFilter (bool force);

    using Conv = juce::dsp::Convolution;
    Conv centre { Conv::Latency { 0 } }, edge { Conv::Latency { 0 } }, user { Conv::Latency { 0 } };

    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> lowShelf, highShelf, positionShelf;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> reflection { 2048 };
    juce::dsp::StateVariableTPTFilter<float> lowCut, highCut;
    juce::dsp::Reverb room;
    juce::dsp::Gain<float> output;

    juce::AudioBuffer<float> edgeBuf, userBuf, scratch;
    juce::SmoothedValue<float> posMix, ownMix, reflGain, reflDelay, lowCutHz, highCutHz;

    Settings settings;
    MicShape currentShape;
    float shapeDist = -1.0f; bool shapeRibbon = false;
    float shownPos = -1.0f; int shownTiltCab = -1;
    double sampleRate = 48000.0;
    int maxBlock = 512, numChannels = 2;
    // Hand-over of your own IR: a request is built off the audio thread, taken by the
    // audio thread (which moves the samples into the convolution without allocating),
    // and the empty shell handed back to be freed by the next request or the destructor.
    struct PendingIR { juce::AudioBuffer<float> buffer; double sampleRate = 48000.0; bool stereo = false, isClear = false; };
    juce::CriticalSection requestLock;        // requests can come from the message and host threads
    std::atomic<PendingIR*> pendingUser { nullptr };
    std::array<std::atomic<PendingIR*>, 4> spentUser {};   // a few, so two quick requests never collide
    void freeSpent();
    std::atomic<int> requestedCab { CabLibrary::twoTwelve };
    int loadedCab = -1;                       // audio thread only
    bool prepared = false;
};
