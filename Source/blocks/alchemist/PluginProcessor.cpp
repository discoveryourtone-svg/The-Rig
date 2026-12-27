#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iterator>

namespace
{
    struct StarterTone { const char* name; bool warm; float ms, feedback, mix, space, verb; };

    // Each one maps to a lesson moment in Jump Start Guitarist. Values: ms, %, %, 0..1, %.
    const StarterTone kStarterTones[] =
    {
        { "Starter: Slapback",              false, 110.0f, 10.0f, 45.0f, 0.00f,  0.0f },
        { "Starter: Dotted-Eighth Sparkle", false, 375.0f, 40.0f, 40.0f, 0.00f, 25.0f },
        { "Starter: Tape-Style Quarter",    true,  500.0f, 45.0f, 45.0f, 0.25f, 20.0f },
        { "Starter: Big Ambient",           true,  750.0f, 65.0f, 50.0f, 0.75f, 55.0f },
        { "Starter: Just the Room",         false, 375.0f,  0.0f,  0.0f, 0.25f, 45.0f },
        { "Starter: Cathedral Swell",       true,  600.0f, 55.0f, 35.0f, 1.00f, 70.0f },
    };

    const char* kSpaceNames[] = { "Room", "Studio", "Chapel", "Hall", "Cathedral" };

    constexpr float kMinMs = dyt::Alchemist::kMinDelayMs, kMaxMs = dyt::Alchemist::kMaxDelayMs;
    inline float msToKnob (float ms) { return std::log (ms / kMinMs) / std::log (kMaxMs / kMinMs); }
}

//==============================================================================
juce::StringArray AlchemistProcessor::syncChoices()
{
    return { "Free (TIME / TAP)", "1/2", "1/4", "Dotted 1/8", "1/8", "1/4 triplet", "1/8 triplet", "1/16" };
}

float AlchemistProcessor::syncBeats (int choice)
{
    static const float beats[] = { 0.0f, 2.0f, 1.0f, 0.75f, 0.5f, 2.0f / 3.0f, 1.0f / 3.0f, 0.25f };
    return juce::isPositiveAndBelow (choice, (int) std::size (beats)) ? beats[choice] : 0.0f;
}

juce::String AlchemistProcessor::spaceName (float s)
{
    const float pos = juce::jlimit (0.0f, 1.0f, s) * 4.0f;
    const int nearest = juce::roundToInt (pos);
    if (std::abs (pos - (float) nearest) < 0.12f)
        return kSpaceNames[nearest];
    const int lo = juce::jmin (3, (int) pos);
    return juce::String (kSpaceNames[lo]) + " / " + kSpaceNames[lo + 1];
}

juce::AudioProcessorValueTreeState::ParameterLayout AlchemistProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    // TIME: same log taper as the pedal's pot, 40 ms to 1.2 s
    NormalisableRange<float> timeRange (kMinMs, kMaxMs,
        [] (float s, float e, float n) { return s * std::pow (e / s, n); },
        [] (float s, float e, float v) { return std::log (jlimit (s, e, v) / s) / std::log (e / s); },
        [] (float s, float e, float v) { return jlimit (s, e, v); });

    auto ms = AudioParameterFloatAttributes()
                  .withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })
                  .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });
    auto pct = AudioParameterFloatAttributes()
                   .withLabel ("%")
                   .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });
    auto space = AudioParameterFloatAttributes()
                     .withStringFromValueFunction ([] (float v, int) { return spaceName (v); })
                     .withValueFromStringFunction ([] (const String& t)
                     {
                         for (int i = 0; i < 5; ++i)
                             if (t.trim().equalsIgnoreCase (kSpaceNames[i])) return (float) i / 4.0f;
                         return jlimit (0.0f, 1.0f, t.getFloatValue());
                     });

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::time, 1 }, "Time", timeRange, 375.0f, ms));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::feedback, 1 }, "Feedback",
                                                        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::mix, 1 }, "Mix",
                                                        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::space, 1 }, "Space",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, space));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::verb, 1 }, "Verb",
                                                        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f, pct));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::voice, 1 }, "Voice",
                                                         StringArray { "Warm", "Clean" }, 1));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::sync, 1 }, "Sync", syncChoices(), 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamID::bypass, 1 }, "Bypass", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamID::runaway, 1 }, "Runaway (hold)", false));

    return { p.begin(), p.end() };
}

//==============================================================================
AlchemistProcessor::AlchemistProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Alchemist", createLayout())
{
    timeParam     = apvts.getRawParameterValue (ParamID::time);
    feedbackParam = apvts.getRawParameterValue (ParamID::feedback);
    mixParam      = apvts.getRawParameterValue (ParamID::mix);
    spaceParam    = apvts.getRawParameterValue (ParamID::space);
    verbParam     = apvts.getRawParameterValue (ParamID::verb);
    voiceParam    = apvts.getRawParameterValue (ParamID::voice);
    syncParam     = apvts.getRawParameterValue (ParamID::sync);
    bypassParam   = apvts.getRawParameterValue (ParamID::bypass);
    runawayParam  = apvts.getRawParameterValue (ParamID::runaway);
}

bool AlchemistProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void AlchemistProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    numEngines = juce::jlimit (1, 2, getTotalNumOutputChannels());
    const auto sr = (float) sampleRate;

    for (int ch = 0; ch < numEngines; ++ch)
    {
        delayMem[(size_t) ch].assign (dyt::Alchemist::delayMemFloats (sr), 0.0f);
        reverbMem[(size_t) ch].assign (dyt::Alchemist::reverbMemFloats (sr), 0.0f);
        engines[(size_t) ch].init (sr, delayMem[(size_t) ch].data(), delayMem[(size_t) ch].size(),
                                   reverbMem[(size_t) ch].data(), reverbMem[(size_t) ch].size());
    }

    // Start at the saved settings rather than gliding from the engine's defaults:
    // run one second of silence so every control has settled, then clear the lines.
    lastSentMs = -1.0f;      // (lastKnobNorm survives: a tapped tempo outlives a buffer-size change)
    applyParameters();
    for (int ch = 0; ch < numEngines; ++ch)
    {
        auto& e = engines[(size_t) ch];
        for (int i = 0, n = (int) sampleRate; i < n; ++i)
            e.process (0.0f);
        e.reset();
    }

    samplesPlayed = 0;
}

void AlchemistProcessor::applyParameters()
{
    const bool warm = voiceParam->load() < 0.5f;
    const bool hold = runawayParam->load() > 0.5f;
    const bool dryOnly = ! isEngaged() || inDemoPause();

    // Where TIME comes from: host tempo, the TAP footswitch, or the TIME knob.
    float targetMs = -1.0f;
    const int sync = juce::roundToInt (syncParam->load());
    if (sync > 0)
    {
        double bpm = testBpm;
        if (bpm <= 0.0)
            if (auto* ph = getPlayHead())
                if (auto pos = ph->getPosition())
                    if (auto b = pos->getBpm())
                        bpm = *b;
        if (bpm <= 0.0) bpm = 120.0;
        targetMs = juce::jlimit (kMinMs, kMaxMs, (float) (60000.0 / bpm * syncBeats (sync)));
        lastKnobNorm = -1.0f;
    }
    else
    {
        const float knob = msToKnob (timeParam->load());
        if (tapPending.exchange (false))
        {
            tapActive = true;
            lastKnobNorm = knob;                       // the knob hasn't moved since the tap
        }
        if (std::abs (knob - lastKnobNorm) > 0.004f)   // knob moved (or first block): it wins
        {
            lastKnobNorm = knob;
            tapActive = false;
        }
        targetMs = tapActive ? tapMs.load() : timeParam->load();
    }

    for (int ch = 0; ch < numEngines; ++ch)
    {
        auto& e = engines[(size_t) ch];
        if (warm != e.isWarm()) e.setWarm (warm);
        if (std::abs (targetMs - lastSentMs) > 0.01f) e.setTimeMs (targetMs);
        e.setFeedback (feedbackParam->load() / 100.0f);
        e.setMix (mixParam->load() / 100.0f);
        e.setSpace (spaceParam->load());
        e.setVerb (verbParam->load() / 100.0f);
        e.setHold (hold);
        e.setBypass (dryOnly);
    }
    lastSentMs = targetMs;
}

void AlchemistProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    applyParameters();
    samplesPlayed += numSamples;

    const int chans = juce::jmin (numEngines, buffer.getNumChannels());
    for (int ch = 0; ch < chans; ++ch)
    {
        auto& e = engines[(size_t) ch];
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            d[i] = e.process (d[i]);
    }

    const auto& e = engines[0];
    telemetry.delayMs  = e.currentDelayMs();
    telemetry.loopGain = e.loopGainEstimate();
    telemetry.echoes   = e.audibleEchoes();
    telemetry.mix      = e.mixLevel();
    telemetry.verb     = e.verbLevel();
    telemetry.space    = e.spaceKnob();
    telemetry.warm     = e.isWarm();
    telemetry.engaged  = isEngaged();
    telemetry.onsets   = e.onsetCount();
    telemetry.audioRunning = true;
}

bool AlchemistProcessor::inDemoPause() const noexcept
{
    return false;   // The Rig: one licence covers every pedal
}

//==============================================================================
bool AlchemistProcessor::tap()
{
    if (isSynced()) return false;
    tapAt (juce::Time::getMillisecondCounterHiRes());
    return true;
}

void AlchemistProcessor::tapAt (double nowMs)
{
    // Same rules as the pedal: average the last 4 gaps; a gap over 2 s starts again.
    if (lastTapMs > 0.0)
    {
        const double gap = nowMs - lastTapMs;
        if (gap > 2000.0)
            tapCount = 0;
        else if (gap >= kMinMs)
        {
            tapHist[tapCount % 4] = gap;
            ++tapCount;
            const int n = juce::jmin (tapCount, 4);
            double sum = 0.0;
            for (int i = 0; i < n; ++i) sum += tapHist[i];
            tapMs = juce::jlimit (kMinMs, kMaxMs, (float) (sum / n));
            tapPending = true;
        }
    }
    lastTapMs = nowMs;
}

//==============================================================================
int AlchemistProcessor::getNumPrograms() { return (int) std::size (kStarterTones); }

const juce::String AlchemistProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? kStarterTones[index].name : "";
}

void AlchemistProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    const auto& t = kStarterTones[index];

    auto set = [this] (const char* id, float plainValue)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
    };
    set (ParamID::sync, 0.0f);
    set (ParamID::voice, t.warm ? 0.0f : 1.0f);
    set (ParamID::time, t.ms);
    set (ParamID::feedback, t.feedback);
    set (ParamID::mix, t.mix);
    set (ParamID::space, t.space);
    set (ParamID::verb, t.verb);
    tapActive = false;
}

juce::AudioProcessorParameter* AlchemistProcessor::getBypassParameter() const
{
    return apvts.getParameter (ParamID::bypass);
}

void AlchemistProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("tapActive", tapActive.load() || tapPending.load(), nullptr);   // pending: loaded, but nothing played yet
    state.setProperty ("tapMs", tapMs.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AlchemistProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", -1);
            tapMs = (float) tree.getProperty ("tapMs", 375.0f);
            const bool fromTap = tree.getProperty ("tapActive", false);
            apvts.replaceState (tree);
            tapActive = false;
            tapPending = fromTap;    // restore a tapped tempo over the knob position
        }
}

juce::AudioProcessorEditor* AlchemistProcessor::createEditor()
{
    return new AlchemistEditor (*this);
}

#ifndef AL_STANDALONE_TOOL
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AlchemistProcessor();
}
#endif
