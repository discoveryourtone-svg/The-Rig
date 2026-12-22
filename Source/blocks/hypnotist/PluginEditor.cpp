#include "PluginEditor.h"
// BinaryData: included by the Rig wrapper
#include <map>

using namespace juce;

namespace
{
    const char* kHintUmbrella = "The spiral is your sweep. One turn of the disc is one sweep of the effect, so a slow spin means a slow swirl. "
                                "The lit tip runs round once per sweep, the glow follows how hard you play, and VIBRATO rocks the disc instead.";
    const char* kHintSpeed    = "Speed: how fast the effect sweeps, from a slow drift to a fast flutter. Each mode has its own range. "
                                "The spiral turns faster as you turn it up (it holds at 3 turns a second; the lit tip keeps the beat).";
    const char* kHintDepth    = "Depth: how strong the effect is. Low is a gentle hint; high is the full swirl, wobble, whoosh or pulse.";
    const char* kHintLevel    = "Level: the volume with the effect on. At noon it matches your guitar with the pedal off. Turn it up (to +6 dB) to lift a solo.";
    const char* kHintMode     = "Mode: pick the effect. CHORUS thickens, VIBRATO wobbles the pitch, PHASER swirls, FLANGER whooshes, TREM pulses the volume. "
                                "Click a name, or click the knob to step through.";
    const char* kHintFoot     = "Footswitch: click to switch the effect on or off. Hold it down and the sweep speeds up; "
                                "let go and it eases back, like a rotating speaker changing gear.";
    const char* kHintSync     = "Speed source. FREE uses the SPEED knob. Pick a note value to lock one sweep to your DAW's tempo: "
                                "the spiral then turns in time with the beat.";
    const char* kHintStarter  = "Starter tones: the sound profiles from The Hypnotist's listening page. Pick one, then tweak.";

    const Colour kGlowCore { 0xffebfaff };

    Image loadPng (const void* data, int size) { return ImageCache::getFromMemory (data, size); }

    void drawText (Graphics& g, const String& t, const Font& f, Rectangle<float> r, Colour c,
                   Justification j = Justification::centred)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j, false);
    }

    // Sprites are drawn from copies rescaled to the pixels actually on screen, so they stay
    // crisp at every window size (a 2:1 downscale on the fly would alias the spiral's edges).
    using SpriteCache = std::map<const void*, Image>;
    Image cachedSprite (SpriteCache& cache, const Art::Sprite& s, float pxPerMm)
    {
        const int w = jmax (1, roundToInt (s.box.getWidth() * pxPerMm));
        const int h = jmax (1, roundToInt (s.box.getHeight() * pxPerMm));
        auto& e = cache[s.img.getPixelData()];
        if (e.getWidth() != w || e.getHeight() != h)
            e = s.img.rescaled (w, h, Graphics::highResamplingQuality);
        return e;
    }

    // g is in millimetres (Art::transform() applied).
    void drawSprite (Graphics& g, SpriteCache& cache, const Art::Sprite& s, const AffineTransform& extra = {})
    {
        const float pxPerMm = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto im = cachedSprite (cache, s, pxPerMm);
        g.drawImageTransformed (im, AffineTransform::scale (s.box.getWidth() / (float) im.getWidth(),
                                                            s.box.getHeight() / (float) im.getHeight())
                                        .translated (s.box.getX(), s.box.getY())
                                        .followedBy (extra));
    }

    float wrapDistance8 (float pos, int i)     // distance round the 8-light ring, 0..4
    {
        float d = std::abs (std::fmod (std::fmod (pos - (float) i, 8.0f) + 12.0f, 8.0f) - 4.0f);
        return 4.0f - d;
    }
}

//==============================================================================
//  Art
//==============================================================================
AffineTransform Art::transform() { return AffineTransform::scale (scale).translated (offsetX, offsetY); }

Art::Sheet::Sheet()
{
    const auto meta = JSON::parse (String::fromUTF8 (HypnotistAssets::sprites_json, HypnotistAssets::sprites_jsonSize));
    auto box = [&] (const char* name)
    {
        const auto a = meta[name];
        return Rectangle<float> ((float) a[0], (float) a[1], (float) a[2], (float) a[3]);
    };
    faceBg   = { loadPng (HypnotistAssets::face_bg_png,   HypnotistAssets::face_bg_pngSize),   box ("face_bg") };
    window   = { loadPng (HypnotistAssets::window_png,    HypnotistAssets::window_pngSize),    box ("window") };
    ptrKnob  = { loadPng (HypnotistAssets::ptrDEPTH_png,  HypnotistAssets::ptrDEPTH_pngSize),  box ("ptr-DEPTH") };
    ptrMode  = { loadPng (HypnotistAssets::ptrMODE_png,   HypnotistAssets::ptrMODE_pngSize),   box ("ptr-MODE") };
    ptrSpeed = { loadPng (HypnotistAssets::ptrSPEED_png,  HypnotistAssets::ptrSPEED_pngSize),  box ("ptr-SPEED") };
    fsCap    = { loadPng (HypnotistAssets::fsCap_png,     HypnotistAssets::fsCap_pngSize),     box ("fsCap") };
    discDim  = { loadPng (HypnotistAssets::disc_dim_png,  HypnotistAssets::disc_dim_pngSize),  box ("disc_dim") };
    discLit  = { loadPng (HypnotistAssets::disc_lit_png,  HypnotistAssets::disc_lit_pngSize),  box ("disc_lit") };

    const auto geo = meta["_geometry"];
    discCentre = { (float) geo["disc_centre"][0], (float) geo["disc_centre"][1] };
    foot       = { (float) geo["foot"][0], (float) geo["foot"][1] };
    discR = geo["disc_r"]; windowR = geo["window_r"]; tipR = geo["tip_r"];
    knobY = geo["knob_y"]; depthX = geo["depth_x"]; modeX = geo["mode_x"]; levelX = geo["level_x"];
    knobD = geo["knob_d"]; modeKnobD = geo["mode_knob_d"]; speedKnobD = geo["speed_knob_d"];
    for (auto& a : *geo["tip_angles"].getArray())  tipAngles.add ((float) a);
    for (auto& a : *geo["mode_angles"].getArray()) modeAngles.add ((float) a);
    jewelIndex = tipAngles.indexOf ((float) geo["jewel_angle"]);
}

//==============================================================================
//  UmbrellaView
//==============================================================================
UmbrellaView::UmbrellaView (HypnotistProcessor& p) : proc (p)
{
    setOpaque (false);
    setInterceptsMouseClicks (false, false);
    lastFrameMs = Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

dyt::Telemetry UmbrellaView::idleTelemetry (float dt)
{
    // The engine's control path, run here without audio (as the listening page does).
    const auto m = proc.currentMode();
    const auto& spec = dyt::modeSpec (m);
    const float knobHz = proc.targetHz();
    const float fastHz = jmax (spec.fastHz, knobHz);
    const bool engaged = proc.isEngaged();
    const bool hold = proc.apvts.getRawParameterValue (ParamID::ramp)->load() > 0.5f && engaged;
    const float depthK = proc.apvts.getRawParameterValue (ParamID::depth)->load() / 100.0f;

    if (! idle.started)
    {
        idle = {};
        idle.logRate = std::log (knobHz);
        idle.depth = depthK;
        idle.byp = engaged ? 0.0f : 1.0f;
        idle.phase = lastTel.phase;
        idle.started = true;
    }
    auto ease = [dt] (float& v, float target, float tau) { v = target + (v - target) * std::exp (-dt / tau); };
    ease (idle.ramp, hold ? 1.0f : 0.0f, hold ? 0.33f : 0.67f);
    ease (idle.logRate, std::log (knobHz) + idle.ramp * (std::log (fastHz) - std::log (knobHz)), 0.05f);
    ease (idle.depth, depthK, 0.03f);
    ease (idle.byp, engaged ? 0.0f : 1.0f, 0.008f);
    const float rate = std::exp (idle.logRate);
    idle.phase = std::fmod (idle.phase + (double) rate * dt, 1.0);

    dyt::Telemetry t;
    t.phase = (float) idle.phase; t.rateHz = rate; t.depth = idle.depth; t.mode = (int) m;
    t.inputEnv = 0.0f; t.bypass = idle.byp; t.ramp = idle.ramp;
    if (m == dyt::Mode::Trem)
    {
        const float s = std::sin (dyt::kTwoPi * t.phase);
        const float shape = std::tanh (1.6f * s) / std::tanh (1.6f);
        const float d = 0.97f * std::pow (t.depth, 0.9f);
        t.tremGain = 1.0f - d * 0.5f * (1.0f - shape);
        t.tremFloor = 1.0f - d;
    }
    return t;
}

void UmbrellaView::timerCallback()
{
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = (float) jlimit (0.001, 0.1, (now - lastFrameMs) / 1000.0);
    lastFrameMs = now;

    const bool live = now - proc.telemetry.lastBlockMs.load() < 300.0;
    if (live) idle.started = false;
    step (live ? proc.telemetry.load() : idleTelemetry (dt), dt);
    repaint();
}

void UmbrellaView::step (const dyt::Telemetry& t, float dt)
{
    lastTel = t;
    // MotionModel works in small steps, as on the motion engine (1 kHz there).
    const int n = jmax (1, (int) std::ceil (dt / 0.004f));
    for (int i = 0; i < n; ++i)
        model.update (t, dt / (float) n);
}

void UmbrellaView::drawGlow (Graphics& g, Point<float> c, float r, float core, float alpha)
{
    if (alpha <= 0.003f) return;
    ColourGradient grad (kGlowCore.withAlpha (alpha), c.x, c.y, Dyt::signalBlue.withAlpha (0.0f), c.x + r, c.y, true);
    grad.addColour (core, Dyt::signalBlue.withAlpha (0.85f * alpha));
    g.setGradientFill (grad);
    g.fillEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r);
}

void UmbrellaView::paint (Graphics& g)
{
    auto& cache = spriteCache;
    const auto& s = *art;
    const auto c = s.discCentre;

    g.addTransform (Art::transform().translated (-(float) getX(), -(float) getY()));
    g.setImageResamplingQuality (Graphics::mediumResamplingQuality);

    // The disc, turning behind the window
    {
        Graphics::ScopedSaveState ss (g);
        Path hole;
        hole.addEllipse (c.x - s.windowR, c.y - s.windowR, 2.0f * s.windowR, 2.0f * s.windowR);
        g.reduceClipRegion (hole);
        g.setColour (Colour (0xff0a0a0a));
        g.fillPath (hole);
        const auto spin = AffineTransform::rotation ((float) (std::fmod (model.angleTurns, 1.0) * MathConstants<double>::twoPi), c.x, c.y);
        drawSprite (g, cache, s.discDim, spin);
        const float lit = jmin (1.0f, model.glow / 0.85f);
        if (lit > 0.003f)
        {
            g.setOpacity (lit);
            drawSprite (g, cache, s.discLit, spin);
            g.setOpacity (1.0f);
        }
    }

    // The printed window over it, and the SPEED knob's pointer
    drawSprite (g, cache, s.window);
    const float speed = proc.apvts.getParameter (ParamID::speed)->getValue();
    drawSprite (g, cache, s.ptrSpeed, AffineTransform::rotation (degreesToRadians (-135.0f + 270.0f * speed), c.x, c.y));

    // Tip lights: the lit tip runs round the ring once per sweep
    for (int i = 0; i < s.tipAngles.size(); ++i)
    {
        if (i == s.jewelIndex) continue;
        const float b = jmax (0.0f, 1.0f - wrapDistance8 (model.tipPos, i)) * model.tipLevel;
        const float a = degreesToRadians (s.tipAngles[i]);
        drawGlow (g, { c.x + s.tipR * std::cos (a), c.y + s.tipR * std::sin (a) }, 4.2f, 0.22f, b);
    }
    // The jewel: on while the effect is on, a touch brighter as the tip passes
    {
        const float a = degreesToRadians (s.tipAngles[s.jewelIndex]);
        const float pass = jmax (0.0f, 1.0f - wrapDistance8 (model.tipPos, s.jewelIndex));
        const float jb = (model.jewel ? 0.75f : 0.0f) * model.tipLevel + 0.2f * pass * model.tipLevel;
        drawGlow (g, { c.x + s.tipR * std::cos (a), c.y + s.tipR * std::sin (a) }, 7.5f, 0.30f, jmin (1.0f, jb));
    }
}

//==============================================================================
//  Pedal controls
//==============================================================================
ModeSwitch::ModeSwitch (RangedAudioParameter& p)
    : attachment (p, [this] (float v) { mode = jlimit (0, dyt::kNumModes - 1, roundToInt (v)); if (onChange) onChange(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void ModeSwitch::setMode (int m)
{
    attachment.setValueAsCompleteGesture ((float) jlimit (0, dyt::kNumModes - 1, m));
}

bool ModeSwitch::hitTest (int x, int y)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    return c.getDistanceFrom ({ (float) x, (float) y }) <= getWidth() * 0.5f;
}

void ModeSwitch::mouseDown (const MouseEvent& e)
{
    const auto& s = *art;
    const auto c = getLocalBounds().toFloat().getCentre();
    const auto d = e.position - c;
    const float distMm = d.getDistanceFromOrigin() / Art::scale;
    if (distMm <= s.modeKnobD * 0.5f + 1.0f)
        return setMode ((mode + 1) % dyt::kNumModes);         // the knob: step to the next mode

    const float deg = radiansToDegrees (std::atan2 (d.x, -d.y));   // 0 = 12 o'clock, clockwise
    int best = -1; float bestErr = 20.0f;
    for (int k = 0; k < s.modeAngles.size(); ++k)
        if (const float err = std::abs (deg - s.modeAngles[k]); err < bestErr) { bestErr = err; best = k; }
    if (best >= 0) setMode (best);
}

void ModeSwitch::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    wheelAcc += w.deltaY;
    if (std::abs (wheelAcc) > 0.12f)
    {
        setMode (mode + (wheelAcc > 0.0f ? 1 : -1));
        wheelAcc = 0.0f;
    }
}

Footswitch::Footswitch (RangedAudioParameter& bypass, RangedAudioParameter& ramp)
    : bypassAtt (bypass, [this] (float v) { bypassed = v >= 0.5f; if (onChange) onChange(); }),
      rampAtt (ramp, [this] (float v) { holding = v >= 0.5f; if (onChange) onChange(); })
{
    bypassAtt.sendInitialUpdate();
    rampAtt.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

bool Footswitch::hitTest (int x, int y)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    return c.getDistanceFrom ({ (float) x, (float) y }) <= getWidth() * 0.5f;
}

void Footswitch::mouseDown (const MouseEvent&) { mouseDownImpl(); }
void Footswitch::mouseUp (const MouseEvent&)   { mouseUpImpl(); }

void Footswitch::mouseDownImpl()
{
    pressed = true;
    heldPastTimer = false;
    startTimer (350);
    if (onChange) onChange();
}

void Footswitch::timerCallback()
{
    stopTimer();
    if (! pressed) return;
    heldPastTimer = true;
    // As on the pedal: a hold ramps the speed up, but only while the effect is on.
    if (! bypassed)
        rampAtt.setValueAsCompleteGesture (1.0f);
}

void Footswitch::mouseUpImpl()
{
    stopTimer();
    pressed = false;
    if (heldPastTimer)
    {
        if (holding) rampAtt.setValueAsCompleteGesture (0.0f);
    }
    else
        bypassAtt.setValueAsCompleteGesture (bypassed ? 0.0f : 1.0f);
    heldPastTimer = false;
    if (onChange) onChange();
}

void LearnButton::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.75f);
    const bool over = isMouseOver();
    g.setColour (over ? Dyt::signalBlueLite : Dyt::white);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (over ? Dyt::signalBlue : Dyt::ink);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.5f);
    drawText (g, CharPointer_UTF8 ("HOW MODULATION WORKS \xe2\x86\x92"), Dyt::font (11.5f, true, 0.1f), r, Dyt::ink);
}

void LearnButton::mouseUp (const MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        URL ("https://discoveryourtone.com").launchInDefaultBrowser();
}

//==============================================================================
//  PedalFace
//==============================================================================
PedalFace::PedalFace (HypnotistProcessor& p)
    : proc (p),
      umbrella (p),
      speedAtt (p.apvts, ParamID::speed, speedKnob),
      depthAtt (p.apvts, ParamID::depth, depthKnob),
      levelAtt (p.apvts, ParamID::level, levelKnob),
      modeSwitch (*p.apvts.getParameter (ParamID::mode)),
      footswitch (*p.apvts.getParameter (ParamID::bypass), *p.apvts.getParameter (ParamID::ramp)),
      licenceChip (p.getLicence())
{
    setLookAndFeel (&lnf);
    hint = defaultHint;
    const auto& s = *art;

    addAndMakeVisible (umbrella);
    umbrella.getProperties().set ("hint", kHintUmbrella);

    setupKnob (speedKnob, kHintSpeed, s.discCentre, s.speedKnobD);
    setupKnob (depthKnob, kHintDepth, { s.depthX, s.knobY }, s.knobD);
    setupKnob (levelKnob, kHintLevel, { s.levelX, s.knobY }, s.knobD);
    speedKnob.setDoubleClickReturnValue (true, 0.4);
    depthKnob.setDoubleClickReturnValue (true, 50.0);
    levelKnob.setDoubleClickReturnValue (true, 0.5);
    depthKnob.onValueChange = [this] { repaint (depthKnob.getBounds().expanded (6)); };
    levelKnob.onValueChange = [this] { repaint (levelKnob.getBounds().expanded (6)); };

    addAndMakeVisible (modeSwitch);
    modeSwitch.getProperties().set ("hint", kHintMode);
    modeSwitch.onChange = [this] { repaint (modeSwitch.getBounds().expanded (4)); };

    addAndMakeVisible (footswitch);
    footswitch.getProperties().set ("hint", kHintFoot);
    footswitch.onChange = [this] { repaint (footswitch.getBounds().expanded (8)); };

    // Speed source (host sync)
    syncBox.addItemList (HypnotistProcessor::syncChoices(), 1);
    syncAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ParamID::sync, syncBox);
    syncBox.getProperties().set ("hint", kHintSync);
    addAndMakeVisible (syncBox);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        starterTones.addItem (proc.getProgramName (i).fromFirstOccurrenceOf ("Starter: ", false, false)
                              + "  (" + HypnotistProcessor::modeNames()[HypnotistProcessor::getStarterMode (i)].toUpperCase() + ")",
                              i + 1);
    starterTones.setTextWhenNothingSelected ("Pick a starter tone");
    if (proc.getChosenProgram() >= 0)
        starterTones.setSelectedId (proc.getChosenProgram() + 1, dontSendNotification);
    starterTones.onChange = [this]
    {
        if (const int id = starterTones.getSelectedId(); id > 0)
        {
            proc.setCurrentProgram (id - 1);
            setHint (HypnotistProcessor::getStarterBlurb (id - 1));
            repaint();
        }
    };
    starterTones.getProperties().set ("hint", kHintStarter);
    addAndMakeVisible (starterTones);

    learn.getProperties().set ("hint", "Opens a plain-English walkthrough of what chorus, vibrato, phaser, flanger and tremolo do to your sound.");
    addAndMakeVisible (learn);

    licenceChip.getProperties().set ("hint", "Your licence. Click to activate, or to see your founder details.");
    licenceChip.onClick = [this] { showActivation(); };
    addChildComponent (licenceChip);   // The Rig: licence lives in the Rig header
    proc.getLicence().addChangeListener (this);

    shownReadout = readoutValues();
    addMouseListener (this, true);
    startTimerHz (10);

    if (false)   // The Rig: never pop the pedal activation panel
        showActivation();
}

PedalFace::~PedalFace()
{
    proc.getLicence().removeChangeListener (this);
    activation.reset();
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void PedalFace::setupKnob (Slider& sl, const char* hintText, Point<float> centreMm, float diameterMm)
{
    sl.setSliderStyle (Slider::RotaryVerticalDrag);
    sl.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    sl.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    sl.setMouseDragSensitivity (220);
    sl.setPopupDisplayEnabled (true, true, this);
    sl.setMouseCursor (MouseCursor::UpDownResizeCursor);
    sl.getProperties().set ("hint", hintText);
    sl.getProperties().set ("cx", centreMm.x);
    sl.getProperties().set ("cy", centreMm.y);
    sl.getProperties().set ("d", diameterMm);
    addAndMakeVisible (sl);
}

void PedalFace::showActivation()
{
    if (activation == nullptr)
    {
        activation = std::make_unique<ActivationPanel> (proc.getLicence());
        SafePointer<PedalFace> safe (this);
        activation->onClose = [safe] { MessageManager::callAsync ([safe] { if (safe) safe->hideActivation(); }); };
        addAndMakeVisible (*activation);
        activation->setBounds (getLocalBounds());
    }
    activation->toFront (true);
}

void PedalFace::hideActivation()
{
    activation.reset();
    licenceChip.repaint();
}

void PedalFace::resized()
{
    const auto& s = *art;
    umbrella.setBounds (Art::toFace (s.window.box.expanded (8.0f)).getSmallestIntegerContainer());   // room for the tip and jewel glow

    for (auto* sl : { &speedKnob, &depthKnob, &levelKnob })
    {
        const auto c = Art::toFace ((float) sl->getProperties()["cx"], (float) sl->getProperties()["cy"]);
        const float d = (float) sl->getProperties()["d"] * Art::scale * 1.08f;
        sl->setBounds (Rectangle<float> (d, d).withCentre (c).toNearestInt());
    }
    const float modeD = 36.0f * Art::scale;    // the knob and its five labels
    modeSwitch.setBounds (Rectangle<float> (modeD, modeD).withCentre (Art::toFace (s.modeX, s.knobY - 2.0f)).toNearestInt());
    const float footD = 19.0f * Art::scale;
    footswitch.setBounds (Rectangle<float> (footD, footD).withCentre (Art::toFace (s.foot.x, s.foot.y)).toNearestInt());

    const int x = 452, w = 284;
    syncBox.setBounds (x, 318, w, 28);
    starterTones.setBounds (x, 378, w, 28);
    learn.setBounds (x, 676, w, 30);
    licenceChip.setBounds (x, 748, w, 16);
    if (activation) activation->setBounds (getLocalBounds());
}

void PedalFace::setHint (const String& h)
{
    const auto next = h.isNotEmpty() ? h : defaultHint;
    if (next != hint) { hint = next; repaint (Rectangle<int> (450, 424, 288, 104)); }
}

void PedalFace::mouseMove (const MouseEvent& e)
{
    if (e.originalComponent == this)
    {
        const auto& s = *art;
        const auto c = Art::toFace (s.discCentre.x, s.discCentre.y);
        if (e.position.getDistanceFrom (c) < s.windowR * Art::scale) return setHint (kHintUmbrella);
    }
    for (auto* c = e.originalComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("hint"))
            return setHint (c->getProperties()["hint"].toString());
    setHint ({});
}

void PedalFace::mouseExit (const MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getEventRelativeTo (this).getPosition()))
        setHint ({});
}

StringArray PedalFace::readoutValues() const
{
    const auto& ap = proc.apvts;
    const auto t = umbrella.lastTelemetry();
    const auto& m = umbrella.motion();
    const int mode = (int) proc.currentMode();
    const bool engaged = proc.isEngaged();
    const int sync = roundToInt (ap.getRawParameterValue (ParamID::sync)->load());
    const float rate = t.rateHz;

    auto fmtRate = [] (float hz) { return hz < 1.0f ? String (hz, 2) : String (hz, 1); };

    String speedLabel = "SPEED", speedValue = String (roundToInt (ap.getRawParameterValue (ParamID::speed)->load() * 100.0f)) + "%";
    if (sync > 0)
    {
        speedLabel << String (CharPointer_UTF8 (" \xc2\xb7 SYNC"));
        speedValue = HypnotistProcessor::syncChoices()[sync].toUpperCase();
        if (proc.telemetry.syncOutOfRange.load()) speedValue << String (CharPointer_UTF8 (" \xe2\x80\xa0"));
    }

    String disc;
    if (! engaged && std::abs (m.omega) < 0.01f) disc = "STOPPED";
    else if (mode == (int) dyt::Mode::Vibrato && engaged) disc = "ROCKING";
    else
    {
        disc = String (std::abs (m.omega), 2) + "/s";
        if (rate > dyt::MotionModel::kMaxTurnsPerSec && engaged) disc = "3.00/s HELD";
    }

    const float period = 1.0f / jmax (0.01f, rate);
    const String periodText = period < 1.0f ? String (roundToInt (period * 1000.0f)) + " ms" : String (period, 1) + " s";
    const float db = HypnotistProcessor::levelDb (ap.getRawParameterValue (ParamID::level)->load());
    const bool ramping = engaged && (footswitch.isRamping() || t.ramp > 0.05f);

    return { "MODE",       HypnotistProcessor::modeNames()[mode].toUpperCase(),
             "SWEEPS/SEC", fmtRate (rate),
             "DISC TURNS", disc,
             speedLabel,   speedValue,
             "DEPTH",      String (roundToInt (ap.getRawParameterValue (ParamID::depth)->load())) + "%",
             "LEVEL",      (db > 0.05f ? "+" : "") + String (db, 1) + " dB",
             "ONE SWEEP",  periodText,
             "RAMP",       String (roundToInt (jlimit (0.0f, 1.0f, t.ramp) * 100.0f)) + "%",
             "PEDAL",      ! engaged ? "BYPASS" : (ramping ? "RAMPING" : "ON") };
}

void PedalFace::timerCallback()
{
    // Follow a starter tone picked from the host's preset menu
    if (const int chosen = proc.getChosenProgram() + 1; chosen > 0 && starterTones.getSelectedId() != chosen)
        starterTones.setSelectedId (chosen, dontSendNotification);

    auto values = readoutValues();
    if (values != shownReadout)
    {
        shownReadout = values;
        repaint (Rectangle<int> (450, 98, 288, 196));
    }
}

void PedalFace::paintPedal (Graphics& g)
{
    auto& cache = spriteCache;
    const auto& s = *art;
    Graphics::ScopedSaveState ss (g);
    g.addTransform (Art::transform());
    g.setImageResamplingQuality (Graphics::highResamplingQuality);

    drawSprite (g, cache, s.faceBg);

    // DEPTH and LEVEL pointers: the sprite sits at 12 o'clock on DEPTH; travel is -135 to +135 degrees
    for (auto [sl, x] : { std::pair<Slider*, float> { &depthKnob, s.depthX }, { &levelKnob, s.levelX } })
    {
        const float v = (float) sl->valueToProportionOfLength (sl->getValue());
        drawSprite (g, cache, s.ptrKnob, AffineTransform::translation (x - s.depthX, 0.0f)
                                             .rotated (degreesToRadians (-135.0f + 270.0f * v), x, s.knobY));
    }

    // MODE: pointer at the detent, and the detent dot lit in Signal Blue
    {
        const int m = modeSwitch.getMode();
        const float deg = s.modeAngles[m];
        drawSprite (g, cache, s.ptrMode, AffineTransform::rotation (degreesToRadians (deg), s.modeX, s.knobY));
        const float a = degreesToRadians (deg);
        const Point<float> dot { s.modeX + 9.6f * std::sin (a), s.knobY - 9.6f * std::cos (a) };
        g.setColour (Dyt::signalBlue);
        g.fillEllipse (dot.x - 0.75f, dot.y - 0.75f, 1.5f, 1.5f);
    }

    // Footswitch cap, pressed in a touch while held
    drawSprite (g, cache, s.fsCap, footswitch.isPressed() ? AffineTransform::scale (0.94f, 0.94f, s.foot.x, s.foot.y)
                                                          : AffineTransform());
}

void PedalFace::paintColumn (Graphics& g)
{
    const float x = 452.0f, w = 284.0f;

    // Headline: ink words, final word in Signal Blue, full stop
    {
        const auto f = Dyt::font (32.0f, true, 0.05f);
        const String a ("THE "), b ("HYPNOTIST.");
        const float wa = GlyphArrangement::getStringWidth (f, a);
        g.setFont (f);
        g.setColour (Dyt::ink);
        g.drawText (a, Rectangle<float> (x, 30.0f, wa + 4.0f, 40.0f), Justification::centredLeft, false);
        g.setColour (Dyt::signalBlue);
        g.drawText (b, Rectangle<float> (x + wa, 30.0f, w - wa, 40.0f), Justification::centredLeft, false);
    }
    drawText (g, CharPointer_UTF8 ("CHORUS \xc2\xb7 VIBRATO \xc2\xb7 PHASER \xc2\xb7 FLANGER \xc2\xb7 TREM"), Dyt::font (9.5f, true, 0.12f),
              { x, 70.0f, w, 16.0f }, Dyt::ink.withAlpha (0.5f), Justification::centredLeft);

    // Readout: what the pedal is doing right now
    {
        const auto card = Rectangle<float> (x, 100.0f, w, 190.0f);
        g.setColour (Dyt::white);
        g.fillRoundedRectangle (card, 12.0f);
        g.setColour (Dyt::ink);
        g.drawRoundedRectangle (card.reduced (0.75f), 12.0f, 1.5f);
        const float cw = w / 3.0f, ch = 190.0f / 3.0f;
        for (int i = 1; i < 3; ++i)
        {
            g.setColour (Dyt::ink.withAlpha (0.12f));
            g.drawLine (x + cw * (float) i, 112.0f, x + cw * (float) i, 278.0f, 1.0f);
            g.drawLine (x + 12.0f, 100.0f + ch * (float) i, x + w - 12.0f, 100.0f + ch * (float) i, 1.0f);
        }
        for (int i = 0; i < 9 && i * 2 + 1 < shownReadout.size(); ++i)
        {
            const auto cell = Rectangle<float> (x + cw * (float) (i % 3), 100.0f + ch * (float) (i / 3), cw, ch).reduced (10.0f, 9.0f);
            drawText (g, shownReadout[i * 2], Dyt::font (9.0f, true, 0.14f), cell.withHeight (14.0f),
                      Dyt::ink.withAlpha (0.55f), Justification::centredLeft);
            const auto& v = shownReadout[i * 2 + 1];
            const bool accent = (i == 8 && v == "RAMPING") || (i == 0);
            g.setColour (accent ? Dyt::signalBlue : Dyt::ink);
            g.setFont (Dyt::font (v.length() > 7 ? 13.0f : 18.0f, true));
            g.drawFittedText (v, cell.withTrimmedTop (16.0f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
        }
    }

    auto label = [&] (const String& t, float y)
    {
        drawText (g, t, Dyt::font (9.5f, true, 0.16f), { x, y, w, 14.0f }, Dyt::ink.withAlpha (0.55f), Justification::centredLeft);
    };
    label ("SPEED SOURCE", 302.0f);
    label ("STARTER TONES", 362.0f);

    // Hint strip: the pedal explains itself
    {
        const auto strip = Rectangle<float> (x, 426.0f, w, 100.0f);
        g.setColour (Dyt::signalBlueLite);
        g.fillRoundedRectangle (strip, 10.0f);
        g.setColour (Dyt::signalBlue);
        g.fillRoundedRectangle (strip.withWidth (4.0f), 2.0f);
        g.setColour (Dyt::ink);
        g.setFont (Dyt::font (12.5f));
        g.drawFittedText (hint, strip.reduced (16.0f, 8.0f).toNearestInt(), Justification::centredLeft, 6, 0.9f);
    }

    // Quick moves
    label ("QUICK MOVES", 546.0f);
    const char* moves[] = { "Click the footswitch to switch the effect on or off.",
                            "Hold the footswitch to speed the sweep up.",
                            "Click a MODE name to change the effect." };
    for (int i = 0; i < 3; ++i)
    {
        const float y = 568.0f + 30.0f * (float) i;
        g.setColour (Dyt::signalBlue);
        g.fillEllipse (x + 1.0f, y + 6.0f, 7.0f, 7.0f);
        g.setColour (Dyt::ink);
        g.setFont (Dyt::font (13.0f));
        g.drawFittedText (moves[i], Rectangle<float> (x + 16.0f, y, w - 16.0f, 20.0f).toNearestInt(), Justification::centredLeft, 1, 0.85f);
    }

    // Footer: wave motif + wordmark
    {
        const auto f = Dyt::font (10.5f, true, 0.22f);
        const String mark ("DISCOVER YOUR TONE");
        const float mw = GlyphArrangement::getStringWidth (f, mark);
        g.setColour (Dyt::ink);
        g.setFont (f);
        g.drawText (mark, Rectangle<float> (x + 40.0f, 722.0f, mw + 4.0f, 16.0f), Justification::centredLeft, false);
        g.setColour (Dyt::signalBlue);
        g.strokePath (Dyt::wave ({ x + 2.0f, 725.5f, 30.0f, 9.0f }, 1.5f),
                      PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

void PedalFace::paint (Graphics& g)
{
    const auto W_ = (float) baseWidth, H_ = (float) baseHeight;
    g.fillAll (Dyt::white);

    // Frame system: Signal Blue bars top and bottom
    g.setColour (Dyt::signalBlue);
    g.fillRect (0.0f, 0.0f, W_, 8.0f);
    g.fillRect (0.0f, H_ - 8.0f, W_, 8.0f);

    paintPedal (g);
    paintColumn (g);
}

//==============================================================================
//  Editor: fixed-aspect, resizable, scales the face
//==============================================================================
HypnotistEditor::HypnotistEditor (HypnotistProcessor& p)
    : AudioProcessorEditor (p), face (p)
{
    addAndMakeVisible (face);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) PedalFace::baseWidth / PedalFace::baseHeight);
    setResizeLimits ((int) (PedalFace::baseWidth * 0.7), (int) (PedalFace::baseHeight * 0.7),
                     PedalFace::baseWidth * 2, PedalFace::baseHeight * 2);
    setSize (PedalFace::baseWidth, PedalFace::baseHeight);
}

void HypnotistEditor::resized()
{
    face.setBounds (0, 0, PedalFace::baseWidth, PedalFace::baseHeight);
    face.setTransform (AffineTransform::scale ((float) getWidth() / (float) PedalFace::baseWidth));
}
