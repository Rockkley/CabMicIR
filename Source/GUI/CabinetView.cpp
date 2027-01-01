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
    return std::max (30.0f, std::min (getWidth() * 0.5f - 110.0f, getHeight() * 0.5f - 46.0f));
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

    g.setColour (theme::panel);
    g.fillEllipse (circle);
    g.setColour (theme::line);
    g.drawEllipse (circle, 1.5f);
    for (const auto fraction : { 0.33f, 0.66f })
        g.drawEllipse (circle.withSizeKeepingCentre (circle.getWidth() * fraction, circle.getHeight() * fraction), 0.8f);
    g.drawLine (centre.x - 6.0f, centre.y, centre.x + 6.0f, centre.y, 1.2f);
    g.drawLine (centre.x, centre.y - 6.0f, centre.x, centre.y + 6.0f, 1.2f);

    for (int i = 0; i < 8; ++i)
        if (slots[static_cast<std::size_t> (i)].loaded)
            paintPath (g, i);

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

        const auto outward = (point - centre) / radius;
        juce::String text = slot.mute ? "muted" : juce::String (juce::roundToInt (slot.share * 100.0f)) + "%";
        if (slot.solo) text = "solo " + text;
        if (slot.inverted) text += juce::String::fromUTF8 (" ø");
        if (namesVisible) text = slot.name.upToLastOccurrenceOf (".", false, true) + "  " + text;

        g.setFont (theme::font (12.0f, i == selected));
        const auto width = juce::jlimit (40.0f, 190.0f, juce::GlyphArrangement::getStringWidth (theme::font (12.0f, true), text) + 8.0f);
        const auto halfExtent = std::abs (outward.x) * width * 0.5f + std::abs (outward.y) * 9.0f;
        auto label = juce::Rectangle<float> (width, 18.0f).withCentre (point + outward * (halfExtent + markerRadius + 6.0f));
        label = label.constrainedWithin (getLocalBounds().toFloat().withTrimmedBottom (22.0f));
        g.setColour (i == selected ? theme::foreground : theme::muted);
        g.drawFittedText (text, label.toNearestInt(), juce::Justification::centred, 1, 0.8f);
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

void CabinetView::paintPath (juce::Graphics& g, int index) const
{
    const auto& slot = slots[static_cast<std::size_t> (index)];
    const auto level = levelsVisible ? juce::jlimit (0.0f, 1.0f, levels[static_cast<std::size_t> (index)]) : 0.0f;
    auto colour = theme::slotColour (index);
    if (level > 0.85f)
        colour = colour.interpolatedWith (theme::warning, juce::jlimit (0.0f, 1.0f, (level - 0.85f) / 0.15f));

    const auto start = slotPoint (index);
    const auto axis = micPoint() - start;
    const auto length = axis.getDistanceFromOrigin();
    if (length < 1.0f) return;
    const juce::Point<float> side { -axis.y / length, axis.x / length };

    // A wave from the IR to the mic; its height follows the measured level of that IR.
    juce::Path path;
    path.startNewSubPath (start);
    for (int step = 1; step <= 48; ++step)
    {
        const auto t = static_cast<float> (step) / 48.0f;
        const auto wave = std::sin ((t * 5.0f - animation) * juce::MathConstants<float>::twoPi)
                          * std::sin (t * juce::MathConstants<float>::pi)
                          * juce::jmin (12.0f, length * 0.05f) * level;
        path.lineTo (start + axis * t + side * wave);
    }
    const auto alpha = slot.share <= 0.0f ? 0.1f : (index == selected ? 0.95f : 0.45f);
    g.setColour (colour.withAlpha (alpha));
    g.strokePath (path, juce::PathStrokeType (index == selected ? 2.4f : 1.6f, juce::PathStrokeType::curved));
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

void CabinetView::setPhasePoints (std::vector<PhasePoint> points, int chosen)
{
    phasePoints = std::move (points);
    chosenPoint = chosen;
    if (hoveredPoint >= static_cast<int> (phasePoints.size())) hoveredPoint = -1;
    repaint();
}

void CabinetView::setNamesVisible (bool visible)  { namesVisible = visible; repaint(); }
void CabinetView::setLevelsVisible (bool visible) { levelsVisible = visible; repaint(); }

void CabinetView::setSlotLevel (int slot, float level)
{
    // Immediate attack and release, as intended by the original design.
    const auto value = std::isfinite (level) ? juce::jlimit (0.0f, 1.0f, level) : 0.0f;
    auto& stored = levels[static_cast<std::size_t> (slot)];
    if (juce::exactlyEqual (stored, value)) return;
    stored = value;
    if (levelsVisible) repaint();
}

void CabinetView::setAnimationPhase (float phase)
{
    animation = phase;
    const auto audible = std::any_of (levels.begin(), levels.end(), [] (float level) { return level > 0.0f; });
    if (levelsVisible && audible) repaint();
}
} // namespace cabmicir
