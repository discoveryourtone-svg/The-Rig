#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AlchemistDSP.h"
#include "Licence.h"
#include <array>
#include <vector>

namespace ParamID
{
    inline constexpr const char* time     = "time";
    inline constexpr const char* feedback = "feedback";
    inline constexpr const char* mix      = "mix";
    inline constexpr const char* space    = "space";
    inline constexpr const char* verb     = "verb";
    inline constexpr const char* voice    = "voice";      // 0 = WARM, 1 = CLEAN
    inline constexpr const char* sync     = "sync";       // 0 = free (TIME / TAP), else a note length
    inline constexpr const char* bypass   = "bypass";
    inline constexpr const char* runaway  = "runaway";    // the ON footswitch held down
}

// What the screen, needle and readout show. Written by the audio thread, read by the UI.
struct ScreenTelemetry
{
    std::atomic<float> delayMs { 375.0f }, loopGain { 0.0f }, mix { 0.0f }, verb { 0.0f }, space { 0.0f }, runaway { 0.0f };
    std::atomic<int>   echoes { 1 }, onsets { 0 };
    std::atomic<bool>  warm { false }, engaged { true }, audioRunning { false };
};

class AlchemistProcessor : public juce::AudioProcessor
{
public:
    AlchemistProcessor();
    ~AlchemistProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Alchemist"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }   // long feedback + cathedral

    // Starter tones (the settings taught in the course)
    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentProgram); }
    int getChosenProgram() const { return currentProgram; }   // -1 = none picked yet
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    // ── For the UI ───────────────────────────────────────────────────────────
    juce::AudioProcessorValueTreeState apvts;
    ScreenTelemetry telemetry;

    // TAP footswitch. Call from the message thread on each press.
    // Returns false when TIME is following the host tempo (tap is ignored then).
    bool tap();
    bool isSynced() const noexcept   { return syncParam->load() > 0.5f; }
    bool isTimeFromTap() const noexcept { return tapActive.load(); }
    bool isEngaged() const noexcept  { return bypassParam->load() < 0.5f; }

    LicenceManager& getLicence() { return *licence; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static float syncBeats (int choice);        // note length in quarter notes
    static juce::String spaceName (float space01);
    static juce::StringArray syncChoices();

    // Test hooks
    void setHostTempoForTesting (double bpm) { testBpm = bpm; }
    void resetTapForTesting() { tapCount = 0; lastTapMs = 0.0; }
    void tapAtForTesting (double ms) { tapAt (ms); }

private:
    void applyParameters();
    void tapAt (double nowMs);

    std::array<dyt::Alchemist, 2> engines;
    std::array<std::vector<float>, 2> delayMem, reverbMem;
    int numEngines = 0;

    std::atomic<float>* timeParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* spaceParam = nullptr;
    std::atomic<float>* verbParam = nullptr;
    std::atomic<float>* voiceParam = nullptr;
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    std::atomic<float>* runawayParam = nullptr;

    // TIME source: the knob, the TAP footswitch, or the host tempo.
    // As on the pedal, whichever of TIME or TAP you touched last wins.
    std::atomic<bool>  tapActive { false };
    std::atomic<float> tapMs { 375.0f };
    std::atomic<bool>  tapPending { false };
    float lastKnobNorm = -1.0f, lastSentMs = -1.0f;
    double tapHist[4] = {};
    int tapCount = 0;
    double lastTapMs = 0.0;
    double testBpm = 0.0;

    int currentProgram = -1;

    // After the trial: the pedal drops to dry for the last 4 s of every minute (echoes ring out).
    juce::SharedResourcePointer<LicenceManager> licence;
    juce::int64 samplesPlayed = 0;
    double currentSampleRate = 44100.0;
    bool inDemoPause() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlchemistProcessor)
};
