#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// ─────────────────────────────────────────────────────────────────────────────
//  The interface is the approved design, baked to images (Resources/ui) by
//  phbake/bake.js. JUCE draws only what moves: the output needle, the volume
//  LED arc, the knob pointers, the toggle levers, the window glow and the
//  readout. Every control is an ordinary JUCE slider or button underneath,
//  so host automation, keyboard focus and screen readers all work.
// ─────────────────────────────────────────────────────────────────────────────

class PowerhouseFace : public juce::Component, private juce::Timer
{
public:
    explicit PowerhouseFace (PowerhouseProcessor&);
    ~PowerhouseFace() override;

    void paint (juce::Graphics&) override;
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }

    // Tests: run the animation until it settles, without waiting for the timer.
    void settle() { for (int i = 0; i < 90; ++i) timerCallback(); }

private:
    // A slider that draws nothing: the face paints the knob.
    struct HiddenSlider : juce::Slider
    {
        HiddenSlider() : juce::Slider (RotaryHorizontalVerticalDrag, NoTextBox) {}
        void paint (juce::Graphics&) override {}
        bool hitTest (int x, int y) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            return c.getDistanceFrom ({ (float) x, (float) y }) <= (float) getWidth() * 0.5f;
        }
    };

    // A toggle that draws nothing: the face paints the lever.
    struct HiddenToggle : juce::Button
    {
        explicit HiddenToggle (const juce::String& name) : juce::Button (name) { setClickingTogglesState (true); }
        void paintButton (juce::Graphics&, bool, bool) override {}
    };

    // One of the eleven numbers round the volume dial.
    struct StepButton : juce::Button
    {
        StepButton() : juce::Button ({}) {}
        void paintButton (juce::Graphics&, bool, bool) override {}
    };

    void timerCallback() override;
    void setVolumeStep (int n);

    PowerhouseProcessor& proc;

    HiddenSlider volume, bass, middle, treble;
    HiddenToggle cabinet { "Cabinet" }, power { "Power" };
    StepButton steps[11];

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> volumeAtt, bassAtt, middleAtt, trebleAtt;
    std::unique_ptr<ButtonAttachment> cabinetAtt, powerAtt;

    juce::Image bgOff, bgOn, meterTop, needle, dialPtr, knobPtr,
                cabUp, cabDown, powerUp, powerDown;
    juce::Image volDigits[11];
    juce::Image voiceClean, voiceBreaking, voiceDriven, voiceEverything, voiceStandby;

    // Animated state
    float needleDeg = -50.0f;   // VU ballistics
    float glow = 0.0f;          // window glow, follows power and volume
    float shownVolume = -1.0f, shownBass = -1, shownMid = -1, shownTreble = -1;
    bool shownCab = true, shownPower = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PowerhouseFace)
};

class PowerhouseEditor : public juce::AudioProcessorEditor
{
public:
    explicit PowerhouseEditor (PowerhouseProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xffeef1f3)); }
    PowerhouseFace& getFace() { return face; }

private:
    PowerhouseFace face;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PowerhouseEditor)
};
