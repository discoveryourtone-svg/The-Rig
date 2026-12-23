#include "Gear.h"
#include "RigAssets.h"

using namespace juce;
using namespace RigUI;

namespace Gear
{
//==============================================================================
void text (Graphics& g, const String& s, Rectangle<float> r, float size, bool bold, float tracking, Colour c, Justification j)
{
    g.setColour (c); g.setFont (font (size, bold, tracking)); g.drawText (s, r, j, false);
}

void para (Graphics& g, const String& s, Rectangle<float> r, float size, Colour c, int maxLines)
{
    AttributedString a; a.setText (s); a.setFont (font (size)); a.setColour (c); a.setLineSpacing (size * 0.16f); a.setWordWrap (AttributedString::byWord);
    TextLayout t; t.createLayout (a, r.getWidth());
    for (float k = size; t.getNumLines() > maxLines && k > 9.0f; ) { k -= 0.5f; a.setFont (font (k)); t.createLayout (a, r.getWidth()); }
    t.draw (g, r);
}

void panel (Graphics& g, Rectangle<float> r)
{
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (r.translated (0.0f, 5.0f).expanded (1.0f), 15.0f);
    g.setGradientFill (ColourGradient (Colour (0xf01b1f25), 0, r.getY(), Colour (0xf0101216), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (Colour (0xff2a2f36)); g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
    ColourGradient hi (Colours::transparentWhite, r.getX() + 14.0f, 0, Colours::transparentWhite, r.getRight() - 14.0f, 0, false);
    hi.addColour (0.5, Colours::white.withAlpha (0.16f));
    g.setGradientFill (hi); g.fillRect (r.getX() + 14.0f, r.getY() + 0.5f, r.getWidth() - 28.0f, 1.0f);
}

void stage (Graphics& g, Rectangle<float> r, Point<float> light)
{
    g.setColour (Colour (0xff0b0c0f)); g.fillRect (r);
    ColourGradient wall (Colour (0xff56616d), light.x, light.y, Colour (0xff0c0d10), light.x + r.getWidth() * 0.52f, light.y, true);
    wall.addColour (0.22, Colour (0xff3a434c)); wall.addColour (0.5, Colour (0xff1d2227)); wall.addColour (0.8, Colour (0xff111317));
    g.setGradientFill (wall); g.fillRect (r);
    for (float x = r.getX(); x < r.getRight(); x += 22.0f) { g.setColour (Colours::black.withAlpha (0.10f)); g.fillRect (x, r.getY(), 1.4f, r.getHeight()); g.setColour (Colours::white.withAlpha (0.013f)); g.fillRect (x + 1.4f, r.getY(), 1.0f, r.getHeight()); }
    // a cooler light low down behind the gear
    ColourGradient cool (azure.withAlpha (0.20f), light.x, r.getBottom() - 60.0f, azure.withAlpha (0.0f), light.x + 430.0f, r.getBottom() - 60.0f, true);
    g.setGradientFill (cool); g.fillRect (r);
    // floor
    const float fy = r.getBottom() - 64.0f;
    ColourGradient fl (Colour (0xff16191d), 0, fy, Colour (0xff07080a), 0, r.getBottom(), false);
    g.setGradientFill (fl); g.setOpacity (0.86f); g.fillRect (r.withTop (fy)); g.setOpacity (1.0f);
    ColourGradient pool (Colour (0xff3d4650).withAlpha (0.55f), light.x, r.getBottom() - 18.0f, Colours::transparentBlack, light.x + 420.0f, r.getBottom() - 18.0f, true);
    g.setGradientFill (pool); g.fillRect (r.withTop (fy));
    ColourGradient edge (azure.withAlpha (0.0f), r.getX() + 120.0f, 0, azure.withAlpha (0.0f), r.getRight() - 120.0f, 0, false);
    edge.addColour (0.5, azure.withAlpha (0.55f));
    g.setGradientFill (edge); g.fillRect (r.getX() + 120.0f, fy, r.getWidth() - 240.0f, 1.0f);
}

Image asset (const char* file)
{
    for (int i = 0; i < RigAssets::namedResourceListSize; ++i)
        if (String (RigAssets::originalFilenames[i]) == file)
        {
            int size = 0;
            if (auto* data = RigAssets::getNamedResource (RigAssets::namedResourceList[i], size)) return ImageCache::getFromMemory (data, size);
        }
    jassertfalse;
    return {};
}

void Bitmap::draw (Graphics& g, Rectangle<float> r)
{
    if (! src.isValid()) return;
    const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int w = jmax (1, roundToInt (r.getWidth() * px)), h = jmax (1, roundToInt (r.getHeight() * px));
    if (cache.getWidth() != w || cache.getHeight() != h)
        cache = (w < src.getWidth()) ? src.rescaled (w, h, Graphics::highResamplingQuality) : src.rescaled (w, h, Graphics::mediumResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImageTransformed (cache, AffineTransform::scale (r.getWidth() / (float) w, r.getHeight() / (float) h).translated (r.getX(), r.getY()));
}

//==============================================================================
Knob::Knob (APVTS& s, const char* id, Style st, float dia, float pr, Colour pc) : style (st), d (dia), pipR (pr), pipCol (pc)
{
    setSliderStyle (Slider::RotaryVerticalDrag);
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setMouseDragSensitivity (220);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity (true);
    att = std::make_unique<APVTS::SliderAttachment> (s, id, *this);
    if (auto* p = s.getParameter (id)) { setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue())); setTitle (p->getName (40)); }
}

bool Knob::hitTest (int x, int y)
{
    return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= d * 0.5f + 5.0f;
}

void Knob::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float v = (float) valueToProportionOfLength (getValue()), a = degreesToRadians (-135.0f + 270.0f * v), r = d * 0.5f;
    if (pipR > 0.0f)
        for (int i = 0; i < 11; ++i)
        {
            const float lit = jlimit (0.0f, 1.0f, v * 10.0f - (float) i + 1.0f) * (v < 0.004f ? 0.0f : 1.0f);
            if (lit <= 0.01f) continue;
            const auto p = c.getPointOnCircumference (pipR, degreesToRadians (-135.0f + 27.0f * (float) i));
            ColourGradient glow (pipCol.withAlpha (0.75f * lit), p.x, p.y, pipCol.withAlpha (0.0f), p.x + 7.5f, p.y, true);
            g.setGradientFill (glow); g.fillEllipse (Rectangle<float> (15.0f, 15.0f).withCentre (p));
            g.setColour (pipCol.interpolatedWith (Colours::white, 0.35f).withAlpha (lit)); g.fillEllipse (Rectangle<float> (5.4f, 5.4f).withCentre (p));
            g.setColour (Colours::white.withAlpha (0.85f * lit)); g.fillEllipse (Rectangle<float> (2.2f, 2.2f).withCentre (p.translated (-0.5f, -0.6f)));
        }
    if (isMouseOverOrDragging())
    {
        ColourGradient halo (Colours::transparentWhite, c.x, c.y, azure.withAlpha (0.0f), c.x + r + 9.0f, c.y, true);
        halo.addColour (r / (r + 9.0f) - 0.02, azure.withAlpha (0.0f)); halo.addColour (r / (r + 9.0f), azure.withAlpha (0.42f));
        g.setGradientFill (halo); g.fillEllipse (Rectangle<float> (2 * r + 18.0f, 2 * r + 18.0f).withCentre (c));
    }
    const bool onMetal = style == chrome || style == brass || style == brassBig;
    const float r0 = r * (style == chrome || style == brassBig ? 0.22f : 0.26f), r1 = r * (style == chrome || style == brassBig ? 0.64f : 0.72f), w = jmax (2.6f, r * 0.105f);
    Path line; line.addRoundedRectangle (-w * 0.5f, -r1, w, r1 - r0, w * 0.35f);
    const auto rot = AffineTransform::rotation (a).translated (c.x, c.y);
    // inlaid: a dark edge on one side, a light edge on the other
    g.setColour ((onMetal ? Colours::white : Colours::black).withAlpha (onMetal ? 0.75f : 0.8f)); g.fillPath (line, rot.translated (0.6f, 0.9f));
    g.setColour (style == blue ? Colour (0xff5bc4ee) : style == brass || style == brassBig ? Colour (0xff24180a) : style == chrome ? Colour (0xff16191c) : Colour (0xfff3f5f6));
    if (style == blue) { g.saveState(); g.setColour (azure.withAlpha (0.35f)); g.strokePath (line, PathStrokeType (3.0f), rot); g.restoreState(); g.setColour (Colour (0xff7fd3f4)); }
    g.fillPath (line, rot);
}

void led (Graphics& g, Point<float> c, bool on, Colour col, float r)
{
    if (! on) return;
    ColourGradient bloom (col.withAlpha (0.60f), c.x, c.y, col.withAlpha (0.0f), c.x + r * 3.6f, c.y, true);
    bloom.addColour (0.35, col.withAlpha (0.28f));
    g.setGradientFill (bloom); g.fillEllipse (Rectangle<float> (r * 7.2f, r * 7.2f).withCentre (c));
    ColourGradient core (Colours::white, c.x - r * 0.12f, c.y + r * 0.08f, col, c.x + r, c.y + r * 0.35f, true);
    core.addColour (0.45, col.interpolatedWith (Colours::white, 0.55f));
    g.setGradientFill (core); g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
    g.setColour (Colours::white.withAlpha (0.9f)); g.fillEllipse (Rectangle<float> (r * 0.62f, r * 0.42f).withCentre (c.translated (-r * 0.3f, -r * 0.45f)));
}

void pressed (Graphics& g, Point<float> c)
{
    ColourGradient d (Colours::black.withAlpha (0.18f), c.x, c.y, Colours::black.withAlpha (0.52f), c.x + 22.5f, c.y, true);
    g.setGradientFill (d); g.fillEllipse (Rectangle<float> (45.0f, 45.0f).withCentre (c));
}

//==============================================================================
PedalView::PedalView (const char* file) : art (file) { setSize (W, H); startTimerHz (30); }

void PedalView::paint (Graphics& g)
{
    art.draw (g, getLocalBounds().toFloat());
    g.addTransform (AffineTransform::translation (faceX, faceY));
    paintUnder (g);
}

void PedalView::timerCallback()
{
    const auto now = liveState();
    if (now != last) { last = now; repaint(); }
}

void PedalView::describe (Component& c, const String& n, const String& h, std::function<String()> v) { infos[&c] = { n, h, std::move (v) }; }

const Info* PedalView::infoFor (const Component* c) const
{
    for (; c != nullptr && c != this; c = c->getParentComponent())
        if (auto it = infos.find (c); it != infos.end()) return &it->second;
    return nullptr;
}

Knob& PedalView::knob (APVTS& s, const char* id, float cx, float cy, Knob::Style st, float d, const String& n, const String& h, float pr, Colour pc)
{
    auto* k = knobs.add (new Knob (s, id, st, d, pr, pc));
    const float box = jmax (d + 22.0f, pr * 2.0f + 18.0f);
    k->setBounds (at (cx, cy, box, box));
    addAndMakeVisible (k);
    auto* prm = s.getParameter (id);
    describe (*k, n, h, [prm] { return prm->getCurrentValueAsText(); });
    return *k;
}

//==============================================================================
PageLook::PageLook()
{
    setColour (ComboBox::textColourId, RigUI::text); setColour (ComboBox::arrowColourId, azure);
    setColour (PopupMenu::backgroundColourId, Colour (0xff16191e)); setColour (PopupMenu::textColourId, RigUI::text);
    setColour (PopupMenu::highlightedBackgroundColourId, azure.withAlpha (0.28f)); setColour (PopupMenu::highlightedTextColourId, Colours::white);
}

void PageLook::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& b)
{
    auto r = Rectangle<float> ((float) w, (float) h).reduced (0.5f);
    g.setColour (Colour (0xff0a0c0e)); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (b.isMouseOver (true) ? azure : Colour (0xff343a42)); g.drawRoundedRectangle (r, 8.0f, 1.0f);
    Path a; const float x = r.getRight() - 18.0f, y = r.getCentreY();
    a.startNewSubPath (x - 5.0f, y - 2.5f); a.lineTo (x, y + 2.5f); a.lineTo (x + 5.0f, y - 2.5f);
    g.setColour (azure); g.strokePath (a, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

void PageLook::positionComboBoxText (ComboBox& b, Label& l) { l.setBounds (8, 1, b.getWidth() - 40, b.getHeight() - 2); l.setFont (getComboBoxFont (b)); }

//==============================================================================
void Link::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool over = isMouseOver();
    g.setColour (over ? azure.withAlpha (0.22f) : Colour (0xff15191e)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (over ? azure : Colour (0xff3a424b)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    text (g, label + String (CharPointer_UTF8 ("  \xe2\x86\x92")), r, 11.0f, true, 0.12f, over ? Colours::white : RigUI::text, Justification::centred);
}

void Link::mouseUp (const MouseEvent& e) { if (getLocalBounds().contains (e.getPosition())) URL ("https://discoveryourtone.com").launchInDefaultBrowser(); }

//==============================================================================
void Starters::paint (Graphics& g)
{
    const auto names = pedal.starters();
    const int chosen = pedal.chosenStarter();
    const float h = rowH();
    for (int i = 0; i < names.size(); ++i)
    {
        auto r = Rectangle<float> (0.0f, h * (float) i, (float) getWidth(), h).reduced (0.0f, 2.0f);
        const bool on = i == chosen;
        if (on)
        {
            g.setGradientFill (ColourGradient (azure.withAlpha (0.34f), r.getX(), 0, azure.withAlpha (0.05f), r.getRight(), 0, false));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (azure); g.fillRoundedRectangle (r.withWidth (3.0f).reduced (0.0f, 5.0f), 1.5f);
        }
        else if (i == hover) { g.setColour (Colours::white.withAlpha (0.055f)); g.fillRoundedRectangle (r, 7.0f); }
        text (g, String (i + 1).paddedLeft ('0', 2), r.withTrimmedLeft (14.0f), 10.5f, true, 0.06f, on ? azure.brighter (0.4f) : dim2);
        text (g, names[i], r.withTrimmedLeft (44.0f), 15.0f, on, 0.01f, on ? Colours::white : i == hover ? RigUI::text : Colour (0xffbcc3ca));
    }
}

void Starters::mouseMove (const MouseEvent& e)
{
    const int i = (int) (e.position.y / rowH());
    if (i != hover) { hover = i < pedal.starters().size() ? i : -1; repaint(); }
}

void Starters::mouseUp (const MouseEvent& e)
{
    const int i = (int) (e.position.y / rowH());
    if (isPositiveAndBelow (i, pedal.starters().size())) { pedal.pickStarter (i); repaint(); if (onPick) onPick(); }
}

//==============================================================================
static const Rectangle<float> kLeft { 40.0f, 26.0f, 306.0f, 556.0f }, kRight { 934.0f, 26.0f, 306.0f, 556.0f };

PedalPage::PedalPage (std::unique_ptr<PedalView> p) : pedal (std::move (p)), starters (*pedal), learn (pedal->learnText())
{
    setLookAndFeel (&look);
    setSize (W, H);
    setOpaque (true);
    backdrop.draw = [this] (Graphics& g)
    {
        stage (g, getLocalBounds().toFloat(), { W * 0.5f, 235.0f });
        panel (g, kLeft); panel (g, kRight);
    };
    backdrop.setBounds (getLocalBounds());
    addAndMakeVisible (backdrop);
    words.draw = [this] (Graphics& g) { paintWords (g); };
    words.setBounds (getLocalBounds());
    addAndMakeVisible (words);

    const float k = 0.79f;
    pedal->setTransform (AffineTransform::scale (k).translated (W * 0.5f - PedalView::W * 0.5f * k, -4.0f));
    addAndMakeVisible (*pedal);

    starters.setBounds ((int) kLeft.getX() + 14, 154, (int) kLeft.getWidth() - 28, jmin (330, 42 * pedal->starters().size()));
    starters.onPick = [this] { focused = &starters; shown = {}; };
    addAndMakeVisible (starters);

    pedal->setupSelector (selector, selectorLabel, selectorHint);
    selector.setBounds ((int) kRight.getX() + 22, 336, (int) kRight.getWidth() - 44, 34);
    if (selectorLabel.isNotEmpty()) addAndMakeVisible (selector);
    learn.setBounds ((int) kRight.getX() + 22, 534, (int) kRight.getWidth() - 44, 32);
    addAndMakeVisible (learn);
    addMouseListener (this, true);
    startTimerHz (20);
}

PedalPage::~PedalPage()
{
    stopTimer();
    removeMouseListener (this);
    pedal->releaseSelector();     // its link to the menu goes before the menu does
    setLookAndFeel (nullptr);
}

void PedalPage::focus (const Component* c)
{
    const Component* next = nullptr;
    if (c == &starters || c == &learn) next = nullptr;
    else if (c == &selector || selector.isParentOf (c)) next = &selector;
    else if (pedal->infoFor (c) != nullptr) next = c;
    else return;                         // keep the last thing you touched on show
    if (next != focused) { focused = next; shown = {}; }
}

void PedalPage::mouseMove (const MouseEvent& e) { if (! ModifierKeys::currentModifiers.isAnyMouseButtonDown()) focus (e.originalComponent); }

void PedalPage::timerCallback()
{
    String now = String (pedal->chosenStarter()) + "|" + pedal->readout().joinIntoString ("|") + "|" + String::toHexString ((pointer_sized_int) focused);
    if (auto* i = focused != nullptr ? pedal->infoFor (focused) : nullptr) now << "|" << i->name << (i->value ? i->value() : String());
    if (now != shown) { shown = now; words.repaint (kLeft.toNearestInt()); words.repaint (kRight.toNearestInt()); starters.repaint(); }
}

void PedalPage::paintWords (Graphics& g)
{
    // left: what it is, and its starter tones
    auto l = kLeft.reduced (22.0f, 0.0f);
    text (g, "THE", { l.getX(), 40.0f, 80.0f, 14.0f }, 11.0f, true, 0.42f, dim);
    text (g, pedal->name(), { l.getX() - 1.0f, 54.0f, l.getWidth(), 36.0f }, 31.0f, true, 0.05f, Colours::white);
    text (g, pedal->job(), { l.getX(), 91.0f, l.getWidth(), 18.0f }, 13.5f, false, 0.01f, Colour (0xffaab2ba));
    g.setColour (Colour (0xff2b3037)); g.fillRect (l.getX(), 119.0f, l.getWidth(), 1.0f);
    text (g, "STARTER TONES", { l.getX(), 130.0f, l.getWidth(), 14.0f }, 10.0f, true, 0.24f, azure);
    const float by = (float) starters.getBottom() + 14.0f;
    g.setColour (Colour (0xff2b3037)); g.fillRect (l.getX(), by, l.getWidth(), 1.0f);
    const int ch = pedal->chosenStarter();
    const String blurb = ch >= 0 ? pedal->starterBlurb (ch) : String();
    para (g, blurb.isNotEmpty() ? blurb : String ("Pick one to hear where it starts, then turn a knob and make it yours."),
          { l.getX(), by + 12.0f, l.getWidth(), kLeft.getBottom() - by - 22.0f }, 13.5f, Colour (0xffaab2ba), 3);

    if (const auto t = pedal->tips(); ! t.isEmpty() && kLeft.getBottom() - by > 130.0f)
    {
        float ty = kLeft.getBottom() - 104.0f;
        text (g, "QUICK MOVES", { l.getX(), ty, l.getWidth(), 14.0f }, 10.0f, true, 0.24f, azure);
        for (auto& m : t)
        {
            ty += 24.0f;
            g.setColour (azure); g.fillEllipse (l.getX() + 1.0f, ty + 5.0f, 5.0f, 5.0f);
            text (g, m, { l.getX() + 16.0f, ty - 2.0f, l.getWidth() - 16.0f, 19.0f }, 13.0f, false, 0.0f, Colour (0xffd3d9de));
        }
    }

    // right: what you're touching
    auto r = kRight.reduced (22.0f, 0.0f);
    const Info* i = focused != nullptr ? pedal->infoFor (focused) : nullptr;
    const bool sel = focused == &selector;
    const String name = i != nullptr ? i->name : sel ? selectorLabel : String ("START HERE");
    const String value = i != nullptr && i->value ? i->value() : sel ? selector.getText() : String();
    String hint = i != nullptr ? i->hint : sel ? selectorHint : pedal->intro();
    text (g, "WHAT THIS DOES", { r.getX(), 42.0f, r.getWidth(), 14.0f }, 10.0f, true, 0.24f, azure);
    text (g, name, { r.getX(), 60.0f, r.getWidth(), 28.0f }, 22.0f, true, 0.06f, Colours::white);
    float y = 96.0f;
    if (value.isNotEmpty())
    {
        g.setColour (Colour (0xff07090b)); g.fillRoundedRectangle (r.getX(), y, r.getWidth(), 50.0f, 8.0f);
        g.setColour (Colour (0xff2a3038)); g.drawRoundedRectangle (r.getX() + 0.5f, y + 0.5f, r.getWidth() - 1.0f, 49.0f, 8.0f, 1.0f);
        text (g, value, { r.getX() + 14.0f, y, r.getWidth() - 28.0f, 50.0f }, value.length() > 14 ? 20.0f : 29.0f, true, 0.02f, Colour (0xff7fd0f3));
        y += 62.0f;
    }
    para (g, hint, { r.getX(), y, r.getWidth(), 300.0f - y }, 14.5f, Colour (0xffd3d9de), value.isNotEmpty() ? 8 : 10);

    const auto rows = pedal->readout();
    float ry = 322.0f;
    if (selectorLabel.isNotEmpty())
    {
        text (g, selectorLabel, { r.getX(), 316.0f, r.getWidth(), 14.0f }, 10.0f, true, 0.24f, azure);
        ry = 384.0f;
    }
    const float cw = r.getWidth() * 0.5f, chh = 46.0f;
    for (int n = 0; n * 2 + 1 < rows.size(); ++n)
    {
        auto cell = Rectangle<float> (r.getX() + cw * (float) (n % 2), ry + chh * (float) (n / 2), cw, chh);
        if (n % 2 == 0) { g.setColour (Colour (0xff262b31)); g.fillRect (r.getX(), cell.getY(), r.getWidth(), 1.0f); }
        text (g, rows[n * 2], cell.withTrimmedTop (7.0f).withHeight (13.0f), 9.5f, true, 0.16f, dim);
        text (g, rows[n * 2 + 1], cell.withTrimmedTop (20.0f).withHeight (22.0f), 17.0f, true, 0.01f, RigUI::text);
    }
}
}
