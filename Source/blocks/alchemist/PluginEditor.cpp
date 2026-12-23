#include "PluginEditor.h"
// BinaryData: included by the Rig wrapper

using namespace juce;

namespace
{
    // ── Where things are on the pedal art (SVG units; see tools/render_art.py) ──
    struct Knob { const char* id; float cx, cy, r; bool big; };
    const Knob kKnobs[] =
    {
        { ParamID::time,     328.0f,  810.0f, 58.8f, true  },
        { ParamID::feedback, 472.0f,  810.0f, 58.8f, true  },
        { ParamID::mix,      616.0f,  810.0f, 58.8f, true  },
        { ParamID::space,    276.0f, 1001.2f, 30.0f, false },
        { ParamID::verb,     748.0f, 1001.2f, 30.0f, false },
    };
    const Rectangle<float> kBgRect      { 120.0f,    79.333f, 784.0f,   1480.667f };
    const Rectangle<float> kPtrBigRect  { 324.0f,   773.333f,   8.0f,     34.0f };   // around TIME at 12 o'clock
    const Rectangle<float> kPtrSmallRect{ 272.0f,   982.0f,     8.0f,     20.0f };   // around SPACE
    const Rectangle<float> kLeverRect   { 738.0f,   788.0f,    16.0f,     47.333f };
    const Rectangle<float> kNeedleRect  { 349.333f, 961.333f,  37.333f,   76.667f };
    const Rectangle<float> kCapRect     { 343.333f, 1162.0f,   97.333f,  112.0f };   // ON; TAP is 240 to the right
    const Rectangle<float> kScreenRect  { 267.2f,   279.6f,   489.6f,   372.8f };
    constexpr float kScreenRadius = 40.0f;
    constexpr float kToggleY = 824.4f, kNeedleTravel = 288.0f, kTapOffset = 240.0f;
    const Point<float> kOnCentre { 392.0f, 1218.0f }, kTapCentre { 632.0f, 1218.0f }, kToggleCentre { 744.0f, 824.4f };

    // ── Right-hand column (face units) ──
    constexpr float kColX = 452.0f, kColW = 284.0f;

    // ── Screen palette ──
    const Colour kPhosphor { 0xff5bb8d4 };
    const Colour kTube     { 0xff04161b };

    const float kSpaceRt[5] = { 0.55f, 1.10f, 2.10f, 3.40f, 6.50f };
    float rt60For (float space01)
    {
        const float p = jlimit (0.0f, 1.0f, space01) * 4.0f;
        const int i = jmin (3, (int) p);
        const float f = p - (float) i;
        return std::exp (std::log (kSpaceRt[i]) + f * (std::log (kSpaceRt[i + 1]) - std::log (kSpaceRt[i])));
    }

    int echoesFor (float loopGain)
    {
        if (loopGain < 0.01f) return 1;
        if (loopGain >= 0.999f) return 99;
        return jmin (99, 1 + (int) std::floor (std::log (0.01f) / std::log (loopGain)));
    }

    Image loadArt (const void* data, int size) { return ImageCache::getFromMemory (data, size); }

    void drawCentredText (Graphics& g, const String& t, const Font& f, Rectangle<float> r, Colour c,
                          Justification j = Justification::centred)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j, false);
    }

    const char* kHintScreen  = "The screen shows your echoes. Each time the ball crosses the court you hear one repeat. "
                               "Faster ball = shorter delay, longer rally = more echoes. Round ball = WARM, square = CLEAN.";
    const char* kHintTime    = "Time: the gap between echoes, from 40 ms (slapback) to 1.2 s (huge and spacious). Turning it takes over from TAP.";
    const char* kHintFb      = "Feedback: how many echoes you hear. Low gives one or two, high gives a long trail that fades slowly.";
    const char* kHintMix     = "Mix: how loud the echoes are. Your own guitar always stays at full level underneath.";
    const char* kHintSpace   = "Space: the size of the room the reverb puts you in, from ROOM to CATHEDRAL. The lit needle shows where you are.";
    const char* kHintVerb    = "Verb: how much reverb. At zero there's none. Turn it up to place your playing in the space you picked.";
    const char* kHintToggle  = "Warm or Clean. WARM is darker with a gentle wobble, like an old tape echo. CLEAN repeats your guitar exactly.";
    const char* kHintOn      = "On/Off: click to switch the echoes in or out. They ring out naturally when you switch off. "
                               "Hold it down and the echoes run away, building on themselves until you let go.";
    const char* kHintTap     = "Tap: click 2 to 4 times in time with the music and the echoes lock to your tempo.";
    const char* kHintSync    = "Time source. FREE uses the TIME knob and TAP. Pick a note value to lock the echoes to your DAW's tempo.";
    const char* kHintStarter = "Starter tones: ready-made settings from the Jump Start Guitarist course. Pick one, then tweak.";
}

AffineTransform Art::transform() { return AffineTransform::scale (scale).translated (offsetX, offsetY); }

//==============================================================================
//  RallyScreen
//==============================================================================
namespace
{
    constexpr float W = 320.0f, H = 240.0f, CL = 22.0f, CR = 298.0f, CT = 34.0f, CB = 222.0f;
    const char* kGlyphs[] = { "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
                              "111100111001111", "111100111101111", "111001010010010", "111101111101111", "111101111001111" };
}

RallyScreen::RallyScreen (AlchemistProcessor& p) : proc (p)
{
    setOpaque (false);    // the bezel art shows round the rounded glass corners
    setInterceptsMouseClicks (false, false);
    phosphor = Image (Image::RGB, (int) W * 2, (int) H * 2, true);
    phosphor.clear (phosphor.getBounds(), kTube);
    lastOnsets = proc.telemetry.onsets.load();
    smTime = proc.telemetry.delayMs.load();
    startTimerHz (60);
}

void RallyScreen::resized()
{
    glassShape.clear();
    const float r = kScreenRadius * Art::scale;
    glassShape.addRoundedRectangle (getLocalBounds().toFloat(), r);
}

void RallyScreen::serve()
{
    if (! proc.isEngaged()) return;
    everServed = true;
    Ball b;
    b.y0 = 70.0f + rng.nextFloat() * 100.0f;
    b.vy = (rng.nextBool() ? -1.0f : 1.0f) * (40.0f + rng.nextFloat() * 50.0f);
    balls.push_back (b);
    if (balls.size() > 4) balls.erase (balls.begin());
}

void RallyScreen::timerCallback()
{
    const int onsets = proc.telemetry.onsets.load();
    if (onsets < lastOnsets) lastOnsets = onsets;            // engine was reset
    if (onsets > lastOnsets)
    {
        for (int i = 0; i < jmin (2, onsets - lastOnsets); ++i) serve();
        lastOnsets = onsets;
    }
    step (1.0f / 60.0f, clock + 1.0 / 60.0);
    repaint();
}

void RallyScreen::drawBall (Graphics& g, float x, float y, float r, bool warm)
{
    if (warm) g.fillEllipse (x - r * 0.75f, y - r * 0.75f, r * 1.5f, r * 1.5f);
    else      g.fillRect (x - r * 0.7f, y - r * 0.7f, r * 1.4f, r * 1.4f);
}

void RallyScreen::drawDigits (Graphics& g, const String& s, float x, float y, float px)
{
    for (auto ch : s)
    {
        if (ch >= '0' && ch <= '9')
        {
            const char* gl = kGlyphs[ch - '0'];
            for (int r = 0; r < 5; ++r)
                for (int c = 0; c < 3; ++c)
                    if (gl[r * 3 + c] == '1')
                        g.fillRect (x + (float) c * px, y + (float) r * px, px - 0.5f, px - 0.5f);
        }
        x += 4.0f * px;
    }
}

void RallyScreen::step (float dt, double now)
{
    clock = now;
    auto& t = proc.telemetry;
    const auto& ap = proc.apvts;
    const bool warm  = ap.getRawParameterValue (ParamID::voice)->load() < 0.5f;
    const bool on    = proc.isEngaged();
    const bool hold  = ap.getRawParameterValue (ParamID::runaway)->load() > 0.5f;
    const float mixK = ap.getRawParameterValue (ParamID::mix)->load() / 100.0f;
    const float verbK = ap.getRawParameterValue (ParamID::verb)->load() / 100.0f;
    const float space = ap.getRawParameterValue (ParamID::space)->load();

    // Follow the real delay time when audio runs; otherwise the target the controls set.
    float targetMs = t.audioRunning ? t.delayMs.load() : ap.getRawParameterValue (ParamID::time)->load();
    if (! t.audioRunning && proc.isTimeFromTap()) targetMs = t.delayMs.load();
    smTime += (targetMs - smTime) * (1.0f - std::exp (-dt / (warm ? 0.12f : 0.05f)));
    run += ((hold ? 1.0f : 0.0f) - run) * (1.0f - std::exp (-dt / (hold ? 0.9f : 0.4f)));

    const float fb = ap.getRawParameterValue (ParamID::feedback)->load() / 100.0f;
    const float loop = 0.95f * std::pow (fb, 0.85f) * (warm ? 0.916f : 0.996f);
    const int nE = hold ? 99 : echoesFor (loop);
    const float lg = jlimit (0.05f, 1.0f, loop + 0.6f * run);
    const float vlev = std::pow (verbK, 1.5f);
    const float persist = jmin (0.93f, 0.45f + 0.5f * vlev * jmin (1.0f, rt60For (space) / 4.0f));

    Graphics g (phosphor);
    g.addTransform (AffineTransform::scale (2.0f));

    // Phosphor fade: reverb = longer afterglow
    g.setColour (kTube.withAlpha (1.0f - persist));
    g.fillRect (0.0f, 0.0f, W, H);
    const float dim = on ? 1.0f : 0.28f;
    if (run > 0.02f)
    {
        g.setColour (kPhosphor.withAlpha (0.10f * run));
        g.fillRect (0.0f, 0.0f, W, H);
    }

    auto glow = [&] (float alpha, std::function<void (float grow)> draw)
    {
        g.setColour (kPhosphor.withAlpha (alpha * 0.22f)); draw (2.0f);
        g.setColour (kPhosphor.withAlpha (alpha));        draw (0.0f);
    };

    // Court + net
    g.setColour (kPhosphor.withAlpha (0.75f * dim));
    g.drawRoundedRectangle (14.0f, 10.0f, W - 28.0f, H - 20.0f, 14.0f, 1.5f);
    for (float y = 18.0f; y < H - 18.0f; y += 9.0f)
        g.fillRect (W / 2.0f - 1.5f, y, 3.0f, 5.0f);

    // Score: tempo (or ms while TIME moves) on the left, echoes on the right
    const int ms = roundToInt (smTime);
    const bool showMs = ms < 200 || clock < flashUntil;
    const String left = showMs ? String (ms) : String (roundToInt (60000.0f / smTime));
    const String right = String (jmin (99, nE));
    const float lx = W / 2.0f - 18.0f - (4.0f * (float) left.length() - 1.0f) * 4.0f;
    glow (0.95f * dim, [&] (float grow) { drawDigits (g, left, lx - grow * 0.5f, 18.0f - grow * 0.5f, 4.0f + grow * 0.2f); });
    glow (0.95f * dim, [&] (float grow) { drawDigits (g, right, W / 2.0f + 18.0f - grow * 0.5f, 18.0f - grow * 0.5f, 4.0f + grow * 0.2f); });
    g.setColour (kPhosphor.withAlpha (0.6f * dim));
    g.setFont (Dyt::font (7.0f, true, 0.1f));
    g.drawText (showMs ? "MS" : "BPM", Rectangle<float> (lx - 10.0f, 44.0f, (4.0f * (float) left.length() - 1.0f) * 4.0f + 20.0f, 10.0f), Justification::centred);
    g.drawText ("ECHOES", Rectangle<float> (W / 2.0f + 8.0f, 44.0f, (4.0f * (float) right.length() - 1.0f) * 4.0f + 20.0f, 10.0f), Justification::centred);

    // Balls
    const float mixVis = 0.35f + 0.65f * mixK;
    float targetL = H / 2.0f, targetR = H / 2.0f, bestL = 9.0f, bestR = 9.0f;
    const float wob = warm ? std::sin ((float) clock * MathConstants<float>::twoPi * 6.1f) * 0.8f : 0.0f;
    for (int i = (int) balls.size() - 1; i >= 0; --i)
    {
        auto& b = balls[(size_t) i];
        b.p += dt / (smTime / 1000.0f);
        const float life = (float) nE + (run > 0.5f ? 999.0f : 0.0f);
        if (b.p > life + 1.0f) { balls.erase (balls.begin() + i); continue; }

        auto xAt = [] (float pp) { const int kk = (int) std::floor (pp); const float ff = pp - (float) kk;
                                   return (kk % 2 == 0) ? CL + (CR - CL) * ff : CR - (CR - CL) * ff; };
        auto yAt = [&b] (float pp)
        {
            const float span = CB - CT;
            float y = std::fmod (b.y0 - CT + b.vy * pp, 2.0f * span);
            if (y < 0.0f)
                y += 2.0f * span;
            return CT + (y > span ? 2.0f * span - y : y);
        };
        auto amp = [lg] (float pp) { return std::pow (lg, jmax (0.0f, std::floor (pp))); };

        const int ghosts = jmin (8, nE);
        for (int j = ghosts; j >= 1; --j)
        {
            const float pp = b.p - (float) j * 0.06f;
            if (pp < 0.0f) continue;
            g.setColour (kPhosphor.withAlpha (jlimit (0.0f, 1.0f, dim * mixVis * amp (pp) * 0.5f * (1.0f - (float) j / (float) (ghosts + 1)))));
            drawBall (g, xAt (pp), yAt (pp) + wob, 4.0f, warm);
        }
        const float a = jlimit (0.0f, 1.0f, dim * jmin (1.0f, mixVis * amp (b.p) + 0.25f));
        if (smTime < 150.0f)
        {
            g.setColour (kPhosphor.withAlpha (a));
            const float p0 = jmax (0.0f, b.p - 0.25f);
            g.drawLine (xAt (p0), yAt (p0), xAt (b.p), yAt (b.p), 3.0f);
        }
        glow (a, [&] (float grow) { drawBall (g, xAt (b.p), yAt (b.p) + wob, 5.0f + grow, warm); });

        const int k = (int) std::floor (b.p);
        const float f = b.p - (float) k;
        const bool toRight = k % 2 == 0;
        const float dist = toRight ? 1.0f - f : f;
        if (toRight && dist < bestR) { bestR = dist; targetR = yAt (b.p + dist); }
        if (! toRight && dist < bestL) { bestL = dist; targetL = yAt (b.p + dist); }
    }

    if (balls.empty())
        targetL = targetR = H / 2.0f + std::sin ((float) clock / 1.4f) * 6.0f;
    padL += (targetL - padL) * (1.0f - std::exp (-dt * 8.0f));
    padR += (targetR - padR) * (1.0f - std::exp (-dt * 8.0f));
    glow (dim, [&] (float grow) { g.fillRect (CL - 8.0f - grow, padL - 18.0f - grow, 5.0f + 2 * grow, 36.0f + 2 * grow);
                                  g.fillRect (CR + 3.0f - grow, padR - 18.0f - grow, 5.0f + 2 * grow, 36.0f + 2 * grow); });
    if (! on)
    {
        g.setColour (kPhosphor.withAlpha (dim));
        drawBall (g, CL + 6.0f, padL, 5.0f, warm);
    }
    if (! everServed && on)
    {
        g.setColour (kTube); g.fillRect (W / 2.0f - 70.0f, H / 2.0f + 38.0f, 140.0f, 20.0f);
        g.setColour (kPhosphor.withAlpha (0.8f));
        g.setFont (Dyt::font (11.0f, true, 0.12f));
        g.drawText ("PLAY A NOTE TO SERVE", Rectangle<float> (0.0f, H / 2.0f + 40.0f, W, 16.0f), Justification::centred);
    }
}

void RallyScreen::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.saveState();
    g.reduceClipRegion (glassShape);
    g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
    g.drawImage (phosphor, b, RectanglePlacement::stretchToFit);

    // Scan lines
    g.setColour (Colours::black.withAlpha (0.16f));
    for (float y = 0.0f; y < b.getHeight(); y += 2.0f)
        g.fillRect (0.0f, y, b.getWidth(), 0.7f);

    // Tube vignette and glass reflection
    ColourGradient vig (Colours::transparentBlack, b.getCentreX(), b.getCentreY(),
                        Colours::black.withAlpha (0.55f), 0.0f, 0.0f, true);
    vig.addColour (0.55, Colours::transparentBlack);
    g.setGradientFill (vig);
    g.fillRect (b);
    ColourGradient glass (Colours::white.withAlpha (0.09f), b.getX(), b.getY(),
                          Colours::white.withAlpha (0.0f), b.getX() + b.getWidth() * 0.45f, b.getY() + b.getHeight() * 0.6f, false);
    g.setGradientFill (glass);
    g.fillRect (b);
    g.restoreState();

    g.setColour (Colours::black.withAlpha (0.6f));
    g.strokePath (glassShape, PathStrokeType (1.2f));
}

//==============================================================================
//  Pedal controls
//==============================================================================
ToggleHit::ToggleHit (RangedAudioParameter& voice)
    : attachment (voice, [this] (float v) { warm = v < 0.5f; if (onChange) onChange(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void ToggleHit::mouseDown (const MouseEvent&)
{
    attachment.setValueAsCompleteGesture (warm ? 1.0f : 0.0f);
}

OnFootswitch::OnFootswitch (RangedAudioParameter& bypass, RangedAudioParameter& runaway)
    : bypassAtt (bypass, [this] (float v) { bypassed = v >= 0.5f; if (onChange) onChange(); }),
      runawayAtt (runaway, [this] (float v) { holding = v >= 0.5f; if (onChange) onChange(); })
{
    bypassAtt.sendInitialUpdate();
    runawayAtt.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void OnFootswitch::mouseDown (const MouseEvent&)
{
    pressed = true;
    startTimer (380);
    if (onChange) onChange();
}

void OnFootswitch::timerCallback()
{
    stopTimer();
    if (! pressed) return;
    // Held: runaway. Like the pedal, holding ON also switches the pedal on.
    if (bypassed) bypassAtt.setValueAsCompleteGesture (0.0f);
    runawayAtt.setValueAsCompleteGesture (1.0f);
}

void OnFootswitch::mouseUp (const MouseEvent&)
{
    const bool wasHolding = ! isTimerRunning();
    stopTimer();
    pressed = false;
    if (wasHolding)
        runawayAtt.setValueAsCompleteGesture (0.0f);
    else
        bypassAtt.setValueAsCompleteGesture (bypassed ? 0.0f : 1.0f);
    if (onChange) onChange();
}

void TapFootswitch::mouseDown (const MouseEvent&)
{
    pressed = true;
    startTimer (120);
    if (onTap) onTap();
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
    drawCentredText (g, CharPointer_UTF8 ("HOW DELAY AND REVERB WORK \xe2\x86\x92"), Dyt::font (11.5f, true, 0.1f), r, Dyt::ink);
}

void LearnButton::mouseUp (const MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        URL ("https://discoveryourtone.com").launchInDefaultBrowser();
}

//==============================================================================
//  PedalFace
//==============================================================================
PedalFace::PedalFace (AlchemistProcessor& p)
    : proc (p),
      screen (p),
      timeAtt     (p.apvts, ParamID::time,     timeKnob),
      feedbackAtt (p.apvts, ParamID::feedback, feedbackKnob),
      mixAtt      (p.apvts, ParamID::mix,      mixKnob),
      spaceAtt    (p.apvts, ParamID::space,    spaceKnob),
      verbAtt     (p.apvts, ParamID::verb,     verbKnob),
      toggle (*p.apvts.getParameter (ParamID::voice)),
      onSwitch (*p.apvts.getParameter (ParamID::bypass), *p.apvts.getParameter (ParamID::runaway)),
      licenceChip (p.getLicence())
{
    setLookAndFeel (&lnf);
    hint = defaultHint;

    bg       = loadArt (AlchemistAssets::pedal_bg_png,     AlchemistAssets::pedal_bg_pngSize);
    ptrBig   = loadArt (AlchemistAssets::ptrTIME_png,      AlchemistAssets::ptrTIME_pngSize);
    ptrSmall = loadArt (AlchemistAssets::ptrSPACE_png,     AlchemistAssets::ptrSPACE_pngSize);
    lever    = loadArt (AlchemistAssets::togglelever_png,  AlchemistAssets::togglelever_pngSize);
    needle   = loadArt (AlchemistAssets::needle_png,       AlchemistAssets::needle_pngSize);
    cap      = loadArt (AlchemistAssets::fsON_png,         AlchemistAssets::fsON_pngSize);

    addAndMakeVisible (screen);
    screen.getProperties().set ("hint", kHintScreen);

    setupKnob (timeKnob,     kHintTime,  kKnobs[0].cx, kKnobs[0].cy, kKnobs[0].r);
    setupKnob (feedbackKnob, kHintFb,    kKnobs[1].cx, kKnobs[1].cy, kKnobs[1].r);
    setupKnob (mixKnob,      kHintMix,   kKnobs[2].cx, kKnobs[2].cy, kKnobs[2].r);
    setupKnob (spaceKnob,    kHintSpace, kKnobs[3].cx, kKnobs[3].cy, kKnobs[3].r);
    setupKnob (verbKnob,     kHintVerb,  kKnobs[4].cx, kKnobs[4].cy, kKnobs[4].r);
    timeKnob.setDoubleClickReturnValue (true, 375.0);
    feedbackKnob.setDoubleClickReturnValue (true, 40.0);
    mixKnob.setDoubleClickReturnValue (true, 40.0);
    spaceKnob.setDoubleClickReturnValue (true, 0.0);
    verbKnob.setDoubleClickReturnValue (true, 25.0);
    timeKnob.onDragStart = [this] { screen.flashTime(); };
    // Repaint only what moved: the full-size pedal art is expensive to redraw.
    const auto dialArea = Art::toFace (Rectangle<float> (330.0f, 935.0f, 380.0f, 120.0f)).expanded (4.0f).toNearestInt();
    timeKnob.onValueChange = [this] { screen.flashTime(); repaint (timeKnob.getBounds().expanded (6)); };
    feedbackKnob.onValueChange = [this] { repaint (feedbackKnob.getBounds().expanded (6)); };
    mixKnob.onValueChange = [this] { repaint (mixKnob.getBounds().expanded (6)); };
    spaceKnob.onValueChange = [this, dialArea] { repaint (spaceKnob.getBounds().expanded (6)); repaint (dialArea); };
    verbKnob.onValueChange = [this, dialArea] { repaint (verbKnob.getBounds().expanded (6)); repaint (dialArea); };

    addAndMakeVisible (toggle);
    toggle.getProperties().set ("hint", kHintToggle);
    toggle.onChange = [this] { repaint (toggle.getBounds().expanded (8)); };

    addAndMakeVisible (onSwitch);
    onSwitch.getProperties().set ("hint", kHintOn);
    onSwitch.onChange = [this] { repaint (onSwitch.getBounds().expanded (8)); };

    addAndMakeVisible (tapSwitch);
    tapSwitch.getProperties().set ("hint", kHintTap);
    tapSwitch.setMouseCursor (MouseCursor::PointingHandCursor);
    tapSwitch.onTap = [this]
    {
        if (! proc.tap())
            setHint ("TAP is resting while TIME follows your DAW's tempo. Set Time source to FREE to tap your own.");
    };
    tapSwitch.onChange = [this] { repaint (tapSwitch.getBounds().expanded (8)); };

    // Time source (host sync)
    syncBox.addItemList (AlchemistProcessor::syncChoices(), 1);
    syncAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, ParamID::sync, syncBox);
    syncBox.getProperties().set ("hint", kHintSync);
    addAndMakeVisible (syncBox);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        starterTones.addItem (proc.getProgramName (i).fromFirstOccurrenceOf ("Starter: ", false, false), i + 1);
    starterTones.setTextWhenNothingSelected ("Pick a starter tone");
    if (proc.getChosenProgram() >= 0)
        starterTones.setSelectedId (proc.getChosenProgram() + 1, dontSendNotification);
    starterTones.onChange = [this]
    {
        if (const int id = starterTones.getSelectedId(); id > 0)
        {
            proc.setCurrentProgram (id - 1);
            screen.flashTime();
        }
    };
    starterTones.getProperties().set ("hint", kHintStarter);
    addAndMakeVisible (starterTones);

    learn.getProperties().set ("hint", "Opens a plain-English walkthrough of what delay and reverb are doing to your sound.");
    addAndMakeVisible (learn);

    licenceChip.getProperties().set ("hint", "Your licence. Click to activate, or to see your founder details.");
    licenceChip.onClick = [this] { showActivation(); };
    addChildComponent (licenceChip);   // The Rig: licence lives in the Rig header
    proc.getLicence().addChangeListener (this);

    shownReadout = readoutValues();
    addMouseListener (this, true);
    startTimerHz (15);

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

void PedalFace::setupKnob (Slider& s, const char* hintText, float cx, float cy, float r)
{
    s.setSliderStyle (Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    s.setMouseDragSensitivity (220);
    s.setPopupDisplayEnabled (true, true, this);
    s.setMouseCursor (MouseCursor::UpDownResizeCursor);
    s.getProperties().set ("hint", hintText);
    s.getProperties().set ("cx", cx);
    s.getProperties().set ("cy", cy);
    s.getProperties().set ("r", r);
    addAndMakeVisible (s);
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
    screen.setBounds (Art::toFace (kScreenRect).toNearestInt());

    for (auto* s : { &timeKnob, &feedbackKnob, &mixKnob, &spaceKnob, &verbKnob })
    {
        const auto c = Art::toFace ((float) s->getProperties()["cx"], (float) s->getProperties()["cy"]);
        const float d = (float) s->getProperties()["r"] * 2.0f * Art::scale * 1.1f;
        s->setBounds (Rectangle<float> (d, d).withCentre (c).toNearestInt());
    }
    toggle.setBounds (Rectangle<float> (34.0f, 48.0f).withCentre (Art::toFace (kToggleCentre.x, kToggleCentre.y)).toNearestInt());
    onSwitch.setBounds (Rectangle<float> (52.0f, 52.0f).withCentre (Art::toFace (kOnCentre.x, kOnCentre.y)).toNearestInt());
    tapSwitch.setBounds (Rectangle<float> (52.0f, 52.0f).withCentre (Art::toFace (kTapCentre.x, kTapCentre.y)).toNearestInt());

    const int x = (int) kColX, w = (int) kColW;
    syncBox.setBounds (x, 318, w, 28);
    starterTones.setBounds (x, 378, w, 28);
    learn.setBounds (x, 676, w, 30);
    licenceChip.setBounds (x, 748, w, 16);
    if (activation) activation->setBounds (getLocalBounds());
}

void PedalFace::setHint (const String& h)
{
    const auto next = h.isNotEmpty() ? h : defaultHint;
    if (next != hint) { hint = next; repaint (Rectangle<int> ((int) kColX - 2, 424, (int) kColW + 4, 104)); }
}

void PedalFace::mouseMove (const MouseEvent& e)
{
    // The needle and dial window share SPACE's hint
    if (e.originalComponent == this)
    {
        const auto pos = e.position;
        const auto dial = Art::toFace (Rectangle<float> (330.0f, 935.0f, 380.0f, 120.0f));
        if (dial.contains (pos)) return setHint (kHintSpace);
        if (screen.getBounds().toFloat().contains (pos)) return setHint (kHintScreen);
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
    auto& t = proc.telemetry;
    const auto& ap = proc.apvts;
    const bool warm = ap.getRawParameterValue (ParamID::voice)->load() < 0.5f;
    const bool hold = ap.getRawParameterValue (ParamID::runaway)->load() > 0.5f;
    const float fb = ap.getRawParameterValue (ParamID::feedback)->load();
    const float ms = (t.audioRunning || proc.isTimeFromTap() || proc.isSynced()) ? t.delayMs.load()
                                                                                : ap.getRawParameterValue (ParamID::time)->load();
    const int echoes = hold ? 99 : echoesFor (0.95f * std::pow (fb / 100.0f, 0.85f) * (warm ? 0.916f : 0.996f));
    const int sync = roundToInt (ap.getRawParameterValue (ParamID::sync)->load());

    String timeLabel = "TIME";
    if (sync > 0) timeLabel << String (CharPointer_UTF8 (" \xc2\xb7 ")) << AlchemistProcessor::syncChoices()[sync].toUpperCase();
    else if (proc.isTimeFromTap()) timeLabel << String (CharPointer_UTF8 (" \xc2\xb7 TAP"));

    return { timeLabel,  String (roundToInt (ms)) + " ms",
             "TEMPO",    String (roundToInt (60000.0f / jmax (1.0f, ms))) + " BPM",
             "FEEDBACK", String (roundToInt (fb)) + "%",
             "ECHOES",   echoes >= 99 ? String (CharPointer_UTF8 ("\xe2\x88\x9e")) : String (echoes),
             "MIX",      String (roundToInt (ap.getRawParameterValue (ParamID::mix)->load())) + "%",
             "VOICE",    warm ? "WARM" : "CLEAN",
             "SPACE",    AlchemistProcessor::spaceName (ap.getRawParameterValue (ParamID::space)->load()).toUpperCase(),
             "VERB",     String (roundToInt (ap.getRawParameterValue (ParamID::verb)->load())) + "%",
             "PEDAL",    hold ? "RUNAWAY" : (proc.isEngaged() ? "ON" : "BYPASS") };
}

void PedalFace::timerCallback()
{
    auto values = readoutValues();
    if (values != shownReadout)
    {
        shownReadout = values;
        repaint (Rectangle<int> ((int) kColX - 2, 100, (int) kColW + 4, 196));
    }
}

void PedalFace::paintPedal (Graphics& g)
{
    Graphics::ScopedSaveState s (g);
    g.addTransform (Art::transform());
    g.setImageResamplingQuality (Graphics::highResamplingQuality);

    auto place = [&] (const Image& img, Rectangle<float> r, const AffineTransform& extra = {})
    {
        g.drawImageTransformed (img, AffineTransform::scale (r.getWidth() / (float) img.getWidth(), r.getHeight() / (float) img.getHeight())
                                         .translated (r.getX(), r.getY()).followedBy (extra));
    };

    place (bg, kBgRect);

    // Knob pointers: the sprites sit at 12 o'clock; the travel is -135 to +135 degrees
    Slider* knobs[] = { &timeKnob, &feedbackKnob, &mixKnob, &spaceKnob, &verbKnob };
    for (int i = 0; i < 5; ++i)
    {
        const auto& k = kKnobs[i];
        auto& sl = *knobs[i];
        const float v = (float) sl.valueToProportionOfLength (sl.getValue());
        const float angle = degreesToRadians (-135.0f + 270.0f * v);
        const auto ref = k.big ? kPtrBigRect : kPtrSmallRect;
        const Point<float> refCentre = k.big ? Point<float> (328.0f, 810.0f) : Point<float> (276.0f, 1001.2f);
        const auto r = ref.translated (k.cx - refCentre.x, k.cy - refCentre.y);
        place (k.big ? ptrBig : ptrSmall, r, AffineTransform::rotation (angle, k.cx, k.cy));
    }

    // WARM (up) / CLEAN (down) lever
    place (lever, kLeverRect, toggle.isWarm() ? AffineTransform() : AffineTransform::verticalFlip (2.0f * kToggleY));

    // Lit needle on the SPACE dial; brightness follows VERB
    {
        const float space = proc.apvts.getRawParameterValue (ParamID::space)->load();
        const float verb = proc.apvts.getRawParameterValue (ParamID::verb)->load() / 100.0f;
        Graphics::ScopedSaveState ns (g);
        g.setOpacity (verb < 0.01f ? 0.18f : 0.45f + 0.55f * jmin (1.0f, verb * 1.6f));
        place (needle, kNeedleRect.translated (space * kNeedleTravel, 0.0f));
    }

    // Footswitch caps, pressed in a touch while held
    auto capAt = [&] (Point<float> c, bool down)
    {
        const auto r = kCapRect.translated (c.x - kOnCentre.x, 0.0f);
        place (cap, r, down ? AffineTransform::scale (0.94f, 0.94f, c.x, c.y) : AffineTransform());
    };
    capAt (kOnCentre, onSwitch.isPressed());
    capAt (kTapCentre, tapSwitch.isPressed());
}

void PedalFace::paintColumn (Graphics& g)
{
    const float x = kColX, w = kColW;

    // Headline: ink words, final word in Signal Blue, full stop
    {
        const auto f = Dyt::font (32.0f, true, 0.05f);
        const String a ("THE "), b ("ALCHEMIST.");
        const float wa = GlyphArrangement::getStringWidth (f, a);
        g.setFont (f);
        g.setColour (Dyt::ink);
        g.drawText (a, Rectangle<float> (x, 30.0f, wa + 4.0f, 40.0f), Justification::centredLeft, false);
        g.setColour (Dyt::signalBlue);
        g.drawText (b, Rectangle<float> (x + wa, 30.0f, w - wa, 40.0f), Justification::centredLeft, false);
    }
    drawCentredText (g, CharPointer_UTF8 ("DELAY \xc2\xb7 REVERB \xc2\xb7 TAP TEMPO"), Dyt::font (10.5f, true, 0.2f),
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
            drawCentredText (g, shownReadout[i * 2], Dyt::font (9.0f, true, 0.14f), cell.withHeight (14.0f),
                             Dyt::ink.withAlpha (0.55f), Justification::centredLeft);
            const auto& v = shownReadout[i * 2 + 1];
            const bool accent = (i == 5 && v == "WARM") || (i == 8 && v == "RUNAWAY");
            g.setColour (accent ? Dyt::signalBlue : Dyt::ink);
            g.setFont (Dyt::font (v.length() > 8 ? 13.0f : 18.0f, true));
            g.drawFittedText (v, cell.withTrimmedTop (16.0f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
        }
    }

    auto label = [&] (const String& t, float y)
    {
        drawCentredText (g, t, Dyt::font (9.5f, true, 0.16f), { x, y, w, 14.0f }, Dyt::ink.withAlpha (0.55f), Justification::centredLeft);
    };
    label ("TIME SOURCE", 302.0f);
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
        g.drawFittedText (hint, strip.reduced (16.0f, 8.0f).toNearestInt(), Justification::centredLeft, 5, 0.9f);
    }

    // Quick moves
    label ("QUICK MOVES", 546.0f);
    const char* moves[] = { "Click ON to switch the echoes in or out.",
                            "Hold ON to make the echoes run away.",
                            "Click TAP in time to set the echo speed." };
    for (int i = 0; i < 3; ++i)
    {
        const float y = 568.0f + 30.0f * (float) i;
        g.setColour (Dyt::signalBlue);
        g.fillEllipse (x + 1.0f, y + 6.0f, 7.0f, 7.0f);
        g.setColour (Dyt::ink);
        g.setFont (Dyt::font (13.0f));
        g.drawText (moves[i], Rectangle<float> (x + 16.0f, y, w - 16.0f, 20.0f), Justification::centredLeft, false);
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
AlchemistEditor::AlchemistEditor (AlchemistProcessor& p)
    : AudioProcessorEditor (p), face (p)
{
    addAndMakeVisible (face);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) PedalFace::baseWidth / PedalFace::baseHeight);
    setResizeLimits ((int) (PedalFace::baseWidth * 0.7), (int) (PedalFace::baseHeight * 0.7),
                     PedalFace::baseWidth * 2, PedalFace::baseHeight * 2);
    setSize (PedalFace::baseWidth, PedalFace::baseHeight);
}

void AlchemistEditor::resized()
{
    face.setBounds (0, 0, PedalFace::baseWidth, PedalFace::baseHeight);
    face.setTransform (AffineTransform::scale ((float) getWidth() / (float) PedalFace::baseWidth));
}
