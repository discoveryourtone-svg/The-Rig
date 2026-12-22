#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iterator>

namespace
{
    struct StarterTone { const char* name; float squeeze, attack, blend, lowDb, midDb, highDb; bool boost; const char* blurb; };

    // The approved step-2 starting settings. SQUEEZE and ATTACK are on the knobs' 0-10 scale,
    // BLEND in %, the bands in dB. LEVEL sits at noon.
    const StarterTone kStarterTones[] =
    {
        { "Starter: Country Snap",     6.0f, 4.0f,  80.0f, -2.0f, 0.0f,  3.0f, false, "Chicken picking that pops. The pick snaps through, then every note lands the same size." },
        { "Starter: Funk Clean",       7.0f, 2.0f, 100.0f, -3.0f, 2.0f,  2.0f, false, "Every 16th note the same size, ghost notes included. Tight, bright and even." },
        { "Starter: Always-On Polish", 3.0f, 6.0f,  50.0f,  0.0f, 0.0f,  1.0f, false, "Barely there. Leave it on all night and your clean sound just sits better." },
        { "Starter: Tight Rhythm",     5.0f, 5.0f, 100.0f, -4.0f, 2.0f,  0.0f, false, "Put it before a drive. Palm mutes stay tight because the low end can't swell up and boom." },
        { "Starter: Singing Lead",     8.0f, 3.0f, 100.0f, -2.0f, 4.0f, -1.0f, true,  "Long sustain for single notes, with BOOST on to lift the solo. Switch BOOST off for the verse." },
        { "Starter: Ambient Swell",    9.0f, 1.0f, 100.0f,  0.0f, 0.0f, -2.0f, false, "Heavy, smooth and spike-free. Run it into delay and reverb for long, even pads." },
    };

    float bandKnob (float db) { return juce::jlimit (0.0f, 1.0f, 0.5f + db / 24.0f); }

    juce::String signedDb (float d) { return (d > 0.05f ? "+" : (d < -0.05f ? "-" : "")) + juce::String (std::abs (d), 1) + " dB"; }
}

//==============================================================================
juce::StringArray SculptorProcessor::screenViews()
{
    return { "Auto (follows the knob you touch)", "Before and after", "EQ curve", "Squeeze meter" };
}

juce::AudioProcessorValueTreeState::ParameterLayout SculptorProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto tenScale = AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([] (float v, int) { return String (v * 10.0f, 1) + " / 10"; })
                        .withValueFromStringFunction ([] (const String& t) { return jlimit (0.0f, 1.0f, t.getFloatValue() / 10.0f); });
    auto attackMs = AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([] (float v, int)
                        {
                            const float ms = dyt::SculptorDSP::attackMs (v);
                            return String (ms, ms < 10.0f ? 1 : 0) + " ms";
                        })
                        .withValueFromStringFunction ([] (const String& t)
                        {
                            const float ms = jlimit (0.5f, 50.0f, t.getFloatValue());
                            return std::log (ms / 0.5f) / std::log (100.0f);
                        });
    auto pct = AudioParameterFloatAttributes()
                   .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })
                   .withValueFromStringFunction ([] (const String& t) { return jlimit (0.0f, 1.0f, t.getFloatValue() / 100.0f); });
    auto db = AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([] (float v, int) { return signedDb ((v - 0.5f) * 24.0f); })
                  .withValueFromStringFunction ([] (const String& t) { return jlimit (0.0f, 1.0f, 0.5f + t.getFloatValue() / 24.0f); });

    auto knobRange = NormalisableRange<float> (0.0f, 1.0f, 0.001f);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::squeeze, 1 }, "Squeeze", knobRange, 0.6f, tenScale));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::attack, 1 },  "Attack",  knobRange, 0.4f, attackMs));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::blend, 1 },   "Blend",   knobRange, 0.8f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::level, 1 },   "Level",   knobRange, 0.5f, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::low, 1 },     "Low",     knobRange, 0.5f, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::mid, 1 },     "Mid",     knobRange, 0.5f, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::high, 1 },    "High",    knobRange, 0.5f, db));
    // The footswitches are two-step choices (not bools) so a host always reads back exactly Off or On.
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::engage, 1 }, "Engage", StringArray { "Off", "On" }, 1));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::boost, 1 },  "Boost",  StringArray { "Off", "On" }, 0));

    return { p.begin(), p.end() };
}

//==============================================================================
SculptorProcessor::SculptorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Sculptor", createLayout())
{
    squeezeParam = apvts.getRawParameterValue (ParamID::squeeze);
    attackParam  = apvts.getRawParameterValue (ParamID::attack);
    blendParam   = apvts.getRawParameterValue (ParamID::blend);
    levelParam   = apvts.getRawParameterValue (ParamID::level);
    lowParam     = apvts.getRawParameterValue (ParamID::low);
    midParam     = apvts.getRawParameterValue (ParamID::mid);
    highParam    = apvts.getRawParameterValue (ParamID::high);
    engageParam  = apvts.getRawParameterValue (ParamID::engage);
    boostParam   = apvts.getRawParameterValue (ParamID::boost);
}

bool SculptorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void SculptorProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    numEngines = juce::jlimit (1, 2, getTotalNumOutputChannels());

    // Set the controls first, then init(): the engine starts at the saved settings with no glide.
    applyParameters();
    for (auto& e : engines)
        e.init ((float) sampleRate);
    samplesPlayed = 0;
}

void SculptorProcessor::applyParameters()
{
    const bool pause = inDemoPause();
    for (auto& e : engines)
    {
        e.setSqueeze (squeezeParam->load());
        e.setAttack (attackParam->load());
        e.setBlend (blendParam->load());
        e.setLevel (levelParam->load());
        e.setLow (lowParam->load());
        e.setMid (midParam->load());
        e.setHigh (highParam->load());
        e.setEngage (isEngaged() && ! pause);
        e.setBoost (isBoosted() && ! pause);
    }
}

void SculptorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    applyParameters();
    samplesPlayed += numSamples;

    // Dual mono: each channel runs its own copy of the pedal.
    const int chans = juce::jmin (numEngines, buffer.getNumChannels());
    for (int ch = 0; ch < chans; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        engines[(size_t) ch].processBlock (d, d, numSamples);
    }

    // The screen shows the louder side of each band.
    const auto t0 = engines[0].telemetry();
    const auto t1 = chans > 1 ? engines[1].telemetry() : t0;
    for (int b = 0; b < 3; ++b)
        telemetry.grDb[(size_t) b] = juce::jmax (t0.grDb[b], t1.grDb[b]);
    telemetry.engaged = t0.engaged;
    telemetry.boost = t0.boost;
    telemetry.outPeak = juce::jmax (telemetry.outPeak.load(), buffer.getMagnitude (0, numSamples));

    if (const juce::SpinLock::ScopedTryLockType lock (telemetry.scopeLock); lock.isLocked())
    {
        const auto& e = engines[0];
        const int w = e.scopeWrite(), n = dyt::SculptorDSP::kScope;
        for (int i = 0; i < n; ++i)
        {
            const int j = (w + i) & (n - 1);
            telemetry.scopeIn[(size_t) i] = e.scopeInput()[j];
            telemetry.scopeOut[(size_t) i] = e.scopeOutput()[j];
        }
    }
    telemetry.lastBlockMs = juce::Time::getMillisecondCounterHiRes();
}

bool SculptorProcessor::inDemoPause() const noexcept
{
    return false;   // The Rig: one licence covers every pedal
}

//==============================================================================
int SculptorProcessor::getNumPrograms() { return (int) std::size (kStarterTones); }

const juce::String SculptorProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? kStarterTones[index].name : "";
}

juce::String SculptorProcessor::getStarterBlurb (int index)
{
    return juce::isPositiveAndBelow (index, (int) std::size (kStarterTones)) ? kStarterTones[index].blurb : "";
}

void SculptorProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    const auto& t = kStarterTones[index];

    auto set = [this] (const char* id, float plainValue)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
    };
    set (ParamID::squeeze, t.squeeze / 10.0f);
    set (ParamID::attack, t.attack / 10.0f);
    set (ParamID::blend, t.blend / 100.0f);
    set (ParamID::low, bandKnob (t.lowDb));
    set (ParamID::mid, bandKnob (t.midDb));
    set (ParamID::high, bandKnob (t.highDb));
    set (ParamID::level, 0.5f);
    set (ParamID::engage, 1.0f);
    set (ParamID::boost, t.boost ? 1.0f : 0.0f);
}

void SculptorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("screenView", screenView.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SculptorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", -1);
            screenView = juce::jlimit (0, 3, (int) tree.getProperty ("screenView", 0));
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* SculptorProcessor::createEditor()
{
    return new SculptorEditor (*this);
}

#ifndef SC_STANDALONE_TOOL
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SculptorProcessor();
}
#endif
