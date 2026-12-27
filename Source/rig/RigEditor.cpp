#include "RigEditor.h"
#include "RigAssets.h"
#include "Blocks.h"

using namespace juce;

//==============================================================================
static Typeface::Ptr loadFace (const char* data, int size) { return Typeface::createSystemTypefaceFor (data, (size_t) size); }

static Image rigImage (const char* data, int size) { return ImageCache::getFromMemory (data, size); }

namespace RigUI
{
    static Typeface::Ptr& reg()  { static Typeface::Ptr t = loadFace (RigAssets::Jost400_ttf, RigAssets::Jost400_ttfSize); return t; }
    static Typeface::Ptr& bld()  { static Typeface::Ptr t = loadFace (RigAssets::Jost600_ttf, RigAssets::Jost600_ttfSize); return t; }
    Font font (float size, bool bold, float tracking)
    {
        Font f (FontOptions (bold ? bld() : reg()).withHeight (size));
        return f.withExtraKerningFactor (tracking);
    }
}
using namespace RigUI;

static void drawTracked (Graphics& g, const String& s, Rectangle<float> r, float size, bool bold, float tracking, Colour c, Justification j)
{
    g.setColour (c); g.setFont (font (size, bold, tracking)); g.drawText (s, r, j, false);
}

static const String dot (CharPointer_UTF8 ("  \xc2\xb7  "));

//==============================================================================
RigLook::RigLook()
{
    regular = RigUI::reg(); bold = RigUI::bld();
    setColour (TextButton::buttonColourId, panel2);
    setColour (TextButton::textColourOffId, text);
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (ToggleButton::textColourId, text);
    setColour (Label::textColourId, text);
    setColour (Slider::textBoxTextColourId, text);
}

Typeface::Ptr RigLook::getTypefaceForFont (const Font& f) { return f.isBold() ? bold : regular; }

Font RigLook::getTextButtonFont (TextButton&, int h) { return font (jmin (14.0f, (float) h * 0.42f), true, 0.22f); }
Font RigLook::getLabelFont (Label& l) { return font (jmax (13.0f, l.getFont().getHeight()), false, 0.0f); }

void RigLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? azure.withAlpha (0.2f) : (down ? Colour (0xff23272d) : over ? Colour (0xff1d2126) : Colour (0xff15181c)));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (on ? azure : over ? Colour (0xff4a515a) : Colour (0xff30353c));
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
}

void RigLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&)
{
    auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float d = jmin (r.getWidth(), r.getHeight());
    auto c = r.withSizeKeepingCentre (d, d);
    Path arc; arc.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f, d * 0.5f, 0.0f, a0, a1, true);
    g.setColour (line); g.strokePath (arc, PathStrokeType (2.0f));
    Path val; val.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f, d * 0.5f, 0.0f, a0, a0 + pos * (a1 - a0), true);
    g.setColour (azure); g.strokePath (val, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    auto cap = c.reduced (d * 0.16f);
    g.setGradientFill (ColourGradient (Colour (0xff4b5058), cap.getCentreX() - cap.getWidth() * 0.2f, cap.getY(), Colour (0xff1b1d21), cap.getCentreX(), cap.getBottom(), false));
    g.fillEllipse (cap);
    const float ang = a0 + pos * (a1 - a0);
    const Point<float> p0 = cap.getCentre(), p1 = p0.getPointOnCircumference (cap.getWidth() * 0.42f, ang), p2 = p0.getPointOnCircumference (cap.getWidth() * 0.16f, ang);
    g.setColour (text); g.drawLine ({ p2, p1 }, 2.0f);
}

void RigLook::drawToggleButton (Graphics& g, ToggleButton& b, bool, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromRight (40.0f).withSizeKeepingCentre (36.0f, 20.0f);
    g.setColour (b.getToggleState() ? azure : Colour (0xff2a2f36)); g.fillRoundedRectangle (sw, 10.0f);
    g.setColour (b.getToggleState() ? Colours::white : dim);
    g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre ({ b.getToggleState() ? sw.getRight() - 10.0f : sw.getX() + 10.0f, sw.getCentreY() }));
    drawTracked (g, b.getButtonText(), r, 13.0f, false, 0.0f, text, Justification::centredLeft);
}

//==============================================================================
ChainTile::ChainTile (RigProcessor& p, int b) : proc (p), block (b)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    switch (b)
    {
        case RigProcessor::sculptor:   thumb = rigImage (RigAssets::pedal_sculptor_png, RigAssets::pedal_sculptor_pngSize); break;
        case RigProcessor::engine:     thumb = rigImage (RigAssets::pedal_engine_png, RigAssets::pedal_engine_pngSize); break;
        case RigProcessor::powerhouse: thumb = rigImage (RigAssets::amp_head_png, RigAssets::amp_head_pngSize); break;
        case RigProcessor::cabinet:    thumb = rigImage (RigAssets::cab_2x12_png, RigAssets::cab_2x12_pngSize); break;
        case RigProcessor::hypnotist:  thumb = rigImage (RigAssets::pedal_hypnotist_png, RigAssets::pedal_hypnotist_pngSize); break;
        case RigProcessor::alchemist:  thumb = rigImage (RigAssets::pedal_alchemist_png, RigAssets::pedal_alchemist_pngSize); break;
        default: break;
    }
}

void ChainTile::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool over = isMouseOver();
    g.setGradientFill (ColourGradient (active ? azure.withAlpha (0.18f) : Colour (0xff1a1d22), 0, r.getY(), active ? azure.withAlpha (0.05f) : Colour (0xff15171b), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (active ? azure : over ? Colour (0xff3a4048) : line); g.drawRoundedRectangle (r, 10.0f, 1.0f);
    auto th = r.reduced (8.0f).removeFromLeft (40.0f);
    if (block < 0)
    {
        auto grid = th.withSizeKeepingCentre (33.0f, 33.0f);
        for (int i = 0; i < 9; ++i)
        {
            g.setColour (i == 4 ? azure : Colour (0xff3a4048));
            g.fillRoundedRectangle (grid.getX() + (float) (i % 3) * 12.0f, grid.getY() + (float) (i / 3) * 12.0f, 9.0f, 9.0f, 2.0f);
        }
    }
    else if (thumb.isValid())
    {
        if (block == RigProcessor::cabinet)   // the cab you picked
            thumb = proc.selectedCab() == 2 ? rigImage (RigAssets::cab_4x12_png, RigAssets::cab_4x12_pngSize) : rigImage (RigAssets::cab_2x12_png, RigAssets::cab_2x12_pngSize);
        g.setOpacity (1.0f);
        g.drawImage (thumb, th, RectanglePlacement::centred);
    }
    auto tx = r.withTrimmedLeft (58.0f).reduced (0.0f, 14.0f);
    const String name = block < 0 ? String ("RIG") : String (RigProcessor::blockName (block)).toUpperCase();
    drawTracked (g, name, tx.removeFromTop (18.0f), 12.0f, true, 0.07f, text, Justification::centredLeft);
    drawTracked (g, block < 0 ? String ("Everything") : String (RigProcessor::blockJob (block)), tx, 10.5f, true, 0.12f, block < 0 ? dim : azure, Justification::centredLeft);
    if (block >= 0)
    {
        const bool on = proc.isBlockOn (block);
        auto dotR = Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getRight() - 12.0f, r.getY() + 12.0f });
        if (on) { g.setColour (azure.withAlpha (0.35f)); g.fillEllipse (dotR.expanded (3.0f)); }
        g.setColour (on ? azure : Colour (0xff3a3f46)); g.fillEllipse (dotR);
    }
    if (active) { g.setColour (azure); g.fillRoundedRectangle (r.getX() + 18.0f, r.getBottom() + 6.0f, r.getWidth() - 36.0f, 3.0f, 1.5f); }
}

//==============================================================================
RigOverview::RigOverview (RigProcessor& p) : proc (p)
{
    pedals[0] = rigImage (RigAssets::pedal_sculptor_png, RigAssets::pedal_sculptor_pngSize);
    pedals[1] = rigImage (RigAssets::pedal_engine_png, RigAssets::pedal_engine_pngSize);
    pedals[2] = rigImage (RigAssets::pedal_hypnotist_png, RigAssets::pedal_hypnotist_pngSize);
    pedals[3] = rigImage (RigAssets::pedal_alchemist_png, RigAssets::pedal_alchemist_pngSize);
    head = rigImage (RigAssets::amp_head_png, RigAssets::amp_head_pngSize);
    cab2 = rigImage (RigAssets::cab_2x12_png, RigAssets::cab_2x12_pngSize);
    cab4 = rigImage (RigAssets::cab_4x12_png, RigAssets::cab_4x12_pngSize);
}

void RigOverview::resized()
{
    const float W = (float) getWidth(), H = (float) getHeight();
    const float ph = H * 0.60f, pw = ph * pedals[0].getWidth() / (float) pedals[0].getHeight();
    const float floorY = H - 26.0f;
    const float gap = 16.0f;
    const float m = 40.0f;
    const float xs[4] = { m, m + pw + gap, W - m - 2 * pw - gap, W - m - pw };
    for (int i = 0; i < 4; ++i) rPedal[i] = { xs[i], floorY - ph, pw, ph };
    // the amp on its cab: as big as fits between the pedals
    const bool four = proc.selectedCab() == 2;
    const float room = W - 2 * (xs[1] + pw) - 30.0f, cabFloor = floorY - 34.0f;
    const AmpStack st (four, jmin (room / AmpStack::cabW (four), (cabFloor - 14.0f) / AmpStack::totalH (four)), W * 0.5f, cabFloor);
    rCab = st.cab; rHead = st.head;
}

int RigOverview::hitTestBlock (Point<float> p) const
{
    const int pedalBlock[4] = { RigProcessor::sculptor, RigProcessor::engine, RigProcessor::hypnotist, RigProcessor::alchemist };
    for (int i = 0; i < 4; ++i) if (rPedal[i].contains (p)) return pedalBlock[i];
    if (rHead.contains (p)) return RigProcessor::powerhouse;
    if (rCab.contains (p)) return RigProcessor::cabinet;
    return -2;
}

void RigOverview::mouseMove (const MouseEvent& e)
{
    const int h = hitTestBlock (e.position);
    if (h != hover) { hover = h; setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
}

void RigOverview::mouseUp (const MouseEvent& e)
{
    const int h = hitTestBlock (e.position);
    if (h >= 0 && onOpen) onOpen (h);
}

void RigOverview::paint (Graphics& g)
{
    resized();   // follows the cab choice
    const float W = (float) getWidth(), H = (float) getHeight();
    // room: soft spotlight on a dark wall, floor with a faint azure glow
    g.setGradientFill (ColourGradient (Colour (0xff22262c), W * 0.5f, 0, Colour (0xff0b0c0f), W * 0.5f, H, true));
    g.fillAll();
    const float floorY = H * 0.74f;
    g.setGradientFill (ColourGradient (Colour (0xff17191d), 0, floorY, Colour (0xff09090b), 0, H, false));
    g.fillRect (0.0f, floorY, W, H - floorY);
    g.setColour (Colours::white.withAlpha (0.05f)); g.drawHorizontalLine ((int) floorY, 0, W);
    for (float x = 0; x < W; x += 22.0f) { g.setColour (Colours::white.withAlpha (0.012f)); g.fillRect (x, 0.0f, 2.0f, floorY); }

    const float ty = jmax (8.0f, rPedal[0].getY() - 50.0f);
    const float lw = rPedal[1].getRight() - rPedal[0].getX();
    drawTracked (g, "BEFORE THE AMP", { rPedal[0].getX(), ty, lw, 16.0f }, 11.0f, true, 0.3f, dim, Justification::centred);
    drawTracked (g, "SHAPE" + dot + "DRIVE", { rPedal[0].getX(), ty + 18.0f, lw, 14.0f }, 10.0f, true, 0.26f, azure, Justification::centred);
    drawTracked (g, "AFTER THE AMP", { rPedal[2].getX(), ty, lw, 16.0f }, 11.0f, true, 0.3f, dim, Justification::centred);
    drawTracked (g, "MOVEMENT" + dot + "SPACE", { rPedal[2].getX(), ty + 18.0f, lw, 14.0f }, 10.0f, true, 0.26f, azure, Justification::centred);

    // signal line along the floor
    const float ly = H - 12.0f;
    { ColourGradient sg (azure.withAlpha (0.1f), 30, ly, azure.withAlpha (0.1f), W - 30, ly, false); sg.addColour (0.5, azure.withAlpha (0.9f)); g.setGradientFill (sg); }
    g.fillRect (30.0f, ly - 0.8f, W - 60.0f, 1.6f);

    auto shadowed = [&g] (const Image& img, Rectangle<float> r, bool glow)
    {
        g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (r.getX() + r.getWidth() * 0.08f, r.getBottom() - 8.0f, r.getWidth() * 0.84f, 16.0f);
        if (glow) { g.setColour (azure.withAlpha (0.25f)); g.fillRoundedRectangle (r.expanded (6.0f), 14.0f); }
        g.setOpacity (1.0f);
        g.drawImage (img, r, RectanglePlacement::stretchToFit);
    };
    const bool four = proc.selectedCab() == 2;
    shadowed (four ? cab4 : cab2, rCab, hover == RigProcessor::cabinet);
    if (! proc.isBlockOn (RigProcessor::cabinet)) { g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (rCab, 18.0f); }
    AmpStack (four, rCab.getWidth() / AmpStack::cabW (four), rCab.getCentreX(), rCab.getBottom()).contactShadow (g);
    if (hover == RigProcessor::powerhouse) { g.setColour (azure.withAlpha (0.25f)); g.fillRoundedRectangle (rHead.expanded (6.0f), 14.0f); }
    g.setOpacity (1.0f); g.drawImage (head, rHead, RectanglePlacement::stretchToFit);
    const int pedalBlock[4] = { RigProcessor::sculptor, RigProcessor::engine, RigProcessor::hypnotist, RigProcessor::alchemist };
    for (int i = 0; i < 4; ++i)
    {
        shadowed (pedals[i], rPedal[i], hover == pedalBlock[i]);
        if (! proc.isBlockOn (pedalBlock[i])) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (rPedal[i].reduced (4.0f, 14.0f), 14.0f); }
    }
}

//==============================================================================
TunerView::TunerView (RigProcessor& p) : proc (p)
{
    addAndMakeVisible (mute);
    addAndMakeVisible (close);
    ref.setSliderStyle (Slider::LinearHorizontal);
    ref.setTextBoxStyle (Slider::TextBoxRight, false, 96, 22);
    ref.setColour (Slider::trackColourId, azure);
    ref.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    addAndMakeVisible (ref);
    muteAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, RigID::tunerMute, mute);
    refAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, RigID::reference, ref);
    close.onClick = [this] { if (onClose) onClose(); };
    startTimerHz (30);
}

TunerView::~TunerView() { stopTimer(); }

void TunerView::resized()
{
    auto r = getLocalBounds().reduced (220, 24);
    auto top = r.removeFromTop (46).reduced (24, 6);
    close.setBounds (top.removeFromRight (90));
    top.removeFromRight (16);
    mute.setBounds (top.removeFromRight (200));
    top.removeFromRight (16);
    ref.setBounds (top.removeFromRight (220).reduced (0, 6));
}

void TunerView::timerCallback()
{
    reading = proc.tuner.read (proc.apvts.getRawParameterValue (RigID::reference)->load());
    if (reading.valid) shownCents += (reading.cents - shownCents) * 0.35f;
    repaint();
}

void TunerView::paint (Graphics& g)
{
    g.fillAll (Colour (0xe0090a0c));
    auto r = getLocalBounds().toFloat().reduced (220.0f, 24.0f);
    g.setColour (Colour (0xff121418)); g.fillRoundedRectangle (r, 18.0f);
    g.setColour (Colour (0xff2a2f36)); g.drawRoundedRectangle (r, 18.0f, 1.0f);
    auto top = r.removeFromTop (46.0f);
    drawTracked (g, "TUNER", top.reduced (24.0f, 0.0f), 12.0f, true, 0.3f, text, Justification::centredLeft);
    g.setColour (Colour (0xff20242a)); g.drawHorizontalLine ((int) top.getBottom(), r.getX(), r.getRight());

    const bool inTune = reading.valid && std::abs (reading.cents) <= 3.0f;
    // strings, standard tuning; the nearest one lights up
    const char* sNames[] = { "E", "A", "D", "G", "B", "E" };
    const int sMidi[] = { 40, 45, 50, 55, 59, 64 };
    int nearest = -1; float best = 1e9f;
    if (reading.valid) for (int i = 0; i < 6; ++i) { const float d = std::abs ((float) (reading.midi - sMidi[i])); if (d < best && d <= 2) { best = d; nearest = i; } }
    const float sw = 46.0f, sx0 = r.getCentreX() - (6 * sw + 5 * 12.0f) * 0.5f;
    for (int i = 0; i < 6; ++i)
    {
        auto c = Rectangle<float> (sx0 + (float) i * (sw + 12.0f), r.getY() + 22.0f, sw, sw);
        const bool on = i == nearest;
        if (on) { g.setColour (azure.withAlpha (0.18f)); g.fillEllipse (c); }
        g.setColour (on ? azure : Colour (0xff30353d)); g.drawEllipse (c, 1.5f);
        drawTracked (g, sNames[i], c.withTrimmedBottom (10.0f), 17.0f, false, 0.0f, on ? Colours::white : Colour (0xffc9cfd5), Justification::centred);
        drawTracked (g, String (6 - i), c.withTrimmedTop (28.0f), 8.0f, false, 0.0f, dim2, Justification::centred);
    }

    auto big = r.withTrimmedTop (80.0f).removeFromTop (190.0f);
    if (reading.valid)
    {
        if (inTune) { auto ring = big.withSizeKeepingCentre (186.0f, 186.0f); g.setColour (azure.withAlpha (0.10f)); g.fillEllipse (ring); g.setColour (azure.withAlpha (0.6f)); g.drawEllipse (ring, 2.0f); }
        drawTracked (g, reading.name, big, 150.0f, false, 0.0f, Colours::white, Justification::centred);
        drawTracked (g, String (reading.octave), big.withTrimmedLeft (big.getWidth() * 0.5f + 64.0f).withTrimmedTop (90.0f), 32.0f, false, 0.0f, dim, Justification::centredLeft);
    }
    else
        drawTracked (g, "Play one string", big, 30.0f, false, 0.0f, dim, Justification::centred);

    auto info = r.withTrimmedTop (275.0f).removeFromTop (40.0f);
    if (reading.valid)
    {
        drawTracked (g, String (reading.hz, 1) + " Hz" + dot + (reading.cents >= 0 ? "+" : "") + String (roundToInt (reading.cents)) + " cents",
                     info.removeFromTop (18.0f), 13.0f, false, 0.0f, dim, Justification::centred);
        auto pill = info.withSizeKeepingCentre (inTune ? 130.0f : 230.0f, 24.0f).translated (0.0f, 4.0f);
        g.setColour (inTune ? azure.withAlpha (0.18f) : Colour (0xff1c2026)); g.fillRoundedRectangle (pill, 12.0f);
        g.setColour (inTune ? azure : Colour (0xff3a4048)); g.drawRoundedRectangle (pill, 12.0f, 1.0f);
        drawTracked (g, inTune ? String ("IN TUNE") : (reading.cents < 0 ? "TOO LOW" + dot + "TIGHTEN" : "TOO HIGH" + dot + "LOOSEN"),
                     pill, 10.5f, true, 0.26f, inTune ? Colour (0xffcfe9f7) : text, Justification::centred);
    }

    // 41 lights from -50 to +50 cents; the one nearest the reading is lit
    auto bar = r.withTrimmedTop (335.0f).removeFromTop (60.0f).reduced (70.0f, 0.0f);
    const float step = bar.getWidth() / 40.0f;
    const int litIndex = reading.valid ? jlimit (0, 40, roundToInt ((shownCents + 50.0f) / 2.5f)) : -1;
    for (int i = 0; i <= 40; ++i)
    {
        const bool lit = i == litIndex;
        const float h = i == 20 ? 46.0f : (i % 5 == 0 ? 30.0f : 20.0f);
        auto l = Rectangle<float> (bar.getX() + (float) i * step - 4.0f, bar.getCentreY() - h * 0.5f, 8.0f, h);
        if (lit) { g.setColour (azure.withAlpha (0.35f)); g.fillRoundedRectangle (l.expanded (4.0f), 5.0f); }
        g.setColour (lit ? azure : (i % 10 == 0 ? Colour (0xff3a4048) : Colour (0xff252930)));
        g.fillRoundedRectangle (l, 3.0f);
    }
    auto lab = r.withTrimmedTop (400.0f).removeFromTop (16.0f).reduced (70.0f, 0.0f);
    const char* marks[] = { "-50", "-25", "0", "+25", "+50" };
    for (int i = 0; i < 5; ++i)
        drawTracked (g, marks[i], Rectangle<float> (lab.getX() + (float) i * lab.getWidth() / 4.0f - 30.0f, lab.getY(), 60.0f, 16.0f), 10.5f, false, 0.0f, i == 2 ? azure : dim2, Justification::centred);
    drawTracked (g, "Pluck one string. Turn its peg until the light sits in the middle.", r.withTrimmedTop (440.0f).removeFromTop (24.0f), 13.0f, false, 0.0f, dim, Justification::centred);
}

//==============================================================================
AmpStage::AmpStage (RigProcessor& p) : proc (p)
{
    surround = rigImage (RigAssets::ph_surround_png, RigAssets::ph_surround_pngSize).convertedToFormat (Image::SingleChannel);
    cab2 = rigImage (RigAssets::cab_2x12_png, RigAssets::cab_2x12_pngSize);
    cab4 = rigImage (RigAssets::cab_4x12_png, RigAssets::cab_4x12_pngSize);
}

void AmpStage::paint (Graphics& g)
{
    if (amp.isEmpty()) return;
    const auto st = stage.toFloat();
    const auto a = amp.toFloat();
    // The Powerhouse's own screen has a studio wall behind the head; paint the stage over it
    g.setGradientFill (ColourGradient (Colour (0xff1d2126), st.getCentreX(), st.getY(), Colour (0xff0b0c0f), st.getCentreX(), st.getBottom(), true));
    g.drawImage (surround, a.expanded (1.0f), RectanglePlacement::stretchToFit, true);
    // then stand the chosen cab under the head's feet
    const bool four = proc.selectedCab() == 2;
    const Image& cab = four ? cab4 : cab2;
    const float k = a.getWidth() / 1208.0f, scale = 1119.5f * k / AmpStack::headW;      // the head is 1119.5 of the screen's 1208
    const AmpStack s (four, scale, a.getX() + (44.0f + 1119.5f * 0.5f) * k, a.getY() + 574.0f * k - 1.0f + AmpStack::cabH (four) * scale);
    const auto rc = s.cab;
    g.setOpacity (1.0f);
    g.drawImage (cab, rc, RectanglePlacement::stretchToFit);
    s.contactShadow (g);
    if (! proc.isBlockOn (RigProcessor::cabinet)) { g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (rc, 20.0f); }
}

//==============================================================================
RigEditor::RigEditor (RigProcessor& p) : AudioProcessorEditor (p), proc (p), overview (p)
{
    setLookAndFeel (&look);
    content.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (content);
    cab2 = rigImage (RigAssets::cab_2x12_png, RigAssets::cab_2x12_pngSize);
    cab4 = rigImage (RigAssets::cab_4x12_png, RigAssets::cab_4x12_pngSize);

    const int order[] = { -1, RigProcessor::sculptor, RigProcessor::engine, RigProcessor::powerhouse, RigProcessor::cabinet, RigProcessor::hypnotist, RigProcessor::alchemist };
    for (int b : order)
    {
        auto* t = tiles.add (new ChainTile (proc, b));
        t->onClick = [this, b] { showTuner (false); showPage (b); };
        content.addAndMakeVisible (t);
    }
    overview.onOpen = [this] (int b) { showPage (b); };
    content.addAndMakeVisible (overview);
    ampStage.setInterceptsMouseClicks (false, false);
    content.addChildComponent (ampStage);

    tunerButton.setClickingTogglesState (true);
    tunerButton.onClick = [this] { showTuner (tunerButton.getToggleState()); };
    content.addAndMakeVisible (tunerButton);
    limiterButton.onClick = [this] { proc.limiterMode.store ((proc.limiterMode.load() + 1) % RigProcessor::numLimiterModes); showLimiter(); };
    limiterButton.setTooltip ("Test build: click to compare limiters");
    content.addAndMakeVisible (limiterButton);
    showLimiter();

    auto knob = [this] (Slider& s, const char* id, std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>& att)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s.setPopupDisplayEnabled (true, true, nullptr);
        content.addAndMakeVisible (s);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
    };
    knob (inKnob, RigID::input, inAtt);
    knob (gateKnob, RigID::gate, gateAtt);
    knob (outKnob, RigID::output, outAtt);
    inKnob.setTooltip ("Input level"); gateKnob.setTooltip ("Noise gate"); outKnob.setTooltip ("Output level");

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setResizeLimits ((int) (baseWidth * 0.6), (int) (baseHeight * 0.6), (int) (baseWidth * 1.8), (int) (baseHeight * 1.8));
    setSize (baseWidth, baseHeight);
    showPage (-1);
    startTimerHz (30);
}

RigEditor::~RigEditor()
{
    stopTimer();
    tuner.reset();
    for (auto& e : blockEditors) e.reset();   // each pedal's screen goes before the rig's look-and-feel
    setLookAndFeel (nullptr);
}

String RigEditor::tipFor (int p) const
{
    switch (p)
    {
        case RigProcessor::sculptor:   return "SQUEEZE evens out loud and soft notes. BLEND mixes the squeezed sound with your dry guitar.";
        case RigProcessor::engine:     return "Pick OD, DIST or FUZZ with the switch, then set how much dirt with DRIVE.";
        case RigProcessor::powerhouse: return "This amp gets dirtier as you turn it up. Past 6 it starts to growl. CABINET turns the cab on and off.";
        case RigProcessor::cabinet:    return "Pick the 2x12 or the 4x12, then move the mic. The centre is brighter, the edge is warmer.";
        case RigProcessor::hypnotist:  return "MODE picks the movement. SPEED sets how fast it moves, DEPTH sets how much.";
        case RigProcessor::alchemist:  return "TIME is the gap between echoes, FEEDBACK is how many. SPACE picks the room, VERB how much.";
        default:                       return "Click any piece of gear to open it. Your sound flows left to right, like a real rig.";
    }
}

std::unique_ptr<Component> RigEditor::makeScreen (int b)
{
    auto& block = proc.getBlock (b);
    switch (b)
    {
        case RigProcessor::sculptor:  return rig_sculptor::makePage (block);
        case RigProcessor::engine:    return rig_engine::makePage (block);
        case RigProcessor::cabinet:   return rig_cabinet::makePage (block);
        case RigProcessor::hypnotist: return rig_hypnotist::makePage (block);
        case RigProcessor::alchemist: return rig_alchemist::makePage (block);
        default: break;
    }
    // The Powerhouse brings its own screen
    std::unique_ptr<AudioProcessorEditor> e (block.createEditorIfNeeded());
    if (e != nullptr) e->setResizable (false, false);
    return e;
}

void RigEditor::showPage (int p)
{
    page = p;
    for (int i = 0; i < tiles.size(); ++i) tiles[i]->active = (i - 1) == p;
    overview.setVisible (p < 0);
    for (int b = 0; b < RigProcessor::numBlocks; ++b)
    {
        if (b == p && blockEditors[(size_t) b] == nullptr)
        {
            blockEditors[(size_t) b] = makeScreen (b);
            if (auto* e = blockEditors[(size_t) b].get()) content.addChildComponent (e);
        }
        if (auto* e = blockEditors[(size_t) b].get()) e->setVisible (b == p);
    }
    ampStage.setVisible (p == RigProcessor::powerhouse);
    ampStage.toFront (false);
    if (tuner != nullptr) tuner->toFront (false);
    layoutStage();
    repaint();
}

void RigEditor::showLimiter()
{
    const char* names[] = { "LIMITER: CURRENT", "CLEAN: SAME VOLUME", "CLEAN: MORE ROOM" };
    const int m = proc.limiterMode.load();
    limiterButton.setButtonText (names[m]);
    limiterButton.setToggleState (m != RigProcessor::limiterCurrent, dontSendNotification);
}

void RigEditor::showTuner (bool on)
{
    tunerButton.setToggleState (on, dontSendNotification);
    proc.tunerOpen.store (on);
    if (on && tuner == nullptr)
    {
        tuner = std::make_unique<TunerView> (proc);
        tuner->onClose = [this] { showTuner (false); };
        content.addAndMakeVisible (*tuner);
        layoutStage();
    }
    else if (! on) tuner.reset();
    repaint();
}

void RigEditor::resized()
{
    content.setBounds (0, 0, baseWidth, baseHeight);
    content.setTransform (AffineTransform::scale ((float) getWidth() / (float) baseWidth));

    // chain strip: RIG tile then the six blocks, with arrows between
    const int x0 = 70, gap = 18, rigW = 112;
    const int tileW = (baseWidth - 2 * x0 - rigW - 6 * gap) / 6;
    int x = x0;
    for (int i = 0; i < tiles.size(); ++i)
    {
        const int w = i == 0 ? rigW : tileW;
        tiles[i]->setBounds (x, headerH + 10, w, 62);
        x += w + gap;
    }
    tunerButton.setBounds (baseWidth - 24 - 110, 10, 110, 36);
    limiterButton.setBounds (baseWidth - 24 - 110 - 12 - 230, 10, 230, 36);
    const int fy = baseHeight - footerH + 9;
    inKnob.setBounds (190, fy, 32, 32);
    gateKnob.setBounds (300, fy, 32, 32);
    outKnob.setBounds (baseWidth - 210, fy, 32, 32);
    layoutStage();
}

void RigEditor::layoutStage()
{
    const auto st = stageBounds();
    overview.setBounds (st);
    if (tuner != nullptr) tuner->setBounds (st);
    for (int b = 0; b < RigProcessor::numBlocks; ++b)
    {
        auto* e = blockEditors[(size_t) b].get();
        if (e == nullptr || ! e->isVisible()) continue;
        if (b == RigProcessor::powerhouse)   // the head sits on its cab; the cab runs off the bottom of the stage
        {
            const float w = 580.0f * 1208.0f / 1119.5f, h = w * 624.0f / 1208.0f;          // body 580 wide: room to see the cab under it
            e->setBounds (Rectangle<float> (w, h).withPosition ((float) st.getCentreX() - (44.0f + 1119.5f * 0.5f) * w / 1208.0f, (float) st.getY() + 18.0f - 25.0f * w / 1208.0f).toNearestInt());
            ampStage.setBounds (st);
            ampStage.stage = st.withZeroOrigin();
            ampStage.amp = e->getBounds() - st.getPosition();
            continue;
        }
        e->setBounds (st);   // the gear pages fill the stage
    }
}

void RigEditor::timerCallback()
{
    // The pieces' knobs aren't DAW parameters, so tell the DAW the project has something new to save.
    if (proc.pedalMoved.exchange (false))
        proc.updateHostDisplay (AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
    inShown = jmax (proc.inLevel.load(), inShown * 0.85f);
    outShown = jmax (proc.outLevel.load(), outShown * 0.85f);
    mini = proc.tuner.read (proc.apvts.getRawParameterValue (RigID::reference)->load());
    for (auto* t : tiles) t->repaint();
    if (page < 0) overview.repaint();
    if (page == RigProcessor::powerhouse) { layoutStage(); ampStage.repaint(); }   // follows the cab choice
    repaint (0, getHeight() - (int) (footerH * getHeight() / (float) baseHeight) - 2, getWidth(), getHeight());
}

void RigEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.addTransform (AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    const float W = (float) baseWidth, H = (float) baseHeight;

    // header
    g.setGradientFill (ColourGradient (Colour (0xff1a1d22), 0, 0, Colour (0xff121418), 0, (float) headerH, false)); g.fillRect (0.0f, 0.0f, W, (float) headerH);
    g.setColour (Colour (0xff23272d)); g.drawHorizontalLine (headerH - 1, 0, W);
    auto logo = Rectangle<float> (24.0f, 16.0f, 44.0f, 24.0f);
    g.setColour (text); g.drawRoundedRectangle (logo, 5.0f, 1.5f);
    drawTracked (g, "DYT", logo, 12.0f, true, 0.12f, text, Justification::centred);
    drawTracked (g, "THE RIG", { 80.0f, 12.0f, 300.0f, 18.0f }, 15.0f, true, 0.2f, text, Justification::centredLeft);
    drawTracked (g, "DISCOVER YOUR TONE", { 80.0f, 30.0f, 300.0f, 14.0f }, 9.5f, false, 0.32f, dim, Justification::centredLeft);
    const String pageName = page < 0 ? String ("The whole rig") : String (RigProcessor::blockName (page));
    drawTracked (g, pageName, { W * 0.5f - 200.0f, 0.0f, 400.0f, (float) headerH }, 15.0f, false, 0.02f, text, Justification::centred);

    // chain strip with the signal arrows
    g.setGradientFill (ColourGradient (Colour (0xff111317), 0, (float) headerH, Colour (0xff0e1013), 0, (float) (headerH + chainH), false));
    g.fillRect (0.0f, (float) headerH, W, (float) chainH);
    g.setColour (Colour (0xff1f2328)); g.drawHorizontalLine (headerH + chainH - 1, 0, W);
    auto jack = [&g] (Point<float> c)
    {
        g.setGradientFill (ColourGradient (Colour (0xffe6eaee), c.x - 6, c.y - 6, Colour (0xff3a3e44), c.x + 8, c.y + 8, false));
        g.fillEllipse (Rectangle<float> (24.0f, 24.0f).withCentre (c));
        g.setColour (Colours::black); g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (c));
    };
    const float cy = (float) headerH + 41.0f;
    jack ({ 34.0f, cy }); jack ({ W - 34.0f, cy });
    drawTracked (g, "GUITAR", { 4.0f, cy + 14.0f, 60.0f, 12.0f }, 8.0f, true, 0.18f, dim, Justification::centred);
    drawTracked (g, "OUTPUT", { W - 64.0f, cy + 14.0f, 60.0f, 12.0f }, 8.0f, true, 0.18f, dim, Justification::centred);
    auto arrowTo = [&g, cy] (float xa, float xb)
    {
        g.setColour (azure.withAlpha (0.8f)); g.fillRect (xa, cy - 1.0f, xb - xa - 5.0f, 2.0f);
        Path p; p.addTriangle (xb - 6.0f, cy - 5.0f, xb, cy, xb - 6.0f, cy + 5.0f); g.fillPath (p);
    };
    arrowTo (48.0f, (float) tiles[0]->getX() - 2.0f);
    for (int i = 0; i + 1 < tiles.size(); ++i) arrowTo ((float) tiles[i]->getRight() + 3.0f, (float) tiles[i + 1]->getX() - 2.0f);
    arrowTo ((float) tiles.getLast()->getRight() + 3.0f, W - 48.0f);

    // stage backdrop
    auto st = stageBounds().toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff1d2126), st.getCentreX(), st.getY(), Colour (0xff0b0c0f), st.getCentreX(), st.getBottom(), true));
    g.fillRect (st);

    // footer
    auto ft = Rectangle<float> (0.0f, H - (float) footerH, W, (float) footerH);
    g.setGradientFill (ColourGradient (Colour (0xff121418), 0, ft.getY(), Colour (0xff0e1013), 0, H, false)); g.fillRect (ft);
    g.setColour (Colour (0xff20242a)); g.drawHorizontalLine ((int) ft.getY(), 0, W);
    auto meter = [&g] (Rectangle<float> r, float lin)
    {
        g.setColour (Colour (0xff07080a)); g.fillRoundedRectangle (r, 3.0f);
        const float db = Decibels::gainToDecibels (lin, -60.0f), frac = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setGradientFill (ColourGradient (Colour (0xff1f6f99), r.getX(), 0, frac > 0.97f ? Colour (0xffe8f6fd) : azure, r.getRight(), 0, false));
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * frac), 3.0f);
    };
    const float fy = ft.getCentreY();
    drawTracked (g, "INPUT", { 24.0f, fy - 8.0f, 50.0f, 16.0f }, 9.0f, true, 0.2f, dim, Justification::centredLeft);
    meter ({ 76.0f, fy - 3.0f, 104.0f, 6.0f }, inShown);
    drawTracked (g, "GATE", { 240.0f, fy - 8.0f, 50.0f, 16.0f }, 9.0f, true, 0.2f, dim, Justification::centredRight);
    const float gate = proc.apvts.getRawParameterValue (RigID::gate)->load();
    drawTracked (g, gate <= -89.5f ? String ("OFF") : String ((int) gate) + " dB", { 340.0f, fy - 8.0f, 60.0f, 16.0f }, 11.0f, false, 0.0f, Colour (0xffc9cfd5), Justification::centredLeft);
    // the plain-English tip
    auto tip = Rectangle<float> (410.0f, fy - 12.0f, W - 410.0f - 420.0f, 24.0f);
    g.setColour (azure); g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre ({ tip.getX() + 10.0f, fy }));
    drawTracked (g, "i", Rectangle<float> (20.0f, 20.0f).withCentre ({ tip.getX() + 10.0f, fy }), 12.0f, true, 0.0f, Colours::white, Justification::centred);
    drawTracked (g, tunerButton.getToggleState() ? String ("Pluck one string. Turn its peg until the light sits in the middle.") : tipFor (page),
                 tip.withTrimmedLeft (30.0f), 12.5f, false, 0.0f, Colour (0xffc9cfd5), Justification::centredLeft);
    // mini tuner
    auto mt = Rectangle<float> (W - 400.0f, fy - 17.0f, 170.0f, 34.0f);
    g.setColour (Colour (0xff0a0b0d)); g.fillRoundedRectangle (mt, 8.0f);
    g.setColour (line); g.drawRoundedRectangle (mt, 8.0f, 1.0f);
    drawTracked (g, mini.valid ? mini.name : String ("-"), mt.withWidth (30.0f).translated (6.0f, 0.0f), 16.0f, false, 0.0f, text, Justification::centred);
    const int miniLit = mini.valid ? jlimit (0, 20, roundToInt ((mini.cents + 50.0f) / 5.0f)) : -1;
    for (int i = 0; i <= 20; ++i)
    {
        const bool lit = i == miniLit;
        g.setColour (lit ? azure : Colour (0xff30353c));
        g.fillRoundedRectangle (mt.getX() + 42.0f + (float) i * 4.6f, mt.getCentreY() - (lit ? 6.0f : 4.0f), 2.0f, lit ? 12.0f : 8.0f, 1.0f);
    }
    drawTracked (g, mini.valid ? (mini.cents >= 0 ? "+" : "") + String (roundToInt (mini.cents)) : String(), mt.withTrimmedLeft (140.0f), 10.5f, false, 0.0f, azure, Justification::centredLeft);
    drawTracked (g, "OUTPUT", { W - 170.0f, fy - 8.0f, 50.0f, 16.0f }, 9.0f, true, 0.2f, dim, Justification::centredLeft);
    meter ({ W - 116.0f, fy - 3.0f, 92.0f, 6.0f }, outShown);
    if (tunerButton.getToggleState() && proc.apvts.getRawParameterValue (RigID::tunerMute)->load() >= 0.5f)
        drawTracked (g, "MUTED", { W - 116.0f, fy + 5.0f, 92.0f, 12.0f }, 8.5f, true, 0.2f, azure, Justification::centredRight);
}

void RigEditor::paintOverChildren (Graphics&) {}
