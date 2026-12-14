#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <utility>

namespace cabmicir
{
/** Top-down cabinet sketch with two draggable microphone markers. */
class CabinetView final : public juce::Component
{
public:
    explicit CabinetView (juce::AudioProcessorValueTreeState& state);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setPositionChangedCallback (std::function<void (int)> callback) { onPositionChanged = std::move (callback); }

private:
    juce::Point<float> pointForMic (int index) const;
    void updateMicFromPoint (int index, juce::Point<float> point);
    juce::Rectangle<float> cabinetArea() const;
    juce::AudioProcessorValueTreeState& parameters;
    int draggingMic = -1;
    std::function<void (int)> onPositionChanged;
};
} // namespace cabmicir
