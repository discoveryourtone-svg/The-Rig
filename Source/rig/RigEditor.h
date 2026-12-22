#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "RigProcessor.h"

namespace RigUI
{
    const juce::Colour bg       { 0xff0b0c0f };
    const juce::Colour panel    { 0xff15181c };
    const juce::Colour panel2   { 0xff1b1e23 };
    const juce::Colour line     { 0xff272b31 };
    const juce::Colour text     { 0xffe9edf0 };
    const juce::Colour dim      { 0xff8d959e };
    const juce::Colour dim2     { 0xff5c636c };
    const juce::Colour azure    { 0xff329dd2 };
    juce::Font font (float size, bool bold = false, float tracking = 0.0f);
}

class RigLook : public juce::LookAndFeel_V4
{
public:
    RigLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Typeface::Ptr regular, bold;
};

// One tile in the signal chain strip.
class ChainTile : public juce::Component
{
public:
    ChainTile (RigProcessor& p, int block);   // block -1 = the whole rig
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::function<void()> onClick;
    bool active = false;
private:
    RigProcessor& proc; int block; juce::Image thumb;
};

// The whole rig: every pedal, the amp on its cab, click one to open it.
class RigOverview : public juce::Component
{
public:
    explicit RigOverview (RigProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -2; repaint(); }
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onOpen;
private:
    int hitTestBlock (juce::Point<float>) const;
    RigProcessor& proc;
    juce::Image pedals[4], head, cab2, cab4;
    juce::Rectangle<float> rPedal[4], rHead, rCab;
    int hover = -2;
};

class TunerView : public juce::Component, private juce::Timer
{
public:
    explicit TunerView (RigProcessor&);
    ~TunerView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onClose;
private:
    void timerCallback() override;
    RigProcessor& proc;
    Tuner::Reading reading;
    juce::ToggleButton mute { "Mute while tuning" };
    juce::TextButton close { "CLOSE" };
    juce::Slider ref;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> refAtt;
    float shownCents = 0.0f;
};

// Sits over The Powerhouse's own screen on the AMP page: paints the stage around the amp body
// (the amp's screen has a studio backdrop of its own) and stands the chosen cab under it.
class AmpStage : public juce::Component
{
public:
    explicit AmpStage (RigProcessor& p);
    void paint (juce::Graphics&) override;
    juce::Rectangle<int> amp;          // where The Powerhouse's screen is, in this component
    juce::Rectangle<int> stage;        // the stage, for the backdrop gradient
private:
    RigProcessor& proc;
    juce::Image surround, cab2, cab4;
};

class RigEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RigEditor (RigProcessor&);
    ~RigEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void showPage (int page);   // -1 = the whole rig, else a block
    void showTuner (bool);
    int  getPage() const { return page; }

    static constexpr int baseWidth = 1280, baseHeight = 800;
    static constexpr int headerH = 56, chainH = 84, footerH = 50;

private:
    void timerCallback() override;
    void layoutStage();
    juce::Rectangle<int> stageBounds() const { return { 0, headerH + chainH, baseWidth, baseHeight - headerH - chainH - footerH }; }
    juce::String tipFor (int p) const;

    RigProcessor& proc;
    RigLook look;
    juce::Component content;   // laid out at base size, scaled to the window
    juce::OwnedArray<ChainTile> tiles;
    RigOverview overview;
    std::array<std::unique_ptr<juce::AudioProcessorEditor>, RigProcessor::numBlocks> blockEditors;
    juce::Image cab2, cab4;
    AmpStage ampStage { proc };
    std::array<juce::Point<int>, RigProcessor::numBlocks> nativeSize {};
    std::unique_ptr<TunerView> tuner;
    juce::TextButton tunerButton { "TUNER" };
    juce::Slider inKnob, gateKnob, outKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, gateAtt, outAtt;
    int page = -1;
    float inShown = 0.0f, outShown = 0.0f;
    Tuner::Reading mini;

    friend class RigContent;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigEditor)
};
