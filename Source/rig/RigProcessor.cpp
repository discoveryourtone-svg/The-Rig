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
    cabSwitch = findParam (powerhouse, "cabinet");
    for (auto& b : blocks) for (auto* p : b->getParameters()) p->addListener (this);
}

RigProcessor::~RigProcessor()
{
    for (auto& b : blocks) for (auto* p : b->getParameters()) p->removeListener (this);
}

bool RigProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void RigProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    samplesPerBlock = maxBlock = jmax (1, samplesPerBlock);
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
    for (auto& c : cleanLimiters) c.prepare (sampleRate);
    latency += cleanLimiters[0].latency();   // the clean limiter's 1 ms look-ahead
    setLatencySamples (latency);

    work.setSize (2, samplesPerBlock, false, false, true);
    noCab.setSize (2, samplesPerBlock, false, false, true);
    bypassDelay.prepare ({ sampleRate, (uint32) samplesPerBlock, 2 });
    bypassDelay.setMaximumDelayInSamples (latency + 1);
    bypassDelay.setDelay ((float) latency);
    cabMix.reset (sampleRate, 0.02);   cabMix.setCurrentAndTargetValue (cabSwitch->getValue() >= 0.5f ? 1.0f : 0.0f);
    muteGain.reset (sampleRate, 0.02); muteGain.setCurrentAndTargetValue (tunerOpen.load() && muteParam->load() >= 0.5f ? 0.0f : 1.0f);
    limiter.prepare ({ sampleRate, (uint32) samplesPerBlock, 2 });
    limiter.setThreshold (-0.5f);
    limiter.setRelease (60.0f);
    for (auto& w : cleanWork) w.setSize (2, samplesPerBlock, false, false, true);
    for (int m = 0; m < numLimiterModes; ++m) { limiterMix[(size_t) m].reset (sampleRate, 0.02); limiterMix[(size_t) m].setCurrentAndTargetValue (m == limiterMode.load() ? 1.0f : 0.0f); }
    currentDelay.prepare ({ sampleRate, (uint32) samplesPerBlock, 2 });
    currentDelay.setMaximumDelayInSamples (cleanLimiters[0].latency() + 1);
    currentDelay.setDelay ((float) cleanLimiters[0].latency());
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

//==============================================================================
// Hosts promise a largest block size in prepareToPlay, but some send more. The pedals' memory is
// sized for the promise, so anything longer is played in pieces.
template <typename Fn> void RigProcessor::inChunks (AudioBuffer<float>& buffer, Fn&& fn)
{
    for (int pos = 0, n = buffer.getNumSamples(); pos < n; pos += maxBlock)
    {
        AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, jmin (maxBlock, n - pos));
        fn (part);
    }
}

void RigProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    inChunks (buffer, [&] (AudioBuffer<float>& part) { processChunk (part, midi); });
}

void RigProcessor::takeInput (const AudioBuffer<float>& buffer)
{
    // A mono input feeds both sides. A broken sample from another plugin (not a number, or absurdly
    // loud) would get stuck in the filters and echoes for good, so it stops here.
    const int n = buffer.getNumSamples(), inCh = getTotalNumInputChannels();
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* src = buffer.getReadPointer (jmin (ch, jmax (0, inCh - 1)));
        auto* dst = work.getWritePointer (ch);
        for (int i = 0; i < n; ++i) dst[i] = std::isfinite (src[i]) ? jlimit (-16.0f, 16.0f, src[i]) : 0.0f;
    }
}

void RigProcessor::sendOutput (AudioBuffer<float>& from, AudioBuffer<float>& to) const
{
    const int n = to.getNumSamples(), outCh = getTotalNumOutputChannels();
    if (outCh == 1) { to.copyFrom (0, 0, from, 0, 0, n); to.addFrom (0, 0, from, 1, 0, n); to.applyGain (0, 0, n, 0.5f); }
    else for (int ch = 0; ch < outCh; ++ch) to.copyFrom (ch, 0, from, jmin (ch, 1), 0, n);
}

// The DAW's own bypass button: the plain guitar, held back by the rig's latency so it stays in time.
void RigProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    inChunks (buffer, [this] (AudioBuffer<float>& part)
    {
        takeInput (part);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = work.getWritePointer (ch);
            for (int i = 0; i < part.getNumSamples(); ++i) { bypassDelay.pushSample (ch, d[i]); d[i] = bypassDelay.popSample (ch); }
        }
        sendOutput (work, part);
    });
}

void RigProcessor::processChunk (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    const int n = buffer.getNumSamples();

    // 1. Guitar in, as stereo for the chain.
    takeInput (buffer);
    for (int ch = 0; ch < 2; ++ch)   // keeps the DAW's bypass ready to take over
    {
        const auto* d = work.getReadPointer (ch);
        for (int i = 0; i < n; ++i) { bypassDelay.pushSample (ch, d[i]); bypassDelay.popSample (ch); }
    }
    inGain.setTargetValue (Decibels::decibelsToGain (inParam->load()));
    { const float g0 = inGain.getCurrentValue(); const float g1 = inGain.skip (n); work.applyGainRamp (0, n, g0, g1); }

    float inPeak = work.getMagnitude (0, 0, n);
    inLevel.store (jmax (inPeak, inLevel.load() * std::pow (meterFall, (float) n)));
    tuner.push (work.getReadPointer (0), n);

    // 2. Noise gate (off at the bottom of its range). Switched off while closed, it opens smoothly first.
    const float thr = gateParam->load();
    const bool gateOn = thr > -89.5f;
    if (gateOn || gateGain < 0.9999f)
    {
        const float thrLin = Decibels::decibelsToGain (thr);
        auto* l = work.getWritePointer (0); auto* r = work.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float x = jmax (std::abs (l[i]), std::abs (r[i]));
            gateEnv = x > gateEnv ? x : gateEnv * gateRel + x * (1.0f - gateRel);
            const float below = gateEnv / thrLin;
            const float target = ! gateOn || below >= 1.0f ? 1.0f : below * below * below;
            gateGain = target > gateGain ? target + (gateGain - target) * gateAtt : target + (gateGain - target) * gateRel;
            l[i] *= gateGain; r[i] *= gateGain;
        }
    }
    else { gateGain = 1.0f; gateEnv = 0.0f; }

    // 3. The pedals, the amp and the cab, in order. Each one handles its own footswitch.
    AudioBuffer<float> chain (work.getArrayOfWritePointers(), 2, n);
    for (int b = 0; b < numBlocks; ++b)
    {
        auto& block = *blocks[(size_t) b];
        block.setPlayHead (getPlayHead());
        if (b != cabinet) { block.processBlock (chain, midi); continue; }

        // the amp's CABINET switch: a short fade between the raw amp and the cab
        const float want = cabSwitch->getValue() >= 0.5f ? 1.0f : 0.0f;
        const bool wasOff = ! cabMix.isSmoothing() && cabMix.getCurrentValue() <= 0.0f;
        if (wasOff && want <= 0.0f) { cabWarm = 0; continue; }
        if (wasOff && cabWarm == 0) block.reset();
        // switched on: the cab listens for 10 ms before you hear it, so it doesn't start from a standstill
        const bool warming = wasOff && cabWarm < (int) (getSampleRate() * 0.01);
        if (warming) cabWarm += n; else cabMix.setTargetValue (want);
        const bool fading = warming || cabMix.isSmoothing();
        if (fading) for (int ch = 0; ch < 2; ++ch) noCab.copyFrom (ch, 0, chain, ch, 0, n);
        block.processBlock (chain, midi);
        if (fading)
            for (int i = 0; i < n; ++i)
            {
                const float m = cabMix.getNextValue();   // stays at 0 while warming
                for (int ch = 0; ch < 2; ++ch) { auto* d = chain.getWritePointer (ch); const float raw = noCab.getSample (ch, i); d[i] = raw + (d[i] - raw) * m; }
            }
    }

    // 4. Output level, then a safety limiter so nothing leaves the rig past full scale.
    outGain.setTargetValue (Decibels::decibelsToGain (outParam->load()));
    { const float g0 = outGain.getCurrentValue(); const float g1 = outGain.skip (n); chain.applyGainRamp (0, n, g0, g1); }
    // Test build: all three limiters run all the time, and the button fades between them.
    for (int c = 0; c < 2; ++c)
    {
        auto& w = cleanWork[(size_t) c];
        for (int ch = 0; ch < 2; ++ch) w.copyFrom (ch, 0, chain, ch, 0, n);
        cleanLimiters[(size_t) c].process (w.getWritePointer (0), w.getWritePointer (1), n, Decibels::decibelsToGain (c == 0 ? sameVolumeDb : moreRoomDb));
    }
    dsp::AudioBlock<float> blk (chain);
    limiter.process (dsp::ProcessContextReplacing<float> (blk));
    for (int m = 0; m < numLimiterModes; ++m) limiterMix[(size_t) m].setTargetValue (m == limiterMode.load() ? 1.0f : 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const float a = limiterMix[0].getNextValue(), b = limiterMix[1].getNextValue(), c = limiterMix[2].getNextValue();
        for (int ch = 0; ch < 2; ++ch)
        {
            currentDelay.pushSample (ch, chain.getSample (ch, i));
            chain.setSample (ch, i, a * currentDelay.popSample (ch) + b * cleanWork[0].getSample (ch, i) + c * cleanWork[1].getSample (ch, i));
        }
    }

    muteGain.setTargetValue (tunerOpen.load() && muteParam->load() >= 0.5f ? 0.0f : 1.0f);
    if (muteGain.isSmoothing()) muteGain.applyGain (chain, n);
    else if (muteGain.getCurrentValue() <= 0.0f) chain.clear();

    outLevel.store (jmax (chain.getMagnitude (0, n), outLevel.load() * std::pow (meterFall, (float) n)));
    sendOutput (chain, buffer);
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
    loading.store (true);   // the DAW is loading: these changes aren't yours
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
    loading.store (false);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RigProcessor();
}
