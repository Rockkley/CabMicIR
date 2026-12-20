#pragma once
#include <array>
#include <cstddef>
namespace cabmicir
{
/** Geometry-to-DSP mapping for the eight-point radial IR mixer. Coordinates
    are normalised to a unit circle; IRs live on its perimeter. */
class RadialMixer
{
public:
    static constexpr std::size_t maximumIRs = 8;
    struct Point { double x = 0.0, y = 0.0; };
    struct IRControl { double angleDegrees = 0.0; bool loaded = false; bool muted = false; };
    struct Result { double distance = 0.0; float gain = 0.0f; double delayMs = 0.0; bool audible = false; };
    struct Settings { bool distanceControlsGain = true; bool distanceControlsDelay = true; double maximumDelayMs = 12.0; double minimumGainAtCentre = 0.20; };
    static Point perimeterPoint (double angleDegrees) noexcept;
    static Point constrainMicrophone (Point point) noexcept;
    static double distanceToIR (Point microphone, double angleDegrees) noexcept;
    static std::array<Result, maximumIRs> calculate (Point microphone, const std::array<IRControl, maximumIRs>& impulses, const Settings& settings, int soloIndex = -1) noexcept;
    static void distributeEvenly (std::array<IRControl, maximumIRs>& impulses) noexcept;
};
}
