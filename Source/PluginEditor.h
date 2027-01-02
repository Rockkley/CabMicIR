#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Analysis/AnalysisWorker.h"
#include "GUI/CabinetView.h"
#include "GUI/PhasePanel.h"
#include "GUI/ResponseGraph.h"
#include "GUI/SlotCard.h"
#include "PluginProcessor.h"
#include <array>
#include <memory>

class CabMicIRAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor);
    ~CabMicIRAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int slotCount = CabMicIRAudioProcessor::slotCount;

    void timerCallback() override;
    void selectSlot (int slot);
    void chooseIRForSlot (int slot);
    void removeSlot (int slot);
    void exportBlend();
    void distributeImpulsePoints (bool random);
    void refreshSlots();
    void refreshBlend (bool force);
    void moveMicTo (const cabmicir::PhaseAlignmentAnalyzer::Point& point);
    void showPhasePoints();
    void layoutCards();
    void saveUiState();
    int findFreeSlot() const;
    void showStatus (const juce::String& message);

    CabMicIRAudioProcessor& audioProcessor;
    cabmicir::EditorLookAndFeel look;                  // declared before everything that uses it
    juce::TooltipWindow tooltips { this };
    cabmicir::CabinetView cabinetView;
    cabmicir::ResponseGraph responseGraph;
    cabmicir::PhasePanel phasePanel;

    juce::Label titleLabel, statusLabel, slotHeading, wetLabel, outputLabel, maximumDelayLabel,
                delayHeading, phaseHeading;
    std::array<juce::Label, cabmicir::SlotCard::knobCount> columnHeadings;
    juce::Viewport cardViewport;
    juce::Component cardList;
    juce::TextButton addIRButton { "+  Add IR" }, randomizeButton { "Shuffle" }, evenlySpaceButton { "Spread" };
    juce::TextButton distanceGainButton { "Distance sets level" }, distanceDelayButton { "Distance sets delay" };
    juce::TextButton namesButton { "Names" }, levelsButton { "Levels" }, graphButton { "Graph" };
    juce::TextButton compareAButton { "A" }, compareBButton { "B" }, exportButton { "Export WAV" };
    juce::TextButton alignButton { "Align IR onsets" }, positionPanButton { "Position sets pan" };
    juce::ComboBox scaleBox;
    juce::Slider wetSlider, outputSlider, maximumDelaySlider;
    std::array<std::unique_ptr<cabmicir::SlotCard>, slotCount> cards;
    juce::Rectangle<int> delayArea, phaseArea;

    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 3> sliderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 4> buttonAttachments;
    std::unique_ptr<juce::FileChooser> fileChooser;

    std::array<CabMicIRAudioProcessor::SlotInfo, slotCount> slots {};
    std::vector<cabmicir::CabinetView::PhasePoint> phasePoints;
    std::uint32_t shownRevision = 0, statusTime = 0;
    cabmicir::BlendControls shownControls;
    double shownTolerance = 0.0, shownSampleRate = 0.0;
    int selectedSlot = -1;
    float animationPhase = 0.0f;
    bool restoringUi = true;
    cabmicir::AnalysisWorker worker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessorEditor)
};
