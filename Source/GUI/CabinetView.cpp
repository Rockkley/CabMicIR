#include "CabinetView.h"
#include "BinaryData.h"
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
    cabinetImage = juce::ImageFileFormat::loadFrom (BinaryData::amp_dual_speaker_png,
                                                     BinaryData::amp_dual_speaker_pngSize);
    micImages[0] = juce::ImageFileFormat::loadFrom (BinaryData::mic_unknown_png, BinaryData::mic_unknown_pngSize);
    micImages[1] = juce::ImageFileFormat::loadFrom (BinaryData::mic_condenser_stand_png, BinaryData::mic_condenser_stand_pngSize);
    micImages[2] = juce::ImageFileFormat::loadFrom (BinaryData::mic_dynamic_ball_png, BinaryData::mic_dynamic_ball_pngSize);
    micImages[3] = juce::ImageFileFormat::loadFrom (BinaryData::mic_large_condenser_png, BinaryData::mic_large_condenser_pngSize);
    micImages[4] = juce::ImageFileFormat::loadFrom (BinaryData::mic_condenser_stand_png, BinaryData::mic_condenser_stand_pngSize);
    micImages[5] = juce::Image(); // Ribbon archetype is drawn as a broad, unbranded silhouette.
    micImages[6] = juce::ImageFileFormat::loadFrom (BinaryData::mic_broadcast_png, BinaryData::mic_broadcast_pngSize);
    setMouseCursor (juce::MouseCursor::NormalCursor);
    setWantsKeyboardFocus (false);
}

juce::Rectangle<float> CabinetView::cabinetFront() const
{
    const auto w = static_cast<float> (getWidth());
    const auto h = static_cast<float> (getHeight());
    return { w * 0.20f, h * 0.08f, w * 0.60f, h * 0.62f };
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
    const auto py = front.getBottom() + 16.0f + depth * 0.85f;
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

    // Generated dual-speaker cabinet artwork is embedded in the plugin binary.
    if (cabinetImage.isValid())
        g.drawImage (cabinetImage, front.getX(), front.getY(), front.getWidth(), front.getHeight(),
                     0, 0, cabinetImage.getWidth(), cabinetImage.getHeight());
    else
    {
        g.setColour (panel);
        g.fillRoundedRectangle (front, 10.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (front, 10.0f, 2.0f);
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

    // The selected microphone artwork contains its own stand and weighted base.
    const auto mic = micPoint();
    g.setColour (juce::Colours::black.withAlpha (0.32f));
    g.fillEllipse (mic.x - 30.0f, mic.y + 1.0f, 60.0f, 12.0f);
    drawMicrophone (g, mic);

    // Keep the seven IR targets visible and clickable even when the mic artwork overlaps them.
    for (int i = 0; i < 7; ++i)
    {
        const auto p = slotPoint (i);
        const auto loaded = slotNames[static_cast<std::size_t> (i)] != "Empty";
        const auto selected = selectedSlot == i;
        g.setColour (selected ? gold : (loaded ? juce::Colour (0xffe4e8ed) : juce::Colour (0xff78818b)));
        g.drawEllipse (p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f, 1.5f);
        g.setColour (juce::Colour (0xff171b20));
        g.fillEllipse (p.x - 2.5f, p.y - 2.5f, 5.0f, 5.0f);
    }

    g.setColour (text.withAlpha (0.78f));
    g.setFont (juce::Font (11.0f));
    g.drawText ("CABINET  •  TOP / FRONT ISOMETRIC VIEW", getLocalBounds().removeFromTop (22), juce::Justification::centred);
}

void CabinetView::drawMicrophone (juce::Graphics& g, juce::Point<float> anchor) const
{
    const auto index = static_cast<std::size_t> (juce::jlimit (0, 6, micModel));
    const auto& image = micImages[index];
    if (image.isValid())
    {
        const auto height = juce::jmin (getHeight() * 0.50f, 224.0f);
        const auto width = height * static_cast<float> (image.getWidth()) / static_cast<float> (image.getHeight());
        g.drawImage (image, anchor.x - width * 0.5f, anchor.y - height, width, height,
                     0, 0, image.getWidth(), image.getHeight());
        return;
    }

    // Vector-only ribbon silhouette still sits on the same movable floor stand.
    g.setColour (juce::Colour (0xffaeb7c0));
    g.drawLine (anchor.x, anchor.y - 4.0f, anchor.x, anchor.y + 42.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 42.0f, anchor.x - 24.0f, anchor.y + 55.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 42.0f, anchor.x + 24.0f, anchor.y + 55.0f, 2.5f);
    g.drawLine (anchor.x, anchor.y + 42.0f, anchor.x, anchor.y + 58.0f, 2.5f);

    const auto bodyW = micModel == 5 ? 38.0f : (micModel == 2 ? 25.0f : (micModel == 4 ? 15.0f : 20.0f));
    const auto bodyH = micModel == 5 ? 66.0f : (micModel == 4 ? 58.0f : 46.0f);
    const auto x = anchor.x - bodyW * 0.5f;
    const auto y = anchor.y - bodyH - 8.0f;
    g.setColour (juce::Colour (0xff9ca6b0));
    g.fillRoundedRectangle (x, y, bodyW, bodyH, micModel == 2 ? bodyW * 0.48f : 5.0f);
    g.setColour (juce::Colour (0xffd7dce2));
    g.drawRoundedRectangle (x, y, bodyW, bodyH, micModel == 2 ? bodyW * 0.48f : 5.0f, 1.2f);

    const auto grilleHeight = micModel == 5 ? 42.0f : 16.0f;
    g.setColour (juce::Colour (0xff252b32));
    g.fillRoundedRectangle (x + 2.0f, y + 2.0f, bodyW - 4.0f, grilleHeight, 4.0f);
    g.setColour (juce::Colour (0xffc2cbd4));
    for (int line = 0; line < (micModel == 5 ? 8 : 5); ++line)
    {
        const auto count = micModel == 5 ? 8.0f : 5.0f;
        const auto yy = y + 4.0f + static_cast<float> (line) * (grilleHeight - 7.0f) / (count - 1.0f);
        g.drawLine (x + 4.0f, yy, x + bodyW - 4.0f, yy, 0.7f);
    }
    if (micModel == 5)
    {
        g.setColour (gold.withAlpha (0.8f));
        g.drawRoundedRectangle (x - 6.0f, y - 6.0f, bodyW + 12.0f, bodyH + 12.0f, 4.0f, 1.5f);
    }
    if (micModel == 4)
    {
        g.setColour (juce::Colour (0xffc3cbd4));
        g.drawEllipse (x - 6.0f, y + bodyH * 0.55f, bodyW + 12.0f, bodyH * 0.48f, 1.2f);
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
    const auto depth = juce::jlimit (0.0f, 100.0f, (point.y - front.getBottom() - 16.0f) / 0.85f);
    setParameter ("micAX", x);
    setParameter ("micADepthCm", depth);
    repaint();
}

void CabinetView::mouseDown (const juce::MouseEvent& event)
{
    const auto p = event.position;
    const auto mic = micPoint();

    // Give the IR markers priority so a point remains selectable even beneath the mic.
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

    const auto micBounds = juce::Rectangle<float> (mic.x - 58.0f, mic.y - 230.0f, 116.0f, 245.0f);
    if (micBounds.contains (p))
    {
        draggingMic = true;
        dragOffset = mic - p;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

}

void CabinetView::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingMic)
        updateMicFromPoint (event.position + dragOffset);
}

void CabinetView::mouseUp (const juce::MouseEvent&)
{
    draggingMic = false;
    dragOffset = {};
    setMouseCursor (juce::MouseCursor::NormalCursor);
}
} // namespace cabmicir
