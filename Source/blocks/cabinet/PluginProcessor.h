#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "CabEngine.h"

namespace ParamID
{
    inline constexpr const char* cab     = "cab";
    inline constexpr const char* micPos  = "micPos";
    inline constexpr const char* micDist = "micDist";
    inline constexpr const char* micType = "micType";
    inline constexpr const char* lowCut  = "lowCut";
    inline constexpr const char* highCut = "highCut";
    inline constexpr const char* room    = "room";
    inline constexpr const char* output  = "output";
    inline constexpr const char* bypass  = "bypass";
}

class CabinetProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster       // tells the UI when your own IR changes
{
public:
    CabinetProcessor();
    ~CabinetProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }   // drops the old tail, so switching back on starts clean
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Cabinet"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ── For the UI (message thread) ─────────────────────────────────────────
    CabEngine::Settings currentSettings() const;
    bool isEngaged() const noexcept { return bypassParam->load() < 0.5f; }

    // Your own IR. Kept inside the session, so it still works if the file moves.
    juce::String loadUserIR (const juce::File&);      // returns an error, or empty on success
    void clearUserIR();
    // Safe from any thread: hosts may save or restore state off the message thread.
    std::shared_ptr<const CabLibrary::IR> getUserIR() const { const juce::ScopedLock sl (irLock); return userIR; }
    juce::String getUserIRName() const { const juce::ScopedLock sl (irLock); return userIRName; }

    bool getLearnMode() const { return apvts.state.getProperty ("learn", true); }
    void setLearnMode (bool on) { apvts.state.setProperty ("learn", on, nullptr); }

private:
    void installUserIR (CabLibrary::IR, const juce::String& name);

    CabEngine engine;
    mutable juce::CriticalSection irLock;
    std::shared_ptr<const CabLibrary::IR> userIR;
    juce::String userIRName;

    juce::AudioBuffer<float> dryBuffer;
    juce::SmoothedValue<float> wetMix;

    std::atomic<float>* cabParam     = nullptr;
    std::atomic<float>* micPosParam  = nullptr;
    std::atomic<float>* micDistParam = nullptr;
    std::atomic<float>* micTypeParam = nullptr;
    std::atomic<float>* lowCutParam  = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* roomParam    = nullptr;
    std::atomic<float>* outputParam  = nullptr;
    std::atomic<float>* bypassParam  = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabinetProcessor)
};
