#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "DytLookAndFeel.h"
#include "ActivationPanel.h"

//==============================================================================
// Pedal artwork lives in SVG units (the step-4 panel drawing). The face draws it
// at half size; everything on the pedal is positioned in those units.
namespace Art
{
    constexpr float scale = 0.5f, offsetX = -40.0f, offsetY = -6.0f;
    inline juce::Point<float> toFace (float x, float y)   { return { x * scale + offsetX, y * scale + offsetY }; }
    inline juce::Rectangle<float> toFace (juce::Rectangle<float> r)
    {
        return { r.getX() * scale + offsetX, r.getY() * scale + offsetY, r.getWidth() * scale, r.getHeight() * scale };
    }
    juce::AffineTransform transform();
}

//==============================================================================
// The TV: a paddle rally whose ball crosses the court once per echo.
// Ball speed = delay time, rally length = how many echoes you'll hear,
// trail = reverb, round ball = WARM, square ball = CLEAN.
class RallyScreen : public juce::Component, private juce::Timer
{
public:
    explicit RallyScreen (AlchemistProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    void serve();                     // a new note: put a ball in play
    void step (float dt, double nowSeconds);   // advance and draw one frame into the phosphor buffer
    void flashTime() { flashUntil = clock + 2.0; }

private:
    void timerCallback() override;
    void drawBall (juce::Graphics&, float x, float y, float r, bool warm);
    void drawDigits (juce::Graphics&, const juce::String&, float x, float y, float px);

    struct Ball { float p = 0, y0 = 120, vy = 60; };

    AlchemistProcessor& proc;
    juce::Image phosphor;
    std::vector<Ball> balls;
    juce::Random rng;
    float padL = 120, padR = 120, smTime = 375, run = 0;
    double clock = 0, flashUntil = -10;
    int lastOnsets = 0;
    bool everServed = false;
    juce::Path glassShape;
};

//==============================================================================
// Invisible hit areas on the pedal art. The art itself is drawn by PedalFace.
class ToggleHit : public juce::Component
{
public:
    explicit ToggleHit (juce::RangedAudioParameter& voice);
    void mouseDown (const juce::MouseEvent&) override;
    bool isWarm() const { return warm; }
    std::function<void()> onChange;
private:
    juce::ParameterAttachment attachment;
    bool warm = false;
};

class OnFootswitch : public juce::Component, private juce::Timer
{
public:
    OnFootswitch (juce::RangedAudioParameter& bypass, juce::RangedAudioParameter& runaway);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isPressed() const { return pressed; }
    bool isEngaged() const { return ! bypassed; }
    std::function<void()> onChange;
private:
    void timerCallback() override;   // held long enough: runaway
    juce::ParameterAttachment bypassAtt, runawayAtt;
    bool bypassed = false, pressed = false, holding = false;
};

class TapFootswitch : public juce::Component, private juce::Timer
{
public:
    void mouseDown (const juce::MouseEvent&) override;
    bool isPressed() const { return pressed; }
    std::function<void()> onTap;
    std::function<void()> onChange;
private:
    void timerCallback() override { pressed = false; stopTimer(); if (onChange) onChange(); }
    bool pressed = false;
};

class LearnButton : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { repaint(); }
};

// The pedal's own look for the hidden knob sliders: they draw nothing (the art does).
class PedalLookAndFeel : public DytLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override {}
};

//==============================================================================
// The window: pedal on the left, readout and guide on the right. Laid out at 760 x 800.
class PedalFace : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit PedalFace (AlchemistProcessor&);
    ~PedalFace() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int baseWidth = 760, baseHeight = 800;

    void showActivation();
    void hideActivation();
    ActivationPanel* getActivationPanel() { return activation.get(); }
    RallyScreen& getScreen() { return screen; }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { licenceChip.repaint(); }
    void setHint (const juce::String&);
    void paintPedal (juce::Graphics&);
    void paintColumn (juce::Graphics&);
    void setupKnob (juce::Slider&, const char* hint, float cx, float cy, float r);
    juce::StringArray readoutValues() const;

    AlchemistProcessor& proc;
    PedalLookAndFeel lnf;
    juce::Image bg, ptrBig, ptrSmall, lever, needle, cap;

    RallyScreen screen;
    juce::Slider timeKnob, feedbackKnob, mixKnob, spaceKnob, verbKnob;
    juce::AudioProcessorValueTreeState::SliderAttachment timeAtt, feedbackAtt, mixAtt, spaceAtt, verbAtt;
    ToggleHit toggle;
    OnFootswitch onSwitch;
    TapFootswitch tapSwitch;
    juce::ComboBox syncBox, starterTones;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncAtt;
    LearnButton learn;
    LicenceChip licenceChip;
    std::unique_ptr<ActivationPanel> activation;

    juce::StringArray shownReadout;
    juce::String hint;
    const juce::String defaultHint { "Hover over anything to see what it does. Play a note and watch the screen." };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalFace)
};

//==============================================================================
class AlchemistEditor : public juce::AudioProcessorEditor
{
public:
    explicit AlchemistEditor (AlchemistProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (Dyt::white); }
    void resized() override;
    PedalFace& getFace() { return face; }

private:
    PedalFace face;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlchemistEditor)
};
