#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace neon
{
    inline const juce::Colour bg0    { 0xff0b0720 };
    inline const juce::Colour bg1    { 0xff1a0f40 };
    inline const juce::Colour panel  { 0xff140e33 };
    inline const juce::Colour border { 0xff2a1f5c };
    inline const juce::Colour violet { 0xffa855f7 };
    inline const juce::Colour blue   { 0xff3b82f6 };
    inline const juce::Colour cyan   { 0xff00d4ff };
    inline const juce::Colour text   { 0xffe6e1ff };
    inline const juce::Colour rec    { 0xffff4d8d };

    inline juce::Font makeFont (float height, bool bold = false, float kerning = 0.0f)
    {
        juce::Font f { juce::FontOptions (height) };
        if (bold)
            f = f.boldened();
        if (kerning > 0.0f)
            f = f.withExtraKerningFactor (kerning);
        return f;
    }

    inline float textWidth (const juce::Font& f, const juce::String& s)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, s, 0.0f, 0.0f);
        return ga.getBoundingBox (0, -1, true).getWidth();
    }
}

class NeonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NeonLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, neon::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, neon::text);
        setColour (juce::TextButton::textColourOffId, neon::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (12.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto centre = bounds.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);

        // traccia di fondo
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
        g.setColour (neon::border);
        g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        // arco del valore
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);

        g.setColour (neon::cyan.withAlpha (0.10f));
        g.strokePath (value, juce::PathStrokeType (12.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
        g.setColour (neon::violet.withAlpha (0.18f));
        g.strokePath (value, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        g.setGradientFill (juce::ColourGradient (neon::violet, bounds.getX(), bounds.getBottom(),
                                                 neon::cyan, bounds.getRight(), bounds.getY(), false));
        g.strokePath (value, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        // corpo
        const float bodyR = radius * 0.68f;
        g.setColour (neon::panel);
        g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (neon::border);
        g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

        // lancetta
        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -bodyR + 3.0f, 3.0f, bodyR * 0.45f, 1.5f);
        g.setColour (juce::Colours::white);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool hover, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (2.0f);
        const bool on = b.getToggleState();
        const auto accent = b.getName() == "rec" ? neon::rec : neon::cyan;

        g.setColour (neon::panel.brighter (down ? 0.25f : hover ? 0.10f : 0.0f));
        g.fillRoundedRectangle (r, 8.0f);

        if (on)
        {
            g.setColour (accent.withAlpha (0.18f));
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (accent.withAlpha (0.30f));
            g.drawRoundedRectangle (r.expanded (1.5f), 9.0f, 3.0f);
        }

        g.setGradientFill (juce::ColourGradient (neon::violet, r.getX(), r.getY(),
                                                 on ? accent : neon::blue, r.getRight(), r.getBottom(), false));
        g.drawRoundedRectangle (r, 8.0f, 1.5f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override
    {
        return neon::makeFont (14.0f, true, 0.12f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();

        juce::Rectangle<float> sw (r.getX() + 2.0f, r.getCentreY() - 10.0f, 40.0f, 20.0f);
        g.setColour (neon::panel);
        g.fillRoundedRectangle (sw, 10.0f);
        g.setColour (on ? neon::cyan : neon::border);
        g.drawRoundedRectangle (sw, 10.0f, 1.5f);

        const float cx = on ? sw.getRight() - 10.0f : sw.getX() + 10.0f;
        g.setColour (on ? neon::cyan : neon::text.withAlpha (0.5f));
        g.fillEllipse (cx - 6.0f, sw.getCentreY() - 6.0f, 12.0f, 12.0f);

        g.setColour (neon::text);
        g.setFont (neon::makeFont (13.0f, true, 0.12f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (52.0f).toNearestInt(),
                    juce::Justification::centredLeft);
    }
};
