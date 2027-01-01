#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../PhaseAlignmentAnalyzer.h"
#include "LookAndFeel.h"
#include <functional>

namespace cabmicir
{
/** Steps through the mic positions where the IRs are most in phase. */
class PhasePanel final : public juce::Component
{
public:
    using Points = std::array<PhaseAlignmentAnalyzer::Point, PhaseAlignmentAnalyzer::maximumPoints>;

    explicit PhasePanel (juce::AudioProcessorValueTreeState& state);

    void setPoints (const Points& newPoints, int newCount);
    /** Empty: the search applies. Otherwise the reason why it cannot run. */
    void setUnavailable (const juce::String& reason);
    void choose (int index);
    int getCount() const noexcept { return reason.isEmpty() ? count : 0; }
    int getChosen() const noexcept { return chosen; }
    void resized() override;

    std::function<void (const PhaseAlignmentAnalyzer::Point&)> onChoose;

private:
    void refresh();

    juce::TextButton previousButton { "<" }, nextButton { ">" };
    juce::Label position, caption;
    juce::Slider tolerance;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    Points points {};
    juce::String reason;
    int count = 0, chosen = -1;
};
} // namespace cabmicir
