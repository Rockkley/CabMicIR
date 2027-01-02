#include "SlotCard.h"
#include "../Parameters.h"

namespace cabmicir
{
namespace
{
constexpr int padding = 8, actionWidth = 28;

juce::String panText (double v)
{
    if (std::abs (v) < 0.005) return "C";
    return juce::String (v < 0.0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100.0));
}

juce::String hertzText (double v)
{
    return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}
}

juce::Range<int> SlotCard::columnRange (int cardWidth, int column) noexcept
{
    const auto usable = cardWidth - 2 * padding - actionWidth - 4;
    return { padding + usable * column / knobCount, padding + usable * (column + 1) / knobCount };
}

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
    replaceButton.setTooltip ("Load another WAV into this slot");
    for (auto* button : { &replaceButton, &removeButton })
        addAndMakeVisible (button);
    replaceButton.onClick = [this] { if (onReplace) onReplace(); };
    removeButton.onClick = [this] { if (onRemove) onRemove(); };

    const auto prepare = [this, slot] (juce::Slider& knob)
    {
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 70, 13);
        knob.setColour (juce::Slider::rotarySliderFillColourId, theme::slotColour (slot));
        addAndMakeVisible (knob);
    };

    // "Low cut" removes lows (the high-pass), "High cut" removes highs (the low-pass).
    const std::array<const char*, knobCount> suffixes { "VolumeDb", "Pan", "HighPassHz", "LowPassHz" };
    const std::array<const char*, knobCount> tips { "Volume", "Pan", "Low cut", "High cut" };
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        prepare (knobs[i]);
        knobs[i].setTooltip (tips[i]);
        sliderAttachments[i] = std::make_unique<SliderAttachment> (state, slotParameterId (slot, suffixes[i]), knobs[i]);
        knobs[i].setDoubleClickReturnValue (true, i == highCut ? 20000.0 : 0.0);
    }
    // Set after the attachments, which install the parameters' own number formats.
    knobs[volume].textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
    knobs[pan].textFromValueFunction = panText;
    knobs[lowCut].textFromValueFunction = [] (double v) { return v <= 0.5 ? juce::String ("Off") : hertzText (v); };
    knobs[highCut].textFromValueFunction = [] (double v) { return v >= 19999.5 ? juce::String ("Off") : hertzText (v); };
    for (auto& knob : knobs)
        knob.updateText();

    prepare (automaticPan);
    automaticPan.setRange (-1.0, 1.0);
    automaticPan.textFromValueFunction = panText;
    automaticPan.setEnabled (false);
    automaticPan.setVisible (false);
    automaticPan.setTooltip ("Pan is set by the IR's position on the field");

    // Touching any control of a card also selects it (wave and graph highlight).
    addMouseListener (this, true);
}

void SlotCard::setContent (const juce::String& fileName, bool isMissing)
{
    name = fileName;
    missing = isMissing;
    soloButton.setEnabled (! missing);
    muteButton.setEnabled (! missing);
    repaint();
}

void SlotCard::setSelected (bool shouldBeSelected)
{
    if (selected == shouldBeSelected) return;
    selected = shouldBeSelected;
    repaint();
}

void SlotCard::setAutomaticPan (bool automatic, float value)
{
    knobs[pan].setVisible (! automatic);
    automaticPan.setVisible (automatic);
    automaticPan.setValue (value, juce::dontSendNotification);
    automaticPan.updateText();
}

void SlotCard::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    const auto colour = theme::slotColour (slotIndex);
    g.setColour (selected ? theme::raised.darker (0.15f) : theme::panel);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (selected ? colour : theme::line);
    g.drawRoundedRectangle (area, 8.0f, selected ? 1.5f : 1.0f);

    g.setColour (missing ? theme::warning : colour);
    g.fillEllipse (8.0f, 6.0f, 18.0f, 18.0f);
    g.setColour (theme::background);
    g.setFont (theme::font (11.5f, true));
    g.drawText (juce::String (slotIndex + 1), 8, 6, 18, 18, juce::Justification::centred);
    g.setColour (missing ? theme::warning : theme::foreground);
    g.setFont (theme::font (13.0f, true));
    g.drawText ((missing ? "Missing: " : "") + name, 32, 3, juce::jmax (0, replaceButton.getX() - 38), 24,
                juce::Justification::centredLeft, true);
}

void SlotCard::resized()
{
    auto area = getLocalBounds().reduced (padding, 0);
    auto title = area.removeFromTop (28).reduced (0, 4);
    muteButton.setBounds (title.removeFromRight (actionWidth));
    title.removeFromRight (4);
    soloButton.setBounds (title.removeFromRight (actionWidth));
    title.removeFromRight (6);
    replaceButton.setBounds (title.removeFromRight (62));

    auto actions = getLocalBounds().withTrimmedTop (29).withTrimmedBottom (3)
                       .removeFromRight (padding + actionWidth).withTrimmedRight (padding);
    phaseButton.setBounds (actions.removeFromTop (actions.getHeight() / 2).reduced (0, 1));
    removeButton.setBounds (actions.reduced (0, 1));

    for (int i = 0; i < knobCount; ++i)
    {
        const auto column = columnRange (getWidth(), i);
        const juce::Rectangle<int> bounds (column.getStart(), 27, column.getLength(), 43);
        knobs[static_cast<std::size_t> (i)].setBounds (bounds);
        if (i == pan)
            automaticPan.setBounds (bounds);
    }
}

void SlotCard::mouseDown (const juce::MouseEvent&)
{
    if (onSelect)
        onSelect();
}
} // namespace cabmicir
