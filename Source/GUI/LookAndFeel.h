#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace cabmicir
{
namespace theme
{
inline const juce::Colour background { 0xff14181d };
inline const juce::Colour panel { 0xff1e252d };
inline const juce::Colour raised { 0xff28313b };
inline const juce::Colour line { 0xff36424e };
inline const juce::Colour foreground { 0xffe8edf2 };
inline const juce::Colour muted { 0xff97a3af };
inline const juce::Colour accent { 0xffe8ad5c };
inline const juce::Colour warning { 0xffff7b72 };

/** One colour per slot, shared by the list, the field and the graph. */
inline juce::Colour slotColour (int slot)
{
    static const juce::uint32 colours[] = { 0xff5ad1b8, 0xff6fa8ff, 0xffc792ff, 0xffff8a7a,
                                            0xffe6d36a, 0xff8bd36f, 0xffff8fc7, 0xff7fd4f5 };
    return juce::Colour (colours[static_cast<unsigned> (slot) % 8u]);
}

inline juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}
} // namespace theme

/** The single look of the editor: flat buttons and readable horizontal sliders. */
class EditorLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    EditorLookAndFeel()
    {
        setColour (juce::TextButton::buttonColourId, theme::raised);
        setColour (juce::TextButton::buttonOnColourId, theme::accent);
        setColour (juce::TextButton::textColourOffId, theme::foreground);
        setColour (juce::TextButton::textColourOnId, theme::background);
        setColour (juce::Label::textColourId, theme::foreground);
        setColour (juce::Slider::trackColourId, theme::accent);
        setColour (juce::Slider::rotarySliderFillColourId, theme::accent);
        setColour (juce::ScrollBar::thumbColourId, theme::line.brighter (0.3f));
        setColour (juce::Slider::textBoxTextColourId, theme::foreground);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::backgroundColourId, theme::raised);
        setColour (juce::ComboBox::outlineColourId, theme::line);
        setColour (juce::ComboBox::textColourId, theme::foreground);
        setColour (juce::PopupMenu::backgroundColourId, theme::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::raised);
        setColour (juce::PopupMenu::textColourId, theme::foreground);
        setColour (juce::TooltipWindow::backgroundColourId, theme::panel);
        setColour (juce::TooltipWindow::textColourId, theme::foreground);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                               bool over, bool down) override
    {
        const auto area = button.getLocalBounds().toFloat().reduced (0.5f);
        auto fill = colour.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.4f);
        if (over) fill = fill.brighter (down ? 0.2f : 0.1f);
        // A disabled toggle must not look switched on.
        const auto on = button.getToggleState() && button.isEnabled();
        if (button.getToggleState() && ! on) fill = theme::raised.withMultipliedAlpha (0.4f);
        g.setColour (fill);
        g.fillRoundedRectangle (area, 6.0f);
        if (! on)
        {
            g.setColour (theme::line);
            g.drawRoundedRectangle (area, 6.0f, 1.0f);
        }
    }

    // Buttons with the component id "delete" or "phase" show an icon instead of text.
    void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool over, bool down) override
    {
        const auto id = button.getComponentID();
        if (id == "names" || id == "levels" || id == "graph" || id == "randomize" || id == "evenly")
        {
            drawRailButton (g, button, id);
            return;
        }
        if (id != "delete" && id != "phase")
        {
            if (! button.isEnabled())
            {
                g.setColour (theme::muted.withAlpha (0.55f));
                g.setFont (getTextButtonFont (button, button.getHeight()));
                g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4), juce::Justification::centred, 1);
                return;
            }
            juce::LookAndFeel_V4::drawButtonText (g, button, over, down);
            return;
        }
        const auto cx = static_cast<float> (button.getWidth()) * 0.5f;
        const auto cy = static_cast<float> (button.getHeight()) * 0.5f;
        g.setColour (button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                : juce::TextButton::textColourOffId));
        if (id == "delete")
        {
            g.drawRoundedRectangle (cx - 5.0f, cy - 4.0f, 10.0f, 11.0f, 1.5f, 1.6f);
            g.drawLine (cx - 7.0f, cy - 6.0f, cx + 7.0f, cy - 6.0f, 1.6f);
            g.drawLine (cx - 2.5f, cy - 8.5f, cx + 2.5f, cy - 8.5f, 1.6f);
            g.drawLine (cx - 1.8f, cy - 1.0f, cx - 1.8f, cy + 4.0f, 1.2f);
            g.drawLine (cx + 1.8f, cy - 1.0f, cx + 1.8f, cy + 4.0f, 1.2f);
            return;
        }
        // Polarity: two opposing waveform lobes, as in the original icon.
        for (const auto sign : { -1.0f, 1.0f })
        {
            juce::Path wave;
            wave.startNewSubPath (cx - 6.0f, cy + 2.0f * sign);
            wave.cubicTo (cx - 4.0f, cy + 7.0f * sign, cx - 1.0f, cy + 7.0f * sign, cx + 1.0f, cy + 2.0f * sign);
            wave.cubicTo (cx + 3.0f, cy - 3.0f * sign, cx + 4.0f, cy - 3.0f * sign, cx + 6.0f, cy + 2.0f * sign);
            g.strokePath (wave, juce::PathStrokeType (1.7f));
        }
    }

    /** Icon with a small caption: view switches and layout actions beside the field. */
    static void drawRailButton (juce::Graphics& g, juce::Button& button, const juce::String& id)
    {
        auto area = button.getLocalBounds().toFloat().reduced (2.0f);
        const auto icon = area.removeFromTop (area.getHeight() * 0.62f);
        const auto cx = icon.getCentreX(), cy = icon.getCentreY();
        const auto isSwitch = button.getClickingTogglesState();
        g.setColour (isSwitch ? (button.getToggleState() ? theme::accent : theme::muted.withAlpha (0.7f))
                              : theme::foreground);
        if (id == "names")
        {
            juce::Path eye;
            eye.startNewSubPath (cx - 11.0f, cy);
            eye.quadraticTo (cx, cy - 11.0f, cx + 11.0f, cy);
            eye.quadraticTo (cx, cy + 11.0f, cx - 11.0f, cy);
            g.strokePath (eye, juce::PathStrokeType (1.8f));
            g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
        }
        else if (id == "levels")
        {
            g.drawLine (cx - 11.0f, cy + 9.0f, cx + 11.0f, cy + 9.0f, 1.6f);
            g.fillRoundedRectangle (cx - 9.0f, cy + 1.0f, 4.0f, 8.0f, 1.0f);
            g.fillRoundedRectangle (cx - 2.0f, cy - 4.0f, 4.0f, 13.0f, 1.0f);
            g.fillRoundedRectangle (cx + 5.0f, cy - 9.0f, 4.0f, 18.0f, 1.0f);
        }
        else if (id == "graph")
        {
            juce::Path curve;
            curve.startNewSubPath (cx - 11.0f, cy + 4.0f);
            curve.cubicTo (cx - 6.0f, cy - 12.0f, cx - 2.0f, cy - 4.0f, cx + 1.0f, cy + 1.0f);
            curve.cubicTo (cx + 4.0f, cy + 6.0f, cx + 7.0f, cy - 6.0f, cx + 11.0f, cy + 7.0f);
            g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (id == "randomize")
        {
            for (const auto& p : { juce::Point<float> { -8, -4 }, { -1, 5 }, { 7, -6 }, { 8, 6 }, { -7, 7 } })
                g.fillEllipse (cx + p.x - 2.0f, cy + p.y - 2.0f, 4.0f, 4.0f);
        }
        else
        {
            for (int i = -2; i <= 2; ++i)
                g.fillRoundedRectangle (cx + static_cast<float> (i) * 5.0f - 1.2f, cy - 7.0f, 2.4f, 14.0f, 1.0f);
        }
        g.setFont (theme::font (10.0f, true));
        g.drawFittedText (button.getButtonText(), area.toNearestInt(), juce::Justification::centred, 1);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
        const auto centre = bounds.getCentre();
        const auto angle = startAngle + position * (endAngle - startAngle);
        // Bipolar controls (pan, gain) fill from their neutral point.
        const auto neutral = slider.getMinimum() < 0.0
            ? startAngle + static_cast<float> (slider.valueToProportionOfLength (0.0)) * (endAngle - startAngle)
            : startAngle;
        const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        g.setColour (theme::background);
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f - 5.0f, radius * 2.0f - 5.0f).withCentre (centre));
        juce::Path track, value;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, juce::jmin (neutral, angle), juce::jmax (neutral, angle), true);
        const auto alpha = slider.isEnabled() ? 1.0f : 0.4f;
        g.setColour (theme::line);
        g.strokePath (track, stroke);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (alpha));
        g.strokePath (value, stroke);
        g.setColour (theme::foreground.withMultipliedAlpha (alpha));
        g.drawLine ({ centre.getPointOnCircumference (radius * 0.25f, angle),
                      centre.getPointOnCircumference (radius - 2.0f, angle) }, 2.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return theme::font (juce::jmin (13.0f, static_cast<float> (height) * 0.6f), true);
    }

    int getSliderThumbRadius (juce::Slider&) override { return 7; }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float, float, juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        const auto centreY = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        const auto left = static_cast<float> (x), right = static_cast<float> (x + width);
        // Bipolar controls (pan, gain) fill from their neutral point, not from the left edge.
        const auto neutral = slider.getMinimum() < 0.0
            ? static_cast<float> (slider.getPositionOfValue (0.0)) : left;

        g.setColour (theme::line);
        g.fillRoundedRectangle (left, centreY - 2.0f, right - left, 4.0f, 2.0f);
        g.setColour (slider.findColour (juce::Slider::trackColourId).withMultipliedAlpha (slider.isEnabled() ? 1.0f : 0.4f));
        g.fillRoundedRectangle (juce::jmin (neutral, position), centreY - 2.0f,
                                std::abs (position - neutral), 4.0f, 2.0f);
        g.setColour (theme::foreground);
        g.fillEllipse (position - 6.0f, centreY - 6.0f, 12.0f, 12.0f);
    }
};
} // namespace cabmicir
