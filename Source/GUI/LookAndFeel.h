#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace cabmicir
{
namespace theme
{
inline const juce::Colour background { 0xff171b20 };
inline const juce::Colour panel { 0xff29333d };
inline const juce::Colour selected { 0xff735a35 };
inline const juce::Colour foreground { 0xffe7ebf0 };
inline const juce::Colour muted { 0xffaab3bd };
inline const juce::Colour accent { 0xffffbd68 };
}

class CenteredPanLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    // The stock V4 rotary keeps a 10 px margin, which made the small knobs all but invisible.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
        const auto centre = bounds.getCentre();
        const auto angle = startAngle + position * (endAngle - startAngle);
        const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        juce::Path track, value;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (juce::Colour (0xff53616e));
        g.strokePath (track, stroke);
        g.setColour (slider.isEnabled() ? juce::Colour (0xffffbd68) : juce::Colour (0xff69737c));
        g.strokePath (value, stroke);
        g.drawLine ({ centre, centre.getPointOnCircumference (radius, angle) }, 2.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float,
                           const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height,
                                                    sliderPos, 0.0f, 0.0f, style, slider);
            return;
        }

        const auto cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        const auto left = static_cast<float> (x) + 5.0f;
        const auto right = static_cast<float> (x + width) - 5.0f;
        const auto centre = (left + right) * 0.5f;
        const auto pos = juce::jlimit (left, right, sliderPos);

        g.setColour (juce::Colour (0xff26313a));
        g.fillRoundedRectangle (left, cy - 2.0f, right - left, 4.0f, 2.0f);
        g.setColour (juce::Colour (0xff65717d));
        g.drawLine (centre, cy - 6.0f, centre, cy + 6.0f, 1.0f);

        g.setColour (juce::Colour (0xffffbd68));
        if (pos < centre)
            g.fillRoundedRectangle (pos, cy - 2.0f, centre - pos, 4.0f, 2.0f);
        else
            g.fillRoundedRectangle (centre, cy - 2.0f, pos - centre, 4.0f, 2.0f);

        g.setColour (slider.isEnabled() ? juce::Colour (0xffffd49b) : juce::Colour (0xff69737c));
        g.fillEllipse (pos - 5.0f, cy - 5.0f, 10.0f, 10.0f);
        g.setColour (juce::Colour (0xff171b20));
        g.drawEllipse (pos - 5.0f, cy - 5.0f, 10.0f, 10.0f, 1.0f);
    }
};


class IconButtonLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour&, bool highlighted, bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (1.5f);
        const auto id = button.getComponentID();
        auto fill = button.getToggleState() ? juce::Colour (0xff8a6738) : juce::Colour (0xff29333d);
        if (id == "solo" && button.getToggleState()) fill = juce::Colour (0xffa98532);
        if (id == "mute" && button.getToggleState()) fill = juce::Colour (0xffa83e43);
        if (id == "delete") fill = juce::Colour (0xff493039);
        if (down) fill = fill.brighter (0.18f);
        else if (highlighted) fill = fill.brighter (0.10f);
        g.setColour (fill);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (button.isEnabled() ? juce::Colour (0xff53616e) : juce::Colour (0xff343b42));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool, bool) override
    {
        const auto id = button.getComponentID();
        const auto active = button.getToggleState();
        const auto colour = button.isEnabled()
            ? (active ? juce::Colour (0xffffd49b) : juce::Colour (0xffd8e0e7))
            : juce::Colour (0xff68737d);
        g.setColour (colour);
        auto b = button.getLocalBounds().toFloat().reduced (5.0f);

        if (id == "randomize" || id == "evenly" || id == "distanceGain" || id == "distanceDelay"
            || id == "names" || id == "levels" || id == "previousPhase" || id == "nextPhase")
        {
            auto iconArea = b.removeFromTop (b.getHeight() * 0.58f);
            const auto cx = iconArea.getCentreX(), cy = iconArea.getCentreY();
            if (id == "randomize")
                for (const auto p : { juce::Point<float>{-8,-4}, {-1,5}, {7,-6}, {8,6}, {-7,7} })
                    g.fillEllipse (cx + p.x - 2.0f, cy + p.y - 2.0f, 4.0f, 4.0f);
            else if (id == "evenly")
                for (int i = -2; i <= 2; ++i)
                    g.fillRoundedRectangle (cx + static_cast<float> (i) * 5.0f - 1.2f, cy - 7.0f, 2.4f, 14.0f, 1.0f);
            else if (id == "names")
            {
                juce::Path eye;
                eye.startNewSubPath (cx - 11.0f, cy);
                eye.quadraticTo (cx, cy - 11.0f, cx + 11.0f, cy);
                eye.quadraticTo (cx, cy + 11.0f, cx - 11.0f, cy);
                g.strokePath (eye, juce::PathStrokeType (2.0f));
                g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
            }
            else if (id == "levels")
            {
                g.drawLine (cx - 11.0f, cy + 9.0f, cx + 11.0f, cy + 9.0f, 1.6f);
                g.fillRoundedRectangle (cx - 9.0f, cy + 1.0f, 4.0f, 8.0f, 1.0f);
                g.fillRoundedRectangle (cx - 2.0f, cy - 5.0f, 4.0f, 14.0f, 1.0f);
                g.fillRoundedRectangle (cx + 5.0f, cy - 11.0f, 4.0f, 20.0f, 1.0f);
            }
            else if (id == "previousPhase" || id == "nextPhase")
            {
                const auto direction = id == "previousPhase" ? -1.0f : 1.0f;
                const auto tipX = cx + direction * 8.0f;
                const auto tailX = cx - direction * 8.0f;
                g.drawLine (tailX, cy, tipX, cy, 2.0f);
                g.drawLine (tipX - direction * 5.0f, cy - 5.0f, tipX, cy, 2.0f);
                g.drawLine (tipX - direction * 5.0f, cy + 5.0f, tipX, cy, 2.0f);
            }
            else if (id == "distanceGain")
            {
                g.drawLine (cx - 10, cy + 7, cx - 10, cy - 7, 1.8f);
                g.drawLine (cx - 10, cy + 7, cx + 10, cy + 7, 1.8f);
                juce::Path curve; curve.startNewSubPath (cx - 7, cy + 3);
                curve.cubicTo (cx - 2, cy + 2, cx + 1, cy - 7, cx + 8, cy - 8);
                g.strokePath (curve, juce::PathStrokeType (2.0f));
                g.fillEllipse (cx + 5, cy - 11, 6, 6);
            }
            else
            {
                g.drawLine (cx - 10, cy, cx + 10, cy, 1.8f);
                g.drawLine (cx - 10, cy - 5, cx - 10, cy + 5, 1.8f);
                g.drawLine (cx + 10, cy - 5, cx + 10, cy + 5, 1.8f);
                g.drawLine (cx - 6, cy - 8, cx - 2, cy - 8, 1.8f);
                g.drawLine (cx + 2, cy + 8, cx + 6, cy + 8, 1.8f);
            }
            if (id == "distanceGain" || id == "distanceDelay")
            {
                auto textArea = b.toNearestInt();
                g.setFont (juce::Font (9.2f, juce::Font::bold));
                const auto arrowWidth = 18;
                const auto wordWidth = (textArea.getWidth() - arrowWidth - 4) / 2;
                auto sourceWord = textArea.removeFromLeft (wordWidth);
                auto arrowArea = textArea.removeFromLeft (arrowWidth + 4);
                auto targetWord = textArea;
                g.drawFittedText ("Distance", sourceWord, juce::Justification::centred, 1);
                g.drawFittedText (id == "distanceGain" ? "Gain" : "Delay",
                                  targetWord, juce::Justification::centred, 1);
                const auto midY = static_cast<float> (arrowArea.getCentreY());
                const auto x1 = static_cast<float> (arrowArea.getX() + 2);
                const auto x2 = static_cast<float> (arrowArea.getRight() - 3);
                g.drawLine (x1, midY, x2, midY, 1.5f);
                g.drawLine (x2 - 4.0f, midY - 3.0f, x2, midY, 1.5f);
                g.drawLine (x2 - 4.0f, midY + 3.0f, x2, midY, 1.5f);
            }
            else
            {
                g.setFont (juce::Font (10.0f, juce::Font::bold));
                const auto caption = id == "randomize" ? "Randomize"
                        : (id == "evenly" ? "Evenly Space"
                        : (id == "names" ? "Names"
                        : (id == "levels" ? "Levels"
                        : (id == "previousPhase" ? "Previous" : "Next"))));
                g.drawFittedText (caption, b.toNearestInt(), juce::Justification::centred, 1);
            }
            return;
        }

        const auto cx = b.getCentreX();
        const auto cy = b.getCentreY();
        const auto stroke = 2.0f;
        if (id == "phase")
        {
            // Polarity inversion: two opposing waveform lobes, not a prohibition sign.
            juce::Path positiveWave;
            positiveWave.startNewSubPath (cx - 6.0f, cy - 2.0f);
            positiveWave.cubicTo (cx - 4.0f, cy - 7.0f, cx - 1.0f, cy - 7.0f, cx + 1.0f, cy - 2.0f);
            positiveWave.cubicTo (cx + 3.0f, cy + 3.0f, cx + 4.0f, cy + 3.0f, cx + 6.0f, cy - 2.0f);
            g.strokePath (positiveWave, juce::PathStrokeType (1.8f));
            juce::Path invertedWave;
            invertedWave.startNewSubPath (cx - 6.0f, cy + 2.0f);
            invertedWave.cubicTo (cx - 4.0f, cy + 7.0f, cx - 1.0f, cy + 7.0f, cx + 1.0f, cy + 2.0f);
            invertedWave.cubicTo (cx + 3.0f, cy - 3.0f, cx + 4.0f, cy - 3.0f, cx + 6.0f, cy + 2.0f);
            g.strokePath (invertedWave, juce::PathStrokeType (1.8f));
        }
        else if (id == "solo" || id == "mute")
        {
            g.setFont (juce::Font (16.0f, juce::Font::bold));
            g.setColour (active ? juce::Colours::white : colour);
            g.drawText (id == "solo" ? "S" : "M", button.getLocalBounds(), juce::Justification::centred);
        }
        else if (id == "delete")
        {
            g.drawRoundedRectangle (cx - 6, cy - 4, 12, 11, 1.5f, stroke);
            g.drawLine (cx - 8, cy - 7, cx + 8, cy - 7, stroke);
            g.drawLine (cx - 3, cy - 9, cx + 3, cy - 9, stroke);
            g.drawLine (cx - 2, cy - 1, cx - 2, cy + 5, 1.2f);
            g.drawLine (cx + 2, cy - 1, cx + 2, cy + 5, 1.2f);
        }
        else if (id == "replace")
        {
            juce::Path arc;
            arc.addCentredArc (cx, cy, 7, 7, 0, -2.5f, 1.2f, true);
            g.strokePath (arc, juce::PathStrokeType (stroke));
            g.drawLine (cx + 5, cy - 6, cx + 9, cy - 6, stroke);
            g.drawLine (cx + 9, cy - 6, cx + 8, cy - 2, stroke);
        }
        else if (id == "distanceGain")
        {
            g.drawLine (cx - 8, cy - 5, cx + 8, cy - 5, stroke);
            g.drawLine (cx - 8, cy, cx + 8, cy, stroke);
            g.drawLine (cx - 8, cy + 5, cx + 8, cy + 5, stroke);
            g.fillEllipse (cx - 5, cy - 8, 6, 6);
            g.fillEllipse (cx + 2, cy - 3, 6, 6);
            g.fillEllipse (cx - 1, cy + 2, 6, 6);
        }
        else if (id == "distanceDelay")
        {
            g.drawEllipse (cx - 8, cy - 8, 16, 16, stroke);
            g.drawLine (cx, cy, cx, cy - 5, stroke);
            g.drawLine (cx, cy, cx + 5, cy + 2, stroke);
        }
    }
};

/** Shared by all editor instances; released with the last one. */
struct EditorLookAndFeels
{
    CenteredPanLookAndFeel pan;
    IconButtonLookAndFeel icons;
};

/** Common button colouring. */
inline void styleButton (juce::TextButton& button)
{
    button.setColour (juce::TextButton::buttonColourId, theme::panel);
    button.setColour (juce::TextButton::buttonOnColourId, theme::selected);
    button.setColour (juce::TextButton::textColourOffId, theme::foreground);
}
} // namespace cabmicir
