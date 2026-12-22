#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iterator>

namespace
{
    struct StarterTone { const char* name; dyt::Mode mode; float speed, depth; const char* blurb; };

    // The approved step-2 sound profiles. SPEED and DEPTH are knob positions (0..1); LEVEL at noon.
    const StarterTone kStarterTones[] =
    {
        { "Starter: Gentle Shimmer",   dyt::Mode::Chorus,  0.30f, 0.40f, "A subtle thickening that makes a clean guitar sound wider. Leave it on all night." },
        { "Starter: Lush Wash",        dyt::Mode::Chorus,  0.45f, 0.85f, "The big, watery, slightly out-of-tune shimmer. Great on clean arpeggios and slow ballads." },
        { "Starter: Warble",           dyt::Mode::Vibrato, 0.75f, 0.35f, "A fast, gentle pitch wobble, like a singer's vibrato. Pure pitch, no dry guitar mixed in." },
        { "Starter: Seasick",          dyt::Mode::Vibrato, 0.50f, 0.90f, "A slow, deep bend up and down. Woozy and dreamy; a little goes a long way." },
        { "Starter: Slow Swirl",       dyt::Mode::Phaser,  0.25f, 0.70f, "A long, slow sweep that makes held chords move like water." },
        { "Starter: Funk Swirl",       dyt::Mode::Phaser,  0.70f, 0.60f, "Faster and tighter. Made for choppy rhythm parts and funky single notes." },
        { "Starter: Jet Sweep",        dyt::Mode::Flanger, 0.20f, 0.90f, "The classic jet-plane whoosh. Hold a chord and listen to it rise and fall." },
        { "Starter: Metallic Shimmer", dyt::Mode::Flanger, 0.50f, 0.35f, "A shallower, quicker flange that adds a metallic sparkle without the full whoosh." },
        { "Starter: Slow Breathe",     dyt::Mode::Trem,    0.20f, 0.50f, "A slow, soft rise and fall in volume. Atmospheric on held chords." },
        { "Starter: Surf Pulse",       dyt::Mode::Trem,    0.55f, 0.70f, "The bouncy pulse you hear on surf, country and old soul records." },
        { "Starter: Choppy",           dyt::Mode::Trem,    0.75f, 1.00f, "Full depth: the volume chops right down on every pulse. Rhythmic and dramatic." },
    };

    float knobForHz (dyt::Mode m, float hz, bool* outOfRange = nullptr)
    {
        const auto& s = dyt::modeSpec (m);
        const float k = std::log (hz / s.minHz) / std::log (s.maxHz / s.minHz);
        if (outOfRange != nullptr) *outOfRange = k < -0.001f || k > 1.001f;
        return juce::jlimit (0.0f, 1.0f, k);
    }
}

//==============================================================================
juce::StringArray HypnotistProcessor::modeNames()
{
    return { "Chorus", "Vibrato", "Phaser", "Flanger", "Trem" };
}

juce::StringArray HypnotistProcessor::syncChoices()
{
    return { "Free (SPEED knob)", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "Dotted 1/8", "1/8", "1/4 triplet", "1/16" };
}

float HypnotistProcessor::syncBeats (int choice)
{
    static const float beats[] = { 0.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.75f, 0.5f, 2.0f / 3.0f, 0.25f };
    return juce::isPositiveAndBelow (choice, (int) std::size (beats)) ? beats[choice] : 0.0f;
}

float HypnotistProcessor::levelDb (float knob)
{
    return juce::Decibels::gainToDecibels (dyt::levelToGain (knob));
}

juce::AudioProcessorValueTreeState::ParameterLayout HypnotistProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto knobPct = AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })
                       .withValueFromStringFunction ([] (const String& t) { return jlimit (0.0f, 1.0f, t.getFloatValue() / 100.0f); });
    auto pct = AudioParameterFloatAttributes()
                   .withLabel ("%")
                   .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });
    auto db = AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([] (float v, int)
                  {
                      const float d = levelDb (v);
                      return (d > 0.05f ? "+" : "") + String (d, 1) + " dB";
                  })
                  .withValueFromStringFunction ([] (const String& t)
                  {
                      const float d = t.getFloatValue();      // dB back to the knob position
                      return jlimit (0.0f, 1.0f, d < 0.0f ? (d + 20.0f) / 40.0f : 0.5f + d / 12.0f);
                  });

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::mode, 1 }, "Mode", modeNames(), 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::speed, 1 }, "Speed",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.4f, knobPct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::depth, 1 }, "Depth",
                                                        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::level, 1 }, "Level",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, db));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::sync, 1 }, "Sync", syncChoices(), 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamID::bypass, 1 }, "Bypass", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamID::ramp, 1 }, "Ramp (hold)", false));

    return { p.begin(), p.end() };
}

//==============================================================================
HypnotistProcessor::HypnotistProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Hypnotist", createLayout())
{
    modeParam   = apvts.getRawParameterValue (ParamID::mode);
    speedParam  = apvts.getRawParameterValue (ParamID::speed);
    depthParam  = apvts.getRawParameterValue (ParamID::depth);
    levelParam  = apvts.getRawParameterValue (ParamID::level);
    syncParam   = apvts.getRawParameterValue (ParamID::sync);
    bypassParam = apvts.getRawParameterValue (ParamID::bypass);
    rampParam   = apvts.getRawParameterValue (ParamID::ramp);
}

bool HypnotistProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void HypnotistProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    numEngines = juce::jlimit (1, 2, getTotalNumOutputChannels());

    // Set the controls first, then init(): the engine starts with its smoothers at the
    // saved settings instead of gliding from its defaults.
    applyParameters (0);
    for (auto& e : engines)
        e.init ((float) sampleRate);
    samplesPlayed = 0;
}

double HypnotistProcessor::hostBpm (double* ppq, bool* playing) const
{
    double bpm = testBpm;
    *ppq = testPpq;
    *playing = testPlaying;
    if (bpm <= 0.0)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) bpm = *b;
                if (auto q = pos->getPpqPosition()) *ppq = *q;
                *playing = pos->getIsPlaying();
            }
    return bpm > 0.0 ? bpm : 120.0;
}

float HypnotistProcessor::targetHz() const
{
    const auto m = currentMode();
    const int sync = juce::roundToInt (syncParam->load());
    if (sync > 0)
    {
        double ppq = -1.0; bool playing = false;
        const double bpm = hostBpm (&ppq, &playing);
        const auto& s = dyt::modeSpec (m);
        return juce::jlimit (s.minHz, s.maxHz, (float) (bpm / 60.0 / syncBeats (sync)));
    }
    return dyt::speedToHz (m, speedParam->load());
}

void HypnotistProcessor::applyParameters (int numSamples)
{
    const auto mode = currentMode();
    const bool engaged = isEngaged();
    const bool hold = rampParam->load() > 0.5f && engaged;   // as on the pedal: hold ramps only while on
    const bool dryOnly = ! engaged || inDemoPause();

    // Where SPEED comes from: the knob, or the host tempo (one sweep per note length).
    float knob = speedParam->load();
    const int sync = juce::roundToInt (syncParam->load());
    bool outOfRange = false;
    if (sync > 0)
    {
        double ppq = -1.0; bool playing = false;
        const double bpm = hostBpm (&ppq, &playing);
        const float beats = syncBeats (sync);
        float hz = (float) (bpm / 60.0 / beats);

        // Phase lock: while the transport runs, nudge the rate (at most 20 %) so each sweep
        // starts on the beat. The engine's own rate smoothing keeps the nudge inaudible.
        const auto& t = engines[0].telemetry();
        if (playing && ppq >= 0.0 && t.ramp < 0.01f && ! hold && numSamples > 0)
        {
            double want = std::fmod (ppq / beats, 1.0);
            if (want < 0.0) want += 1.0;
            double err = want - (double) t.phase;
            err -= std::round (err);                                  // -0.5 .. 0.5 of a sweep
            const double correctCyclesPerSec = err / 0.75;            // close the gap in about 0.75 s
            hz *= (float) juce::jlimit (0.8, 1.2, 1.0 + correctCyclesPerSec / hz);
        }
        knob = knobForHz (mode, hz, &outOfRange);
    }
    telemetry.syncOutOfRange = outOfRange;

    for (int ch = 0; ch < (int) engines.size(); ++ch)
    {
        auto& e = engines[(size_t) ch];
        e.setMode (mode);
        e.setSpeed (knob);
        e.setDepth (depthParam->load() / 100.0f);
        e.setLevel (levelParam->load());
        e.setHold (hold);
        e.setBypass (dryOnly);
    }
}

void HypnotistProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    applyParameters (numSamples);
    samplesPlayed += numSamples;

    // Dual mono: each channel runs its own copy of the pedal, sweeping in step.
    const int chans = juce::jmin (numEngines, buffer.getNumChannels());
    for (int ch = 0; ch < chans; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        engines[(size_t) ch].processBlock (d, d, numSamples);
    }
    if (chans == 1 && engines.size() > 1)       // keep the spare engine's sweep in step for a later stereo switch
        for (int i = 0; i < numSamples; ++i) engines[1].process (0.0f);

    const auto& t = engines[0].telemetry();
    telemetry.phase = t.phase;     telemetry.rateHz = t.rateHz;   telemetry.depth = t.depth;
    telemetry.mode = t.mode;       telemetry.inputEnv = t.inputEnv;
    telemetry.tremGain = t.tremGain; telemetry.tremFloor = t.tremFloor;
    telemetry.bypass = t.bypass;   telemetry.ramp = t.ramp;
    telemetry.lastBlockMs = juce::Time::getMillisecondCounterHiRes();
}

bool HypnotistProcessor::inDemoPause() const noexcept
{
    return false;   // The Rig: one licence covers every pedal
}

//==============================================================================
int HypnotistProcessor::getNumPrograms() { return (int) std::size (kStarterTones); }

const juce::String HypnotistProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? kStarterTones[index].name : "";
}

juce::String HypnotistProcessor::getStarterBlurb (int index)
{
    return juce::isPositiveAndBelow (index, (int) std::size (kStarterTones)) ? kStarterTones[index].blurb : "";
}

int HypnotistProcessor::getStarterMode (int index)
{
    return juce::isPositiveAndBelow (index, (int) std::size (kStarterTones)) ? (int) kStarterTones[index].mode : 0;
}

void HypnotistProcessor::setCurrentProgram (int index)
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
    set (ParamID::mode, (float) (int) t.mode);
    set (ParamID::speed, t.speed);
    set (ParamID::depth, t.depth * 100.0f);
    set (ParamID::level, 0.5f);
}

juce::AudioProcessorParameter* HypnotistProcessor::getBypassParameter() const
{
    return apvts.getParameter (ParamID::bypass);
}

void HypnotistProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void HypnotistProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", -1);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* HypnotistProcessor::createEditor()
{
    return new HypnotistEditor (*this);
}

#ifndef HY_STANDALONE_TOOL
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HypnotistProcessor();
}
#endif
