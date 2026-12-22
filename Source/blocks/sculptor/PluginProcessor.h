#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "SculptorDSP.h"
#include "Licence.h"
#include <array>

namespace ParamID
{
    inline constexpr const char* squeeze = "squeeze";  // knob 0..1
    inline constexpr const char* attack  = "attack";   // knob 0..1 (0.5 to 50 ms)
    inline constexpr const char* blend   = "blend";    // knob 0..1 (dry to squeezed)
    inline constexpr const char* level   = "level";    // knob 0..1 (-12 dB, unity at noon, +12 dB)
    inline constexpr const char* low     = "low";      // knob 0..1 (-12 dB, flat at noon, +12 dB)
    inline constexpr const char* mid     = "mid";
    inline constexpr const char* high    = "high";
    inline constexpr const char* engage  = "engage";   // ENGAGE footswitch
    inline constexpr const char* boost   = "boost";    // BOOST footswitch (works on its own too)
}

// What the screen and readout show. Written by the audio thread, read by the UI.
struct ScreenTelemetry
{
    std::array<std::atomic<float>, 3> grDb {};          // gain reduction per band now (dB, positive)
    std::atomic<float> engaged { 1.0f }, boost { 0.0f };
    std::atomic<float> outPeak { 0.0f };                 // peak since the UI last read it
    std::atomic<double> lastBlockMs { -1.0e9 };          // when audio last ran

    // The last kScope samples in and out, copied at the end of each block when the UI isn't reading.
    juce::SpinLock scopeLock;
    std::array<float, dyt::SculptorDSP::kScope> scopeIn {}, scopeOut {};
};

class SculptorProcessor : public juce::AudioProcessor
{
public:
    SculptorProcessor();
    ~SculptorProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Sculptor"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.3; }   // the slowest release

    // Starter tones (the step-2 starting settings)
    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentProgram); }
    int getChosenProgram() const { return currentProgram; }   // -1 = none picked yet
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    static juce::String getStarterBlurb (int index);

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ── For the UI ───────────────────────────────────────────────────────────
    juce::AudioProcessorValueTreeState apvts;
    ScreenTelemetry telemetry;
    std::atomic<int> screenView { 0 };     // 0 = auto (follows the knob you touch), 1 wave, 2 EQ, 3 squeeze

    bool isEngaged() const noexcept { return engageParam->load() > 0.5f; }
    bool isBoosted() const noexcept { return boostParam->load() > 0.5f; }
    float knob (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    LicenceManager& getLicence() { return *licence; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::StringArray screenViews();

    // Test hooks
    const dyt::SculptorDSP& engineForTesting (int ch = 0) const { return engines[(size_t) ch]; }

private:
    void applyParameters();

    std::array<dyt::SculptorDSP, 2> engines;
    int numEngines = 0;

    std::atomic<float>* squeezeParam = nullptr;
    std::atomic<float>* attackParam = nullptr;
    std::atomic<float>* blendParam = nullptr;
    std::atomic<float>* levelParam = nullptr;
    std::atomic<float>* lowParam = nullptr;
    std::atomic<float>* midParam = nullptr;
    std::atomic<float>* highParam = nullptr;
    std::atomic<float>* engageParam = nullptr;
    std::atomic<float>* boostParam = nullptr;

    int currentProgram = -1;

    // After the trial: the pedal drops out (dry) for the last 4 s of every minute.
    juce::SharedResourcePointer<LicenceManager> licence;
    juce::int64 samplesPlayed = 0;
    double currentSampleRate = 48000.0;
    bool inDemoPause() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SculptorProcessor)
};
