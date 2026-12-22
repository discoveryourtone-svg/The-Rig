#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "AmpEngine.h"

namespace ParamID
{
    inline constexpr const char* volume  = "volume";
    inline constexpr const char* bass    = "bass";
    inline constexpr const char* middle  = "middle";
    inline constexpr const char* treble  = "treble";
    inline constexpr const char* cabinet = "cabinet";
    inline constexpr const char* power   = "power";
}

class PowerhouseProcessor : public juce::AudioProcessor
{
public:
    PowerhouseProcessor();
    ~PowerhouseProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Powerhouse"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // For the interface
    float getOutputRmsDb() const noexcept { return isPoweredOn() ? engine.getOutputRmsDb() : -100.0f; }
    bool  isPoweredOn() const noexcept { return powerParam != nullptr && powerParam->load() >= 0.5f; }
    float getVolume() const noexcept { return volumeParam != nullptr ? volumeParam->load() : 7.0f; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    AmpEngine engine;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 4096 };
    juce::AudioBuffer<float> dryBuffer;
    juce::SmoothedValue<float> wetMix;

    std::atomic<float>* volumeParam  = nullptr;
    std::atomic<float>* bassParam    = nullptr;
    std::atomic<float>* middleParam  = nullptr;
    std::atomic<float>* trebleParam  = nullptr;
    std::atomic<float>* cabinetParam = nullptr;
    std::atomic<float>* powerParam   = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PowerhouseProcessor)
};
