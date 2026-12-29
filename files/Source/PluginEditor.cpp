#include "PluginEditor.h"
#include "Parameters.h"

#include <algorithm>
#include <cmath>

using namespace cabmicir;

CabMicIRAudioProcessorEditor::CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& owner)
    : juce::AudioProcessorEditor (&owner), audioProcessor (owner),
      cabinetView (owner.parameters), phasePanel (owner.parameters)
{
    auto& state = owner.parameters;
    const auto text = [this] (juce::Label& label, const juce::String& value, float size, juce::Colour colour)
    {
        label.setText (value, juce::dontSendNotification);
        label.setFont (juce::Font (juce::FontOptions (size)));
        label.setColour (juce::Label::textColourId, colour);
        addAndMakeVisible (label);
    };
    text (titleLabel, "CabMicIR Spatial", 25.0f, theme::foreground);
    text (slotHeading, "IMPULSE RESPONSES", 13.0f, theme::foreground);
    titleLabel.setFont (juce::Font (juce::FontOptions (25.0f, juce::Font::bold)));
    slotHeading.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    text (statusLabel, {}, 12.0f, theme::muted);
    text (wetLabel, "WET (%)", 11.5f, theme::muted);
    text (outputLabel, "Output level (dB)", 11.5f, theme::muted);
    text (maximumDelayLabel, "Max distance delay", 11.5f, theme::muted);

    const auto button = [this] (juce::TextButton& b, const juce::String& tip)
    {
        styleButton (b);
        b.setTooltip (tip);
        addAndMakeVisible (b);
    };
    const auto iconButton = [this, &button] (juce::TextButton& b, const char* id, const juce::String& tip)
    {
        b.setButtonText ({});
        b.setComponentID (id);
        b.setLookAndFeel (&looks->icons);
        button (b, tip);
    };

    for (std::size_t i = 0; i < scaleButtons.size(); ++i)
    {
        button (scaleButtons[i], "Interface scale");
        scaleButtons[i].onClick = [this, i]
        {
            const std::array<float, 3> factors { 0.50f, 0.75f, 1.00f };
            setScaleFactor (factors[i]);
            for (std::size_t j = 0; j < scaleButtons.size(); ++j)
                scaleButtons[j].setToggleState (j == i, juce::dontSendNotification);
        };
    }
    scaleButtons[2].setToggleState (true, juce::dontSendNotification);

    addAndMakeVisible (cabinetView);
    addAndMakeVisible (responseGraph);
    addAndMakeVisible (phasePanel);
    cabinetView.setSlotClickCallback ([this] (int slot)
    {
        selectedSlot = slot;
        cabinetView.setSelectedSlot (slot);
    });
    cabinetView.setMicMoveCallback ([this] (int) { refreshBlend (false); });
    cabinetView.setSlotMoveCallback ([this] (int slot, float angle)
    {
        audioProcessor.setSlotAngle (slot, angle);
        refreshBlend (false);
    });
    phasePanel.onChoose = [this] (const PhaseAlignmentAnalyzer::Point& point)
    {
        for (const auto& [id, value] : { std::pair { "micAX", point.x }, std::pair { "micAY", point.y } })
            if (auto* parameter = audioProcessor.parameters.getParameter (id))
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (50.0f + 50.0f * static_cast<float> (value)));
                parameter->endChangeGesture();
            }
        refreshBlend (false);
    };

    button (addIRButton, "Load a WAV impulse response into the next free slot");
    addIRButton.setColour (juce::TextButton::textColourOffId, theme::accent);
    addIRButton.onClick = [this]
    {
        if (const auto slot = findFreeSlot(); slot >= 0) chooseIRForSlot (slot);
    };
    iconButton (randomizeButton, "randomize", "Place the loaded IR points randomly");
    iconButton (evenlySpaceButton, "evenly", "Space the loaded IR points evenly");
    randomizeButton.onClick = [this] { distributeImpulsePoints (true); };
    evenlySpaceButton.onClick = [this] { distributeImpulsePoints (false); };

    iconButton (distanceGainButton, "distanceGain", "Distance controls gain (toggle on/off)");
    iconButton (distanceDelayButton, "distanceDelay", "Distance controls delay (toggle on/off)");
    button (alignButton, "Delay earlier IRs so that all onsets coincide (files are not modified)");
    const std::array<std::pair<juce::TextButton*, const char*>, 3> toggles {{
        { &distanceGainButton, "distanceGainEnabled" }, { &distanceDelayButton, "distanceDelayEnabled" },
        { &alignButton, "alignOnsets" } }};
    for (std::size_t i = 0; i < toggles.size(); ++i)
    {
        toggles[i].first->setClickingTogglesState (true);
        buttonAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            state, toggles[i].second, *toggles[i].first);
    }

    iconButton (namesButton, "names", "Show or hide IR file names around the speaker field");
    iconButton (levelsButton, "levels", "Show real-time output level from each IR point");
    button (graphButton, "Show or hide the summed frequency response");
    for (auto* toggle : { &namesButton, &levelsButton, &graphButton })
    {
        toggle->setClickingTogglesState (true);
        toggle->setToggleState (true, juce::dontSendNotification);
    }
    cabinetView.setNamesVisible (true);
    cabinetView.setLevelsVisible (true);
    namesButton.onClick = [this] { cabinetView.setNamesVisible (namesButton.getToggleState()); };
    levelsButton.onClick = [this] { cabinetView.setLevelsVisible (levelsButton.getToggleState()); };
    graphButton.onClick = [this] { responseGraph.setVisible (graphButton.getToggleState()); resized(); };

    button (compareAButton, "Comparison setup A");
    button (compareBButton, "Comparison setup B (starts as a copy of A)");
    compareAButton.onClick = [this] { audioProcessor.selectComparisonSlot (0); refreshSlots(); };
    compareBButton.onClick = [this] { audioProcessor.selectComparisonSlot (1); refreshSlots(); };
    button (exportButton, "Save the current IR blend as one WAV (without mic strip, dry/wet and output gain)");
    exportButton.onClick = [this] { exportBlend(); };

    const std::array<juce::Slider*, 3> sliders { &wetSlider, &outputSlider, &maximumDelaySlider };
    const std::array<const char*, 3> ids { "dryWet", "outputGainDb", "maxDelayMs" };
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        auto& slider = *sliders[i];
        const auto rotary = i < 2;
        slider.setSliderStyle (rotary ? juce::Slider::RotaryHorizontalVerticalDrag : juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (rotary ? juce::Slider::TextBoxBelow : juce::Slider::TextBoxRight, false, 66, 18);
        if (rotary) slider.setLookAndFeel (&looks->pan);
        slider.setColour (juce::Slider::trackColourId, theme::accent);
        slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
        slider.setColour (juce::Slider::textBoxTextColourId, theme::foreground);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
        addAndMakeVisible (slider);
        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            state, ids[i], slider);
    }
    maximumDelaySlider.setTextValueSuffix (" ms");

    for (int slot = 0; slot < slotCount; ++slot)
    {
        auto& row = rows[static_cast<std::size_t> (slot)];
        row = std::make_unique<SlotRow> (slot, state);
        row->onReplace = [this, slot] { chooseIRForSlot (slot); };
        row->onRemove = [this, slot] { removeSlot (slot); };
        addAndMakeVisible (*row);
    }

    setResizable (true, true);
    setResizeLimits (1040, 900, 2000, 1400);
    setSize (1480, 920);
    refreshSlots();
    startTimerHz (30);
}

void CabMicIRAudioProcessorEditor::timerCallback()
{
    audioProcessor.collectGarbage();

    // A preset or project recall may replace the IRs while the editor is open.
    if (audioProcessor.getRevision() != shownRevision)
        refreshSlots();
    else
        refreshBlend (false);

    if (AnalysisWorker::Result result; worker.fetch (result))
    {
        responseGraph.setCurve (std::move (result.magnitudeDb));
        std::array<juce::Point<float>, PhaseAlignmentAnalyzer::maximumPoints> display {};
        for (std::size_t i = 0; i < result.pointCount; ++i)
            display[i] = { static_cast<float> (result.points[i].x), static_cast<float> (result.points[i].y) };
        cabinetView.setPhaseAlignmentPoints (display, static_cast<int> (result.pointCount));
        phasePanel.setPoints (result.points, static_cast<int> (result.pointCount));
    }

    for (int slot = 0; slot < slotCount; ++slot)
        cabinetView.setSlotLevel (slot, audioProcessor.getIRSlotLevel (slot));
    levelAnimationPhase = std::fmod (levelAnimationPhase + 0.035f, 1.0f);
    cabinetView.advanceViewModeAnimations();
    cabinetView.setLevelAnimationPhase (levelAnimationPhase);
}

void CabMicIRAudioProcessorEditor::refreshSlots()
{
    shownRevision = audioProcessor.getRevision();
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        slots[index] = audioProcessor.getSlotInfo (slot);
        const auto& info = slots[index];
        const auto loaded = info.impulse != nullptr;
        const auto fileName = info.path.isEmpty() ? juce::String() : juce::File (info.path).getFileName();
        const auto name = loaded ? fileName
            : (info.path.isEmpty() ? juce::String ("Empty slot")
                                   : juce::String::fromUTF8 ("Missing — ") + fileName);

        rows[index]->setContent (name, loaded, info.path.isNotEmpty());
        cabinetView.setSlotName (slot, loaded ? name : juce::String ("Empty"));
        if (! loaded && info.path.isNotEmpty())
            showStatus ("Saved IR file is missing: " + fileName);
    }

    addIRButton.setEnabled (findFreeSlot() >= 0);
    compareAButton.setToggleState (audioProcessor.getActiveComparisonSlot() == 0, juce::dontSendNotification);
    compareBButton.setToggleState (audioProcessor.getActiveComparisonSlot() == 1, juce::dontSendNotification);
    refreshBlend (true);
}

void CabMicIRAudioProcessorEditor::refreshBlend (bool force)
{
    const auto controls = audioProcessor.getBlendControls();
    const auto tolerance = static_cast<double> (
        audioProcessor.parameters.getRawParameterValue ("phaseToleranceDegrees")->load());
    const auto sampleRate = audioProcessor.getCurrentSampleRate();

    if (! force && controls == shownControls
        && juce::exactlyEqual (tolerance, shownTolerance) && juce::exactlyEqual (sampleRate, shownSampleRate))
        return;   // nothing changed: no recalculation and no repaint

    shownControls = controls;
    shownTolerance = tolerance;
    shownSampleRate = sampleRate;

    std::array<RadialMixer::IRControl, slotCount> impulses {};
    for (std::size_t i = 0; i < impulses.size(); ++i)
    {
        const auto& slot = controls.slots[i];
        impulses[i] = { slot.angleDegrees, slot.occupied, slot.mute, slot.solo };
        cabinetView.setSlotAngle (static_cast<int> (i), static_cast<float> (slot.angleDegrees));
        cabinetView.setSlotState (static_cast<int> (i), slot.solo, slot.mute, slot.invertPhase);
    }

    RadialMixer::Settings settings;
    settings.distanceControlsGain = controls.distanceControlsGain;
    settings.distanceControlsDelay = controls.distanceControlsDelay;
    settings.maximumDelayMs = controls.maximumDelayMs;
    const auto results = RadialMixer::calculate ({ controls.micX, controls.micY }, impulses, settings);
    const auto influence = RadialMixer::influenceWeights (impulses, results);
    const auto mix = computeBlend (controls);   // includes onset alignment

    for (std::size_t i = 0; i < impulses.size(); ++i)
    {
        cabinetView.setSlotDistanceInfo (static_cast<int> (i), 0, juce::Decibels::gainToDecibels (results[i].gain),
                                         static_cast<float> (mix[i].delayMs));
        cabinetView.setSlotWeight (static_cast<int> (i), influence[i], 0);
    }
    cabinetView.repaint();
    phasePanel.setVisible (controls.distanceControlsDelay);

    AnalysisWorker::Job job;
    job.controls = controls;
    for (std::size_t i = 0; i < job.impulses.size(); ++i)
        job.impulses[i] = slots[i].impulse;
    job.sampleRate = sampleRate;
    job.toleranceDegrees = tolerance;
    worker.submit (std::move (job));
}

int CabMicIRAudioProcessorEditor::findFreeSlot() const
{
    for (int slot = 0; slot < slotCount; ++slot)
        if (slots[static_cast<std::size_t> (slot)].path.isEmpty())
            return slot;
    return -1;
}

void CabMicIRAudioProcessorEditor::showStatus (const juce::String& message)
{
    statusLabel.setText (message, juce::dontSendNotification);
}

void CabMicIRAudioProcessorEditor::chooseIRForSlot (int slot)
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load guitar cabinet impulse response",
        juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this, slot] (const juce::FileChooser& chooser)
        {
            const auto file = chooser.getResult();
            if (file == juce::File()) return;
            const auto result = audioProcessor.loadIR (slot, file);
            showStatus (result.wasOk() ? "Loaded " + file.getFileName() + " into point " + juce::String (slot + 1) + "."
                                       : result.getErrorMessage());
            if (result.wasOk())
            {
                cabinetView.setSelectedSlot (slot);
                refreshSlots();
            }
        });
}

void CabMicIRAudioProcessorEditor::removeSlot (int slot)
{
    for (const auto* suffix : { "Solo", "Mute" })
        if (auto* parameter = audioProcessor.parameters.getParameter (slotParameterId (slot, suffix)))
            parameter->setValueNotifyingHost (0.0f);
    audioProcessor.removeIR (slot);
    refreshSlots();
    showStatus ("IR point " + juce::String (slot + 1) + " removed.");
}

void CabMicIRAudioProcessorEditor::exportBlend()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Export the IR blend",
        juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("CabMicIR blend.wav"), "*.wav");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& chooser)
        {
            auto file = chooser.getResult();
            if (file == juce::File()) return;
            file = file.withFileExtension ("wav");
            const auto result = audioProcessor.exportBlend (file);
            showStatus (result.wasOk() ? "Exported " + file.getFileName() : result.getErrorMessage());
        });
}

void CabMicIRAudioProcessorEditor::distributeImpulsePoints (bool random)
{
    std::array<RadialMixer::IRControl, slotCount> impulses {};
    for (std::size_t i = 0; i < impulses.size(); ++i)
    {
        impulses[i].loaded = slots[i].impulse != nullptr;
        impulses[i].angleDegrees = audioProcessor.getSlotAngle (static_cast<int> (i));
    }

    if (random)
        RadialMixer::distributeRandomly (impulses, static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt()));
    else
        RadialMixer::distributeEvenly (impulses);

    for (std::size_t i = 0; i < impulses.size(); ++i)
        if (impulses[i].loaded)
            audioProcessor.setSlotAngle (static_cast<int> (i), static_cast<float> (impulses[i].angleDegrees));

    refreshBlend (false);
    showStatus (random ? "Loaded IR points have been randomized around the rim."
                       : "Loaded IR points are now equally spaced around the rim.");
}

void CabMicIRAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
}

void CabMicIRAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (64);
    titleLabel.setBounds (header.removeFromLeft (230));
    compareAButton.setBounds (header.removeFromLeft (40).reduced (2, 14));
    compareBButton.setBounds (header.removeFromLeft (40).reduced (2, 14));
    header.removeFromLeft (8);
    exportButton.setBounds (header.removeFromLeft (110).reduced (2, 14));

    auto scaleArea = header.removeFromRight (3 * 58 + 2 * 5);
    for (auto& button : scaleButtons)
        button.setBounds (scaleArea.removeFromLeft (58).reduced (2, 14));
    auto knobs = header.removeFromRight (2 * 118 + 8);
    for (const auto& [label, slider] : { std::pair { &wetLabel, &wetSlider }, std::pair { &outputLabel, &outputSlider } })
    {
        auto group = knobs.removeFromLeft (118).reduced (3, 0);
        label->setBounds (group.removeFromTop (14));
        slider->setBounds (group.reduced (12, 0));
    }

    auto footer = area.removeFromBottom (112);
    phasePanel.setBounds (footer.removeFromTop (48).reduced (1, 2));
    auto options = footer.removeFromTop (34).reduced (1, 2);
    alignButton.setBounds (options.removeFromLeft (150).reduced (2, 1));
    options.removeFromLeft (12);
    maximumDelayLabel.setBounds (options.removeFromLeft (125));
    maximumDelaySlider.setBounds (options.removeFromLeft (300));
    statusLabel.setBounds (footer);

    auto rightPanel = area.removeFromRight (420).reduced (8, 2);
    auto viewControls = area.removeFromLeft (54);
    for (auto* button : { &namesButton, &levelsButton, &graphButton })
        button->setBounds (viewControls.removeFromTop (48).withSizeKeepingCentre (44, 44));
    if (responseGraph.isVisible())
        responseGraph.setBounds (area.removeFromBottom (juce::jmax (150, area.getHeight() / 4)).reduced (3, 2));
    cabinetView.setBounds (area.reduced (3, 4));

    slotHeading.setBounds (rightPanel.removeFromTop (28));
    auto distributionRow = rightPanel.removeFromTop (36).reduced (1, 1);
    randomizeButton.setBounds (distributionRow.removeFromLeft (distributionRow.getWidth() / 2).reduced (2, 0));
    evenlySpaceButton.setBounds (distributionRow.reduced (2, 0));
    auto distanceRow = rightPanel.removeFromTop (36).reduced (1, 1);
    distanceGainButton.setBounds (distanceRow.removeFromLeft (distanceRow.getWidth() / 2).reduced (2, 0));
    distanceDelayButton.setBounds (distanceRow.reduced (2, 0));

    for (auto& row : rows)
        row->setBounds (rightPanel.removeFromTop (SlotRow::height));
    addIRButton.setBounds (rightPanel.removeFromBottom (46).reduced (1, 2));
}
