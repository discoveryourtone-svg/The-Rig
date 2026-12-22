#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Discover Your Tone design system, as code (shared with The Engine Room).
namespace Dyt
{
    const juce::Colour white          { 0xffffffff };
    const juce::Colour ink            { 0xff0d0d0d };
    const juce::Colour inkSoft        { 0xff3a3a3d };   // secondary text (10.7:1 on white)
    const juce::Colour signalBlue     { 0xff5bb8d4 };   // fills and brand marks only, never small text
    const juce::Colour signalPress    { 0xff3791b0 };   // lines, arcs and active states (3:1+ on white)
    const juce::Colour signalDeep     { 0xff1f6e89 };   // small accent text (5.6:1 on white)
    const juce::Colour signalBlueLite { 0xffe8f6fb };
    const juce::Colour signalFaint    { 0xfff3fafd };
    const juce::Colour hairline       { 0xffe8e8ea };
    const juce::Colour hairline2      { 0xffdedee0 };
    const juce::Colour grey200        { 0xffb8b8bd };
    const juce::Colour grey300        { 0xff8a8a90 };
    const juce::Colour grey50         { 0xfff4f4f5 };

    juce::Font font (float height, bool semiBold = false, float kerning = 0.0f);

    // ALL CAPS tracked label, the DYT eyebrow style.
    juce::Font label (float height = 11.0f);
}

class DytLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DytLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 9; }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
};
