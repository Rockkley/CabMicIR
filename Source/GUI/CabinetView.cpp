#include "CabinetView.h"
#include <algorithm>
#include <cmath>

namespace cabmicir
{
namespace
{
const juce::Colour panel (0xff20252c);
const juce::Colour edge (0xff555e69);
const juce::Colour gold (0xffffc36b);
const juce::Colour text (0xffe7eaf0);
}

CabinetView::CabinetView (juce::AudioProcessorValueTreeState& state) : parameters (state)
{
    slotNames.fill ("Empty");
    slotWeights.fill (0.0f);
    setMouseCursor (juce::MouseCursor::NormalCursor);
    setWantsKeyboardFocus (false);
}

juce::Rectangle<float> CabinetView::cabinetFront() const
{
    const auto w = static_cast<float> (getWidth());
    const auto h = static_cast<float> (getHeight());
    return { w * 0.10f, h * 0.10f, w * 0.80f, h * 0.46f };
}

juce::Point<float> CabinetView::slotPoint (int slot) const
{
    const auto front = cabinetFront();
    const auto x = front.getX() + front.getWidth() * (static_cast<float> (slot) / 6.0f);
    return { x, front.getY() + front.getHeight() * 0.60f };
}

juce::Point<float> CabinetView::micPoint() const
{
    const auto x = parameters.getRawParameterValue ("micAX")->load() * 0.01f;
    const auto depth = parameters.getRawParameterValue ("micADepthCm")->load();
    const auto front = cabinetFront();
    const auto px = front.getX() + front.getWidth() * x;
    const auto py = front.getBottom() + 25.0f + depth * 0.78f;
    return { px, py };
}

void CabinetView::setSlotName (int slot, const juce::String& name)
{
    if (slot < 0 || slot >= static_cast<int> (slotNames.size())) return;
    slotNames[static_cast<std::size_t> (slot)] = name.isNotEmpty() ? name : "Empty";
    repaint();
}

void CabinetView::setSlotWeight (int slot, float weight)
{
    if (slot < 0 || slot >= static_cast<int> (slotWeights.size())) return;
    slotWeights[static_cast<std::size_t> (slot)] = juce::jlimit (0.0f, 1.0f, weight);
    repaint();
}

void CabinetView::setMicModel (int model)
{
    micModel = juce::jlimit (0, 6, model);
    repaint();
}

void CabinetView::setSelectedSlot (int slot)
{
    selectedSlot = juce::jlimit (-1, 6, slot);
    repaint();
}

void CabinetView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff252b33), 0.0f, 0.0f,
                                              juce::Colour (0xff11151a), 0.0f, bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 14.0f);

    // Perspective studio floor: the converging grid makes front/back distance legible.
    const auto front = cabinetFront();
    const auto floorTop = front.getBottom() + 8.0f;
    const auto floorBottom = bounds.getBottom() - 12.0f;
    g.setColour (juce::Colour (0xff59616b).withAlpha (0.24f));
    for (int i = 0; i <= 10; ++i)
    {
        const auto t = static_cast<float> (i) / 10.0f;
        const auto y = floorTop + (floorBottom - floorTop) * t * t;
        g.drawLine (bounds.getX() + 22.0f, y, bounds.getRight() - 22.0f, y, 1.0f);
    }
    for (int i = 0; i <= 12; ++i)
    {
        const auto x = bounds.getX() + bounds.getWidth() * static_cast<float> (i) / 12.0f;
        const auto centre = bounds.getCentreX();
        g.drawLine (centre + (x - centre) * 0.18f, floorTop, x, floorBottom, 1.0f);
    }

    // Cabinet top and side faces, then the front baffle.
    juce::Path top;
    top.startNewSubPath (front.getX() + 18.0f, front.getY());
    top.lineTo (front.getX() + 48.0f, front.getY() - 22.0f);
    top.lineTo (front.getRight() - 48.0f, front.getY() - 22.0f);
    top.lineTo (front.getRight() - 18.0f, front.getY());
    top.closeSubPath();
    g.setColour (juce::Colour (0xff343a42));
    g.fillPath (top);
    g.setColour (edge);
    g.strokePath (top, juce::PathStrokeType (1.5f));

    juce::Path side;
    side.startNewSubPath (front.getRight(), front.getY() + 10.0f);
    side.lineTo (front.getRight() + 22.0f, front.getY() + 28.0f);
    side.lineTo (front.getRight() + 22.0f, front.getBottom() - 8.0f);
    side.lineTo (front.getRight(), front.getBottom());
    side.closeSubPath();
    g.setColour (juce::Colour (0xff171b20));
    g.fillPath (side);

    g.setColour (juce::Colour (0xff272d34));
    g.fillRoundedRectangle (front, 10.0f);
    g.setColour (juce::Colour (0xff6d7681));
    g.drawRoundedRectangle (front, 10.0f, 2.0f);

    // Grille cloth.
    auto grille = front.reduced (12.0f);
    g.setColour (juce::Colour (0xff15191e));
    g.fillRoundedRectangle (grille, 6.0f);
    g.setColour (juce::Colour (0xff353c45));
    for (float x = grille.getX() + 4.0f; x < grille.getRight(); x += 6.0f)
        g.drawLine (x, grille.getY() + 3.0f, x, grille.getBottom() - 3.0f, 0.35f);
    for (float y = grille.getY() + 4.0f; y < grille.getBottom(); y += 6.0f)
        g.drawLine (grille.getX() + 3.0f, y, grille.getRight() - 3.0f, y, 0.35f);

    // Two large speaker cones, viewed slightly from above.
    const auto speakerY = front.getY() + front.getHeight() * 0.49f;
    const auto speakerRadius = juce::jmin (front.getHeight() * 0.36f, front.getWidth() * 0.205f);
    for (int i = 0; i < 2; ++i)
    {
        const auto cx = front.getX() + front.getWidth() * (i == 0 ? 0.29f : 0.71f);
        const auto speaker = juce::Rectangle<float> (cx - speakerRadius, speakerY - speakerRadius,
                                                      speakerRadius * 2.0f, speakerRadius * 2.0f);
        g.setColour (juce::Colour (0xff090c10));
        g.fillEllipse (speaker.expanded (5.0f));
        g.setColour (juce::Colour (0xff5d6670));
        g.drawEllipse (speaker.expanded (5.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff434a53), speaker.getCentreX(), speaker.getY(),
                                                  juce::Colour (0xff171b20), speaker.getCentreX(), speaker.getBottom(), false));
        g.fillEllipse (speaker);
        g.setColour (juce::Colour (0xff6d7782));
        g.drawEllipse (speaker, 2.0f);
        g.setColour (juce::Colour (0xff242a31));
        g.fillEllipse (speaker.reduced (speakerRadius * 0.24f));
        g.setColour (juce::Colour (0xff77818c));
        g.drawEllipse (speaker.reduced (speakerRadius * 0.24f), 1.0f);
        g.setColour (juce::Colour (0xff11151a));
        g.fillEllipse (speaker.withSizeKeepingCentre (speakerRadius * 0.38f, speakerRadius * 0.38f));
    }

    // Seven selectable IR positions across the cabinet face.
    const auto lineY = slotPoint (0).y;
    g.setColour (gold.withAlpha (0.48f));
    g.drawLine (slotPoint (0).x, lineY, slotPoint (6).x, lineY, 1.2f);
    for (int i = 0; i < 7; ++i)
    {
        const auto p = slotPoint (i);
        const auto loaded = slotNames[static_cast<std::size_t> (i)] != "Empty";
        const auto selected = selectedSlot == i;
        const auto weight = slotWeights[static_cast<std::size_t> (i)];
        if (weight > 0.015f)
        {
            g.setColour (gold.withAlpha (0.10f + 0.34f * weight));
            g.fillEllipse (p.x - 15.0f, p.y - 15.0f, 30.0f, 30.0f);
        }
        g.setColour (selected ? gold : (loaded ? juce::Colour (0xffe4e8ed) : juce::Colour (0xff78818b)));
        g.fillEllipse (p.x - (selected ? 7.5f : 6.0f), p.y - (selected ? 7.5f : 6.0f),
                       selected ? 15.0f : 12.0f, selected ? 15.0f : 12.0f);
        g.setColour (juce::Colour (0xff171b20));
        g.fillEllipse (p.x - 3.0f, p.y - 3.0f, 6.0f, 6.0f);
        g.setColour (text.withAlpha (0.78f));
        g.setFont (juce::Font (10.0f, juce::Font::bold));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (p.x - 8.0f, p.y + 10.0f, 16.0f, 13.0f), juce::Justification::centred);
    }

    // Selected microphone shadow and stand.
    const auto mic = micPoint();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (mic.x - 27.0f, mic.y + 2.0f, 54.0f, 12.0f);
    g.setColour (juce::Colour (0xff8d969f));
    g.drawLine (mic.x, mic.y - 3.0f, mic.x, mic.y + 45.0f, 3.0f);
    g.drawLine (mic.x, mic.y + 45.0f, mic.x - 28.0f, mic.y + 59.0f, 3.0f);
    g.drawLine (mic.x, mic.y + 45.0f, mic.x + 28.0f, mic.y + 59.0f, 3.0f);
    g.drawLine (mic.x, mic.y + 45.0f, mic.x, mic.y + 64.0f, 3.0f);
    g.setColour (juce::Colour (0xffc0c7cf));
    g.fillEllipse (mic.x - 5.0f, mic.y + 41.0f, 10.0f, 10.0f);
    drawMicrophone (g, mic);

    g.setColour (text.withAlpha (0.78f));
    g.setFont (juce::Font (11.0f));
    g.drawText ("CABINET  •  TOP / FRONT ISOMETRIC VIEW", getLocalBounds().removeFromTop (22), juce::Justification::centred);
}

void CabinetView::drawMicrophone (juce::Graphics& g, juce::Point<float> anchor) const
{
    const auto bodyW = micModel == 2 ? 25.0f : (micModel == 5 ? 32.0f : 20.0f);
    const auto bodyH = micModel == 3 ? 52.0f : (micModel == 6 ? 40.0f : 43.0f);
    const auto x = anchor.x - bodyW * 0.5f;
    const auto y = anchor.y - bodyH - 8.0f;
    g.setColour (juce::Colour (0xff9ca6b0));
    g.fillRoundedRectangle (x, y, bodyW, bodyH, micModel == 2 ? bodyW * 0.48f : 5.0f);
    g.setColour (juce::Colour (0xffd7dce2));
    g.drawRoundedRectangle (x, y, bodyW, bodyH, micModel == 2 ? bodyW * 0.48f : 5.0f, 1.2f);

    const auto grilleH = micModel == 5 ? 16.0f : (micModel == 6 ? 22.0f : 15.0f);
    g.setColour (juce::Colour (0xff252b32));
    g.fillRoundedRectangle (x + 2.0f, y + 2.0f, bodyW - 4.0f, grilleH, 4.0f);
    g.setColour (juce::Colour (0xffb8c0c9));
    for (int line = 0; line < 5; ++line)
    {
        const auto yy = y + 4.0f + static_cast<float> (line) * (grilleH - 7.0f) / 4.0f;
        g.drawLine (x + 4.0f, yy, x + bodyW - 4.0f, yy, 0.7f);
    }

    if (micModel == 5) // ribbon mic: broad rectangular body and side frame
    {
        g.setColour (gold.withAlpha (0.7f));
        g.drawRoundedRectangle (x - 4.0f, y - 4.0f, bodyW + 8.0f, bodyH + 8.0f, 4.0f, 1.2f);
    }
    if (micModel == 3 || micModel == 4) // condenser shock mount
    {
        g.setColour (juce::Colour (0xffc3cbd4));
        g.drawEllipse (x - 7.0f, y + bodyH * 0.54f, bodyW + 14.0f, bodyH * 0.48f, 1.3f);
        g.drawLine (anchor.x - 10.0f, y + bodyH * 0.63f, anchor.x + 10.0f, y + bodyH * 0.87f, 1.0f);
        g.drawLine (anchor.x + 10.0f, y + bodyH * 0.63f, anchor.x - 10.0f, y + bodyH * 0.87f, 1.0f);
    }
    if (micModel == 0)
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (18.0f, juce::Font::bold));
        g.drawText ("?", x, y + 8.0f, bodyW, bodyH - 8.0f, juce::Justification::centred);
    }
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
    const auto front = cabinetFront();
    const auto x = juce::jlimit (0.0f, 100.0f, (point.x - front.getX()) / front.getWidth() * 100.0f);
    const auto depth = juce::jlimit (0.0f, 100.0f, (point.y - front.getBottom() - 25.0f) / 0.78f);
    setParameter ("micAX", x);
    setParameter ("micADepthCm", depth);
    repaint();
}

void CabinetView::mouseDown (const juce::MouseEvent& event)
{
    const auto p = event.position;
    const auto mic = micPoint();
    if (p.getDistanceFrom (mic) < 42.0f || (p.x > mic.x - 28.0f && p.x < mic.x + 28.0f
        && p.y > mic.y - 65.0f && p.y < mic.y + 70.0f))
    {
        draggingMic = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    for (int i = 0; i < 7; ++i)
    {
        if (p.getDistanceFrom (slotPoint (i)) < 18.0f)
        {
            selectedSlot = i;
            repaint();
            if (onSlotClicked) onSlotClicked (i);
            return;
        }
    }
}

void CabinetView::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingMic)
        updateMicFromPoint (event.position);
}

void CabinetView::mouseUp (const juce::MouseEvent&)
{
    draggingMic = false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
}
} // namespace cabmicir
