#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace cabmicir
{
/** Isometric dual-speaker cabinet, seven IR positions and one draggable microphone. */
class CabinetView final : public juce::Component
{
public:
    explicit CabinetView (juce::AudioProcessorValueTreeState& state);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setSlotClickCallback (std::function<void (int)> callback) { onSlotClicked = std::move (callback); }
    void setSlotName (int slot, const juce::String& name);
    void setSlotWeight (int slot, float weight);
    void setMicModel (int model);
    void setSelectedSlot (int slot);

private:
    juce::Rectangle<float> cabinetFront() const;
    juce::Point<float> slotPoint (int slot) const;
    juce::Point<float> micPoint() const;
    void setParameter (const juce::String& id, float value);
    void updateMicFromPoint (juce::Point<float> point);
    void drawMicrophone (juce::Graphics& g, juce::Point<float> anchor) const;

    juce::AudioProcessorValueTreeState& parameters;
    juce::Image cabinetImage;
    std::array<juce::Image, 7> micImages;
    std::array<juce::String, 7> slotNames {};
    std::array<float, 7> slotWeights {};
    int micModel = 0; // 0 unknown, 1 pencil dynamic, 2 ball dynamic, 3 large condenser, 4 pencil condenser, 5 ribbon, 6 broadcast
    int selectedSlot = -1;
    int draggingMic = false;
    juce::Point<float> dragOffset;
    std::function<void (int)> onSlotClicked;
};
} // namespace cabmicir
