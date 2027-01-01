#include "SlotCard.h"
#include "../Parameters.h"

namespace cabmicir
{
SlotCard::SlotCard (int slot, juce::AudioProcessorValueTreeState& state) : slotIndex (slot)
{
    const std::array<std::pair<juce::TextButton*, const char*>, 3> toggles {{
        { &soloButton, "Solo" }, { &muteButton, "Mute" }, { &phaseButton, "Phase" } }};
    for (std::size_t i = 0; i < toggles.size(); ++i)
    {
        toggles[i].first->setClickingTogglesState (true);
        addAndMakeVisible (toggles[i].first);
        buttonAttachments[i] = std::make_unique<ButtonAttachment> (
            state, slotParameterId (slot, toggles[i].second), *toggles[i].first);
    }
    soloButton.setTooltip ("Solo this IR");
    muteButton.setTooltip ("Mute this IR");
    phaseButton.setTooltip ("Invert phase");
    phaseButton.setComponentID ("phase");
    removeButton.setTooltip ("Remove this IR");
    removeButton.setComponentID ("delete");

    for (auto* button : { &replaceButton, &removeButton })
        addAndMakeVisible (button);
    replaceButton.onClick = [this] { if (onReplace) onReplace(); };
    removeButton.onClick = [this] { if (onRemove) onRemove(); };

    // "Low cut" removes lows (the high-pass), "High cut" removes highs (the low-pass).
    const std::array<const char*, sliderCount> suffixes { "VolumeDb", "Pan", "HighPassHz", "LowPassHz" };
    const std::array<const char*, sliderCount> titles { "Volume", "Pan", "Low cut", "High cut" };
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        auto& slider = sliders[i];
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, true, 62, 20);
        slider.setColour (juce::Slider::trackColourId, theme::slotColour (slot));
        addAndMakeVisible (slider);
        sliderAttachments[i] = std::make_unique<SliderAttachment> (state, slotParameterId (slot, suffixes[i]), slider);
        slider.setDoubleClickReturnValue (true, i == highCut ? 20000.0 : 0.0);

        captions[i].setText (titles[i], juce::dontSendNotification);
        captions[i].setFont (theme::font (12.0f));
        captions[i].setColour (juce::Label::textColourId, theme::muted);
        captions[i].setInterceptsMouseClicks (false, false);
        addAndMakeVisible (captions[i]);
    }

    // Set after the attachments, which install the parameters' own number formats.
    sliders[volume].textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
    sliders[pan].textFromValueFunction = [] (double v)
    {
        if (std::abs (v) < 0.005) return juce::String ("Centre");
        return juce::String (v < 0.0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100.0));
    };
    const auto hertz = [] (double v)
    {
        return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    };
    sliders[lowCut].textFromValueFunction = [hertz] (double v) { return v <= 0.5 ? juce::String ("Off") : hertz (v); };
    sliders[highCut].textFromValueFunction = [hertz] (double v) { return v >= 19999.5 ? juce::String ("Off") : hertz (v); };
    for (auto& slider : sliders)
        slider.updateText();

    // The collapsed volume slider has no number box, so it shows its value as a tooltip.
    sliders[volume].onValueChange = [this] { sliders[volume].setTooltip ("Volume " + juce::String (sliders[volume].getValue(), 1) + " dB"); };
    sliders[volume].onValueChange();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void SlotCard::setContent (const juce::String& fileName, bool isMissing)
{
    name = fileName;
    missing = isMissing;
    soloButton.setEnabled (! missing);
    muteButton.setEnabled (! missing);
    repaint();
}

void SlotCard::setExpanded (bool shouldBeExpanded)
{
    expanded = shouldBeExpanded;
    resized();
    repaint();
}

void SlotCard::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    const auto colour = theme::slotColour (slotIndex);
    g.setColour (expanded ? theme::raised : theme::panel);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (expanded ? colour.withAlpha (0.9f) : theme::line);
    g.drawRoundedRectangle (area, 10.0f, expanded ? 1.6f : 1.0f);

    // A narrow colour rail links each card to its marker in the spatial field.
    g.setColour (missing ? theme::warning : colour.withAlpha (expanded ? 1.0f : 0.72f));
    g.fillRoundedRectangle (2.0f, 7.0f, 3.0f, getHeight() - 14.0f, 1.5f);

    g.setColour (missing ? theme::warning : colour);
    g.fillEllipse (10.0f, 8.0f, 20.0f, 20.0f);
    g.setColour (theme::background);
    g.setFont (theme::font (12.0f, true));
    g.drawText (juce::String (slotIndex + 1), 10, 8, 20, 20, juce::Justification::centred);

    // Collapsed cards keep the volume slider on the title line.
    const auto right = expanded ? soloButton.getX() : sliders[volume].getX();
    g.setColour (missing ? theme::warning : theme::foreground);
    g.setFont (theme::font (13.0f, true));
    g.drawText ((missing ? "Missing: " : "") + name, 38, 6, juce::jmax (0, right - 42), 24,
                juce::Justification::centredLeft, true);
}

void SlotCard::resized()
{
    auto area = getLocalBounds().reduced (8, 0);
    auto title = area.removeFromTop (collapsedHeight).reduced (0, 6);
    muteButton.setBounds (title.removeFromRight (26));
    title.removeFromRight (4);
    soloButton.setBounds (title.removeFromRight (26));
    title.removeFromRight (6);

    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        sliders[i].setVisible (expanded || i == volume);
        captions[i].setVisible (expanded);
    }
    for (auto* button : { &phaseButton, &replaceButton, &removeButton })
        button->setVisible (expanded);

    if (! expanded)
    {
        sliders[volume].setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sliders[volume].setBounds (title.removeFromRight (88));
        return;
    }

    sliders[volume].setTextBoxStyle (juce::Slider::TextBoxRight, true, 62, 20);
    sliders[volume].updateText();

    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        auto row = area.removeFromTop (21);
        captions[i].setBounds (row.removeFromLeft (62));
        sliders[i].setBounds (row);
    }
    area.removeFromTop (3);
    auto actions = area.removeFromTop (22);
    phaseButton.setBounds (actions.removeFromLeft (40));
    removeButton.setBounds (actions.removeFromRight (40));
    actions.removeFromRight (6);
    replaceButton.setBounds (actions.removeFromRight (76));
}

void SlotCard::mouseUp (const juce::MouseEvent& event)
{
    if (! event.mouseWasDraggedSinceMouseDown() && onSelect)
        onSelect();
}
} // namespace cabmicir
