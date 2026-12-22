#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "HypnotistDSP.h"
#include "Licence.h"
#include <array>

namespace ParamID
{
    inline constexpr const char* mode   = "mode";     // CHORUS, VIBRATO, PHASER, FLANGER, TREM
    inline constexpr const char* speed  = "speed";    // SPEED knob, 0..1 (log taper inside each mode's range)
    inline constexpr const char* depth  = "depth";    // %
    inline constexpr const char* level  = "level";    // LEVEL knob, 0..1 (-20 dB, unity at noon, +6 dB)
    inline constexpr const char* sync   = "sync";     // 0 = free (SPEED knob), else a note length per sweep
    inline constexpr const char* bypass = "bypass";
    inline constexpr const char* ramp   = "ramp";     // the footswitch held down
}

// What the umbrella and readout show. Written by the audio thread, read by the UI.
// The fields are the engine's own dyt::Telemetry; the UI runs dyt::MotionModel on them.
struct UmbrellaTelemetry
{
    std::atomic<float> phase { 0.0f }, rateHz { 1.0f }, depth { 0.5f }, inputEnv { 0.0f },
                       tremGain { 1.0f }, tremFloor { 1.0f }, bypass { 0.0f }, ramp { 0.0f };
    std::atomic<int>   mode { 0 };
    std::atomic<bool>  syncOutOfRange { false };
    std::atomic<double> lastBlockMs { -1.0e9 };   // when audio last ran (Time::getMillisecondCounterHiRes)

    dyt::Telemetry load() const
    {
        dyt::Telemetry t;
        t.phase = phase; t.rateHz = rateHz; t.depth = depth; t.mode = mode; t.inputEnv = inputEnv;
        t.tremGain = tremGain; t.tremFloor = tremFloor; t.bypass = bypass; t.ramp = ramp;
        return t;
    }
};

class HypnotistProcessor : public juce::AudioProcessor
{
public:
    HypnotistProcessor();
    ~HypnotistProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Hypnotist"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }   // the flanger's short feedback ring

    // Starter tones (the step-2 sound profiles)
    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentProgram); }
    int getChosenProgram() const { return currentProgram; }   // -1 = none picked yet
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    static juce::String getStarterBlurb (int index);
    static int getStarterMode (int index);

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    // ── For the UI ───────────────────────────────────────────────────────────
    juce::AudioProcessorValueTreeState apvts;
    UmbrellaTelemetry telemetry;

    bool isSynced() const noexcept  { return syncParam->load() > 0.5f; }
    bool isEngaged() const noexcept { return bypassParam->load() < 0.5f; }
    dyt::Mode currentMode() const noexcept { return (dyt::Mode) juce::jlimit (0, dyt::kNumModes - 1, juce::roundToInt (modeParam->load())); }

    // The sweep rate the controls ask for right now (before the hold ramp), in sweeps a second.
    float targetHz() const;

    LicenceManager& getLicence() { return *licence; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::StringArray modeNames();
    static juce::StringArray syncChoices();
    static float syncBeats (int choice);        // quarter notes per sweep
    static float levelDb (float knob);

    // Test hooks
    void setHostTempoForTesting (double bpm) { testBpm = bpm; }
    void setHostPositionForTesting (double ppq, bool playing) { testPpq = ppq; testPlaying = playing; }
    const dyt::HypnotistDSP& engineForTesting() const { return engines[0]; }

private:
    void applyParameters (int numSamples);
    double hostBpm (double* ppq, bool* playing) const;

    std::array<dyt::HypnotistDSP, 2> engines;
    int numEngines = 0;

    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* speedParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* levelParam = nullptr;
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    std::atomic<float>* rampParam = nullptr;

    double testBpm = 0.0, testPpq = -1.0;
    bool testPlaying = false;

    int currentProgram = -1;

    // After the trial: the effect drops out for the last 4 s of every minute.
    juce::SharedResourcePointer<LicenceManager> licence;
    juce::int64 samplesPlayed = 0;
    double currentSampleRate = 48000.0;
    bool inDemoPause() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HypnotistProcessor)
};
