#include "PhasePanel.h"

namespace cabmicir
{
PhasePanel::PhasePanel (juce::AudioProcessorValueTreeState& state)
{
    for (auto* button : { &previousButton, &nextButton })
    {
        button->setComponentID (button == &previousButton ? "previousPhase" : "nextPhase");
        button->setLookAndFeel (&looks->icons);
        styleButton (*button);
        addAndMakeVisible (*button);
    }
    previousButton.onClick = [this] { if (count > 0) choose ((selected + count - 1) % count); };
    nextButton.onClick = [this] { if (count > 0) choose ((selected + 1) % count); };

    styleButton (listButton);
    listButton.onClick = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < count; ++i)
        {
            const auto& point = points[static_cast<std::size_t> (i)];
            menu.addItem (i + 1, juce::String (i + 1) + juce::String::fromUTF8 ("  ·  ")
                                     + juce::String (point.phaseDeviationDegrees, 1)
                                     + juce::String::fromUTF8 ("° deviation  ·  ")
                                     + juce::String (point.score * 100.0, 0) + "% coherence",
                          true, i == selected);
        }
        juce::Component::SafePointer<PhasePanel> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&listButton), [safe] (int result)
        {
            if (safe != nullptr && result > 0 && result <= safe->count)
                safe->choose (result - 1);
        });
    };
    addAndMakeVisible (listButton);

    caption.setText ("PHASE TOLERANCE", juce::dontSendNotification);
    caption.setColour (juce::Label::textColourId, theme::muted);
    caption.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    addAndMakeVisible (caption);

    tolerance.setSliderStyle (juce::Slider::LinearHorizontal);
    tolerance.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 18);
    tolerance.setTextValueSuffix (juce::String::fromUTF8 ("°"));
    tolerance.setColour (juce::Slider::trackColourId, theme::accent);
    addAndMakeVisible (tolerance);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, "phaseToleranceDegrees", tolerance);
    refresh();
}

void PhasePanel::setPoints (const Points& newPoints, int newCount)
{
    points = newPoints;
    count = juce::jlimit (0, static_cast<int> (points.size()), newCount);
    selected = juce::jlimit (0, std::max (0, count - 1), selected);
    refresh();
}

void PhasePanel::choose (int index)
{
    selected = index;
    refresh();
    if (onChoose)
        onChoose (points[static_cast<std::size_t> (index)]);
}

void PhasePanel::refresh()
{
    listButton.setButtonText (count > 0 ? "Position " + juce::String (selected + 1) + " of " + juce::String (count)
                                        : juce::String ("No positions within tolerance"));
    previousButton.setEnabled (count > 1);
    nextButton.setEnabled (count > 1);
    listButton.setEnabled (count > 0);
}

void PhasePanel::resized()
{
    auto row = getLocalBounds();
    previousButton.setBounds (row.removeFromLeft (104).reduced (2, 1));
    listButton.setBounds (row.removeFromLeft (300).reduced (2, 1));
    nextButton.setBounds (row.removeFromLeft (104).reduced (2, 1));
    caption.setBounds (row.removeFromLeft (112).reduced (4, 1));
    tolerance.setBounds (row.reduced (4, 1));
}
} // namespace cabmicir
