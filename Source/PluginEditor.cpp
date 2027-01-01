#include "PluginEditor.h"
#include "Parameters.h"

#include <algorithm>
#include <cmath>

using namespace cabmicir;

CabMicIRAudioProcessorEditor::CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& owner)
    : juce::AudioProcessorEditor (&owner), audioProcessor (owner),
      cabinetView (owner.parameters), phasePanel (owner.parameters)
{
    setLookAndFeel (&look);
    auto& state = owner.parameters;
    const auto label = [this] (juce::Label& l, const juce::String& value, float size, bool bold, juce::Colour colour)
    {
        l.setText (value, juce::dontSendNotification);
        l.setFont (theme::font (size, bold));
        l.setColour (juce::Label::textColourId, colour);
        l.setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (l);
    };
    label (titleLabel, "CabMicIR Spatial", 21.0f, true, theme::foreground);
    label (slotHeading, "Impulse responses", 14.0f, true, theme::foreground);
    label (statusLabel, {}, 12.0f, false, theme::muted);
    label (wetLabel, "Mix", 12.0f, false, theme::muted);
    label (outputLabel, "Output", 12.0f, false, theme::muted);
    label (maximumDelayLabel, "Max delay", 12.0f, false, theme::muted);
    label (delayHeading, "Delay and alignment", 12.0f, true, theme::foreground);
    label (phaseHeading, "Find in-phase mic positions", 12.0f, true, theme::foreground);
    statusLabel.setJustificationType (juce::Justification::centredRight);

    const auto button = [this] (juce::TextButton& b, const juce::String& tip)
    {
        b.setTooltip (tip);
        addAndMakeVisible (b);
    };

    addAndMakeVisible (cabinetView);
    addAndMakeVisible (responseGraph);
    addAndMakeVisible (phasePanel);
    cabinetView.onSlotClicked = [this] (int slot) { selectSlot (slot); };
    cabinetView.onPhasePointClicked = [this] (int index) { phasePanel.choose (index); };
    cabinetView.onMicMoved = [this] { refreshBlend (false); };
    cabinetView.onSlotMoved = [this] (int slot, float angle)
    {
        audioProcessor.setSlotAngle (slot, angle);
        refreshBlend (false);
    };
    phasePanel.onChoose = [this] (const PhaseAlignmentAnalyzer::Point& point) { moveMicTo (point); };

    button (addIRButton, "Load a WAV impulse response into the next free slot");
    addIRButton.onClick = [this]
    {
        if (const auto slot = findFreeSlot(); slot >= 0) chooseIRForSlot (slot);
    };
    button (randomizeButton, "Place the IRs randomly around the rim");
    button (evenlySpaceButton, "Space the IRs evenly around the rim");
    randomizeButton.onClick = [this] { distributeImpulsePoints (true); };
    evenlySpaceButton.onClick = [this] { distributeImpulsePoints (false); };

    button (distanceGainButton, "The farther an IR is from the mic, the quieter it gets");
    button (distanceDelayButton, "The farther an IR is from the mic, the later it arrives");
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

    const auto ui = owner.getUiState();
    button (namesButton, "Show file names on the field");
    button (levelsButton, "Animate each path with the level of its IR");
    button (graphButton, "Show the frequency response");
    const std::array<std::pair<juce::TextButton*, const char*>, 3> views {{
        { &namesButton, "names" }, { &levelsButton, "levels" }, { &graphButton, "graph" } }};
    for (const auto& [view, key] : views)
    {
        view->setClickingTogglesState (true);
        // View switches are secondary: quieter than the toggles that change the sound.
        view->setColour (juce::TextButton::buttonOnColourId, theme::line);
        view->setColour (juce::TextButton::textColourOnId, theme::foreground);
        view->setColour (juce::TextButton::textColourOffId, theme::muted);
        view->setToggleState (static_cast<bool> (ui.getProperty (key, true)), juce::dontSendNotification);
    }
    cabinetView.setNamesVisible (namesButton.getToggleState(), false);
    cabinetView.setLevelsVisible (levelsButton.getToggleState(), false);
    responseGraph.setVisible (graphButton.getToggleState());
    namesButton.onClick = [this] { cabinetView.setNamesVisible (namesButton.getToggleState()); saveUiState(); };
    levelsButton.onClick = [this] { cabinetView.setLevelsVisible (levelsButton.getToggleState()); saveUiState(); };
    graphButton.onClick = [this]
    {
        responseGraph.setVisible (graphButton.getToggleState());
        resized();
        saveUiState();
    };

    delayMoreButton.setClickingTogglesState (true);
    delayMoreButton.setColour (juce::TextButton::buttonOnColourId, theme::line);
    delayMoreButton.setColour (juce::TextButton::textColourOnId, theme::foreground);
    button (delayMoreButton, "Show or hide the maximum distance delay");
    delayMoreButton.onClick = [this] { showMaximumDelay (delayMoreButton.getToggleState()); };

    button (compareAButton, "Comparison setup A");
    button (compareBButton, "Comparison setup B (starts as a copy of A)");
    compareAButton.onClick = [this] { audioProcessor.selectComparisonSlot (0); refreshSlots(); };
    compareBButton.onClick = [this] { audioProcessor.selectComparisonSlot (1); refreshSlots(); };
    button (exportButton, "Save the current IR blend as one WAV (without dry/wet and output level)");
    exportButton.onClick = [this] { exportBlend(); };

    const std::array<std::pair<int, const char*>, 4> scales {{ { 75, "75%" }, { 100, "100%" }, { 125, "125%" }, { 150, "150%" } }};
    for (const auto& [value, name] : scales)
        scaleBox.addItem (name, value);
    const auto scale = juce::jlimit (75, 150, static_cast<int> (ui.getProperty ("scale", 100)));
    scaleBox.setSelectedId (scale, juce::dontSendNotification);
    scaleBox.setTooltip ("Interface scale");
    scaleBox.onChange = [this]
    {
        setScaleFactor (static_cast<float> (scaleBox.getSelectedId()) / 100.0f);
        saveUiState();
    };
    addAndMakeVisible (scaleBox);

    const std::array<juce::Slider*, 3> sliders { &wetSlider, &outputSlider, &maximumDelaySlider };
    const std::array<const char*, 3> ids { "dryWet", "outputGainDb", "maxDelayMs" };
    for (std::size_t i = 0; i < sliders.size(); ++i)
    {
        auto& slider = *sliders[i];
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 22);
        addAndMakeVisible (slider);
        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            state, ids[i], slider);
    }
    wetSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    outputSlider.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
    maximumDelaySlider.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " ms"; };
    wetSlider.setDoubleClickReturnValue (true, 100.0);
    outputSlider.setDoubleClickReturnValue (true, 0.0);
    maximumDelaySlider.setDoubleClickReturnValue (true, 12.0);
    for (auto* slider : sliders)
        slider->updateText();

    for (int slot = 0; slot < slotCount; ++slot)
    {
        auto& card = cards[static_cast<std::size_t> (slot)];
        card = std::make_unique<SlotCard> (slot, state);
        card->onSelect = [this, slot] { selectSlot (slot); };
        card->onReplace = [this, slot] { chooseIRForSlot (slot); };
        card->onRemove = [this, slot] { removeSlot (slot); };
        addChildComponent (*card);
    }

    const auto width = static_cast<int> (ui.getProperty ("width", 1440));
    const auto height = static_cast<int> (ui.getProperty ("height", 900));
    setResizable (true, true);
    setResizeLimits (1180, 760, 2400, 1600);
    setSize (juce::jlimit (1180, 2400, width), juce::jlimit (760, 1600, height));
    if (scale != 100)
        setScaleFactor (static_cast<float> (scale) / 100.0f);
    showMaximumDelay (static_cast<bool> (ui.getProperty ("delayShown", false)));
    sendLookAndFeelChange();   // slider number boxes made before being added pick up the look
    restoringUi = false;
    refreshSlots();
    startTimerHz (30);
}

CabMicIRAudioProcessorEditor::~CabMicIRAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void CabMicIRAudioProcessorEditor::showMaximumDelay (bool shouldShow)
{
    delayMoreButton.setToggleState (shouldShow, juce::dontSendNotification);
    delayMoreButton.setButtonText (shouldShow ? "<<" : ">>");
    maximumDelayLabel.setVisible (shouldShow);
    maximumDelaySlider.setVisible (shouldShow);
    resized();
    repaint();
}

void CabMicIRAudioProcessorEditor::saveUiState()
{
    if (restoringUi) return;
    juce::ValueTree ui ("UI");
    ui.setProperty ("width", getWidth(), nullptr);
    ui.setProperty ("height", getHeight(), nullptr);
    ui.setProperty ("scale", scaleBox.getSelectedId(), nullptr);
    ui.setProperty ("names", namesButton.getToggleState(), nullptr);
    ui.setProperty ("levels", levelsButton.getToggleState(), nullptr);
    ui.setProperty ("graph", graphButton.getToggleState(), nullptr);
    ui.setProperty ("delayShown", delayMoreButton.getToggleState(), nullptr);
    audioProcessor.setUiState (ui);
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
        responseGraph.setCurves (std::move (result.magnitudeDb), std::move (result.selectedDb), result.selectedSlot);
        phasePanel.setPoints (result.points, static_cast<int> (result.pointCount));
        phasePoints.clear();
        for (std::size_t i = 0; i < result.pointCount; ++i)
            phasePoints.push_back ({ { static_cast<float> (result.points[i].x), static_cast<float> (result.points[i].y) },
                                     static_cast<float> (result.points[i].phaseDeviationDegrees) });
        showPhasePoints();
    }

    if (statusTime != 0 && juce::Time::getMillisecondCounter() - statusTime > 6000)
        showStatus ({});

    for (int slot = 0; slot < slotCount; ++slot)
        cabinetView.setSlotLevel (slot, audioProcessor.getIRSlotLevel (slot));
    animationPhase = std::fmod (animationPhase + 0.035f, 1.0f);
    cabinetView.animate (animationPhase);
}

void CabMicIRAudioProcessorEditor::showPhasePoints()
{
    if (phasePanel.getCount() > 0)
        cabinetView.setPhasePoints (phasePoints, phasePanel.getChosen());
    else
        cabinetView.setPhasePoints ({}, -1);
}

void CabMicIRAudioProcessorEditor::moveMicTo (const PhaseAlignmentAnalyzer::Point& point)
{
    for (const auto& [id, value] : { std::pair { "micAX", point.x }, std::pair { "micAY", point.y } })
        if (auto* parameter = audioProcessor.parameters.getParameter (id))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (50.0f + 50.0f * static_cast<float> (value)));
            parameter->endChangeGesture();
        }
    refreshBlend (false);
    showPhasePoints();
}

void CabMicIRAudioProcessorEditor::selectSlot (int slot)
{
    if (slot == selectedSlot) return;
    selectedSlot = slot;
    for (int i = 0; i < slotCount; ++i)
        cards[static_cast<std::size_t> (i)]->setExpanded (i == slot);
    cabinetView.setSelectedSlot (slot);
    resized();
    refreshBlend (true);
}

void CabMicIRAudioProcessorEditor::refreshSlots()
{
    shownRevision = audioProcessor.getRevision();
    int used = 0;
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        slots[index] = audioProcessor.getSlotInfo (slot);
        const auto& info = slots[index];
        const auto assigned = info.path.isNotEmpty();
        cards[index]->setContent (assigned ? juce::File (info.path).getFileNameWithoutExtension() : juce::String(),
                                  assigned && info.impulse == nullptr);
        cards[index]->setVisible (assigned);
        used += assigned ? 1 : 0;
    }

    // Keep an IR selected whenever there is one.
    if (selectedSlot < 0 || slots[static_cast<std::size_t> (selectedSlot)].path.isEmpty())
    {
        selectedSlot = -1;
        for (int slot = 0; slot < slotCount && selectedSlot < 0; ++slot)
            if (slots[static_cast<std::size_t> (slot)].path.isNotEmpty())
                selectedSlot = slot;
    }
    for (int i = 0; i < slotCount; ++i)
        cards[static_cast<std::size_t> (i)]->setExpanded (i == selectedSlot);
    cabinetView.setSelectedSlot (selectedSlot);

    slotHeading.setText ("Impulse responses  " + juce::String (used) + " / " + juce::String (slotCount),
                         juce::dontSendNotification);
    addIRButton.setEnabled (findFreeSlot() >= 0);
    compareAButton.setToggleState (audioProcessor.getActiveComparisonSlot() == 0, juce::dontSendNotification);
    compareBButton.setToggleState (audioProcessor.getActiveComparisonSlot() == 1, juce::dontSendNotification);
    resized();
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

    const auto mix = computeBlend (controls);

    // The percentages show each IR's distance-aware influence (closer in level or in time
    // counts for more), as the original interface did.
    std::array<RadialMixer::IRControl, slotCount> radial {};
    for (std::size_t i = 0; i < radial.size(); ++i)
    {
        const auto& slot = controls.slots[i];
        radial[i] = { slot.angleDegrees, slot.occupied, slot.mute, slot.solo };
    }
    RadialMixer::Settings settings;
    settings.distanceControlsGain = controls.distanceControlsGain;
    settings.distanceControlsDelay = controls.distanceControlsDelay;
    settings.maximumDelayMs = controls.maximumDelayMs;
    const auto influence = RadialMixer::influenceWeights (
        radial, RadialMixer::calculate ({ controls.micX, controls.micY }, radial, settings));

    int audible = 0;
    for (int i = 0; i < slotCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        const auto& slot = controls.slots[index];
        audible += slot.occupied && mix[index].weight > 0.0f ? 1 : 0;
        cabinetView.setSlot (i, { juce::File (slots[index].path).getFileName(), slot.occupied, slot.solo, slot.mute,
                                  slot.invertPhase,
                                  controls.distanceControlsDelay || controls.alignOnsets,
                                  static_cast<float> (slot.angleDegrees), influence[index],
                                  juce::Decibels::gainToDecibels (mix[index].gain),
                                  static_cast<float> (mix[index].delayMs) });
    }
    cabinetView.repaint();   // the microphone may have moved

    phasePanel.setUnavailable (! controls.distanceControlsDelay ? "Needs \"Distance sets delay\""
                               : audible < 2 ? "Needs two audible IRs" : "");
    showPhasePoints();

    AnalysisWorker::Job job;
    job.controls = controls;
    for (std::size_t i = 0; i < job.impulses.size(); ++i)
        job.impulses[i] = slots[i].impulse;
    job.sampleRate = sampleRate;
    job.toleranceDegrees = tolerance;
    job.selectedSlot = selectedSlot;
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
    statusTime = message.isEmpty() ? 0 : juce::Time::getMillisecondCounter();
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
            showStatus (result.wasOk() ? "Loaded " + file.getFileName() : result.getErrorMessage());
            if (result.wasOk())
            {
                selectedSlot = slot;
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
    showStatus ("IR " + juce::String (slot + 1) + " removed");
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
}

void CabMicIRAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    // A restrained top-to-bottom tonal shift gives the workspace depth without
    // competing with the spatial field or frequency response.
    g.setGradientFill (juce::ColourGradient (theme::panel.brighter (0.12f), 0.0f, 0.0f,
                                             theme::background, 0.0f, 110.0f, false));
    g.fillRect (getLocalBounds().removeFromTop (66));

    g.setColour (theme::panel);
    g.fillRoundedRectangle (delayArea.toFloat(), 10.0f);
    g.fillRoundedRectangle (phaseArea.toFloat(), 10.0f);
}

void CabMicIRAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (18);

    // Header: product identity at left, global output controls at right.
    auto header = area.removeFromTop (48);
    titleLabel.setBounds (header.removeFromLeft (208));
    compareAButton.setBounds (header.removeFromLeft (36).reduced (0, 5));
    header.removeFromLeft (5);
    compareBButton.setBounds (header.removeFromLeft (36).reduced (0, 5));
    header.removeFromLeft (12);
    exportButton.setBounds (header.removeFromLeft (112).reduced (0, 5));
    scaleBox.setBounds (header.removeFromRight (82).reduced (0, 7));
    header.removeFromRight (14);
    outputSlider.setBounds (header.removeFromRight (214).reduced (0, 2));
    outputLabel.setBounds (header.removeFromRight (52));
    header.removeFromRight (12);
    wetSlider.setBounds (header.removeFromRight (204).reduced (0, 2));
    wetLabel.setBounds (header.removeFromRight (34));
    area.removeFromTop (12);

    // A stable footer keeps alignment tools grouped and easy to scan.
    auto footer = area.removeFromBottom (94);
    area.removeFromBottom (12);
    delayArea = footer.removeFromLeft (delayMoreButton.getToggleState()
                                           ? juce::roundToInt (footer.getWidth() * 0.43f) : 230);
    footer.removeFromLeft (12);
    phaseArea = footer;
    auto delayContent = delayArea.reduced (14, 10);
    delayHeading.setBounds (delayContent.removeFromTop (22));
    delayContent.removeFromTop (7);
    auto delayRow = delayContent.removeFromTop (34);
    alignButton.setBounds (delayRow.removeFromLeft (138).reduced (0, 2));
    delayRow.removeFromLeft (7);
    delayMoreButton.setBounds (delayRow.removeFromLeft (38).reduced (0, 2));
    delayRow.removeFromLeft (10);
    maximumDelayLabel.setBounds (delayRow.removeFromLeft (72));
    maximumDelaySlider.setBounds (delayRow);
    auto phaseContent = phaseArea.reduced (14, 10);
    phaseHeading.setBounds (phaseContent.removeFromTop (22));
    phaseContent.removeFromTop (7);
    phasePanel.setBounds (phaseContent.removeFromTop (34));

    // The right rail is deliberately fixed in proportion, while the spatial
    // field receives the remaining width and remains the dominant focal area.
    auto side = area.removeFromRight (juce::jlimit (390, 470, area.getWidth() * 32 / 100));
    area.removeFromRight (14);

    auto toolbar = area.removeFromTop (34);
    for (auto* view : { &namesButton, &levelsButton, &graphButton })
    {
        view->setBounds (toolbar.removeFromLeft (76).reduced (0, 3));
        toolbar.removeFromLeft (5);
    }
    statusLabel.setBounds (toolbar);
    area.removeFromTop (8);

    if (responseGraph.isVisible())
    {
        responseGraph.setBounds (area.removeFromBottom (juce::jlimit (176, 238, area.getHeight() * 25 / 100)));
        area.removeFromBottom (10);
    }
    cabinetView.setBounds (area);

    auto heading = side.removeFromTop (34);
    evenlySpaceButton.setBounds (heading.removeFromRight (104).reduced (0, 3));
    heading.removeFromRight (5);
    randomizeButton.setBounds (heading.removeFromRight (70).reduced (0, 3));
    slotHeading.setBounds (heading);
    side.removeFromTop (7);

    auto distance = side.removeFromTop (34);
    distanceGainButton.setBounds (distance.removeFromLeft (distance.getWidth() / 2 - 4).reduced (0, 2));
    distance.removeFromLeft (8);
    distanceDelayButton.setBounds (distance.reduced (0, 2));
    side.removeFromTop (8);

    for (auto& card : cards)
        if (card != nullptr && card->isVisible())
        {
            card->setBounds (side.removeFromTop (card->isExpanded() ? SlotCard::expandedHeight
                                                                    : SlotCard::collapsedHeight));
            side.removeFromTop (5);
        }
    addIRButton.setBounds (side.removeFromTop (38).reduced (0, 1));
    saveUiState();
}