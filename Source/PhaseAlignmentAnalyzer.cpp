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
constexpr double micRadius = 1.0;
constexpr double irRadius = 0.91;
constexpr double maxDistance = micRadius + irRadius;
constexpr double pi = 3.14159265358979323846;
using Spectrum = std::array<std::complex<double>, fftSize / 2 + 1>;

Spectrum makeSpectrum(const PhaseAlignmentAnalyzer::IR& ir) noexcept
{
    Spectrum spectrum {};
    if (ir.samples == nullptr || ir.sampleCount < 2 || !std::isfinite(ir.sampleRate) || ir.sampleRate <= 0.0)
        return spectrum;
    const auto duration = static_cast<double> (fftSize) / analysisRate;
    for (int k = 0; k <= fftSize / 2; ++k)
    {
        std::complex<double> sum {};
        for (int n = 0; n < fftSize; ++n)
        {
            const auto sourcePosition = (duration * static_cast<double>(n) / fftSize) * ir.sampleRate;
            const auto index = static_cast<std::size_t> (sourcePosition);
            double sample = 0.0;
            if (index + 1 < ir.sampleCount)
            {
                const auto fraction = sourcePosition - static_cast<double> (index);
                sample = static_cast<double> (ir.samples[index]) * (1.0 - fraction)
                       + static_cast<double> (ir.samples[index + 1]) * fraction;
            }
            const auto window = 0.5 - 0.5 * std::cos (2.0 * pi * n / (fftSize - 1));
            const auto phase = -2.0 * pi * static_cast<double> (k * n) / fftSize;
            sum += sample * window * std::complex<double> (std::cos (phase), std::sin (phase));
        }
        spectrum[static_cast<std::size_t> (k)] = sum;
    }
    return spectrum;
}

double measureLoudness(const PhaseAlignmentAnalyzer::IR& ir) noexcept
{
    if (ir.samples == nullptr || ir.sampleCount == 0 || ! std::isfinite (ir.sampleRate) || ir.sampleRate <= 0.0) return 0.0;
    const auto count = std::min (ir.sampleCount, static_cast<std::size_t> (ir.sampleRate * 0.1));
    if (count == 0) return 0.0;
    double energy = 0.0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto sample = static_cast<double> (ir.samples[i]);
        energy += sample * sample;
    }
    const auto rms = std::sqrt (energy / static_cast<double> (count));
    const auto gain = std::pow (10.0, std::clamp (ir.gainDb, -60.0, 24.0) / 20.0);
    return rms * gain;
}

double distanceToIR(double x, double y, double degrees) noexcept
{
    const auto angle = degrees * pi / 180.0;
    const auto ix = irRadius * std::cos (angle), iy = irRadius * std::sin (angle);
    return std::clamp (std::hypot (x - ix, y - iy) / maxDistance, 0.0, 1.0);
}
}

std::array<PhaseAlignmentAnalyzer::Point, PhaseAlignmentAnalyzer::maximumPoints>
PhaseAlignmentAnalyzer::findBestPoints(const std::array<IR, maximumIRs>& impulses,
                                       std::size_t impulseCount,
                                       double maximumPhaseDeviationDegrees,
                                       std::size_t& resultCount) noexcept
{
    std::array<Point, maximumPoints> result {};
    resultCount = 0;
    impulseCount = std::min (impulseCount, maximumIRs);
    if (impulseCount < 3) return result;

    std::array<Spectrum, maximumIRs> spectra {};
    std::array<double, maximumIRs> loudness {};
    double totalLoudness = 0.0;
    for (std::size_t i = 0; i < impulseCount; ++i)
    {
        if (impulses[i].samples == nullptr || impulses[i].sampleCount < 2) return result;
        spectra[i] = makeSpectrum (impulses[i]);
        loudness[i] = measureLoudness (impulses[i]);
        totalLoudness += loudness[i];
    }
    if (totalLoudness <= 1.0e-15) return result;

    // Normalize each spectrum, then weight it by measured 100 ms RMS and the
    // per-IR volume setting. This makes the loudness contribution explicit.
    std::array<double, maximumIRs> spectralNorm {};
    for (std::size_t i = 0; i < impulseCount; ++i)
    {
        double energy = 0.0;
        for (int bin = 2; bin < binsToUse; ++bin)
            energy += std::norm (spectra[i][static_cast<std::size_t> (bin)]);
        spectralNorm[i] = std::sqrt (energy);
        if (spectralNorm[i] <= 1.0e-15) spectralNorm[i] = 1.0;
    }
    std::array<double, maximumIRs> loudnessWeights {};
    for (std::size_t i = 0; i < impulseCount; ++i)
        loudnessWeights[i] = loudness[i] / totalLoudness;

    struct Candidate { Point point; };
    std::vector<Candidate> candidates;
    candidates.reserve (800);
    constexpr int grid = 31;
    for (int yi = 0; yi < grid; ++yi)
        for (int xi = 0; xi < grid; ++xi)
        {
            const auto x = -micRadius + 2.0 * micRadius * xi / (grid - 1);
            const auto y = -micRadius + 2.0 * micRadius * yi / (grid - 1);
            if (x * x + y * y > micRadius * micRadius) continue;

            std::array<double, maximumIRs> delays {};
            for (std::size_t i = 0; i < impulseCount; ++i)
                delays[i] = distanceToIR (x, y, impulses[i].angleDegrees) * 0.012;

            double weightedCoherence = 0.0, totalBinWeight = 0.0;
            for (int bin = 2; bin < binsToUse; ++bin)
            {
                const auto frequency = static_cast<double> (bin) * analysisRate / fftSize;
                std::complex<double> sum {};
                double magnitudeSum = 0.0;
                for (std::size_t i = 0; i < impulseCount; ++i)
                {
                    auto value = spectra[i][static_cast<std::size_t> (bin)]
                               / spectralNorm[i] * loudnessWeights[i];
                    const auto magnitude = std::abs (value);
                    if (magnitude <= 1.0e-15) continue;
                    const auto phase = -2.0 * pi * frequency * delays[i]
                                     + (impulses[i].phaseInverted ? pi : 0.0);
                    value *= std::complex<double> (std::cos (phase), std::sin (phase));
                    sum += value;
                    magnitudeSum += magnitude;
                }
                if (magnitudeSum <= 1.0e-15) continue;
                const auto coherence = std::clamp (std::abs (sum) / magnitudeSum, 0.0, 1.0);
                weightedCoherence += coherence * magnitudeSum;
                totalBinWeight += magnitudeSum;
            }
            if (totalBinWeight <= 1.0e-15) continue;
            const auto coherence = weightedCoherence / totalBinWeight;
            const auto deviation = std::acos (std::clamp (coherence, 0.0, 1.0)) * 180.0 / pi;
            if (deviation <= maximumPhaseDeviationDegrees)
                candidates.push_back ({ { x, y, coherence, deviation } });
        }

    std::sort (candidates.begin(), candidates.end(), [] (const Candidate& a, const Candidate& b)
    {
        return a.point.phaseDeviationDegrees < b.point.phaseDeviationDegrees;
    });
    constexpr double minimumSpacing = 0.095;
    for (const auto& candidate : candidates)
    {
        bool separated = true;
        for (std::size_t i = 0; i < resultCount; ++i)
            if (std::hypot (candidate.point.x - result[i].x, candidate.point.y - result[i].y) < minimumSpacing)
            { separated = false; break; }
        if (! separated) continue;
        result[resultCount++] = candidate.point;
        if (resultCount == maximumPoints) break;
    }
    return result;
}
}
