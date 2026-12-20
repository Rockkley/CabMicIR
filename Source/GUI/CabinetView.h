#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

class CabinetView final : public juce::Component {
public:
    using PositionCallback = std::function<void(int, float, float)>;
    CabinetView();
    void setPositionCallback(PositionCallback callback);
    void setMicPosition(int micIndex, float x, float depth);
    void paint(juce::Graphics& graphics) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
private:
    juce::Point<float> markerPosition(int micIndex) const;
    juce::Point<float> fieldCentre() const;
    float fieldRadius() const;
    void updateDraggedPosition(juce::Point<float> point);
    std::array<float, 2> x_ { -0.35f, 0.35f };
    std::array<float, 2> depth_ { 0.5f, 0.5f };
    PositionCallback onPositionChanged_;
    int draggedMic_ = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabinetView)
};
