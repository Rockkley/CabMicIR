#include "PhaseAlignmentAnalyzer.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

int main()
{
    constexpr double sampleRate = 48000.0;
    std::array<std::vector<float>, 3> signals;
    for (auto& signal : signals)
    {
        signal.resize (4096);
        for (std::size_t i = 0; i < signal.size(); ++i)
        {
            const auto t = static_cast<double> (i) / sampleRate;
            signal[i] = static_cast<float> (std::exp (-t * 900.0) * std::sin (2.0 * 3.141592653589793 * 1100.0 * t));
        }
    }
    std::array<cabmicir::PhaseAlignmentAnalyzer::IR, cabmicir::PhaseAlignmentAnalyzer::maximumIRs> inputs {};
    inputs[0] = { signals[0].data(), signals[0].size(), sampleRate, 0.0, false, 0.0 };
    inputs[1] = { signals[1].data(), signals[1].size(), sampleRate, 120.0, false, -6.0 };
    inputs[2] = { signals[2].data(), signals[2].size(), sampleRate, 240.0, false, 3.0 };
    std::size_t count = 0;
    const auto points = cabmicir::PhaseAlignmentAnalyzer::findBestPoints (inputs, 3, 90.0, count);
    if (count == 0 || count > 10)
    {
        std::cerr << "Expected phase-aligned candidates, got " << count << '\n';
        return EXIT_FAILURE;
    }
    for (std::size_t i = 0; i < count; ++i)
    {
        if (! std::isfinite (points[i].score) || points[i].score < 0.0 || points[i].score > 1.000001
            || ! std::isfinite (points[i].phaseDeviationDegrees)
            || points[i].phaseDeviationDegrees < 0.0 || points[i].phaseDeviationDegrees > 90.0
            || points[i].x * points[i].x + points[i].y * points[i].y > 1.0 + 1.0e-9)
            return EXIT_FAILURE;
        if (i > 0 && points[i].phaseDeviationDegrees + 1.0e-9 < points[i - 1].phaseDeviationDegrees)
            return EXIT_FAILURE;
    }
    std::size_t strictCount = 0;
    cabmicir::PhaseAlignmentAnalyzer::findBestPoints (inputs, 3, 0.01, strictCount);
    if (strictCount > count) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
