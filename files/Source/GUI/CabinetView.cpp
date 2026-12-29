#include "CabinetView.h"
#include <algorithm>
#include <cmath>

namespace
{
const juce::Colour bg (0xff171b20);
const juce::Colour panel (0xff20262d);
const juce::Colour gold (0xffffbd68);
const juce::Colour goldBright (0xffffd49b);
const juce::Colour text (0xffedf1f5);
const juce::Colour muted (0xff8995a2);
constexpr float pi = juce::MathConstants<float>::pi;
}

namespace cabmicir
{
CabinetView::CabinetView (juce::AudioProcessorValueTreeState& state)
    : parameters (state)
{
    for (int i = 0; i < 8; ++i)
    {
        slotNames[static_cast<std::size_t> (i)] = "Empty";
        slotAngles[static_cast<std::size_t> (i)] = -90.0f + 45.0f * static_cast<float> (i);
        slotWeights[0][static_cast<std::size_t> (i)] = 0.0f;
        slotWeights[1][static_cast<std::size_t> (i)] = 0.0f;
    }
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

juce::Point<float> CabinetView::fieldCentre() const
{
    return { getWidth() * 0.5f, getHeight() * 0.53f };
}

float CabinetView::fieldRadius() const
{
    return std::max (30.0f, std::min (getWidth() * 0.405f, getHeight() * 0.405f));
}

juce::Point<float> CabinetView::slotPoint (int slot) const
{
    const auto i = static_cast<std::size_t> (juce::jlimit (0, 7, slot));
    const auto angle = slotAngles[i] * pi / 180.0f;
    const auto centre = fieldCentre();
    const auto radius = fieldRadius();
    return { centre.x + std::cos (angle) * radius, centre.y + std::sin (angle) * radius };
}

juce::Point<float> CabinetView::micPoint (int microphoneIndex) const
{
    const auto centre = fieldCentre();
    const auto radius = fieldRadius();
    const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
    const auto* xParameter = parameters.getRawParameterValue (prefix + "X");
    const auto* yParameter = parameters.getRawParameterValue (prefix + "Y");
    const auto x = xParameter != nullptr ? xParameter->load() : (microphoneIndex == 0 ? 50.0f : 72.0f);
    const auto y = yParameter != nullptr ? yParameter->load() : 50.0f;
    return { centre.x + (x - 50.0f) * 0.02f * radius,
             centre.y + (y - 50.0f) * 0.02f * radius };
}

void CabinetView::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto centre = fieldCentre();
    const auto radius = fieldRadius();

    juce::ColourGradient fieldGradient (juce::Colour (0xff303943), centre.x - radius * 0.55f,
                                         centre.y - radius * 0.65f,
                                         juce::Colour (0xff1c2229), centre.x + radius * 0.75f,
                                         centre.y + radius * 0.82f, true);
    g.setGradientFill (fieldGradient);
    g.fillEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    g.setColour (gold.withAlpha (0.62f));
    g.drawEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 2.0f);
    for (int ring = 1; ring <= 3; ++ring)
    {
        const auto r = radius * static_cast<float> (ring) * 0.25f;
        g.setColour (juce::Colours::white.withAlpha (ring == 3 ? 0.12f : 0.065f));
        g.drawEllipse (centre.x - r, centre.y - r, r * 2.0f, r * 2.0f, 1.0f);
    }

    for (int spoke = 0; spoke < 16; ++spoke)
    {
        const auto angle = static_cast<float> (spoke) * pi / 8.0f;
        const auto inner = radius * 0.22f;
        const auto outer = radius * 0.91f;
        g.setColour (juce::Colours::white.withAlpha (spoke % 2 == 0 ? 0.10f : 0.045f));
        g.drawLine (centre.x + std::cos (angle) * inner, centre.y + std::sin (angle) * inner,
                    centre.x + std::cos (angle) * outer, centre.y + std::sin (angle) * outer, 1.0f);
    }

    g.setColour (gold.withAlpha (0.13f));
    g.fillEllipse (centre.x - 7.0f, centre.y - 7.0f, 14.0f, 14.0f);
    g.setColour (gold.withAlpha (0.6f));
    g.drawEllipse (centre.x - 7.0f, centre.y - 7.0f, 14.0f, 14.0f, 1.0f);

    g.setColour (text.withAlpha (0.82f));
    g.setFont (juce::Font (11.0f, juce::Font::bold));
    g.drawText ("SPEAKER / IR FIELD", 0, 8, getWidth(), 18, juce::Justification::centred);
    g.setColour (muted);
    g.setFont (juce::Font (10.0f));
    g.drawText (juce::String::fromUTF8 ("DRAG IR POINTS AROUND THE RIM  •  MOVE THE MICROPHONE INSIDE THE FIELD"),
                4, getHeight() - 22, getWidth() - 8, 16, juce::Justification::centred);


    // Per-IR meters are post-convolution and post-spatial-delay. Highlights travel IR -> MIC.
    if (levelsOpacity > 0.005f)
    {
        const auto mic = micPoint (0);
        for (int i = 0; i < 8; ++i)
        {
            const auto index = static_cast<std::size_t> (i);
            if (slotNames[index] == "Empty") continue;
            const auto start = slotPoint (i);
            const auto level = juce::jlimit (0.0f, 1.0f, slotLevels[index]);
            auto meterColour = juce::Colour (0xff42d58a).interpolatedWith (
                juce::Colour (0xffffd15c), juce::jlimit (0.0f, 1.0f, (level - 0.55f) / 0.30f));
            if (level > 0.85f)
                meterColour = juce::Colour (0xffffd15c).interpolatedWith (
                    juce::Colour (0xffff5d62), juce::jlimit (0.0f, 1.0f, (level - 0.85f) / 0.15f));
            // The guide is a sampled sine wave around the IR-to-microphone axis.
            // Its amplitude follows the measured level, so silence stays straight
            // and stronger signals produce a more pronounced spatial wave.
            constexpr int segments = 56;
            constexpr float waveCycles = 5.5f;
            const auto axis = mic - start;
            const auto axisLength = axis.getDistanceFromOrigin();
            const auto direction = axisLength > 0.001f
                ? axis / axisLength
                : juce::Point<float> (1.0f, 0.0f);
            const juce::Point<float> perpendicular { -direction.y, direction.x };
            const auto maxAmplitude = juce::jmin (14.0f, axisLength * 0.045f);
            const auto amplitude = maxAmplitude * level;
            const auto phaseOffset = levelAnimationPhase * juce::MathConstants<float>::twoPi;
            const auto wavePoint = [&] (float t)
            {
                const auto angle = t * waveCycles * juce::MathConstants<float>::twoPi + phaseOffset;
                // Fade the wave to zero at both endpoints so it remains attached
                // to the IR source and microphone marker throughout the animation.
                const auto envelope = std::sin (t * juce::MathConstants<float>::pi);
                const auto displacement = std::sin (angle) * amplitude * envelope;
                return start + axis * t + perpendicular * displacement;
            };

            juce::Path wavePath;
            wavePath.startNewSubPath (wavePoint (0.0f));
            for (int segment = 1; segment <= segments; ++segment)
                wavePath.lineTo (wavePoint (static_cast<float> (segment) / static_cast<float> (segments)));

            g.setColour (meterColour.withAlpha ((0.18f + 0.30f * level) * levelsOpacity));
            g.strokePath (wavePath, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));

            for (int segment = 0; segment < segments; ++segment)
            {
                const auto t0 = static_cast<float> (segment) / static_cast<float> (segments);
                const auto t1 = static_cast<float> (segment + 1) / static_cast<float> (segments);
                const auto mid = (t0 + t1) * 0.5f;
                const auto travel = std::fmod (1.0f - levelAnimationPhase + mid * 1.35f, 1.0f);
                const auto pulseDistance = std::min (travel, 1.0f - travel);
                const auto pulse = std::max (0.0f, 1.0f - pulseDistance * 7.0f);
                const auto brightness = 0.22f + level * 0.35f + pulse * (0.25f + level * 0.75f);
                const auto colour = meterColour.interpolatedWith (juce::Colours::white,
                    juce::jlimit (0.0f, 0.92f, brightness));
                const auto p0 = wavePoint (t0);
                const auto p1 = wavePoint (t1);
                g.setColour (colour.withAlpha ((0.30f + 0.70f * level) * levelsOpacity));
                g.drawLine (p0.x, p0.y, p1.x, p1.y, 2.2f + level * 1.2f);
            }
        }
    }

    // Draw only occupied IR positions. Each point's halo shows its current blend share.
    for (int i = 0; i < 8; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        if (slotNames[index] == "Empty")
            continue;

        const auto point = slotPoint (i);
        const auto weightA = juce::jlimit (0.0f, 1.0f, slotWeights[0][index]);
        const auto selected = selectedSlot == i;
        const auto solo = slotSolo[index];
        const auto isMuted = slotMute[index];
        const auto pointColour = slotPhaseInverted[index] ? juce::Colour (0xffbd8cff)
            : (isMuted ? juce::Colour (0xffef6262)
                : (solo ? juce::Colour (0xffffd36e)
                        : (selected ? goldBright : juce::Colour (0xffc9d2dc))));
        const auto glowA = 10.0f + 17.0f * std::sqrt (weightA);
        if (weightA > 0.001f)
        {
            g.setColour (gold.withAlpha (0.08f + 0.22f * weightA));
            g.fillEllipse (point.x - glowA, point.y - glowA, glowA * 2.0f, glowA * 2.0f);
        }

        g.setColour (pointColour);
        g.fillEllipse (point.x - (selected ? 10.0f : 8.0f),
                       point.y - (selected ? 10.0f : 8.0f),
                       selected ? 20.0f : 16.0f, selected ? 20.0f : 16.0f);
        g.setColour (juce::Colour (0xff20262d));
        g.fillEllipse (point.x - 4.0f, point.y - 4.0f, 8.0f, 8.0f);
        g.setColour (text);
        g.setFont (juce::Font (10.0f, juce::Font::bold));
        const auto label = juce::String (i + 1);
        g.drawText (label, juce::Rectangle<float> (point.x - 12.0f, point.y - 27.0f, 24.0f, 14.0f),
                    juce::Justification::centred);
        g.setFont (juce::Font (8.5f, juce::Font::bold));
        g.setColour (goldBright);
        g.drawText (juce::String (juce::roundToInt (weightA * 100.0f)) + "%",
                    juce::Rectangle<float> (point.x - 29.0f, point.y + 12.0f, 58.0f, 11.0f),
                    juce::Justification::centred);
    }
    // Cyan targets show the best phase-coherence locations found from the active IR set.
    for (int i = 0; i < phaseAlignmentPointCount; ++i)
    {
        const auto& candidate = phaseAlignmentPoints[static_cast<std::size_t>(i)];
        const juce::Point<float> point {
            centre.x + candidate.x * radius,
            centre.y + candidate.y * radius
        };
        const auto size = 10.0f - std::min (3.0f, static_cast<float> (i) * 0.25f);
        g.setColour (juce::Colour (0xff55e6d0).withAlpha (0.16f));
        g.fillEllipse (point.x - size * 1.7f, point.y - size * 1.7f, size * 3.4f, size * 3.4f);
        g.setColour (juce::Colour (0xff70ffe5).withAlpha (0.92f));
        g.drawEllipse (point.x - size, point.y - size, size * 2.0f, size * 2.0f, 1.8f);
        g.drawLine (point.x - size * 0.55f, point.y, point.x + size * 0.55f, point.y, 1.3f);
        g.drawLine (point.x, point.y - size * 0.55f, point.x, point.y + size * 0.55f, 1.3f);
    }

    // Persistent IR names remain outside the circular field and follow their anchors.
    if (namesOpacity > 0.005f)
    {
        g.setFont (juce::Font (10.0f, juce::Font::bold));
        for (int i = 0; i < 8; ++i)
        {
            const auto index = static_cast<std::size_t> (i);
            if (slotNames[index] == "Empty") continue;
            const auto point = slotPoint (i);
            const auto angle = slotAngles[index] * pi / 180.0f;
            const juce::Point<float> outward { std::cos (angle), std::sin (angle) };
            const auto labelText = slotNames[index].fromLastOccurrenceOf ("/", false, false);
            const auto width = juce::jlimit (76.0f, 154.0f,
                static_cast<float> (labelText.length()) * 6.4f + 18.0f);
            const auto radialHalfExtent = std::abs (outward.x) * width * 0.5f
                + std::abs (outward.y) * 10.0f;
            const auto labelCentre = point + outward * (radialHalfExtent + 7.0f);
            auto x = labelCentre.x - width * 0.5f;
            auto y = labelCentre.y - 10.0f;
            x = juce::jlimit (3.0f, std::max (3.0f, static_cast<float> (getWidth()) - width - 3.0f), x);
            y = juce::jlimit (27.0f, std::max (27.0f, static_cast<float> (getHeight()) - 28.0f), y);
            const juce::Rectangle<float> labelBounds (x, y, width, 20.0f);
            g.setColour (juce::Colour (0xe51b222a).withAlpha (namesOpacity));
            g.fillRoundedRectangle (labelBounds, 5.0f);
            g.setColour (gold.withAlpha (0.82f * namesOpacity));
            g.drawRoundedRectangle (labelBounds, 5.0f, 0.9f);
            g.setColour (text.withAlpha (namesOpacity));
            g.drawFittedText (labelText, labelBounds.reduced (6.0f, 1.0f).toNearestInt(),
                              juce::Justification::centred, 1, 0.78f);
        }
    }


    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        const auto mic = micPoint (microphoneIndex);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (mic.x - 23.0f, mic.y + 45.0f, 46.0f, 10.0f);
        drawMicrophone (g, mic, microphoneIndex);
    }

    if (hoveredSlot >= 0 && hoveredSlot < 8
        && slotNames[static_cast<std::size_t> (hoveredSlot)] != "Empty")
    {
        constexpr float tooltipWidth = 246.0f;
        constexpr float tooltipHeight = 58.0f;
        const auto anchor = slotPoint (hoveredSlot);
        auto x = anchor.x + 16.0f;
        auto y = anchor.y + 16.0f;
        if (x + tooltipWidth > static_cast<float> (getWidth()) - 5.0f)
            x = anchor.x - tooltipWidth - 16.0f;
        if (y + tooltipHeight > static_cast<float> (getHeight()) - 5.0f)
            y = anchor.y - tooltipHeight - 16.0f;
        x = juce::jlimit (5.0f, std::max (5.0f, static_cast<float> (getWidth()) - tooltipWidth - 5.0f), x);
        y = juce::jlimit (5.0f, std::max (5.0f, static_cast<float> (getHeight()) - tooltipHeight - 5.0f), y);

        const auto index = static_cast<std::size_t> (hoveredSlot);
        const auto bounds = juce::Rectangle<float> (x, y, tooltipWidth, tooltipHeight);
        g.setColour (juce::Colour (0xf0181e25));
        g.fillRoundedRectangle (bounds, 7.0f);
        g.setColour (goldBright.withAlpha (0.9f));
        g.drawRoundedRectangle (bounds, 7.0f, 1.0f);
        g.setColour (text);
        g.setFont (juce::Font (10.5f, juce::Font::bold));
        g.drawText ("IR " + juce::String (hoveredSlot + 1) + juce::String::fromUTF8 ("  ·  ")
                    + slotNames[index].substring (0, 27),
                    juce::Rectangle<float> (x + 9.0f, y + 5.0f, tooltipWidth - 18.0f, 16.0f),
                    juce::Justification::centredLeft, true);
        g.setFont (juce::Font (9.5f));
        g.setColour (goldBright);
        g.drawText ("GAIN   " + juce::String (slotGainDb[0][index], 1) + " dB     "
                    + "DELAY   " + juce::String (slotDelayMs[0][index], 2) + " ms",
                    juce::Rectangle<float> (x + 9.0f, y + 29.0f, tooltipWidth - 18.0f, 18.0f),
                    juce::Justification::centredLeft);
    }
}

void CabinetView::drawMicrophone (juce::Graphics& g, juce::Point<float> anchor, int microphoneIndex) const
{
    const auto micColour = microphoneIndex == 0
        ? goldBright : juce::Colour (0xff75c9ff);
    g.setColour (juce::Colour (0xffdce3ea));
    g.drawLine (anchor.x, anchor.y + 5.0f, anchor.x, anchor.y + 26.0f, 3.0f);
    g.drawLine (anchor.x, anchor.y + 25.0f, anchor.x - 15.0f, anchor.y + 35.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 25.0f, anchor.x + 15.0f, anchor.y + 35.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 25.0f, anchor.x, anchor.y + 37.0f, 2.5f);

    g.setColour (juce::Colour (0xff11161b).withAlpha (0.9f));
    g.fillRoundedRectangle (anchor.x - 8.0f, anchor.y - 24.0f, 16.0f, 30.0f, 7.0f);
    g.setColour (micColour);
    g.drawRoundedRectangle (anchor.x - 8.0f, anchor.y - 24.0f, 16.0f, 30.0f, 7.0f, 1.6f);
    g.setColour (juce::Colour (0xffaeb9c5));
    for (int line = 0; line < 5; ++line)
    {
        const auto y = anchor.y - 19.0f + static_cast<float> (line) * 4.0f;
        g.drawLine (anchor.x - 4.0f, y, anchor.x + 4.0f, y, 0.7f);
    }
    g.setColour (micColour.withAlpha (0.15f));
    g.fillEllipse (anchor.x - 17.0f, anchor.y - 33.0f, 34.0f, 34.0f);
    g.setColour (micColour);
    g.drawEllipse (anchor.x - 17.0f, anchor.y - 33.0f, 34.0f, 34.0f, 1.2f);
    g.setColour (text);
    g.setFont (juce::Font (10.0f, juce::Font::bold));
    g.drawText ("MIC",
                anchor.x - 28.0f, anchor.y + 39.0f, 56.0f, 14.0f,
                juce::Justification::centred);
}

void CabinetView::setParameter (const juce::String& id, float value)
{
    if (auto* parameter = parameters.getParameter (id))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        parameter->endChangeGesture();
    }
}

void CabinetView::updateMicFromPoint (int microphoneIndex, juce::Point<float> point)
{
    const auto centre = fieldCentre();
    const auto maxRadius = fieldRadius();
    auto delta = point - centre;
    const auto distance = delta.getDistanceFromOrigin();
    if (distance > maxRadius && distance > 0.0f)
        delta *= maxRadius / distance;

    const auto x = juce::jlimit (0.0f, 100.0f, 50.0f + (delta.x / maxRadius) * 50.0f);
    const auto y = juce::jlimit (0.0f, 100.0f, 50.0f + (delta.y / maxRadius) * 50.0f);
    const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
    setParameter (prefix + "X", x);
    setParameter (prefix + "Y", y);
    if (onMicMoved) onMicMoved (microphoneIndex);
    repaint();
}

void CabinetView::updateSlotFromPoint (int slot, juce::Point<float> point)
{
    if (slot < 0 || slot >= 8)
        return;
    const auto centre = fieldCentre();
    const auto delta = point - centre;
    auto angle = std::atan2 (delta.y, delta.x) * 180.0f / pi;
    if (angle < 0.0f) angle += 360.0f;
    slotAngles[static_cast<std::size_t> (slot)] = angle;
    if (onSlotMoved) onSlotMoved (slot, angle);
    repaint();
}

void CabinetView::setSlotName (int slot, const juce::String& name)
{
    if (slot < 0 || slot >= 8) return;
    if (slotNames[static_cast<std::size_t> (slot)] == name) return;
    slotNames[static_cast<std::size_t> (slot)] = name;
    repaint();
}

void CabinetView::setSlotWeight (int slot, float weight, int microphoneIndex)
{
    if (slot < 0 || slot >= 8 || microphoneIndex < 0 || microphoneIndex >= 2) return;
    auto& stored = slotWeights[static_cast<std::size_t> (microphoneIndex)][static_cast<std::size_t> (slot)];
    const auto value = juce::jlimit (0.0f, 1.0f, weight);
    if (juce::exactlyEqual (stored, value)) return;
    stored = value;
    repaint();
}

void CabinetView::setSlotAngle (int slot, float angleDegrees)
{
    if (slot < 0 || slot >= 8 || ! std::isfinite (angleDegrees)) return;
    auto angle = std::fmod (angleDegrees, 360.0f);
    if (angle < 0.0f) angle += 360.0f;
    if (juce::exactlyEqual (slotAngles[static_cast<std::size_t> (slot)], angle)) return;
    slotAngles[static_cast<std::size_t> (slot)] = angle;
    repaint();
}

void CabinetView::setSlotState (int slot, bool solo, bool mute, bool phaseInverted)
{
    if (slot < 0 || slot >= 8) return;
    const auto index = static_cast<std::size_t> (slot);
    if (slotSolo[index] == solo && slotMute[index] == mute && slotPhaseInverted[index] == phaseInverted) return;
    slotSolo[static_cast<std::size_t> (slot)] = solo;
    slotMute[static_cast<std::size_t> (slot)] = mute;
    slotPhaseInverted[static_cast<std::size_t> (slot)] = phaseInverted;
    repaint();
}

void CabinetView::setSlotDistanceInfo (int slot, int microphoneIndex, float gainDb, float delayMs)
{
    if (slot < 0 || slot >= 8 || microphoneIndex < 0 || microphoneIndex >= 2) return;
    const auto index = static_cast<std::size_t> (slot);
    const auto mic = static_cast<std::size_t> (microphoneIndex);
    slotGainDb[mic][index] = std::isfinite (gainDb) ? gainDb : 0.0f;
    slotDelayMs[mic][index] = std::isfinite (delayMs) ? delayMs : 0.0f;
}

void CabinetView::setSelectedSlot (int slot)
{
    selectedSlot = slot >= 0 && slot < 8 ? slot : -1;
    repaint();
}


void CabinetView::setNamesVisible (bool visible)
{
    namesVisible = visible;
    namesTargetOpacity = visible ? 1.0f : 0.0f;
    repaint();
}

void CabinetView::setLevelsVisible (bool visible)
{
    levelsVisible = visible;
    levelsTargetOpacity = visible ? 1.0f : 0.0f;
    repaint();
}

void CabinetView::advanceViewModeAnimations()
{
    const auto approach = [] (float value, float target)
    {
        return value + (target - value) * 0.22f;
    };
    const auto previousNames = namesOpacity, previousLevels = levelsOpacity;
    namesOpacity = approach (namesOpacity, namesTargetOpacity);
    levelsOpacity = approach (levelsOpacity, levelsTargetOpacity);
    if (std::abs (namesOpacity - namesTargetOpacity) < 0.01f) namesOpacity = namesTargetOpacity;
    if (std::abs (levelsOpacity - levelsTargetOpacity) < 0.01f) levelsOpacity = levelsTargetOpacity;
    if (! juce::exactlyEqual (namesOpacity, previousNames) || ! juce::exactlyEqual (levelsOpacity, previousLevels))
        repaint();
}

void CabinetView::setSlotLevel (int slot, float level)
{
    if (slot < 0 || slot >= 8) return;

    // Keep the visual response tied directly to the current measured level:
    // both attack and release are immediate, with no UI-side envelope smoothing.
    const auto value = std::isfinite (level) ? juce::jlimit (0.0f, 1.0f, level) : 0.0f;
    if (juce::exactlyEqual (slotLevels[static_cast<std::size_t> (slot)], value)) return;
    slotLevels[static_cast<std::size_t> (slot)] = value;
    if (levelsVisible) repaint();
}

void CabinetView::setPhaseAlignmentPoints (const std::array<juce::Point<float>, 10>& points, int count)
{
    phaseAlignmentPoints = points;
    phaseAlignmentPointCount = juce::jlimit (0, 10, count);
    repaint();
}

void CabinetView::setLevelAnimationPhase (float phase)
{
    levelAnimationPhase = std::isfinite (phase) ? std::fmod (phase + 1.0f, 1.0f) : 0.0f;
    // The waves only move while something is audible.
    const auto audible = std::any_of (slotLevels.begin(), slotLevels.end(), [] (float level) { return level > 0.0f; });
    if (levelsVisible && audible) repaint();
}

void CabinetView::mouseDown (const juce::MouseEvent& event)
{
    const auto point = event.position;
    // IR anchors get priority so the mic marker cannot make them difficult to grab.
    for (int i = 0; i < 8; ++i)
    {
        if (slotNames[static_cast<std::size_t> (i)] == "Empty")
            continue;
        if (point.getDistanceFrom (slotPoint (i)) <= 22.0f)
        {
            selectedSlot = i;
            hoveredSlot = i;
            hoverPosition = slotPoint (i);
            if (event.mods.isRightButtonDown())
            {
                const auto id = "irSlot" + juce::String (i + 1) + "Solo";
                const auto* current = parameters.getRawParameterValue (id);
                setParameter (id, current != nullptr && current->load() >= 0.5f ? 0.0f : 1.0f);
                repaint();
                return;
            }
            if (event.getNumberOfClicks() >= 2)
            {
                const auto id = "irSlot" + juce::String (i + 1) + "Mute";
                const auto* current = parameters.getRawParameterValue (id);
                setParameter (id, current != nullptr && current->load() >= 0.5f ? 0.0f : 1.0f);
                repaint();
                return;
            }
            draggingSlot = i;
            if (onSlotClicked) onSlotClicked (i);
            repaint();
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }

    for (int microphoneIndex = 0; microphoneIndex < 1; ++microphoneIndex)
    {
        const auto mic = micPoint (microphoneIndex);
        if (point.getDistanceFrom (mic) <= 32.0f)
        {
            if (event.mods.isRightButtonDown() && event.getNumberOfClicks() >= 2)
            {
                const auto prefix = microphoneIndex == 0 ? juce::String ("micA") : juce::String ("micB");
                setParameter (prefix + "X", 50.0f);
                setParameter (prefix + "Y", 50.0f);
                if (onMicMoved) onMicMoved (microphoneIndex);
                repaint();
                return;
            }
            draggingMic = microphoneIndex;
            dragOffset = mic - point;
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }
}

void CabinetView::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingSlot >= 0)
    {
        updateSlotFromPoint (draggingSlot, event.position);
        hoveredSlot = draggingSlot;
        hoverPosition = slotPoint (draggingSlot);
        repaint();
    }
    else if (draggingMic >= 0)
        updateMicFromPoint (draggingMic, event.position + dragOffset);
}

void CabinetView::mouseUp (const juce::MouseEvent&)
{
    draggingSlot = -1;
    draggingMic = -1;
    dragOffset = {};
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void CabinetView::mouseMove (const juce::MouseEvent& event)
{
    auto nearestSlot = -1;
    auto nearestDistance = 20.0f;
    for (int slot = 0; slot < 8; ++slot)
    {
        if (slotNames[static_cast<std::size_t> (slot)] == "Empty") continue;
        const auto distance = event.position.getDistanceFrom (slotPoint (slot));
        if (distance <= nearestDistance)
        {
            nearestDistance = distance;
            nearestSlot = slot;
        }
    }

    if (nearestSlot != hoveredSlot || event.position.getDistanceFrom (hoverPosition) > 2.0f)
    {
        hoveredSlot = nearestSlot;
        hoverPosition = event.position;
        repaint();
    }
}

void CabinetView::mouseExit (const juce::MouseEvent&)
{
    if (hoveredSlot >= 0)
    {
        hoveredSlot = -1;
        repaint();
    }
}
} // namespace cabmicir
