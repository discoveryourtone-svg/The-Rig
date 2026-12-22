#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "DytLookAndFeel.h"

//==============================================================================
// A flat DYT button: Signal Blue fill (primary) or white with a hairline.
class DytButton : public juce::Button
{
public:
    DytButton (const juce::String& text, bool primary);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool primary;
};

// A button whose look is drawn by its owner (Learn mode, Cab on / Bypassed).
class PaintedButton : public juce::Button
{
public:
    PaintedButton() : juce::Button ({}) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override { if (draw) draw (g, getLocalBounds().toFloat(), over, down); }
    std::function<void (juce::Graphics&, juce::Rectangle<float>, bool, bool)> draw;
};

//==============================================================================
// One cab in the list on the left.
class CabCard : public juce::Component
{
public:
    explicit CabCard (int index);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { repaint(); }
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }
    std::function<void (int)> onPick;
    const int index;

private:
    bool selected = false;
};

//==============================================================================
// The speaker, face on, with the mic you can drag across it.
class ConeView : public juce::Component
{
public:
    ConeView (juce::RangedAudioParameter& micPos);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setDisplay (float pos, float dist, bool ribbon);

private:
    float posFromMouse (const juce::MouseEvent&) const;
    juce::ParameterAttachment attachment;
    float pos = 0.45f, dist = 0.2f;
    bool ribbon = false, dragging = false;
};

//==============================================================================
// Dynamic | Ribbon
class MicTypeSwitch : public juce::Component
{
public:
    MicTypeSwitch (juce::RangedAudioParameter& micType);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::ParameterAttachment attachment;
    int selected = 0;
};

//==============================================================================
// The "What you're hearing" curve.
class ResponseView : public juce::Component
{
public:
    void setCurve (std::vector<float> c) { curve = std::move (c); repaint(); }
    void paint (juce::Graphics&) override;

private:
    std::vector<float> curve;
};

//==============================================================================
// Shown in the middle column when "Your own IR" is picked.
class IrPanel : public juce::Component
{
public:
    explicit IrPanel (CabinetProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void setError (const juce::String& e) { error = e; repaint(); }
    void setDragHover (bool h) { if (h != dragHover) { dragHover = h; repaint(); } }
    void chooseFile();

private:
    CabinetProcessor& proc;
    DytButton load { "Load IR...", true }, clear { "Clear", false };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String error;
    bool dragHover = false;
};

//==============================================================================
// The whole plugin face, laid out at a fixed 900 x 560 and scaled to the window.
class CabinetFace : public juce::Component,
                    public juce::FileDragAndDropTarget,
                    private juce::Timer,
                    private juce::ChangeListener
{
public:
    explicit CabinetFace (CabinetProcessor&);
    ~CabinetFace() override;

    static constexpr int baseWidth = 900, baseHeight = 560;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    // For tests and snapshots: bring the screen up to date now.
    void refreshNow() { timerCallback(); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    juce::String currentHint() const;
    juce::String hintFor (juce::Component*) const;
    void paintKnobText (juce::Graphics&, juce::Slider&, const juce::String& name);

    CabinetProcessor& proc;
    DytLookAndFeel lnf;

    juce::OwnedArray<CabCard> cards;
    juce::ParameterAttachment cabAttachment;
    ConeView cone;
    juce::Slider micPos, micDist;
    MicTypeSwitch micType;
    IrPanel irPanel;
    ResponseView response;
    juce::Slider lowCut, highCut, room, output;
    juce::AudioProcessorValueTreeState::SliderAttachment micPosAtt, micDistAtt, lowCutAtt, highCutAtt, roomAtt, outputAtt;

    PaintedButton learnButton, bypassButton;
    juce::ParameterAttachment bypassAttachment;
    juce::Rectangle<int> coneArea;
    juce::Component* hovered = nullptr;

    CabEngine::Settings shown;
    bool shownOwn = false, shownEngaged = true, shownLearn = true, firstRefresh = true;
    std::shared_ptr<const CabLibrary::IR> shownIR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabinetFace)
};

//==============================================================================
class CabinetEditor : public juce::AudioProcessorEditor
{
public:
    explicit CabinetEditor (CabinetProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (Dyt::white); }
    void resized() override;
    CabinetFace& getFace() { return face; }

private:
    CabinetFace face;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabinetEditor)
};
