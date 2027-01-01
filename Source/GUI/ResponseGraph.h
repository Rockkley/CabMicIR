#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Analysis/Response.h"
#include "LookAndFeel.h"

namespace cabmicir
{
/** The summed response of the blend, the selected IR on its own, and a cursor readout. */
class ResponseGraph final : public juce::Component
{
public:
    void setCurves (std::vector<float> summed, std::vector<float> selectedIr, int slot)
    {
        if (summed == sum && selectedIr == single && slot == selectedSlot) return;
        sum = std::move (summed);
        single = std::move (selectedIr);
        selectedSlot = slot;
        repaint();
    }

    void mouseMove (const juce::MouseEvent& event) override { cursorX = event.position.x; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { cursorX = -1.0f; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (theme::panel);
        g.fillRoundedRectangle (bounds, 8.0f);
        const auto area = bounds.withTrimmedLeft (38.0f).withTrimmedRight (12.0f)
                              .withTrimmedTop (26.0f).withTrimmedBottom (20.0f);

        float peak = -120.0f;
        for (const auto* curve : { &sum, &single })
            for (const auto value : *curve) peak = std::max (peak, value);
        const auto empty = peak <= -119.0f;
        const auto top = empty ? 6.0f : 6.0f * std::ceil (peak / 6.0f) + 3.0f;
        const auto bottom = top - 48.0f;

        const auto xFor = [&] (double frequency)
        {
            return area.getX() + area.getWidth() * static_cast<float> (std::log (frequency / 20.0) / std::log (1000.0));
        };
        const auto yFor = [&] (float db)
        {
            return area.getBottom() - area.getHeight() * juce::jlimit (0.0f, 1.0f, (db - bottom) / (top - bottom));
        };

        g.setFont (theme::font (11.0f));
        for (const auto frequency : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (theme::line.withAlpha (0.6f));
            g.drawVerticalLine (juce::roundToInt (xFor (frequency)), area.getY(), area.getBottom());
            g.setColour (theme::muted);
            g.drawText (frequency < 1000.0 ? juce::String (juce::roundToInt (frequency))
                                           : juce::String (juce::roundToInt (frequency / 1000.0)) + "k",
                        juce::Rectangle<float> (xFor (frequency) - 20.0f, area.getBottom() + 3.0f, 40.0f, 14.0f),
                        juce::Justification::centred);
        }
        for (auto db = 12.0f * std::ceil (bottom / 12.0f); db <= top; db += 12.0f)
        {
            g.setColour (theme::line.withAlpha (0.6f));
            g.drawHorizontalLine (juce::roundToInt (yFor (db)), area.getX(), area.getRight());
            g.setColour (theme::muted);
            g.drawText (juce::String (juce::roundToInt (db)),
                        juce::Rectangle<float> (2.0f, yFor (db) - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight);
        }

        const auto draw = [&] (const std::vector<float>& curve, juce::Colour colour, float thickness)
        {
            if (curve.empty() || empty) return;
            juce::Path path;
            for (std::size_t i = 0; i < curve.size(); ++i)
            {
                const juce::Point<float> point { xFor (responseFrequency (static_cast<int> (i))), yFor (curve[i]) };
                if (i == 0) path.startNewSubPath (point);
                else path.lineTo (point);
            }
            g.setColour (colour);
            g.strokePath (path, juce::PathStrokeType (thickness));
        };
        const auto singleColour = theme::slotColour (std::max (0, selectedSlot));
        draw (single, singleColour.withAlpha (0.75f), 1.2f);
        draw (sum, theme::foreground, 1.7f);

        g.setFont (theme::font (12.0f, true));
        g.setColour (theme::foreground);
        g.drawText ("All IRs together", juce::Rectangle<float> (38.0f, 5.0f, 110.0f, 16.0f), juce::Justification::centredLeft);
        if (selectedSlot >= 0)
        {
            g.setColour (singleColour);
            g.drawText ("IR " + juce::String (selectedSlot + 1) + " alone",
                        juce::Rectangle<float> (156.0f, 5.0f, 90.0f, 16.0f), juce::Justification::centredLeft);
        }

        if (empty || cursorX < area.getX() || cursorX > area.getRight()) return;
        const auto position = (cursorX - area.getX()) / area.getWidth();
        const auto bin = static_cast<std::size_t> (juce::roundToInt (position * (responseBins - 1)));
        if (bin >= sum.size()) return;
        const auto frequency = responseFrequency (static_cast<int> (bin));
        g.setColour (theme::accent);
        g.drawVerticalLine (juce::roundToInt (cursorX), area.getY(), area.getBottom());
        auto readout = frequency < 1000.0 ? juce::String (juce::roundToInt (frequency)) + " Hz"
                                          : juce::String (frequency / 1000.0, 2) + " kHz";
        readout += "    all " + juce::String (sum[bin], 1) + " dB";
        if (selectedSlot >= 0 && bin < single.size())
            readout += "    IR " + juce::String (selectedSlot + 1) + " " + juce::String (single[bin], 1) + " dB";
        g.drawText (readout, bounds.withTrimmedRight (12.0f).withHeight (26.0f), juce::Justification::centredRight);
    }

private:
    std::vector<float> sum, single;
    int selectedSlot = -1;
    float cursorX = -1.0f;
};
} // namespace cabmicir
