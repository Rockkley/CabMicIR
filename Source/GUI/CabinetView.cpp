#include "CabinetView.h"
#include <algorithm>
#include <cmath>

namespace {
const juce::Colour background { 0xff101923 };
const juce::Colour micAColour { 0xff53d6c5 };
const juce::Colour micBColour { 0xffffb35c };
}

CabinetView::CabinetView() {
    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}

void CabinetView::setPositionCallback(PositionCallback callback) {
    onPositionChanged_ = std::move(callback);
}

void CabinetView::setMicPosition(int micIndex, float x, float depth) {
    if (micIndex < 0 || micIndex > 1)
        return;
    x_[static_cast<std::size_t>(micIndex)] = std::clamp(x, -1.0f, 1.0f);
    depth_[static_cast<std::size_t>(micIndex)] = std::clamp(depth, 0.0f, 1.0f);
    repaint();
}

juce::Point<float> CabinetView::fieldCentre() const {
    return getLocalBounds().toFloat().reduced(30.0f, 52.0f).getCentre();
}

float CabinetView::fieldRadius() const {
    const auto bounds = getLocalBounds().toFloat().reduced(30.0f, 52.0f);
    return juce::jmax(40.0f, juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.43f);
}

juce::Point<float> CabinetView::markerPosition(int micIndex) const {
    const auto centre = fieldCentre();
    const auto radius = fieldRadius();
    return {
        centre.x + x_[static_cast<std::size_t>(micIndex)] * radius * 0.72f,
        centre.y + (depth_[static_cast<std::size_t>(micIndex)] - 0.5f) * radius * 1.18f
    };
}

void CabinetView::paint(juce::Graphics& g) {
    g.fillAll(background);
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff263746));
    g.drawRoundedRectangle(bounds.reduced(1.0f), 18.0f, 1.0f);

    g.setColour(juce::Colour(0xffdce8ef));
    g.setFont(juce::Font(16.0f, juce::Font::bold));
    g.drawText("MIC POSITION FIELD", 18, 12, getWidth() - 36, 24, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff8ba0af));
    g.setFont(juce::Font(10.5f));
    g.drawText("X  LEFT  <-  SPEAKER CONE  ->  RIGHT", 18, 36, getWidth() - 36, 18,
               juce::Justification::centred);

    const auto centre = fieldCentre();
    const float radius = fieldRadius();

    juce::ColourGradient fieldGradient(
        juce::Colour(0xff284050), centre.x, centre.y,
        juce::Colour(0xff111c27), centre.x + radius, centre.y + radius, true);
    g.setGradientFill(fieldGradient);
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colour(0xff526b7d));
    g.drawEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 2.0f);
    g.setColour(juce::Colour(0x665f7c8f));
    g.drawEllipse(centre.x - radius * 0.72f, centre.y - radius * 0.72f, radius * 1.44f, radius * 1.44f, 1.0f);
    g.drawEllipse(centre.x - radius * 0.43f, centre.y - radius * 0.43f, radius * 0.86f, radius * 0.86f, 1.0f);

    g.setColour(juce::Colour(0x667c98a8));
    g.drawLine(centre.x - radius * 0.95f, centre.y, centre.x + radius * 0.95f, centre.y, 1.0f);
    g.drawLine(centre.x, centre.y - radius * 0.95f, centre.x, centre.y + radius * 0.95f, 1.0f);

    const float speakerRadius = radius * 0.37f;
    g.setColour(juce::Colour(0xff0b1118));
    g.fillEllipse(centre.x - speakerRadius, centre.y - speakerRadius, speakerRadius * 2.0f, speakerRadius * 2.0f);

    juce::ColourGradient coneGradient(
        juce::Colour(0xff78909e), centre.x - speakerRadius * 0.25f, centre.y - speakerRadius * 0.35f,
        juce::Colour(0xff263947), centre.x + speakerRadius, centre.y + speakerRadius, true);
    g.setGradientFill(coneGradient);
    g.fillEllipse(centre.x - speakerRadius * 0.87f, centre.y - speakerRadius * 0.87f,
                  speakerRadius * 1.74f, speakerRadius * 1.74f);
    g.setColour(juce::Colour(0xff9db0bc));
    g.drawEllipse(centre.x - speakerRadius * 0.87f, centre.y - speakerRadius * 0.87f,
                  speakerRadius * 1.74f, speakerRadius * 1.74f, 2.0f);

    g.setColour(juce::Colour(0xff1b2b37));
    g.fillEllipse(centre.x - speakerRadius * 0.34f, centre.y - speakerRadius * 0.34f,
                  speakerRadius * 0.68f, speakerRadius * 0.68f);
    g.setColour(juce::Colour(0xffa6b7c0));
    g.drawEllipse(centre.x - speakerRadius * 0.34f, centre.y - speakerRadius * 0.34f,
                  speakerRadius * 0.68f, speakerRadius * 0.68f, 1.5f);

    g.setColour(juce::Colour(0xffa6b7c0));
    g.setFont(juce::Font(10.0f, juce::Font::bold));
    g.drawText("GRILLE", static_cast<int>(centre.x - 30.0f),
               static_cast<int>(centre.y + speakerRadius + 12.0f), 60, 15, juce::Justification::centred);

    g.setColour(juce::Colour(0xff91a6b4));
    g.setFont(juce::Font(10.0f));
    g.drawText("0 cm", 10, static_cast<int>(centre.y - radius - 2.0f), 38, 16, juce::Justification::centredLeft);
    g.drawText("100 cm", 10, static_cast<int>(centre.y + radius - 14.0f), 48, 16, juce::Justification::centredLeft);
    g.drawText("DEPTH", 10, static_cast<int>(centre.y - 9.0f), 45, 18, juce::Justification::centredLeft);

    const auto drawMic = [&g, this](int index, const juce::Colour& colour, const juce::String& name) {
        const auto p = markerPosition(index);
        const float markerRadius = index == draggedMic_ ? 18.0f : 15.0f;

        g.setColour(colour.withAlpha(0.14f));
        g.fillEllipse(p.x - 29.0f, p.y - 29.0f, 58.0f, 58.0f);
        g.setColour(colour.withAlpha(0.35f));
        g.fillEllipse(p.x - 22.0f, p.y - 22.0f, 44.0f, 44.0f);
        g.setColour(colour);
        g.fillEllipse(p.x - markerRadius, p.y - markerRadius, markerRadius * 2.0f, markerRadius * 2.0f);
        g.setColour(juce::Colour(0xff0d1720));
        g.drawEllipse(p.x - markerRadius, p.y - markerRadius, markerRadius * 2.0f, markerRadius * 2.0f, 2.0f);
        g.setFont(juce::Font(12.0f, juce::Font::bold));
        g.drawText(name, static_cast<int>(p.x - 9.0f), static_cast<int>(p.y - 9.0f), 18, 18,
                   juce::Justification::centred);
        g.setColour(colour);
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        g.drawText("X " + juce::String(x_[static_cast<std::size_t>(index)], 2)
                       + " / " + juce::String(depth_[static_cast<std::size_t>(index)] * 100.0f, 0) + " cm",
                   static_cast<int>(p.x - 48.0f), static_cast<int>(p.y + 22.0f), 96, 16,
                   juce::Justification::centred);
    };

    drawMic(0, micAColour, "A");
    drawMic(1, micBColour, "B");

    g.setColour(juce::Colour(0xff8ba0af));
    g.setFont(juce::Font(10.0f));
    g.drawText("DRAG A / B TO MOVE · X = LEFT / RIGHT · DEPTH = DISTANCE",
               12, getHeight() - 23, getWidth() - 24, 16, juce::Justification::centred);
}

void CabinetView::mouseDown(const juce::MouseEvent& event) {
    const auto point = event.position;
    const float distanceA = point.getDistanceFrom(markerPosition(0));
    const float distanceB = point.getDistanceFrom(markerPosition(1));
    draggedMic_ = distanceA <= distanceB ? 0 : 1;
    updateDraggedPosition(point);
}

void CabinetView::mouseDrag(const juce::MouseEvent& event) {
    if (draggedMic_ >= 0)
        updateDraggedPosition(event.position);
}

void CabinetView::mouseUp(const juce::MouseEvent&) {
    draggedMic_ = -1;
    repaint();
}

void CabinetView::updateDraggedPosition(juce::Point<float> point) {
    if (draggedMic_ < 0)
        return;
    const auto centre = fieldCentre();
    const float radius = fieldRadius();
    const float x = std::clamp((point.x - centre.x) / (radius * 0.72f), -1.0f, 1.0f);
    const float depth = std::clamp((point.y - centre.y) / (radius * 1.18f) + 0.5f, 0.0f, 1.0f);

    x_[static_cast<std::size_t>(draggedMic_)] = x;
    depth_[static_cast<std::size_t>(draggedMic_)] = depth;
    if (onPositionChanged_)
        onPositionChanged_(draggedMic_, x, depth);
    repaint();
}
}
