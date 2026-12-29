#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Analysis/Response.h"
#include "LookAndFeel.h"

namespace cabmicir
{
/** Magnitude response of the summed blend, so comb filtering is visible. */
class ResponseGraph final : public juce::Component
{
public:
    void setCurve (std::vector<float> magnitudeDb)
    {
        if (magnitudeDb == curve) return;
        curve = std::move (magnitudeDb);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (juce::Colour (0xff20262d));
        g.fillRoundedRectangle (area, 8.0f);
        area = area.reduced (34.0f, 16.0f);

        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.setColour (theme::muted);
        g.drawText ("SUMMED RESPONSE (IR slots, mono)", getLocalBounds().reduced (40, 3),
                    juce::Justification::topLeft);

        float peak = -120.0f;
        for (const auto value : curve) peak = std::max (peak, value);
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

        for (const auto frequency : { 100.0, 1000.0, 10000.0 })
        {
            g.setColour (juce::Colour (0xff333d47));
            g.drawVerticalLine (juce::roundToInt (xFor (frequency)), area.getY(), area.getBottom());
            g.setColour (theme::muted);
            g.drawText (frequency < 1000.0 ? juce::String (frequency, 0) : juce::String (frequency / 1000.0, 0) + "k",
                        juce::Rectangle<float> (xFor (frequency) - 20.0f, area.getBottom() + 1.0f, 40.0f, 13.0f),
                        juce::Justification::centred);
        }
        for (auto db = 12.0f * std::ceil (bottom / 12.0f); db <= top; db += 12.0f)
        {
            g.setColour (juce::Colour (0xff333d47));
            g.drawHorizontalLine (juce::roundToInt (yFor (db)), area.getX(), area.getRight());
            g.setColour (theme::muted);
            g.drawText (juce::String (juce::roundToInt (db)),
                        juce::Rectangle<float> (area.getX() - 32.0f, yFor (db) - 6.0f, 28.0f, 12.0f),
                        juce::Justification::centredRight);
        }

        if (empty) return;
        juce::Path path;
        for (std::size_t i = 0; i < curve.size(); ++i)
        {
            const juce::Point<float> point { xFor (responseFrequency (static_cast<int> (i))), yFor (curve[i]) };
            if (i == 0) path.startNewSubPath (point);
            else path.lineTo (point);
        }
        g.setColour (theme::accent);
        g.strokePath (path, juce::PathStrokeType (1.6f));
    }

private:
    std::vector<float> curve;
};
} // namespace cabmicir
