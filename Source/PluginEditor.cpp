#include "PluginEditor.h"
#include "RadialMixer.h"
#include "PhaseAlignmentAnalyzer.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
const juce::Colour background (0xff171b20);
const juce::Colour foreground (0xffe7ebf0);
const juce::Colour muted (0xffaab3bd);
const juce::Colour accent (0xffffbd68);

class CenteredPanLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float,
                           const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height,
                                                    sliderPos, 0.0f, 0.0f, style, slider);
            return;
        }

        const auto cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        const auto left = static_cast<float> (x) + 5.0f;
        const auto right = static_cast<float> (x + width) - 5.0f;
        const auto centre = (left + right) * 0.5f;
        const auto pos = juce::jlimit (left, right, sliderPos);

        g.setColour (juce::Colour (0xff26313a));
        g.fillRoundedRectangle (left, cy - 2.0f, right - left, 4.0f, 2.0f);
        g.setColour (juce::Colour (0xff65717d));
        g.drawLine (centre, cy - 6.0f, centre, cy + 6.0f, 1.0f);

        g.setColour (juce::Colour (0xffffbd68));
        if (pos < centre)
            g.fillRoundedRectangle (pos, cy - 2.0f, centre - pos, 4.0f, 2.0f);
        else
            g.fillRoundedRectangle (centre, cy - 2.0f, pos - centre, 4.0f, 2.0f);

        g.setColour (slider.isEnabled() ? juce::Colour (0xffffd49b) : juce::Colour (0xff69737c));
        g.fillEllipse (pos - 5.0f, cy - 5.0f, 10.0f, 10.0f);
        g.setColour (juce::Colour (0xff171b20));
        g.drawEllipse (pos - 5.0f, cy - 5.0f, 10.0f, 10.0f, 1.0f);
    }
};


class IconButtonLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour&, bool highlighted, bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (1.5f);
        const auto id = button.getComponentID();
        auto fill = button.getToggleState() ? juce::Colour (0xff8a6738) : juce::Colour (0xff29333d);
        if (id == "solo" && button.getToggleState()) fill = juce::Colour (0xffa98532);
        if (id == "mute" && button.getToggleState()) fill = juce::Colour (0xffa83e43);
        if (id == "delete") fill = juce::Colour (0xff493039);
        if (down) fill = fill.brighter (0.18f);
        else if (highlighted) fill = fill.brighter (0.10f);
        g.setColour (fill);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (button.isEnabled() ? juce::Colour (0xff53616e) : juce::Colour (0xff343b42));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool, bool) override
    {
        const auto id = button.getComponentID();
        const auto active = button.getToggleState();
        const auto colour = button.isEnabled()
            ? (active ? juce::Colour (0xffffd49b) : juce::Colour (0xffd8e0e7))
            : juce::Colour (0xff68737d);
        g.setColour (colour);
        auto b = button.getLocalBounds().toFloat().reduced (5.0f);

        if (id == "randomize" || id == "evenly" || id == "distanceGain" || id == "distanceDelay"
            || id == "names" || id == "levels" || id == "previousPhase" || id == "nextPhase")
        {
            auto iconArea = b.removeFromTop (b.getHeight() * 0.58f);
            const auto cx = iconArea.getCentreX(), cy = iconArea.getCentreY();
            if (id == "randomize")
                for (const auto p : { juce::Point<float>{-8,-4}, {-1,5}, {7,-6}, {8,6}, {-7,7} })
                    g.fillEllipse (cx + p.x - 2.0f, cy + p.y - 2.0f, 4.0f, 4.0f);
            else if (id == "evenly")
                for (int i = -2; i <= 2; ++i)
                    g.fillRoundedRectangle (cx + static_cast<float> (i) * 5.0f - 1.2f, cy - 7.0f, 2.4f, 14.0f, 1.0f);
            else if (id == "names")
            {
                juce::Path eye;
                eye.startNewSubPath (cx - 11.0f, cy);
                eye.quadraticTo (cx, cy - 11.0f, cx + 11.0f, cy);
                eye.quadraticTo (cx, cy + 11.0f, cx - 11.0f, cy);
                g.strokePath (eye, juce::PathStrokeType (2.0f));
                g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
            }
            else if (id == "levels")
            {
                g.drawLine (cx - 11.0f, cy + 9.0f, cx + 11.0f, cy + 9.0f, 1.6f);
                g.fillRoundedRectangle (cx - 9.0f, cy + 1.0f, 4.0f, 8.0f, 1.0f);
                g.fillRoundedRectangle (cx - 2.0f, cy - 5.0f, 4.0f, 14.0f, 1.0f);
                g.fillRoundedRectangle (cx + 5.0f, cy - 11.0f, 4.0f, 20.0f, 1.0f);
            }
            else if (id == "previousPhase" || id == "nextPhase")
            {
                const auto direction = id == "previousPhase" ? -1.0f : 1.0f;
                const auto tipX = cx + direction * 8.0f;
                const auto tailX = cx - direction * 8.0f;
                g.drawLine (tailX, cy, tipX, cy, 2.0f);
                g.drawLine (tipX - direction * 5.0f, cy - 5.0f, tipX, cy, 2.0f);
                g.drawLine (tipX - direction * 5.0f, cy + 5.0f, tipX, cy, 2.0f);
            }
            else if (id == "distanceGain")
            {
                g.drawLine (cx - 10, cy + 7, cx - 10, cy - 7, 1.8f);
                g.drawLine (cx - 10, cy + 7, cx + 10, cy + 7, 1.8f);
                juce::Path curve; curve.startNewSubPath (cx - 7, cy + 3);
                curve.cubicTo (cx - 2, cy + 2, cx + 1, cy - 7, cx + 8, cy - 8);
                g.strokePath (curve, juce::PathStrokeType (2.0f));
                g.fillEllipse (cx + 5, cy - 11, 6, 6);
            }
            else
            {
                g.drawLine (cx - 10, cy, cx + 10, cy, 1.8f);
                g.drawLine (cx - 10, cy - 5, cx - 10, cy + 5, 1.8f);
                g.drawLine (cx + 10, cy - 5, cx + 10, cy + 5, 1.8f);
                g.drawLine (cx - 6, cy - 8, cx - 2, cy - 8, 1.8f);
                g.drawLine (cx + 2, cy + 8, cx + 6, cy + 8, 1.8f);
            }
            if (id == "distanceGain" || id == "distanceDelay")
            {
                auto textArea = b.toNearestInt();
                g.setFont (juce::Font (9.2f, juce::Font::bold));
                const auto arrowWidth = 18;
                const auto wordWidth = (textArea.getWidth() - arrowWidth - 4) / 2;
                auto sourceWord = textArea.removeFromLeft (wordWidth);
                auto arrowArea = textArea.removeFromLeft (arrowWidth + 4);
                auto targetWord = textArea;
                g.drawFittedText ("Distance", sourceWord, juce::Justification::centred, 1);
                g.drawFittedText (id == "distanceGain" ? "Gain" : "Delay",
                                  targetWord, juce::Justification::centred, 1);
                const auto midY = static_cast<float> (arrowArea.getCentreY());
                const auto x1 = static_cast<float> (arrowArea.getX() + 2);
                const auto x2 = static_cast<float> (arrowArea.getRight() - 3);
                g.drawLine (x1, midY, x2, midY, 1.5f);
                g.drawLine (x2 - 4.0f, midY - 3.0f, x2, midY, 1.5f);
                g.drawLine (x2 - 4.0f, midY + 3.0f, x2, midY, 1.5f);
            }
            else
            {
                g.setFont (juce::Font (10.0f, juce::Font::bold));
                const auto caption = id == "randomize" ? "Randomize"
                        : (id == "evenly" ? "Evenly Space"
                        : (id == "names" ? "Names"
                        : (id == "levels" ? "Levels"
                        : (id == "previousPhase" ? "Previous" : "Next"))));
                g.drawFittedText (caption, b.toNearestInt(), juce::Justification::centred, 1);
            }
            return;
        }

        const auto cx = b.getCentreX();
        const auto cy = b.getCentreY();
        const auto stroke = 2.0f;
        if (id == "phase")
        {
            // Polarity inversion: two opposing waveform lobes, not a prohibition sign.
            juce::Path positiveWave;
            positiveWave.startNewSubPath (cx - 6.0f, cy - 2.0f);
            positiveWave.cubicTo (cx - 4.0f, cy - 7.0f, cx - 1.0f, cy - 7.0f, cx + 1.0f, cy - 2.0f);
            positiveWave.cubicTo (cx + 3.0f, cy + 3.0f, cx + 4.0f, cy + 3.0f, cx + 6.0f, cy - 2.0f);
            g.strokePath (positiveWave, juce::PathStrokeType (1.8f));
            juce::Path invertedWave;
            invertedWave.startNewSubPath (cx - 6.0f, cy + 2.0f);
            invertedWave.cubicTo (cx - 4.0f, cy + 7.0f, cx - 1.0f, cy + 7.0f, cx + 1.0f, cy + 2.0f);
            invertedWave.cubicTo (cx + 3.0f, cy - 3.0f, cx + 4.0f, cy - 3.0f, cx + 6.0f, cy + 2.0f);
            g.strokePath (invertedWave, juce::PathStrokeType (1.8f));
        }
        else if (id == "solo" || id == "mute")
        {
            g.setFont (juce::Font (16.0f, juce::Font::bold));
            g.setColour (active ? juce::Colours::white : colour);
            g.drawText (id == "solo" ? "S" : "M", button.getLocalBounds(), juce::Justification::centred);
        }
        else if (id == "delete")
        {
            g.drawRoundedRectangle (cx - 6, cy - 4, 12, 11, 1.5f, stroke);
            g.drawLine (cx - 8, cy - 7, cx + 8, cy - 7, stroke);
            g.drawLine (cx - 3, cy - 9, cx + 3, cy - 9, stroke);
            g.drawLine (cx - 2, cy - 1, cx - 2, cy + 5, 1.2f);
            g.drawLine (cx + 2, cy - 1, cx + 2, cy + 5, 1.2f);
        }
        else if (id == "replace")
        {
            juce::Path arc;
            arc.addCentredArc (cx, cy, 7, 7, 0, -2.5f, 1.2f, true);
            g.strokePath (arc, juce::PathStrokeType (stroke));
            g.drawLine (cx + 5, cy - 6, cx + 9, cy - 6, stroke);
            g.drawLine (cx + 9, cy - 6, cx + 8, cy - 2, stroke);
        }
        else if (id == "distanceGain")
        {
            g.drawLine (cx - 8, cy - 5, cx + 8, cy - 5, stroke);
            g.drawLine (cx - 8, cy, cx + 8, cy, stroke);
            g.drawLine (cx - 8, cy + 5, cx + 8, cy + 5, stroke);
            g.fillEllipse (cx - 5, cy - 8, 6, 6);
            g.fillEllipse (cx + 2, cy - 3, 6, 6);
            g.fillEllipse (cx - 1, cy + 2, 6, 6);
        }
        else if (id == "distanceDelay")
        {
            g.drawEllipse (cx - 8, cy - 8, 16, 16, stroke);
            g.drawLine (cx, cy, cx, cy - 5, stroke);
            g.drawLine (cx, cy, cx + 5, cy + 2, stroke);
        }
    }
};

IconButtonLookAndFeel iconButtonLookAndFeel;

CenteredPanLookAndFeel centeredPanLookAndFeel;

float defaultAngleForSlot (int slot)
{
    return -90.0f + 45.0f * static_cast<float> (slot);
}
}

CabMicIRAudioProcessorEditor::CabMicIRAudioProcessorEditor (CabMicIRAudioProcessor& processor)
    : juce::AudioProcessorEditor (&processor), audioProcessor (processor), cabinetView (processor.parameters)
{
    titleLabel.setText ("CabMicIR Spatial", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, foreground);
    addAndMakeVisible (titleLabel);

    for (std::size_t i = 0; i < scaleButtons.size(); ++i)
    {
        auto& button = scaleButtons[i];
        button.setComponentID ("uiScale");
        button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        button.setColour (juce::TextButton::textColourOffId, foreground);
        button.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff735a35));
        button.onClick = [this, i]
        {
            const std::array<float, 3> factors { 0.50f, 0.75f, 1.00f };
            setScaleFactor (factors[i]);
            for (std::size_t j = 0; j < scaleButtons.size(); ++j)
                scaleButtons[j].setToggleState (j == i, juce::dontSendNotification);
        };
        button.setClickingTogglesState (false);
        addAndMakeVisible (button);
    }
    scaleButtons[2].setToggleState (true, juce::dontSendNotification);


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
    addIRButton.setButtonText ("Add IR");
    addIRButton.setComponentID ("addIR");
    addIRButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3b4652));
    addIRButton.setColour (juce::TextButton::textColourOffId, accent);
    addIRButton.onClick = [this] { chooseIRForNextSlot(); };

    randomizeIRButton.setComponentID ("randomize");
    randomizeIRButton.setLookAndFeel (&iconButtonLookAndFeel);
    evenlySpaceIRButton.setComponentID ("evenly");
    evenlySpaceIRButton.setLookAndFeel (&iconButtonLookAndFeel);
    randomizeIRButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    randomizeIRButton.setColour (juce::TextButton::textColourOffId, foreground);
    evenlySpaceIRButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    evenlySpaceIRButton.setColour (juce::TextButton::textColourOffId, foreground);
    randomizeIRButton.onClick = [this] { distributeImpulsePoints (true); };
    evenlySpaceIRButton.onClick = [this] { distributeImpulsePoints (false); };
    addAndMakeVisible (randomizeIRButton);
    addAndMakeVisible (evenlySpaceIRButton);

    // The single microphone is positioned directly in the field; obsolete legacy mic controls are intentionally absent.
    // Single-mic spatial controls are handled by the field; no legacy per-mic controls are shown.

    const std::array<juce::Slider*, 2> globalSliders { &wetSlider, &outputSlider };
    const std::array<juce::Label*, 2> globalLabels { &wetLabel, &outputLabel };
    const std::array<juce::String, 2> globalCaptions { "WET (%)", "Output level (dB)" };
    const std::array<juce::String, 2> globalIds { "dryWet", "outputGainDb" };
    for (std::size_t i = 0; i < globalSliders.size(); ++i)
    {
        addSlider (*globalSliders[i], *globalLabels[i], globalCaptions[i]);
        sliderAttachments[8U + i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, globalIds[i], *globalSliders[i]);
    }

    distanceGainButton.setButtonText ({});
    distanceGainButton.setComponentID ("distanceGain");
    distanceGainButton.setLookAndFeel (&iconButtonLookAndFeel);
    distanceGainButton.setTooltip ("Distance controls gain (toggle on/off)");
    distanceDelayButton.setButtonText ({});
    distanceDelayButton.setComponentID ("distanceDelay");
    distanceDelayButton.setLookAndFeel (&iconButtonLookAndFeel);
    distanceDelayButton.setTooltip ("Distance controls delay (toggle on/off)");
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

    previousPhaseButton.setComponentID ("previousPhase");
    nextPhaseButton.setComponentID ("nextPhase");
    previousPhaseButton.setLookAndFeel (&iconButtonLookAndFeel);
    nextPhaseButton.setLookAndFeel (&iconButtonLookAndFeel);
    previousPhaseButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    nextPhaseButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    previousPhaseButton.setColour (juce::TextButton::textColourOffId, foreground);
    nextPhaseButton.setColour (juce::TextButton::textColourOffId, foreground);
    previousPhaseButton.onClick = [this] { if (phaseCandidateCount > 0) moveMicToPhaseCandidate ((selectedPhaseCandidate + phaseCandidateCount - 1) % phaseCandidateCount); };
    nextPhaseButton.onClick = [this] { if (phaseCandidateCount > 0) moveMicToPhaseCandidate ((selectedPhaseCandidate + 1) % phaseCandidateCount); };
    addAndMakeVisible (previousPhaseButton);
    addAndMakeVisible (nextPhaseButton);

    phaseCandidateList.setComponentID ("phaseCandidates");
    phaseCandidateList.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    phaseCandidateList.setColour (juce::TextButton::textColourOffId, foreground);
    phaseCandidateList.onClick = [this]
    {
        if (phaseCandidateCount <= 0) return;
        juce::PopupMenu menu;
        for (int i = 0; i < phaseCandidateCount; ++i)
        {
            const auto& candidate = phaseCandidates[static_cast<std::size_t> (i)];
            const auto label = juce::String (i + 1) + "  ·  "
                + juce::String (candidate.phaseDeviationDegrees, 1) + "° deviation  ·  "
                + juce::String (candidate.score * 100.0, 0) + "% coherence";
            menu.addItem (i + 1, label, true, i == selectedPhaseCandidate);
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&phaseCandidateList),
            [this] (int result)
            {
                if (result > 0)
                    moveMicToPhaseCandidate (result - 1);
            });
    };
    addAndMakeVisible (phaseCandidateList);

    phaseThresholdLabel.setText ("PHASE TOLERANCE", juce::dontSendNotification);
    phaseThresholdLabel.setColour (juce::Label::textColourId, muted);
    phaseThresholdLabel.setFont (juce::Font (10.0f, juce::Font::bold));
    addAndMakeVisible (phaseThresholdLabel);
    phaseThresholdSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    phaseThresholdSlider.setRange (0.0, 90.0, 1.0);
    phaseThresholdSlider.setValue (35.0, juce::dontSendNotification);
    phaseThresholdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.parameters, "phaseToleranceDegrees", phaseThresholdSlider);
    phaseThresholdSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 18);
    phaseThresholdSlider.setTextValueSuffix ("°");
    phaseThresholdSlider.setColour (juce::Slider::trackColourId, accent);
    phaseThresholdSlider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
    phaseThresholdSlider.onValueChange = [this] { phaseAnalysisDirty = true; };
    addAndMakeVisible (phaseThresholdSlider);

    namesButton.setButtonText ({});
    namesButton.setComponentID ("names");
    namesButton.setLookAndFeel (&iconButtonLookAndFeel);
    namesButton.setClickingTogglesState (true);
    namesButton.setTooltip ("Show or hide IR file names around the speaker field");
    namesButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    namesButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff735a35));
    namesButton.setToggleState (true, juce::dontSendNotification);
    cabinetView.setNamesVisible (true);
    namesButton.onClick = [this] { cabinetView.setNamesVisible (namesButton.getToggleState()); };
    addAndMakeVisible (namesButton);

    levelsButton.setButtonText ({});
    levelsButton.setComponentID ("levels");
    levelsButton.setLookAndFeel (&iconButtonLookAndFeel);
    levelsButton.setClickingTogglesState (true);
    levelsButton.setTooltip ("Show real-time output level from each IR point to the microphone");
    levelsButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
    levelsButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff735a35));
    levelsButton.setToggleState (true, juce::dontSendNotification);
    cabinetView.setLevelsVisible (true);
    levelsButton.onClick = [this] { cabinetView.setLevelsVisible (levelsButton.getToggleState()); };
    addAndMakeVisible (levelsButton);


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

        loadButtons[index].setButtonText ({});
        loadButtons[index].setComponentID ("replace");
        loadButtons[index].setLookAndFeel (&iconButtonLookAndFeel);
        loadButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        loadButtons[index].setColour (juce::TextButton::textColourOffId, foreground);
        loadButtons[index].setTooltip ("Replace / load impulse response");
        loadButtons[index].onClick = [this, i] { chooseIRForSlot (i); };
        addAndMakeVisible (loadButtons[index]);

        clearButtons[index].setButtonText ({});
        clearButtons[index].setComponentID ("delete");
        clearButtons[index].setLookAndFeel (&iconButtonLookAndFeel);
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

        slotSoloButtons[index].setButtonText ({});
        slotSoloButtons[index].setComponentID ("solo");
        slotSoloButtons[index].setLookAndFeel (&iconButtonLookAndFeel);
        slotSoloButtons[index].setClickingTogglesState (true);
        slotSoloButtons[index].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff29333d));
        slotSoloButtons[index].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff806326));
        slotSoloButtons[index].setTooltip ("Solo this impulse response (S)");
        addAndMakeVisible (slotSoloButtons[index]);
        slotMuteButtons[index].setButtonText ({});
        slotMuteButtons[index].setComponentID ("mute");
        slotMuteButtons[index].setLookAndFeel (&iconButtonLookAndFeel);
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

        slotPhaseButtons[index].setButtonText ({});
        slotPhaseButtons[index].setComponentID ("phase");
        slotPhaseButtons[index].setLookAndFeel (&iconButtonLookAndFeel);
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
        panSlider.setLookAndFeel (&centeredPanLookAndFeel);
        panSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 22);
        panSlider.textFromValueFunction = [] (double value)
        {
            if (std::abs (value) < 0.0005) return juce::String ("C");
            const auto amount = juce::jmax (1, juce::roundToInt (std::abs (value) * 100.0));
            return juce::String (value < 0.0 ? "L" : "R") + juce::String (amount);
        };
        panSlider.valueFromTextFunction = [] (const juce::String& text)
        {
            const auto value = text.trim().toUpperCase();
            if (value == "C") return 0.0;
            const auto number = value.retainCharacters ("0123456789").getDoubleValue() / 100.0;
            return juce::jlimit (-1.0, 1.0, value.startsWith ("L") ? -number : number);
        };
        panSlider.setRange (-1.0, 1.0, 0.01);
        panSlider.setDoubleClickReturnValue (true, 0.0);
        panSlider.setColour (juce::Slider::trackColourId, accent);
        panSlider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
        panSlider.setColour (juce::Slider::textBoxTextColourId, foreground);
        panSlider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
        panSlider.setTooltip ("IR " + juce::String (i + 1) + " pan: drag from centre toward L/R; double-click to centre");
        addAndMakeVisible (panSlider);
        slotPanAttachments[index] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                processor.parameters, slotParameterPrefix + "Pan", panSlider);

        const std::array<juce::Slider*, 3> perIRSliders {
            &slotVolumeSliders[index], &slotLowPassSliders[index], &slotHighPassSliders[index]
        };
        const std::array<juce::String, 3> perIRIds {
            slotParameterPrefix + "VolumeDb", slotParameterPrefix + "LowPassHz", slotParameterPrefix + "HighPassHz"
        };
        const std::array<juce::String, 3> perIRTips {
            "IR volume: -24 to +12 dB", "IR low-pass cutoff: 500 Hz to 20 kHz", "IR high-pass cutoff: Off to 2 kHz"
        };
        for (std::size_t control = 0; control < perIRSliders.size(); ++control)
        {
            auto& slider = *perIRSliders[control];
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                        juce::MathConstants<float>::pi * 2.75f, true);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 11);
            slider.setMouseDragSensitivity (180);
            slider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff222a32));
            slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
            slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff53616e));
            slider.setColour (juce::Slider::trackColourId, accent);
            slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
            slider.setColour (juce::Slider::textBoxTextColourId, foreground);
            slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff252b32));
            slider.setTooltip (perIRTips[control]);
            addAndMakeVisible (slider);
        }
        slotVolumeSliders[index].setRange (-24.0, 12.0, 0.01);
        slotVolumeSliders[index].setTextValueSuffix (" dB");
        slotVolumeAttachments[index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, perIRIds[0], slotVolumeSliders[index]);
        slotLowPassSliders[index].setRange (500.0, 20000.0, 1.0);
        slotLowPassSliders[index].setSkewFactorFromMidPoint (5000.0);
        slotLowPassSliders[index].setTextValueSuffix (" Hz");
        slotLowPassAttachments[index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, perIRIds[1], slotLowPassSliders[index]);
        slotHighPassSliders[index].setRange (0.0, 2000.0, 1.0);
        slotHighPassSliders[index].setSkewFactorFromMidPoint (200.0);
        slotHighPassSliders[index].setTextValueSuffix (" Hz");
        slotHighPassAttachments[index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, perIRIds[2], slotHighPassSliders[index]);
        slotLabels[index].setColour (juce::Label::backgroundColourId, juce::Colour (0xff242c34));
        slotLabels[index].setColour (juce::Label::textColourId, foreground);
        slotLabels[index].setOpaque (true);
        const std::array<juce::String, 3> filterCaptions { "VOLUME", "LOW-PASS", "HIGH-PASS" };
        for (std::size_t control = 0; control < 3; ++control)
        {
            auto& caption = slotFilterLabels[index][control];
            caption.setText (filterCaptions[control], juce::dontSendNotification);
            caption.setFont (juce::Font (8.0f, juce::Font::bold));
            caption.setColour (juce::Label::textColourId, muted);
            caption.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (caption);
        }
    }

    setResizable (true, true);
    setResizeLimits (1040, 900, 2000, 1400);
    setSize (1480, 920);

    // The processor owns decoded IR audio and restores it before the editor is
    // created. The editor only builds its presentation from that in-memory cache.
    const auto savedPaths = audioProcessor.getMicIRFilePaths (0);
    const auto savedAngles = audioProcessor.getMicIRFileAngles (0);
    const auto restoredResponses = audioProcessor.getMicImpulseResponses (0);
    const auto restoredSlots = audioProcessor.getMicIRSlotIndices (0);
    for (int i = 0; i < slotCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        if (index < savedPaths.size())
            slotPaths[index] = savedPaths[index];
        if (index < savedAngles.size() && std::isfinite (savedAngles[index]))
            slotAngles[index] = savedAngles[index];

        const auto responseIt = std::find (restoredSlots.begin(), restoredSlots.end(), i);
        if (responseIt != restoredSlots.end())
        {
            const auto responseIndex = static_cast<std::size_t> (std::distance (restoredSlots.begin(), responseIt));
            if (responseIndex < restoredResponses.size())
            {
                slotResponses[index] = std::make_unique<cabmicir::WeightedImpulseResponse> (
                    restoredResponses[responseIndex]);
                slotNames[index] = restoredResponses[responseIndex].id;
            }
        }
        else if (slotPaths[index].isNotEmpty() && slotPaths[index] != emptySlotPath)
        {
            slotNames[index] = "Missing — " + juce::File (slotPaths[index]).getFileName();
        }

        cabinetView.setSlotAngle (i, slotAngles[index]);
        cabinetView.setSlotName (i, slotResponses[index] != nullptr ? slotNames[index]
            : (slotNames[index].startsWith ("Missing") ? "Missing" : "Empty"));
    }

    refreshSlotList();
    applyPositionBlend();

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

    // Re-run the phase search only when the mode, loaded IR set, point positions,
    // or polarity changes. The analysis runs on the UI thread, never the audio thread.
    const auto* delayModeParameter = audioProcessor.parameters.getRawParameterValue ("distanceDelayEnabled");
    const auto delayModeEnabled = delayModeParameter != nullptr && delayModeParameter->load() >= 0.5f;
    int loadedForPhase = 0;
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        const auto prefix = "irSlot" + juce::String (slot + 1);
        const auto* phase = audioProcessor.parameters.getRawParameterValue (prefix + "Phase");
        const auto inverted = phase != nullptr && phase->load() >= 0.5f;
        const auto* solo = audioProcessor.parameters.getRawParameterValue (prefix + "Solo");
        const auto* mute = audioProcessor.parameters.getRawParameterValue (prefix + "Mute");
        const auto isSolo = solo != nullptr && solo->load() >= 0.5f;
        const auto isMuted = mute != nullptr && mute->load() >= 0.5f;
        if (lastPhaseSolo[index] != isSolo || lastPhaseMute[index] != isMuted) phaseAnalysisDirty = true;
        lastPhaseSolo[index] = isSolo;
        lastPhaseMute[index] = isMuted;
        const auto* volume = audioProcessor.parameters.getRawParameterValue (prefix + "VolumeDb");
        const auto volumeDb = volume != nullptr ? volume->load() : 0.0f;
        if (std::abs (lastPhaseVolumeDb[index] - volumeDb) > 0.001f) phaseAnalysisDirty = true;
        lastPhaseVolumeDb[index] = volumeDb;
        if (slotResponses[index] != nullptr) ++loadedForPhase;
        if (std::abs (lastPhaseAngles[index] - slotAngles[index]) > 0.0001f
            || lastPhaseInversions[index] != inverted)
            phaseAnalysisDirty = true;
        lastPhaseAngles[index] = slotAngles[index];
        lastPhaseInversions[index] = inverted;
    }
    if (delayModeEnabled != lastPhaseDelayEnabled || loadedForPhase != lastPhaseIRCount)
        phaseAnalysisDirty = true;
    lastPhaseDelayEnabled = delayModeEnabled;
    lastPhaseIRCount = loadedForPhase;
    if (phaseAnalysisDirty)
        updatePhaseAlignment();

    // Poll independent post-processing IR meters; UI reads atomics only.
    for (int slot = 0; slot < slotCount; ++slot)
        cabinetView.setSlotLevel (slot, audioProcessor.getIRSlotLevel (slot));
    levelAnimationPhase = std::fmod (levelAnimationPhase + 0.035f, 1.0f);
    cabinetView.advanceViewModeAnimations();
    cabinetView.setLevelAnimationPhase (levelAnimationPhase);

    // Also refresh mute/solo states and the per-IR readout while audio is running.
    applyPositionBlend();
}

void CabMicIRAudioProcessorEditor::addSlider (juce::Slider& slider, juce::Label& label, const juce::String& caption)
{
    label.setText (caption, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, muted);
    label.setFont (juce::Font (11.5f));
    addAndMakeVisible (label);

    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (180);
    slider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff222a32));
    slider.setColour (juce::Slider::trackColourId, juce::Colour (0xffbd8c4e));
    slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffd49b));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff39434d));
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 18);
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
    auto header = area.removeFromTop (64);
    titleLabel.setBounds (header.removeFromLeft (230));

    // Keep the two global rotary controls in the header, immediately before
    // the scale selector, so they remain visible at every editor size.
    auto scaleArea = header.removeFromRight (3 * 58 + 2 * 5);
    for (auto& button : scaleButtons)
        button.setBounds (scaleArea.removeFromLeft (58).reduced (2, 7));
    auto globalKnobs = header.removeFromRight (2 * 118 + 8);
    auto wetGroup = globalKnobs.removeFromLeft (118).reduced (3, 0);
    wetLabel.setBounds (wetGroup.removeFromTop (14));
    wetSlider.setBounds (wetGroup.reduced (12, 0));
    auto outputGroup = globalKnobs.removeFromLeft (118).reduced (3, 0);
    outputLabel.setBounds (outputGroup.removeFromTop (14));
    outputSlider.setBounds (outputGroup.reduced (12, 0));

    auto footer = area.removeFromBottom (112);
    auto candidateRow = footer.removeFromTop (48).reduced (1, 2);
    previousPhaseButton.setBounds (candidateRow.removeFromLeft (104).reduced (2, 1));
    phaseCandidateList.setBounds (candidateRow.removeFromLeft (300).reduced (2, 1));
    nextPhaseButton.setBounds (candidateRow.removeFromLeft (104).reduced (2, 1));
    phaseThresholdLabel.setBounds (candidateRow.removeFromLeft (112).reduced (4, 1));
    phaseThresholdSlider.setBounds (candidateRow.reduced (4, 1));
    auto rightPanel = area.removeFromRight (420).reduced (8, 2);

    // Compact square view toggles sit in a dedicated strip to the left of
    // the circular cabinet field, directly below the title row.
    auto viewControls = area.removeFromLeft (54);
    auto namesBounds = viewControls.removeFromTop (48);
    namesButton.setBounds (namesBounds.withSizeKeepingCentre (44, 44));
    auto levelsBounds = viewControls.removeFromTop (48);
    levelsButton.setBounds (levelsBounds.withSizeKeepingCentre (44, 44));
    cabinetView.setBounds (area.reduced (3, 4));

    auto rightHeader = rightPanel.removeFromTop (28);
    slotHeading.setBounds (rightHeader);

    auto distributionRow = rightPanel.removeFromTop (36).reduced (1, 1);
    randomizeIRButton.setBounds (distributionRow.removeFromLeft (distributionRow.getWidth() / 2).reduced (2, 0));
    evenlySpaceIRButton.setBounds (distributionRow.reduced (2, 0));

    auto distanceModeRow = rightPanel.removeFromTop (36).reduced (1, 1);
    distanceGainButton.setBounds (distanceModeRow.removeFromLeft (distanceModeRow.getWidth() / 2).reduced (2, 0));
    distanceDelayButton.setBounds (distanceModeRow.reduced (2, 0));

    for (int i = 0; i < slotCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        auto titleRow = rightPanel.removeFromTop (23).reduced (1, 1);
        clearButtons[index].setBounds (titleRow.removeFromRight (25).reduced (1, 1));
        loadButtons[index].setBounds (titleRow.removeFromRight (25).reduced (1, 1));
        slotPhaseButtons[index].setBounds (titleRow.removeFromRight (25).reduced (1, 1));
        slotMuteButtons[index].setBounds (titleRow.removeFromRight (25).reduced (1, 1));
        slotSoloButtons[index].setBounds (titleRow.removeFromRight (25).reduced (1, 1));
        slotPanSliders[index].setBounds (titleRow.removeFromRight (94).reduced (1, 1));
        slotLabels[index].setBounds (titleRow.reduced (2, 0));

        auto controlsRow = rightPanel.removeFromTop (44).reduced (1, 0);
        const std::array<juce::Slider*, 3> controls {
            &slotVolumeSliders[index], &slotLowPassSliders[index], &slotHighPassSliders[index]
        };
        const std::array<juce::String, 3> captions { "VOLUME", "LOW-PASS", "HIGH-PASS" };
        for (std::size_t control = 0; control < controls.size(); ++control)
        {
            auto cell = controlsRow.removeFromLeft (88).reduced (2, 0);
            slotFilterLabels[index][control].setBounds (cell.removeFromTop (10));
            controls[control]->setBounds (cell);
        }
    }

    // Reserve a stable-height action row; do not let the scale-dependent
    // layout compress the Add IR target into a thin strip.
    auto addRow = rightPanel.removeFromBottom (46).reduced (1, 2);
    addIRButton.setBounds (addRow);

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
    phaseAnalysisDirty = true;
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
        if (responses.empty())
        {
            audioProcessor.clearMicImpulseResponses (microphoneIndex);
            audioProcessor.setMicIRSlotIndices (microphoneIndex, responseSlots);
            audioProcessor.setMicIRFilePaths (microphoneIndex, paths);
            audioProcessor.setMicIRFileAngles (microphoneIndex, angles);
        }
        else
        {
            // Publish slot geometry before the prepared audio command becomes visible.
            audioProcessor.setMicIRSlotIndices (microphoneIndex, responseSlots);
            audioProcessor.setMicIRFilePaths (microphoneIndex, paths);
            audioProcessor.setMicIRFileAngles (microphoneIndex, angles);
            if (! audioProcessor.setMicImpulseResponses (microphoneIndex, responses))
                statusLabel.setText ("Could not activate the selected IR set for the microphone.",
                                     juce::dontSendNotification);
        }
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

void CabMicIRAudioProcessorEditor::updatePhaseAlignment()
{
    phaseAnalysisDirty = false;
    phaseCandidates = {};
    phaseCandidateCount = 0;
    const auto* delayMode = audioProcessor.parameters.getRawParameterValue ("distanceDelayEnabled");
    if (delayMode == nullptr || delayMode->load() < 0.5f)
    {
        cabinetView.setPhaseAlignmentPoints ({}, 0);
        refreshPhaseCandidateControls();
        return;
    }

    std::array<cabmicir::PhaseAlignmentAnalyzer::IR, cabmicir::PhaseAlignmentAnalyzer::maximumIRs> inputs {};
    bool hasSolo = false;
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto prefix = "irSlot" + juce::String (slot + 1);
        const auto* solo = audioProcessor.parameters.getRawParameterValue (prefix + "Solo");
        const auto* mute = audioProcessor.parameters.getRawParameterValue (prefix + "Mute");
        hasSolo = hasSolo || (slotResponses[static_cast<std::size_t> (slot)] != nullptr
                              && solo != nullptr && solo->load() >= 0.5f
                              && (mute == nullptr || mute->load() < 0.5f));
    }
    std::size_t found = 0;
    for (int slot = 0; slot < slotCount && found < inputs.size(); ++slot)
    {
        const auto index = static_cast<std::size_t> (slot);
        const auto* response = slotResponses[index].get();
        if (response == nullptr || response->audio.getNumSamples() < 2 || response->audio.getNumChannels() < 1)
            continue;
        const auto prefix = "irSlot" + juce::String (slot + 1);
        const auto* solo = audioProcessor.parameters.getRawParameterValue (prefix + "Solo");
        const auto* mute = audioProcessor.parameters.getRawParameterValue (prefix + "Mute");
        const auto isSolo = solo != nullptr && solo->load() >= 0.5f;
        const auto isMuted = mute != nullptr && mute->load() >= 0.5f;
        if (isMuted || (hasSolo && ! isSolo)) continue;
        const auto* phase = audioProcessor.parameters.getRawParameterValue (prefix + "Phase");
        const auto* volume = audioProcessor.parameters.getRawParameterValue (prefix + "VolumeDb");
        inputs[found++] = {
            response->audio.getReadPointer (0),
            static_cast<std::size_t> (response->audio.getNumSamples()),
            response->sampleRate,
            static_cast<double> (slotAngles[index]),
            phase != nullptr && phase->load() >= 0.5f,
            volume != nullptr ? static_cast<double> (volume->load()) : 0.0
        };
    }
    if (found < 3)
    {
        cabinetView.setPhaseAlignmentPoints ({}, 0);
        refreshPhaseCandidateControls();
        return;
    }

    std::size_t count = 0;
    phaseCandidates = cabmicir::PhaseAlignmentAnalyzer::findBestPoints (
        inputs, found, phaseThresholdSlider.getValue(), count);
    phaseCandidateCount = static_cast<int> (count);
    std::array<juce::Point<float>, 10> displayPoints {};
    for (std::size_t i = 0; i < count; ++i)
        displayPoints[i] = { static_cast<float> (phaseCandidates[i].x), static_cast<float> (phaseCandidates[i].y) };
    selectedPhaseCandidate = juce::jlimit (0, std::max (0, phaseCandidateCount - 1), selectedPhaseCandidate);
    cabinetView.setPhaseAlignmentPoints (displayPoints, phaseCandidateCount);
    refreshPhaseCandidateControls();
}

void CabMicIRAudioProcessorEditor::refreshPhaseCandidateControls()
{
    const auto* delayMode = audioProcessor.parameters.getRawParameterValue ("distanceDelayEnabled");
    const auto enabled = delayMode != nullptr && delayMode->load() >= 0.5f;

    // Keep the phase controls visible whenever Delay mode is active. Hiding the
    // entire row when the analyser returns zero candidates made the feature look
    // absent and gave the user no indication that the threshold was adjustable.
    // The navigation controls remain visible but disabled until candidates exist.
    previousPhaseButton.setVisible (enabled);
    nextPhaseButton.setVisible (enabled);
    phaseCandidateList.setVisible (enabled);
    phaseThresholdLabel.setVisible (enabled);
    phaseThresholdSlider.setVisible (enabled);
    if (phaseCandidateCount > 0)
        phaseCandidateList.setButtonText ("Position " + juce::String (selectedPhaseCandidate + 1));
    else
        phaseCandidateList.setButtonText ("No positions meet the current tolerance");
    previousPhaseButton.setEnabled (enabled && phaseCandidateCount > 1);
    nextPhaseButton.setEnabled (enabled && phaseCandidateCount > 1);
    phaseCandidateList.setEnabled (enabled && phaseCandidateCount > 0);
}

void CabMicIRAudioProcessorEditor::moveMicToPhaseCandidate (int index)
{
    if (index < 0 || index >= phaseCandidateCount) return;
    selectedPhaseCandidate = index;
    const auto& candidate = phaseCandidates[static_cast<std::size_t> (index)];
    const auto x = juce::jlimit (0.0f, 100.0f, 50.0f + static_cast<float> (candidate.x) * 50.0f);
    const auto y = juce::jlimit (0.0f, 100.0f, 50.0f + static_cast<float> (candidate.y) * 50.0f);
    for (const auto& item : std::array<std::pair<juce::String, float>, 2> {{ { "micAX", x }, { "micAY", y } }})
        if (auto* parameter = audioProcessor.parameters.getParameter (item.first))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (item.second));
            parameter->endChangeGesture();
        }
    lastMicX[0] = x;
    lastMicY[0] = y;
    phaseCandidateList.setButtonText ("Position " + juce::String (index + 1));
    cabinetView.repaint();
    applyPositionBlend();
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
        const auto* phaseParameter = audioProcessor.parameters.getRawParameterValue (prefix + "Phase");
        cabinetView.setSlotState (slot, impulses[index].solo, impulses[index].muted,
                                  phaseParameter != nullptr && phaseParameter->load() >= 0.5f);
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
            (static_cast<double> (x) / 50.0 - 1.0),
            (static_cast<double> (y) / 50.0 - 1.0)
        };
        const auto results = cabmicir::RadialMixer::calculate (microphone, impulses, settings);

        const auto weights = cabmicir::RadialMixer::influenceWeights (impulses, results);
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
        loadButtons[index].setButtonText ({});
        clearButtons[index].setEnabled (loaded || missing);
        slotSoloButtons[index].setEnabled (loaded);
        slotMuteButtons[index].setEnabled (loaded);
    }
    addIRButton.setEnabled (findFreeSlot() >= 0);
    addIRButton.setAlpha (addIRButton.isEnabled() ? 1.0f : 0.45f);
    addIRButton.setButtonText ("Add IR");
    applyPositionBlend();
}
