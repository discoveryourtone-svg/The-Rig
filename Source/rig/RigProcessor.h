#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "Tuner.h"

// ─────────────────────────────────────────────────────────────────────────────
//  The Rig: the four DYT pedals, The Powerhouse and The Cabinet in one plugin.
//
//  guitar ─ input ─ gate ─ Sculptor ─ Engine ─ Powerhouse ─ Cabinet ─ Hypnotist
//                                                          ─ Alchemist ─ output ─ safety limiter
//
//  Each block is the pedal's own processor and its own screen, unchanged apart
//  from the licence (one licence for the Rig). The tuner listens to the guitar
//  before anything else touches it.
// ─────────────────────────────────────────────────────────────────────────────

namespace RigID
{
    inline constexpr const char* input     = "input";
    inline constexpr const char* gate      = "gate";
    inline constexpr const char* output    = "output";
    inline constexpr const char* tunerMute = "tunerMute";
    inline constexpr const char* reference = "reference";
}

class RigProcessor : public juce::AudioProcessor
{
public:
    enum Block { sculptor = 0, engine, powerhouse, cabinet, hypnotist, alchemist, numBlocks };
    static const char* blockName (int b);   // "The Sculptor" ...
    static const char* blockJob (int b);    // "SHAPE" ...

    RigProcessor();
    ~RigProcessor() override;

    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Rig"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }   // the cathedral reverb

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "The Rig"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessor& getBlock (int b) { return *blocks[(size_t) b]; }
    // On/off as each pedal's own footswitch has it (the cab follows the amp's CABINET switch).
    bool isBlockOn (int b) const;
    int  selectedCab() const;     // the Cabinet block's cab choice (CabLibrary index)

    juce::AudioProcessorValueTreeState apvts;
    Tuner tuner;
    std::atomic<bool> tunerOpen { false };
    std::atomic<float> inLevel { 0.0f }, outLevel { 0.0f };   // peak, linear, for the meters

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorParameter* findParam (int block, const juce::String& id) const;
    float paramValue (int block, const juce::String& id, float fallback) const;

    std::array<std::unique_ptr<juce::AudioProcessor>, numBlocks> blocks;
    juce::AudioBuffer<float> work;
    juce::dsp::Limiter<float> limiter;
    juce::SmoothedValue<float> inGain, outGain;
    float gateEnv = 0.0f, gateGain = 1.0f, gateAtt = 0.0f, gateRel = 0.0f, meterFall = 0.0f;
    std::atomic<float>* inParam = nullptr; std::atomic<float>* gateParam = nullptr;
    std::atomic<float>* outParam = nullptr; std::atomic<float>* muteParam = nullptr;
    std::atomic<float>* refParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigProcessor)
};
