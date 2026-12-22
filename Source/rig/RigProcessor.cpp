#include "RigProcessor.h"
#include "RigEditor.h"
#include "Blocks.h"

using namespace juce;

const char* RigProcessor::blockName (int b)
{
    static const char* n[] = { "The Sculptor", "The Engine", "The Powerhouse", "The Cabinet", "The Hypnotist", "The Alchemist" };
    return n[jlimit (0, numBlocks - 1, b)];
}

const char* RigProcessor::blockJob (int b)
{
    static const char* j[] = { "SHAPE", "DRIVE", "AMP", "SPEAKERS", "MOVEMENT", "SPACE" };
    return j[jlimit (0, numBlocks - 1, b)];
}

AudioProcessorValueTreeState::ParameterLayout RigProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = [] (float v, int) { return String (v, 1) + " dB"; };
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { RigID::input, 1 }, "Input",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (dB)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { RigID::gate, 1 }, "Noise gate",
        NormalisableRange<float> (-90.0f, -30.0f, 0.5f), -90.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v <= -89.5f ? String ("Off") : String (v, 0) + " dB"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { RigID::output, 1 }, "Output",
        NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (dB)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { RigID::tunerMute, 1 }, "Mute while tuning", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { RigID::reference, 1 }, "Tuner reference",
        NormalisableRange<float> (430.0f, 450.0f, 1.0f), 440.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "A = " + String ((int) v) + " Hz"; })));
    return l;
}

RigProcessor::RigProcessor()
    : AudioProcessor (BusesProperties().withInput ("Guitar", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TheRig", createLayout())
{
    blocks[sculptor]   = rig_sculptor::make();
    blocks[engine]     = rig_engine::make();
    blocks[powerhouse] = rig_powerhouse::make();
    blocks[cabinet]    = rig_cabinet::make();
    blocks[hypnotist]  = rig_hypnotist::make();
    blocks[alchemist]  = rig_alchemist::make();

    inParam   = apvts.getRawParameterValue (RigID::input);
    gateParam = apvts.getRawParameterValue (RigID::gate);
    outParam  = apvts.getRawParameterValue (RigID::output);
    muteParam = apvts.getRawParameterValue (RigID::tunerMute);
    refParam  = apvts.getRawParameterValue (RigID::reference);
}

RigProcessor::~RigProcessor() = default;

bool RigProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void RigProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    int latency = 0;
    for (auto& b : blocks)
    {
        BusesLayout stereo;
        stereo.inputBuses.add (AudioChannelSet::stereo());
        stereo.outputBuses.add (AudioChannelSet::stereo());
        b->setBusesLayout (stereo);
        b->setRateAndBufferSizeDetails (sampleRate, samplesPerBlock);
        b->prepareToPlay (sampleRate, samplesPerBlock);
        latency += b->getLatencySamples();
    }
    setLatencySamples (latency);

    work.setSize (2, samplesPerBlock, false, false, true);
    limiter.prepare ({ sampleRate, (uint32) samplesPerBlock, 2 });
    limiter.setThreshold (-0.5f);
    limiter.setRelease (60.0f);
    inGain.reset (sampleRate, 0.03);  inGain.setCurrentAndTargetValue (Decibels::decibelsToGain (inParam->load()));
    outGain.reset (sampleRate, 0.03); outGain.setCurrentAndTargetValue (Decibels::decibelsToGain (outParam->load()));
    gateAtt = std::exp (-1.0f / (0.002f * (float) sampleRate));
    gateRel = std::exp (-1.0f / (0.120f * (float) sampleRate));
    meterFall = std::exp (-1.0f / (0.25f * (float) sampleRate));
    gateEnv = 0.0f; gateGain = 1.0f;
    tuner.prepare (sampleRate);
}

void RigProcessor::releaseResources()
{
    for (auto& b : blocks) b->releaseResources();
}

AudioProcessorParameter* RigProcessor::findParam (int block, const String& id) const
{
    for (auto* p : blocks[(size_t) block]->getParameters())
        if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (w->paramID == id) return p;
    return nullptr;
}

float RigProcessor::paramValue (int block, const String& id, float fallback) const
{
    if (auto* p = findParam (block, id))
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
            return r->convertFrom0to1 (p->getValue());
    return fallback;
}

bool RigProcessor::isBlockOn (int b) const
{
    switch (b)
    {
        case sculptor:   return paramValue (b, "engage", 1.0f) >= 0.5f;
        case powerhouse: return paramValue (b, "power", 1.0f) >= 0.5f;
        case cabinet:    return paramValue (powerhouse, "cabinet", 1.0f) >= 0.5f && paramValue (b, "bypass", 0.0f) < 0.5f;
        default:         return paramValue (b, "bypass", 0.0f) < 0.5f;
    }
}

int RigProcessor::selectedCab() const
{
    return roundToInt (paramValue (cabinet, "cab", 1.0f));
}

void RigProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (work.getNumSamples() < n) work.setSize (2, n, false, false, true);

    // 1. Guitar in, as stereo for the chain (a mono input feeds both sides).
    inGain.setTargetValue (Decibels::decibelsToGain (inParam->load()));
    for (int ch = 0; ch < 2; ++ch)
        work.copyFrom (ch, 0, buffer, jmin (ch, jmax (0, inCh - 1)), 0, n);
    { const float g0 = inGain.getCurrentValue(); const float g1 = inGain.skip (n); work.applyGainRamp (0, n, g0, g1); }

    float inPeak = work.getMagnitude (0, 0, n);
    inLevel.store (jmax (inPeak, inLevel.load() * std::pow (meterFall, (float) n)));
    tuner.push (work.getReadPointer (0), n);

    // 2. Noise gate (off at the bottom of its range).
    const float thr = gateParam->load();
    if (thr > -89.5f)
    {
        const float thrLin = Decibels::decibelsToGain (thr);
        auto* l = work.getWritePointer (0); auto* r = work.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float x = jmax (std::abs (l[i]), std::abs (r[i]));
            gateEnv = x > gateEnv ? x : gateEnv * gateRel + x * (1.0f - gateRel);
            const float target = gateEnv >= thrLin ? 1.0f : jlimit (0.0f, 1.0f, std::pow (gateEnv / thrLin, 3.0f));
            gateGain = target > gateGain ? target + (gateGain - target) * gateAtt : target + (gateGain - target) * gateRel;
            l[i] *= gateGain; r[i] *= gateGain;
        }
    }

    // 3. The pedals, the amp and the cab, in order. Each one handles its own footswitch.
    AudioBuffer<float> chain (work.getArrayOfWritePointers(), 2, n);
    const bool cabOn = paramValue (powerhouse, "cabinet", 1.0f) >= 0.5f;
    for (int b = 0; b < numBlocks; ++b)
    {
        if (b == cabinet && ! cabOn) continue;   // the amp's CABINET switch
        blocks[(size_t) b]->setPlayHead (getPlayHead());
        blocks[(size_t) b]->processBlock (chain, midi);
    }

    // 4. Output level, then a safety limiter so nothing leaves the rig past full scale.
    outGain.setTargetValue (Decibels::decibelsToGain (outParam->load()));
    { const float g0 = outGain.getCurrentValue(); const float g1 = outGain.skip (n); chain.applyGainRamp (0, n, g0, g1); }
    dsp::AudioBlock<float> blk (chain);
    limiter.process (dsp::ProcessContextReplacing<float> (blk));

    if (tunerOpen.load() && muteParam->load() >= 0.5f)
        chain.clear();

    outLevel.store (jmax (chain.getMagnitude (0, n), outLevel.load() * std::pow (meterFall, (float) n)));

    for (int ch = 0; ch < outCh; ++ch)
    {
        if (outCh == 1) { buffer.copyFrom (0, 0, chain, 0, 0, n); buffer.addFrom (0, 0, chain, 1, 0, n); buffer.applyGain (0, 0, n, 0.5f); }
        else buffer.copyFrom (ch, 0, chain, jmin (ch, 1), 0, n);
    }
}

AudioProcessorEditor* RigProcessor::createEditor()
{
    return new RigEditor (*this);
}

void RigProcessor::getStateInformation (MemoryBlock& dest)
{
    ValueTree state ("TheRig");
    state.setProperty ("version", 1, nullptr);
    state.appendChild (apvts.copyState(), nullptr);
    for (int b = 0; b < numBlocks; ++b)
    {
        MemoryBlock mb; blocks[(size_t) b]->getStateInformation (mb);
        ValueTree t ("Block"); t.setProperty ("index", b, nullptr); t.setProperty ("state", mb.toBase64Encoding(), nullptr);
        state.appendChild (t, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void RigProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = ValueTree::fromXml (*xml);
    if (! state.hasType ("TheRig")) return;
    auto rigParams = state.getChildWithName (apvts.state.getType());
    if (rigParams.isValid()) apvts.replaceState (rigParams);
    for (auto t : state)
        if (t.hasType ("Block"))
        {
            const int b = t["index"];
            MemoryBlock mb;
            if (isPositiveAndBelow (b, (int) numBlocks) && mb.fromBase64Encoding (t["state"].toString()))
                blocks[(size_t) b]->setStateInformation (mb.getData(), (int) mb.getSize());
        }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RigProcessor();
}
