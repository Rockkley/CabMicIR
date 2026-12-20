#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
const juce::Colour background (0xff171b20);
const juce::Colour foreground (0xffe7ebf0);
const juce::Colour muted (0xffaab3bd);
const juce::Colour accent (0xffffbd68);

float defaultAngleForSlot (int slot)
{
    return -90.0f + 45.0f * static_cast<float> (slot);
}
}

CabMicIRAudioProcessorEditor::CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor)
    : juce::AudioProcessorEditor (&processor), audioProcessor (processor), cabinetView (processor.parameters)
{
    titleLabel.setText ("CabMicIR", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, foreground);
    addAndMakeVisible (titleLabel);

    statusLabel.setText ("Load 1–8 WAV impulses. Drag their markers around the circle; move the mic inside it.",
                         juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId, muted);
    statusLabel.setFont (juce::Font (11.5f));
    addAndMakeVisible (statusLabel);

    addAndMakeVisible (cabinetView);
    cabinetView.setSlotClickCallback ([this] (int slot)
    {
        selectedSlot = slot;
        cabinetView.setSelectedSlot (slot);
        refreshSlotList();
    });
    cabinetView.setMicMoveCallback ([this]
    {
        const auto* x = audioProcessor.parameters.getRawParameterValue ("micAX");
        const auto* y = audioProcessor.parameters.getRawParameterValue ("micAY");
        lastMicX = x != nullptr ? x->load() : 50.0f;
        lastMicY = y != nullptr ? y->load() : 50.0f;
        applyPositionBlend();
    });
    cabinetView.setSlotMoveCallback ([this] (int slot, float angle)
    {
        if (slot < 0 || slot >= slotCount) return;
        slotAngles[static_cast<std::size_t> (slot)] = angle;
        applyPositionBlend();
        storeSlotMetadata();
        refreshSlotList();
    });

    slotHeading.setText ("IMPULSE RESPONSES", juce::dontSendNotification);
    slotHeading.setColour (juce::Label::textColourId, foreground);
    slotHeading.setFont (juce::Font (13.0f, juce::Font::bold));
    addAndMakeVisible (slotHeading);

    addAndMakeVisible (addIRButton);
    addIRButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3b4652));
    addIRButton.setColour (juce::TextButton::textColourOffId, accent);
    addIRButton.onClick = [this] { chooseIRForNextSlot(); };

    const std::array<juce::Slider*, 2> sliders { &wetSlider, &outputSlider };
    const std::array<juce::Label*, 2> labels { &wetLabel, &outputLabel };
    const std::array<juce::String, 2> captions { "IR blend · wet (%)", "Output level (dB)" };
    const std::array<juce::String, 2> ids { "dryWet", "outputGainDb" };
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        addSlider (*sliders[i], *labels[i], captions[i]);
        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, ids[i], *sliders[i]);
    }

    addAndMakeVisible (enableMicButton);
    addAndMakeVisible (bypassButton);
    buttonAttachments[0] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "micAEnabled", enableMicButton);
    buttonAttachments[1] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "bypass", bypassButton);

    for (int i = 0; i < slotCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        slotNames[index] = "Empty";
        slotPaths[index] = emptySlotPath;
        slotAngles[index] = defaultAngleForSlot (i);

        slotLabels[index].setText (juce::String (i + 1) + "  ·  Empty slot", juce::dontSendNotification);
        slotLabels[index].setColour (juce::Label::textColourId, foreground);
        slotLabels[index].setFont (juce::Font (11.0f));
        addAndMakeVisible (slotLabels[index]);

        loadButtons[index].setButtonText ("Load");
        loadButtons[index].onClick = [this, i] { chooseIRForSlot (i); };
        addAndMakeVisible (loadButtons[index]);

        clearButtons[index].setButtonText ("×");
        clearButtons[index].onClick = [this, i]
        {
            const auto index = static_cast<std::size_t> (i);
            slotResponses[index].reset();
            slotNames[index] = "Empty";
            slotPaths[index] = emptySlotPath;
            slotAngles[index] = defaultAngleForSlot (i);
            cabinetView.setSlotName (i, "Empty");
            cabinetView.setSlotWeight (i, 0.0f);
            cabinetView.setSlotAngle (i, slotAngles[index]);
            rebuildImpulseSet();
            refreshSlotList();
            statusLabel.setText ("IR point " + juce::String (i + 1) + " removed.", juce::dontSendNotification);
        };
        addAndMakeVisible (clearButtons[index]);
    }

    setResizable (true, true);
    setResizeLimits (900, 600, 1800, 1200);
    setSize (1180, 760);

    // Restore files and their polar positions. Older states without angle metadata
    // receive stable default positions around the ring.
    const auto savedPaths = audioProcessor.getMicIRFilePaths (0);
    const auto savedAngles = audioProcessor.getMicIRFileAngles (0);
    for (int i = 0; i < std::min (slotCount, static_cast<int> (savedPaths.size())); ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        if (index < savedAngles.size() && std::isfinite (savedAngles[index]))
            slotAngles[index] = savedAngles[index];
        cabinetView.setSlotAngle (i, slotAngles[index]);

        const auto path = savedPaths[index];
        if (path.isEmpty() || path == emptySlotPath) continue;

        juce::File file (path);
        if (file.existsAsFile())
            loadIRIntoSlot (i, file);
        else
        {
            slotPaths[index] = path;
            slotNames[index] = "Missing — " + file.getFileName();
            cabinetView.setSlotName (i, "Missing");
            statusLabel.setText ("Saved IR file is missing: " + file.getFileName(), juce::dontSendNotification);
        }
    }

    rebuildImpulseSet();
    refreshSlotList();

    const auto* initialX = audioProcessor.parameters.getRawParameterValue ("micAX");
    const auto* initialY = audioProcessor.parameters.getRawParameterValue ("micAY");
    lastMicX = initialX != nullptr ? initialX->load() : 50.0f;
    lastMicY = initialY != nullptr ? initialY->load() : 50.0f;
    startTimerHz (30);
}

void CabMicIRAudioProcessorEditor::timerCallback()
{
    const auto* xParameter = audioProcessor.parameters.getRawParameterValue ("micAX");
    const auto* yParameter = audioProcessor.parameters.getRawParameterValue ("micAY");
    const auto x = xParameter != nullptr ? xParameter->load() : 50.0f;
    const auto y = yParameter != nullptr ? yParameter->load() : 50.0f;
    if (std::abs (x - lastMicX) > 0.001f || std::abs (y - lastMicY) > 0.001f)
    {
        lastMicX = x;
        lastMicY = y;
        cabinetView.repaint();
        applyPositionBlend();
    }
}

void CabMicIRAudioProcessorEditor::addSlider (juce::Slider& slider, juce::Label& label, const juce::String& caption)
{
    label.setText (caption, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, muted);
    label.setFont (juce::Font (11.5f));
    addAndMakeVisible (label);

    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    slider.setColour (juce::Slider::trackColourId, accent);
    slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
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
    titleLabel.setBounds (header.removeFromLeft (155));
    statusLabel.setBounds (header);

    auto footer = area.removeFromBottom (94);
    auto rightPanel = area.removeFromRight (320).reduced (8, 2);
    cabinetView.setBounds (area.reduced (3, 4));

    auto rightHeader = rightPanel.removeFromTop (36);
    slotHeading.setBounds (rightHeader.removeFromLeft (175));
    addIRButton.setBounds (rightHeader.reduced (1, 3));

    for (int i = 0; i < slotCount; ++i)
    {
        auto row = rightPanel.removeFromTop (48).reduced (1, 4);
        clearButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (28));
        loadButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (48).reduced (2, 0));
        slotLabels[static_cast<std::size_t> (i)].setBounds (row.reduced (3, 0));
    }

    auto line1 = footer.removeFromTop (42);
    wetLabel.setBounds (line1.removeFromLeft (150));
    wetSlider.setBounds (line1.removeFromLeft (std::max (150, line1.getWidth() - 235)));
    outputLabel.setBounds (line1.removeFromLeft (115));
    outputSlider.setBounds (line1);

    auto line2 = footer.removeFromTop (34);
    enableMicButton.setBounds (line2.removeFromLeft (132).reduced (1, 3));
    bypassButton.setBounds (line2.removeFromLeft (102).reduced (1, 3));
}

int CabMicIRAudioProcessorEditor::findFreeSlot() const
{
    for (int i = 0; i < slotCount; ++i)
        if (slotResponses[static_cast<std::size_t> (i)] == nullptr
            && (slotPaths[static_cast<std::size_t> (i)].isEmpty()
                || slotPaths[static_cast<std::size_t> (i)] == emptySlotPath))
            return i;
    return -1;
}

void CabMicIRAudioProcessorEditor::chooseIRForNextSlot()
{
    const auto slot = findFreeSlot();
    if (slot < 0)
    {
        statusLabel.setText ("All eight IR slots are occupied. Clear one before adding another.", juce::dontSendNotification);
        return;
    }
    chooseIRForSlot (slot);
}

void CabMicIRAudioProcessorEditor::chooseIRForSlot (int slot)
{
    if (slot < 0 || slot >= slotCount) return;
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load guitar cabinet impulse response",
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
    if (reader == nullptr || reader->lengthInSamples <= 0
        || reader->lengthInSamples > reader->sampleRate * 30.0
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

    const auto index = static_cast<std::size_t> (slot);
    slotResponses[index] = std::move (response);
    slotNames[index] = file.getFileName();
    slotPaths[index] = file.getFullPathName();
    selectedSlot = slot;

    cabinetView.setSelectedSlot (slot);
    cabinetView.setSlotAngle (slot, slotAngles[index]);
    cabinetView.setSlotName (slot, slotNames[index]);
    rebuildImpulseSet();
    refreshSlotList();
    statusLabel.setText ("Loaded " + file.getFileName() + " into point " + juce::String (slot + 1) + ".",
                         juce::dontSendNotification);
}

void CabMicIRAudioProcessorEditor::rebuildImpulseSet()
{
    std::vector<cabmicir::WeightedImpulseResponse> responses;
    std::vector<int> responseSlots;
    responses.reserve (slotCount);
    responseSlots.reserve (slotCount);
    for (int slotIndex = 0; slotIndex < slotCount; ++slotIndex)
        if (slotResponses[static_cast<std::size_t> (slotIndex)] != nullptr)
        {
            auto copy = *slotResponses[static_cast<std::size_t> (slotIndex)];
            copy.weight = 1.0f;
            responses.push_back (std::move (copy));
            responseSlots.push_back (slotIndex);
        }

    audioProcessor.setMicIRSlotIndices (0, responseSlots);
    if (responses.empty())
        audioProcessor.clearMicImpulseResponses (0);
    else if (! audioProcessor.setMicImpulseResponses (0, responses))
        statusLabel.setText ("Could not activate the selected IR set.", juce::dontSendNotification);

    std::vector<juce::String> paths;
    std::vector<float> angles;
    paths.reserve (slotCount);
    angles.reserve (slotCount);
    for (std::size_t i = 0; i < slotCount; ++i)
    {
        paths.push_back (slotPaths[i].isNotEmpty() ? slotPaths[i] : juce::String (emptySlotPath));
        angles.push_back (slotAngles[i]);
    }
    audioProcessor.setMicIRFilePaths (0, paths);
    audioProcessor.setMicIRFileAngles (0, angles);
    applyPositionBlend();
}

void CabMicIRAudioProcessorEditor::storeSlotMetadata()
{
    std::vector<juce::String> paths;
    std::vector<float> angles;
    paths.reserve (slotCount);
    angles.reserve (slotCount);
    for (std::size_t i = 0; i < slotCount; ++i)
    {
        paths.push_back (slotPaths[i].isNotEmpty() ? slotPaths[i] : juce::String (emptySlotPath));
        angles.push_back (slotAngles[i]);
    }
    audioProcessor.setMicIRFilePaths (0, paths);
    audioProcessor.setMicIRFileAngles (0, angles);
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
        for (int slot = 0; slot < slotCount; ++slot)
            cabinetView.setSlotWeight (slot, 0.0f);
        return;
    }

    const auto* xParameter = audioProcessor.parameters.getRawParameterValue ("micAX");
    const auto* yParameter = audioProcessor.parameters.getRawParameterValue ("micAY");
    const auto micX = ((xParameter != nullptr ? xParameter->load() : 50.0f) / 50.0f - 1.0f) * 0.78f;
    const auto micY = ((yParameter != nullptr ? yParameter->load() : 50.0f) / 50.0f - 1.0f) * 0.78f;

    std::vector<float> weights (static_cast<std::size_t> (compactIndex), 0.0f);
    std::vector<double> rawWeights (static_cast<std::size_t> (compactIndex), 0.0);
    double sum = 0.0;
    constexpr double softening = 0.0125; // Avoid singular weights while preserving a sharp local response.

    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = responseIndex[static_cast<std::size_t> (slot)];
        if (index < 0)
        {
            cabinetView.setSlotWeight (slot, 0.0f);
            continue;
        }

        const auto angle = static_cast<double> (slotAngles[static_cast<std::size_t> (slot)])
                         * juce::MathConstants<double>::pi / 180.0;
        const auto nodeX = 0.91 * std::cos (angle);
        const auto nodeY = 0.91 * std::sin (angle);
        const auto dx = static_cast<double> (micX) - nodeX;
        const auto dy = static_cast<double> (micY) - nodeY;
        const auto distanceSquared = dx * dx + dy * dy;
        const auto raw = 1.0 / (distanceSquared + softening);
        rawWeights[static_cast<std::size_t> (index)] = raw;
        sum += raw;
    }

    if (sum > 0.0 && std::isfinite (sum))
    {
        for (std::size_t i = 0; i < weights.size(); ++i)
            weights[i] = static_cast<float> (rawWeights[i] / sum);
    }
    else
    {
        const auto equalWeight = 1.0f / static_cast<float> (weights.size());
        std::fill (weights.begin(), weights.end(), equalWeight);
    }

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
        const auto missing = ! loaded && slotPaths[index].isNotEmpty()
            && slotPaths[index] != emptySlotPath;
        const auto name = loaded ? slotNames[index]
            : (missing ? "Missing — " + juce::File (slotPaths[index]).getFileName() : juce::String ("Empty slot"));

        slotLabels[index].setText (juce::String (i + 1) + "  ·  " + name, juce::dontSendNotification);
        cabinetView.setSlotName (i, loaded ? name : "Empty");
        cabinetView.setSlotAngle (i, slotAngles[index]);
        loadButtons[index].setButtonText (loaded || missing ? "Replace" : "Load");
        clearButtons[index].setEnabled (loaded || missing);
    }
    addIRButton.setEnabled (findFreeSlot() >= 0);
    applyPositionBlend();
}
