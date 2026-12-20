#pragma once
#include "PluginProcessor.h"
#include "GUI/CabinetView.h"
#include <juce_gui_extra/juce_gui_extra.h>

class CabMicIREditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit CabMicIREditor(CabMicIRAudioProcessor& processor);
    ~CabMicIREditor() override = default;
    void paint(juce::Graphics& graphics) override;
    void resized() override;
    void timerCallback() override;
private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    void setupSlider(juce::Slider& slider, const juce::String& suffix);
    void chooseIRFiles(int micIndex);
    void layoutMicPanel(juce::Rectangle<int> bounds, int micIndex);

    CabMicIRAudioProcessor& processor_;
    juce::Label titleLabel_, subtitleLabel_, micAInfo_, micBInfo_, footerHint_;
    juce::TextButton loadMicAButton_ { "LOAD IR SET" }, loadMicBButton_ { "LOAD IR SET" };
    juce::ToggleButton micAEnabled_ { "MIC A" }, micBEnabled_ { "MIC B" };
    juce::ToggleButton micAPhase_ { "Ø POLARITY" }, micBPhase_ { "Ø POLARITY" };

    juce::Slider micALevel_, micAPan_, micADelay_, micBLevel_, micBPan_, micBDelay_, mix_, output_;
    juce::Label micALevelLabel_, micAPanLabel_, micADelayLabel_;
    juce::Label micBLevelLabel_, micBPanLabel_, micBDelayLabel_, mixLabel_, outputLabel_;
    CabinetView cabinetView_;

    std::unique_ptr<SliderAttachment> micALevelAttachment_, micAPanAttachment_, micADelayAttachment_;
    std::unique_ptr<SliderAttachment> micBLevelAttachment_, micBPanAttachment_, micBDelayAttachment_;
    std::unique_ptr<SliderAttachment> mixAttachment_, outputAttachment_;
    std::unique_ptr<ButtonAttachment> micAEnabledAttachment_, micBEnabledAttachment_;
    std::unique_ptr<ButtonAttachment> micAPhaseAttachment_, micBPhaseAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabMicIREditor)
};
