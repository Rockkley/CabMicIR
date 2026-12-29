#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"
#include <array>
#include <functional>

namespace cabmicir
{
/** Controls of one IR slot in the right-hand panel. */
class SlotRow final : public juce::Component
{
public:
    static constexpr int height = 67;

    SlotRow (int slot, juce::AudioProcessorValueTreeState& state);

    void setContent (const juce::String& name, bool loaded, bool hasPath);
    void resized() override;

    std::function<void()> onReplace, onRemove;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    juce::SharedResourcePointer<EditorLookAndFeels> looks;   // declared first: destroyed last
    const int slotIndex;
    juce::Label label;
    juce::TextButton replaceButton, removeButton, soloButton, muteButton, phaseButton;
    juce::Slider pan;
    std::array<juce::Slider, 3> knobs;                        // volume, low-pass, high-pass
    std::array<juce::Label, 3> captions;
    std::array<std::unique_ptr<SliderAttachment>, 4> sliderAttachments;
    std::array<std::unique_ptr<ButtonAttachment>, 3> buttonAttachments;
};
} // namespace cabmicir
