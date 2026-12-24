#include "PhaseAlignmentAnalyzer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace cabmicir
{
namespace
{
constexpr int fftSize = 256;
constexpr int binsToUse = 112;
constexpr double analysisRate = 24000.0;
constexpr double micRadius = 0.78;
constexpr double irRadius = 0.91;
constexpr double maxDistance = micRadius + irRadius;
constexpr double pi = 3.14159265358979323846;
using Spectrum = std::array<std::complex<double>, fftSize / 2 + 1>;

Spectrum makeSpectrum(const PhaseAlignmentAnalyzer::IR& ir) noexcept
{
    Spectrum spectrum {};
    if (ir.samples == nullptr || ir.sampleCount < 2 || !std::isfinite(ir.sampleRate) || ir.sampleRate <= 0.0)
        return spectrum;
    const auto duration = std::min(0.020, static_cast<double>(ir.sampleCount) / ir.sampleRate);
    for (int k = 0; k <= fftSize / 2; ++k)
    {
        std::complex<double> sum {};
        for (int n = 0; n < fftSize; ++n)
        {
            const auto time = duration * static_cast<double>(n) / static_cast<double>(fftSize);
            const auto sourcePosition = time * ir.sampleRate;
            const auto index = static_cast<std::size_t>(sourcePosition);
            double sample = 0.0;
            if (index + 1 < ir.sampleCount)
            {
                const auto fraction = sourcePosition - static_cast<double>(index);
                sample = static_cast<double>(ir.samples[index]) * (1.0 - fraction)
                       + static_cast<double>(ir.samples[index + 1]) * fraction;
            }
            const auto window = 0.5 - 0.5 * std::cos(2.0 * pi * n / (fftSize - 1));
            const auto phase = -2.0 * pi * static_cast<double>(k * n) / fftSize;
            sum += sample * window * std::complex<double>(std::cos(phase), std::sin(phase));
        }
        spectrum[static_cast<std::size_t>(k)] = sum;
    }
    return spectrum;
}

double distanceToIR(double x, double y, double degrees) noexcept
{
    const auto angle = degrees * pi / 180.0;
    const auto ix = irRadius * std::cos(angle), iy = irRadius * std::sin(angle);
    return std::clamp(std::hypot(x - ix, y - iy) / maxDistance, 0.0, 1.0);
}
}

std::array<PhaseAlignmentAnalyzer::Point, PhaseAlignmentAnalyzer::maximumPoints>
PhaseAlignmentAnalyzer::findBestPoints(const std::array<IR, 3>& impulses, std::size_t& resultCount) noexcept
{
    std::array<Point, maximumPoints> result {};
    resultCount = 0;
    for (const auto& ir : impulses)
        if (ir.samples == nullptr || ir.sampleCount < 2) return result;

    const std::array<Spectrum, 3> spectra {
        makeSpectrum(impulses[0]), makeSpectrum(impulses[1]), makeSpectrum(impulses[2])
    };
    struct Candidate { Point point; };
    std::vector<Candidate> candidates;
    candidates.reserve(600);

    // Evaluate a uniform grid inside the microphone's permitted circular area.
    constexpr int grid = 25;
    for (int yi = 0; yi < grid; ++yi)
        for (int xi = 0; xi < grid; ++xi)
        {
            const auto x = -micRadius + 2.0 * micRadius * xi / (grid - 1);
            const auto y = -micRadius + 2.0 * micRadius * yi / (grid - 1);
            if (x * x + y * y > micRadius * micRadius) continue;

            std::array<double, 3> delays {};
            for (std::size_t i = 0; i < 3; ++i)
                delays[i] = distanceToIR(x, y, impulses[i].angleDegrees) * 0.012;

            double weightedCoherence = 0.0, totalWeight = 0.0;
            for (int bin = 2; bin < binsToUse; ++bin)
            {
                const auto frequency = static_cast<double>(bin) * analysisRate / fftSize;
                std::complex<double> sum {};
                double magnitudeSum = 0.0;
                for (std::size_t i = 0; i < 3; ++i)
                {
                    auto value = spectra[i][static_cast<std::size_t>(bin)];
                    const auto magnitude = std::abs(value);
                    if (magnitude <= 1.0e-12) continue;
                    const auto phase = -2.0 * pi * frequency * delays[i]
                                     + (impulses[i].phaseInverted ? pi : 0.0);
                    value *= std::complex<double>(std::cos(phase), std::sin(phase));
                    sum += value;
                    magnitudeSum += magnitude;
                }
                if (magnitudeSum <= 1.0e-12) continue;
                const auto coherence = std::abs(sum) / magnitudeSum;
                const auto weight = magnitudeSum;
                weightedCoherence += coherence * weight;
                totalWeight += weight;
            }
            if (totalWeight > 1.0e-12)
                candidates.push_back({ { x, y, weightedCoherence / totalWeight } });
        }

    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
    {
        return a.point.score > b.point.score;
    });
    // Suppress neighbouring grid cells so the markers represent distinct useful regions.
    constexpr double minimumSpacing = 0.105;
    for (const auto& candidate : candidates)
    {
        bool separated = true;
        for (std::size_t i = 0; i < resultCount; ++i)
            if (std::hypot(candidate.point.x - result[i].x, candidate.point.y - result[i].y) < minimumSpacing)
            { separated = false; break; }
        if (! separated) continue;
        result[resultCount++] = candidate.point;
        if (resultCount == maximumPoints) break;
    }
    return result;
}
}
