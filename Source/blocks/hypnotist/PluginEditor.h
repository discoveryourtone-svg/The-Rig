#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "DytLookAndFeel.h"
#include "ActivationPanel.h"
#include <map>

//==============================================================================
// The pedal art is drawn in millimetres (the step-4 face artwork, mockup/artwork.py).
// The face draws it at 3.8 pixels per millimetre; everything on the pedal is placed in mm.
namespace Art
{
    constexpr float scale = 3.8f, offsetX = 54.8f, offsetY = 64.575f;
    inline juce::Point<float> toFace (float x, float y) { return { x * scale + offsetX, y * scale + offsetY }; }
    inline juce::Rectangle<float> toFace (juce::Rectangle<float> r)
    {
        return { r.getX() * scale + offsetX, r.getY() * scale + offsetY, r.getWidth() * scale, r.getHeight() * scale };
    }
    juce::AffineTransform transform();

    // Images and their boxes (mm) from Resources/art (see tools/render_art.py)
    struct Sprite { juce::Image img; juce::Rectangle<float> box; };
    struct Sheet
    {
        Sheet();
        Sprite faceBg, window, ptrKnob, ptrMode, ptrSpeed, fsCap, discDim, discLit;
        juce::Point<float> discCentre { 45.0f, 52.0f }, foot { 45.0f, 157.0f };
        float discR = 34.0f, windowR = 41.0f, tipR = 38.6f, knobY = 133.0f, depthX = 18.0f, modeX = 45.0f, levelX = 72.0f;
        float knobD = 22.0f, modeKnobD = 16.0f, speedKnobD = 18.0f;
        juce::Array<float> tipAngles, modeAngles;
        int jewelIndex = 4;
    };
}

//==============================================================================
// The umbrella: the spiral disc turning behind the printed window, the tip lights
// and the jewel. Driven by dyt::MotionModel, the same code the pedal's motion engine runs.
class UmbrellaView : public juce::Component, private juce::Timer
{
public:
    explicit UmbrellaView (HypnotistProcessor&);
    void paint (juce::Graphics&) override;

    // Advance the motion by dt seconds with this telemetry (the timer feeds live or idle telemetry).
    void step (const dyt::Telemetry&, float dt);
    const dyt::MotionModel& motion() const { return model; }
    dyt::Telemetry lastTelemetry() const { return lastTel; }
    bool isRocking() const { return lastTel.mode == (int) dyt::Mode::Vibrato && lastTel.bypass < 0.5f; }

private:
    void timerCallback() override;
    dyt::Telemetry idleTelemetry (float dt);
    void drawGlow (juce::Graphics&, juce::Point<float> c, float r, float core, float alpha);

    HypnotistProcessor& proc;
    juce::SharedResourcePointer<Art::Sheet> art;
    std::map<const void*, juce::Image> spriteCache;
    dyt::MotionModel model;
    dyt::Telemetry lastTel;
    double lastFrameMs = 0.0;

    // When no audio is running, the same sweep runs here, so the pedal is alive at rest.
    struct Idle { double phase = 0.0; float logRate = 0.0f, depth = 0.5f, ramp = 0.0f, byp = 0.0f; bool started = false; } idle;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UmbrellaView)
};

//==============================================================================
// Invisible hit areas on the pedal art. The art itself is drawn by PedalFace.
class ModeSwitch : public juce::Component
{
public:
    explicit ModeSwitch (juce::RangedAudioParameter& mode);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool hitTest (int x, int y) override;
    int getMode() const { return mode; }
    void setMode (int m);
    std::function<void()> onChange;
private:
    juce::SharedResourcePointer<Art::Sheet> art;
    juce::ParameterAttachment attachment;
    int mode = 0;
    float wheelAcc = 0.0f;
};

class Footswitch : public juce::Component, private juce::Timer
{
public:
    Footswitch (juce::RangedAudioParameter& bypass, juce::RangedAudioParameter& ramp);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool hitTest (int x, int y) override;
    bool isPressed() const { return pressed; }
    bool isEngaged() const { return ! bypassed; }
    bool isRamping() const { return holding; }
    std::function<void()> onChange;

    // For tests: press and release with the hold timer stepped by hand.
    void pressForTesting()   { mouseDownImpl(); }
    void holdForTesting()    { timerCallback(); }
    void releaseForTesting() { mouseUpImpl(); }
private:
    void timerCallback() override;   // held long enough: ramp
    void mouseDownImpl();
    void mouseUpImpl();
    juce::ParameterAttachment bypassAtt, rampAtt;
    bool bypassed = false, pressed = false, holding = false, heldPastTimer = false;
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
    explicit PedalFace (HypnotistProcessor&);
    ~PedalFace() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int baseWidth = 760, baseHeight = 800;

    void showActivation();
    void hideActivation();
    ActivationPanel* getActivationPanel() { return activation.get(); }
    UmbrellaView& getUmbrella() { return umbrella; }
    Footswitch& getFootswitch() { return footswitch; }
    void refreshReadout() { timerCallback(); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { licenceChip.repaint(); }
    void setHint (const juce::String&);
    void paintPedal (juce::Graphics&);
    void paintColumn (juce::Graphics&);
    void setupKnob (juce::Slider&, const char* hint, juce::Point<float> centreMm, float diameterMm);
    juce::StringArray readoutValues() const;

    HypnotistProcessor& proc;
    juce::SharedResourcePointer<Art::Sheet> art;
    std::map<const void*, juce::Image> spriteCache;
    PedalLookAndFeel lnf;

    UmbrellaView umbrella;
    juce::Slider speedKnob, depthKnob, levelKnob;
    juce::AudioProcessorValueTreeState::SliderAttachment speedAtt, depthAtt, levelAtt;
    ModeSwitch modeSwitch;
    Footswitch footswitch;
    juce::ComboBox syncBox, starterTones;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncAtt;
    LearnButton learn;
    LicenceChip licenceChip;
    std::unique_ptr<ActivationPanel> activation;

    juce::StringArray shownReadout;
    juce::String hint;
    const juce::String defaultHint { "Hover over anything to see what it does. Play and watch the spiral: one turn is one sweep of the effect." };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalFace)
};

//==============================================================================
class HypnotistEditor : public juce::AudioProcessorEditor
{
public:
    explicit HypnotistEditor (HypnotistProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (Dyt::white); }
    void resized() override;
    PedalFace& getFace() { return face; }

private:
    PedalFace face;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HypnotistEditor)
};
