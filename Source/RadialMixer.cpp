#include "RadialMixer.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace cabmicir
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr double microphoneRadius = 0.78;
constexpr double impulseRadius = 0.91;
constexpr double maximumRadialDistance = microphoneRadius + impulseRadius;

double finiteOr (double value, double fallback) noexcept
{
    return std::isfinite (value) ? value : fallback;
}
}

RadialMixer::Point RadialMixer::perimeterPoint (double degrees) noexcept
{
    const auto angle = finiteOr (degrees, 0.0) * pi / 180.0;
    return { impulseRadius * std::cos (angle), impulseRadius * std::sin (angle) };
}

RadialMixer::Point RadialMixer::constrainMicrophone (Point point) noexcept
{
    point.x = finiteOr (point.x, 0.0);
    point.y = finiteOr (point.y, 0.0);
    const auto radius = std::hypot (point.x, point.y);
    if (radius > microphoneRadius)
    {
        point.x *= microphoneRadius / radius;
        point.y *= microphoneRadius / radius;
    }
    return point;
}

double RadialMixer::distanceToIR (Point microphone, double degrees) noexcept
{
    microphone = constrainMicrophone (microphone);
    const auto impulse = perimeterPoint (degrees);
    const auto distance = std::hypot (microphone.x - impulse.x, microphone.y - impulse.y);
    return std::clamp (distance / maximumRadialDistance, 0.0, 1.0);
}

std::array<RadialMixer::Result, RadialMixer::maximumIRs> RadialMixer::calculate (
    Point microphone, const std::array<IRControl, maximumIRs>& impulses,
    const Settings& settings) noexcept
{
    std::array<Result, maximumIRs> results {};
    microphone = constrainMicrophone (microphone);

    bool hasSolo = false;
    for (const auto& impulse : impulses)
        hasSolo = hasSolo || (impulse.loaded && impulse.solo && ! impulse.muted);

    const auto maximumDelay = std::max (0.0, finiteOr (settings.maximumDelayMs, 12.0));
    const auto centreGain = std::clamp (finiteOr (settings.minimumGainAtCentre, 0.20), 0.0, 1.0);

    for (std::size_t i = 0; i < maximumIRs; ++i)
    {
        auto& result = results[i];
        const auto& impulse = impulses[i];
        result.distance = distanceToIR (microphone, impulse.angleDegrees);
        const auto proximity = 1.0 - result.distance;
        const auto smoothProximity = proximity * proximity * (3.0 - 2.0 * proximity);
        const auto mappedGain = centreGain + (1.0 - centreGain) * smoothProximity;

        result.gain = static_cast<float> (settings.distanceControlsGain ? mappedGain : 1.0);
        result.delayMs = settings.distanceControlsDelay ? result.distance * maximumDelay : 0.0;
        result.audible = impulse.loaded && ! impulse.muted && (! hasSolo || impulse.solo);
    }
    return results;
}

std::array<float, RadialMixer::maximumIRs> RadialMixer::equalAudibleWeights (
    const std::array<IRControl, maximumIRs>& impulses,
    const std::array<Result, maximumIRs>& results) noexcept
{
    std::array<float, maximumIRs> weights {};
    std::size_t count = 0;
    for (std::size_t i = 0; i < maximumIRs; ++i)
        if (impulses[i].loaded && results[i].audible) ++count;
    if (count == 0) return weights;
    const auto share = 1.0f / static_cast<float> (count);
    for (std::size_t i = 0; i < maximumIRs; ++i)
        if (impulses[i].loaded && results[i].audible) weights[i] = share;
    return weights;
}

std::array<float, RadialMixer::maximumIRs> RadialMixer::influenceWeights (
    const std::array<IRControl, maximumIRs>& impulses,
    const std::array<Result, maximumIRs>& results) noexcept
{
    std::array<float, maximumIRs> weights {};
    std::array<double, maximumIRs> scores {};
    double totalScore = 0.0;
    for (std::size_t i = 0; i < maximumIRs; ++i)
    {
        if (! impulses[i].loaded || ! results[i].audible) continue;
        const auto gain = std::max (0.0, finiteOr (results[i].gain, 1.0));
        const auto delay = std::max (0.0, finiteOr (results[i].delayMs, 0.0));
        scores[i] = gain / (1.0 + delay);
        totalScore += scores[i];
    }
    if (! std::isfinite (totalScore) || totalScore <= 0.0) return weights;
    for (std::size_t i = 0; i < maximumIRs; ++i)
        weights[i] = static_cast<float> (scores[i] / totalScore);
    return weights;
}

void RadialMixer::distributeEvenly (std::array<IRControl, maximumIRs>& impulses) noexcept
{
    std::size_t count = 0;
    for (const auto& impulse : impulses)
        if (impulse.loaded) ++count;
    if (count == 0) return;

    std::size_t position = 0;
    for (auto& impulse : impulses)
        if (impulse.loaded)
            impulse.angleDegrees = -90.0 + 360.0 * static_cast<double> (position++)
                / static_cast<double> (count);
}

void RadialMixer::distributeRandomly (std::array<IRControl, maximumIRs>& impulses,
                                      std::uint32_t seed) noexcept
{
    std::array<std::size_t, maximumIRs> loadedIndices {};
    std::size_t count = 0;
    for (std::size_t i = 0; i < maximumIRs; ++i)
        if (impulses[i].loaded) loadedIndices[count++] = i;
    if (count < 2) return;

    std::mt19937 generator (seed);
    std::shuffle (loadedIndices.begin(), loadedIndices.begin() + static_cast<std::ptrdiff_t> (count), generator);
    std::uniform_real_distribution<double> jitter (-0.38, 0.38);
    const auto step = 360.0 / static_cast<double> (count);

    for (std::size_t position = 0; position < count; ++position)
    {
        auto angle = -90.0 + (static_cast<double> (position) + 0.5 + jitter (generator)) * step;
        angle = std::fmod (angle + 360.0, 360.0);
        impulses[loadedIndices[position]].angleDegrees = angle;
    }
}
} // namespace cabmicir
