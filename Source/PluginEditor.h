#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "GUI/CabinetView.h"
#include "PhaseAlignmentAnalyzer.h"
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
    void distributeImpulsePoints (bool random);
    void updatePhaseAlignment();
    void moveMicToPhaseCandidate (int index);
    void refreshPhaseCandidateControls();

    CabMicIRAudioProcessor& audioProcessor;
    cabmicir::CabinetView cabinetView;

    juce::Label titleLabel, statusLabel, slotHeading, wetLabel, outputLabel, phaseThresholdLabel;
    juce::TextButton previousPhaseButton { "Previous" }, nextPhaseButton { "Next" };
    juce::TextButton phaseCandidateList { "Choose position" };
    juce::Slider phaseThresholdSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> phaseThresholdAttachment;
    juce::TextButton addIRButton { "＋  Add IR" };
    juce::TextButton randomizeIRButton { "Randomize" }, evenlySpaceIRButton { "Evenly space" };
    juce::TextButton distanceGainButton { "Distance → Gain" }, distanceDelayButton { "Distance → Delay" };
    juce::TextButton namesButton { "Names" }, levelsButton { "Levels" };
    std::array<juce::TextButton, 3> scaleButtons { juce::TextButton ("50%"), juce::TextButton ("75%"), juce::TextButton ("100%") };
    juce::Slider wetSlider, outputSlider;
    float levelAnimationPhase = 0.0f;


    std::array<juce::Label, slotCount> slotLabels;
    std::array<juce::TextButton, slotCount> loadButtons;
    std::array<juce::TextButton, slotCount> clearButtons;
    std::array<juce::TextButton, slotCount> slotSoloButtons;
    std::array<juce::TextButton, slotCount> slotMuteButtons;
    std::array<juce::TextButton, slotCount> slotPhaseButtons;
    std::array<juce::Slider, slotCount> slotPanSliders;
    std::array<juce::Slider, slotCount> slotVolumeSliders, slotLowPassSliders, slotHighPassSliders;
    std::array<std::array<juce::Label, 3>, slotCount> slotFilterLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, slotCount> slotPanAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, slotCount> slotVolumeAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, slotCount> slotLowPassAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, slotCount> slotHighPassAttachments;
    std::array<std::unique_ptr<cabmicir::WeightedImpulseResponse>, slotCount> slotResponses;
    std::array<juce::String, slotCount> slotNames {};
    std::array<juce::String, slotCount> slotPaths {};
    std::array<float, slotCount> slotAngles {};
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 10> sliderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 2> distanceModeAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 24> slotStateAttachments;
    std::unique_ptr<juce::FileChooser> fileChooser;

    int selectedSlot = -1;
    std::array<float, 2> lastMicX { 50.0f, 72.0f };
    std::array<float, 2> lastMicY { 50.0f, 50.0f };
    std::array<float, 8> lastPhaseAngles {};
    std::array<float, 8> lastPhaseVolumeDb {};
    std::array<cabmicir::PhaseAlignmentAnalyzer::Point, 10> phaseCandidates {};
    int phaseCandidateCount = 0;
    int selectedPhaseCandidate = 0;
    std::array<bool, 8> lastPhaseInversions {};
    std::array<bool, 8> lastPhaseSolo {};
    std::array<bool, 8> lastPhaseMute {};
    int lastPhaseIRCount = -1;
    bool lastPhaseDelayEnabled = false;
    bool phaseAnalysisDirty = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessorEditor)
};
