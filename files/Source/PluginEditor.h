#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Analysis/AnalysisWorker.h"
#include "GUI/CabinetView.h"
#include "GUI/PhasePanel.h"
#include "GUI/ResponseGraph.h"
#include "GUI/SlotRow.h"
#include "PluginProcessor.h"
#include <array>
#include <memory>

class CabMicIRAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor);
    ~CabMicIRAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int slotCount = CabMicIRAudioProcessor::slotCount;

    void timerCallback() override;
    void chooseIRForSlot (int slot);
    void removeSlot (int slot);
    void exportBlend();
    void distributeImpulsePoints (bool random);
    void refreshSlots();
    void refreshBlend (bool force);
    int findFreeSlot() const;
    void showStatus (const juce::String& message);

    CabMicIRAudioProcessor& audioProcessor;
    juce::SharedResourcePointer<cabmicir::EditorLookAndFeels> looks;
    juce::TooltipWindow tooltips { this };
    cabmicir::CabinetView cabinetView;
    cabmicir::ResponseGraph responseGraph;
    cabmicir::PhasePanel phasePanel;

    juce::Label titleLabel, statusLabel, slotHeading, wetLabel, outputLabel, maximumDelayLabel;
    juce::TextButton addIRButton { "Add IR" }, randomizeButton { "Randomize" }, evenlySpaceButton { "Evenly space" };
    juce::TextButton distanceGainButton, distanceDelayButton, namesButton, levelsButton, graphButton { "EQ" };
    juce::TextButton compareAButton { "A" }, compareBButton { "B" }, exportButton { "Export WAV" };
    juce::TextButton alignButton { "Align IR onsets" };
    std::array<juce::TextButton, 3> scaleButtons { juce::TextButton ("50%"), juce::TextButton ("75%"),
                                                   juce::TextButton ("100%") };
    juce::Slider wetSlider, outputSlider, maximumDelaySlider;
    std::array<std::unique_ptr<cabmicir::SlotRow>, slotCount> rows;

    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 3> sliderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 3> buttonAttachments;
    std::unique_ptr<juce::FileChooser> fileChooser;

    std::array<CabMicIRAudioProcessor::SlotInfo, slotCount> slots {};
    std::uint32_t shownRevision = 0;
    cabmicir::BlendControls shownControls;
    double shownTolerance = 0.0, shownSampleRate = 0.0;
    int selectedSlot = -1;
    float levelAnimationPhase = 0.0f;
    cabmicir::AnalysisWorker worker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessorEditor)
};
