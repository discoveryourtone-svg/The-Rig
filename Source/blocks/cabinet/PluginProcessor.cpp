#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout CabinetProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto hz = AudioParameterFloatAttributes().withLabel ("Hz")
                  .withStringFromValueFunction ([] (float v, int)
                  {
                      return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz";
                  });
    auto percent = AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
    auto position = AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([] (float v, int)
                  {
                      return v < 0.34f ? "Centre" : v < 0.67f ? "Halfway" : "Edge";
                  });
    auto db = AudioParameterFloatAttributes().withLabel ("dB")
                  .withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; });

    NormalisableRange<float> lowCutRange (20.0f, 400.0f, 1.0f);
    lowCutRange.setSkewForCentre (90.0f);
    NormalisableRange<float> highCutRange (2000.0f, 20000.0f, 10.0f);
    highCutRange.setSkewForCentre (7000.0f);

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::cab, 1 }, "Cab",
                                                         CabLibrary::names(), CabLibrary::twoTwelve));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::micPos, 1 }, "Mic Position",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.45f, position));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::micDist, 1 }, "Mic Distance",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.2f, percent));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::micType, 1 }, "Mic Type",
                                                         StringArray { "Dynamic", "Ribbon" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::lowCut, 1 }, "Low Cut",
                                                        lowCutRange, 80.0f, hz));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::highCut, 1 }, "High Cut",
                                                        highCutRange, 8000.0f, hz));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::room, 1 }, "Room",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.15f, percent));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::output, 1 }, "Output",
                                                        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamID::bypass, 1 }, "Bypass", false));

    return { p.begin(), p.end() };
}

//==============================================================================
CabinetProcessor::CabinetProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TheCabinet", createLayout())
{
    cabParam     = apvts.getRawParameterValue (ParamID::cab);
    micPosParam  = apvts.getRawParameterValue (ParamID::micPos);
    micDistParam = apvts.getRawParameterValue (ParamID::micDist);
    micTypeParam = apvts.getRawParameterValue (ParamID::micType);
    lowCutParam  = apvts.getRawParameterValue (ParamID::lowCut);
    highCutParam = apvts.getRawParameterValue (ParamID::highCut);
    roomParam    = apvts.getRawParameterValue (ParamID::room);
    outputParam  = apvts.getRawParameterValue (ParamID::output);
    bypassParam  = apvts.getRawParameterValue (ParamID::bypass);

    CabLibrary::positionTiltDb (0);   // analyse the bundled IRs now, never on the audio thread
    engine.requestBuiltInCab ((int) cabParam->load() < CabLibrary::numBuiltIn ? (int) cabParam->load() : CabLibrary::twoTwelve);
}

CabinetProcessor::~CabinetProcessor() = default;

bool CabinetProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    // Guitar in mono, cab out in mono or stereo (the room is stereo).
    return in == out || (in == AudioChannelSet::mono() && out == AudioChannelSet::stereo());
}

CabEngine::Settings CabinetProcessor::currentSettings() const
{
    CabEngine::Settings s;
    s.cab       = (int) cabParam->load();
    s.micPos    = micPosParam->load();
    s.micDist   = micDistParam->load();
    s.ribbon    = micTypeParam->load() > 0.5f;
    s.lowCutHz  = lowCutParam->load();
    s.highCutHz = highCutParam->load();
    s.room      = roomParam->load();
    s.outputDb  = outputParam->load();
    return s;
}

//==============================================================================
void CabinetProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numCh = getTotalNumOutputChannels();
    engine.setSettings (currentSettings());
    engine.prepare ({ sampleRate, (uint32) samplesPerBlock, (uint32) numCh });
    setLatencySamples (0);

    dryBuffer.setSize (numCh, samplesPerBlock);
    wetMix.reset (sampleRate, 0.02);
    wetMix.setCurrentAndTargetValue (isEngaged() ? 1.0f : 0.0f);
}

void CabinetProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    // Mono guitar into a stereo output: copy it across before the (stereo) room.
    if (numIn == 1 && numOut > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
    else
        for (int ch = numIn; ch < numOut; ++ch)
            buffer.clear (ch, 0, numSamples);

    const auto s = currentSettings();
    engine.setSettings (s);
    engine.applyPendingLoads();   // also while bypassed, so the cab is ready when switched on
    if (isEngaged() && ! wetMix.isSmoothing() && wetMix.getCurrentValue() <= 0.0f)
        engine.reset();   // coming back on: don't replay what was ringing when it went off
    wetMix.setTargetValue (isEngaged() ? 1.0f : 0.0f);

    const int numCh = jmin (buffer.getNumChannels(), numOut);
    if (dryBuffer.getNumSamples() < numSamples)
        dryBuffer.setSize (numCh, numSamples, false, false, true);
    for (int ch = 0; ch < numCh; ++ch)
        dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    if (! wetMix.isSmoothing() && wetMix.getTargetValue() <= 0.0f)
        return;   // fully bypassed: the dry signal is already in the buffer

    engine.process (buffer);

    if (! wetMix.isSmoothing() && wetMix.getTargetValue() >= 1.0f)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        const float w = wetMix.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
            buffer.setSample (ch, i, w * buffer.getSample (ch, i) + (1.0f - w) * dryBuffer.getSample (ch, i));
    }
}

//==============================================================================
String CabinetProcessor::loadUserIR (const File& f)
{
    String error;
    auto ir = CabLibrary::readUserIR (f, error);
    if (error.isNotEmpty()) return error;
    installUserIR (std::move (ir), f.getFileName());

    if (auto* prm = apvts.getParameter (ParamID::cab))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) CabLibrary::ownIR));
    return {};
}

void CabinetProcessor::installUserIR (CabLibrary::IR ir, const String& name)
{
    auto shared = std::make_shared<const CabLibrary::IR> (std::move (ir));
    engine.requestUserIR (*shared);
    {
        const ScopedLock sl (irLock);
        userIR = std::move (shared);
        userIRName = name;
    }
    sendChangeMessage();
}

void CabinetProcessor::clearUserIR()
{
    {
        const ScopedLock sl (irLock);
        userIR.reset();
        userIRName = {};
    }
    engine.requestClearUserIR();
    sendChangeMessage();
}

//==============================================================================
AudioProcessorParameter* CabinetProcessor::getBypassParameter() const
{
    return apvts.getParameter (ParamID::bypass);
}

void CabinetProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (const auto ir = getUserIR())
    {
        state.setProperty ("userIR", CabLibrary::toWav (*ir).toBase64Encoding(), nullptr);
        state.setProperty ("userIRName", getUserIRName(), nullptr);
    }
    else
    {
        state.removeProperty ("userIR", nullptr);
        state.removeProperty ("userIRName", nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void CabinetProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = ValueTree::fromXml (*xml);
    const auto b64 = tree.getProperty ("userIR").toString();
    const auto name = tree.getProperty ("userIRName").toString();
    tree.removeProperty ("userIR", nullptr);
    tree.removeProperty ("userIRName", nullptr);
    apvts.replaceState (tree);

    if (b64.isNotEmpty())
    {
        MemoryBlock mb;
        String error;
        if (mb.fromBase64Encoding (b64))
        {
            auto ir = CabLibrary::readUserIR (mb, error);
            if (error.isEmpty()) installUserIR (std::move (ir), name);
        }
    }
    else if (getUserIR() != nullptr)
    {
        clearUserIR();
    }

    const int cab = (int) cabParam->load();
    if (cab < CabLibrary::numBuiltIn)
        engine.requestBuiltInCab (cab);
}

AudioProcessorEditor* CabinetProcessor::createEditor()
{
    return new CabinetEditor (*this);
}

#ifndef CAB_STANDALONE_TOOL
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CabinetProcessor();
}
#endif
