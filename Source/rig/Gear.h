#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include "RigUI.h"

// ─────────────────────────────────────────────────────────────────────────────
//  The lit gear pages. A page is a dark stage with one piece of gear in the middle,
//  its starter tones on the left and, on the right, what you're touching in plain English.
//
//  The art is baked at 2.5x from the same design as the home screen. Everything that
//  moves (pointers, lights, needles, screens) is drawn live on top of it.
// ─────────────────────────────────────────────────────────────────────────────
namespace Gear
{
    using APVTS = juce::AudioProcessorValueTreeState;

    void text (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, bool bold, float tracking,
               juce::Colour, juce::Justification = juce::Justification::centredLeft);
    void panel (juce::Graphics&, juce::Rectangle<float>);
    // The room: a dark wall, a pool of light behind the gear, a floor with a faint azure edge.
    void stage (juce::Graphics&, juce::Rectangle<float>, juce::Point<float> light);
    juce::Image asset (const char* originalFilename);

    // An image kept rescaled to the pixels actually on screen, so it is crisp at every window size.
    class Bitmap
    {
    public:
        Bitmap() = default;
        explicit Bitmap (const char* file) : src (asset (file)) {}
        void draw (juce::Graphics&, juce::Rectangle<float>);
        juce::Image src;
    private:
        juce::Image cache;
    };

    // What the panel on the right says about a control.
    struct Info { juce::String name, hint; std::function<juce::String()> value; };

    // A knob whose body is in the art: this draws only its pointer and its ring of lights.
    class Knob : public juce::Slider
    {
    public:
        enum Style { black, chrome, brass, brassBig, blue };
        Knob (APVTS&, const char* id, Style, float diameter, float pipRadius = 0.0f, juce::Colour pip = RigUI::azure);
        void paint (juce::Graphics&) override;
        bool hitTest (int x, int y) override;
        float diameter() const { return d; }
        float pips() const { return pipR; }
    private:
        Style style; float d, pipR; juce::Colour pipCol;
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    // Hint paragraphs, wrapped.
    void para (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, juce::Colour, int maxLines);

    // An invisible place to click on the art.
    class Hit : public juce::Component
    {
    public:
        Hit() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        std::function<void (juce::Point<float>)> onDown;   // relative to the centre
        void mouseDown (const juce::MouseEvent& e) override { if (onDown) onDown (e.position - getLocalBounds().toFloat().getCentre()); }
    };

    void led (juce::Graphics&, juce::Point<float>, bool on, juce::Colour = RigUI::azure, float r = 8.5f);
    void pressed (juce::Graphics&, juce::Point<float>);   // a footswitch while it is held down

    //==========================================================================
    // The pedal itself, on a 440 x 800 canvas. Positions are in face units: the face is
    // 368 x 701 with its corner at (36, 40).
    class PedalView : public juce::Component, private juce::Timer
    {
    public:
        static constexpr int W = 440, H = 800;
        static constexpr float faceX = 36.0f, faceY = 40.0f;

        explicit PedalView (const char* art);
        void paint (juce::Graphics&) override;

        // ── What the page around it asks for ────────────────────────────────
        virtual juce::String name() const = 0;             // "SCULPTOR"
        virtual juce::String job() const = 0;              // one plain line
        virtual juce::String intro() const = 0;            // shown until you touch something
        virtual juce::StringArray starters() const = 0;
        virtual int  chosenStarter() const = 0;
        virtual void pickStarter (int) = 0;
        virtual juce::String starterBlurb (int) const { return {}; }
        virtual juce::StringArray readout() const { return {}; }   // label, value, label, value ...
        virtual juce::StringArray tips() const { return {}; }      // quick moves, when there's room
        virtual juce::String learnText() const = 0;
        virtual void setupSelector (juce::ComboBox&, juce::String& label, juce::String& hint) { juce::ignoreUnused (label, hint); }

        virtual void releaseSelector() {}

        const Info* infoFor (const juce::Component*) const;
        juce::Rectangle<int> at (float cx, float cy, float w, float h) const
        { return juce::Rectangle<float> (w, h).withCentre ({ cx + faceX, cy + faceY }).toNearestInt(); }

    protected:
        virtual void paintUnder (juce::Graphics&) {}       // face units, behind the screens
        virtual juce::String liveState() const = 0;        // repaints the pedal when this changes
        void describe (juce::Component&, const juce::String& name, const juce::String& hint, std::function<juce::String()> value = {});
        Knob& knob (APVTS&, const char* id, float cx, float cy, Knob::Style, float d, const juce::String& name, const juce::String& hint,
                    float pipRadius = 0.0f, juce::Colour pip = RigUI::azure);
        juce::OwnedArray<Knob> knobs;
    private:
        void timerCallback() override;
        Bitmap art; juce::String last;
        std::map<const juce::Component*, Info> infos;
    };

    // Lies over a screen: reflections and inner shadow.
    class Glass : public juce::Component
    {
    public:
        explicit Glass (const char* file) : img (file) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override { img.draw (g, getLocalBounds().toFloat()); }
    private:
        Bitmap img;
    };

    //==========================================================================
    class PageLook : public juce::LookAndFeel_V4
    {
    public:
        PageLook();
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override { return RigUI::font (14.0f, true, 0.02f); }
        juce::Font getPopupMenuFont() override { return RigUI::font (14.0f); }
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    };

    class Backdrop : public juce::Component
    {
    public:
        Backdrop() { setInterceptsMouseClicks (false, false); setBufferedToImage (true); setOpaque (true); }
        void paint (juce::Graphics& g) override { if (draw) draw (g); }
        std::function<void (juce::Graphics&)> draw;
    };

    // Words painted over the backdrop.
    class Words : public juce::Component
    {
    public:
        Words() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override { if (draw) draw (g); }
        std::function<void (juce::Graphics&)> draw;
    };

    class Link : public juce::Component
    {
    public:
        explicit Link (juce::String t) : label (std::move (t)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
    private:
        juce::String label;
    };

    // The list of starter tones.
    class Starters : public juce::Component
    {
    public:
        explicit Starters (PedalView& p) : pedal (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        std::function<void()> onPick;
    private:
        float rowH() const { return juce::jmin (42.0f, (float) getHeight() / (float) juce::jmax (1, pedal.starters().size())); }
        PedalView& pedal; int hover = -1;
    };

    // A whole page, 1280 x 610.
    class PedalPage : public juce::Component, private juce::Timer
    {
    public:
        static constexpr int W = 1280, H = 610;
        explicit PedalPage (std::unique_ptr<PedalView>);
        ~PedalPage() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
        void mouseDown (const juce::MouseEvent& e) override { focus (e.originalComponent); }
        PedalView& getPedal() { return *pedal; }
        void focus (const juce::Component*);
    private:
        void timerCallback() override;
        void paintWords (juce::Graphics&);
        std::unique_ptr<PedalView> pedal;
        PageLook look;
        Backdrop backdrop;
        Words words;
        Starters starters;
        juce::ComboBox selector;
        juce::String selectorLabel, selectorHint;
        Link learn;
        const juce::Component* focused = nullptr;
        juce::String shown;
    };
}
