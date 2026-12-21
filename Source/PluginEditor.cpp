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

        if (id == "randomize" || id == "evenly" || id == "distanceGain" || id == "distanceDelay")
        {
            auto iconArea = b.removeFromTop (b.getHeight() * 0.58f);
            const auto cx = iconArea.getCentreX(), cy = iconArea.getCentreY();
            if (id == "randomize")
                for (const auto p : { juce::Point<float>{-8,-4}, {-1,5}, {7,-6}, {8,6}, {-7,7} })
                    g.fillEllipse (cx + p.x - 2.0f, cy + p.y - 2.0f, 4.0f, 4.0f);
            else if (id == "evenly")
                for (int i = -2; i <= 2; ++i)
                    g.fillRoundedRectangle (cx + static_cast<float> (i) * 5.0f - 1.2f, cy - 7.0f, 2.4f, 14.0f, 1.0f);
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
                g.setFont (juce::Font (9.5f, juce::Font::bold));
                auto leftText = textArea.removeFromLeft (textArea.getWidth() / 2 - 5);
                auto rightText = textArea.removeFromRight (textArea.getWidth() / 2 - 5);
                g.drawFittedText ("Distance", leftText, juce::Justification::centred, 1);
                g.drawFittedText (id == "distanceGain" ? "Gain" : "Delay", rightText, juce::Justification::centred, 1);
                const auto midY = static_cast<float> (textArea.getCentreY());
                const auto x1 = static_cast<float> (textArea.getX() + 1), x2 = static_cast<float> (textArea.getRight() - 2);
                g.drawLine (x1, midY, x2, midY, 1.4f);
                g.drawLine (x2 - 4, midY - 3, x2, midY, 1.4f);
                g.drawLine (x2 - 4, midY + 3, x2, midY, 1.4f);
            }
            else
            {
                g.setFont (juce::Font (10.0f, juce::Font::bold));
                g.drawFittedText (id == "randomize" ? "Randomize" : "Evenly Space", b.toNearestInt(), juce::Justification::centred, 1);
            }
            return;
        }

        const auto cx = b.getCentreX();
        const auto cy = b.getCentreY();
        const auto stroke = 2.0f;
        if (id == "phase")
        {
            juce::Path wave; wave.startNewSubPath (cx - 10, cy);
            wave.cubicTo (cx - 7, cy - 8, cx - 3, cy - 8, cx, cy);
            wave.cubicTo (cx + 3, cy + 8, cx + 7, cy + 8, cx + 10, cy);
            g.strokePath (wave, juce::PathStrokeType (2.0f));
            g.drawLine (cx - 10, cy + 10, cx + 10, cy + 10, 1.2f);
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
    titleLabel.setText ("CabMicIR Solo", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, foreground);
    addAndMakeVisible (titleLabel);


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
            return juce::String (amount) + (value < 0.0 ? "L" : "R");
        };
        panSlider.valueFromTextFunction = [] (const juce::String& text)
        {
            const auto value = text.trim().toUpperCase();
            if (value == "C") return 0.0;
            const auto number = value.retainCharacters ("0123456789").getDoubleValue() / 100.0;
            return juce::jlimit (-1.0, 1.0, value.endsWith ("L") ? -number : number);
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
    auto header = area.removeFromTop (48);
    titleLabel.setBounds (header.removeFromLeft (230));

    auto footer = area.removeFromBottom (112);
    auto rightPanel = area.removeFromRight (420).reduced (8, 2);
    cabinetView.setBounds (area.reduced (3, 4));

    auto rightHeader = rightPanel.removeFromTop (34);
    slotHeading.setBounds (rightHeader);

    auto distributionRow = rightPanel.removeFromTop (58).reduced (1, 3);
    randomizeIRButton.setBounds (distributionRow.removeFromLeft (distributionRow.getWidth() / 2).reduced (2, 0));
    evenlySpaceIRButton.setBounds (distributionRow.reduced (2, 0));

    auto distanceModeRow = rightPanel.removeFromTop (58).reduced (1, 3);
    distanceGainButton.setBounds (distanceModeRow.removeFromLeft (distanceModeRow.getWidth() / 2).reduced (2, 0));
    distanceDelayButton.setBounds (distanceModeRow.reduced (2, 0));

    for (int i = 0; i < slotCount; ++i)
    {
        auto row = rightPanel.removeFromTop (44).reduced (1, 3);
        auto& solo = slotSoloButtons[static_cast<std::size_t> (i)];
        auto& mute = slotMuteButtons[static_cast<std::size_t> (i)];
        clearButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (26).reduced (1, 1));
        slotPhaseButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (28).reduced (1, 1));
        mute.setBounds (row.removeFromRight (28).reduced (1, 1));
        solo.setBounds (row.removeFromRight (28).reduced (1, 1));
        loadButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (28).reduced (1, 1));
        slotPanSliders[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (122).reduced (2, 1));
        slotLabels[static_cast<std::size_t> (i)].setBounds (row.reduced (3, 0));
    }

    auto globalRow = footer.reduced (0, 2);
    auto wetGroup = globalRow.removeFromLeft (190);
    wetLabel.setBounds (wetGroup.removeFromTop (20));
    wetSlider.setBounds (wetGroup.reduced (18, 0));
    auto outputGroup = globalRow.removeFromLeft (190);
    outputLabel.setBounds (outputGroup.removeFromTop (20));
    outputSlider.setBounds (outputGroup.reduced (18, 0));

    auto addRow = rightPanel.removeFromBottom (40).reduced (1, 3);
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
        loadButtons[index].setButtonText ({});
        clearButtons[index].setEnabled (loaded || missing);
        slotSoloButtons[index].setEnabled (loaded);
        slotMuteButtons[index].setEnabled (loaded);
    }
    addIRButton.setEnabled (findFreeSlot() >= 0);
    addIRButton.setAlpha (addIRButton.isEnabled() ? 1.0f : 0.45f);
    addIRButton.setButtonText ("Add IR");
    applyPositionBlend();
}        if (id == "randomize" || id == "evenly" || id == "distanceGain" || id == "distanceDelay")
        {
            auto iconArea = b.removeFromTop (b.getHeight() * 0.58f);
            const auto cx = iconArea.getCentreX(), cy = iconArea.getCentreY();
            if (id == "randomize")
                for (const auto p : { juce::Point<float>{-8,-4}, {-1,5}, {7,-6}, {8,6}, {-7,7} })
                    g.fillEllipse (cx + p.x - 2.0f, cy + p.y - 2.0f, 4.0f, 4.0f);
            else if (id == "evenly")
                for (int i = -2; i <= 2; ++i)
                    g.fillRoundedRectangle (cx + static_cast<float> (i) * 5.0f - 1.2f, cy - 7.0f, 2.4f, 14.0f, 1.0f);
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
                g.setFont (juce::Font (9.5f, juce::Font::bold));
                auto leftText = textArea.removeFromLeft (textArea.getWidth() / 2 - 5);
                auto rightText = textArea.removeFromRight (textArea.getWidth() / 2 - 5);
                g.drawFittedText ("Distance", leftText, juce::Justification::centred, 1);
                g.drawFittedText (id == "distanceGain" ? "Gain" : "Delay", rightText, juce::Justification::centred, 1);
                const auto midY = static_cast<float> (textArea.getCentreY());
                const auto x1 = static_cast<float> (textArea.getX() + 1), x2 = static_cast<float> (textArea.getRight() - 2);
                g.drawLine (x1, midY, x2, midY, 1.4f);
                g.drawLine (x2 - 4, midY - 3, x2, midY, 1.4f);
                g.drawLine (x2 - 4, midY + 3, x2, midY, 1.4f);
            }
            else
            {
                g.setFont (juce::Font (10.0f, juce::Font::bold));
                g.drawFittedText (id == "randomize" ? "Randomize" : "Evenly Space", b.toNearestInt(), juce::Justification::centred, 1);
            }
            return;
        }

        const auto cx = b.getCentreX();
        const auto cy = b.getCentreY();
        const auto stroke = 2.0f;
        if (id == "phase")
        {
            juce::Path wave; wave.startNewSubPath (cx - 10, cy);
            wave.cubicTo (cx - 7, cy - 8, cx - 3, cy - 8, cx, cy);
            wave.cubicTo (cx + 3, cy + 8, cx + 7, cy + 8, cx + 10, cy);
            g.strokePath (wave, juce::PathStrokeType (2.0f));
            g.drawLine (cx - 10, cy + 10, cx + 10, cy + 10, 1.2f);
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
    titleLabel.setText ("CabMicIR Solo", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (25.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, foreground);
    addAndMakeVisible (titleLabel);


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
            return juce::String (amount) + (value < 0.0 ? "L" : "R");
        };
        panSlider.valueFromTextFunction = [] (const juce::String& text)
        {
            const auto value = text.trim().toUpperCase();
            if (value == "C") return 0.0;
            const auto number = value.retainCharacters ("0123456789").getDoubleValue() / 100.0;
            return juce::jlimit (-1.0, 1.0, value.endsWith ("L") ? -number : number);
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
    auto header = area.removeFromTop (48);
    titleLabel.setBounds (header.removeFromLeft (230));

    auto footer = area.removeFromBottom (112);
    auto rightPanel = area.removeFromRight (420).reduced (8, 2);
    cabinetView.setBounds (area.reduced (3, 4));

    auto rightHeader = rightPanel.removeFromTop (34);
    slotHeading.setBounds (rightHeader);

    auto distributionRow = rightPanel.removeFromTop (58).reduced (1, 3);
    randomizeIRButton.setBounds (distributionRow.removeFromLeft (distributionRow.getWidth() / 2).reduced (2, 0));
    evenlySpaceIRButton.setBounds (distributionRow.reduced (2, 0));

    auto distanceModeRow = rightPanel.removeFromTop (58).reduced (1, 3);
    distanceGainButton.setBounds (distanceModeRow.removeFromLeft (distanceModeRow.getWidth() / 2).reduced (2, 0));
    distanceDelayButton.setBounds (distanceModeRow.reduced (2, 0));

    for (int i = 0; i < slotCount; ++i)
    {
        auto row = rightPanel.removeFromTop (44).reduced (1, 3);
        auto& solo = slotSoloButtons[static_cast<std::size_t> (i)];
        auto& mute = slotMuteButtons[static_cast<std::size_t> (i)];
        clearButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (26).reduced (1, 1));
        slotPhaseButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (28).reduced (1, 1));
        mute.setBounds (row.removeFromRight (28).reduced (1, 1));
        solo.setBounds (row.removeFromRight (28).reduced (1, 1));
        loadButtons[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (28).reduced (1, 1));
        slotPanSliders[static_cast<std::size_t> (i)].setBounds (row.removeFromRight (122).reduced (2, 1));
        slotLabels[static_cast<std::size_t> (i)].setBounds (row.reduced (3, 0));
    }

    auto globalRow = footer.reduced (0, 2);
    auto wetGroup = globalRow.removeFromLeft (190);
    wetLabel.setBounds (wetGroup.removeFromTop (20));
    wetSlider.setBounds (wetGroup.reduced (18, 0));
    auto outputGroup = globalRow.removeFromLeft (190);
    outputLabel.setBounds (outputGroup.removeFromTop (20));
    outputSlider.setBounds (outputGroup.reduced (18, 0));

    auto addRow = rightPanel.removeFromBottom (40).reduced (1, 3);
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
