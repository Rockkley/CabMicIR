#include "RadialMixer.h"
#include <algorithm>
#include <cmath>
namespace cabmicir
{
namespace { constexpr double pi = 3.14159265358979323846;
double finiteOr (double v, double fallback) noexcept { return std::isfinite (v) ? v : fallback; } }
RadialMixer::Point RadialMixer::perimeterPoint (double degrees) noexcept
{
    const auto a = finiteOr (degrees, 0.0) * pi / 180.0;
    return { std::cos (a), std::sin (a) };
}
RadialMixer::Point RadialMixer::constrainMicrophone (Point p) noexcept
{
    p.x = finiteOr (p.x, 0.0); p.y = finiteOr (p.y, 0.0);
    const auto r = std::hypot (p.x, p.y);
    if (r > 1.0) { p.x /= r; p.y /= r; }
    return p;
}
double RadialMixer::distanceToIR (Point p, double degrees) noexcept
{
    p = constrainMicrophone (p); const auto ir = perimeterPoint (degrees);
    return std::clamp (std::hypot (p.x - ir.x, p.y - ir.y) * 0.5, 0.0, 1.0);
}
std::array<RadialMixer::Result, RadialMixer::maximumIRs> RadialMixer::calculate (
    Point mic, const std::array<IRControl, maximumIRs>& impulses, const Settings& settings, int soloIndex) noexcept
{
    std::array<Result, maximumIRs> out {};
    mic = constrainMicrophone (mic);
    const auto maxDelay = std::max (0.0, finiteOr (settings.maximumDelayMs, 12.0));
    const auto centreGain = std::clamp (finiteOr (settings.minimumGainAtCentre, 0.20), 0.0, 1.0);
    for (std::size_t i = 0; i < maximumIRs; ++i)
    {
        auto& r = out[i]; const auto& ir = impulses[i];
        r.distance = distanceToIR (mic, ir.angleDegrees);
        r.audible = ir.loaded && ! ir.muted && (soloIndex < 0 || soloIndex == static_cast<int> (i));
        if (! r.audible) continue;
        const auto proximity = 1.0 - r.distance;
        const auto smooth = proximity * proximity * (3.0 - 2.0 * proximity);
        const auto mappedGain = centreGain + (1.0 - centreGain) * smooth;
        r.gain = static_cast<float> (settings.distanceControlsGain ? mappedGain : 1.0);
        r.delayMs = settings.distanceControlsDelay ? r.distance * maxDelay : 0.0;
    }
    return out;
}
void RadialMixer::distributeEvenly (std::array<IRControl, maximumIRs>& impulses) noexcept
{
    std::size_t count = 0; for (const auto& ir : impulses) if (ir.loaded) ++count;
    if (count == 0) return;
    std::size_t position = 0;
    for (auto& ir : impulses) if (ir.loaded)
        ir.angleDegrees = -90.0 + 360.0 * static_cast<double> (position++) / static_cast<double> (count);
}
}
