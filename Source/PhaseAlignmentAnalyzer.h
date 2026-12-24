#pragma once
#include <array>
#include <cstddef>

namespace cabmicir
{
class PhaseAlignmentAnalyzer
{
public:
    struct IR
    {
        const float* samples = nullptr;
        std::size_t sampleCount = 0;
        double sampleRate = 44100.0;
        double angleDegrees = 0.0;
        bool phaseInverted = false;
    };
    struct Point { double x = 0.0, y = 0.0, score = 0.0; };
    static constexpr std::size_t maximumPoints = 10;
    static std::array<Point, maximumPoints> findBestPoints(
        const std::array<IR, 3>& impulses, std::size_t& resultCount) noexcept;
};
}
