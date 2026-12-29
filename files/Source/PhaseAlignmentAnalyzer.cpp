#include "PhaseAlignmentAnalyzer.h"
#include <algorithm>

namespace cabmicir
{
PhaseAlignmentAnalyzer::Point PhaseAlignmentAnalyzer::evaluate (
    const BlendControls& controls, const SlotSpectra& spectra, double sampleRate, int binStep) noexcept
{
    const auto mix = computeBlend (controls);
    double deviation = 0.0, magnitudes = 0.0, summed = 0.0;
    std::array<std::complex<double>, RadialMixer::maximumIRs> values {};

    for (int bin = 0; bin < responseBins; bin += std::max (1, binStep))
    {
        const auto frequency = responseFrequency (bin);
        // Above a few kHz, millisecond offsets rotate phase too fast to be informative.
        if (frequency < 80.0 || frequency > std::min (5000.0, sampleRate * 0.45)) continue;

        std::complex<double> sum;
        std::size_t used = 0;
        for (std::size_t i = 0; i < mix.size(); ++i)
            if (spectra[i] != nullptr && mix[i].weight > 0.0f)
            {
                values[used] = slotContribution (mix[i], *spectra[i], bin, sampleRate);
                sum += values[used++];
            }

        for (std::size_t i = 0; i < used; ++i)
        {
            const auto magnitude = std::abs (values[i]);
            magnitudes += magnitude;
            deviation += magnitude * std::abs (std::arg (values[i] * std::conj (sum)));
        }
        summed += std::abs (sum);
    }

    Point point { controls.micX, controls.micY, 0.0, 180.0 };
    if (magnitudes > 1.0e-12)
    {
        point.score = std::min (1.0, summed / magnitudes);
        point.phaseDeviationDegrees = deviation / magnitudes * 180.0 / 3.141592653589793;
    }
    return point;
}

std::array<PhaseAlignmentAnalyzer::Point, PhaseAlignmentAnalyzer::maximumPoints>
PhaseAlignmentAnalyzer::findBestPoints (BlendControls controls, const SlotSpectra& spectra,
                                        double sampleRate, double tolerance, std::size_t& resultCount)
{
    std::array<Point, maximumPoints> result {};
    resultCount = 0;

    const auto mix = computeBlend (controls);
    int audible = 0;
    for (std::size_t i = 0; i < mix.size(); ++i)
        if (spectra[i] != nullptr && mix[i].weight > 0.0f) ++audible;
    if (audible < 2) return result;

    std::vector<Point> candidates;
    constexpr int steps = 15;
    for (int ix = -steps; ix <= steps; ++ix)
        for (int iy = -steps; iy <= steps; ++iy)
        {
            controls.micX = static_cast<double> (ix) / steps;
            controls.micY = static_cast<double> (iy) / steps;
            if (controls.micX * controls.micX + controls.micY * controls.micY > 1.0) continue;
            const auto point = evaluate (controls, spectra, sampleRate, 6);
            if (point.phaseDeviationDegrees <= tolerance)
                candidates.push_back (point);
        }

    std::sort (candidates.begin(), candidates.end(), [] (const Point& a, const Point& b)
    {
        return a.phaseDeviationDegrees < b.phaseDeviationDegrees;
    });

    for (const auto& candidate : candidates)
    {
        const auto tooClose = std::any_of (result.begin(), result.begin() + resultCount,
            [&] (const Point& kept) { return std::hypot (kept.x - candidate.x, kept.y - candidate.y) < 0.18; });
        if (tooClose) continue;
        result[resultCount++] = candidate;
        if (resultCount == maximumPoints) break;
    }
    return result;
}
} // namespace cabmicir
