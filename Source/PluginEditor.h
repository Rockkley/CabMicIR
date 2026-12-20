#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "GUI/CabinetView.h"
#include <array>
#include <memory>

class CabMicIRAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor);
    ~CabMicIRAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int slotCount = 7;
    void chooseIRForSlot (int slot);
    void loadIRIntoSlot (int slot, const juce::File& file);
    void rebuildImpulseSet();
    void applyPositionBlend();
    void refreshSlotList();
    int detectMicShape (const juce::String& filename) const;
    void updateMicShapeFromAuto();
    void addSlider (juce::Slider& slider, juce::Label& label, const juce::String& caption);

    CabMicIRAudioProcessor& audioProcessor;
    cabmicir::CabinetView cabinetView;

    juce::Label titleLabel, statusLabel, micModelLabel, xLabel, depthLabel, wetLabel, outputLabel;
    juce::ComboBox micModelBox;
    juce::TextButton enableMicButton { "Mic enabled" }, bypassButton { "Bypass" };
    juce::Slider xSlider, depthSlider, wetSlider, outputSlider;
    std::array<juce::Label, slotCount> slotLabels;
    std::array<juce::TextButton, slotCount> loadButtons;
    std::array<juce::TextButton, slotCount> clearButtons;
    std::array<std::unique_ptr<cabmicir::WeightedImpulseResponse>, slotCount> slotResponses;
    std::array<juce::String, slotCount> slotNames {};
    std::array<juce::String, slotCount> slotPaths {};
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> sliderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 2> buttonAttachments;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> micModelAttachment;

    int selectedSlot = -1;
    int autoMicShape = 0;
    bool autoMicSelection = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessorEditor)
};
