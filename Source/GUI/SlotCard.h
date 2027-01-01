#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"
#include <array>
#include <functional>

namespace cabmicir
{
/** One IR in the list: a single line, or all its controls when selected. */
class SlotCard final : public juce::Component
{
public:
    static constexpr int collapsedHeight = 36, expandedHeight = 148;

    SlotCard (int slot, juce::AudioProcessorValueTreeState& state);

    void setContent (const juce::String& fileName, bool isMissing);
    void setExpanded (bool shouldBeExpanded);
    bool isExpanded() const noexcept { return expanded; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onSelect, onReplace, onRemove;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    enum { volume, pan, lowCut, highCut, sliderCount };

    const int slotIndex;
    bool expanded = false, missing = false;
    juce::String name;
    juce::TextButton soloButton { "S" }, muteButton { "M" };
    juce::TextButton phaseButton { "Invert phase" }, replaceButton { "Replace" }, removeButton { "Remove" };
    std::array<juce::Slider, sliderCount> sliders;
    std::array<juce::Label, sliderCount> captions;
    std::array<std::unique_ptr<SliderAttachment>, sliderCount> sliderAttachments;
    std::array<std::unique_ptr<ButtonAttachment>, 3> buttonAttachments;
};
} // namespace cabmicir
