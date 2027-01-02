#include "CabinetView.h"
#include "../Parameters.h"
#include <algorithm>
#include <cmath>

namespace cabmicir
{
namespace
{
constexpr float markerRadius = 13.0f;
}

CabinetView::CabinetView (juce::AudioProcessorValueTreeState& state) : parameters (state) {}

juce::Point<float> CabinetView::fieldCentre() const
{
    return { getWidth() * 0.5f, getHeight() * 0.5f - 8.0f };
}

float CabinetView::fieldRadius() const
{
    // Leaves room above and below for names, and the hint line.
    return std::max (30.0f, std::min (getWidth() * 0.5f - 120.0f, getHeight() * 0.5f - 52.0f));
}

juce::Point<float> CabinetView::slotPoint (int slot) const
{
    const auto angle = juce::degreesToRadians (slots[static_cast<std::size_t> (slot)].angleDegrees);
    return fieldCentre() + juce::Point<float> (std::cos (angle), std::sin (angle)) * fieldRadius();
}

juce::Point<float> CabinetView::micPoint() const
{
    const auto x = parameters.getRawParameterValue ("micAX")->load();
    const auto y = parameters.getRawParameterValue ("micAY")->load();
    return fieldCentre() + juce::Point<float> (x - 50.0f, y - 50.0f) * (0.02f * fieldRadius());
}

int CabinetView::slotAt (juce::Point<float> point) const
{
    for (int i = 0; i < 8; ++i)
        if (slots[static_cast<std::size_t> (i)].loaded && point.getDistanceFrom (slotPoint (i)) <= markerRadius + 6.0f)
            return i;
    return -1;
}

int CabinetView::phasePointAt (juce::Point<float> point) const
{
    for (int i = 0; i < static_cast<int> (phasePoints.size()); ++i)
        if (point.getDistanceFrom (fieldCentre() + phasePoints[static_cast<std::size_t> (i)].position * fieldRadius()) <= 10.0f)
            return i;
    return -1;
}

void CabinetView::paint (juce::Graphics& g)
{
    const auto centre = fieldCentre();
    const auto radius = fieldRadius();
    const auto circle = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);

    juce::ColourGradient surface (juce::Colour (0xff2b343e), centre.x - radius * 0.55f, centre.y - radius * 0.65f,
                                  juce::Colour (0xff1a2027), centre.x + radius * 0.75f, centre.y + radius * 0.82f, true);
    g.setGradientFill (surface);
    g.fillEllipse (circle);
    g.setColour (theme::accent.withAlpha (0.62f));
    g.drawEllipse (circle, 2.0f);

    // Three rings and sixteen sectors, as in the original field.
    for (int ring = 1; ring <= 3; ++ring)
    {
        g.setColour (juce::Colours::white.withAlpha (ring == 3 ? 0.12f : 0.065f));
        g.drawEllipse (circle.withSizeKeepingCentre (radius * 0.5f * static_cast<float> (ring),
                                                     radius * 0.5f * static_cast<float> (ring)), 1.0f);
    }
    for (int spoke = 0; spoke < 16; ++spoke)
    {
        const auto angle = static_cast<float> (spoke) * juce::MathConstants<float>::pi / 8.0f;
        const juce::Point<float> direction { std::cos (angle), std::sin (angle) };
        g.setColour (juce::Colours::white.withAlpha (spoke % 2 == 0 ? 0.10f : 0.045f));
        g.drawLine ({ centre + direction * (radius * 0.22f), centre + direction * (radius * 0.91f) }, 1.0f);
    }
    g.setColour (theme::accent.withAlpha (0.13f));
    g.fillEllipse (circle.withSizeKeepingCentre (14.0f, 14.0f));
    g.setColour (theme::accent.withAlpha (0.6f));
    g.drawEllipse (circle.withSizeKeepingCentre (14.0f, 14.0f), 1.0f);

    if (stereoSides)
    {
        g.setColour (theme::accent.withAlpha (0.8f));
        g.setFont (theme::font (15.0f, true));
        g.drawText ("L", juce::Rectangle<float> (20.0f, 20.0f).withCentre (centre.translated (-radius * 0.8f, -12.0f)), juce::Justification::centred);
        g.drawText ("R", juce::Rectangle<float> (20.0f, 20.0f).withCentre (centre.translated (radius * 0.8f, -12.0f)), juce::Justification::centred);
    }

    if (levelsOpacity > 0.005f)
        for (int i = 0; i < 8; ++i)
            if (slots[static_cast<std::size_t> (i)].loaded)
                paintWave (g, i);

    // Phase positions: small diamonds, clearly unlike the round IR markers.
    for (int i = 0; i < static_cast<int> (phasePoints.size()); ++i)
    {
        const auto point = centre + phasePoints[static_cast<std::size_t> (i)].position * radius;
        const auto size = i == chosenPoint || i == hoveredPoint ? 7.0f : 5.0f;
        juce::Path diamond;
        diamond.addQuadrilateral (point.x, point.y - size, point.x + size, point.y,
                                  point.x, point.y + size, point.x - size, point.y);
        g.setColour (i == chosenPoint ? theme::accent : theme::background);
        g.fillPath (diamond);
        g.setColour (i == chosenPoint ? theme::accent : theme::foreground.withAlpha (0.7f));
        g.strokePath (diamond, juce::PathStrokeType (1.4f));
    }

    paintMic (g);

    const auto labels = placeLabels();
    for (int i = 0; i < 8; ++i)
    {
        const auto& slot = slots[static_cast<std::size_t> (i)];
        if (! slot.loaded) continue;
        const auto point = slotPoint (i);
        const auto silent = slot.share <= 0.0f;
        const auto marker = juce::Rectangle<float> (markerRadius * 2.0f, markerRadius * 2.0f).withCentre (point);

        if (i == selected)
        {
            g.setColour (theme::foreground);
            g.drawEllipse (marker.expanded (4.0f), 2.0f);
        }
        g.setColour (theme::slotColour (i).withAlpha (silent ? 0.3f : 1.0f));
        g.fillEllipse (marker);
        g.setColour (theme::background);
        g.setFont (theme::font (13.0f, true));
        g.drawText (juce::String (i + 1), marker, juce::Justification::centred);

        paintLabel (g, i, labels[static_cast<std::size_t> (i)]);
    }

    g.setColour (theme::muted);
    g.setFont (theme::font (12.0f));
    const bool any = std::any_of (slots.begin(), slots.end(), [] (const Slot& s) { return s.loaded; });
    g.drawText (any ? "Drag the mic to blend, or a numbered dot around the rim. Right-click a dot: solo. Double-click: mute."
                    : "Add an impulse response to start blending.",
                getLocalBounds().removeFromBottom (20), juce::Justification::centred, true);

    if (hoveredSlot >= 0)
    {
        const auto& slot = slots[static_cast<std::size_t> (hoveredSlot)];
        paintBubble (g, slotPoint (hoveredSlot), slot.name,
                     "Level " + juce::String (slot.gainDb, 1) + " dB,  delay " + juce::String (slot.delayMs, 2) + " ms",
                     theme::slotColour (hoveredSlot));
    }
    else if (hoveredPoint >= 0)
    {
        const auto& candidate = phasePoints[static_cast<std::size_t> (hoveredPoint)];
        paintBubble (g, centre + candidate.position * radius, "Phase position " + juce::String (hoveredPoint + 1),
                     "Deviation " + juce::String (candidate.deviationDegrees, 0)
                         + juce::String::fromUTF8 ("°. Click to move the mic here."), theme::accent);
    }
}

juce::String CabinetView::infoText (int index) const
{
    const auto& slot = slots[static_cast<std::size_t> (index)];
    juce::String info = slot.mute ? "muted" : juce::String (juce::roundToInt (slot.share * 100.0f)) + "%";
    if (slot.solo) info = "solo " + info;
    if (slot.showDelay) info += "   " + juce::String (slot.delayMs, 1) + " ms";
    if (slot.inverted) info += juce::String::fromUTF8 ("   ø");
    return info;
}

std::array<juce::Rectangle<float>, 8> CabinetView::placeLabels() const
{
    std::array<juce::Rectangle<float>, 8> result {};
    std::vector<juce::Rectangle<float>> taken;
    for (int i = 0; i < 8; ++i)
        if (slots[static_cast<std::size_t> (i)].loaded)
            taken.push_back (juce::Rectangle<float> (markerRadius * 2.0f, markerRadius * 2.0f).withCentre (slotPoint (i)));

    const auto limits = getLocalBounds().toFloat().withTrimmedBottom (20.0f);
    for (int i = 0; i < 8; ++i)
    {
        const auto& slot = slots[static_cast<std::size_t> (i)];
        if (! slot.loaded) continue;
        const auto point = slotPoint (i);
        const auto outward = (point - fieldCentre()) / fieldRadius();
        const auto name = slot.name.upToLastOccurrenceOf (".", false, true);
        const auto width = juce::jlimit (96.0f, 170.0f,
            std::max (juce::GlyphArrangement::getStringWidth (theme::font (12.0f, true), name) + 18.0f,
                      juce::GlyphArrangement::getStringWidth (theme::font (11.5f, true), infoText (i)) + 8.0f));

        const auto side = outward.x < -0.05f ? -1.0f : 1.0f;
        const auto radial = outward * (std::abs (outward.x) * width * 0.5f + std::abs (outward.y) * 17.0f + markerRadius + 4.0f);
        const auto beside = width * 0.5f + markerRadius + 10.0f;
        // Preferred first. Top and bottom markers have no room above or below them.
        std::array<juce::Point<float>, 7> offsets {
            radial, juce::Point<float> { side * beside, 0.0f }, { side * beside, 34.0f }, { side * beside, -34.0f },
            { -side * beside, 0.0f }, radial + juce::Point<float> { 0.0f, 36.0f }, radial - juce::Point<float> { 0.0f, 36.0f } };
        if (std::abs (outward.y) > 0.85f)
            std::swap (offsets[0], offsets[1]);

        auto best = juce::Rectangle<float>();
        auto bestOverlap = -1.0f;
        for (const auto& offset : offsets)
        {
            const auto candidate = juce::Rectangle<float> (width, 34.0f).withCentre (point + offset).constrainedWithin (limits);
            auto overlap = 0.0f;
            for (const auto& other : taken)
            {
                const auto shared = candidate.getIntersection (other);
                overlap += shared.getWidth() * shared.getHeight();
            }
            if (bestOverlap < 0.0f || overlap < bestOverlap) { best = candidate; bestOverlap = overlap; }
            if (overlap <= 0.0f) break;
        }
        result[static_cast<std::size_t> (i)] = best;
        taken.push_back (best);
    }
    return result;
}

void CabinetView::paintLabel (juce::Graphics& g, int index, juce::Rectangle<float> block) const
{
    const auto name = slots[static_cast<std::size_t> (index)].name.upToLastOccurrenceOf (".", false, true);
    const auto info = infoText (index);

    const auto nameBox = block.removeFromTop (20.0f);
    if (namesOpacity > 0.005f)
    {
        g.setColour (theme::panel.withAlpha (0.92f * namesOpacity));
        g.fillRoundedRectangle (nameBox, 5.0f);
        g.setColour (theme::accent.withAlpha (0.82f * namesOpacity));
        g.drawRoundedRectangle (nameBox, 5.0f, 0.9f);
        g.setColour (theme::foreground.withAlpha (namesOpacity));
        g.setFont (theme::font (12.0f, true));
        g.drawFittedText (name, nameBox.reduced (6.0f, 1.0f).toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }
    g.setColour (index == selected ? theme::foreground : theme::muted);
    g.setFont (theme::font (11.5f, index == selected));
    g.drawText (info, block, juce::Justification::centred);
}

// The level meter of the original design: a sine wave from the IR to the mic whose height and
// colour (green, yellow, red) follow the measured level, with a pulse travelling along it.
void CabinetView::paintWave (juce::Graphics& g, int index) const
{
    const auto level = juce::jlimit (0.0f, 1.0f, levels[static_cast<std::size_t> (index)]);
    auto meter = juce::Colour (0xff42d58a).interpolatedWith (juce::Colour (0xffffd15c),
                     juce::jlimit (0.0f, 1.0f, (level - 0.55f) / 0.30f));
    if (level > 0.85f)
        meter = juce::Colour (0xffffd15c).interpolatedWith (juce::Colour (0xffff5d62),
                    juce::jlimit (0.0f, 1.0f, (level - 0.85f) / 0.15f));

    constexpr int segments = 56;
    constexpr float waveCycles = 5.5f;
    const auto start = slotPoint (index);
    const auto axis = micPoint() - start;
    const auto length = axis.getDistanceFromOrigin();
    const auto direction = length > 0.001f ? axis / length : juce::Point<float> (1.0f, 0.0f);
    const juce::Point<float> side { -direction.y, direction.x };
    const auto amplitude = juce::jmin (14.0f, length * 0.045f) * level;
    const auto wavePoint = [&] (float t)
    {
        const auto angle = (t * waveCycles + animation) * juce::MathConstants<float>::twoPi;
        const auto envelope = std::sin (t * juce::MathConstants<float>::pi);
        return start + axis * t + side * (std::sin (angle) * amplitude * envelope);
    };

    juce::Path wave;
    wave.startNewSubPath (wavePoint (0.0f));
    for (int segment = 1; segment <= segments; ++segment)
        wave.lineTo (wavePoint (static_cast<float> (segment) / segments));
    g.setColour (meter.withAlpha ((0.18f + 0.30f * level) * levelsOpacity));
    g.strokePath (wave, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    for (int segment = 0; segment < segments; ++segment)
    {
        const auto t0 = static_cast<float> (segment) / segments;
        const auto t1 = static_cast<float> (segment + 1) / segments;
        const auto travel = std::fmod (1.0f - animation + (t0 + t1) * 0.5f * 1.35f, 1.0f);
        const auto pulse = std::max (0.0f, 1.0f - std::min (travel, 1.0f - travel) * 7.0f);
        const auto brightness = 0.22f + level * 0.35f + pulse * (0.25f + level * 0.75f);
        g.setColour (meter.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 0.92f, brightness))
                          .withAlpha ((0.30f + 0.70f * level) * levelsOpacity));
        g.drawLine ({ wavePoint (t0), wavePoint (t1) }, 2.2f + level * 1.2f);
    }
}

void CabinetView::paintMic (juce::Graphics& g) const
{
    const auto at = micPoint();
    g.setColour (theme::accent.withAlpha (0.18f));
    g.fillEllipse (juce::Rectangle<float> (46.0f, 46.0f).withCentre (at));
    g.setColour (theme::background);
    g.fillRoundedRectangle (at.x - 8.0f, at.y - 15.0f, 16.0f, 24.0f, 8.0f);
    g.setColour (theme::accent);
    g.drawRoundedRectangle (at.x - 8.0f, at.y - 15.0f, 16.0f, 24.0f, 8.0f, 2.0f);
    juce::Path cradle;
    cradle.addCentredArc (at.x, at.y, 12.5f, 12.5f, 0.0f, juce::MathConstants<float>::halfPi,
                          juce::MathConstants<float>::pi * 1.5f, true);
    g.strokePath (cradle, juce::PathStrokeType (2.0f));
    g.drawLine (at.x, at.y + 12.5f, at.x, at.y + 19.0f, 2.0f);
}

void CabinetView::paintBubble (juce::Graphics& g, juce::Point<float> anchor, const juce::String& title,
                               const juce::String& detail, juce::Colour colour) const
{
    auto bounds = juce::Rectangle<float> (250.0f, 46.0f).withPosition (anchor.x + 16.0f, anchor.y + 16.0f);
    bounds = bounds.constrainedWithin (getLocalBounds().toFloat());
    if (bounds.contains (anchor))
        bounds.setY (anchor.y - 62.0f);
    g.setColour (theme::background.withAlpha (0.96f));
    g.fillRoundedRectangle (bounds, 7.0f);
    g.setColour (colour);
    g.drawRoundedRectangle (bounds, 7.0f, 1.2f);
    auto text = bounds.reduced (10.0f, 5.0f);
    g.setColour (theme::foreground);
    g.setFont (theme::font (13.0f, true));
    g.drawText (title, text.removeFromTop (19.0f), juce::Justification::centredLeft, true);
    g.setColour (theme::muted);
    g.setFont (theme::font (12.0f));
    g.drawText (detail, text, juce::Justification::centredLeft, true);
}

void CabinetView::toggleParameter (const juce::String& id)
{
    if (auto* parameter = parameters.getParameter (id))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->getValue() >= 0.5f ? 0.0f : 1.0f);
        parameter->endChangeGesture();
    }
}

void CabinetView::moveMic (juce::Point<float> point)
{
    const auto radius = fieldRadius();
    auto offset = point - fieldCentre();
    if (const auto distance = offset.getDistanceFromOrigin(); distance > radius)
        offset *= radius / distance;
    parameters.getParameter ("micAX")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, 0.5f + offset.x / radius * 0.5f));
    parameters.getParameter ("micAY")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, 0.5f + offset.y / radius * 0.5f));
    if (onMicMoved) onMicMoved();
    repaint();
}

void CabinetView::mouseDown (const juce::MouseEvent& event)
{
    hoveredSlot = hoveredPoint = -1;

    // IR markers come first so the mic cannot make them hard to grab.
    if (const auto slot = slotAt (event.position); slot >= 0)
    {
        setSelectedSlot (slot);
        if (onSlotClicked) onSlotClicked (slot);
        if (event.mods.isRightButtonDown())       toggleParameter (slotParameterId (slot, "Solo"));
        else if (event.getNumberOfClicks() >= 2)  toggleParameter (slotParameterId (slot, "Mute"));
        else                                      draggingSlot = slot;
        return;
    }

    const auto onMic = event.position.getDistanceFrom (micPoint()) <= 24.0f;

    // Right button: a double click on the mic centres it; it never drags or jumps.
    if (event.mods.isRightButtonDown())
    {
        if (onMic && event.getNumberOfClicks() >= 2)
        {
            for (auto* id : { "micAX", "micAY" })
            {
                auto* parameter = parameters.getParameter (id);
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (0.5f);
                parameter->endChangeGesture();
            }
            if (onMicMoved) onMicMoved();
            repaint();
        }
        return;
    }

    if (! onMic)
        if (const auto candidate = phasePointAt (event.position); candidate >= 0)
        {
            if (onPhasePointClicked) onPhasePointClicked (candidate);
            return;
        }

    if (onMic || event.position.getDistanceFrom (fieldCentre()) <= fieldRadius())
    {
        draggingMic = true;
        // Grabbing the mic keeps its offset; clicking elsewhere jumps to that spot.
        dragOffset = onMic ? micPoint() - event.position : juce::Point<float>();
        for (auto* id : { "micAX", "micAY" })
            parameters.getParameter (id)->beginChangeGesture();
        moveMic (event.position + dragOffset);
    }
}

void CabinetView::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingSlot >= 0)
    {
        const auto offset = event.position - fieldCentre();
        auto angle = juce::radiansToDegrees (std::atan2 (offset.y, offset.x));
        if (angle < 0.0f) angle += 360.0f;
        slots[static_cast<std::size_t> (draggingSlot)].angleDegrees = angle;
        if (onSlotMoved) onSlotMoved (draggingSlot, angle);
        repaint();
    }
    else if (draggingMic)
    {
        moveMic (event.position + dragOffset);
    }
}

void CabinetView::mouseUp (const juce::MouseEvent&)
{
    if (draggingMic)
        for (auto* id : { "micAX", "micAY" })
            parameters.getParameter (id)->endChangeGesture();
    draggingMic = false;
    draggingSlot = -1;
}

void CabinetView::mouseMove (const juce::MouseEvent& event)
{
    const auto slot = slotAt (event.position);
    const auto point = slot < 0 ? phasePointAt (event.position) : -1;
    const auto draggable = slot >= 0 || point >= 0 || event.position.getDistanceFrom (micPoint()) <= 24.0f;
    setMouseCursor (draggable ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (slot == hoveredSlot && point == hoveredPoint) return;
    hoveredSlot = slot;
    hoveredPoint = point;
    repaint();
}

void CabinetView::mouseExit (const juce::MouseEvent&)
{
    hoveredSlot = hoveredPoint = -1;
    repaint();
}

void CabinetView::setSlot (int index, const Slot& value)
{
    auto& slot = slots[static_cast<std::size_t> (index)];
    if (slot == value) return;
    slot = value;
    if (! slot.loaded && hoveredSlot == index) hoveredSlot = -1;
    repaint();
}

void CabinetView::setSelectedSlot (int slot)
{
    if (selected == slot) return;
    selected = slot;
    repaint();
}

void CabinetView::setStereoSides (bool shown)
{
    if (stereoSides == shown) return;
    stereoSides = shown;
    repaint();
}

void CabinetView::setPhasePoints (std::vector<PhasePoint> points, int chosen)
{
    phasePoints = std::move (points);
    chosenPoint = chosen;
    if (hoveredPoint >= static_cast<int> (phasePoints.size())) hoveredPoint = -1;
    repaint();
}

void CabinetView::setNamesVisible (bool visible, bool animated)
{
    namesTarget = visible ? 1.0f : 0.0f;
    if (! animated) namesOpacity = namesTarget;
    repaint();
}

void CabinetView::setLevelsVisible (bool visible, bool animated)
{
    levelsTarget = visible ? 1.0f : 0.0f;
    if (! animated) levelsOpacity = levelsTarget;
    repaint();
}

void CabinetView::setSlotLevel (int slot, float level)
{
    // Immediate attack and release, as intended by the original design.
    levels[static_cast<std::size_t> (slot)] = std::isfinite (level) ? juce::jlimit (0.0f, 1.0f, level) : 0.0f;
}

void CabinetView::animate (float wavePhase)
{
    auto fading = false;
    const auto approach = [&fading] (float& value, float target)
    {
        if (juce::exactlyEqual (value, target)) return;
        value += (target - value) * 0.22f;
        if (std::abs (value - target) < 0.01f) value = target;
        fading = true;
    };
    approach (namesOpacity, namesTarget);
    approach (levelsOpacity, levelsTarget);
    animation = wavePhase;

    const auto waves = levelsOpacity > 0.005f
        && std::any_of (slots.begin(), slots.end(), [] (const Slot& slot) { return slot.loaded; });
    if (fading || waves) repaint();
}
} // namespace cabmicir
