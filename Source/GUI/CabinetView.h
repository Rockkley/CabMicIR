#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace cabmicir
{
/** Circular IR field: up to eight movable IR anchors on the rim and one mic inside. */
class CabinetView final : public juce::Component
{
public:
    explicit CabinetView (juce::AudioProcessorValueTreeState& state);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setSlotClickCallback (std::function<void (int)> callback) { onSlotClicked = std::move (callback); }
    void setSlotMoveCallback (std::function<void (int, float)> callback) { onSlotMoved = std::move (callback); }
    void setMicMoveCallback (std::function<void()> callback) { onMicMoved = std::move (callback); }
    void setSlotName (int slot, const juce::String& name);
    void setSlotWeight (int slot, float weight);
    void setSlotAngle (int slot, float angleDegrees);
    void setSelectedSlot (int slot);

private:
    juce::Point<float> fieldCentre() const;
    float fieldRadius() const;
    juce::Point<float> slotPoint (int slot) const;
    juce::Point<float> micPoint() const;
    void setParameter (const juce::String& id, float value);
    void updateMicFromPoint (juce::Point<float> point);
    void updateSlotFromPoint (int slot, juce::Point<float> point);
    void drawMicrophone (juce::Graphics& g, juce::Point<float> anchor) const;

    juce::AudioProcessorValueTreeState& parameters;
    std::array<juce::String, 8> slotNames {};
    std::array<float, 8> slotWeights {};
    std::array<float, 8> slotAngles {};
    int selectedSlot = -1;
    int draggingSlot = -1;
    bool draggingMic = false;
    juce::Point<float> dragOffset;
    std::function<void (int)> onSlotClicked;
    std::function<void (int, float)> onSlotMoved;
    std::function<void()> onMicMoved;
};
} // namespace cabmicir
