#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// The Rig's colours and type.
namespace RigUI
{
    const juce::Colour bg       { 0xff0b0c0f };
    const juce::Colour panel    { 0xff15181c };
    const juce::Colour panel2   { 0xff1b1e23 };
    const juce::Colour line     { 0xff272b31 };
    const juce::Colour text     { 0xffe9edf0 };
    const juce::Colour dim      { 0xff8d959e };
    const juce::Colour dim2     { 0xff5c636c };
    const juce::Colour azure    { 0xff329dd2 };
    juce::Font font (float size, bool bold = false, float tracking = 0.0f);
}

// The amp head standing on its cab, in metres, shared by every screen, so the two always have the same
// shape and proportions. The cabs and speakers are the size of real gear: a horizontal
// 2x12 about 765 x 445 mm, a 4x12 about 770 x 755 mm, and a 12-inch speaker shows through a 283 mm hole.
// The Powerhouse is a compact head: 74% of the 2x12's width, as in Kyle's original render. A screen only chooses how big to draw them.
struct AmpStack
{
    static constexpr float headW = 0.566f, headH = headW * 442.0f / 900.0f;     // with its handle and feet
    static constexpr float cabW (bool four) { return four ? 0.770f : 0.765f; }
    static constexpr float cabH (bool four) { return four ? 0.769f : 0.459f; }   // with its feet
    static constexpr float totalH (bool four) { return headH + cabH (four); }

    juce::Rectangle<float> head, cab;
    float scale;                                                                 // pixels per metre

    AmpStack (bool four, float pixelsPerMetre, float centreX, float floorY)
        : scale (pixelsPerMetre)
    {
        cab  = { centreX - cabW (four) * scale * 0.5f, floorY - cabH (four) * scale, cabW (four) * scale, cabH (four) * scale };
        head = { centreX - headW * scale * 0.5f, cab.getY() + 1.0f - headH * scale, headW * scale, headH * scale };
    }

    // The soft shadow the head drops on top of the cab.
    void contactShadow (juce::Graphics& g) const
    {
        for (int i = 0; i < 5; ++i)
        {
            const float h = scale * (0.0025f + 0.0025f * (float) i);
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillRoundedRectangle (head.getX() + scale * 0.014f, cab.getY() + 1.0f, head.getWidth() - scale * 0.028f, h, h * 0.5f);
        }
    }
};
