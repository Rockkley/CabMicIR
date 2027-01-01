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
        g.setColour (fill);
        g.fillRoundedRectangle (area, 6.0f);
        if (! button.getToggleState())
        {
            g.setColour (theme::line);
            g.drawRoundedRectangle (area, 6.0f, 1.0f);
        }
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
