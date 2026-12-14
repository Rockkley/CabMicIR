#include "CabinetView.h"
#include <algorithm>

namespace cabmicir
{
namespace
{
const juce::String xId[] { "micAX", "micBX" };
const juce::String yId[] { "micAY", "micBY" };
const juce::Colour micColours[] { juce::Colour (0xff55c7ff), juce::Colour (0xffffa45b) };
}

CabinetView::CabinetView (juce::AudioProcessorValueTreeState& state) : parameters (state)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setWantsKeyboardFocus (false);
}

juce::Rectangle<float> CabinetView::cabinetArea() const
{
    return getLocalBounds().toFloat().reduced (22.0f, 18.0f);
}

juce::Point<float> CabinetView::pointForMic (int index) const
{
    const auto area = cabinetArea();
    const auto x = parameters.getRawParameterValue (xId[index])->load();
    const auto y = parameters.getRawParameterValue (yId[index])->load();
    return { area.getX() + area.getWidth() * x * 0.01f,
             area.getY() + area.getHeight() * y * 0.01f };
}

void CabinetView::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff20242a));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    auto area = cabinetArea();
    g.setColour (juce::Colour (0xff444b55));
    g.drawRoundedRectangle (area, 7.0f, 2.0f);

    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.205f;
    const std::array<juce::Point<float>, 4> speakers {
        area.getCentre() + juce::Point<float> (-radius * 0.82f, -radius * 0.82f),
        area.getCentre() + juce::Point<float> ( radius * 0.82f, -radius * 0.82f),
        area.getCentre() + juce::Point<float> (-radius * 0.82f,  radius * 0.82f),
        area.getCentre() + juce::Point<float> ( radius * 0.82f,  radius * 0.82f)
    };
    for (const auto centre : speakers)
    {
        g.setColour (juce::Colour (0xff303740));
        g.fillEllipse (centre.x - radius * 0.62f, centre.y - radius * 0.62f,
                       radius * 1.24f, radius * 1.24f);
        g.setColour (juce::Colour (0xff68717d));
        g.drawEllipse (centre.x - radius * 0.62f, centre.y - radius * 0.62f,
                       radius * 1.24f, radius * 1.24f, 2.0f);
        g.setColour (juce::Colour (0xff171a1f));
        g.fillEllipse (centre.x - radius * 0.19f, centre.y - radius * 0.19f,
                       radius * 0.38f, radius * 0.38f);
    }

    g.setFont (juce::Font (12.0f, juce::Font::bold));
    g.setColour (juce::Colour (0xffaab2bd));
    g.drawText ("CABINET / TOP VIEW", getLocalBounds().removeFromTop (18), juce::Justification::centred);

    for (int i = 0; i < 2; ++i)
    {
        const auto p = pointForMic (i);
        const auto enabled = parameters.getRawParameterValue (i == 0 ? "micAEnabled" : "micBEnabled")->load() >= 0.5f;
        g.setColour (micColours[i].withAlpha (enabled ? 0.95f : 0.3f));
        g.fillEllipse (p.x - 9.0f, p.y - 9.0f, 18.0f, 18.0f);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.drawEllipse (p.x - 9.0f, p.y - 9.0f, 18.0f, 18.0f, 1.5f);
        g.setFont (juce::Font (11.0f, juce::Font::bold));
        g.drawText (i == 0 ? "A" : "B", juce::Rectangle<float> (p.x - 8.0f, p.y - 7.0f, 16.0f, 14.0f), juce::Justification::centred);
    }
}

void CabinetView::resized() {}

void CabinetView::mouseDown (const juce::MouseEvent& e)
{
    draggingMic = -1;
    const auto p = e.position;
    float best = 22.0f;
    for (int i = 0; i < 2; ++i)
    {
        const auto distance = pointForMic (i).getDistanceFrom (p);
        if (distance < best) { best = distance; draggingMic = i; }
    }
}

void CabinetView::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingMic >= 0)
        updateMicFromPoint (draggingMic, e.position);
}

void CabinetView::mouseUp (const juce::MouseEvent&)
{
    draggingMic = -1;
}

void CabinetView::updateMicFromPoint (int index, juce::Point<float> point)
{
    const auto area = cabinetArea();
    const auto x = juce::jlimit (0.0f, 100.0f, (point.x - area.getX()) / area.getWidth() * 100.0f);
    const auto y = juce::jlimit (0.0f, 100.0f, (point.y - area.getY()) / area.getHeight() * 100.0f);
    const auto set = [this] (const juce::String& id, float value)
    {
        if (auto* parameter = parameters.getParameter (id))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
            parameter->endChangeGesture();
        }
    };
    set (xId[index], x);
    set (yId[index], y);
    repaint();
    if (onPositionChanged) onPositionChanged (index);
}
} // namespace cabmicir
