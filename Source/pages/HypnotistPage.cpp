// The Hypnotist's page in The Rig. Included inside namespace rig_hypnotist.
class HypnotistView : public Gear::PedalView
{
    // The spiral, turned by the pedal's own motion model.
    class Spiral : public UmbrellaView
    {
    public:
        explicit Spiral (HypnotistProcessor& p) : UmbrellaView (p), disc (Gear::asset ("disc_hypnotist.png")), glass ("glass_hypnotist.png") {}
        void paint (Graphics& g) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            const auto& m = motion();
            const float lit = jlimit (0.0f, 1.0f, m.glow);
            // the light that runs round the rim, once per sweep
            const float a = MathConstants<float>::twoPi * m.tipPos / 8.0f;
            for (int i = 34; i >= 0; --i)
            {
                const auto p = c.getPointOnCircumference (163.0f, a - 0.016f * (float) i);
                const float al = m.tipLevel * (i == 0 ? 1.0f : 0.20f * std::pow (1.0f - (float) i / 35.0f, 1.5f)), r = 11.0f - 0.15f * (float) i;
                ColourGradient gl (Colour (0xffe6f8ff).withAlpha (0.95f * al), p.x, p.y, RigUI::azure.withAlpha (0.0f), p.x + r, p.y, true);
                gl.addColour (0.3, Colour (0xff5bc4ee).withAlpha (0.6f * al));
                g.setGradientFill (gl); g.fillEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (p));
            }
            // the disc
            Path hole; hole.addEllipse (Rectangle<float> (279.0f, 279.0f).withCentre (c));
            g.saveState(); g.reduceClipRegion (hole);
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            const float s = 280.0f / (float) disc.getWidth();
            g.drawImageTransformed (disc, AffineTransform::scale (s).translated (-140.0f, -140.0f).rotated ((float) (std::fmod (m.angleTurns, 1.0) * MathConstants<double>::twoPi)).translated (c.x, c.y));
            g.setColour (Colour (0xff04090c).withAlpha (0.55f * (1.0f - jmin (1.0f, lit / 0.40f)))); g.fillPath (hole);
            ColourGradient rim (RigUI::azure.withAlpha (0.0f), c.x, c.y, RigUI::azure.withAlpha (0.04f + 0.20f * lit), c.x + 140.0f, c.y, true);
            rim.addColour (0.62, RigUI::azure.withAlpha (0.02f)); g.setGradientFill (rim); g.fillPath (hole);
            g.restoreState();
            glass.draw (g, Rectangle<float> (340.0f, 340.0f).withCentre (c));
            Gear::led (g, { c.x, c.y + 150.0f }, m.tipLevel > 0.05f, Colour (0xff5bc4ee), 7.0f + 1.5f * lit);
        }
    private:
        Image disc; Gear::Bitmap glass;
    };

public:
    explicit HypnotistView (HypnotistProcessor& p)
        : PedalView ("gear_hypnotist.png"), proc (p), spiral (p),
          modeAtt (*p.apvts.getParameter (ParamID::mode), [this] (float v) { mode = jlimit (0, 4, roundToInt (v)); repaint(); }),
          foot (*p.apvts.getParameter (ParamID::bypass), *p.apvts.getParameter (ParamID::ramp))
    {
        spiral.setBounds (at (184, 205, 366, 366)); addAndMakeVisible (spiral);
        using K = Gear::Knob;
        spiralHit.setBounds (at (184, 205, 280, 280)); spiralHit.setMouseCursor (MouseCursor::NormalCursor); addAndMakeVisible (spiralHit);
        describe (spiralHit, "THE SPIRAL", "One turn is one sweep of the effect, so a slow spin means a slow swirl. It glows brighter when you play harder, and VIBRATO rocks it instead.",
                  [this] { return proc.isEngaged() ? String (spiral.lastTelemetry().rateHz, 2) + " sweeps/sec" : String ("Stopped"); });
        knob (p.apvts, ParamID::speed, 184, 205, K::chrome, 74, "SPEED", "How fast the effect moves, from a slow drift to a fast flutter. The spiral turns faster as you turn it up.");
        knob (p.apvts, ParamID::depth, 50.5f, 451.6f, K::black, 60, "DEPTH", "How strong the effect is. Low is a gentle hint. High is the full swirl, wobble, whoosh or pulse.");
        knob (p.apvts, ParamID::level, 316, 451.6f, K::black, 60, "LEVEL", "The volume with the effect on. At noon it matches your guitar with the pedal off. Turn it up to lift a solo.");
        modeHit.setBounds (at (184, 432, 200, 88)); addAndMakeVisible (modeHit); modeHit.toBehind (knobs[1]);
        modeHit.onDown = [this] (Point<float> d)
        {
            d.y -= 19.6f;   // from the knob's centre
            int m = (mode + 1) % 5;
            if (d.getDistanceFromOrigin() > 33.0f)
            {
                float best = 1e9f;
                for (int i = 0; i < 5; ++i) if (const float e = kNames[i].translated (-184.0f, -451.6f).getDistanceFrom (d); e < best) { best = e; m = i; }
            }
            modeAtt.setValueAsCompleteGesture ((float) m);
        };
        describe (modeHit, "MODE", "Pick the movement. CHORUS thickens, VIBRATO wobbles the pitch, PHASER swirls, FLANGER whooshes, TREM pulses the volume. Click a name, or click the knob to step through.",
                  [this] { return HypnotistProcessor::modeNames()[mode]; });
        foot.setBounds (at (184, 628, 63, 63)); foot.onChange = [this] { repaint(); }; addAndMakeVisible (foot);
        describe (foot, "FOOTSWITCH", "Click to switch the effect on or off. Hold it down and the sweep speeds up; let go and it eases back, like a rotating speaker changing gear.",
                  [this] { return String (! proc.isEngaged() ? "Off" : foot.isRamping() ? "Speeding up" : "On"); });
        modeAtt.sendInitialUpdate();
    }

    String name() const override { return "HYPNOTIST"; }
    String job() const override { return "Five kinds of movement in one pedal"; }
    String intro() const override { return "MODE picks the movement. SPEED sets how fast, DEPTH sets how much. Watch the spiral: one turn is one sweep. Touch any knob and this panel tells you what it does."; }
    String learnText() const override { return "HOW MODULATION WORKS"; }
    StringArray starters() const override { StringArray s; for (int i = 0; i < proc.getNumPrograms(); ++i) s.add (proc.getProgramName (i).fromFirstOccurrenceOf ("Starter: ", false, false)); return s; }
    int chosenStarter() const override { return proc.getChosenProgram(); }
    void pickStarter (int i) override { proc.setCurrentProgram (i); }
    String starterBlurb (int i) const override { return HypnotistProcessor::getStarterBlurb (i); }
    void setupSelector (ComboBox& b, String& label, String& hint) override
    {
        label = "SPEED FOLLOWS"; hint = "FREE uses the SPEED knob. Pick a note value to lock one sweep to your DAW's tempo, so the spiral turns in time with the beat.";
        b.addItemList (HypnotistProcessor::syncChoices(), 1);
        syncAtt = std::make_unique<Gear::APVTS::ComboBoxAttachment> (proc.apvts, ParamID::sync, b);
    }
    void releaseSelector() override { syncAtt.reset(); }
    StringArray readout() const override
    {
        const float hz = jmax (0.01f, spiral.lastTelemetry().rateHz), T = 1.0f / hz;
        return { "MODE", HypnotistProcessor::modeNames()[mode], "PEDAL", ! proc.isEngaged() ? "Bypassed" : foot.isRamping() ? "Speeding up" : "On",
                 "SWEEPS / SEC", String (hz, hz < 1.0f ? 2 : 1), "ONE SWEEP", T < 1.0f ? String (roundToInt (T * 1000.0f)) + " ms" : String (T, 1) + " s" };
    }

protected:
    String liveState() const override { return String (mode) + String ((int) proc.isEngaged()) + String ((int) foot.isPressed()); }
    void paintUnder (Graphics& g) override
    {
        static const float ang[] = { -81.0f, -40.4f, 0.0f, 39.0f, 80.5f };
        const char* n[] = { "CHORUS", "VIBRATO", "PHASER", "FLANGER", "TREM" };
        const Point<float> c { 184.0f, 451.6f };
        for (int i = 0; i < 5; ++i)
        {
            const bool on = i == mode;
            Gear::text (g, n[i], Rectangle<float> (70.0f, 14.0f).withCentre (kNames[i]), 9.6f, true, 0.12f, on ? Colours::white : Colour (0xff8b9198), Justification::centred);
            const auto p = c.getPointOnCircumference (40.0f, degreesToRadians (ang[i]));
            if (on) { ColourGradient gl (RigUI::azure.withAlpha (0.8f), p.x, p.y, RigUI::azure.withAlpha (0.0f), p.x + 8.0f, p.y, true); g.setGradientFill (gl); g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (p)); }
            g.setColour (on ? Colour (0xffbfeaff) : Colour (0xff747a80)); g.fillEllipse (Rectangle<float> (4.4f, 4.4f).withCentre (p));
        }
        Path l; l.addRoundedRectangle (-1.7f, -21.0f, 3.4f, 13.5f, 1.2f);
        const auto rot = AffineTransform::rotation (degreesToRadians (ang[mode])).translated (c.x, c.y);
        g.setColour (RigUI::azure.withAlpha (0.35f)); g.strokePath (l, PathStrokeType (3.4f), rot); g.setColour (Colour (0xff7fd3f4)); g.fillPath (l, rot);
        Gear::led (g, { 251.0f, 628.0f }, proc.isEngaged());
        if (foot.isPressed()) Gear::pressed (g, { 184.0f, 628.0f });
    }
private:
    static inline const Point<float> kNames[5] { { 113.0f, 441.0f }, { 135.0f, 407.0f }, { 184.0f, 392.0f }, { 233.0f, 407.0f }, { 251.0f, 441.0f } };
    HypnotistProcessor& proc; Spiral spiral; Gear::Hit spiralHit, modeHit; int mode = 0; ParameterAttachment modeAtt; Footswitch foot;
    std::unique_ptr<Gear::APVTS::ComboBoxAttachment> syncAtt;
};

std::unique_ptr<juce::Component> makePage (juce::AudioProcessor& p)
{ return std::make_unique<Gear::PedalPage> (std::make_unique<HypnotistView> (dynamic_cast<HypnotistProcessor&> (p))); }
