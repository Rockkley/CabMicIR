#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace cabmicir
{
/** Shared 2D speaker/IR field with eight movable IR anchors and one microphone marker. */
class CabinetView final : public juce::Component
{
public:
    explicit CabinetView (juce::AudioProcessorValueTreeState& state);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void setSlotClickCallback (std::function<void (int)> callback) { onSlotClicked = std::move (callback); }
    void setSlotMoveCallback (std::function<void (int, float)> callback) { onSlotMoved = std::move (callback); }
    void setMicMoveCallback (std::function<void (int)> callback) { onMicMoved = std::move (callback); }
    void setSlotName (int slot, const juce::String& name);
    void setSlotWeight (int slot, float weight, int microphoneIndex = 0);
    void setSlotAngle (int slot, float angleDegrees);
    void setSlotState (int slot, bool solo, bool mute, bool phaseInverted = false);
    void setSlotDistanceInfo (int slot, int microphoneIndex, float gainDb, float delayMs);
    void setSelectedSlot (int slot);
    void setNamesVisible (bool visible);
    void setLevelsVisible (bool visible);
    void setSlotLevel (int slot, float level);
    void setPhaseAlignmentPoints (const std::array<juce::Point<float>, 10>& points, int count);
    void setLevelAnimationPhase (float phase);
    void advanceViewModeAnimations();

private:
    juce::Point<float> fieldCentre() const;
    float fieldRadius() const;
    juce::Point<float> slotPoint (int slot) const;
    juce::Point<float> micPoint (int microphoneIndex) const;
    void setParameter (const juce::String& id, float value);
    void updateMicFromPoint (int microphoneIndex, juce::Point<float> point);
    void updateSlotFromPoint (int slot, juce::Point<float> point);
    void drawMicrophone (juce::Graphics& g, juce::Point<float> anchor, int microphoneIndex) const;

    juce::AudioProcessorValueTreeState& parameters;
    std::array<juce::String, 8> slotNames {};
    std::array<std::array<float, 8>, 2> slotWeights {};
    std::array<std::array<float, 8>, 2> slotGainDb {};
    std::array<std::array<float, 8>, 2> slotDelayMs {};
    std::array<float, 8> slotAngles {};
    std::array<bool, 8> slotSolo {};
    std::array<bool, 8> slotMute {};
    std::array<bool, 8> slotPhaseInverted {};
    std::array<float, 8> slotLevels {};
    std::array<juce::Point<float>, 10> phaseAlignmentPoints {};
    int phaseAlignmentPointCount = 0;
    bool namesVisible = true;
    bool levelsVisible = true;
    float namesOpacity = 1.0f, levelsOpacity = 1.0f;
    float namesTargetOpacity = 1.0f, levelsTargetOpacity = 1.0f;
    float levelAnimationPhase = 0.0f;
    int hoveredSlot = -1;
    juce::Point<float> hoverPosition;
    int selectedSlot = -1;
    int draggingSlot = -1;
    int draggingMic = -1;
    juce::Point<float> dragOffset;
    std::function<void (int)> onSlotClicked;
    std::function<void (int, float)> onSlotMoved;
    std::function<void (int)> onMicMoved;
};
} // namespace cabmicir
