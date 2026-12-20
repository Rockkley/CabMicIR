#include "PluginEditor.h"
#include <algorithm>

namespace {
const juce::Colour page { 0xff0b121a };
const juce::Colour panel { 0xff121e29 };
const juce::Colour edge { 0xff2a3d4d };
const juce::Colour text { 0xffe4edf2 };
const juce::Colour muted { 0xff91a6b4 };
const juce::Colour accentA { 0xff53d6c5 };
const juce::Colour accentB { 0xffffb35c };

void styleLabel(juce::Label& label, const juce::Colour& colour, float size, bool bold = false) {
    label.setColour(juce::Label::textColourId, colour);
    label.setFont(juce::Font(size, bold ? juce::Font::bold : juce::Font::plain));
}
void styleButton(juce::TextButton& button) {
    button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff203341));
    button.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff345060));
    button.setColour(juce::TextButton::textColourOffId, text);
    button.setColour(juce::TextButton::textColourOnId, text);
}
}

CabMicIREditor::CabMicIREditor(CabMicIRAudioProcessor& processor)
    : AudioProcessorEditor(&processor), processor_(processor) {
    setSize(1180, 760);
    setResizable(true, true);
    setResizeLimits(960, 680, 1480, 980);

    titleLabel_.setText("CABMICIR SPATIAL", juce::dontSendNotification);
    styleLabel(titleLabel_, text, 27.0f, true);
    addAndMakeVisible(titleLabel_);

    subtitleLabel_.setText("DUAL-MIC CABINET IR CONVOLUTION  /  2D POSITION + ACOUSTIC DEPTH",
                           juce::dontSendNotification);
    styleLabel(subtitleLabel_, muted, 11.0f, true);
    addAndMakeVisible(subtitleLabel_);

    styleButton(loadMicAButton_);
    styleButton(loadMicBButton_);
    addAndMakeVisible(loadMicAButton_);
    addAndMakeVisible(loadMicBButton_);

    micAEnabled_.setColour(juce::ToggleButton::textColourId, accentA);
    micBEnabled_.setColour(juce::ToggleButton::textColourId, accentB);
    micAPhase_.setColour(juce::ToggleButton::textColourId, accentA);
    micBPhase_.setColour(juce::ToggleButton::textColourId, accentB);
    addAndMakeVisible(micAEnabled_);
    addAndMakeVisible(micBEnabled_);
    addAndMakeVisible(micAPhase_);
    addAndMakeVisible(micBPhase_);

    setupSlider(micALevel_, " dB");
    setupSlider(micAPan_, "");
    setupSlider(micADelay_, " ms");
    setupSlider(micBLevel_, " dB");
    setupSlider(micBPan_, "");
    setupSlider(micBDelay_, " ms");
    setupSlider(mix_, " %");
    setupSlider(output_, " dB");
    addAndMakeVisible(micALevel_);
    addAndMakeVisible(micAPan_);
    addAndMakeVisible(micADelay_);
    addAndMakeVisible(micBLevel_);
    addAndMakeVisible(micBPan_);
    addAndMakeVisible(micBDelay_);
    addAndMakeVisible(mix_);
    addAndMakeVisible(output_);

    const auto setupControlLabel = [this](juce::Label& label, const juce::String& name) {
        label.setText(name, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        styleLabel(label, muted, 10.0f, true);
        addAndMakeVisible(label);
    };
    setupControlLabel(micALevelLabel_, "LEVEL");
    setupControlLabel(micAPanLabel_, "PAN");
    setupControlLabel(micADelayLabel_, "DELAY");
    setupControlLabel(micBLevelLabel_, "LEVEL");
    setupControlLabel(micBPanLabel_, "PAN");
    setupControlLabel(micBDelayLabel_, "DELAY");
    setupControlLabel(mixLabel_, "WET / DRY");
    setupControlLabel(outputLabel_, "OUTPUT");

    micAInfo_.setJustificationType(juce::Justification::centredLeft);
    micBInfo_.setJustificationType(juce::Justification::centredLeft);
    styleLabel(micAInfo_, muted, 10.5f);
    styleLabel(micBInfo_, muted, 10.5f);
    addAndMakeVisible(micAInfo_);
    addAndMakeVisible(micBInfo_);

    footerHint_.setText("Drag the A / B markers in the speaker field. Depth adds propagation delay; manual delay is independent.",
                        juce::dontSendNotification);
    footerHint_.setJustificationType(juce::Justification::centred);
    styleLabel(footerHint_, muted, 10.5f);
    addAndMakeVisible(footerHint_);

    addAndMakeVisible(cabinetView_);
    cabinetView_.setPositionCallback([this](int micIndex, float x, float depth) {
        const auto setValue = [this](const juce::String& id, float value) {
            if (auto* parameter = processor_.parameters.getParameter(id))
                parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        };
        if (micIndex == 0) {
            setValue("micAX", x);
            setValue("micADepth", depth);
        } else {
            setValue("micBX", x);
            setValue("micBDepth", depth);
        }
    });

    auto& state = processor_.parameters;
    micALevelAttachment_ = std::make_unique<SliderAttachment>(state, "micALevel", micALevel_);
    micAPanAttachment_ = std::make_unique<SliderAttachment>(state, "micAPan", micAPan_);
    micADelayAttachment_ = std::make_unique<SliderAttachment>(state, "micADelay", micADelay_);
    micBLevelAttachment_ = std::make_unique<SliderAttachment>(state, "micBLevel", micBLevel_);
    micBPanAttachment_ = std::make_unique<SliderAttachment>(state, "micBPan", micBPan_);
    micBDelayAttachment_ = std::make_unique<SliderAttachment>(state, "micBDelay", micBDelay_);
    mixAttachment_ = std::make_unique<SliderAttachment>(state, "mix", mix_);
    outputAttachment_ = std::make_unique<SliderAttachment>(state, "output", output_);

    micAEnabledAttachment_ = std::make_unique<ButtonAttachment>(state, "micAEnable", micAEnabled_);
    micBEnabledAttachment_ = std::make_unique<ButtonAttachment>(state, "micBEnable", micBEnabled_);
    micAPhaseAttachment_ = std::make_unique<ButtonAttachment>(state, "micAPhase", micAPhase_);
    micBPhaseAttachment_ = std::make_unique<ButtonAttachment>(state, "micBPhase", micBPhase_);

    loadMicAButton_.onClick = [this] { chooseIRFiles(0); };
    loadMicBButton_.onClick = [this] { chooseIRFiles(1); };

    startTimerHz(20);
    timerCallback();
}

void CabMicIREditor::setupSlider(juce::Slider& slider, const juce::String& suffix) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 18);
    slider.setTextValueSuffix(suffix);
    slider.setColour(juce::Slider::rotarySliderFillColourId, accentA);
    slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff344b5b));
    slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff0f5f7));
    slider.setColour(juce::Slider::textBoxTextColourId, text);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff172531));
    slider.setColour(juce::Slider::textBoxOutlineColourId, edge);
}

void CabMicIREditor::chooseIRFiles(int micIndex) {
    const auto title = micIndex == 0 ? "Load IR set for Mic A" : "Load IR set for Mic B";
    auto chooser = std::make_shared<juce::FileChooser>(title, juce::File{}, "*.wav;*.aif;*.aiff;*.flac");
    const juce::Component::SafePointer<CabMicIREditor> safeThis(this);

    chooser->launchAsync(
        juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::canSelectMultipleItems,
        [safeThis, chooser, micIndex](const juce::FileChooser& fileChooser) {
            if (safeThis == nullptr)
                return;
            const auto results = fileChooser.getResults();
            if (!results.isEmpty())
                safeThis->processor_.loadIRFiles(micIndex, results);
            safeThis->timerCallback();
        });
}

void CabMicIREditor::timerCallback() {
    cabinetView_.setMicPosition(0, processor_.getParameterValue("micAX"), processor_.getParameterValue("micADepth"));
    cabinetView_.setMicPosition(1, processor_.getParameterValue("micBX"), processor_.getParameterValue("micBDepth"));
    micAInfo_.setText(processor_.getIRDescription(0), juce::dontSendNotification);
    micBInfo_.setText(processor_.getIRDescription(1), juce::dontSendNotification);
}

void CabMicIREditor::paint(juce::Graphics& g) {
    g.fillAll(page);
    auto header = getLocalBounds().toFloat().removeFromTop(88.0f);
    juce::ColourGradient gradient(juce::Colour(0xff182a38), header.getX(), header.getY(),
                                  juce::Colour(0xff0d1721), header.getRight(), header.getBottom(), false);
    g.setGradientFill(gradient);
    g.fillRect(header);
    g.setColour(edge);
    g.drawLine(20.0f, 87.0f, static_cast<float>(getWidth() - 20), 87.0f, 1.0f);

    auto body = getLocalBounds().reduced(16, 104);
    body.removeFromBottom(88);
    const int panelWidth = juce::jlimit(250, 300, (body.getWidth() - 40 - 340) / 2);
    auto left = body.removeFromLeft(panelWidth);
    body.removeFromLeft(20);
    auto right = body.removeFromRight(panelWidth);

    g.setColour(panel);
    g.fillRoundedRectangle(left.toFloat().reduced(2.0f), 16.0f);
    g.fillRoundedRectangle(right.toFloat().reduced(2.0f), 16.0f);
    g.setColour(edge);
    g.drawRoundedRectangle(left.toFloat().reduced(2.0f), 16.0f, 1.0f);
    g.drawRoundedRectangle(right.toFloat().reduced(2.0f), 16.0f, 1.0f);
    g.setColour(accentA);
    g.fillRoundedRectangle(static_cast<float>(left.getX() + 14), 119.0f, 4.0f, 32.0f, 2.0f);
    g.setColour(accentB);
    g.fillRoundedRectangle(static_cast<float>(right.getX() + 14), 119.0f, 4.0f, 32.0f, 2.0f);
}

void CabMicIREditor::layoutMicPanel(juce::Rectangle<int> bounds, int micIndex) {
    const int x = bounds.getX(), y = bounds.getY(), width = bounds.getWidth();
    constexpr int gap = 12;
    const int knobWidth = (width - 28) / 3;
    const int knobY = y + 172;

    if (micIndex == 0) {
        loadMicAButton_.setBounds(x + gap, y + 54, width - 2 * gap, 40);
        micAEnabled_.setBounds(x + gap, y + 101, width - 2 * gap, 24);
        micAPhase_.setBounds(x + gap, y + 127, width - 2 * gap, 24);
        micALevelLabel_.setBounds(x + 8, knobY - 14, knobWidth, 16);
        micAPanLabel_.setBounds(x + 14 + knobWidth, knobY - 14, knobWidth, 16);
        micADelayLabel_.setBounds(x + 20 + knobWidth * 2, knobY - 14, knobWidth, 16);
        micALevel_.setBounds(x + 4, knobY, knobWidth, 118);
        micAPan_.setBounds(x + 10 + knobWidth, knobY, knobWidth, 118);
        micADelay_.setBounds(x + 16 + knobWidth * 2, knobY, knobWidth, 118);
        micAInfo_.setBounds(x + gap, y + 314, width - 2 * gap, 54);
    } else {
        loadMicBButton_.setBounds(x + gap, y + 54, width - 2 * gap, 40);
        micBEnabled_.setBounds(x + gap, y + 101, width - 2 * gap, 24);
        micBPhase_.setBounds(x + gap, y + 127, width - 2 * gap, 24);
        micBLevelLabel_.setBounds(x + 8, knobY - 14, knobWidth, 16);
        micBPanLabel_.setBounds(x + 14 + knobWidth, knobY - 14, knobWidth, 16);
        micBDelayLabel_.setBounds(x + 20 + knobWidth * 2, knobY - 14, knobWidth, 16);
        micBLevel_.setBounds(x + 4, knobY, knobWidth, 118);
        micBPan_.setBounds(x + 10 + knobWidth, knobY, knobWidth, 118);
        micBDelay_.setBounds(x + 16 + knobWidth * 2, knobY, knobWidth, 118);
        micBInfo_.setBounds(x + gap, y + 314, width - 2 * gap, 54);
    }
}

void CabMicIREditor::resized() {
    titleLabel_.setBounds(24, 12, 500, 34);
    subtitleLabel_.setBounds(26, 49, 760, 22);

    auto body = getLocalBounds().reduced(16, 104);
    auto footer = body.removeFromBottom(88);
    auto content = body;

    const int panelWidth = juce::jlimit(250, 300, (content.getWidth() - 40 - 340) / 2);
    auto leftPanel = content.removeFromLeft(panelWidth);
    content.removeFromLeft(20);
    auto rightPanel = content.removeFromRight(panelWidth);
    content.removeFromRight(20);
    layoutMicPanel(leftPanel, 0);
    layoutMicPanel(rightPanel, 1);
    cabinetView_.setBounds(content);

    const int sliderWidth = juce::jmin(290, footer.getWidth() / 3);
    const int globalY = footer.getY() + 6;
    mixLabel_.setBounds(footer.getX() + 30, globalY, 110, 18);
    mix_.setSliderStyle(juce::Slider::LinearHorizontal);
    mix_.setBounds(footer.getX() + 28, globalY + 18, sliderWidth, 50);
    outputLabel_.setBounds(footer.getX() + sliderWidth + 90, globalY, 110, 18);
    output_.setSliderStyle(juce::Slider::LinearHorizontal);
    output_.setBounds(footer.getX() + sliderWidth + 88, globalY + 18, sliderWidth, 50);
    const int hintX = footer.getX() + sliderWidth * 2 + 150;
    footerHint_.setBounds(hintX, globalY + 12, juce::jmax(180, footer.getRight() - hintX), 48);
}
