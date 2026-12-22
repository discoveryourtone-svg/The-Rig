#include "PluginEditor.h"
// BinaryData: included by the Rig wrapper

using namespace juce;

namespace
{
    struct KnobHint { const char* id; const char* hint; };
    const KnobHint kKnobHints[] = {
        { ParamID::squeeze, "Squeeze: how hard all three bands get evened out. Turn it up and quiet notes come up while loud ones come down. "
                            "Auto-gain keeps the volume roughly steady, so SQUEEZE changes the feel, not the loudness." },
        { ParamID::attack,  "Attack: how fast it grabs each note, 0.5 to 50 ms. Left is smooth and squashed; right lets the pick snap through first. "
                            "The low band reacts at half speed and the high band at double, so bass never distorts." },
        { ParamID::blend,   "Blend: your untouched sound mixed with the evened-out one. 100% is all squeeze. Around 70-80% keeps a natural pick attack "
                            "with the sustain underneath." },
        { ParamID::level,   "Level: overall volume, -12 to +12 dB, on top of the auto-gain. Noon adds nothing. "
                            "With heavy squeeze on a quiet guitar the pedal can come out a few dB louder than bypass; pull LEVEL back to match." },
        { ParamID::low,     "Low: body and thump, under 250 Hz, turned up or down after it has been evened out. Noon is flat. "
                            "Turn it down to tighten palm mutes." },
        { ParamID::mid,     "Mid: the note itself, 250 Hz to 2.5 kHz. Noon is flat. Turn it up and leads cut through the band." },
        { ParamID::high,    "High: pick click and sparkle, over 2.5 kHz. Noon is flat. A touch up adds snap; down tames a harsh amp." },
    };
    const char* kHintScreen  = "The screen. White is what you play, blue is what comes out; the rings in the middle show how hard each band is being squeezed "
                               "(outer LOW, middle MID, inner HIGH). Turn a knob and it shows what that knob changes.";
    const char* kHintEngage  = "ENGAGE: switch The Sculptor on or off. Off, your guitar passes straight through, as on the pedal.";
    const char* kHintBoost   = "BOOST: a clean +6 dB jump at the very end, for solos. It works with ENGAGE off too, as a plain volume boost.";
    const char* kHintView    = "What the screen shows. AUTO switches to whatever the knob you touch changes. Pick a view to keep it there.";
    const char* kHintStarter = "Starter tones: the six starting settings from The Sculptor's sound design. Pick one, then tweak.";

    const Colour kBlue { 0xff5bb8d4 };

    void drawText (Graphics& g, const String& t, const Font& f, Rectangle<float> r, Colour c,
                   Justification j = Justification::centred)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j, false);
    }

    String signedDb (float d, int places = 1)
    {
        if (std::abs (d) < 0.05f) return "0.0 dB";
        return (d > 0.0f ? "+" : "-") + String (std::abs (d), places) + " dB";
    }

    // A guitar part for the screen when no audio runs: Karplus-Strong plucks with uneven dynamics.
    std::vector<float> makeIdleRiff (float sr)
    {
        const int n = (int) (sr * 4.8f);
        std::vector<float> buf ((size_t) n, 0.0f);
        Random rng (5);
        struct Note { float t, hz, amp, len; };
        const Note notes[] = {
            { 0.00f, 110.0f, 0.55f, 1.2f }, { 0.30f, 329.6f, 0.18f, 0.5f }, { 0.60f, 277.2f, 0.30f, 0.5f }, { 0.90f, 440.0f, 0.12f, 0.5f },
            { 1.20f, 110.0f, 0.50f, 1.2f }, { 1.50f, 329.6f, 0.25f, 0.5f }, { 1.80f, 277.2f, 0.10f, 0.5f }, { 2.10f, 370.0f, 0.42f, 0.5f },
            { 2.40f,  98.0f, 0.55f, 1.2f }, { 2.70f, 293.7f, 0.15f, 0.5f }, { 3.00f, 246.9f, 0.32f, 0.5f }, { 3.30f, 392.0f, 0.14f, 0.5f },
            { 3.60f, 110.0f, 0.50f, 1.2f }, { 3.90f, 329.6f, 0.22f, 0.5f }, { 4.20f, 277.2f, 0.38f, 0.5f }, { 4.50f, 440.0f, 0.16f, 0.3f } };
        for (auto& nt : notes)
        {
            const int start = (int) (nt.t * sr), period = jmax (2, (int) (sr / nt.hz)), len = (int) (nt.len * sr);
            std::vector<float> line ((size_t) period);
            float lp = 0.0f;
            for (auto& v : line) { lp += ((rng.nextFloat() * 2.0f - 1.0f) - lp) * 0.7f; v = lp; }
            size_t idx = 0;
            for (int i = 0; i < len && start + i < n; ++i)
            {
                const size_t nx = (idx + 1) % line.size();
                const float out = line[idx];
                line[idx] = 0.995f * 0.5f * (line[idx] + line[nx]);
                idx = nx;
                const float fade = i > len - 600 ? (float) (len - i) / 600.0f : 1.0f;
                buf[(size_t) (start + i)] += out * nt.amp * fade;
            }
        }
        float pk = 0.0f;
        for (auto v : buf) pk = jmax (pk, std::abs (v));
        for (auto& v : buf) v *= 0.7f / jmax (0.01f, pk);
        return buf;
    }

    // One polar trace: the samples run once round the circle, folded in with tanh so they stay on the glass.
    Path polar (const float* v, int n, float cx, float cy, float base, float amp)
    {
        Path p;
        for (int i = 0; i <= n; ++i)
        {
            const float a = (float) i / (float) n * MathConstants<float>::twoPi - MathConstants<float>::halfPi;
            const float r = base + amp * std::tanh (v[i % n] * 3.2f);
            const Point<float> pt { cx + std::cos (a) * r, cy + std::sin (a) * r };
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        p.closeSubPath();
        return p;
    }

    void glowStroke (Graphics& g, const Path& p, Colour c, float w)
    {
        g.setColour (c.withAlpha (0.12f)); g.strokePath (p, PathStrokeType (w * 4.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c.withAlpha (0.25f)); g.strokePath (p, PathStrokeType (w * 2.2f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c);                   g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    }

    void arc (Graphics& g, float cx, float cy, float r, float frac, Colour c, float w)
    {
        frac = jlimit (0.0f, 1.0f, frac);
        if (frac <= 0.0005f) return;
        Path p;
        p.addCentredArc (cx, cy, r, r, 0.0f, 0.0f, MathConstants<float>::twoPi * frac, true);
        g.setColour (c);
        g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    }

    ScreenView::View viewFor (const String& id)
    {
        if (id == ParamID::low || id == ParamID::mid || id == ParamID::high) return ScreenView::View::eq;
        if (id == ParamID::squeeze || id == ParamID::attack) return ScreenView::View::squeeze;
        if (id == ParamID::blend || id == ParamID::level) return ScreenView::View::mix;
        return ScreenView::View::wave;
    }
}

//==============================================================================
//  Art
//==============================================================================
AffineTransform Art::transform() { return AffineTransform::scale (scale).translated (offsetX, offsetY); }

Art::Sheet::Sheet()
{
    faceBg = ImageCache::getFromMemory (SculptorAssets::face_bg_png, SculptorAssets::face_bg_pngSize);
    const auto meta = JSON::parse (String::fromUTF8 (SculptorAssets::sprites_json, SculptorAssets::sprites_jsonSize));
    auto pt = [] (const var& a) { return Point<float> ((float) a[0], (float) a[1]); };
    screenCentre = pt (meta["screen"]["centre"]);
    glassR = meta["screen"]["glass_r"];
    for (auto* id : { ParamID::low, ParamID::mid, ParamID::high, ParamID::squeeze, ParamID::attack, ParamID::blend, ParamID::level })
    {
        const auto k = meta["knobs"][id];
        knobs.push_back ({ id, k["label"].toString(), pt (k["centre"]), (float) k["d"] });
    }
    engageFoot = pt (meta["footswitches"]["engage"]["centre"]);
    boostFoot  = pt (meta["footswitches"]["boost"]["centre"]);
    footD = meta["footswitches"]["engage"]["d"];
    engageLed = pt (meta["leds"]["engage"]["centre"]);
    boostLed  = pt (meta["leds"]["boost"]["centre"]);
}

//==============================================================================
//  ScreenView
//==============================================================================
ScreenView::ScreenView (SculptorProcessor& p) : proc (p)
{
    setOpaque (false);
    lastFrameMs = Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

bool ScreenView::isLive() const
{
    return Time::getMillisecondCounterHiRes() - proc.telemetry.lastBlockMs.load() < 300.0;
}

void ScreenView::touched (const String& knobId)
{
    lastKnob = knobId;
    viewUntilMs = Time::getMillisecondCounterHiRes() + 2000.0;
}

ScreenView::View ScreenView::currentView() const
{
    switch (proc.screenView.load())
    {
        case 1: return View::wave;
        case 2: return View::eq;
        case 3: return View::squeeze;
        default: break;
    }
    if (Time::getMillisecondCounterHiRes() < viewUntilMs) return viewFor (lastKnob);
    return View::wave;
}

void ScreenView::runIdle (float dt)
{
    const float sr = 48000.0f;
    if (! idleReady)
    {
        idleRiff = makeIdleRiff (sr);
        idleEngine.init (sr);
        idleReady = true;
    }
    auto& e = idleEngine;
    e.setSqueeze (proc.knob (ParamID::squeeze)); e.setAttack (proc.knob (ParamID::attack));
    e.setBlend (proc.knob (ParamID::blend));     e.setLevel (proc.knob (ParamID::level));
    e.setLow (proc.knob (ParamID::low)); e.setMid (proc.knob (ParamID::mid)); e.setHigh (proc.knob (ParamID::high));
    e.setEngage (proc.isEngaged()); e.setBoost (proc.isBoosted());
    const int n = jmin (4800, (int) (sr * dt));
    float pk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        pk = jmax (pk, std::abs (e.process (idleRiff[idlePos])));
        idlePos = (idlePos + 1) % idleRiff.size();
    }
    const int N = dyt::SculptorDSP::kScope, w = e.scopeWrite();
    for (int i = 0; i < (int) waveIn.size(); ++i)
    {
        const int j = (w + i * N / (int) waveIn.size()) & (N - 1);
        waveIn[(size_t) i] = e.scopeInput()[j];
        waveOut[(size_t) i] = e.scopeOutput()[j];
    }
    const auto t = e.telemetry();
    for (int b = 0; b < 3; ++b) gr[(size_t) b] += (t.grDb[b] - gr[(size_t) b]) * 0.25f;
    outPeakDb = Decibels::gainToDecibels (pk, -60.0f);
}

void ScreenView::step (float dt)
{
    if (isLive())
    {
        auto& t = proc.telemetry;
        {
            const SpinLock::ScopedLockType lock (t.scopeLock);
            const int N = dyt::SculptorDSP::kScope;
            for (int i = 0; i < (int) waveIn.size(); ++i)
            {
                const int j = i * N / (int) waveIn.size();
                waveIn[(size_t) i] = t.scopeIn[(size_t) j];
                waveOut[(size_t) i] = t.scopeOut[(size_t) j];
            }
        }
        for (int b = 0; b < 3; ++b) gr[(size_t) b] += (t.grDb[(size_t) b].load() - gr[(size_t) b]) * 0.25f;
        outPeakDb = Decibels::gainToDecibels (t.outPeak.exchange (0.0f), -60.0f);
    }
    else
        runIdle (dt);

    std::rotate (grHistory.begin(), grHistory.begin() + 1, grHistory.end());
    grHistory.back() = gr[1];
}

void ScreenView::timerCallback()
{
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = (float) jlimit (0.001, 0.1, (now - lastFrameMs) / 1000.0);
    lastFrameMs = now;
    step (dt);
    repaint();
}

// The screen is drawn on a 480-unit square, like the pedal's 480 x 480 panel.
void ScreenView::paint (Graphics& g)
{
    const float S = 480.0f, C = 240.0f;
    g.addTransform (AffineTransform::scale ((float) getWidth() / S, (float) getHeight() / S));
    Path glass;
    glass.addEllipse (0.0f, 0.0f, S, S);
    g.reduceClipRegion (glass);

    ColourGradient bg (Colour (0xff0b1418), C, C, Colour (0xff020304), C + C, C, true);
    bg.addColour (0.8, Colour (0xff05090b));
    g.setGradientFill (bg);
    g.fillRect (0.0f, 0.0f, S, S);
    g.setColour (kBlue.withAlpha (0.10f));
    for (float r : { 70.0f, 130.0f, 190.0f })
        g.drawEllipse (C - r, C - r, 2.0f * r, 2.0f * r, 1.0f);

    if (! proc.isEngaged())
        paintBypass (g);
    else
        switch (currentView())
        {
            case View::eq:      paintEq (g); break;
            case View::squeeze: paintSqueeze (g); break;
            case View::mix:     paintMix (g); break;
            case View::wave:    paintWave (g); break;
        }

    // a touch of glass
    ColourGradient sheen (Colours::white.withAlpha (0.08f), S * 0.35f, S * 0.18f, Colours::white.withAlpha (0.0f), S * 0.5f, S * 0.55f, true);
    g.setGradientFill (sheen);
    g.fillRect (0.0f, 0.0f, S, S);
}

void ScreenView::paintWave (Graphics& g)
{
    const float C = 240.0f;
    glowStroke (g, polar (waveIn.data(), (int) waveIn.size(), C, C, 150.0f, 72.0f), Colours::white.withAlpha (0.85f), 2.0f);
    glowStroke (g, polar (waveOut.data(), (int) waveOut.size(), C, C, 150.0f, 72.0f), kBlue, 3.5f);
    const float radii[3] = { 76.0f, 62.0f, 48.0f };
    for (int b = 0; b < 3; ++b)
    {
        arc (g, C, C, radii[b], 1.0f, kBlue.withAlpha (0.14f), 9.0f);
        arc (g, C, C, radii[b], gr[(size_t) b] / 18.0f, kBlue, 9.0f);
    }
    drawText (g, (gr[1] > 0.05f ? "-" : "") + String (gr[1], 1), Dyt::font (36.0f, true), { C - 60.0f, C - 26.0f, 120.0f, 40.0f }, Colours::white);
    drawText (g, "dB", Dyt::font (18.0f), { C - 40.0f, C + 12.0f, 80.0f, 22.0f }, kBlue);
    g.setColour (Colours::white.withAlpha (0.8f)); g.fillRect (C - 82.0f, 438.0f, 24.0f, 3.0f);
    drawText (g, "IN", Dyt::font (22.0f), { C - 54.0f, 428.0f, 40.0f, 24.0f }, Colours::white.withAlpha (0.8f));
    g.setColour (kBlue); g.fillRect (C - 2.0f, 437.0f, 24.0f, 4.0f);
    drawText (g, "OUT", Dyt::font (22.0f), { C + 24.0f, 428.0f, 50.0f, 24.0f }, kBlue);
}

void ScreenView::paintEq (Graphics& g)
{
    const float x0 = 56.0f, x1 = 424.0f, y0 = 230.0f, scale = 9.0f;
    auto fx = [&] (float f) { return x0 + (std::log10 (f) - std::log10 (40.0f)) / (std::log10 (12000.0f) - std::log10 (40.0f)) * (x1 - x0); };
    const float db[3] = { dyt::SculptorDSP::bandDbFor (proc.knob (ParamID::low)), dyt::SculptorDSP::bandDbFor (proc.knob (ParamID::mid)),
                          dyt::SculptorDSP::bandDbFor (proc.knob (ParamID::high)) };
    auto resp = [&] (float f)
    {
        const float l = 1.0f / (1.0f + std::pow (f / 250.0f, 4.0f)), h = 1.0f / (1.0f + std::pow (2500.0f / f, 4.0f));
        return db[0] * l + db[2] * h + db[1] * jmax (0.0f, 1.0f - l - h);
    };
    const char* ids[3] = { ParamID::low, ParamID::mid, ParamID::high };
    const float edges[4] = { 40.0f, 250.0f, 2500.0f, 12000.0f };
    for (int b = 0; b < 3; ++b)
    {
        g.setColour (kBlue.withAlpha (lastKnob == ids[b] ? 0.16f : 0.05f));
        g.fillRect (fx (edges[b]), y0 - 120.0f, fx (edges[b + 1]) - fx (edges[b]), 240.0f);
    }
    g.setColour (Colours::white.withAlpha (0.25f));
    g.drawLine (x0, y0, x1, y0, 1.0f);
    for (float f : { 250.0f, 2500.0f })
    {
        const float dash[] = { 4.0f, 5.0f };
        g.drawDashedLine ({ fx (f), y0 - 120.0f, fx (f), y0 + 120.0f }, dash, 2, 1.0f);
    }
    Path curve;
    for (int i = 0; i <= 120; ++i)
    {
        const float f = 40.0f * std::pow (12000.0f / 40.0f, (float) i / 120.0f);
        const Point<float> p { fx (f), y0 - resp (f) * scale };
        if (i == 0) curve.startNewSubPath (p); else curve.lineTo (p);
    }
    glowStroke (g, curve, kBlue, 4.0f);
    const char* labels[3] = { "LOW", "MID", "HIGH" };
    const float at[3] = { 100.0f, 800.0f, 5000.0f };
    for (int b = 0; b < 3; ++b)
    {
        drawText (g, labels[b], Dyt::font (22.0f, true), { fx (at[b]) - 50.0f, y0 + 134.0f, 100.0f, 24.0f },
                  lastKnob == ids[b] ? Colours::white : Colours::white.withAlpha (0.6f));
        const bool whole = std::abs (db[b] - std::round (db[b])) < 0.05f;
        const String val = whole ? (std::round (db[b]) > 0.0f ? "+" : "") + String (roundToInt (db[b])) + " dB" : signedDb (db[b], 1);
        drawText (g, val, Dyt::font (21.0f),
                  { fx (at[b]) - 60.0f, y0 + 162.0f, 120.0f, 24.0f }, kBlue);
    }
    drawText (g, "250 Hz", Dyt::font (18.0f), { fx (250.0f) - 50.0f, y0 - 150.0f, 100.0f, 22.0f }, Colours::white.withAlpha (0.6f));
    drawText (g, "2.5 kHz", Dyt::font (18.0f), { fx (2500.0f) - 50.0f, y0 - 150.0f, 100.0f, 22.0f }, Colours::white.withAlpha (0.6f));
}

void ScreenView::paintSqueeze (Graphics& g)
{
    const float C = 240.0f;
    const float radii[3] = { 186.0f, 158.0f, 130.0f };
    const char* labels[3] = { "LOW", "MID", "HIGH" };
    for (int b = 0; b < 3; ++b)
    {
        arc (g, C, C, radii[b], 1.0f, kBlue.withAlpha (0.12f), 18.0f);
        arc (g, C, C, radii[b], gr[(size_t) b] / 18.0f, kBlue, 18.0f);
        const float a = -MathConstants<float>::halfPi - 0.13f;
        drawText (g, labels[b], Dyt::font (17.0f, true), { C + std::cos (a) * radii[b] - 74.0f, C + std::sin (a) * radii[b] - 11.0f, 60.0f, 22.0f },
                  Colours::white.withAlpha (0.75f), Justification::centredRight);
    }
    Path trace;
    for (int i = 0; i < (int) grHistory.size(); ++i)
    {
        const Point<float> p { C - 90.0f + (float) i * 180.0f / 120.0f, C + 50.0f + grHistory[(size_t) i] * 3.0f };
        if (i == 0) trace.startNewSubPath (p); else trace.lineTo (p);
    }
    g.setColour (Colours::white.withAlpha (0.55f));
    g.strokePath (trace, PathStrokeType (2.0f));
    const bool atk = lastKnob == ParamID::attack && proc.screenView.load() == 0;
    const String big = atk ? proc.apvts.getParameter (ParamID::attack)->getCurrentValueAsText()
                           : String (proc.knob (ParamID::squeeze) * 10.0f, 1);
    drawText (g, big, Dyt::font (52.0f, true), { C - 120.0f, C - 52.0f, 240.0f, 60.0f }, Colours::white);
    drawText (g, atk ? "ATTACK" : "SQUEEZE", Dyt::font (20.0f, true, 0.1f), { C - 80.0f, C + 8.0f, 160.0f, 24.0f }, kBlue);
}

void ScreenView::paintMix (Graphics& g)
{
    const float C = 240.0f, b = proc.knob (ParamID::blend);
    arc (g, C, C, 182.0f, 1.0f, Colours::white.withAlpha (0.18f), 14.0f);
    arc (g, C, C, 182.0f, b, kBlue, 14.0f);
    arc (g, C, C, 150.0f, 1.0f, kBlue.withAlpha (0.12f), 8.0f);
    arc (g, C, C, 150.0f, (outPeakDb + 48.0f) / 48.0f, Colours::white.withAlpha (0.9f), 8.0f);
    const bool lvl = lastKnob == ParamID::level;
    drawText (g, lvl ? proc.apvts.getParameter (ParamID::level)->getCurrentValueAsText() : String (roundToInt (b * 100.0f)) + "%",
              Dyt::font (50.0f, true), { C - 130.0f, C - 50.0f, 260.0f, 60.0f }, Colours::white);
    drawText (g, lvl ? "LEVEL" : "BLEND", Dyt::font (20.0f, true, 0.1f), { C - 80.0f, C + 10.0f, 160.0f, 24.0f }, kBlue);
    drawText (g, "output " + (outPeakDb < -59.0f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : String (roundToInt (outPeakDb))) + " dBFS",
              Dyt::font (18.0f), { C - 110.0f, C + 44.0f, 220.0f, 24.0f }, Colours::white.withAlpha (0.65f));
}

void ScreenView::paintBypass (Graphics& g)
{
    const float C = 240.0f;
    glowStroke (g, polar (waveIn.data(), (int) waveIn.size(), C, C, 150.0f, 72.0f), Colours::white.withAlpha (0.85f), 2.0f);
    drawText (g, "BYPASS", Dyt::font (40.0f, true, 0.06f), { C - 120.0f, C - 34.0f, 240.0f, 50.0f }, Colours::white.withAlpha (0.8f));
    drawText (g, proc.isBoosted() ? "boost only" : "your dry guitar", Dyt::font (20.0f), { C - 100.0f, C + 16.0f, 200.0f, 26.0f }, kBlue);
}

//==============================================================================
//  Pedal controls
//==============================================================================
Footswitch::Footswitch (RangedAudioParameter& p)
    : attachment (p, [this] (float v) { on = v >= 0.5f; if (onChange) onChange(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

bool Footswitch::hitTest (int x, int y)
{
    return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= (float) getWidth() * 0.5f;
}

void Footswitch::mouseDown (const MouseEvent&)
{
    pressed = true;
    attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f);
    if (onChange) onChange();
}

void Footswitch::mouseUp (const MouseEvent&)
{
    pressed = false;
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
    drawText (g, CharPointer_UTF8 ("HOW COMPRESSION WORKS \xe2\x86\x92"), Dyt::font (11.5f, true, 0.1f), r, Dyt::ink);
}

void LearnButton::mouseUp (const MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        URL ("https://discoveryourtone.com").launchInDefaultBrowser();
}

//==============================================================================
//  PedalFace
//==============================================================================
PedalFace::PedalFace (SculptorProcessor& p)
    : proc (p),
      screen (p),
      engageSw (*p.apvts.getParameter (ParamID::engage)),
      boostSw (*p.apvts.getParameter (ParamID::boost)),
      licenceChip (p.getLicence())
{
    setLookAndFeel (&lnf);
    hint = defaultHint;
    const auto& s = *art;

    addAndMakeVisible (screen);
    screen.getProperties().set ("hint", kHintScreen);

    for (auto& k : s.knobs)
    {
        auto* sl = knobs.add (new Slider());
        sl->setComponentID (k.id);
        sl->setSliderStyle (Slider::RotaryVerticalDrag);
        sl->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        sl->setRotaryParameters (MathConstants<float>::pi * (1.0f + 1.0f / 6.0f), MathConstants<float>::pi * (3.0f - 1.0f / 6.0f), true);
        sl->setMouseDragSensitivity (220);
        sl->setPopupDisplayEnabled (true, true, this);
        sl->setMouseCursor (MouseCursor::UpDownResizeCursor);
        for (auto& h : kKnobHints)
            if (k.id == h.id) sl->getProperties().set ("hint", h.hint);
        knobAtts.add (new AudioProcessorValueTreeState::SliderAttachment (p.apvts, k.id, *sl));
        sl->setDoubleClickReturnValue (true, p.apvts.getParameter (k.id)->convertFrom0to1 (p.apvts.getParameter (k.id)->getDefaultValue()));
        const String id = k.id;
        sl->onValueChange = [this, sl, id]
        {
            if (sl->isMouseButtonDown() || sl->hasKeyboardFocus (false) || sl->isMouseOver()) screen.touched (id);
            repaint (sl->getBounds().expanded (6));
        };
        addAndMakeVisible (sl);
    }

    for (auto* fs : { &engageSw, &boostSw })
    {
        addAndMakeVisible (fs);
        fs->onChange = [this] { repaint(); };
    }
    engageSw.getProperties().set ("hint", kHintEngage);
    boostSw.getProperties().set ("hint", kHintBoost);

    viewBox.addItemList (SculptorProcessor::screenViews(), 1);
    viewBox.setSelectedId (proc.screenView.load() + 1, dontSendNotification);
    viewBox.onChange = [this] { proc.screenView = jmax (0, viewBox.getSelectedId() - 1); };
    viewBox.getProperties().set ("hint", kHintView);
    addAndMakeVisible (viewBox);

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
            setHint (SculptorProcessor::getStarterBlurb (id - 1));
            screen.touched (ParamID::squeeze);
            repaint();
        }
    };
    starterTones.getProperties().set ("hint", kHintStarter);
    addAndMakeVisible (starterTones);

    learn.getProperties().set ("hint", "Opens a plain-English walkthrough of what a compressor does, and why splitting it into three bands helps.");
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
    for (auto* sl : knobs) sl->setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

Slider* PedalFace::getKnob (const String& id)
{
    for (auto* sl : knobs)
        if (sl->getComponentID() == id) return sl;
    return nullptr;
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
    const float r = s.glassR;
    screen.setBounds (Art::toFace ({ s.screenCentre.x - r, s.screenCentre.y - r, 2.0f * r, 2.0f * r }).toNearestInt());

    for (size_t i = 0; i < s.knobs.size(); ++i)
    {
        const auto& k = s.knobs[i];
        const float d = k.d * Art::scale * 1.1f;
        knobs[(int) i]->setBounds (Rectangle<float> (d, d).withCentre (Art::toFace (k.centre.x, k.centre.y)).toNearestInt());
    }
    const float footD = s.footD * Art::scale;
    engageSw.setBounds (Rectangle<float> (footD, footD).withCentre (Art::toFace (s.engageFoot.x, s.engageFoot.y)).toNearestInt());
    boostSw.setBounds (Rectangle<float> (footD, footD).withCentre (Art::toFace (s.boostFoot.x, s.boostFoot.y)).toNearestInt());

    const int x = 452, w = 284;
    viewBox.setBounds (x, 318, w, 28);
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
    auto text = [this] (const char* id) { return proc.apvts.getParameter (id)->getCurrentValueAsText(); };
    const bool on = proc.isEngaged(), boost = proc.isBoosted();
    const float grMid = proc.telemetry.grDb[1].load();
    const String pedal = on ? (boost ? "ON + BOOST" : "ON") : (boost ? "BOOST ONLY" : "BYPASS");
    const String squeezeNow = ! on ? String ("OFF")
                            : screen.isLive() ? String (CharPointer_UTF8 ("\xe2\x88\x92")) + String (grMid, 1) + " dB" : "PLAY";
    return { "SQUEEZE", text (ParamID::squeeze).upToFirstOccurrenceOf (" ", false, false),
             "ATTACK",  text (ParamID::attack),
             "BLEND",   text (ParamID::blend),
             "LOW",     text (ParamID::low),
             "MID",     text (ParamID::mid),
             "HIGH",    text (ParamID::high),
             "LEVEL",   text (ParamID::level),
             "MID SQUEEZE", squeezeNow,
             "PEDAL",   pedal };
}

void PedalFace::timerCallback()
{
    if (const int chosen = proc.getChosenProgram() + 1; chosen > 0 && starterTones.getSelectedId() != chosen)
        starterTones.setSelectedId (chosen, dontSendNotification);
    if (viewBox.getSelectedId() != proc.screenView.load() + 1)
        viewBox.setSelectedId (proc.screenView.load() + 1, dontSendNotification);

    auto values = readoutValues();
    if (values != shownReadout)
    {
        shownReadout = values;
        repaint (Rectangle<int> (450, 98, 288, 196));
    }
}

void PedalFace::paintPedal (Graphics& g)
{
    const auto& s = *art;
    Graphics::ScopedSaveState ss (g);

    // The face, rescaled once to the pixels on screen so it stays crisp at every window size.
    const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int w = roundToInt (120.0f * Art::scale * px), h = roundToInt (188.0f * Art::scale * px);
    if (faceCache.getWidth() != w || faceCache.getHeight() != h)
        faceCache = s.faceBg.rescaled (w, h, Graphics::highResamplingQuality);
    g.drawImageTransformed (faceCache, AffineTransform::scale (1.0f / px).translated (Art::offsetX, Art::offsetY));

    g.addTransform (Art::transform());

    // Knob pointers: 300 degrees of travel, white, as on the real knobs
    for (size_t i = 0; i < s.knobs.size(); ++i)
    {
        const auto& k = s.knobs[i];
        auto* sl = knobs[(int) i];
        const float v = (float) sl->valueToProportionOfLength (sl->getValue());
        const float a = degreesToRadians (-150.0f + 300.0f * v);
        const float r = k.d * 0.5f;
        const Point<float> dir { std::sin (a), -std::cos (a) };
        g.setColour (Colour (0xfff4f4f4));
        g.drawLine ({ k.centre + dir * (r * 0.25f), k.centre + dir * (r * 0.74f) }, jmax (0.6f, r * 0.085f));
    }

    // LEDs: red for ENGAGE, blue for BOOST, with their glow
    auto led = [&g] (Point<float> c, Colour col, bool lit)
    {
        if (lit)
        {
            ColourGradient glow (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + 4.5f, c.y, true);
            g.setGradientFill (glow);
            g.fillEllipse (c.x - 4.5f, c.y - 4.5f, 9.0f, 9.0f);
        }
        g.setColour (Colour (0xff111111));
        g.fillEllipse (c.x - 1.5f, c.y - 1.5f, 3.0f, 3.0f);
        g.setColour (lit ? col : Colour (0xff1d1f22));
        g.fillEllipse (c.x - 1.17f, c.y - 1.17f, 2.33f, 2.33f);
        if (lit) { g.setColour (Colours::white.withAlpha (0.85f)); g.fillEllipse (c.x - 0.7f, c.y - 0.7f, 0.8f, 0.8f); }
    };
    led (s.engageLed, Colour (0xffff3b30), proc.isEngaged());
    led (s.boostLed, Colour (0xff3d8bff), proc.isBoosted());

    // Footswitch caps press in a touch while held
    for (auto [fs, c] : { std::pair<Footswitch*, Point<float>> { &engageSw, s.engageFoot }, { &boostSw, s.boostFoot } })
        if (fs->isPressed())
        {
            g.setColour (Colours::black.withAlpha (0.22f));
            g.fillEllipse (c.x - 5.3f, c.y - 5.3f, 10.6f, 10.6f);
        }
}

void PedalFace::paintColumn (Graphics& g)
{
    const float x = 452.0f, w = 284.0f;

    // Headline: ink words, final word in Signal Blue, full stop
    {
        const auto f = Dyt::font (32.0f, true, 0.05f);
        const String a ("THE "), b ("SCULPTOR.");
        const float wa = GlyphArrangement::getStringWidth (f, a);
        g.setFont (f);
        g.setColour (Dyt::ink);
        g.drawText (a, Rectangle<float> (x, 30.0f, wa + 4.0f, 40.0f), Justification::centredLeft, false);
        g.setColour (Dyt::signalBlue);
        g.drawText (b, Rectangle<float> (x + wa, 30.0f, w - wa, 40.0f), Justification::centredLeft, false);
    }
    drawText (g, CharPointer_UTF8 ("MULTI-BAND COMPRESSOR \xc2\xb7 EQ \xc2\xb7 BOOST"), Dyt::font (9.5f, true, 0.12f),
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
            const bool accent = i == 7 || (i == 8 && v.startsWith ("ON"));
            g.setColour (accent ? Dyt::signalBlue : Dyt::ink);
            g.setFont (Dyt::font (v.length() > 7 ? 14.0f : 18.0f, true));
            g.drawFittedText (v, cell.withTrimmedTop (16.0f).toNearestInt(), Justification::centredLeft, 1, 0.7f);
        }
    }

    auto label = [&] (const String& t, float y)
    {
        drawText (g, t, Dyt::font (9.5f, true, 0.16f), { x, y, w, 14.0f }, Dyt::ink.withAlpha (0.55f), Justification::centredLeft);
    };
    label ("SCREEN", 302.0f);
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

    label ("QUICK MOVES", 546.0f);
    const char* moves[] = { "Stomp ENGAGE to hear before and after.",
                            "Turn a knob and the screen shows what it changes.",
                            "BOOST works on its own, for a clean solo lift." };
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
    g.setColour (Dyt::signalBlue);
    g.fillRect (0.0f, 0.0f, W_, 8.0f);
    g.fillRect (0.0f, H_ - 8.0f, W_, 8.0f);
    paintPedal (g);
    paintColumn (g);
}

//==============================================================================
//  Editor: fixed-aspect, resizable, scales the face
//==============================================================================
SculptorEditor::SculptorEditor (SculptorProcessor& p)
    : AudioProcessorEditor (p), face (p)
{
    addAndMakeVisible (face);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) PedalFace::baseWidth / PedalFace::baseHeight);
    setResizeLimits ((int) (PedalFace::baseWidth * 0.7), (int) (PedalFace::baseHeight * 0.7),
                     PedalFace::baseWidth * 2, PedalFace::baseHeight * 2);
    setSize (PedalFace::baseWidth, PedalFace::baseHeight);
}

void SculptorEditor::resized()
{
    face.setBounds (0, 0, PedalFace::baseWidth, PedalFace::baseHeight);
    face.setTransform (AffineTransform::scale ((float) getWidth() / (float) PedalFace::baseWidth));
}
