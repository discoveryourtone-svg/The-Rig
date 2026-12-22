#include "DytLookAndFeel.h"
// BinaryData: included by the Rig wrapper

namespace
{
    juce::Typeface::Ptr regularFace()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor (CabinetAssets::Jost400_ttf, CabinetAssets::Jost400_ttfSize);
        return tf;
    }
    juce::Typeface::Ptr semiBoldFace()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor (CabinetAssets::Jost600_ttf, CabinetAssets::Jost600_ttfSize);
        return tf;
    }
}

juce::Font Dyt::font (float height, bool semiBold, float kerning)
{
    return juce::Font (juce::FontOptions (semiBold ? semiBoldFace() : regularFace())
                           .withHeight (height)
                           .withKerningFactor (kerning));
}

juce::Font Dyt::label (float height)
{
    return font (height, true, 0.14f);
}

//==============================================================================
DytLookAndFeel::DytLookAndFeel()
{
    setColour (juce::TooltipWindow::backgroundColourId, Dyt::white);
    setColour (juce::TooltipWindow::textColourId, Dyt::ink);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

juce::Typeface::Ptr DytLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    return f.isBold() ? semiBoldFace() : regularFace();
}

//==============================================================================
// Knob: white body, ink outline and pointer, Signal Blue value arc.
void DytLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                       float startAngle, float endAngle, juce::Slider& s)
{
    using namespace juce;
    auto bounds = Rectangle<int> (x, y, w, h).toFloat();
    const float ringR = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f;
    const float knobR = ringR * 0.70f;
    const auto  c     = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);

    auto arc = [&] (float from, float to)
    {
        Path p;
        p.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, from, to, true);
        return p;
    };

    g.setColour (Dyt::hairline2);
    g.strokePath (arc (startAngle, endAngle), PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

    if (pos > 0.001f)
    {
        g.setColour (s.isEnabled() ? Dyt::signalPress : Dyt::grey200);
        g.strokePath (arc (startAngle, angle), PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    g.setColour (Dyt::white);
    g.fillEllipse (Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (c));
    g.setColour (s.isMouseOverOrDragging() ? Dyt::signalPress : Dyt::ink);
    g.drawEllipse (Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (c), 1.5f);

    g.setColour (Dyt::ink);
    g.drawLine (Line<float> (c, c.getPointOnCircumference (knobR * 0.78f, angle)), 2.0f);
}

//==============================================================================
// Slider: thin hairline track, Signal Blue fill, white thumb with an ink ring.
void DytLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                       juce::Slider::SliderStyle, juce::Slider& s)
{
    using namespace juce;
    const float cy = (float) y + (float) h * 0.5f;
    const float x0 = (float) x, x1 = (float) (x + w);

    g.setColour (Dyt::hairline2);
    g.fillRoundedRectangle (x0, cy - 2.0f, x1 - x0, 4.0f, 2.0f);

    g.setColour (s.isEnabled() ? Dyt::signalPress : Dyt::grey200);
    g.fillRoundedRectangle (x0, cy - 2.0f, pos - x0, 4.0f, 2.0f);

    const float r = (float) getSliderThumbRadius (s);
    auto thumb = Rectangle<float> (r * 2.0f, r * 2.0f).withCentre ({ pos, cy });
    g.setColour (Dyt::white);
    g.fillEllipse (thumb);
    g.setColour (s.isMouseOverOrDragging() ? Dyt::signalPress : Dyt::ink);
    g.drawEllipse (thumb.reduced (0.75f), 1.5f);
}
