// The Cabinet's page in The Rig: the lit cab with its speakers showing and a mic you can drag.
// Included inside namespace rig_cabinet.
class CabStage : public juce::Component
{
public:
    explicit CabStage (CabinetProcessor& p)
        : proc (p), posAtt (*p.apvts.getParameter (ParamID::micPos), [this] (float v) { pos = v; repaint(); }),
          distAtt (*p.apvts.getParameter (ParamID::micDist), [this] (float v) { dist = v; repaint(); }),
          open2 ("cab_open_2x12.png"), open4 ("cab_open_4x12.png"), head ("amp_head.png")
    {
        mics[0] = Gear::Bitmap ("mic_dynamic.png"); mics[1] = Gear::Bitmap ("mic_ribbon.png");
        shadows[0] = Gear::asset ("mic_dynamic_shadow.png"); shadows[1] = Gear::asset ("mic_ribbon_shadow.png");
        posAtt.sendInitialUpdate(); distAtt.sendInitialUpdate();
        setMouseCursor (MouseCursor::LeftRightResizeCursor);
    }

    void paint (Graphics& g) override
    {
        const auto s = proc.currentSettings();
        const auto L = layout (s.cab == CabLibrary::fourTwelve);
        g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (L.cab.getX() + 20.0f, L.floor - 9.0f, L.cab.getWidth() - 40.0f, 26.0f);
        (L.four ? open4 : open2).draw (g, L.cab);
        L.stack.contactShadow (g);
        head.draw (g, L.stack.head);

        // the path the mic travels: middle of the cone to its edge
        const auto edge = L.cone.translated (L.r, 0.0f), tip = L.cone.translated (L.r * pos, 0.0f);
        const auto blue = Colour (0xff7fd3f4);
        g.setColour (Colours::black.withAlpha (0.5f)); g.drawLine ({ L.cone, edge }, 4.0f);
        g.setGradientFill (ColourGradient (blue, L.cone.x, 0, blue.withAlpha (0.35f), edge.x, 0, false)); g.drawLine ({ L.cone, edge }, 1.6f);
        for (float t : { 0.0f, 0.5f, 1.0f }) { const auto q = L.cone.translated (L.r * t, 0.0f); g.setColour (blue); g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (q)); }
        const int m = s.ribbon ? 1 : 0;
        const float k = L.ppm * 0.36f * 1.22f, scale = k * (1.0f + 0.26f * dist);
        auto place = [] (Point<float> at, float size) { return Rectangle<float> (at.x - size * 390.0f / 1080.0f, at.y - size * 180.0f / 1080.0f, size, size); };
        g.setOpacity (0.62f - 0.32f * dist);
        g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        g.drawImage (shadows[m], place (tip.translated (-10.0f - 34.0f * dist, 16.0f + 30.0f * dist), scale));
        g.setOpacity (1.0f);
        mics[m].draw (g, place (tip, scale));

        if (! proc.isEngaged()) { g.setColour (Colour (0xff0b0c0f).withAlpha (0.6f)); g.fillRect (getLocalBounds()); }
        auto pill = [&g] (const char* t, Point<float> c, bool lit)
        {
            auto r = Rectangle<float> (74.0f, 19.0f).withCentre (c);
            g.setColour (Colour (0xe60b0d10)); g.fillRoundedRectangle (r, 9.5f);
            g.setColour (lit ? RigUI::azure : Colour (0xff3a424b)); g.drawRoundedRectangle (r, 9.5f, 1.0f);
            Gear::text (g, t, r, 9.5f, true, 0.14f, lit ? Colours::white : Colour (0xffaab2ba), Justification::centred);
        };
        pill ("BRIGHTER", L.cone.translated (-26.0f, -L.r * 0.70f), pos < 0.34f); pill ("WARMER", edge.translated (-2.0f, -L.r * 0.70f), pos > 0.66f);
    }

    void mouseDown (const MouseEvent& e) override { posAtt.beginGesture(); set (e); }
    void mouseDrag (const MouseEvent& e) override { set (e); }
    void mouseUp (const MouseEvent&) override { posAtt.endGesture(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { distAtt.setValueAsCompleteGesture (jlimit (0.0f, 1.0f, dist - w.deltaY * 0.35f)); }

private:
    struct Layout { Rectangle<float> cab; Point<float> cone; float r, ppm, floor; bool four; AmpStack stack; };
    Layout layout (bool four) const
    {
        // the two renders: pixels per metre, middle of the box, speaker positions (metres)
        const float iw = four ? 1300.0f : 1500.0f, ih = four ? 1342.0f : 950.0f, ppm = four ? 1592.5f : 1849.8f, cy = four ? 658.3f : 460.2f;
        const float half = four ? 0.3775f : 0.2225f, sx = four ? 0.178f : 0.172f, sy = four ? 0.172f : 0.0f;
        const float floor = 580.0f, bottom = cy + (half + 0.0140f) * ppm;
        const AmpStack st (four, jmin ((floor - 14.0f) / AmpStack::totalH (four), 545.0f / AmpStack::cabW (four)), (float) getWidth() * 0.5f, floor);     // the whole amp and cab in view
        const float k = st.scale / ppm;
        Rectangle<float> r ((float) getWidth() * 0.5f - iw * k * 0.5f, floor - bottom * k, iw * k, ih * k);
        return { r, { r.getCentreX() + sx * ppm * k, r.getY() + (cy + sy * ppm) * k }, 0.120f * ppm * k, ppm * k, floor, four, st };
    }
    void set (const MouseEvent& e)
    {
        const auto L = layout (proc.currentSettings().cab == CabLibrary::fourTwelve);
        posAtt.setValueAsPartOfGesture (jlimit (0.0f, 1.0f, (e.position.x - L.cone.x) / L.r));
    }
    CabinetProcessor& proc; float pos = 0.45f, dist = 0.2f; ParameterAttachment posAtt, distAtt;
    Gear::Bitmap open2, open4, head, mics[2]; Image shadows[2];
};

//==============================================================================
// Where your own IR goes.
class IrStage : public juce::Component
{
public:
    explicit IrStage (CabinetProcessor& p) : proc (p) { setMouseCursor (MouseCursor::PointingHandCursor); }
    bool hover = false; String error;
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre (500.0f, 340.0f);
        Gear::panel (g, r);
        Path b, d; b.addRoundedRectangle (r.reduced (16.0f), 10.0f); const float dash[] = { 6.0f, 5.0f };
        PathStrokeType (hover ? 2.4f : 1.4f).createDashedStroke (d, b, dash, 2);
        if (hover) { g.setColour (RigUI::azure.withAlpha (0.14f)); g.fillPath (b); }
        g.setColour (hover ? RigUI::azure : Colour (0xff46505a)); g.fillPath (d);
        const auto ir = proc.getUserIR();
        auto t = r.reduced (40.0f, 0.0f);
        if (ir != nullptr)
        {
            Gear::text (g, "YOUR IR IS LOADED", t.withHeight (16.0f).translated (0.0f, 38.0f), 10.5f, true, 0.24f, RigUI::azure, Justification::centred);
            Gear::text (g, proc.getUserIRName(), t.withHeight (30.0f).translated (0.0f, 58.0f), 22.0f, true, 0.0f, Colours::white, Justification::centred);
            const int len = jmin (ir->buffer.getNumSamples(), (int) (ir->sampleRate * 0.2)); const float peak = jmax (1.0e-6f, ir->buffer.getMagnitude (0, 0, len));
            const auto w = t.withHeight (110.0f).translated (0.0f, 104.0f); Path p;
            for (int x = 0; x < (int) w.getWidth(); ++x)
            {
                const int s0 = x * len / (int) w.getWidth(), s1 = jmax (s0 + 1, (x + 1) * len / (int) w.getWidth()); float lo = 0, hi = 0;
                for (int i = s0; i < s1; ++i) { const float v = ir->buffer.getSample (0, i); lo = jmin (lo, v); hi = jmax (hi, v); }
                p.addLineSegment ({ w.getX() + (float) x, w.getCentreY() - hi / peak * 52.0f, w.getX() + (float) x, w.getCentreY() - lo / peak * 52.0f + 0.5f }, 1.0f);
            }
            g.setColour (Colour (0xff7fd3f4)); g.fillPath (p);
        }
        else
        {
            Gear::text (g, "Drop a .wav here", t.withHeight (40.0f).translated (0.0f, 86.0f), 28.0f, true, 0.0f, Colours::white, Justification::centred);
            Gear::text (g, "An IR is a recording of one cab, one mic and one room.", t.withHeight (20.0f).translated (0.0f, 134.0f), 14.5f, false, 0.0f, Colour (0xffaab2ba), Justification::centred);
            Gear::text (g, "Until you load one, you'll hear no cab at all.", t.withHeight (20.0f).translated (0.0f, 156.0f), 14.5f, false, 0.0f, Colour (0xffaab2ba), Justification::centred);
        }
        if (error.isNotEmpty()) Gear::text (g, error, t.withHeight (18.0f).translated (0.0f, 224.0f), 13.0f, true, 0.0f, Colour (0xffffb27a), Justification::centred);
        for (int i = 0; i < (ir != nullptr ? 2 : 1); ++i)
        {
            const auto q = button (i); g.setColour (i == 0 ? RigUI::azure : Colour (0xff1c2127)); g.fillRoundedRectangle (q, 8.0f);
            if (i) { g.setColour (Colour (0xff3a424b)); g.drawRoundedRectangle (q, 8.0f, 1.0f); }
            Gear::text (g, i ? "CLEAR" : ir != nullptr ? "LOAD ANOTHER" : "CHOOSE A FILE", q, 11.5f, true, 0.12f, Colours::white, Justification::centred);
        }
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (button (0).contains (e.position))
        {
            chooser = std::make_unique<FileChooser> ("Choose an impulse response", File(), "*.wav;*.wave");
            SafePointer<IrStage> safe (this);
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe] (const FileChooser& fc)
            { if (safe != nullptr && fc.getResult() != File()) { safe->error = safe->proc.loadUserIR (fc.getResult()); safe->repaint(); } });
        }
        else if (proc.getUserIR() != nullptr && button (1).contains (e.position)) { error = {}; proc.clearUserIR(); repaint(); }
    }
private:
    Rectangle<float> button (int i) const
    {
        const bool two = proc.getUserIR() != nullptr;
        return Rectangle<float> (150.0f, 40.0f).withCentre ({ (float) getWidth() * 0.5f + (two ? (i ? 82.0f : -82.0f) : 0.0f), (float) getHeight() * 0.5f + 100.0f });
    }
    CabinetProcessor& proc; std::unique_ptr<FileChooser> chooser;
};

//==============================================================================
class CabinetPage : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit CabinetPage (CabinetProcessor& p)
        : proc (p), stage (p), ir (p),
          cabAtt (*p.apvts.getParameter (ParamID::cab), [this] (float) { refresh(); }), micAtt (*p.apvts.getParameter (ParamID::micType), [this] (float) { refresh(); }),
          bypAtt (*p.apvts.getParameter (ParamID::bypass), [this] (float) { refresh(); }),
          lowCut (p.apvts, ParamID::lowCut, Gear::Knob::black, 48.0f), highCut (p.apvts, ParamID::highCut, Gear::Knob::black, 48.0f),
          room (p.apvts, ParamID::room, Gear::Knob::black, 48.0f), output (p.apvts, ParamID::output, Gear::Knob::black, 48.0f),
          distAtt (p.apvts, ParamID::micDist, distance), knobArt ("knob.png"), cab2 ("cab_2x12.png"), cab4 ("cab_4x12.png"), mic0 ("mic_dynamic.png"), mic1 ("mic_ribbon.png")
    {
        setLookAndFeel (&look); setSize (1280, 610); setOpaque (true);
        backdrop.draw = [this] (Graphics& g) { Gear::stage (g, getLocalBounds().toFloat(), { 640.0f, 250.0f }); Gear::panel (g, kL); Gear::panel (g, kR); };
        backdrop.setBounds (getLocalBounds()); addAndMakeVisible (backdrop);
        stage.setBounds (346, 0, 588, 610); addAndMakeVisible (stage); ir.setBounds (stage.getBounds()); addChildComponent (ir);
        words.draw = [this] (Graphics& g) { paintWords (g); }; words.setBounds (getLocalBounds()); addAndMakeVisible (words);

        const int cabs[] = { CabLibrary::twoTwelve, CabLibrary::fourTwelve, CabLibrary::ownIR };
        for (int i = 0; i < 3; ++i)
        {
            hit (cabHits[i], kCab (i)); cabHits[i].onDown = [this, c = cabs[i]] (Point<float>) { cabAtt.setValueAsCompleteGesture ((float) c); };
            describe (cabHits[i], i == 0 ? "2x12 OPEN BACK" : i == 1 ? "4x12 CLOSED BACK" : "YOUR OWN IR", String (CabLibrary::info (cabs[i]).explain).fromFirstOccurrenceOf (": ", false, false));
        }
        for (int i = 0; i < 2; ++i) { hit (micHits[i], kMic (i)); micHits[i].onDown = [this, i] (Point<float>) { micAtt.setValueAsCompleteGesture ((float) i); }; }
        describe (micHits[0], "DYNAMIC MIC", "Punchy and forward. The classic choice for guitar cabs, and the safe place to start.");
        describe (micHits[1], "RIBBON MIC", "Smoother and darker. Lovely when a drive sound is too sharp.");
        hit (power, { kL.getRight() - 76.0f, 44.0f, 54.0f, 26.0f }); power.onDown = [this] (Point<float>) { bypAtt.setValueAsCompleteGesture (proc.isEngaged() ? 1.0f : 0.0f); };
        describe (power, "CAB ON / OFF", "Switch the cab off to hear the difference. Pedals straight into an interface sound thin and fizzy. The cab is what fixes that.", [this] { return String (proc.isEngaged() ? "On" : "Off"); });
        describe (stage, "MIC POSITION", "Drag the mic across the speaker. In the middle it's brighter and cuts through. Out at the edge it's warmer and rounder. Not sure? Start halfway. Scroll to move it closer or further back.",
                  [this] { return proc.apvts.getParameter (ParamID::micPos)->getCurrentValueAsText(); });
        describe (ir, "YOUR OWN IR", "Load a recording of a real cab as a .wav. The mic is already in the recording, so the mic controls step aside.");

        distance.setSliderStyle (Slider::LinearHorizontal); distance.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        distance.setColour (Slider::trackColourId, RigUI::azure); distance.setColour (Slider::backgroundColourId, Colour (0xff2a3038)); distance.setColour (Slider::thumbColourId, Colour (0xffe8edf0));
        distance.setDoubleClickReturnValue (true, 0.2); distance.setBounds ((int) kL.getX() + 16, 514, (int) kL.getWidth() - 32, 24); addAndMakeVisible (distance);
        describe (distance, "MIC DISTANCE", "Close sounds tight and bassy. Moving back thins the low end and adds a little of the room.", [this] { return proc.apvts.getParameter (ParamID::micDist)->getCurrentValueAsText(); });

        struct K { Gear::Knob* k; const char* id; const char* n; const char* h; };
        const K ks[] = { { &lowCut, ParamID::lowCut, "LOW CUT", "Removes rumble below this point. Raise it if your tone sounds muddy or boomy." },
                         { &highCut, ParamID::highCut, "HIGH CUT", "Removes fizz above this point. Lower it if your drive sounds harsh or buzzy." },
                         { &room, ParamID::room, "ROOM", "Adds the sound of the room around the cab. A little stops it sounding dry. A lot sounds like a big space." },
                         { &output, ParamID::output, "OUTPUT", "Overall loudness. Use it to match the level you hear with the cab switched off." } };
        for (int i = 0; i < 4; ++i)
        {
            ks[i].k->setBounds (Rectangle<float> (78.0f, 78.0f).withCentre (kKnob (i)).toNearestInt()); addAndMakeVisible (ks[i].k);
            auto* prm = proc.apvts.getParameter (ks[i].id); describe (*ks[i].k, ks[i].n, ks[i].h, [prm] { return prm->getCurrentValueAsText(); });
        }
        focused = &stage;
        addMouseListener (this, true); refresh(); startTimerHz (20);
    }
    ~CabinetPage() override { stopTimer(); removeMouseListener (this); setLookAndFeel (nullptr); }

    void mouseMove (const MouseEvent& e) override { if (! ModifierKeys::currentModifiers.isAnyMouseButtonDown()) focus (e.originalComponent); }
    void mouseEnter (const MouseEvent& e) override { mouseMove (e); }
    void mouseDown (const MouseEvent& e) override { focus (e.originalComponent); }

    bool isInterestedInFileDrag (const StringArray& f) override { return f.size() == 1 && File (f[0]).hasFileExtension ("wav;wave"); }
    void fileDragEnter (const StringArray&, int, int) override { cabAtt.setValueAsCompleteGesture ((float) CabLibrary::ownIR); ir.hover = true; ir.repaint(); }
    void fileDragExit (const StringArray&) override { ir.hover = false; ir.repaint(); }
    void filesDropped (const StringArray& f, int, int) override { ir.hover = false; ir.error = proc.loadUserIR (File (f[0])); ir.repaint(); }

private:
    static inline const Rectangle<float> kL { 40.0f, 26.0f, 306.0f, 556.0f }, kR { 934.0f, 26.0f, 306.0f, 556.0f };
    static Rectangle<float> kCab (int i) { return { 54.0f, 150.0f + 64.0f * (float) i, 278.0f, 58.0f }; }
    static Rectangle<float> kMic (int i) { return { 54.0f + 142.0f * (float) i, 374.0f, 136.0f, 104.0f }; }
    static Point<float> kKnob (int i) { return { 1013.0f + 148.0f * (float) (i % 2), 397.0f + 104.0f * (float) (i / 2) }; }

    void hit (Gear::Hit& h, Rectangle<float> r) { h.setBounds (r.toNearestInt()); addAndMakeVisible (h); }
    void describe (Component& c, String n, String h, std::function<String()> v = {}) { infos[&c] = { std::move (n), std::move (h), std::move (v) }; }
    void focus (const Component* c)
    {
        for (; c != nullptr && c != this; c = c->getParentComponent())
            if (infos.count (c) != 0) { if (focused != c) { focused = c; words.repaint(); } return; }
    }
    void refresh()
    {
        const bool own = proc.currentSettings().cab == CabLibrary::ownIR;
        stage.setVisible (! own); ir.setVisible (own); distance.setEnabled (! own); distance.setAlpha (own ? 0.3f : 1.0f);
        for (auto& m : micHits) m.setEnabled (! own);
        stage.repaint(); ir.repaint(); words.repaint(); shown = {};
    }
    void timerCallback() override
    {
        const auto s = proc.currentSettings(); const auto user = proc.getUserIR();
        if (stage.isVisible() == (s.cab == CabLibrary::ownIR)) { refresh(); focused = stage.isVisible() ? (const Component*) &stage : &ir; }
        String now; now << s.cab << "|" << s.micPos << "|" << s.micDist << "|" << (int) s.ribbon << "|" << s.lowCutHz << "|" << s.highCutHz << "|" << String::toHexString ((pointer_sized_int) user.get());
        if (now != shape) { shape = now; curve = ResponseModel::compute (s, user.get(), 120); words.repaint(); if (s.cab == CabLibrary::ownIR) ir.repaint(); }
        now << s.room << "|" << s.outputDb << (int) proc.isEngaged();
        if (now != shown) { shown = now; words.repaint(); }
    }
    void card (Graphics& g, Rectangle<float> r, bool on, bool over)
    {
        g.setGradientFill (ColourGradient (on ? RigUI::azure.withAlpha (0.32f) : Colour (0xff1a1e23), r.getX(), r.getY(), on ? RigUI::azure.withAlpha (0.07f) : Colour (0xff121519), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 9.0f); g.setColour (on ? RigUI::azure : over ? Colour (0xff4a535d) : Colour (0xff2a3037)); g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, on ? 1.4f : 1.0f);
    }
    void paintWords (Graphics& g)
    {
        const auto s = proc.currentSettings(); const bool own = s.cab == CabLibrary::ownIR; const auto l = kL.reduced (22.0f, 0.0f), r = kR.reduced (22.0f, 0.0f);
        Gear::text (g, "THE", { l.getX(), 40.0f, 80.0f, 14.0f }, 11.0f, true, 0.42f, RigUI::dim);
        Gear::text (g, "CABINET", { l.getX() - 1.0f, 54.0f, 220.0f, 36.0f }, 31.0f, true, 0.05f, Colours::white);
        Gear::text (g, "Turns fizz into the sound of a real amp", { l.getX(), 91.0f, l.getWidth(), 18.0f }, 13.5f, false, 0.01f, Colour (0xffaab2ba));
        { auto sw = Rectangle<float> (46.0f, 24.0f).withCentre ({ kL.getRight() - 49.0f, 57.0f }); const bool on = proc.isEngaged();
          if (on) { g.setColour (RigUI::azure.withAlpha (0.25f)); g.fillRoundedRectangle (sw.expanded (4.0f), 16.0f); }
          g.setColour (on ? RigUI::azure : Colour (0xff2a2f36)); g.fillRoundedRectangle (sw, 12.0f); g.setColour (on ? Colours::white : RigUI::dim); g.fillEllipse (Rectangle<float> (18.0f, 18.0f).withCentre ({ on ? sw.getRight() - 12.0f : sw.getX() + 12.0f, sw.getCentreY() })); }
        g.setColour (Colour (0xff2b3037)); g.fillRect (l.getX(), 119.0f, l.getWidth(), 1.0f);
        Gear::text (g, "1  PICK A CAB", { l.getX(), 130.0f, l.getWidth(), 14.0f }, 10.0f, true, 0.24f, RigUI::azure);
        const char* cn[] = { "2x12 Open Back", "4x12 Closed Back", "Your Own IR" }; const char* cb[] = { "Fuller and wider. Start here.", "Tight low end. Built for drive.", "Load a .wav you already love." };
        const bool sel[] = { s.cab == CabLibrary::twoTwelve, s.cab == CabLibrary::fourTwelve, own };
        for (int i = 0; i < 3; ++i)
        {
            const auto c = kCab (i); card (g, c, sel[i], cabHits[i].isMouseOver());
            const auto th = Rectangle<float> (54.0f, 44.0f).withCentre ({ c.getX() + 38.0f, c.getCentreY() });
            if (i < 2) { auto& b = i ? cab4 : cab2; const float a = (float) b.src.getWidth() / (float) b.src.getHeight(); b.draw (g, a > 1.2f ? th.withSizeKeepingCentre (54.0f, 54.0f / a) : th.withSizeKeepingCentre (44.0f * a, 44.0f)); }
            else { Path w; for (int k = 0; k < 13; ++k) { const float hgt = 32.0f * std::exp (-(float) k * 0.26f) * (k % 2 ? 0.75f : 1.0f) + 2.0f; w.addRoundedRectangle (th.getX() + 6.0f + (float) k * 3.4f, th.getCentreY() - hgt * 0.5f, 1.9f, hgt, 0.9f); } g.setColour (Colour (0xff7fd3f4)); g.fillPath (w); }
            Gear::text (g, cn[i], c.withTrimmedLeft (76.0f).withTrimmedTop (9.0f).withHeight (20.0f), 15.0f, true, 0.0f, Colours::white);
            Gear::text (g, cb[i], c.withTrimmedLeft (76.0f).withTrimmedTop (29.0f).withHeight (18.0f), 12.5f, false, 0.0f, Colour (0xffaab2ba));
        }
        {
            Graphics::ScopedSaveState ss (g); if (own) g.beginTransparencyLayer (0.3f);
            Gear::text (g, "2  PICK A MIC, THEN DRAG IT", { l.getX(), 354.0f, l.getWidth(), 14.0f }, 10.0f, true, 0.24f, RigUI::azure);
            for (int i = 0; i < 2; ++i)
            {
                const auto c = kMic (i); card (g, c, (s.ribbon ? 1 : 0) == i, micHits[i].isMouseOver());
                g.saveState(); g.reduceClipRegion (c.reduced (2.0f).withTrimmedBottom (22.0f).toNearestInt());
                (i ? mic1 : mic0).draw (g, i ? Rectangle<float> (c.getCentreX() - 78.0f, c.getY() - 3.0f, 218.0f, 218.0f) : Rectangle<float> (c.getCentreX() - 98.0f, c.getY() - 22.0f, 232.0f, 232.0f)); g.restoreState();
                Gear::text (g, i ? "RIBBON" : "DYNAMIC", c.withTop (c.getBottom() - 23.0f), 11.0f, true, 0.12f, Colours::white, Justification::centred);
            }
            Gear::text (g, "DISTANCE", { l.getX(), 494.0f, 120.0f, 14.0f }, 10.0f, true, 0.24f, RigUI::azure);
            Gear::text (g, "Close", { l.getX(), 540.0f, 80.0f, 16.0f }, 12.0f, false, 0.0f, Colour (0xffaab2ba)); Gear::text (g, "Back", { l.getRight() - 80.0f, 540.0f, 80.0f, 16.0f }, 12.0f, false, 0.0f, Colour (0xffaab2ba), Justification::centredRight);
            if (own) g.endTransparencyLayer();
        }

        // right: what you're touching
        const Gear::Info* i = infos.count (focused) != 0 ? &infos[focused] : nullptr;
        Gear::text (g, "WHAT THIS DOES", { r.getX(), 42.0f, r.getWidth(), 14.0f }, 10.0f, true, 0.24f, RigUI::azure);
        if (i != nullptr)
        {
            Gear::text (g, i->name, { r.getX(), 59.0f, r.getWidth(), 26.0f }, 20.0f, true, 0.05f, Colours::white);
            if (i->value) Gear::text (g, i->value(), { r.getX(), 85.0f, r.getWidth(), 24.0f }, 19.0f, true, 0.01f, Colour (0xff7fd0f3));
            const float y = i->value ? 114.0f : 90.0f; Gear::para (g, i->hint, { r.getX(), y, r.getWidth(), 204.0f - y }, 13.5f, Colour (0xffd3d9de), i->value ? 5 : 6);
        }
        // the curve
        const Rectangle<float> f (r.getX(), 222.0f, r.getWidth(), 112.0f);
        Gear::text (g, "WHAT YOU'RE HEARING", { r.getX(), 204.0f, r.getWidth(), 14.0f }, 10.0f, true, 0.24f, RigUI::azure);
        g.setColour (Colour (0xff07090b)); g.fillRoundedRectangle (f, 8.0f); g.setColour (Colour (0xff2a3038)); g.drawRoundedRectangle (f.reduced (0.5f), 8.0f, 1.0f);
        const auto p = f.reduced (10.0f, 8.0f).withTrimmedBottom (12.0f);
        auto xFor = [&p] (float hz) { return p.getX() + p.getWidth() * std::log (hz / ResponseModel::minHz) / std::log (ResponseModel::maxHz / ResponseModel::minHz); };
        for (float hz : { 100.0f, 1000.0f, 10000.0f }) { g.setColour (Colour (0xff1d2228)); g.fillRect (xFor (hz), p.getY(), 1.0f, p.getHeight()); }
        Gear::text (g, "Bass", { p.getX(), p.getBottom() + 1.0f, 60.0f, 12.0f }, 10.0f, false, 0.0f, RigUI::dim); Gear::text (g, "Middle", { p.getCentreX() - 40.0f, p.getBottom() + 1.0f, 80.0f, 12.0f }, 10.0f, false, 0.0f, RigUI::dim, Justification::centred); Gear::text (g, "Bite", { p.getRight() - 60.0f, p.getBottom() + 1.0f, 60.0f, 12.0f }, 10.0f, false, 0.0f, RigUI::dim, Justification::centredRight);
        if (curve.size() > 1)
        {
            Path c; for (size_t k = 0; k < curve.size(); ++k) { const Point<float> q { p.getX() + p.getWidth() * (float) k / (float) (curve.size() - 1), jlimit (p.getY(), p.getBottom(), p.getY() + (10.0f - curve[k]) / 40.0f * p.getHeight()) }; if (k == 0) c.startNewSubPath (q); else c.lineTo (q); }
            Path a (c); a.lineTo (p.getBottomRight()); a.lineTo (p.getBottomLeft()); a.closeSubPath();
            g.setGradientFill (ColourGradient (RigUI::azure.withAlpha (0.45f), 0, p.getY(), RigUI::azure.withAlpha (0.02f), 0, p.getBottom(), false)); g.fillPath (a);
            g.setColour (RigUI::azure.withAlpha (0.3f)); g.strokePath (c, PathStrokeType (5.0f)); g.setColour (Colour (0xffa6e2fa)); g.strokePath (c, PathStrokeType (1.8f));
        }
        const char* kn[] = { "LOW CUT", "HIGH CUT", "ROOM", "OUTPUT" }; const char* id[] = { ParamID::lowCut, ParamID::highCut, ParamID::room, ParamID::output };
        for (int k = 0; k < 4; ++k)
        {
            const auto c = kKnob (k); knobArt.draw (g, Rectangle<float> (96.0f, 96.0f).withCentre (c));
            Gear::text (g, String (kn[k]), Rectangle<float> (110.0f, 13.0f).withCentre ({ c.x, c.y + 42.0f }), 10.5f, true, 0.14f, Colours::white, Justification::centred);
            Gear::text (g, proc.apvts.getParameter (id[k])->getCurrentValueAsText(), Rectangle<float> (110.0f, 15.0f).withCentre ({ c.x, c.y + 56.0f }), 12.5f, false, 0.0f, Colour (0xff7fd0f3), Justification::centred);
        }
    }

    CabinetProcessor& proc; Gear::PageLook look; Gear::Backdrop backdrop; Gear::Words words; CabStage stage; IrStage ir;
    Gear::Hit cabHits[3], micHits[2], power; ParameterAttachment cabAtt, micAtt, bypAtt;
    Gear::Knob lowCut, highCut, room, output; Slider distance; Gear::APVTS::SliderAttachment distAtt;
    Gear::Bitmap knobArt, cab2, cab4, mic0, mic1; std::map<const Component*, Gear::Info> infos; const Component* focused = nullptr;
    std::vector<float> curve; String shape, shown;
};

std::unique_ptr<juce::Component> makePage (juce::AudioProcessor& p) { return std::make_unique<CabinetPage> (dynamic_cast<CabinetProcessor&> (p)); }
