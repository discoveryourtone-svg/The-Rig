#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout PowerhouseProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto oneDecimal = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (v, 1); });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::volume, 1 }, "Volume",
                                                       NormalisableRange<float> (1.0f, 11.0f, 0.01f), 7.0f, oneDecimal));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::bass, 1 }, "Bass",
                                                       NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f, oneDecimal));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::middle, 1 }, "Middle",
                                                       NormalisableRange<float> (0.0f, 10.0f, 0.01f), 6.0f, oneDecimal));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::treble, 1 }, "Treble",
                                                       NormalisableRange<float> (0.0f, 10.0f, 0.01f), 6.0f, oneDecimal));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::cabinet, 1 }, "Cabinet", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::power, 1 }, "Power", true));
    return layout;
}

PowerhouseProcessor::PowerhouseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PowerhouseState", createLayout())
{
    volumeParam  = apvts.getRawParameterValue (ParamID::volume);
    bassParam    = apvts.getRawParameterValue (ParamID::bass);
    middleParam  = apvts.getRawParameterValue (ParamID::middle);
    trebleParam  = apvts.getRawParameterValue (ParamID::treble);
    cabinetParam = apvts.getRawParameterValue (ParamID::cabinet);
    powerParam   = apvts.getRawParameterValue (ParamID::power);
}

bool PowerhouseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    if (in.isDisabled()) return false;
    return in == out || (in == AudioChannelSet::mono() && out == AudioChannelSet::stereo());
}

void PowerhouseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numCh = jmax (getTotalNumInputChannels(), getTotalNumOutputChannels());
    engine.setVolume (volumeParam->load());
    engine.setTone (bassParam->load(), middleParam->load(), trebleParam->load());
    engine.setCabinet (false);   // The Rig: the Cabinet block is the cab
    engine.prepare (sampleRate, samplesPerBlock, numCh);

    const int latency = engine.getLatencySamples();
    setLatencySamples (latency);

    dsp::ProcessSpec spec { sampleRate, (uint32) samplesPerBlock, (uint32) numCh };
    dryDelay.prepare (spec);
    dryDelay.setMaximumDelayInSamples (jmax (64, latency + 1));
    dryDelay.setDelay ((float) latency);
    dryBuffer.setSize (numCh, samplesPerBlock, false, true, true);

    wetMix.reset (sampleRate, 0.02);
    wetMix.setCurrentAndTargetValue (isPoweredOn() ? 1.0f : 0.0f);
}

void PowerhouseProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    // Mono in, stereo out: copy the guitar to both sides first.
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);
    for (int ch = jmax (numIn, numOut == 2 && numIn == 1 ? 2 : numIn); ch < numOut; ++ch)
        buffer.clear (ch, 0, n);

    const int numCh = jmin (buffer.getNumChannels(), dryBuffer.getNumChannels());
    if (dryBuffer.getNumSamples() < n)
        dryBuffer.setSize (dryBuffer.getNumChannels(), n, false, false, true);

    // Keep a latency-aligned dry copy for the Power switch.
    for (int ch = 0; ch < numCh; ++ch)
    {
        const auto* src = buffer.getReadPointer (ch);
        auto* dst = dryBuffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            dryDelay.pushSample (ch, src[i]);
            dst[i] = dryDelay.popSample (ch);
        }
    }

    engine.setVolume (volumeParam->load());
    engine.setTone (bassParam->load(), middleParam->load(), trebleParam->load());
    engine.setCabinet (false);   // The Rig: the Cabinet block is the cab
    wetMix.setTargetValue (isPoweredOn() ? 1.0f : 0.0f);

    const bool fullyOff = ! wetMix.isSmoothing() && wetMix.getTargetValue() < 0.5f;
    if (fullyOff)
    {
        for (int ch = 0; ch < numCh; ++ch)
            buffer.copyFrom (ch, 0, dryBuffer, ch, 0, n);
        engine.reset();
        return;
    }

    engine.process (buffer);

    if (wetMix.isSmoothing() || wetMix.getTargetValue() < 0.5f)
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = wetMix.getNextValue();
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* d = buffer.getWritePointer (ch);
                d[i] = dryBuffer.getSample (ch, i) + (d[i] - dryBuffer.getSample (ch, i)) * w;
            }
        }
    }
}

void PowerhouseProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PowerhouseProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* PowerhouseProcessor::createEditor()
{
    return new PowerhouseEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PowerhouseProcessor();
}
