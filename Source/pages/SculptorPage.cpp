// The Sculptor's page in The Rig. Included inside namespace rig_sculptor.
class SculptorView : public Gear::PedalView
{
public:
    explicit SculptorView (SculptorProcessor& p)
        : PedalView ("gear_sculptor.png"), proc (p), screen (p), glass ("glass_sculptor.png"),
          engage (*p.apvts.getParameter (ParamID::engage)), boost (*p.apvts.getParameter (ParamID::boost))
    {
        screen.setBounds (at (184, 169, 212, 212)); addAndMakeVisible (screen);
        glass.setBounds (at (184, 169, 212, 212));  addAndMakeVisible (glass);
        describe (screen, "THE SCREEN", kHintScreen);

        auto add = [this] (const char* id, float x, float y, Gear::Knob::Style st, float d, const char* name, float pips = 0.0f)
        {
            String h; for (auto& k : kKnobHints) if (String (k.id) == id) h = String (k.hint).fromFirstOccurrenceOf (": ", false, false);
            h = h.substring (0, 1).toUpperCase() + h.substring (1);
            auto& k = knob (proc.apvts, id, x, y, st, d, name, h, pips);
            k.onValueChange = [this, &k, id] { if (k.isMouseOverOrDragging()) screen.touched (id); };
        };
        using K = Gear::Knob;
        add (ParamID::low, 66.5f, 345.5f, K::black, 53, "LOW"); add (ParamID::mid, 184, 345.5f, K::black, 53, "MID"); add (ParamID::high, 301, 345.5f, K::black, 53, "HIGH");
        add (ParamID::squeeze, 55.5f, 448, K::chrome, 64, "SQUEEZE", 42.0f);
        add (ParamID::attack, 141, 448, K::black, 53, "ATTACK"); add (ParamID::blend, 226, 448, K::black, 53, "BLEND"); add (ParamID::level, 312, 448, K::black, 53, "LEVEL");

        engage.setBounds (at (57, 623, 63, 63)); boost.setBounds (at (310, 623, 63, 63));
        for (auto* f : { &engage, &boost }) { f->setMouseCursor (MouseCursor::PointingHandCursor); f->onChange = [this] { repaint(); }; addAndMakeVisible (f); }
        describe (engage, "ENGAGE", "Switches The Sculptor on or off. Off, your guitar passes straight through.", [this] { return String (proc.isEngaged() ? "On" : "Off"); });
        describe (boost, "BOOST", "A clean +6 dB jump at the very end, for solos. It works with ENGAGE off too, as a plain volume boost.", [this] { return String (proc.isBoosted() ? "On" : "Off"); });
    }

    String name() const override { return "SCULPTOR"; }
    String job() const override { return "Evens out your playing, then shapes it"; }
    String intro() const override { return "Play, then stomp ENGAGE. The white line on the screen is what you play. The blue line is what comes out. Touch any knob and this panel tells you what it does."; }
    String learnText() const override { return "HOW COMPRESSION WORKS"; }
    StringArray starters() const override { StringArray s; for (int i = 0; i < proc.getNumPrograms(); ++i) s.add (proc.getProgramName (i).fromFirstOccurrenceOf ("Starter: ", false, false)); return s; }
    int chosenStarter() const override { return proc.getChosenProgram(); }
    void pickStarter (int i) override { proc.setCurrentProgram (i); screen.touched (ParamID::squeeze); }
    String starterBlurb (int i) const override { return SculptorProcessor::getStarterBlurb (i); }
    void setupSelector (ComboBox& b, String& label, String& hint) override
    {
        label = "SCREEN SHOWS"; hint = kHintView;
        b.addItemList (SculptorProcessor::screenViews(), 1);
        b.setSelectedId (proc.screenView.load() + 1, dontSendNotification);
        b.onChange = [this, &b] { proc.screenView = jmax (0, b.getSelectedId() - 1); };
    }
    StringArray tips() const override { return { "Stomp ENGAGE to hear before and after.", "Turn a knob: the screen shows what it changes.", "BOOST works on its own, for a clean solo lift." }; }
    StringArray readout() const override
    {
        auto gr = [this] (int b) { return ! proc.isEngaged() ? String ("Off") : screen.isLive() ? String (CharPointer_UTF8 ("\xe2\x88\x92")) + String (proc.telemetry.grDb[(size_t) b].load(), 1) + " dB" : String ("Play"); };
        return { "SQUEEZING LOW", gr (0), "SQUEEZING MID", gr (1), "SQUEEZING HIGH", gr (2), "PEDAL", proc.isEngaged() ? (proc.isBoosted() ? "On + boost" : "On") : (proc.isBoosted() ? "Boost only" : "Bypassed") };
    }

protected:
    String liveState() const override
    { return String ((int) proc.isEngaged()) + String ((int) proc.isBoosted()) + (proc.isEngaged() && screen.isLive() ? String (proc.telemetry.grDb[1].load(), 1) : String()); }
    void paintUnder (Graphics& g) override
    {
        if (proc.isEngaged())
            Gear::text (g, screen.isLive() ? String (CharPointer_UTF8 ("\xe2\x88\x92")) + String (proc.telemetry.grDb[1].load(), 1) + " dB" : String ("READY"), { 263.0f, 47.0f, 80.0f, 16.0f }, 11.5f, true, 0.06f, Colour (0xffe6eef2), Justification::centredRight);
        Gear::led (g, { 122.6f, 623.0f }, proc.isEngaged()); Gear::led (g, { 244.7f, 623.0f }, proc.isBoosted());
        if (engage.isPressed()) Gear::pressed (g, { 57.0f, 623.0f });
        if (boost.isPressed())  Gear::pressed (g, { 310.0f, 623.0f });
    }
private:
    SculptorProcessor& proc; ScreenView screen; Gear::Glass glass; Footswitch engage, boost;
};

std::unique_ptr<juce::Component> makePage (juce::AudioProcessor& p)
{ return std::make_unique<Gear::PedalPage> (std::make_unique<SculptorView> (dynamic_cast<SculptorProcessor&> (p))); }
