#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../PhaseAlignmentAnalyzer.h"
#include "LookAndFeel.h"
#include <functional>

namespace cabmicir
{
/** Navigation through the positions found by the phase search. */
class PhasePanel final : public juce::Component
{
public:
    using Points = std::array<PhaseAlignmentAnalyzer::Point, PhaseAlignmentAnalyzer::maximumPoints>;

    explicit PhasePanel (juce::AudioProcessorValueTreeState& state);

    void setPoints (const Points& newPoints, int newCount);
    void resized() override;

    std::function<void (const PhaseAlignmentAnalyzer::Point&)> onChoose;

private:
    void choose (int index);
    void refresh();

    juce::SharedResourcePointer<EditorLookAndFeels> looks;
    juce::TextButton previousButton, nextButton, listButton;
    juce::Label caption;
    juce::Slider tolerance;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    Points points {};
    int count = 0, selected = 0;
};
} // namespace cabmicir
