#include "PluginEditor.h"
#include "RadialMixer.h"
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
    titleLabel.setText ("CabMicIR Solo", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, foreground);
    addAndMakeVisible (titleLabel);

    statusLabel.setText ("Load up to 8 IRs. Move the single microphone to change each IR gain and delay by distance.",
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
    cabinetView.setMicMoveCallback ([this] (int microphoneIndex)
    {
        if (microphoneIndex < 0 || microphoneIndex >= CabMicIRAudioProcessor::microphoneCount)
            return;
        const auto index = static_cast<std::size_t> (microphoneIndex);
        const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
        const auto* x = audioProcessor.parameters.getRawParameterValue (prefix + "X");
        const auto* y = audioProcessor.parameters.getRawParameterValue (prefix + "Y");
        lastMicX[index] = x != nullptr ? x->load() : (microphoneIndex == 0 ? 50.0f : 72.0f);
        lastMicY[index] = y != nullptr ? y->load() : 50.0f;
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

    randomizeIRButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    randomizeIRButton.setColour (juce::TextButton::textColourOffId, foreground);
    evenlySpaceIRButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    evenlySpaceIRButton.setColour (juce::TextButton::textColourOffId, foreground);
    randomizeIRButton.onClick = [this] { distributeImpulsePoints (true); };
    evenlySpaceIRButton.onClick = [this] { distributeImpulsePoints (false); };
    addAndMakeVisible (randomizeIRButton);
    addAndMakeVisible (evenlySpaceIRButton);

    // One microphone drives one shared field of independently processed IRs.
    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
        const auto labelPrefix = microphoneIndex == 0 ? juce::String ("A ") : juce::String ("B ");
        const std::array<juce::Slider*, 4> micSliders {
            &micGainSliders[static_cast<std::size_t> (microphoneIndex)],
            &micPanSliders[static_cast<std::size_t> (microphoneIndex)],
            &micDepthSliders[static_cast<std::size_t> (microphoneIndex)],
            &micDelaySliders[static_cast<std::size_t> (microphoneIndex)]
        };
        const std::array<juce::Label*, 4> micLabels {
            &micGainLabels[static_cast<std::size_t> (microphoneIndex)],
            &micPanLabels[static_cast<std::size_t> (microphoneIndex)],
            &micDepthLabels[static_cast<std::size_t> (microphoneIndex)],
            &micDelayLabels[static_cast<std::size_t> (microphoneIndex)]
        };
        const std::array<juce::String, 4> captions {
            "Mic Gain (dB)", "Mic Pan",
            labelPrefix + "Depth (cm)", labelPrefix + "Delay (ms)"
        };
        const std::array<juce::String, 4> suffixes { "GainDb", "Pan", "DepthCm", "DelayMs" };
        for (std::size_t control = 0; control < micSliders.size(); ++control)
        {
            addSlider (*micSliders[control], *micLabels[control], captions[control]);
            const auto attachmentIndex = static_cast<std::size_t> (microphoneIndex) * 4U + control;
            sliderAttachments[attachmentIndex] =
                std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                    processor.parameters, prefix + suffixes[control], *micSliders[control]);
        }

        auto& enabledButton = micEnabledButtons[static_cast<std::size_t> (microphoneIndex)];
        enabledButton.setButtonText ("MIC ON");
        enabledButton.setClickingTogglesState (true);
        addAndMakeVisible (enabledButton);
        buttonAttachments[static_cast<std::size_t> (microphoneIndex) * 3U] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, prefix + "Enabled", enabledButton);

        auto& polarityButton = micPolarityButtons[static_cast<std::size_t> (microphoneIndex)];
        polarityButton.setButtonText ("Polarity Ø");
        polarityButton.setClickingTogglesState (true);
        addAndMakeVisible (polarityButton);
        buttonAttachments[static_cast<std::size_t> (microphoneIndex) * 3U + 1U] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, prefix + "Polarity", polarityButton);

        auto& depthButton = micDepthDelayButtons[static_cast<std::size_t> (microphoneIndex)];
        depthButton.setButtonText ("Depth → Delay");
        depthButton.setClickingTogglesState (true);
        addAndMakeVisible (depthButton);
        buttonAttachments[static_cast<std::size_t> (microphoneIndex) * 3U + 2U] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, prefix + "UseDepthDelay", depthButton);
    }

    const std::array<juce::Slider*, 2> globalSliders { &wetSlider, &outputSlider };
    const std::array<juce::Label*, 2> globalLabels { &wetLabel, &outputLabel };
    const std::array<juce::String, 2> globalCaptions { "IR blend · wet (%)", "Output level (dB)" };
    const std::array<juce::String, 2> globalIds { "dryWet", "outputGainDb" };
    for (std::size_t i = 0; i < globalSliders.size(); ++i)
    {
        addSlider (*globalSliders[i], *globalLabels[i], globalCaptions[i]);
        sliderAttachments[8U + i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, globalIds[i], *globalSliders[i]);
    }

    distanceGainButton.setClickingTogglesState (true);
    distanceGainButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    distanceGainButton.setColour (juce::TextButton::textColourOffId, foreground);
    distanceDelayButton.setClickingTogglesState (true);
    distanceDelayButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    distanceDelayButton.setColour (juce::TextButton::textColourOffId, foreground);
    distanceGainButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff735a35));
    distanceDelayButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff735a35));
    addAndMakeVisible (distanceGainButton);
    addAndMakeVisible (distanceDelayButton);
    distanceModeAttachments[0] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "distanceGainEnabled", distanceGainButton);
    distanceModeAttachments[1] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, "distanceDelayEnabled", distanceDelayButton);

    bypassButton.setClickingTogglesState (true);
    addAndMakeVisible (bypassButton);
    buttonAttachments[6] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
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
        loadButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        loadButtons[index].setColour (juce::TextButton::textColourOffId, foreground);
        loadButtons[index].onClick = [this, i] { chooseIRForSlot (i); };
        addAndMakeVisible (loadButtons[index]);

        clearButtons[index].setButtonText ("×");
        clearButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        clearButtons[index].setColour (juce::TextButton::textColourOffId, muted);
        clearButtons[index].setTooltip ("Remove this impulse response");
        clearButtons[index].onClick = [this, i]
        {
            const auto index = static_cast<std::size_t> (i);
            const auto parameterPrefix = "irSlot" + juce::String (i + 1);
            if (auto* soloParameter = audioProcessor.parameters.getParameter (parameterPrefix + "Solo"))
                soloParameter->setValueNotifyingHost (0.0f);
            if (auto* muteParameter = audioProcessor.parameters.getParameter (parameterPrefix + "Mute"))
                muteParameter->setValueNotifyingHost (0.0f);
            slotResponses[index].reset();
            slotNames[index] = "Empty";
            slotPaths[index] = emptySlotPath;
            slotAngles[index] = defaultAngleForSlot (i);
            cabinetView.setSlotName (i, "Empty");
            cabinetView.setSlotWeight (i, 0.0f, 0);
            cabinetView.setSlotWeight (i, 0.0f, 1);
            cabinetView.setSlotAngle (i, slotAngles[index]);
            rebuildImpulseSet();
            refreshSlotList();
            statusLabel.setText ("IR point " + juce::String (i + 1) + " removed.", juce::dontSendNotification);
        };
        addAndMakeVisible (clearButtons[index]);

        slotSoloButtons[index].setButtonText ("S");
        slotSoloButtons[index].setClickingTogglesState (true);
        slotSoloButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        slotSoloButtons[index].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff806326));
        slotSoloButtons[index].setTooltip ("Solo this impulse response (S)");
        addAndMakeVisible (slotSoloButtons[index]);
        slotMuteButtons[index].setButtonText ("M");
        slotMuteButtons[index].setClickingTogglesState (true);
        slotMuteButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        slotMuteButtons[index].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff843b3b));
        slotMuteButtons[index].setTooltip ("Mute this impulse response (M)");
        addAndMakeVisible (slotMuteButtons[index]);

        const auto slotParameterPrefix = "irSlot" + juce::String (i + 1);
        slotStateAttachments[index * 3U] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, slotParameterPrefix + "Solo", slotSoloButtons[index]);
        slotStateAttachments[index * 3U + 1U] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, slotParameterPrefix + "Mute", slotMuteButtons[index]);

        slotPhaseButtons[index].setButtonText ("Ø");
        slotPhaseButtons[index].setClickingTogglesState (true);
        slotPhaseButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        slotPhaseButtons[index].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff735a35));
        slotPhaseButtons[index].setTooltip ("Invert phase of this IR only");
        addAndMakeVisible (slotPhaseButtons[index]);
        slotStateAttachments[index * 3U + 2U] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.parameters, slotParameterPrefix + "Phase", slotPhaseButtons[index]);

        auto& panSlider = slotPanSliders[index];
        panSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        panSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 38, 18);
        panSlider.setRange (-1.0, 1.0, 0.01);
        panSlider.setDoubleClickReturnValue (true, 0.0);
        panSlider.setColour (juce::Slider::trackColourId, accent);
        panSlider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
        panSlider.setColour (juce::Slider::textBoxTextColourId, foreground);
        panSlider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
        panSlider.setTooltip ("IR " + juce::String (i + 1) + " pan: centre = 0, left = -1, right = +1");
        addAndMakeVisible (panSlider);
        slotPanAttachments[index] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, slotParameterPrefix + "Pan", panSlider);
    }

    setResizable (true, true);
    setResizeLimits (1040, 740, 2000, 1400);
    setSize (1480, 920);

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

    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        const auto index = static_cast<std::size_t> (microphoneIndex);
        const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
        const auto* initialX = audioProcessor.parameters.getRawParameterValue (prefix + "X");
        const auto* initialY = audioProcessor.parameters.getRawParameterValue (prefix + "Y");
        lastMicX[index] = initialX != nullptr ? initialX->load() : (microphoneIndex == 0 ? 50.0f : 72.0f);
        lastMicY[index] = initialY != nullptr ? initialY->load() : 50.0f;
    }
    startTimerHz (30);
}

void CabMicIRAudioProcessorEditor::timerCallback()
{
    bool positionChanged = false;
    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        const auto index = static_cast<std::size_t> (microphoneIndex);
        const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
        const auto* xParameter = audioProcessor.parameters.getRawParameterValue (prefix + "X");
        const auto* yParameter = audioProcessor.parameters.getRawParameterValue (prefix + "Y");
        const auto x = xParameter != nullptr ? xParameter->load() : (microphoneIndex == 0 ? 50.0f : 72.0f);
        const auto y = yParameter != nullptr ? yParameter->load() : 50.0f;
        if (std::abs (x - lastMicX[index]) > 0.001f || std::abs (y - lastMicY[index]) > 0.001f)
        {
            lastMicX[index] = x;
            lastMicY[index] = y;
            positionChanged = true;
        }
    }
    if (positionChanged)
        cabinetView.repaint();

    // Also refresh mute/solo states and the per-IR readout while audio is running.
    applyPositionBlend();
}

void CabMicIRAudioProcessorEditor::addSlider (juce::Slider& slider, juce::Label& label, const juce::String& caption)
{
    label.setText (caption, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, muted);
    label.setFont (juce::Font (11.5f));
    addAndMakeVisible (label);

    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setMouseDragSensitivity (180);
    slider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff222a32));
    slider.setColour (juce::Slider::trackColourId, juce::Colour (0xffbd8c4e));
    slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff39434d));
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
    titleLabel.setBounds (header.removeFromLeft (210));
    statusLabel.setBounds (header);

    auto footer = area.removeFromBottom (166);
    auto rightPanel = area.removeFromRight (420).reduced (8, 2);
    cabinetView.setBounds (area.reduced (3, 4));

    auto rightHeader = rightPanel.removeFromTop (34);
    slotHeading.setBounds (rightHeader.removeFromLeft (180));
    addIRButton.setBounds (rightHeader.reduced (1, 2));

    auto distributionRow = rightPanel.removeFromTop (38).reduced (1, 3);
    randomizeIRButton.setBounds (distributionRow.removeFromLeft (distributionRow.getWidth() / 2).reduced (2, 0));
    evenlySpaceIRButton.setBounds (distributionRow.reduced (2, 0));

    auto distanceModeRow = rightPanel.removeFromTop (40).reduced (1, 3);
    distanceGainButton.setBounds (distanceModeRow.removeFromLeft (distanceModeRow.getWidth() / 2).reduced (2, 0));
    distanceDelayButton.setBounds (distanceModeRow.reduced (2, 0));

    for (int i = 0; i < slotCount; ++i)
    {
        auto row = rightPanel.removeFromTop (44).reduced (1, 3);
        auto& solo = slotSoloButtons[static_cast<std::size_t> (i)];
        auto& mute = slotMuteButtons[static_cast<std::size_t> (i)];
        clearButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (24).reduced (1, 0));
        slotPhaseButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (30).reduced (1, 0));
        mute.setBounds (row.removeFromRight (30).reduced (1, 0));
        solo.setBounds (row.removeFromRight (30).reduced (1, 0));
        loadButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (48).reduced (1, 0));
        slotPanSliders[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (116).reduced (2, 1));
        slotLabels[static_cast<std::size_t> (i)].setBounds (row.reduced (3, 0));
    }

    const auto layoutMicRow = [this] (int microphoneIndex, juce::Rectangle<int> row)
    {
        const auto index = static_cast<std::size_t> (microphoneIndex);
        row = row.reduced (0, 2);
        micEnabledButtons[index].setBounds (row.removeFromLeft (88).reduced (1, 3));

        const auto placeSlider = [&row] (juce::Label& label, juce::Slider& slider,
                                         int labelWidth, int sliderWidth)
        {
            label.setBounds (row.removeFromLeft (labelWidth));
            slider.setBounds (row.removeFromLeft (sliderWidth).reduced (2, 2));
        };
        placeSlider (micGainLabels[index], micGainSliders[index], 42, 125);
        placeSlider (micPanLabels[index], micPanSliders[index], 34, 112);
        placeSlider (micDepthLabels[index], micDepthSliders[index], 52, 132);
        placeSlider (micDelayLabels[index], micDelaySliders[index], 48, 132);

        micPolarityButtons[index].setBounds (row.removeFromLeft (92).reduced (2, 3));
        micDepthDelayButtons[index].setBounds (row.removeFromLeft (120).reduced (2, 3));
    };

    layoutMicRow (0, footer.removeFromTop (48));

    auto globalRow = footer.removeFromTop (54).reduced (0, 2);
    wetLabel.setBounds (globalRow.removeFromLeft (145));
    wetSlider.setBounds (globalRow.removeFromLeft (330).reduced (2, 2));
    outputLabel.setBounds (globalRow.removeFromLeft (112));
    outputSlider.setBounds (globalRow.removeFromLeft (260).reduced (2, 2));
    bypassButton.setBounds (globalRow.removeFromLeft (105).reduced (2, 3));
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

    std::vector<juce::String> paths;
    std::vector<float> angles;
    paths.reserve (slotCount);
    angles.reserve (slotCount);
    for (std::size_t i = 0; i < slotCount; ++i)
    {
        paths.push_back (slotPaths[i].isNotEmpty() ? slotPaths[i] : juce::String (emptySlotPath));
        angles.push_back (slotAngles[i]);
    }

    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        audioProcessor.setMicIRSlotIndices (microphoneIndex, responseSlots);
        if (responses.empty())
            audioProcessor.clearMicImpulseResponses (microphoneIndex);
        else if (! audioProcessor.setMicImpulseResponses (microphoneIndex, responses))
            statusLabel.setText ("Could not activate the selected IR set for the microphone.",
                                 juce::dontSendNotification);
        audioProcessor.setMicIRFilePaths (microphoneIndex, paths);
        audioProcessor.setMicIRFileAngles (microphoneIndex, angles);
    }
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
    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        audioProcessor.setMicIRFilePaths (microphoneIndex, paths);
        audioProcessor.setMicIRFileAngles (microphoneIndex, angles);
    }
}

void CabMicIRAudioProcessorEditor::applyPositionBlend()
{
    std::array<cabmicir::RadialMixer::IRControl, slotCount> impulses {};
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        const auto prefix = "irSlot" + juce::String (slot + 1);
        const auto* soloParameter = audioProcessor.parameters.getRawParameterValue (prefix + "Solo");
        const auto* muteParameter = audioProcessor.parameters.getRawParameterValue (prefix + "Mute");
        impulses[index].angleDegrees = slotAngles[index];
        impulses[index].loaded = slotResponses[index] != nullptr;
        impulses[index].solo = soloParameter != nullptr && soloParameter->load() >= 0.5f;
        impulses[index].muted = muteParameter != nullptr && muteParameter->load() >= 0.5f;
        cabinetView.setSlotState (slot, impulses[index].solo, impulses[index].muted);
    }

    cabmicir::RadialMixer::Settings settings;
    const auto* gainMode = audioProcessor.parameters.getRawParameterValue ("distanceGainEnabled");
    const auto* delayMode = audioProcessor.parameters.getRawParameterValue ("distanceDelayEnabled");
    settings.distanceControlsGain = gainMode == nullptr || gainMode->load() >= 0.5f;
    settings.distanceControlsDelay = delayMode == nullptr || delayMode->load() >= 0.5f;
    settings.maximumDelayMs = 12.0;
    settings.minimumGainAtCentre = 0.20;

    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
        const auto* xParameter = audioProcessor.parameters.getRawParameterValue (prefix + "X");
        const auto* yParameter = audioProcessor.parameters.getRawParameterValue (prefix + "Y");
        const auto x = xParameter != nullptr ? xParameter->load() : (microphoneIndex == 0 ? 50.0f : 72.0f);
        const auto y = yParameter != nullptr ? yParameter->load() : 50.0f;
        const cabmicir::RadialMixer::Point microphone {
            (static_cast<double> (x) / 50.0 - 1.0) * 0.78,
            (static_cast<double> (y) / 50.0 - 1.0) * 0.78
        };
        const auto results = cabmicir::RadialMixer::calculate (microphone, impulses, settings);

        const auto weights = cabmicir::RadialMixer::equalAudibleWeights (impulses, results);
        for (int slot = 0; slot < slotCount; ++slot)
        {
            const auto index = static_cast<std::size_t> (slot);
            const auto& result = results[index];
            cabinetView.setSlotDistanceInfo (slot, microphoneIndex,
                juce::Decibels::gainToDecibels (result.gain), static_cast<float> (result.delayMs));
        }

        for (int slot = 0; slot < slotCount; ++slot)
            cabinetView.setSlotWeight (slot, weights[static_cast<std::size_t> (slot)], microphoneIndex);
    }

    cabinetView.repaint();
}

void CabMicIRAudioProcessorEditor::distributeImpulsePoints (bool random)
{
    std::array<cabmicir::RadialMixer::IRControl, slotCount> impulses {};
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        impulses[index].loaded = slotResponses[index] != nullptr;
        impulses[index].angleDegrees = slotAngles[index];
    }

    if (random)
    {
        const auto seed = static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt());
        cabmicir::RadialMixer::distributeRandomly (impulses, seed);
    }
    else
    {
        cabmicir::RadialMixer::distributeEvenly (impulses);
    }

    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        if (! impulses[index].loaded) continue;
        auto angle = std::fmod (impulses[index].angleDegrees + 360.0, 360.0);
        slotAngles[index] = static_cast<float> (angle);
        cabinetView.setSlotAngle (slot, slotAngles[index]);
    }

    storeSlotMetadata();
    applyPositionBlend();
    statusLabel.setText (random ? "Loaded IR points have been randomized around the rim."
                                : "Loaded IR points are now equally spaced around the rim.",
                         juce::dontSendNotification);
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
        slotSoloButtons[index].setEnabled (loaded);
        slotMuteButtons[index].setEnabled (loaded);
    }
    addIRButton.setEnabled (findFreeSlot() >= 0);
    applyPositionBlend();
}
