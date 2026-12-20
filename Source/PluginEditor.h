#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "GUI/CabinetView.h"
#include <array>
#include <memory>

class CabMicIRAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor);
    ~CabMicIRAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    static constexpr int slotCount = 8;
    static constexpr const char* emptySlotPath = "__CABMICIR_EMPTY_SLOT__";

    void chooseIRForSlot (int slot);
    void chooseIRForNextSlot();
    void loadIRIntoSlot (int slot, const juce::File& file);
    void rebuildImpulseSet();
    void applyPositionBlend();
    void refreshSlotList();
    void addSlider (juce::Slider& slider, juce::Label& label, const juce::String& caption);
    int findFreeSlot() const;
    void storeSlotMetadata();

    CabMicIRAudioProcessor& audioProcessor;
    cabmicir::CabinetView cabinetView;

    juce::Label titleLabel, statusLabel, slotHeading, wetLabel, outputLabel;
    juce::TextButton addIRButton { "Add IR" };
    juce::TextButton enableMicButton { "Mic enabled" }, bypassButton { "Bypass" };
    juce::Slider wetSlider, outputSlider;

    std::array<juce::Label, slotCount> slotLabels;
    std::array<juce::TextButton, slotCount> loadButtons;
    std::array<juce::TextButton, slotCount> clearButtons;
    std::array<std::unique_ptr<cabmicir::WeightedImpulseResponse>, slotCount> slotResponses;
    std::array<juce::String, slotCount> slotNames {};
    std::array<juce::String, slotCount> slotPaths {};
    std::array<float, slotCount> slotAngles {};
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 2> sliderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 2> buttonAttachments;
    std::unique_ptr<juce::FileChooser> fileChooser;

    int selectedSlot = -1;
    float lastMicX = 50.0f;
    float lastMicY = 50.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessorEditor)
};
