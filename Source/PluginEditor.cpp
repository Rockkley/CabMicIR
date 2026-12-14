#include "PluginEditor.h"
#include "IRLibrary.h"
#include "PositionInterpolator.h"
#include <algorithm>

CabMicIRAudioProcessorEditor::CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor)
    : juce::AudioProcessorEditor (&processor), audioProcessor (processor), cabinetView (processor.parameters)
{
    formatManager.registerBasicFormats();
    titleLabel.setText ("CabMicIR", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colour (0xfff0f2f5));
    addAndMakeVisible (titleLabel);
    statusLabel.setText ("Load one or more WAV impulse responses per microphone. Drag A/B to set cabinet position.", juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffaab2bd));
    addAndMakeVisible (statusLabel);
    addAndMakeVisible (cabinetView);
    cabinetView.setPositionChangedCallback ([this] (int micIndex) { applyInterpolatedWeights (micIndex); });

    const std::array<juce::Button*, 11> allButtons { &loadAButton, &loadBButton, &clearAButton, &clearBButton,
        &enableAButton, &enableBButton, &bypassButton, &depthAButton, &depthBButton, &polarityAButton, &polarityBButton };
    for (auto* button : allButtons)
        addAndMakeVisible (*button);
    loadAButton.onClick = [this] { chooseIRFiles (0); };
    loadBButton.onClick = [this] { chooseIRFiles (1); };
    clearAButton.onClick = [this] { audioProcessor.clearMicImpulseResponses (0); loadedFileNames[0].clear(); loadedFilePaths[0].clear(); loadedResponses[0].clear(); audioProcessor.setMicIRFilePaths (0, {}); refreshIRList (0); };
    clearBButton.onClick = [this] { audioProcessor.clearMicImpulseResponses (1); loadedFileNames[1].clear(); loadedFilePaths[1].clear(); loadedResponses[1].clear(); audioProcessor.setMicIRFilePaths (1, {}); refreshIRList (1); };

    const std::array<juce::Slider*, 10> sliders { &gainASlider, &gainBSlider, &panASlider, &panBSlider,
        &depthASlider, &depthBSlider, &delayASlider, &delayBSlider, &dryWetSlider, &outputSlider };
    const std::array<juce::Label*, 10> labels { &gainALabel, &gainBLabel, &panALabel, &panBLabel,
        &depthALabel, &depthBLabel, &delayALabel, &delayBLabel, &dryWetLabel, &outputLabel };
    const std::array<juce::String, 10> names { "Gain A (dB)", "Gain B (dB)", "Pan A", "Pan B",
        "Depth A (cm)", "Depth B (cm)", "Delay A (ms)", "Delay B (ms)", "Dry / Wet (%)", "Output (dB)" };
    const std::array<juce::String, 10> ids { "micAGainDb", "micBGainDb", "micAPan", "micBPan",
        "micADepthCm", "micBDepthCm", "micADelayMs", "micBDelayMs", "dryWet", "outputGainDb" };
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        addSlider (*sliders[i], *labels[i], names[i]);
        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, ids[i], *sliders[i]);
    }

    const std::array<juce::Button*, 7> buttons { &enableAButton, &enableBButton, &bypassButton,
        &depthAButton, &depthBButton, &polarityAButton, &polarityBButton };
    const std::array<juce::String, 7> buttonIds { "micAEnabled", "micBEnabled", "bypass",
        "micAUseDepthDelay", "micBUseDepthDelay", "micAPolarity", "micBPolarity" };
    for (std::size_t i = 0; i < buttons.size(); ++i)
        buttonAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            processor.parameters, buttonIds[i], *buttons[i]);

    irListALabel.setText ("IR set A", juce::dontSendNotification);
    irListBLabel.setText ("IR set B", juce::dontSendNotification);
    for (auto* label : { &irListALabel, &irListBLabel })
    {
        label->setColour (juce::Label::textColourId, juce::Colour (0xffc4ccd6));
        addAndMakeVisible (*label);
    }

    setResizable (true, true);
    setResizeLimits (900, 620, 1800, 1200);
    setSize (1180, 760);

    // Restore file-backed IRs when the host recreates the editor after loading a session.
    for (int mic = 0; mic < 2; ++mic)
    {
        juce::Array<juce::File> files;
        const auto savedPaths = audioProcessor.getMicIRFilePaths (mic);
        bool missingPath = false;
        for (const auto& path : savedPaths)
        {
            juce::File file (path);
            if (file.existsAsFile()) files.add (file);
            else missingPath = true;
        }
        if (! files.isEmpty())
        {
            loadIRFiles (mic, files);
            // Keep unresolved paths so the project does not silently forget them.
            audioProcessor.setMicIRFilePaths (mic, savedPaths);
        }
        if (missingPath)
            statusLabel.setText ("Some saved IR files are missing. Relink them with Load IRs.", juce::dontSendNotification);
    }
}

void CabMicIRAudioProcessorEditor::addSlider (juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colour (0xffc4ccd6));
    addAndMakeVisible (label);
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 20);
    slider.setColour (juce::Slider::trackColourId, juce::Colour (0xff55a9d8));
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xfff0f2f5));
    addAndMakeVisible (slider);
}

void CabMicIRAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff171a1f));
}

void CabMicIRAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (18);
    auto header = area.removeFromTop (58);
    titleLabel.setBounds (header.removeFromLeft (180));
    statusLabel.setBounds (header);

    auto left = area.removeFromLeft (juce::roundToInt (area.getWidth() * 0.47f));
    cabinetView.setBounds (left.removeFromTop (juce::roundToInt (left.getHeight() * 0.58f)));

    auto right = area;
    auto topButtons = right.removeFromTop (34);
    loadAButton.setBounds (topButtons.removeFromLeft (105));
    clearAButton.setBounds (topButtons.removeFromLeft (78));
    loadBButton.setBounds (topButtons.removeFromLeft (105));
    clearBButton.setBounds (topButtons.removeFromLeft (78));
    bypassButton.setBounds (topButtons.removeFromRight (90));

    const auto rowHeight = 31;
    auto controlArea = right.removeFromTop (rowHeight * 5);
    const std::array<juce::Slider*, 10> sliders { &gainASlider, &gainBSlider, &panASlider, &panBSlider,
        &depthASlider, &depthBSlider, &delayASlider, &delayBSlider, &dryWetSlider, &outputSlider };
    const std::array<juce::Label*, 10> labels { &gainALabel, &gainBLabel, &panALabel, &panBLabel,
        &depthALabel, &depthBLabel, &delayALabel, &delayBLabel, &dryWetLabel, &outputLabel };
    for (int row = 0; row < 5; ++row)
    {
        auto line = controlArea.removeFromTop (rowHeight);
        for (int col = 0; col < 2; ++col)
        {
            const auto index = static_cast<std::size_t> (row * 2 + col);
            auto cell = line.removeFromLeft (line.getWidth() / (2 - col));
            labels[index]->setBounds (cell.removeFromLeft (88));
            sliders[index]->setBounds (cell);
        }
    }

    auto toggles = right.removeFromTop (30);
    enableAButton.setBounds (toggles.removeFromLeft (70));
    depthAButton.setBounds (toggles.removeFromLeft (125));
    polarityAButton.setBounds (toggles.removeFromLeft (90));
    enableBButton.setBounds (toggles.removeFromLeft (70));
    depthBButton.setBounds (toggles.removeFromLeft (125));
    polarityBButton.setBounds (toggles.removeFromLeft (90));

    auto listArea = left;
    auto listHeader = listArea.removeFromTop (24);
    auto listAHeader = listHeader.removeFromLeft (listHeader.getWidth() / 2);
    irListALabel.setBounds (listAHeader);
    irListBLabel.setBounds (listHeader);
    auto listA = listArea.removeFromLeft (listArea.getWidth() / 2).reduced (2);
    auto listB = listArea.reduced (2);
    const auto rowH = 25;
    for (std::size_t i = 0; i < irRowLabels[0].size(); ++i)
    {
        auto row = listA.removeFromTop (rowH);
        irRowLabels[0][i]->setBounds (row.removeFromLeft (row.getWidth() - 72));
        irWeightSliders[0][i]->setBounds (row);
    }
    for (std::size_t i = 0; i < irRowLabels[1].size(); ++i)
    {
        auto row = listB.removeFromTop (rowH);
        irRowLabels[1][i]->setBounds (row.removeFromLeft (row.getWidth() - 72));
        irWeightSliders[1][i]->setBounds (row);
    }
}

void CabMicIRAudioProcessorEditor::chooseIRFiles (int micIndex)
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Select WAV impulse responses", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems,
        [this, micIndex] (const juce::FileChooser& chooser)
        {
            const auto files = chooser.getResults();
            if (! files.isEmpty()) loadIRFiles (micIndex, files);
        });
}

void CabMicIRAudioProcessorEditor::loadIRFiles (int micIndex, const juce::Array<juce::File>& files)
{
    std::vector<cabmicir::WeightedImpulseResponse> responses;
    std::vector<juce::String> names, paths;
    for (const auto& file : files)
    {
        if (! file.existsAsFile() || ! file.hasFileExtension (".wav")) continue;
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > reader->sampleRate * 30.0)
            continue;
        const auto channels = static_cast<int> (juce::jlimit (1, 2, static_cast<int> (reader->numChannels)));
        cabmicir::WeightedImpulseResponse response;
        response.sampleRate = reader->sampleRate;
        response.weight = 1.0f;
        response.id = file.getFileName(); // Keep .wav so the metadata parser can validate the complete filename.
        response.audio.setSize (channels, static_cast<int> (reader->lengthInSamples));
        if (! reader->read (&response.audio, 0, response.audio.getNumSamples(), 0, true, channels > 1)) continue;
        responses.push_back (std::move (response));
        names.push_back (file.getFileName());
        paths.push_back (file.getFullPathName());
        if (responses.size() >= cabmicir::ConvolutionEngine::maximumSimultaneousIRs) break;
    }
    if (responses.empty())
    {
        statusLabel.setText ("No valid WAV IR files were selected.", juce::dontSendNotification);
        return;
    }
    const auto responseCount = static_cast<int> (responses.size());
    if (audioProcessor.setMicImpulseResponses (micIndex, responses))
    {
        const auto index = static_cast<std::size_t> (micIndex);
        loadedFileNames[index] = std::move (names);
        loadedFilePaths[index] = paths;
        loadedResponses[index] = std::move (responses);
        audioProcessor.setMicIRFilePaths (micIndex, paths);
        applyInterpolatedWeights (micIndex);
        refreshIRList (micIndex);
        statusLabel.setText ("Loaded " + juce::String (responseCount)
            + " IR(s) into Mic " + (micIndex == 0 ? "A" : "B") + ".", juce::dontSendNotification);
    }
    else statusLabel.setText ("IR load failed. Check the WAV format and file length.", juce::dontSendNotification);
}

void CabMicIRAudioProcessorEditor::applyInterpolatedWeights (int micIndex)
{
    if (micIndex < 0 || micIndex > 1) return;
    const auto index = static_cast<std::size_t> (micIndex);
    if (loadedResponses[index].empty()) return;

    std::vector<cabmicir::IRNode> nodes;
    cabmicir::IRLibrary parser;
    std::string model, variant;
    for (std::size_t i = 0; i < loadedResponses[index].size(); ++i)
    {
        const auto metadata = parser.parseFilename (loadedResponses[index][i].id.toStdString());
        if (! metadata) return; // Keep user weights if this set has non-standard names.
        if (i == 0) { model = metadata->micModel; variant = metadata->variant; }
        if (metadata->micModel != model) return;
        nodes.push_back ({ i, metadata->micModel, metadata->x, metadata->y, metadata->variant, true, false });
    }

    const auto xId = micIndex == 0 ? "micAX" : "micBX";
    const auto yId = micIndex == 0 ? "micAY" : "micBY";
    cabmicir::InterpolationOptions options;
    options.micModel = model;
    options.variant = variant;
    options.variantMode = cabmicir::VariantMode::Prefer;
    options.blendCurve = cabmicir::BlendCurve::Linear;
    const auto result = cabmicir::PositionInterpolator::calculate (nodes,
        audioProcessor.parameters.getRawParameterValue (xId)->load(),
        audioProcessor.parameters.getRawParameterValue (yId)->load(), options);
    if (! result.hasData()) return;

    std::vector<float> weights (loadedResponses[index].size(), 0.0f);
    for (const auto& item : result.weights)
        if (item.nodeId < weights.size()) weights[item.nodeId] = static_cast<float> (item.weight);
    audioProcessor.setMicImpulseResponseWeights (micIndex, weights);
    for (std::size_t i = 0; i < weights.size() && i < irWeightSliders[index].size(); ++i)
        irWeightSliders[index][i]->setValue (weights[i], juce::dontSendNotification);
    for (std::size_t i = 0; i < weights.size(); ++i)
        loadedResponses[index][i].weight = weights[i];
}

void CabMicIRAudioProcessorEditor::refreshIRList (int micIndex)
{
    const auto index = static_cast<std::size_t> (micIndex);
    for (auto& label : irRowLabels[index]) removeChildComponent (label.get());
    for (auto& slider : irWeightSliders[index]) removeChildComponent (slider.get());
    irRowLabels[index].clear();
    irWeightSliders[index].clear();

    for (std::size_t row = 0; row < loadedResponses[index].size(); ++row)
    {
        auto label = std::make_unique<juce::Label>();
        auto display = loadedFileNames[index][row];
        cabmicir::IRLibrary parser;
        if (const auto metadata = parser.parseFilename (loadedResponses[index][row].id.toStdString()))
            display += "  |  " + juce::String (metadata->micModel) + "  X:" + juce::String (metadata->x, 0)
                + " Y:" + juce::String (metadata->y, 0);
        label->setText (display, juce::dontSendNotification);
        label->setColour (juce::Label::textColourId, juce::Colour (0xffd6dbe2));
        label->setFont (juce::Font (10.5f));
        addAndMakeVisible (*label);
        irRowLabels[index].push_back (std::move (label));

        auto weight = std::make_unique<juce::Slider>();
        weight->setRange (0.001, 1.0, 0.001);
        weight->setSliderStyle (juce::Slider::LinearHorizontal);
        weight->setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 18);
        weight->setValue (loadedResponses[index][row].weight, juce::dontSendNotification);
        weight->onValueChange = [this, index, row]
        {
            loadedResponses[index][row].weight = static_cast<float> (irWeightSliders[index][row]->getValue());
            std::vector<float> weights;
            weights.reserve (loadedResponses[index].size());
            for (const auto& response : loadedResponses[index]) weights.push_back (response.weight);
            audioProcessor.setMicImpulseResponseWeights (static_cast<int> (index), weights);
        };
        addAndMakeVisible (*weight);
        irWeightSliders[index].push_back (std::move (weight));
    }
    resized();
}
