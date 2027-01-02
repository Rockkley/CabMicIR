#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LookAndFeel.h"
#include <array>
#include <functional>

namespace cabmicir
{
/** The blend field: IRs sit on the rim, the microphone moves inside. */
class CabinetView final : public juce::Component
{
public:
    struct Slot
    {
        juce::String name;
        bool loaded = false, solo = false, mute = false, inverted = false, showDelay = false;
        float angleDegrees = 0.0f, share = 0.0f, gainDb = 0.0f, delayMs = 0.0f;
        bool operator== (const Slot&) const = default;
    };
    struct PhasePoint
    {
        juce::Point<float> position;       // unit circle coordinates
        float deviationDegrees = 0.0f;
    };

    explicit CabinetView (juce::AudioProcessorValueTreeState& state);

    void setSlot (int index, const Slot& value);
    void setSelectedSlot (int slot);
    /** Marks the left and right sides while IR positions set the pan. */
    void setStereoSides (bool shown);
    void setPhasePoints (std::vector<PhasePoint> points, int chosen);
    void setNamesVisible (bool visible, bool animate = true);
    void setLevelsVisible (bool visible, bool animate = true);
    void setSlotLevel (int slot, float level);
    /** One UI frame: advances the fades and the waves. */
    void animate (float wavePhase);

    std::function<void (int)> onSlotClicked, onPhasePointClicked;
    std::function<void (int, float)> onSlotMoved;
    std::function<void()> onMicMoved;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    juce::Point<float> fieldCentre() const;
    float fieldRadius() const;
    juce::Point<float> slotPoint (int slot) const;
    juce::Point<float> micPoint() const;
    int slotAt (juce::Point<float>) const;
    int phasePointAt (juce::Point<float>) const;
    void toggleParameter (const juce::String& id);
    void moveMic (juce::Point<float>);
    void paintWave (juce::Graphics&, int slot) const;
    juce::String infoText (int slot) const;
    /** One rectangle per loaded slot, chosen so that labels do not cover each other. */
    std::array<juce::Rectangle<float>, 8> placeLabels() const;
    void paintLabel (juce::Graphics&, int slot, juce::Rectangle<float> block) const;
    void paintMic (juce::Graphics&) const;
    void paintBubble (juce::Graphics&, juce::Point<float> anchor, const juce::String& title,
                      const juce::String& detail, juce::Colour) const;

    juce::AudioProcessorValueTreeState& parameters;
    std::array<Slot, 8> slots {};
    std::array<float, 8> levels {};
    std::vector<PhasePoint> phasePoints;
    float namesOpacity = 1.0f, namesTarget = 1.0f, levelsOpacity = 1.0f, levelsTarget = 1.0f;
    float animation = 0.0f;
    int selected = -1, hoveredSlot = -1, hoveredPoint = -1, chosenPoint = -1;
    int draggingSlot = -1;
    bool draggingMic = false, stereoSides = false;
    juce::Point<float> dragOffset;
};
} // namespace cabmicir
