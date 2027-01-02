#include "PhasePanel.h"

namespace cabmicir
{
PhasePanel::PhasePanel (juce::AudioProcessorValueTreeState& state)
{
    for (auto* button : { &previousButton, &nextButton })
        addAndMakeVisible (button);
    previousButton.setTooltip ("Previous in-phase mic position");
    nextButton.setTooltip ("Next in-phase mic position");
    previousButton.onClick = [this] { if (count > 0) choose (chosen <= 0 ? count - 1 : chosen - 1); };
    nextButton.onClick = [this] { if (count > 0) choose ((chosen + 1) % count); };

    position.setFont (theme::font (13.0f, true));
    position.setJustificationType (juce::Justification::centred);
    position.setMinimumHorizontalScale (0.8f);
    addAndMakeVisible (position);

    caption.setText ("Tolerance", juce::dontSendNotification);
    caption.setFont (theme::font (12.0f));
    caption.setColour (juce::Label::textColourId, theme::muted);
    addAndMakeVisible (caption);

    tolerance.setSliderStyle (juce::Slider::LinearHorizontal);
    tolerance.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
    tolerance.setTooltip ("How far out of phase a suggested position may be");
    addAndMakeVisible (tolerance);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, "phaseToleranceDegrees", tolerance);
    tolerance.textFromValueFunction = [] (double v)
    {
        return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("°");
    };
    tolerance.setTextBoxIsEditable (false);
    tolerance.updateText();
    refresh();
}

void PhasePanel::setPoints (const Points& newPoints, int newCount)
{
    count = juce::jlimit (0, static_cast<int> (points.size()), newCount);
    // A new search replaces the list; nothing in it has been chosen yet.
    for (int i = 0; i < count; ++i)
    {
        const auto& a = points[static_cast<std::size_t> (i)];
        const auto& b = newPoints[static_cast<std::size_t> (i)];
        if (! juce::exactlyEqual (a.x, b.x) || ! juce::exactlyEqual (a.y, b.y)) { chosen = -1; break; }
    }
    if (chosen >= count) chosen = -1;
    points = newPoints;
    refresh();
}

void PhasePanel::setUnavailable (const juce::String& newReason)
{
    if (reason == newReason) return;
    reason = newReason;
    refresh();
}

void PhasePanel::choose (int index)
{
    if (index < 0 || index >= getCount()) return;
    chosen = index;
    refresh();
    if (onChoose)
        onChoose (points[static_cast<std::size_t> (index)]);
}

void PhasePanel::refresh()
{
    juce::String text = reason;
    if (reason.isEmpty())
    {
        if (count == 0)       text = "None found: raise the tolerance";
        else if (chosen < 0)  text = juce::String (count) + (count == 1 ? " position found" : " positions found");
        else                  text = juce::String (chosen + 1) + " of " + juce::String (count) + ",  "
                                     + juce::String (points[static_cast<std::size_t> (chosen)].phaseDeviationDegrees, 0)
                                     + juce::String::fromUTF8 ("° off");
    }
    position.setText (text, juce::dontSendNotification);
    previousButton.setEnabled (getCount() > 0);
    nextButton.setEnabled (getCount() > 0);
}

void PhasePanel::resized()
{
    auto area = getLocalBounds();
    auto navigation = area.removeFromTop (area.getHeight() / 2).reduced (0, 1);
    previousButton.setBounds (navigation.removeFromLeft (30));
    nextButton.setBounds (navigation.removeFromRight (30));
    position.setBounds (navigation);
    auto row = area.reduced (0, 1);
    caption.setBounds (row.removeFromLeft (66));
    tolerance.setBounds (row);
}
} // namespace cabmicir
