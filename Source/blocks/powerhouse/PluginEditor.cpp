#include "PluginEditor.h"
#include "Layout.h"
// BinaryData: included by the Rig wrapper

using namespace juce;

namespace
{
    const Colour accent (0xff5bb8d4);

    Image load (const void* data, int size) { return ImageCache::getFromMemory (data, size); }

    // Images are baked at 2x; draw them into panel-pixel rectangles.
    void drawAt (Graphics& g, const Image& img, Rectangle<float> r, float alpha = 1.0f)
    {
        if (! img.isValid() || alpha <= 0.0f) return;
        g.setOpacity (alpha);
        g.drawImage (img, r, RectanglePlacement::stretchToFit);
        g.setOpacity (1.0f);
    }

    // Draw an image rotated about the centre of its rectangle.
    void drawRotated (Graphics& g, const Image& img, Rectangle<float> r, float degrees, Point<float> pivot)
    {
        if (! img.isValid()) return;
        const auto t = AffineTransform::scale (r.getWidth() / (float) img.getWidth(),
                                               r.getHeight() / (float) img.getHeight())
                           .translated (r.getX(), r.getY())
                           .rotated (degreesToRadians (degrees), pivot.x, pivot.y);
        g.drawImageTransformed (img, t);
    }

    constexpr float arcStart = MathConstants<float>::pi * 7.0f / 6.0f;   // 210°: the "1" at lower left
    constexpr float arcSpan  = MathConstants<float>::pi * 5.0f / 3.0f;   // 300°: round to "11"
}

PowerhouseFace::PowerhouseFace (PowerhouseProcessor& p) : proc (p)
{
    setSize ((int) Layout::width, (int) Layout::height);
    setOpaque (true);

    using namespace PowerhouseAssets;
    bgOff = load (bg_off_jpg, bg_off_jpgSize);
    bgOn  = load (bg_on_jpg,  bg_on_jpgSize);
    meterTop = load (meter_top_png, meter_top_pngSize);
    needle   = load (needle_png, needle_pngSize);
    dialPtr  = load (dial_ptr_png, dial_ptr_pngSize);
    knobPtr  = load (knob_ptr_png, knob_ptr_pngSize);
    cabUp    = load (cab_up_png, cab_up_pngSize);
    cabDown  = load (cab_down_png, cab_down_pngSize);
    powerUp  = load (power_up_png, power_up_pngSize);
    powerDown = load (power_down_png, power_down_pngSize);

    const void* digits[11] = { vol_01_png, vol_02_png, vol_03_png, vol_04_png, vol_05_png, vol_06_png,
                               vol_07_png, vol_08_png, vol_09_png, vol_10_png, vol_11_png };
    const int digitSizes[11] = { vol_01_pngSize, vol_02_pngSize, vol_03_pngSize, vol_04_pngSize, vol_05_pngSize,
                                 vol_06_pngSize, vol_07_pngSize, vol_08_pngSize, vol_09_pngSize, vol_10_pngSize,
                                 vol_11_pngSize };
    for (int i = 0; i < 11; ++i)
        volDigits[i] = load (digits[i], digitSizes[i]);

    voiceClean      = load (voice_clean_png, voice_clean_pngSize);
    voiceBreaking   = load (voice_breaking_png, voice_breaking_pngSize);
    voiceDriven     = load (voice_driven_png, voice_driven_pngSize);
    voiceEverything = load (voice_everything_png, voice_everything_pngSize);
    voiceStandby    = load (voice_standby_png, voice_standby_pngSize);

    // Volume: drag the big dial (one full sweep of the numbers), or click a number.
    const float dialHit = 140.0f;
    volume.setBounds (Rectangle<float> (dialHit, dialHit).withCentre (Layout::dialCentre).toNearestInt());
    volume.setRotaryParameters (arcStart, arcStart + arcSpan, true);
    volume.setMouseDragSensitivity (220);
    volume.setTitle ("Volume");
    volume.setDoubleClickReturnValue (true, 7.0);
    addAndMakeVisible (volume);
    volumeAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamID::volume, volume);

    HiddenSlider* tone[3] = { &bass, &middle, &treble };
    const char* toneIds[3] = { ParamID::bass, ParamID::middle, ParamID::treble };
    const char* toneNames[3] = { "Bass", "Middle", "Treble" };
    for (int i = 0; i < 3; ++i)
    {
        auto& s = *tone[i];
        s.setBounds (Layout::toneKnobs[i].toNearestInt());
        s.setRotaryParameters (degreesToRadians (-135.0f) + MathConstants<float>::twoPi,
                               degreesToRadians (135.0f) + MathConstants<float>::twoPi, true);
        s.setMouseDragSensitivity (180);
        s.setTitle (toneNames[i]);
        s.setDoubleClickReturnValue (true, 5.0);
        addAndMakeVisible (s);
    }
    bassAtt   = std::make_unique<SliderAttachment> (proc.apvts, ParamID::bass, bass);
    middleAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamID::middle, middle);
    trebleAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamID::treble, treble);
    ignoreUnused (toneIds);

    cabinet.setBounds (Layout::cabinetHit.toNearestInt());
    power.setBounds (Layout::powerHit.toNearestInt());
    cabinet.setTitle ("Cabinet");
    power.setTitle ("Power");
    addAndMakeVisible (cabinet);
    addAndMakeVisible (power);
    cabinetAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamID::cabinet, cabinet);
    powerAtt   = std::make_unique<ButtonAttachment> (proc.apvts, ParamID::power, power);

    for (int i = 0; i < 11; ++i)
    {
        auto& b = steps[i];
        b.setBounds (Layout::steps[i].toNearestInt());
        b.setTitle ("Set volume to " + String (i + 1));
        b.setMouseCursor (MouseCursor::PointingHandCursor);
        b.onClick = [this, i] { setVolumeStep (i + 1); };
        addAndMakeVisible (b);
    }
    for (auto* c : std::initializer_list<Component*> { &volume, &bass, &middle, &treble, &cabinet, &power })
        c->setMouseCursor (MouseCursor::PointingHandCursor);

    glow = proc.isPoweredOn() ? 1.0f : 0.0f;
    startTimerHz (30);
}

PowerhouseFace::~PowerhouseFace() { stopTimer(); }

void PowerhouseFace::setVolumeStep (int n)
{
    if (auto* param = proc.apvts.getParameter (ParamID::volume))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) n));
        param->endChangeGesture();
    }
}

void PowerhouseFace::timerCallback()
{
    const bool on   = proc.isPoweredOn();
    const float vol = proc.getVolume();
    const float b   = (float) bass.getValue(), m = (float) middle.getValue(), t = (float) treble.getValue();
    const bool cab  = cabinet.getToggleState();

    // VU-style needle: output level, about 300 ms to settle.
    const float db = jlimit (-42.0f, 0.0f, proc.getOutputRmsDb());
    const float target = jmap (db, -42.0f, 0.0f, -50.0f, 50.0f);
    const float newNeedle = needleDeg + (target - needleDeg) * 0.32f;

    // Window glow fades in and out with power, and brightens with volume.
    const float glowTarget = on ? 0.55f + 0.45f * (vol - 1.0f) / 10.0f : 0.0f;
    const float newGlow = glow + (glowTarget - glow) * 0.25f;

    auto moved = [] (float x, float y) { return std::abs (x - y) > 0.001f; };
    const bool controlsChanged = moved (vol, shownVolume) || moved (b, shownBass) || moved (m, shownMid)
                                 || moved (t, shownTreble) || cab != shownCab || on != shownPower;
    const bool glowChanged = std::abs (newGlow - glow) > 0.002f;

    if (controlsChanged || glowChanged)
    {
        shownVolume = vol; shownBass = b; shownMid = m; shownTreble = t; shownCab = cab; shownPower = on;
        needleDeg = newNeedle;
        glow = std::abs (newGlow - glowTarget) < 0.002f ? glowTarget : newGlow;
        repaint();
    }
    else if (std::abs (newNeedle - needleDeg) > 0.05f)
    {
        needleDeg = newNeedle;
        repaint (Layout::meterFace.expanded (4.0f).getSmallestIntegerContainer());
    }
}

void PowerhouseFace::paint (Graphics& g)
{
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    const auto full = getLocalBounds().toFloat();
    const bool on = shownPower;
    const float vol = jlimit (1.0f, 11.0f, shownVolume < 0 ? proc.getVolume() : shownVolume);

    // 1. The amp, unlit, with the lit version faded over it.
    drawAt (g, bgOff, full);
    drawAt (g, bgOn, full, glow);

    // 2. Output meter: needle under the glass.
    {
        Graphics::ScopedSaveState s (g);
        Path bezel;
        bezel.addEllipse (Layout::meterFace.reduced (4.0f));   // the needle stays inside the bezel
        g.reduceClipRegion (bezel);
        drawRotated (g, needle, Layout::needleImage, needleDeg, Layout::needlePivot);
    }
    drawAt (g, meterTop, Layout::meterFace);

    // 3. Readout.
    const int step = jlimit (1, 11, roundToInt (vol));
    drawAt (g, volDigits[step - 1], Layout::volumeText);
    const Image* voice = &voiceClean;
    if (step >= 4)  voice = &voiceBreaking;
    if (step >= 8)  voice = &voiceDriven;
    if (step >= 11) voice = &voiceEverything;
    if (! on)       voice = &voiceStandby;
    drawAt (g, *voice, Layout::voiceText);

    // 4. Volume LED arc, from "1" round to the current setting.
    const float span = arcSpan * (vol - 1.0f) / 10.0f;
    if (span > 0.001f)
    {
        Path arc;
        const auto c = Layout::dialCentre;
        arc.addCentredArc (c.x, c.y, Layout::arcRadius, Layout::arcRadius, 0.0f, arcStart, arcStart + span, true);
        const float lit = on ? 1.0f : 0.35f;
        const PathStrokeType::EndCapStyle cap = PathStrokeType::rounded;
        g.setColour (accent.withAlpha (0.10f * lit));
        g.strokePath (arc, PathStrokeType (Layout::arcWidth * 5.0f, PathStrokeType::curved, cap));
        g.setColour (accent.withAlpha (0.22f * lit));
        g.strokePath (arc, PathStrokeType (Layout::arcWidth * 2.4f, PathStrokeType::curved, cap));
        g.setColour (accent.withAlpha (on ? 1.0f : 0.55f));
        g.strokePath (arc, PathStrokeType (Layout::arcWidth, PathStrokeType::curved, cap));
        g.setColour (Colours::white.withAlpha (0.55f * lit));
        g.strokePath (arc, PathStrokeType (Layout::arcWidth * 0.3f, PathStrokeType::curved, cap));
    }

    // 5. Dial pointer (−150° at 1, +150° at 11).
    drawRotated (g, dialPtr, Layout::dialPointer, -150.0f + 30.0f * (vol - 1.0f), Layout::dialCentre);

    // 6. Tone knob pointers (−135° at 0, +135° at 10).
    const float tones[3] = { shownBass, shownMid, shownTreble };
    for (int i = 0; i < 3; ++i)
    {
        const auto r = Layout::toneKnobs[i];
        drawRotated (g, knobPtr, r, -135.0f + 27.0f * jlimit (0.0f, 10.0f, tones[i]), r.getCentre());
    }

    // 7. Toggle levers.
    drawAt (g, shownCab ? cabUp : cabDown, Layout::cabinetImage);
    drawAt (g, on ? powerUp : powerDown, Layout::powerImage);

    // Keyboard focus ring for whichever control has focus.
    for (auto* c : getChildren())
        if (c->hasKeyboardFocus (false))
        {
            g.setColour (Colour (0xff0d0d0d));
            g.drawEllipse (c->getBounds().toFloat().expanded (3.0f), 2.0f);
        }
}

//==============================================================================
PowerhouseEditor::PowerhouseEditor (PowerhouseProcessor& p)
    : AudioProcessorEditor (p), face (p)
{
    addAndMakeVisible (face);
    setResizable (true, true);
    setResizeLimits ((int) (Layout::width * 0.5f), (int) (Layout::height * 0.5f),
                     (int) (Layout::width * 1.6f), (int) (Layout::height * 1.6f));
    getConstrainer()->setFixedAspectRatio (Layout::width / Layout::height);
    setSize ((int) (Layout::width * 0.85f), (int) (Layout::height * 0.85f));
}

void PowerhouseEditor::resized()
{
    face.setBounds (0, 0, (int) Layout::width, (int) Layout::height);
    face.setTransform (AffineTransform::scale ((float) getWidth() / Layout::width));
}
