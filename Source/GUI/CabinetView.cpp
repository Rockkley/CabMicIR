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
        slotWeights[static_cast<std::size_t> (i)] = 0.0f;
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
    const auto radius = fieldRadius() * 0.91f;
    return { centre.x + std::cos (angle) * radius, centre.y + std::sin (angle) * radius };
}

juce::Point<float> CabinetView::micPoint() const
{
    const auto centre = fieldCentre();
    const auto radius = fieldRadius() * 0.78f;
    const auto* xParameter = parameters.getRawParameterValue ("micAX");
    const auto* yParameter = parameters.getRawParameterValue ("micAY");
    const auto x = xParameter != nullptr ? xParameter->load() : 50.0f;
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
    g.drawText ("DRAG IR POINTS AROUND THE RIM  •  MOVE MIC INSIDE THE CIRCLE",
                4, getHeight() - 22, getWidth() - 8, 16, juce::Justification::centred);

    // Draw only occupied IR positions. Each point's halo shows its current blend share.
    for (int i = 0; i < 8; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        if (slotNames[index] == "Empty")
            continue;

        const auto point = slotPoint (i);
        const auto weight = juce::jlimit (0.0f, 1.0f, slotWeights[index]);
        const auto selected = selectedSlot == i;
        const auto glowRadius = 13.0f + 19.0f * std::sqrt (weight);
        if (weight > 0.001f)
        {
            g.setColour (gold.withAlpha (0.08f + 0.22f * weight));
            g.fillEllipse (point.x - glowRadius, point.y - glowRadius,
                           glowRadius * 2.0f, glowRadius * 2.0f);
        }

        g.setColour (selected ? goldBright : juce::Colour (0xffc9d2dc));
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
        if (weight > 0.005f)
        {
            g.setColour (goldBright);
            g.setFont (juce::Font (9.0f, juce::Font::bold));
            g.drawText (juce::String (juce::roundToInt (weight * 100.0f)) + "%",
                        juce::Rectangle<float> (point.x - 22.0f, point.y + 13.0f, 44.0f, 13.0f),
                        juce::Justification::centred);
        }
    }

    const auto mic = micPoint();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (mic.x - 23.0f, mic.y + 13.0f, 46.0f, 12.0f);
    drawMicrophone (g, mic);
}

void CabinetView::drawMicrophone (juce::Graphics& g, juce::Point<float> anchor) const
{
    g.setColour (juce::Colour (0xffdce3ea));
    g.drawLine (anchor.x, anchor.y + 5.0f, anchor.x, anchor.y + 26.0f, 3.0f);
    g.drawLine (anchor.x, anchor.y + 25.0f, anchor.x - 15.0f, anchor.y + 35.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 25.0f, anchor.x + 15.0f, anchor.y + 35.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 25.0f, anchor.x, anchor.y + 37.0f, 2.5f);

    g.setColour (juce::Colour (0xff11161b).withAlpha (0.9f));
    g.fillRoundedRectangle (anchor.x - 8.0f, anchor.y - 24.0f, 16.0f, 30.0f, 7.0f);
    g.setColour (goldBright);
    g.drawRoundedRectangle (anchor.x - 8.0f, anchor.y - 24.0f, 16.0f, 30.0f, 7.0f, 1.6f);
    g.setColour (juce::Colour (0xffaeb9c5));
    for (int line = 0; line < 5; ++line)
    {
        const auto y = anchor.y - 19.0f + static_cast<float> (line) * 4.0f;
        g.drawLine (anchor.x - 4.0f, y, anchor.x + 4.0f, y, 0.7f);
    }
    g.setColour (gold.withAlpha (0.15f));
    g.fillEllipse (anchor.x - 17.0f, anchor.y - 33.0f, 34.0f, 34.0f);
    g.setColour (gold);
    g.drawEllipse (anchor.x - 17.0f, anchor.y - 33.0f, 34.0f, 34.0f, 1.2f);
    g.setColour (text);
    g.setFont (juce::Font (10.0f, juce::Font::bold));
    g.drawText ("MIC", anchor.x - 24.0f, anchor.y + 39.0f, 48.0f, 14.0f, juce::Justification::centred);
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

void CabinetView::updateMicFromPoint (juce::Point<float> point)
{
    const auto centre = fieldCentre();
    const auto maxRadius = fieldRadius() * 0.78f;
    auto delta = point - centre;
    const auto distance = delta.getDistanceFromOrigin();
    if (distance > maxRadius && distance > 0.0f)
        delta *= maxRadius / distance;

    const auto x = juce::jlimit (0.0f, 100.0f, 50.0f + (delta.x / maxRadius) * 50.0f);
    const auto y = juce::jlimit (0.0f, 100.0f, 50.0f + (delta.y / maxRadius) * 50.0f);
    setParameter ("micAX", x);
    setParameter ("micAY", y);
    if (onMicMoved) onMicMoved();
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
    slotNames[static_cast<std::size_t> (slot)] = name;
    repaint();
}

void CabinetView::setSlotWeight (int slot, float weight)
{
    if (slot < 0 || slot >= 8) return;
    slotWeights[static_cast<std::size_t> (slot)] = juce::jlimit (0.0f, 1.0f, weight);
    repaint();
}

void CabinetView::setSlotAngle (int slot, float angleDegrees)
{
    if (slot < 0 || slot >= 8 || ! std::isfinite (angleDegrees)) return;
    auto angle = std::fmod (angleDegrees, 360.0f);
    if (angle < 0.0f) angle += 360.0f;
    slotAngles[static_cast<std::size_t> (slot)] = angle;
    repaint();
}

void CabinetView::setSelectedSlot (int slot)
{
    selectedSlot = slot >= 0 && slot < 8 ? slot : -1;
    repaint();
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
            draggingSlot = i;
            if (onSlotClicked) onSlotClicked (i);
            repaint();
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }

    if (point.getDistanceFrom (micPoint()) <= 32.0f)
    {
        draggingMic = true;
        dragOffset = micPoint() - point;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
}

void CabinetView::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingSlot >= 0)
        updateSlotFromPoint (draggingSlot, event.position);
    else if (draggingMic)
        updateMicFromPoint (event.position + dragOffset);
}

void CabinetView::mouseUp (const juce::MouseEvent&)
{
    draggingSlot = -1;
    draggingMic = false;
    dragOffset = {};
    setMouseCursor (juce::MouseCursor::NormalCursor);
}
} // namespace cabmicir
