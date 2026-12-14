#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "GUI/CabinetView.h"
#include <array>
#include <memory>
#include <vector>

class CabMicIRAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor);
    ~CabMicIRAudioProcessorEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void chooseIRFiles (int micIndex);
    void refreshIRList (int micIndex);
    void loadIRFiles (int micIndex, const juce::Array<juce::File>& files);
    void applyInterpolatedWeights (int micIndex);
    void addSlider (juce::Slider& slider, juce::Label& label, const juce::String& text);

    CabMicIRAudioProcessor& audioProcessor;
    cabmicir::CabinetView cabinetView;
    juce::Label titleLabel, statusLabel;
    juce::TextButton loadAButton { "Load IRs A" }, loadBButton { "Load IRs B" };
    juce::TextButton clearAButton { "Clear A" }, clearBButton { "Clear B" };
    juce::ToggleButton enableAButton { "Mic A" }, enableBButton { "Mic B" }, bypassButton { "Bypass" }, depthAButton { "Depth delay A" }, depthBButton { "Depth delay B" }, polarityAButton { "Invert A" }, polarityBButton { "Invert B" };
    juce::Slider gainASlider, gainBSlider, panASlider, panBSlider, depthASlider, depthBSlider, delayASlider, delayBSlider, dryWetSlider, outputSlider;
    juce::Label gainALabel, gainBLabel, panALabel, panBLabel, depthALabel, depthBLabel, delayALabel, delayBLabel, dryWetLabel, outputLabel, irListALabel, irListBLabel;
    std::array<std::vector<std::unique_ptr<juce::Label>>, 2> irRowLabels;
    std::array<std::vector<std::unique_ptr<juce::Slider>>, 2> irWeightSliders;
    std::array<std::vector<cabmicir::WeightedImpulseResponse>, 2> loadedResponses;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 10> sliderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 7> buttonAttachments;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::AudioFormatManager formatManager;
    std::array<std::vector<juce::String>, 2> loadedFileNames;
    std::array<std::vector<juce::String>, 2> loadedFilePaths;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessorEditor)
};
