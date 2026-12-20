#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <limits>

namespace
{
constexpr auto emptySlotPath = "__CABMICIR_EMPTY_SLOT__";
const juce::Colour background (0xff171b20);
const juce::Colour foreground (0xffe7ebf0);
const juce::Colour muted (0xffaab3bd);
}

CabMicIRAudioProcessorEditor::CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor)
    : juce::AudioProcessorEditor (&processor), audioProcessor (processor), cabinetView (processor.parameters)
{
    titleLabel.setText ("CabMicIR", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, foreground);
    addAndMakeVisible (titleLabel);

    statusLabel.setText ("Click a numbered point or Load to assign a WAV impulse response.", juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId, muted);
    addAndMakeVisible (statusLabel);

    addAndMakeVisible (cabinetView);
    cabinetView.setSlotClickCallback ([this] (int slot)
    {
        selectedSlot = slot;
        cabinetView.setSelectedSlot (slot);
        chooseIRForSlot (slot);
    });

    micModelLabel.setText ("MIC MODEL", juce::dontSendNotification);
    micModelLabel.setColour (juce::Label::textColourId, muted);
    addAndMakeVisible (micModelLabel);
    micModelBox.addItem ("Auto — from IR filename", 1);
    micModelBox.addItem ("Dynamic · pencil", 2);
    micModelBox.addItem ("Dynamic · ball grille", 3);
    micModelBox.addItem ("Condenser · large diaphragm", 4);
    micModelBox.addItem ("Condenser · pencil", 5);
    micModelBox.addItem ("Ribbon · rectangular", 6);
    micModelBox.addItem ("Vintage broadcast", 7);
    micModelBox.addItem ("Unknown · question mark", 8);
    micModelBox.setSelectedId (1, juce::dontSendNotification);
    micModelBox.onChange = [this]
    {
        const auto selectedModel = juce::jlimit (0, 7, micModelBox.getSelectedId() - 1);
        autoMicSelection = selectedModel == 0;
        if (autoMicSelection)
            updateMicShapeFromAuto();
        else
            cabinetView.setMicModel (selectedModel == 7 ? 0 : selectedModel);
    };
    addAndMakeVisible (micModelBox);
    micModelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.parameters, "micModel", micModelBox);
    const auto restoredMicModel = juce::jlimit (0, 7, static_cast<int> (
        std::lround (processor.parameters.getRawParameterValue ("micModel")->load())));
    autoMicSelection = restoredMicModel == 0;
    cabinetView.setMicModel (autoMicSelection ? autoMicShape : (restoredMicModel == 7 ? 0 : restoredMicModel));

    const std::array<juce::Slider*, 4> sliders { &xSlider, &depthSlider, &wetSlider, &outputSlider };
    const std::array<juce::Label*, 4> labels { &xLabel, &depthLabel, &wetLabel, &outputLabel };
    const std::array<juce::String, 4> captions {
        "Position · left / right (%)", "Distance · front / back (cm)", "IR blend · wet (%)", "Output (dB)"
    };
    const std::array<juce::String, 4> ids { "micAX", "micADepthCm", "dryWet", "outputGainDb" };
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        addSlider (*sliders[i], *labels[i], captions[i]);
        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, ids[i], *sliders[i]);
    }
    xSlider.onValueChange = [this] { applyPositionBlend(); if (autoMicSelection) updateMicShapeFromAuto(); cabinetView.repaint(); };
    depthSlider.onValueChange = [this] { cabinetView.repaint(); };

    addAndMakeVisible (enableMicButton);
    addAndMakeVisible (bypassButton);
    buttonAttachments[0] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "micAEnabled", enableMicButton);
    buttonAttachments[1] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "bypass", bypassButton);

    for (int i = 0; i < slotCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        slotNames[index] = "No impulse loaded";
        slotPaths[index] = emptySlotPath;

        slotLabels[index].setText (juce::String (i + 1) + "  ·  No impulse loaded", juce::dontSendNotification);
        slotLabels[index].setColour (juce::Label::textColourId, foreground);
        slotLabels[index].setFont (juce::Font (12.0f));
        addAndMakeVisible (slotLabels[index]);

        loadButtons[index].setButtonText ("Load");
        loadButtons[index].onClick = [this, i] { selectedSlot = i; cabinetView.setSelectedSlot (i); chooseIRForSlot (i); };
        addAndMakeVisible (loadButtons[index]);

        clearButtons[index].setButtonText ("×");
        clearButtons[index].onClick = [this, i]
        {
            slotResponses[static_cast<std::size_t> (i)].reset();
            slotNames[static_cast<std::size_t> (i)] = "No impulse loaded";
            slotPaths[static_cast<std::size_t> (i)] = emptySlotPath;
            rebuildImpulseSet();
            refreshSlotList();
            if (autoMicSelection) updateMicShapeFromAuto();
            statusLabel.setText ("IR point " + juce::String (i + 1) + " cleared.", juce::dontSendNotification);
        };
        addAndMakeVisible (clearButtons[index]);
    }

    setResizable (true, true);
    setResizeLimits (920, 620, 1900, 1300);
    setSize (1220, 780);

    // Restore the seven fixed IR slots. Older sessions with a compact path list are
    // interpreted sequentially; new sessions preserve empty positions explicitly.
    const auto savedPaths = audioProcessor.getMicIRFilePaths (0);
    for (int i = 0; i < std::min (slotCount, static_cast<int> (savedPaths.size())); ++i)
    {
        const auto path = savedPaths[static_cast<std::size_t> (i)];
        if (path.isEmpty() || path == emptySlotPath) continue;
        juce::File file (path);
        if (file.existsAsFile())
        {
            loadIRIntoSlot (i, file);
        }
        else
        {
            // Do not discard an unresolved path: it is still useful to the user when
            // the drive is mounted again or the session is opened on another machine.
            slotPaths[static_cast<std::size_t> (i)] = path;
            slotNames[static_cast<std::size_t> (i)] = "Missing — " + file.getFileName();
            statusLabel.setText ("A saved IR file is missing: " + file.getFileName(), juce::dontSendNotification);
        }
    }
    rebuildImpulseSet();
    refreshSlotList();
}

void CabMicIRAudioProcessorEditor::addSlider (juce::Slider& slider, juce::Label& label, const juce::String& caption)
{
    label.setText (caption, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, muted);
    label.setFont (juce::Font (11.5f));
    addAndMakeVisible (label);
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 22);
    slider.setColour (juce::Slider::trackColourId, juce::Colour (0xffd8a45c));
    slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd18a));
    slider.setColour (juce::Slider::textBoxTextColourId, foreground);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
    addAndMakeVisible (slider);
}

void CabMicIRAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void CabMicIRAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (48);
    titleLabel.setBounds (header.removeFromLeft (180));
    statusLabel.setBounds (header);

    auto footer = area.removeFromBottom (132);
    auto slotPanel = area.removeFromRight (300).reduced (10, 4);
    auto visual = area.reduced (4, 2);

    auto visualHeader = visual.removeFromTop (38);
    micModelLabel.setBounds (visualHeader.removeFromLeft (88));
    micModelBox.setBounds (visualHeader.removeFromLeft (260).reduced (0, 3));
    enableMicButton.setBounds (visualHeader.removeFromRight (120).reduced (0, 3));
    cabinetView.setBounds (visual);

    auto slotHeader = slotPanel.removeFromTop (34);
    slotHeader.removeFromLeft (4);
    slotHeader.setWidth (slotHeader.getWidth());
    for (int i = 0; i < slotCount; ++i)
    {
        auto row = slotPanel.removeFromTop (47).reduced (2, 3);
        slotLabels[static_cast<std::size_t> (i)].setBounds (row.removeFromLeft (slotPanel.getWidth() - 102));
        clearButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (34));
        loadButtons[static_cast<std::size_t> (i)].setBounds (row);
    }

    auto controls = footer;
    auto line1 = controls.removeFromTop (34);
    xLabel.setBounds (line1.removeFromLeft (190));
    xSlider.setBounds (line1);
    auto line2 = controls.removeFromTop (34);
    depthLabel.setBounds (line2.removeFromLeft (190));
    depthSlider.setBounds (line2);
    auto line3 = controls.removeFromTop (34);
    wetLabel.setBounds (line3.removeFromLeft (190));
    wetSlider.setBounds (line3.removeFromLeft (std::max (100, line3.getWidth() - 220)));
    outputLabel.setBounds (line3.removeFromLeft (90));
    outputSlider.setBounds (line3);
    bypassButton.setBounds (controls.removeFromRight (110).withHeight (26).withY(controls.getY() + 2));
}

void CabMicIRAudioProcessorEditor::chooseIRForSlot (int slot)
{
    if (slot < 0 || slot >= slotCount) return;
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load WAV impulse response for point " + juce::String (slot + 1),
        juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this, slot] (const juce::FileChooser& chooser)
        {
            const auto file = chooser.getResult();
            if (file.existsAsFile())
                loadIRIntoSlot (slot, file);
        });
}

void CabMicIRAudioProcessorEditor::loadIRIntoSlot (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= slotCount || ! file.existsAsFile() || ! file.hasFileExtension (".wav"))
    {
        statusLabel.setText ("Choose a valid WAV impulse response.", juce::dontSendNotification);
        return;
    }

    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > reader->sampleRate * 30.0
        || ! std::isfinite (reader->sampleRate))
    {
        statusLabel.setText ("Could not read this WAV file or its duration is invalid.", juce::dontSendNotification);
        return;
    }

    const auto channels = static_cast<int> (juce::jlimit (1, 2, static_cast<int> (reader->numChannels)));
    auto response = std::make_unique<cabmicir::WeightedImpulseResponse>();
    response->sampleRate = reader->sampleRate;
    response->weight = 1.0f;
    response->id = file.getFileName();
    response->audio.setSize (channels, static_cast<int> (reader->lengthInSamples));
    if (! reader->read (&response->audio, 0, response->audio.getNumSamples(), 0, true, channels > 1))
    {
        statusLabel.setText ("Failed to decode the selected WAV impulse.", juce::dontSendNotification);
        return;
    }

    slotResponses[static_cast<std::size_t> (slot)] = std::move (response);
    slotNames[static_cast<std::size_t> (slot)] = file.getFileName();
    slotPaths[static_cast<std::size_t> (slot)] = file.getFullPathName();
    selectedSlot = slot;

    if (autoMicSelection)
        updateMicShapeFromAuto();
    cabinetView.setSelectedSlot (slot);
    rebuildImpulseSet();
    refreshSlotList();
    statusLabel.setText ("Loaded " + file.getFileName() + " into point " + juce::String (slot + 1) + ".", juce::dontSendNotification);
}

void CabMicIRAudioProcessorEditor::rebuildImpulseSet()
{
    std::vector<cabmicir::WeightedImpulseResponse> responses;
    responses.reserve (slotCount);
    for (const auto& slot : slotResponses)
        if (slot != nullptr)
        {
            auto copy = *slot;
            copy.weight = 1.0f;
            responses.push_back (std::move (copy));
        }

    if (responses.empty())
        audioProcessor.clearMicImpulseResponses (0);
    else if (! audioProcessor.setMicImpulseResponses (0, responses))
        statusLabel.setText ("Could not activate the selected IR set.", juce::dontSendNotification);

    std::vector<juce::String> paths;
    paths.reserve (slotCount);
    for (const auto& path : slotPaths)
        paths.push_back (path.isNotEmpty() ? path : juce::String (emptySlotPath));
    audioProcessor.setMicIRFilePaths (0, paths);

    applyPositionBlend();
}

void CabMicIRAudioProcessorEditor::applyPositionBlend()
{
    std::array<int, slotCount> responseIndex {};
    responseIndex.fill (-1);
    int compactIndex = 0;
    for (int slot = 0; slot < slotCount; ++slot)
        if (slotResponses[static_cast<std::size_t> (slot)] != nullptr)
            responseIndex[static_cast<std::size_t> (slot)] = compactIndex++;

    if (compactIndex == 0)
    {
        for (int slot = 0; slot < slotCount; ++slot) cabinetView.setSlotWeight (slot, 0.0f);
        return;
    }

    const auto x = audioProcessor.parameters.getRawParameterValue ("micAX")->load();
    const auto spacing = 100.0f / 6.0f;
    const auto sigma = spacing * 0.82f;
    std::vector<float> weights (static_cast<std::size_t> (compactIndex), 0.0f);
    double sum = 0.0;

    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = responseIndex[static_cast<std::size_t> (slot)];
        if (index < 0) { cabinetView.setSlotWeight (slot, 0.0f); continue; }
        const auto pointX = spacing * static_cast<float> (slot);
        const auto distance = std::abs (x - pointX);
        const auto value = std::exp (-0.5f * (distance / sigma) * (distance / sigma));
        weights[static_cast<std::size_t> (index)] = value;
        sum += value;
    }

    if (sum > 0.0)
        for (auto& weight : weights) weight = static_cast<float> (static_cast<double> (weight) / sum);
    audioProcessor.setMicImpulseResponseWeights (0, weights);

    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = responseIndex[static_cast<std::size_t> (slot)];
        const auto weight = index >= 0 ? weights[static_cast<std::size_t> (index)] : 0.0f;
        cabinetView.setSlotWeight (slot, weight);
    }
}

void CabMicIRAudioProcessorEditor::refreshSlotList()
{
    for (int i = 0; i < slotCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        const auto loaded = slotResponses[index] != nullptr;
        const auto hasMissingPath = ! loaded && slotPaths[index].isNotEmpty()
            && slotPaths[index] != emptySlotPath;
        const auto missingName = hasMissingPath
            ? "Missing — " + juce::File (slotPaths[index]).getFileName()
            : juce::String ("No impulse loaded");
        const auto name = loaded ? slotNames[index] : missingName;
        slotLabels[index].setText (juce::String (i + 1) + "  ·  " + name, juce::dontSendNotification);
        cabinetView.setSlotName (i, loaded ? name : "Empty");
    }
    applyPositionBlend();
}

int CabMicIRAudioProcessorEditor::detectMicShape (const juce::String& filename) const
{
    const auto name = filename.toLowerCase();
    if (name.contains ("sm57") || name.contains ("e906") || name.contains ("e609")
        || name.contains ("md421") || name.contains ("m201") || name.contains ("i5"))
        return 1; // Narrow dynamic microphone.
    if (name.contains ("sm58") || name.contains ("beta58") || name.contains ("v7"))
        return 2; // Rounded ball grille dynamic.
    if (name.contains ("r121") || name.contains ("r-121") || name.contains ("m160")
        || name.contains ("ribbon"))
        return 5; // Ribbon.
    if (name.contains ("u87") || name.contains ("u-87") || name.contains ("c414")
        || name.contains ("c-414") || name.contains ("nt1") || name.contains ("nt-1")
        || name.contains ("at2020") || name.contains ("at-2020"))
        return 3; // Large diaphragm condenser.
    if (name.contains ("km184") || name.contains ("km-184") || name.contains ("pencil")
        || name.contains ("small-diaphragm"))
        return 4; // Pencil condenser.
    if (name.contains ("broadcast") || name.contains ("vintage") || name.contains ("re20"))
        return 6;
    return 0;
}

void CabMicIRAudioProcessorEditor::updateMicShapeFromAuto()
{
    const auto x = audioProcessor.parameters.getRawParameterValue ("micAX")->load();
    const auto spacing = 100.0f / 6.0f;
    int bestSlot = -1;
    auto bestDistance = std::numeric_limits<float>::max();

    for (int slot = 0; slot < slotCount; ++slot)
    {
        if (slotResponses[static_cast<std::size_t> (slot)] == nullptr)
            continue;
        const auto pointX = spacing * static_cast<float> (slot);
        const auto distance = std::abs (x - pointX);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            bestSlot = slot;
        }
    }

    autoMicShape = bestSlot >= 0 ? detectMicShape (slotNames[static_cast<std::size_t> (bestSlot)]) : 0;
    cabinetView.setMicModel (autoMicShape);
}

