#pragma once

#include "Analysis/Response.h"

namespace cabmicir
{
/** Searches microphone positions where the audible IRs sum most coherently. */
class PhaseAlignmentAnalyzer
{
public:
    struct Point
    {
        double x = 0.0, y = 0.0;
        double score = 0.0;                    // |sum| / sum of magnitudes, 0..1
        double phaseDeviationDegrees = 180.0;  // magnitude-weighted |phase - phase of the sum|
    };
    static constexpr std::size_t maximumPoints = 10;

    static Point evaluate (const BlendControls& controls, const SlotSpectra& spectra,
                           double sampleRate, int binStep = 4) noexcept;

    static std::array<Point, maximumPoints> findBestPoints (
        BlendControls controls, const SlotSpectra& spectra, double sampleRate,
        double maximumPhaseDeviationDegrees, std::size_t& resultCount);
};
} // namespace cabmicir
