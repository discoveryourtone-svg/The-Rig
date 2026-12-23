// The Engine's page in The Rig. Included inside namespace rig_engine.
class EngineView : public Gear::PedalView
{
    // The needle, its shadow, then the hub and glass on top.
    class Dial : public BoostGauge
    {
    public:
        Dial() : glass ("glass_engine.png") {}
        void paint (Graphics& g) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            const float a = reading() / 30.0f * MathConstants<float>::pi * 0.75f;
            Path n; n.addTriangle (-3.2f, 18.0f, 3.2f, 18.0f, 0.0f, -101.0f);
            const auto rot = AffineTransform::rotation (a).translated (c.x, c.y);
            g.setColour (Colours::black.withAlpha (0.10f)); g.strokePath (n, PathStrokeType (3.0f), rot.translated (4.0f, 7.0f));
            g.setColour (Colours::black.withAlpha (0.20f)); g.fillPath (n, rot.translated (4.0f, 7.0f));
            g.setGradientFill (ColourGradient (Colour (0xff050506), c.x, c.y, Colour (0xff3a3d41), c.getPointOnCircumference (100.0f, a).x, c.getPointOnCircumference (100.0f, a).y, false));
            g.fillPath (n, rot);
            glass.draw (g, getLocalBounds().toFloat());
        }
    private:
        Gear::Bitmap glass;
    };
    class Foot : public Footswitch
    {
    public:
        using Footswitch::Footswitch;
        void paint (Graphics& g) override { if (isMouseButtonDown()) Gear::pressed (g, getLocalBounds().toFloat().getCentre()); }
    };

public:
    explicit EngineView (EngineRoomProcessor& p)
        : PedalView ("gear_engine.png"), proc (p), foot (*p.apvts.getParameter (ParamID::bypass)),
          modeAtt (*p.apvts.getParameter (ParamID::mode), [this] (float v) { mode = jlimit (0, 2, roundToInt (v)); repaint(); }),
          togs { Gear::Bitmap ("toggle_engine_l.png"), Gear::Bitmap ("toggle_engine_c.png"), Gear::Bitmap ("toggle_engine_r.png") }
    {
        dial.setBounds (at (184, 176.5f, 230, 230)); addAndMakeVisible (dial);
        describe (dial, "THE GAUGE", "Shows how hard you're pushing the circuit, live. On the VAC side it's clean. Swing into BOOST and it breaks up into dirt.",
                  [this] { return ! proc.isEngaged() ? String ("Off") : dial.reading() < 0.0f ? String ("Clean") : dial.reading() < 15.0f ? String ("Breaking up") : String ("Full dirt"); });
        using K = Gear::Knob;
        knob (p.apvts, ParamID::level, 57, 377.6f, K::black, 59, "VOLUME", "Overall loudness. At 5 it matches your volume with the pedal off, so you hear the change in tone and not just \"louder\".");
        knob (p.apvts, ParamID::drive, 184, 373.6f, K::chrome, 90, "DRIVE", "How hard you push the circuit. Turn right for more grit. Overdrive likes 3 to 6, distortion 4 to 8, fuzz 5 to 9.", 56.0f);
        knob (p.apvts, ParamID::tone, 311, 377.6f, K::black, 59, "TONE", "Left is darker and warmer, right is brighter and sharper. Too fizzy? Turn it left a little.");
        modeHit.setBounds (at (184, 486, 130, 58)); addAndMakeVisible (modeHit);
        modeHit.onDown = [this] (Point<float> d)
        {
            int m = d.x < -22.0f ? 0 : d.x > 22.0f ? 2 : (d.y > 12.0f ? 1 : (mode + 1) % 3);
            modeAtt.setValueAsCompleteGesture ((float) m);
        };
        describe (modeHit, "TYPE OF DIRT", "OD (overdrive) is warm grit, like a small amp turned up. DIST (distortion) is tighter and heavier, for chunky riffs. FUZZ is wild and woolly. Click a name to switch.",
                  [this] { return String (mode == 0 ? "Overdrive" : mode == 1 ? "Distortion" : "Fuzz"); });
        foot.setBounds (at (184, 623.5f, 63, 63)); foot.setMouseCursor (MouseCursor::PointingHandCursor); addAndMakeVisible (foot);
        foot.onChange = [this] { repaint(); };
        describe (foot, "FOOTSWITCH", "Click to switch the pedal in or out. The light shows when it's on.", [this] { return String (proc.isEngaged() ? "On" : "Off"); });
        modeAtt.sendInitialUpdate();
        needle.fn = [this] { dial.setReading (proc.getPushDb(), proc.isEngaged()); dial.advance (1.0f / 60.0f); };
        needle.startTimerHz (60);
    }

    String name() const override { return "ENGINE"; }
    String job() const override { return "Overdrive, distortion and fuzz"; }
    String intro() const override { return "Pick your dirt with the little switch, then set how much with DRIVE. Dig in and watch the needle swing from clean into BOOST. Touch any knob and this panel tells you what it does."; }
    String learnText() const override { return "HOW DRIVE WORKS"; }
    StringArray starters() const override { StringArray s; for (int i = 0; i < proc.getNumPrograms(); ++i) s.add (proc.getProgramName (i).fromFirstOccurrenceOf ("Starter: ", false, false)); return s; }
    int chosenStarter() const override { return proc.getChosenProgram(); }
    void pickStarter (int i) override { proc.setCurrentProgram (i); }
    String starterBlurb (int i) const override
    {
        static const char* b[] = { "Warm overdrive that cleans up when you play softly. The best first dirty sound.",
                                   "Hardly any drive, more volume. It pushes the amp so the amp does the growling.",
                                   "Distortion with bite. Power chords stay tight and riffs punch through.",
                                   "Thick, heavy distortion. Big sustained chords, best with palm mutes.",
                                   "Loud, woolly fuzz for big single-note riffs.",
                                   "Fuzz with the drive low, so notes spit and die. Weird on purpose." };
        return isPositiveAndBelow (i, 6) ? b[i] : "";
    }
    StringArray tips() const override { return { "Turn the guitar's volume down to clean it up.", "Click OD, DIST or FUZZ to flip the switch.", "Match VOLUME to the pedal off, then compare." }; }
    StringArray readout() const override
    { return { "TYPE", mode == 0 ? "Overdrive" : mode == 1 ? "Distortion" : "Fuzz", "PEDAL", proc.isEngaged() ? "On" : "Bypassed",
               "DRIVE", proc.apvts.getParameter (ParamID::drive)->getCurrentValueAsText(), "TONE", proc.apvts.getParameter (ParamID::tone)->getCurrentValueAsText(),
               "VOLUME", proc.apvts.getParameter (ParamID::level)->getCurrentValueAsText(), "SOUND", ! proc.isEngaged() ? "Dry" : dial.reading() < 0.0f ? "Clean" : dial.reading() < 15.0f ? "Breaking up" : "Full dirt" }; }

protected:
    String liveState() const override { return String (mode) + String ((int) proc.isEngaged()); }
    void paintUnder (Graphics& g) override
    {
        togs[(size_t) mode].draw (g, { 144.0f, 440.0f, 80.0f, 80.0f });
        const Rectangle<float> dots[] = { { 134.0f, 489.0f, 5.0f, 5.0f }, { 181.5f, 514.5f, 5.0f, 5.0f }, { 230.0f, 489.0f, 5.0f, 5.0f } };
        g.setColour (Colour (0xff329dd2)); g.fillEllipse (dots[mode]);
        Gear::led (g, { 271.0f, 623.5f }, proc.isEngaged());
    }
private:
    struct Tick : juce::Timer { std::function<void()> fn; void timerCallback() override { if (fn) fn(); } };
    EngineRoomProcessor& proc; Dial dial; Foot foot; Gear::Hit modeHit; int mode = 0; ParameterAttachment modeAtt;
    std::array<Gear::Bitmap, 3> togs; Tick needle;
};

std::unique_ptr<juce::Component> makePage (juce::AudioProcessor& p)
{ return std::make_unique<Gear::PedalPage> (std::make_unique<EngineView> (dynamic_cast<EngineRoomProcessor&> (p))); }
