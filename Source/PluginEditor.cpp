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
    label (delayHeading, "Distance and position", 12.0f, true, theme::foreground);
    label (phaseHeading, "Find in-phase mic positions", 12.0f, true, theme::foreground);
    statusLabel.setJustificationType (juce::Justification::centredRight);
    const std::array<const char*, SlotCard::knobCount> headings { "Volume", "Pan", "Low cut", "High cut" };
    for (std::size_t i = 0; i < columnHeadings.size(); ++i)
    {
        label (columnHeadings[i], headings[i], 11.0f, true, theme::muted);
        columnHeadings[i].setJustificationType (juce::Justification::centred);
    }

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
    randomizeButton.setComponentID ("randomize");
    evenlySpaceButton.setComponentID ("evenly");
    randomizeButton.onClick = [this] { distributeImpulsePoints (true); };
    evenlySpaceButton.onClick = [this] { distributeImpulsePoints (false); };

    button (distanceGainButton, "The farther an IR is from the mic, the quieter it gets");
    button (distanceDelayButton, "The farther an IR is from the mic, the later it arrives");
    button (alignButton, "Delay earlier IRs so that all onsets coincide (files are not modified)");
    button (positionPanButton, "IRs on the left of the field play left, on the right play right (stereo output)");
    const std::array<std::pair<juce::TextButton*, const char*>, 4> toggles {{
        { &distanceGainButton, "distanceGainEnabled" }, { &distanceDelayButton, "distanceDelayEnabled" },
        { &alignButton, "alignOnsets" }, { &positionPanButton, "panFollowsPosition" } }};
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
        view->setComponentID (key);
        // View switches are secondary: quieter than the toggles that change the sound.
        view->setColour (juce::TextButton::buttonOnColourId, theme::raised);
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
        if (i < 2)
        {
            // Mix and Output are knobs with the value underneath; the delay stays a slider.
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
        }
        else
        {
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 22);
        }
        addAndMakeVisible (slider);
        sliderAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            state, ids[i], slider);
    }
    wetSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    outputSlider.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
    maximumDelaySlider.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " ms"; };
    wetSlider.setDoubleClickReturnValue (true, 100.0);
    outputSlider.setDoubleClickReturnValue (true, 0.0);
    maximumDelaySlider.setDoubleClickReturnValue (true, 24.0);
    for (auto* slider : sliders)
        slider->updateText();

    for (int slot = 0; slot < slotCount; ++slot)
    {
        auto& card = cards[static_cast<std::size_t> (slot)];
        card = std::make_unique<SlotCard> (slot, state);
        card->onSelect = [this, slot] { selectSlot (slot); };
        card->onReplace = [this, slot] { chooseIRForSlot (slot); };
        card->onRemove = [this, slot] { removeSlot (slot); };
        cardList.addChildComponent (*card);
    }
    cardList.addAndMakeVisible (addIRButton);
    cardViewport.setViewedComponent (&cardList, false);
    cardViewport.setScrollBarsShown (true, false);
    cardViewport.setScrollBarThickness (8);
    addAndMakeVisible (cardViewport);

    const auto width = static_cast<int> (ui.getProperty ("width", 1280));
    const auto height = static_cast<int> (ui.getProperty ("height", 840));
    setResizable (true, true);
    setResizeLimits (1100, 700, 2200, 1500);
    setSize (juce::jlimit (1100, 2200, width), juce::jlimit (700, 1500, height));
    if (scale != 100)
        setScaleFactor (static_cast<float> (scale) / 100.0f);
    sendLookAndFeelChange();   // slider number boxes made before being added pick up the look
    restoringUi = false;
    refreshSlots();
    startTimerHz (30);
}

CabMicIRAudioProcessorEditor::~CabMicIRAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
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
        cards[static_cast<std::size_t> (i)]->setSelected (i == slot);
    cabinetView.setSelectedSlot (slot);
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
        cards[static_cast<std::size_t> (i)]->setSelected (i == selectedSlot);
    cabinetView.setSelectedSlot (selectedSlot);

    slotHeading.setText ("Impulse responses  " + juce::String (used) + " / " + juce::String (slotCount),
                         juce::dontSendNotification);
    addIRButton.setEnabled (findFreeSlot() >= 0);
    compareAButton.setToggleState (audioProcessor.getActiveComparisonSlot() == 0, juce::dontSendNotification);
    compareBButton.setToggleState (audioProcessor.getActiveComparisonSlot() == 1, juce::dontSendNotification);
    layoutCards();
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

    // With no delay range the delay switch cannot do anything, so it is disabled.
    const auto delayRange = controls.maximumDelayMs > 0.0;
    const auto distanceDelays = controls.distanceControlsDelay && delayRange;
    distanceDelayButton.setEnabled (delayRange);
    distanceDelayButton.setTooltip (delayRange ? "The farther an IR is from the mic, the later it arrives"
                                               : "Raise Max delay above 0 ms to use this");
    cabinetView.setStereoSides (controls.panFollowsPosition);
    for (int i = 0; i < slotCount; ++i)
        cards[static_cast<std::size_t> (i)]->setAutomaticPan (
            controls.panFollowsPosition, panForAngle (controls.slots[static_cast<std::size_t> (i)].angleDegrees));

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
                                  distanceDelays || controls.alignOnsets,
                                  static_cast<float> (slot.angleDegrees), influence[index],
                                  juce::Decibels::gainToDecibels (mix[index].gain),
                                  static_cast<float> (mix[index].delayMs) });
    }
    cabinetView.repaint();   // the microphone may have moved

    phasePanel.setUnavailable (! distanceDelays ? "Needs distance delay"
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
    g.setColour (theme::panel);
    g.fillRoundedRectangle (delayArea.toFloat(), 8.0f);
    g.fillRoundedRectangle (phaseArea.toFloat(), 8.0f);
}

void CabMicIRAudioProcessorEditor::layoutCards()
{
    const auto width = cardViewport.getWidth();
    const auto count = static_cast<int> (std::count_if (cards.begin(), cards.end(),
        [] (const auto& card) { return card != nullptr && card->isVisible(); }));
    const auto addHeight = count < slotCount ? 34 : 0;
    const auto total = count * (SlotCard::height + 3) + addHeight;
    // Make room for the scroll bar only when the list does not fit.
    const auto inner = total > cardViewport.getHeight() ? width - cardViewport.getScrollBarThickness() - 2 : width;

    int y = 0;
    for (auto& card : cards)
        if (card != nullptr && card->isVisible())
        {
            card->setBounds (0, y, inner, SlotCard::height);
            y += SlotCard::height + 3;
        }
    // Follows the last card, so it is where the next IR will appear.
    addIRButton.setVisible (count < slotCount);
    addIRButton.setBounds (0, y, inner, 34);
    cardList.setSize (inner, juce::jmax (1, total));

    for (int i = 0; i < SlotCard::knobCount; ++i)
    {
        const auto column = SlotCard::columnRange (inner, i);
        auto& heading = columnHeadings[static_cast<std::size_t> (i)];
        heading.setBounds (cardViewport.getX() + column.getStart(), cardViewport.getY() - 15, column.getLength(), 14);
    }
}

void CabMicIRAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (12);

    auto header = area.removeFromTop (50);
    auto row = header.withSizeKeepingCentre (header.getWidth(), 32);
    titleLabel.setBounds (row.removeFromLeft (190));
    compareAButton.setBounds (row.removeFromLeft (34));
    row.removeFromLeft (4);
    compareBButton.setBounds (row.removeFromLeft (34));
    row.removeFromLeft (10);
    exportButton.setBounds (row.removeFromLeft (100));
    scaleBox.setBounds (row.removeFromRight (78));
    header.removeFromRight (78 + 18);
    outputSlider.setBounds (header.removeFromRight (64));
    outputLabel.setBounds (header.removeFromRight (48).withSizeKeepingCentre (48, 20));
    header.removeFromRight (16);
    wetSlider.setBounds (header.removeFromRight (64));
    wetLabel.setBounds (header.removeFromRight (30).withSizeKeepingCentre (30, 20));
    area.removeFromTop (8);

    auto footer = area.removeFromBottom (96);
    area.removeFromBottom (8);
    phaseArea = footer.removeFromRight (juce::jlimit (300, 520, footer.getWidth() * 36 / 100));
    footer.removeFromRight (10);
    delayArea = footer;

    auto content = delayArea.reduced (12, 7);
    delayHeading.setBounds (content.removeFromTop (18));
    content.removeFromTop (4);
    auto switches = content.removeFromTop (28);
    const auto third = (switches.getWidth() - 12) / 3;
    distanceGainButton.setBounds (switches.removeFromLeft (third));
    switches.removeFromLeft (6);
    distanceDelayButton.setBounds (switches.removeFromLeft (third));
    switches.removeFromLeft (6);
    positionPanButton.setBounds (switches);
    content.removeFromTop (6);
    auto delayRow = content.removeFromTop (28);
    alignButton.setBounds (delayRow.removeFromRight (third));
    delayRow.removeFromRight (10);
    maximumDelayLabel.setBounds (delayRow.removeFromLeft (70));
    maximumDelaySlider.setBounds (delayRow);

    auto phaseContent = phaseArea.reduced (12, 7);
    phaseHeading.setBounds (phaseContent.removeFromTop (18));
    phaseContent.removeFromTop (3);
    phasePanel.setBounds (phaseContent);

    auto side = area.removeFromRight (juce::jlimit (390, 460, area.getWidth() * 31 / 100));
    area.removeFromRight (10);

    // Left rail: what the field shows, then how the IRs are arranged on it.
    auto rail = area.removeFromLeft (52);
    area.removeFromLeft (6);
    for (auto* view : { &namesButton, &levelsButton, &graphButton })
    {
        view->setBounds (rail.removeFromTop (48).withSizeKeepingCentre (50, 44));
    }
    rail.removeFromTop (18);
    for (auto* action : { &randomizeButton, &evenlySpaceButton })
        action->setBounds (rail.removeFromTop (48).withSizeKeepingCentre (50, 44));

    statusLabel.setBounds (area.removeFromTop (18));
    if (responseGraph.isVisible())
    {
        responseGraph.setBounds (area.removeFromBottom (juce::jlimit (130, 300, area.getHeight() * 28 / 100)));
        area.removeFromBottom (6);
    }
    cabinetView.setBounds (area);

    slotHeading.setBounds (side.removeFromTop (20));
    side.removeFromTop (17);   // column headings
    cardViewport.setBounds (side);
    layoutCards();
    saveUiState();
}
