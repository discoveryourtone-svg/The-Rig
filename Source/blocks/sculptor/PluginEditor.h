#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "DytLookAndFeel.h"
#include "ActivationPanel.h"
#include <map>

//==============================================================================
// The pedal art is drawn in millimetres on the 120 x 188 mm face (the step-4 artwork,
// rendered by tools/render_art.py). The window draws it at 3.55 pixels per millimetre.
namespace Art
{
    constexpr float scale = 3.55f, offsetX = 14.0f, offsetY = 64.0f;
    inline juce::Point<float> toFace (float x, float y) { return { x * scale + offsetX, y * scale + offsetY }; }
    inline juce::Rectangle<float> toFace (juce::Rectangle<float> r)
    {
        return { r.getX() * scale + offsetX, r.getY() * scale + offsetY, r.getWidth() * scale, r.getHeight() * scale };
    }
    juce::AffineTransform transform();

    struct Knob { juce::String id, label; juce::Point<float> centre; float d = 16.0f; };
    struct Sheet
    {
        Sheet();
        juce::Image faceBg;
        juce::Point<float> screenCentre { 60.0f, 46.67f };
        float glassR = 32.33f;
        std::vector<Knob> knobs;
        juce::Point<float> engageFoot { 25.0f, 171.33f }, boostFoot { 95.0f, 171.33f },
                           engageLed { 43.0f, 171.33f }, boostLed { 77.0f, 171.33f };
        float footD = 16.0f;
    };
}

//==============================================================================
// The round screen. Context-aware, as on the pedal: the before-and-after wave by default,
// the EQ curve while a band knob turns, the squeeze meter for SQUEEZE and ATTACK, the mix
// for BLEND and LEVEL, then back to the wave two seconds after you let go.
class ScreenView : public juce::Component, private juce::Timer
{
public:
    enum class View { wave, eq, squeeze, mix };
    explicit ScreenView (SculptorProcessor&);
    void paint (juce::Graphics&) override;

    void touched (const juce::String& knobId);          // a knob moved: show what it changes
    View currentView() const;
    void step (float dt);                               // advance meters and the idle preview
    bool isLive() const;

private:
    void timerCallback() override;
    void runIdle (float dt);
    void paintWave (juce::Graphics&);
    void paintEq (juce::Graphics&);
    void paintSqueeze (juce::Graphics&);
    void paintMix (juce::Graphics&);
    void paintBypass (juce::Graphics&);

    SculptorProcessor& proc;
    std::array<float, 480> waveIn {}, waveOut {};
    std::array<float, 3> gr {};
    std::array<float, 120> grHistory {};
    float outPeakDb = -60.0f;
    juce::String lastKnob;
    double viewUntilMs = 0.0, lastFrameMs = 0.0;

    // When no audio runs, the screen plays a built-in guitar part through its own copy of the engine.
    dyt::SculptorDSP idleEngine;
    std::vector<float> idleRiff;
    size_t idlePos = 0;
    bool idleReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScreenView)
};

//==============================================================================
class Footswitch : public juce::Component
{
public:
    explicit Footswitch (juce::RangedAudioParameter& p);
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool hitTest (int x, int y) override;
    bool isPressed() const { return pressed; }
    bool isOn() const { return on; }
    void clickForTesting() { attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f); }
    std::function<void()> onChange;
private:
    juce::ParameterAttachment attachment;
    bool on = false, pressed = false;
};

class LearnButton : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { repaint(); }
};

// The hidden knob sliders draw nothing (the art does).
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
    explicit PedalFace (SculptorProcessor&);
    ~PedalFace() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int baseWidth = 760, baseHeight = 800;

    void showActivation();
    void hideActivation();
    ActivationPanel* getActivationPanel() { return activation.get(); }
    ScreenView& getScreen() { return screen; }
    Footswitch& getEngage() { return engageSw; }
    Footswitch& getBoost() { return boostSw; }
    juce::Slider* getKnob (const juce::String& id);
    void refreshReadout() { timerCallback(); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { licenceChip.repaint(); }
    void setHint (const juce::String&);
    void paintPedal (juce::Graphics&);
    void paintColumn (juce::Graphics&);
    juce::StringArray readoutValues() const;

    SculptorProcessor& proc;
    juce::SharedResourcePointer<Art::Sheet> art;
    juce::Image faceCache;
    PedalLookAndFeel lnf;

    ScreenView screen;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> knobAtts;
    Footswitch engageSw, boostSw;
    juce::ComboBox viewBox, starterTones;
    LearnButton learn;
    LicenceChip licenceChip;
    std::unique_ptr<ActivationPanel> activation;

    juce::StringArray shownReadout;
    juce::String hint;
    const juce::String defaultHint { "Hover over anything to see what it does. Play, then stomp ENGAGE: "
                                     "the white wave is what you play, the blue wave is what comes out." };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalFace)
};

//==============================================================================
class SculptorEditor : public juce::AudioProcessorEditor
{
public:
    explicit SculptorEditor (SculptorProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (Dyt::white); }
    void resized() override;
    PedalFace& getFace() { return face; }

private:
    PedalFace face;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SculptorEditor)
};
