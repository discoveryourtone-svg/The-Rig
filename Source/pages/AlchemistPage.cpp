// The Alchemist's page in The Rig. Included inside namespace rig_alchemist.
class AlchemistView : public Gear::PedalView
{
public:
    explicit AlchemistView (AlchemistProcessor& p)
        : PedalView ("gear_alchemist.png"), proc (p), screen (p), glass ("glass_alchemist.png"),
          toggle (*p.apvts.getParameter (ParamID::voice)),
          foot (*p.apvts.getParameter (ParamID::bypass), *p.apvts.getParameter (ParamID::runaway)),
          togU ("toggle_alchemist_u.png"), togD ("toggle_alchemist_d.png")
    {
        screen.setBounds (at (184.5f, 160.5f, 296, 200)); addAndMakeVisible (screen);
        glass.setBounds (screen.getBounds()); addAndMakeVisible (glass);
        screenHit.setBounds (screen.getBounds()); screenHit.setMouseCursor (MouseCursor::NormalCursor); addAndMakeVisible (screenHit);
        describe (screenHit, "THE SCREEN", "Your echoes, as a game. Each time the ball crosses the court you hear one repeat. Faster ball, shorter delay. Longer rally, more echoes. Round ball is WARM, square is CLEAN.",
                  [this] { return String (roundToInt (ms())) + " ms"; });
        using K = Gear::Knob;
        const Colour ember (0xffff6a2b);
        auto& time = knob (p.apvts, ParamID::time, 58, 369, K::brassBig, 69, "TIME", "The gap between echoes, from 40 ms (slapback) to 1.2 seconds (huge). Turning it takes over from TAP.", 45.0f, ember);
        time.onDragStart = [this] { screen.flashTime(); }; time.onValueChange = [this] { screen.flashTime(); };
        knob (p.apvts, ParamID::feedback, 155, 369, K::brass, 54, "FEEDBACK", "How many echoes you hear. Low gives one or two. High gives a long trail that fades slowly.");
        knob (p.apvts, ParamID::mix, 241, 369, K::brass, 54, "MIX", "How loud the echoes are. Your own guitar always stays at full level underneath.");
        knob (p.apvts, ParamID::space, 38, 468, K::brass, 48, "SPACE", "The size of the room the reverb puts you in, from a small ROOM to a CATHEDRAL. The lit needle shows where you are.");
        knob (p.apvts, ParamID::verb, 331, 468, K::brass, 48, "VERB", "How much reverb. At zero there's none. Turn it up to place your playing in the space you picked.");
        toggle.setBounds (at (322, 380, 56, 104)); toggle.onChange = [this] { repaint(); }; addAndMakeVisible (toggle);
        describe (toggle, "WARM / CLEAN", "WARM is darker with a gentle wobble, like an old tape echo. CLEAN repeats your guitar exactly.", [this] { return String (toggle.isWarm() ? "Warm" : "Clean"); });
        foot.setBounds (at (57, 623.5f, 63, 63)); foot.onChange = [this] { repaint(); }; addAndMakeVisible (foot);
        describe (foot, "ON / OFF", "Click to switch the echoes in or out. They ring out naturally when you switch off. Hold it down and the echoes run away, building on themselves until you let go.",
                  [this] { return String (runaway() ? "Runaway" : proc.isEngaged() ? "On" : "Off"); });
        tap.setBounds (at (311, 623.5f, 63, 63)); tap.setMouseCursor (MouseCursor::PointingHandCursor); addAndMakeVisible (tap);
        tap.onTap = [this] { proc.tap(); screen.flashTime(); tapLit = Time::getMillisecondCounterHiRes(); }; tap.onChange = [this] { repaint(); };
        describe (tap, "TAP", "Click 2 to 4 times in time with the music and the echoes lock to your tempo. TAP rests while TIME follows your DAW.",
                  [this] { return String (roundToInt (60000.0f / jmax (1.0f, ms()))) + " BPM"; });
    }

    String name() const override { return "ALCHEMIST"; }
    String job() const override { return "Echoes and rooms"; }
    String intro() const override { return "TIME is the gap between echoes, FEEDBACK is how many. SPACE picks the room, VERB sets how much of it. Play a note and it serves the ball. Touch any knob and this panel tells you what it does."; }
    String learnText() const override { return "HOW ECHO AND REVERB WORK"; }
    StringArray starters() const override { StringArray s; for (int i = 0; i < proc.getNumPrograms(); ++i) s.add (proc.getProgramName (i).fromFirstOccurrenceOf ("Starter: ", false, false)); return s; }
    int chosenStarter() const override { return proc.getChosenProgram(); }
    void pickStarter (int i) override { proc.setCurrentProgram (i); screen.flashTime(); }
    String starterBlurb (int i) const override
    {
        static const char* b[] = { "One quick echo right behind the note. Rockabilly and country live here.",
                                   "Echoes that land between your notes. Play steady and it sounds like two guitars.",
                                   "Soft, dark repeats on the beat, like an old tape machine.",
                                   "Long, warm echoes in a big hall. Play one note and let it hang.",
                                   "No echo at all, just a small room round your guitar.",
                                   "Slow echoes melting into a cathedral. Best with slow, held notes." };
        return isPositiveAndBelow (i, 6) ? b[i] : "";
    }
    void setupSelector (ComboBox& b, String& label, String& hint) override
    {
        label = "TIME FOLLOWS"; hint = "FREE uses the TIME knob and TAP. Pick a note value to lock the echoes to your DAW's tempo.";
        b.addItemList (AlchemistProcessor::syncChoices(), 1);
        syncAtt = std::make_unique<Gear::APVTS::ComboBoxAttachment> (proc.apvts, ParamID::sync, b);
    }
    void releaseSelector() override { syncAtt.reset(); }
    StringArray tips() const override { return { "Click TAP in time with the song.", "Hold ON and the echoes run away.", "Turn VERB to zero for echoes only." }; }
    StringArray readout() const override
    {
        const float fb = val (ParamID::feedback) / 100.0f;
        const int e = runaway() ? 99 : echoesFor (0.95f * std::pow (fb, 0.85f) * (toggle.isWarm() ? 0.916f : 0.996f));
        return { "ECHO GAP", String (roundToInt (ms())) + " ms", "TEMPO", String (roundToInt (60000.0f / jmax (1.0f, ms()))) + " BPM",
                 "ECHOES", e >= 99 ? String ("Endless") : String (e), "ROOM", val (ParamID::verb) < 0.5f ? String ("None") : AlchemistProcessor::spaceName (val (ParamID::space)),
                 "SOURCE", proc.isSynced() ? "Your DAW" : proc.isTimeFromTap() ? "Your taps" : "TIME knob", "PEDAL", runaway() ? "Runaway" : proc.isEngaged() ? "On" : "Bypassed" };
    }

protected:
    String liveState() const override
    { return String (roundToInt (ms())) + "|" + String (val (ParamID::space), 3) + String (val (ParamID::verb), 0) + String ((int) proc.isEngaged()) + String ((int) toggle.isWarm()) + String ((int) runaway()) + String ((int) tapOn()); }
    void paintUnder (Graphics& g) override
    {
        const float t = ms();
        const String s = String (roundToInt (t)) + " ms  " + String (CharPointer_UTF8 ("\xc2\xb7")) + "  " + String (roundToInt (60000.0f / jmax (1.0f, t))) + " BPM";
        const Rectangle<float> win { 104.0f, 270.0f, 161.0f, 28.0f };
        Gear::text (g, s, win.translated (0.0f, 0.5f), 13.5f, true, 0.06f, RigUI::azure.withAlpha (0.5f), Justification::centred);
        Gear::text (g, s, win, 13.5f, true, 0.06f, Colour (0xff9fe2f7), Justification::centred);
        // the lit needle
        const float x = 70.0f + 23.0f + 181.0f * jlimit (0.0f, 1.0f, val (ParamID::space)), on = 0.45f + 0.55f * jmin (1.0f, val (ParamID::verb) / 40.0f);
        const Colour ember (0xffff5a2c);
        g.saveState(); g.reduceClipRegion (Rectangle<int> (71, 444, 226, 51));
        for (float k : { 9.0f, 5.0f, 2.6f }) { g.setColour (ember.withAlpha (0.16f * on)); g.fillRoundedRectangle (x - k, 446.0f, 2.0f * k, 47.0f, k); }
        g.setColour (ember.interpolatedWith (Colours::white, 0.35f).withAlpha (on)); g.fillRoundedRectangle (x - 1.3f, 446.0f, 2.6f, 47.0f, 1.3f);
        g.restoreState();
        (toggle.isWarm() ? togU : togD).draw (g, { 282.0f, 340.0f, 80.0f, 80.0f });
        Gear::led (g, { 123.0f, 623.5f }, proc.isEngaged(), runaway() ? Colour (0xffff5a2c) : RigUI::azure); Gear::led (g, { 245.0f, 623.5f }, tapOn());
        if (foot.isPressed()) Gear::pressed (g, { 57.0f, 623.5f });
        if (tap.isPressed())  Gear::pressed (g, { 311.0f, 623.5f });
    }
private:
    float val (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    bool runaway() const { return val (ParamID::runaway) > 0.5f; }
    float ms() const { return proc.telemetry.audioRunning || proc.isTimeFromTap() || proc.isSynced() ? proc.telemetry.delayMs.load() : val (ParamID::time); }
    bool tapOn() const     // blinks in time with the echoes
    { return proc.isEngaged() && std::fmod (Time::getMillisecondCounterHiRes() - tapLit, (double) jmax (60.0f, ms())) < jmin (110.0, ms() * 0.4); }
    AlchemistProcessor& proc; RallyScreen screen; Gear::Glass glass; Gear::Hit screenHit; ToggleHit toggle; OnFootswitch foot; TapFootswitch tap;
    Gear::Bitmap togU, togD; double tapLit = 0.0;
    std::unique_ptr<Gear::APVTS::ComboBoxAttachment> syncAtt;
};

std::unique_ptr<juce::Component> makePage (juce::AudioProcessor& p)
{ return std::make_unique<Gear::PedalPage> (std::make_unique<AlchemistView> (dynamic_cast<AlchemistProcessor&> (p))); }
