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
        double gainDb = 0.0;
    };
    struct Point
    {
        double x = 0.0, y = 0.0, score = 0.0;
        double phaseDeviationDegrees = 90.0;
    };
    static constexpr std::size_t maximumPoints = 10;
    static constexpr std::size_t maximumIRs = 8;
    static std::array<Point, maximumPoints> findBestPoints(
        const std::array<IR, maximumIRs>& impulses, std::size_t impulseCount,
        double maximumPhaseDeviationDegrees, std::size_t& resultCount) noexcept;
};
}
