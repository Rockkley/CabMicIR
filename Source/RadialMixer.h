#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cabmicir
{
/** Maps the radial editor geometry to independent per-IR gain and delay. */
class RadialMixer
{
public:
    static constexpr std::size_t maximumIRs = 8;

    struct Point { double x = 0.0, y = 0.0; };
    struct IRControl
    {
        double angleDegrees = 0.0;
        bool loaded = false;
        bool muted = false;
        bool solo = false;
    };
    struct Result
    {
        double distance = 0.0;
        float gain = 1.0f;
        double delayMs = 0.0;
        bool audible = false;
    };
    struct Settings
    {
        bool distanceControlsGain = true;
        bool distanceControlsDelay = true;
        double maximumDelayMs = 12.0;
        double minimumGainAtCentre = 0.20;
    };

    static Point perimeterPoint (double angleDegrees) noexcept;
    static Point constrainMicrophone (Point point) noexcept;
    static double distanceToIR (Point microphone, double angleDegrees) noexcept;
    static std::array<Result, maximumIRs> calculate (
        Point microphone, const std::array<IRControl, maximumIRs>& impulses,
        const Settings& settings) noexcept;
    /** Equal DSP slot weights; per-IR gain and delay are applied independently in the signal path. */
    static std::array<float, maximumIRs> equalAudibleWeights (
        const std::array<IRControl, maximumIRs>& impulses,
        const std::array<Result, maximumIRs>& results) noexcept;
    /** Display-only normalized influence estimate from linear gain and inverse delay. */
    static std::array<float, maximumIRs> influenceWeights (
        const std::array<IRControl, maximumIRs>& impulses,
        const std::array<Result, maximumIRs>& results) noexcept;
    static void distributeEvenly (std::array<IRControl, maximumIRs>& impulses) noexcept;
    static void distributeRandomly (std::array<IRControl, maximumIRs>& impulses,
                                    std::uint32_t seed) noexcept;
};
} // namespace cabmicir
