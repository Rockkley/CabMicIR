#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"
#include <array>
#include <functional>

namespace cabmicir
{
/** One IR: name, Replace, S and M on the first line; four knobs and two icons on the second. */
class SlotCard final : public juce::Component
{
public:
    static constexpr int height = 72, knobCount = 4;
    /** Horizontal range of a knob column, shared with the column headings above the list. */
    static juce::Range<int> columnRange (int cardWidth, int column) noexcept;

    SlotCard (int slot, juce::AudioProcessorValueTreeState& state);

    void setContent (const juce::String& fileName, bool isMissing);
    void setSelected (bool shouldBeSelected);
    /** While the position sets the pan, the pan knob only displays that value. */
    void setAutomaticPan (bool automatic, float pan);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void()> onSelect, onReplace, onRemove;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    enum { volume, pan, lowCut, highCut };

    const int slotIndex;
    bool selected = false, missing = false;
    juce::String name;
    juce::TextButton soloButton { "S" }, muteButton { "M" }, replaceButton { "Replace" };
    juce::TextButton phaseButton, removeButton;
    std::array<juce::Slider, knobCount> knobs;
    juce::Slider automaticPan;
    std::array<std::unique_ptr<SliderAttachment>, knobCount> sliderAttachments;
    std::array<std::unique_ptr<ButtonAttachment>, 3> buttonAttachments;
};
} // namespace cabmicir
