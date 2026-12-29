#include "SlotRow.h"
#include "../Parameters.h"

namespace cabmicir
{
SlotRow::SlotRow (int slot, juce::AudioProcessorValueTreeState& state) : slotIndex (slot)
{
    label.setFont (juce::Font (juce::FontOptions (11.0f)));
    label.setColour (juce::Label::textColourId, theme::foreground);
    label.setColour (juce::Label::backgroundColourId, juce::Colour (0xff242c34));
    label.setOpaque (true);
    addAndMakeVisible (label);

    const auto icon = [this] (juce::TextButton& button, const char* id, const juce::String& tip)
    {
        button.setComponentID (id);
        button.setLookAndFeel (&looks->icons);
        button.setTooltip (tip);
        styleButton (button);
        addAndMakeVisible (button);
    };
    icon (replaceButton, "replace", "Replace / load impulse response");
    icon (removeButton, "delete", "Remove this impulse response");
    icon (soloButton, "solo", "Solo this impulse response (S)");
    icon (muteButton, "mute", "Mute this impulse response (M)");
    icon (phaseButton, "phase", "Invert phase of this IR only");
    replaceButton.onClick = [this] { if (onReplace) onReplace(); };
    removeButton.onClick = [this] { if (onRemove) onRemove(); };

    const std::array<std::pair<juce::TextButton*, const char*>, 3> toggles {{
        { &soloButton, "Solo" }, { &muteButton, "Mute" }, { &phaseButton, "Phase" } }};
    for (std::size_t i = 0; i < toggles.size(); ++i)
    {
        toggles[i].first->setClickingTogglesState (true);
        buttonAttachments[i] = std::make_unique<ButtonAttachment> (
            state, slotParameterId (slotIndex, toggles[i].second), *toggles[i].first);
    }

    pan.setSliderStyle (juce::Slider::LinearHorizontal);
    pan.setLookAndFeel (&looks->pan);
    pan.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 22);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.setColour (juce::Slider::textBoxTextColourId, theme::foreground);
    pan.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
    pan.setTooltip ("IR " + juce::String (slot + 1) + " pan: drag from centre toward L/R; double-click to centre");
    addAndMakeVisible (pan);
    sliderAttachments[0] = std::make_unique<SliderAttachment> (state, slotParameterId (slot, "Pan"), pan);

    // Set after the attachment, which installs the parameter's own "0.000" formatting.
    pan.textFromValueFunction = [] (double value)
    {
        if (std::abs (value) < 0.0005) return juce::String ("C");
        const auto amount = juce::jmax (1, juce::roundToInt (std::abs (value) * 100.0));
        return juce::String (value < 0.0 ? "L" : "R") + juce::String (amount);
    };
    pan.valueFromTextFunction = [] (const juce::String& text)
    {
        const auto value = text.trim().toUpperCase();
        if (value == "C") return 0.0;
        const auto number = value.retainCharacters ("0123456789").getDoubleValue() / 100.0;
        return juce::jlimit (-1.0, 1.0, value.startsWith ("L") ? -number : number);
    };
    pan.updateText();

    const std::array<const char*, 3> suffixes { "VolumeDb", "LowPassHz", "HighPassHz" };
    const std::array<const char*, 3> titles { "VOLUME", "LOW-PASS", "HIGH-PASS" };
    const std::array<const char*, 3> units { " dB", " Hz", " Hz" };
    const std::array<const char*, 3> tips { "IR volume: -24 to +12 dB", "IR low-pass cutoff (20 kHz: off)",
                                            "IR high-pass cutoff (0 Hz: off)" };
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        auto& knob = knobs[i];
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 11);
        knob.setMouseDragSensitivity (180);
        knob.setColour (juce::Slider::rotarySliderFillColourId, theme::accent);
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff53616e));
        knob.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
        knob.setColour (juce::Slider::textBoxTextColourId, theme::foreground);
        knob.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
        knob.setLookAndFeel (&looks->pan);
        knob.setTooltip (tips[i]);
        knob.setTextValueSuffix (units[i]);
        addAndMakeVisible (knob);
        sliderAttachments[i + 1] = std::make_unique<SliderAttachment> (state, slotParameterId (slot, suffixes[i]), knob);

        captions[i].setText (titles[i], juce::dontSendNotification);
        captions[i].setFont (juce::Font (juce::FontOptions (8.0f, juce::Font::bold)));
        captions[i].setColour (juce::Label::textColourId, theme::muted);
        captions[i].setJustificationType (juce::Justification::centred);
        addAndMakeVisible (captions[i]);
    }
}

void SlotRow::setContent (const juce::String& name, bool loaded, bool hasPath)
{
    label.setText (juce::String (slotIndex + 1) + juce::String::fromUTF8 ("  ·  ") + name,
                   juce::dontSendNotification);
    removeButton.setEnabled (hasPath);
    soloButton.setEnabled (loaded);
    muteButton.setEnabled (loaded);
}

void SlotRow::resized()
{
    auto area = getLocalBounds();
    auto titleRow = area.removeFromTop (23).reduced (1, 1);
    for (auto* button : { &removeButton, &replaceButton, &phaseButton, &muteButton, &soloButton })
        button->setBounds (titleRow.removeFromRight (25).reduced (1, 1));
    pan.setBounds (titleRow.removeFromRight (94).reduced (1, 1));
    label.setBounds (titleRow.reduced (2, 0));

    auto controls = area.reduced (1, 0);
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        auto cell = controls.removeFromLeft (88).reduced (2, 0);
        captions[i].setBounds (cell.removeFromTop (10));
        knobs[i].setBounds (cell);
    }
}
} // namespace cabmicir
