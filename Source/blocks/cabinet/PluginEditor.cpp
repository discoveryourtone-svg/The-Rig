#include "PluginEditor.h"
#include "ResponseModel.h"

using namespace juce;

namespace
{
    // Fixed layout (base 900 x 560), straight from the design.
    constexpr int kHeaderBottom = 68, kFooterTop = 496;
    constexpr int kLeftCol = 232, kRightCol = 652;
    const Rectangle<int> kConePanel { 256, 106, 372, 204 };

    const String kDefaultHint = "Hover over anything to see what it does.";

    String positionHint (float pos)
    {
        if (pos < 0.34f) return "Mic near the centre: brighter and more cutting. Helps a clean tone sparkle through.";
        if (pos < 0.67f) return "Mic halfway out: balanced. Not sure where to start? Start here.";
        return "Mic near the edge: warmer and rounder. Great for taming a fizzy drive pedal.";
    }

    void label (Graphics& g, const String& text, Rectangle<float> r, Colour c = Dyt::ink,
                float size = 11.0f, Justification j = Justification::centredLeft)
    {
        g.setColour (c);
        g.setFont (Dyt::label (size));
        g.drawText (text.toUpperCase(), r, j, false);
    }

    void body (Graphics& g, const String& text, Rectangle<float> r, Colour c = Dyt::inkSoft,
               float size = 12.5f, int maxLines = 2, Justification j = Justification::topLeft)
    {
        g.setColour (c);
        g.setFont (Dyt::font (size));
        g.drawFittedText (text, r.toNearestInt(), j, maxLines, 1.0f);
    }

    void setHint (Component& c, const String& hint) { c.getProperties().set ("hint", hint); }
}

//==============================================================================
//  DytButton
//==============================================================================
DytButton::DytButton (const String& buttonText, bool p) : Button (buttonText), primary (p)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void DytButton::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f).translated (0.0f, down ? 1.0f : 0.0f);
    if (primary)
    {
        g.setColour (over ? Colour (0xff46a9c8) : Dyt::signalBlue);   // deepen on hover, never lighten
        g.fillRoundedRectangle (r, 4.0f);
    }
    else
    {
        g.setColour (Dyt::white);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (over ? Dyt::ink : Dyt::hairline2);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }
    label (g, getButtonText(), r, Dyt::ink, 11.0f, Justification::centred);
}

//==============================================================================
//  CabCard
//==============================================================================
CabCard::CabCard (int i) : index (i)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    setHint (*this, CabLibrary::info (i).explain);
    setTitle (CabLibrary::info (i).name);
}

void CabCard::paint (Graphics& g)
{
    const auto& inf = CabLibrary::info (index);
    auto r = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (selected ? Dyt::signalFaint : Dyt::white);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (selected ? Dyt::signalPress : (isMouseOver() ? Dyt::grey200 : Dyt::hairline));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    // Radio dot
    auto dot = Rectangle<float> (12.0f, 12.0f).withPosition (12.0f, 11.0f);
    g.setColour (Dyt::white);
    g.fillEllipse (dot);
    g.setColour (selected ? Dyt::signalPress : Dyt::grey200);
    g.drawEllipse (dot, 1.5f);
    if (selected) g.fillEllipse (dot.reduced (3.0f));

    label (g, inf.name, { 32.0f, 7.0f, r.getWidth() - 40.0f, 18.0f }, Dyt::ink, 11.5f);
    body (g, inf.blurb, { 32.0f, 26.0f, r.getWidth() - 40.0f, 34.0f }, Dyt::inkSoft, 12.0f);
}

void CabCard::mouseUp (const MouseEvent& e)
{
    if (e.mouseWasClicked() && onPick) onPick (index);
}

//==============================================================================
//  ConeView
//==============================================================================
ConeView::ConeView (RangedAudioParameter& p)
    : attachment (p, [this] (float v) { pos = v; repaint(); })
{
    setMouseCursor (MouseCursor::LeftRightResizeCursor);
    setHint (*this, "Drag the mic across the speaker. The centre is brighter; the edge is warmer.");
    setTitle ("Mic position on the speaker");
    attachment.sendInitialUpdate();
}

void ConeView::setDisplay (float p, float d, bool r)
{
    if (p != pos || d != dist || r != ribbon) { pos = p; dist = d; ribbon = r; repaint(); }
}

void ConeView::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    auto circle = [&] (float r) { return Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c); };

    // Frame, mounting bolts, surround, cone rings, dust cap.
    g.setColour (Dyt::white);
    g.fillEllipse (circle (95.0f));
    g.setColour (Dyt::grey200);
    g.drawEllipse (circle (95.0f), 1.0f);

    g.setColour (Dyt::grey300);
    for (int i = 0; i < 4; ++i)
        g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (c.getPointOnCircumference (91.0f, MathConstants<float>::pi * (0.25f + 0.5f * (float) i))));

    g.setColour (Dyt::hairline2);
    g.drawEllipse (circle (84.0f), 8.0f);
    for (float r : { 72.0f, 58.0f, 44.0f })
        g.drawEllipse (circle (r), 1.0f);

    g.setColour (Dyt::grey50);
    g.fillEllipse (circle (26.0f));
    g.setColour (Dyt::grey200);
    g.drawEllipse (circle (26.0f), 1.0f);

    // The mic: a dashed line from the cone's centre, the capsule, and a ring
    // that grows as the mic backs off (it "hears" more of the speaker).
    const Point<float> mic (c.x + pos * 80.0f, c.y);
    Path line;
    line.startNewSubPath (c);
    line.lineTo (mic);
    Path dashed;
    const float dashes[] = { 3.0f, 3.0f };
    PathStrokeType (1.5f).createDashedStroke (dashed, line, dashes, 2);
    g.setColour (Dyt::signalPress);
    g.fillPath (dashed);
    g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (c));

    const float ringR = 15.0f + dist * 12.0f;
    g.setColour (Dyt::signalPress.withAlpha (1.0f - dist * 0.5f));
    g.drawEllipse (Rectangle<float> (ringR * 2.0f, ringR * 2.0f).withCentre (mic), 1.5f);

    g.setColour (Dyt::ink);
    g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre (mic));
    g.setColour (Dyt::white);
    g.drawEllipse (Rectangle<float> (20.0f, 20.0f).withCentre (mic), 2.0f);
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (mic));
}

float ConeView::posFromMouse (const MouseEvent& e) const
{
    return jlimit (0.0f, 1.0f, (e.position.x - getLocalBounds().toFloat().getCentreX()) / 80.0f);
}

void ConeView::mouseDown (const MouseEvent& e)
{
    dragging = true;
    attachment.beginGesture();
    attachment.setValueAsPartOfGesture (posFromMouse (e));
}

void ConeView::mouseDrag (const MouseEvent& e)
{
    if (dragging) attachment.setValueAsPartOfGesture (posFromMouse (e));
}

void ConeView::mouseUp (const MouseEvent&)
{
    if (dragging) attachment.endGesture();
    dragging = false;
}

//==============================================================================
//  MicTypeSwitch
//==============================================================================
MicTypeSwitch::MicTypeSwitch (RangedAudioParameter& p)
    : attachment (p, [this] (float v) { selected = v > 0.5f ? 1 : 0; repaint(); })
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    setHint (*this, "Dynamic mics are punchy and forward, the classic choice for guitar cabs. Ribbon mics are smoother and darker.");
    setTitle ("Mic type");
    attachment.sendInitialUpdate();
}

void MicTypeSwitch::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const char* names[] = { "Dynamic", "Ribbon" };
    for (int i = 0; i < 2; ++i)
    {
        auto seg = r.withWidth (r.getWidth() * 0.5f).translated (r.getWidth() * 0.5f * (float) i, 0.0f);
        if (i == selected)
        {
            g.setColour (Dyt::signalBlueLite);
            g.fillRect (seg);
            g.setColour (Dyt::signalPress);
            g.fillRect (seg.withTop (seg.getBottom() - 2.0f));
        }
        label (g, names[i], seg, Dyt::ink, 10.5f, Justification::centred);
    }
    g.setColour (Dyt::hairline2);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.drawVerticalLine (roundToInt (r.getCentreX()), r.getY(), r.getBottom());
}

void MicTypeSwitch::mouseUp (const MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    const int i = e.x < getWidth() / 2 ? 0 : 1;
    attachment.setValueAsCompleteGesture ((float) i);
}

//==============================================================================
//  ResponseView
//==============================================================================
void ResponseView::paint (Graphics& g)
{
    auto plot = getLocalBounds().toFloat();
    const float topDb = 10.0f, rangeDb = 40.0f;
    auto xFor = [&] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / ResponseModel::minHz) / std::log (ResponseModel::maxHz / ResponseModel::minHz); };
    auto yFor = [&] (float db) { return jlimit (plot.getY() + 1.0f, plot.getBottom() - 1.0f, plot.getY() + (topDb - db) / rangeDb * plot.getHeight()); };

    g.setColour (Dyt::grey50);
    for (float hz : { 100.0f, 1000.0f, 10000.0f })
        g.drawVerticalLine (roundToInt (xFor (hz)), plot.getY(), plot.getBottom());

    Path zero;
    zero.startNewSubPath (plot.getX(), yFor (0.0f));
    zero.lineTo (plot.getRight(), yFor (0.0f));
    Path dashed;
    const float dashes[] = { 2.0f, 3.0f };
    PathStrokeType (1.0f).createDashedStroke (dashed, zero, dashes, 2);
    g.setColour (Dyt::hairline2);
    g.fillPath (dashed);

    if (curve.empty())
    {
        body (g, "Load an IR to see its shape.", plot.reduced (8.0f), Dyt::inkSoft, 12.0f, 2, Justification::centred);
        return;
    }

    Path line;
    const int n = (int) curve.size();
    for (int i = 0; i < n; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) (n - 1);
        const float y = yFor (curve[(size_t) i]);
        if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    Path area (line);
    area.lineTo (plot.getRight(), plot.getBottom());
    area.lineTo (plot.getX(), plot.getBottom());
    area.closeSubPath();
    g.setColour (Dyt::signalBlueLite);
    g.fillPath (area);
    g.setColour (Dyt::signalPress);
    g.strokePath (line, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
//  IrPanel
//==============================================================================
IrPanel::IrPanel (CabinetProcessor& p) : proc (p)
{
    addAndMakeVisible (load);
    addAndMakeVisible (clear);
    load.onClick  = [this] { chooseFile(); };
    clear.onClick = [this] { error = {}; proc.clearUserIR(); };
    setHint (load, "Pick an impulse response (.wav) from your computer. You can also drag one onto the window.");
    setHint (clear, "Remove your IR. Until you load another, you'll hear your signal with no cab at all.");
}

void IrPanel::chooseFile()
{
    chooser = std::make_unique<FileChooser> ("Choose an impulse response", File(), "*.wav;*.wave");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f == File()) return;
                              setError (proc.loadUserIR (f));
                          });
}

void IrPanel::resized()
{
    load.setBounds (16, 148, 128, 40);
    clear.setBounds (152, 148, 88, 40);
}

void IrPanel::refresh()
{
    clear.setVisible (proc.getUserIR() != nullptr);
    load.setButtonText (proc.getUserIR() != nullptr ? "Load another..." : "Load IR...");
    repaint();
}

void IrPanel::paint (Graphics& g)
{
    // The drop zone
    auto zone = Rectangle<float> (0.0f, 0.0f, (float) getWidth(), 222.0f).reduced (0.5f);
    g.setColour (dragHover ? Dyt::signalFaint : Dyt::signalBlueLite);
    g.fillRoundedRectangle (zone, 6.0f);
    Path border;
    border.addRoundedRectangle (zone, 6.0f);
    Path dashed;
    const float dashes[] = { 4.0f, 3.0f };
    PathStrokeType (dragHover ? 2.0f : 1.0f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (Dyt::signalPress);
    g.fillPath (dashed);

    const auto ir = proc.getUserIR();
    const float w = zone.getWidth() - 32.0f;
    if (ir != nullptr)
    {
        label (g, "Loaded", { 16.0f, 14.0f, 100.0f, 14.0f }, Dyt::signalDeep, 10.0f);
        const double ms = ir->buffer.getNumSamples() * 1000.0 / ir->sampleRate;
        const auto khz = std::fmod (ir->sampleRate, 1000.0) == 0.0 ? String ((int) (ir->sampleRate / 1000.0)) : String (ir->sampleRate / 1000.0, 1);
        body (g, khz + String::fromUTF8 (" kHz · ") + String (roundToInt (ms)) + String::fromUTF8 (" ms · ")
                     + (ir->buffer.getNumChannels() > 1 ? "Stereo" : "Mono"),
              { 16.0f, 12.0f, w, 18.0f }, Dyt::inkSoft, 12.0f, 1, Justification::topRight);
        g.setColour (Dyt::ink);
        g.setFont (Dyt::font (16.0f, true));
        g.drawText (proc.getUserIRName(), Rectangle<float> (16.0f, 34.0f, w, 22.0f), Justification::centredLeft, true);

        // The IR's first 200 ms
        auto wave = Rectangle<float> (16.0f, 66.0f, w, 64.0f);
        g.setColour (Dyt::grey200);
        g.drawHorizontalLine (roundToInt (wave.getCentreY()), wave.getX(), wave.getRight());
        const int len = jmin (ir->buffer.getNumSamples(), (int) (ir->sampleRate * 0.2));
        const float peak = jmax (1.0e-6f, ir->buffer.getMagnitude (0, 0, len));
        Path p;
        const int cols = (int) wave.getWidth();
        for (int x = 0; x < cols; ++x)
        {
            const int s0 = x * len / cols, s1 = jmax (s0 + 1, (x + 1) * len / cols);
            float lo = 0.0f, hi = 0.0f;
            for (int s = s0; s < s1; ++s) { const float v = ir->buffer.getSample (0, s); lo = jmin (lo, v); hi = jmax (hi, v); }
            const float px = wave.getX() + (float) x;
            p.addLineSegment ({ px, wave.getCentreY() - hi / peak * wave.getHeight() * 0.48f,
                                px, wave.getCentreY() - lo / peak * wave.getHeight() * 0.48f + 0.5f }, 1.0f);
        }
        g.setColour (Dyt::signalPress);
        g.fillPath (p);
    }
    else
    {
        label (g, "No IR loaded yet", { 16.0f, 14.0f, w, 14.0f }, Dyt::signalDeep, 10.0f);
        g.setColour (Dyt::ink);
        g.setFont (Dyt::font (16.0f, true));
        g.drawText ("Drop a .wav here", Rectangle<float> (16.0f, 34.0f, w, 22.0f), Justification::centredLeft, true);
        body (g, "Until you load one, you're hearing your signal with no cab at all.",
              { 16.0f, 64.0f, w, 40.0f }, Dyt::inkSoft, 13.0f, 2);
    }

    if (error.isNotEmpty())
        body (g, error, { 16.0f, 196.0f, w, 18.0f }, Dyt::ink, 12.0f, 1);
    else
        body (g, "Or drag a .wav file anywhere onto this window.", { 16.0f, 196.0f, w, 18.0f }, Dyt::inkSoft, 12.0f, 1);

    // What's an IR?
    auto box = Rectangle<float> (0.0f, 236.0f, (float) getWidth(), 98.0f).reduced (0.5f);
    g.setColour (Dyt::hairline);
    g.drawRoundedRectangle (box, 6.0f, 1.0f);
    label (g, "What's an IR?", { 14.0f, 248.0f, w, 14.0f }, Dyt::ink, 10.0f);
    body (g, "A recording of how one cab, one mic and one room react to sound. Load it here and your guitar "
             "sounds like it's going through that exact setup. The mic is already baked in, so the mic controls step aside.",
          { 14.0f, 266.0f, box.getWidth() - 28.0f, 62.0f }, Dyt::inkSoft, 12.5f, 4);
}

//==============================================================================
//  CabinetFace
//==============================================================================
CabinetFace::CabinetFace (CabinetProcessor& p)
    : proc (p),
      cabAttachment (*p.apvts.getParameter (ParamID::cab), [this] (float v)
                     {
                         for (auto* c : cards) c->setSelected (c->index == roundToInt (v));
                     }),
      cone (*p.apvts.getParameter (ParamID::micPos)),
      micType (*p.apvts.getParameter (ParamID::micType)),
      irPanel (p),
      micPosAtt  (p.apvts, ParamID::micPos,  micPos),
      micDistAtt (p.apvts, ParamID::micDist, micDist),
      lowCutAtt  (p.apvts, ParamID::lowCut,  lowCut),
      highCutAtt (p.apvts, ParamID::highCut, highCut),
      roomAtt    (p.apvts, ParamID::room,    room),
      outputAtt  (p.apvts, ParamID::output,  output),
      bypassAttachment (*p.apvts.getParameter (ParamID::bypass), [this] (float) { bypassButton.repaint(); repaint(); })
{
    setLookAndFeel (&lnf);

    for (int i : { (int) CabLibrary::twoTwelve, (int) CabLibrary::fourTwelve, (int) CabLibrary::ownIR })
    {
        auto* c = cards.add (new CabCard (i));
        c->onPick = [this] (int index) { cabAttachment.setValueAsCompleteGesture ((float) index); };
        addAndMakeVisible (c);
    }
    cabAttachment.sendInitialUpdate();

    addAndMakeVisible (cone);
    for (auto* s : { &micPos, &micDist })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s->setPopupDisplayEnabled (false, false, nullptr);
        addAndMakeVisible (*s);
    }
    micPos.setTitle ("Mic position");
    micDist.setTitle ("Mic distance");
    setHint (micPos, "Slide the mic from the centre of the speaker (brighter) to the edge (warmer).");
    setHint (micDist, "Close sounds tight and bassy. Moving back thins the low end and adds a little of the room, like standing further from the amp.");
    addAndMakeVisible (micType);

    addChildComponent (irPanel);
    addAndMakeVisible (response);
    setHint (response, "This line shows which frequencies the cab lets through. High on the left is more bass; high on the right is more fizz and bite.");

    const std::pair<Slider*, const char*> knobs[] =
    {
        { &lowCut,  "Low cut: removes rumble below this point. Raise it if your tone sounds muddy or boomy." },
        { &highCut, "High cut: removes fizz above this point. Lower it if your drive sounds harsh or buzzy." },
        { &room,    "Room: adds the sound of the room around the cab. A little stops it sounding dry; a lot sounds like a big space." },
        { &output,  "Output: overall volume. Use it to match the level you hear with the cab switched off." },
    };
    for (auto& [s, hint] : knobs)
    {
        s->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        s->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        s->setPopupDisplayEnabled (false, false, nullptr);
        s->setMouseCursor (MouseCursor::UpDownResizeCursor);
        setHint (*s, hint);
        addAndMakeVisible (*s);
    }
    lowCut.setTitle ("Low cut"); highCut.setTitle ("High cut"); room.setTitle ("Room"); output.setTitle ("Output");
    lowCut.setDoubleClickReturnValue (true, 80.0);
    highCut.setDoubleClickReturnValue (true, 8000.0);
    room.setDoubleClickReturnValue (true, 0.15);
    output.setDoubleClickReturnValue (true, 0.0);

    // Header buttons
    learnButton.setTitle ("Learn mode");
    learnButton.setClickingTogglesState (false);
    learnButton.onClick = [this] { proc.setLearnMode (! proc.getLearnMode()); repaint(); };
    learnButton.draw = [this] (Graphics& g, Rectangle<float> r, bool over, bool)
    {
        const bool on = proc.getLearnMode();
        r = r.reduced (0.5f);
        g.setColour (Dyt::white);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (over ? Dyt::ink : Dyt::hairline2);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (on ? Dyt::signalPress : Dyt::hairline2);
        g.fillRoundedRectangle (Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getX() + 18.0f, r.getCentreY() }), 2.0f);
        label (g, "Learn mode", r.withTrimmedLeft (30.0f), Dyt::ink, 11.0f);
    };
    setHint (learnButton, "Turns these plain-English tips on and off.");
    addAndMakeVisible (learnButton);

    bypassButton.setTitle ("Cab on or bypassed");
    bypassButton.onClick = [this] { bypassAttachment.setValueAsCompleteGesture (proc.isEngaged() ? 1.0f : 0.0f); };
    bypassButton.draw = [this] (Graphics& g, Rectangle<float> r, bool over, bool down)
    {
        const bool on = proc.isEngaged();
        r = r.reduced (0.5f).translated (0.0f, down ? 1.0f : 0.0f);
        g.setColour (on ? (over ? Colour (0xff46a9c8) : Dyt::signalBlue) : Dyt::white);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? Colours::transparentBlack : Dyt::ink);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        // Power symbol
        const Point<float> c (r.getX() + 22.0f, r.getCentreY());
        Path power;
        power.addCentredArc (c.x, c.y, 5.5f, 5.5f, 0.0f, 0.7f, MathConstants<float>::twoPi - 0.7f, true);
        power.startNewSubPath (c.x, c.y - 7.5f);
        power.lineTo (c.x, c.y - 1.5f);
        g.setColour (Dyt::ink);
        g.strokePath (power, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        label (g, on ? "Cab on" : "Bypassed", r.withTrimmedLeft (36.0f), Dyt::ink, 11.0f);
    };
    setHint (bypassButton, "Switch the cab off to hear the difference. Pedals straight into an interface sound thin and fizzy; the cab is what fixes that.");
    addAndMakeVisible (bypassButton);
    bypassAttachment.sendInitialUpdate();

    addMouseListener (this, true);   // for the learn-mode hints
    proc.addChangeListener (this);
    irPanel.refresh();
    timerCallback();
    startTimerHz (30);
}

CabinetFace::~CabinetFace()
{
    proc.removeChangeListener (this);
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void CabinetFace::resized()
{
    learnButton.setBounds (baseWidth - 24 - 120 - 10 - 136, 16, 136, 40);
    bypassButton.setBounds (baseWidth - 24 - 120, 16, 120, 40);

    { int slot = 0; for (auto* c : cards) c->setBounds (24, 106 + slot++ * 74, 192, 68); }

    cone.setBounds (kConePanel.withSizeKeepingCentre (260, 196));
    micPos.setBounds (256 - 9, 336, 372 + 18, 22);
    micType.setBounds (256, 406, 178, 36);
    micDist.setBounds (450 - 9, 406, 178 + 18, 24);
    irPanel.setBounds (256, 106, 372, 334);

    response.setBounds (682, 130, 184, 96);
    const int kx[] = { 672, 774 }, ky[] = { 268, 372 };
    Slider* knobs[] = { &lowCut, &highCut, &room, &output };
    for (int i = 0; i < 4; ++i)
        knobs[i]->setBounds (kx[i % 2] + 23, ky[i / 2], 56, 56);
}

//==============================================================================
void CabinetFace::paint (Graphics& g)
{
    const float W = (float) baseWidth;
    g.fillAll (Dyt::white);

    // Brand bar + header
    g.setColour (Dyt::signalBlue);
    g.fillRect (0.0f, 0.0f, W, 4.0f);
    label (g, String::fromUTF8 ("Discover Your Tone · Cab Module"), { 24.0f, 14.0f, 300.0f, 14.0f }, Dyt::inkSoft, 10.0f);
    g.setFont (Dyt::font (27.0f, true, -0.01f));
    g.setColour (Dyt::ink);
    g.drawText ("THE", Rectangle<float> (24.0f, 30.0f, 60.0f, 30.0f), Justification::centredLeft, false);
    const float theW = GlyphArrangement::getStringWidth (Dyt::font (27.0f, true, -0.01f), "THE ");
    g.setColour (Dyt::signalBlue);
    g.drawText ("CABINET.", Rectangle<float> (24.0f + theW, 30.0f, 200.0f, 30.0f), Justification::centredLeft, false);

    // FREE tag
    auto tag = Rectangle<float> (learnButton.getX() - 10.0f - 52.0f, 25.0f, 52.0f, 22.0f);
    g.setColour (Dyt::hairline2);
    g.drawRoundedRectangle (tag.reduced (0.5f), 2.0f, 1.0f);
    label (g, "Free", tag, Dyt::ink, 10.0f, Justification::centred);

    g.setColour (Dyt::hairline);
    g.drawHorizontalLine (kHeaderBottom, 0.0f, W);
    g.drawVerticalLine (kLeftCol, (float) kHeaderBottom, (float) kFooterTop);
    g.drawVerticalLine (kRightCol, (float) kHeaderBottom, (float) kFooterTop);

    const bool own = proc.currentSettings().cab == CabLibrary::ownIR;

    // Column headings
    label (g, String::fromUTF8 ("1 · Choose a cab"), { 24.0f, 80.0f, 190.0f, 18.0f });
    label (g, own ? String::fromUTF8 ("2 · Your impulse response") : String::fromUTF8 ("2 · Place the mic"), { 256.0f, 80.0f, 372.0f, 18.0f });
    label (g, String::fromUTF8 ("3 · Finish it"), { 672.0f, 80.0f, 200.0f, 18.0f });

    if (! own)
    {
        g.setColour (Dyt::signalBlueLite);
        g.fillRoundedRectangle (kConePanel.toFloat(), 6.0f);
        const auto s = proc.currentSettings();
        label (g, String (s.ribbon ? "Ribbon" : "Dynamic") + String::fromUTF8 (" · ") + (s.micDist < 0.5f ? "Close" : "Back"),
               { 268.0f, 114.0f, 200.0f, 14.0f }, Dyt::inkSoft, 10.0f);

        label (g, "Mic position", { 256.0f, 320.0f, 200.0f, 14.0f }, Dyt::ink, 10.0f);
        body (g, String::fromUTF8 ("Centre · brighter"), { 256.0f, 360.0f, 180.0f, 16.0f }, Dyt::inkSoft, 12.0f, 1);
        body (g, String::fromUTF8 ("Edge · warmer"), { 448.0f, 360.0f, 180.0f, 16.0f }, Dyt::inkSoft, 12.0f, 1, Justification::topRight);

        label (g, "Mic type", { 256.0f, 388.0f, 178.0f, 14.0f }, Dyt::ink, 10.0f);
        label (g, "Distance", { 450.0f, 388.0f, 178.0f, 14.0f }, Dyt::ink, 10.0f);
        body (g, "Close", { 450.0f, 432.0f, 80.0f, 16.0f }, Dyt::inkSoft, 12.0f, 1);
        body (g, "Back", { 548.0f, 432.0f, 80.0f, 16.0f }, Dyt::inkSoft, 12.0f, 1, Justification::topRight);
    }

    // Response figure
    auto fig = Rectangle<float> (672.0f, 106.0f, 204.0f, 144.0f).reduced (0.5f);
    g.setColour (Dyt::hairline);
    g.drawRoundedRectangle (fig, 6.0f, 1.0f);
    label (g, "What you're hearing", { 682.0f, 112.0f, 184.0f, 14.0f }, Dyt::inkSoft, 10.0f);
    {
        auto xFor = [] (float hz) { return 682.0f + 184.0f * std::log (hz / ResponseModel::minHz) / std::log (ResponseModel::maxHz / ResponseModel::minHz); };
        g.setColour (Dyt::inkSoft);
        g.setFont (Dyt::font (10.5f));
        g.drawText ("100", Rectangle<float> (40.0f, 14.0f).withCentre ({ xFor (100.0f), 236.0f }), Justification::centred, false);
        g.drawText ("1k",  Rectangle<float> (40.0f, 14.0f).withCentre ({ xFor (1000.0f), 236.0f }), Justification::centred, false);
        g.drawText ("10k Hz", Rectangle<float> (56.0f, 14.0f).withRightX (866.0f).withY (229.0f), Justification::centredRight, false);
    }

    paintKnobText (g, lowCut,  "Low cut");
    paintKnobText (g, highCut, "High cut");
    paintKnobText (g, room,    "Room");
    paintKnobText (g, output,  "Output");

    // Footer: the hint, and where the cab goes in your chain.
    auto footer = Rectangle<float> (0.0f, (float) kFooterTop, W, (float) (baseHeight - kFooterTop));
    g.setColour (Dyt::signalBlueLite);
    g.fillRect (footer);

    if (proc.getLearnMode())
    {
        label (g, "What's happening", { 24.0f, 507.0f, 300.0f, 14.0f }, Dyt::signalDeep, 10.0f);
        body (g, currentHint(), { 24.0f, 522.0f, 540.0f, 34.0f }, Dyt::ink, 13.5f, 2);
    }
    else
    {
        label (g, "Discover Your Tone", { 24.0f, 520.0f, 300.0f, 14.0f }, Dyt::inkSoft, 10.0f);
    }

    label (g, "Where it goes", { 600.0f, 507.0f, 276.0f, 14.0f }, Dyt::inkSoft, 10.0f, Justification::centredRight);
    const char* chips[] = { "Your pedals", "The Cabinet", "Interface" };
    float x = 876.0f;
    std::vector<Rectangle<float>> rects;
    for (int i = 2; i >= 0; --i)
    {
        const float w = GlyphArrangement::getStringWidth (Dyt::label (10.0f), String (chips[i]).toUpperCase()) + 16.0f;
        rects.insert (rects.begin(), Rectangle<float> (x - w, 526.0f, w, 22.0f));
        x -= w + 22.0f;
    }
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (i == 1 ? Dyt::signalBlue : Dyt::white);
        g.fillRoundedRectangle (rects[(size_t) i], 2.0f);
        g.setColour (i == 1 ? Dyt::signalBlue : Dyt::grey200);
        g.drawRoundedRectangle (rects[(size_t) i].reduced (0.5f), 2.0f, 1.0f);
        label (g, chips[i], rects[(size_t) i], Dyt::ink, 10.0f, Justification::centred);
        if (i < 2)
        {
            g.setColour (Dyt::ink);
            g.setFont (Dyt::font (13.0f));
            g.drawText (String (CharPointer_UTF8 ("\xe2\x86\x92")),
                        Rectangle<float> (rects[(size_t) i].getRight(), 526.0f, 22.0f, 22.0f), Justification::centred, false);
        }
    }
}

void CabinetFace::paintOverChildren (Graphics& g)
{
    // Bypassed: the body fades back, so it's obvious the cab is off.
    if (! proc.isEngaged())
    {
        g.setColour (Dyt::white.withAlpha (0.6f));
        g.fillRect (Rectangle<int> (0, kHeaderBottom + 1, baseWidth, kFooterTop - kHeaderBottom - 1));
    }
}

void CabinetFace::paintKnobText (Graphics& g, Slider& s, const String& name)
{
    auto b = s.getBounds().toFloat();
    label (g, name, { b.getCentreX() - 50.0f, b.getBottom() + 2.0f, 100.0f, 14.0f }, Dyt::ink, 10.0f, Justification::centred);
    String value;
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (proc.apvts.getParameter (
            &s == &lowCut ? ParamID::lowCut : &s == &highCut ? ParamID::highCut : &s == &room ? ParamID::room : ParamID::output)))
        value = prm->getCurrentValueAsText();
    body (g, value, { b.getCentreX() - 50.0f, b.getBottom() + 17.0f, 100.0f, 16.0f }, Dyt::inkSoft, 12.0f, 1, Justification::centredTop);
}

//==============================================================================
String CabinetFace::hintFor (Component* c) const
{
    for (; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("hint"))
            return c->getProperties()["hint"].toString();
    return {};
}

String CabinetFace::currentHint() const
{
    if (auto h = hintFor (hovered); h.isNotEmpty())
        return h;
    if (! proc.isEngaged())
        return "The cab is off, so you're hearing your pedals with no speaker. Switch it back on to hear the difference.";
    const auto s = proc.currentSettings();
    if (s.cab == CabLibrary::ownIR)
        return proc.getUserIR() != nullptr
                 ? "Your IR already has a mic baked in, so the mic controls step aside. Low cut and high cut still help it sit right."
                 : "Load an impulse response to hear it. Until then, there's no cab on your signal.";
    return positionHint (s.micPos);
}

void CabinetFace::mouseEnter (const MouseEvent& e)
{
    hovered = e.eventComponent;
    if (proc.getLearnMode()) repaint (0, kFooterTop, baseWidth, baseHeight - kFooterTop);
}

void CabinetFace::mouseExit (const MouseEvent& e)
{
    if (hovered == e.eventComponent) hovered = nullptr;
    if (proc.getLearnMode()) repaint (0, kFooterTop, baseWidth, baseHeight - kFooterTop);
}

//==============================================================================
bool CabinetFace::isInterestedInFileDrag (const StringArray& files)
{
    return files.size() == 1 && File (files[0]).hasFileExtension ("wav;wave");
}

void CabinetFace::fileDragEnter (const StringArray&, int, int)
{
    irPanel.setDragHover (true);
    if (proc.currentSettings().cab != CabLibrary::ownIR)
        cabAttachment.setValueAsCompleteGesture ((float) CabLibrary::ownIR);
}

void CabinetFace::fileDragExit (const StringArray&) { irPanel.setDragHover (false); }

void CabinetFace::filesDropped (const StringArray& files, int, int)
{
    irPanel.setDragHover (false);
    irPanel.setError (proc.loadUserIR (File (files[0])));
}

void CabinetFace::changeListenerCallback (ChangeBroadcaster*)
{
    irPanel.refresh();
    shownIR.reset();
    firstRefresh = true;   // the curve needs redrawing
    timerCallback();
}

void CabinetFace::timerCallback()
{
    const auto s = proc.currentSettings();
    const bool own = s.cab == CabLibrary::ownIR;
    const bool engaged = proc.isEngaged();
    const bool learn = proc.getLearnMode();

    cone.setDisplay (s.micPos, s.micDist, s.ribbon);

    if (own != shownOwn || firstRefresh)
    {
        for (Component* c : { (Component*) &cone, (Component*) &micPos, (Component*) &micDist, (Component*) &micType })
            c->setVisible (! own);
        irPanel.setVisible (own);
        irPanel.refresh();
    }

    const bool shapeChanged = firstRefresh || own != shownOwn || s.cab != shown.cab || s.micPos != shown.micPos
                              || s.micDist != shown.micDist || s.ribbon != shown.ribbon
                              || s.lowCutHz != shown.lowCutHz || s.highCutHz != shown.highCutHz
                              || proc.getUserIR() != shownIR;
    if (shapeChanged)
        response.setCurve (ResponseModel::compute (s, proc.getUserIR().get(), 96));

    const bool anyChange = shapeChanged || s.room != shown.room || s.outputDb != shown.outputDb
                           || engaged != shownEngaged || learn != shownLearn;
    if (anyChange)
    {
        repaint();
        learnButton.repaint();
    }

    shown = s; shownOwn = own; shownEngaged = engaged; shownLearn = learn;
    shownIR = proc.getUserIR();
    firstRefresh = false;
}

//==============================================================================
//  CabinetEditor
//==============================================================================
CabinetEditor::CabinetEditor (CabinetProcessor& p)
    : AudioProcessorEditor (p), face (p)
{
    addAndMakeVisible (face);
    face.setSize (CabinetFace::baseWidth, CabinetFace::baseHeight);
    setResizable (true, true);
    setResizeLimits (720, 448, 1440, 896);
    getConstrainer()->setFixedAspectRatio ((double) CabinetFace::baseWidth / CabinetFace::baseHeight);
    setSize (CabinetFace::baseWidth, CabinetFace::baseHeight);
}

void CabinetEditor::resized()
{
    face.setTransform (AffineTransform::scale ((float) getWidth() / (float) CabinetFace::baseWidth));
}
