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

    const std::array<cabmicir::PhaseAlignmentAnalyzer::IR, 3> inputs {{
        { signals[0].data(), signals[0].size(), sampleRate, 0.0, false },
        { signals[1].data(), signals[1].size(), sampleRate, 120.0, false },
        { signals[2].data(), signals[2].size(), sampleRate, 240.0, false }
    }};
    std::size_t count = 0;
    const auto points = cabmicir::PhaseAlignmentAnalyzer::findBestPoints (inputs, count);
    if (count != 10)
    {
        std::cerr << "Expected ten distinct hotspots, got " << count << '\n';
        return EXIT_FAILURE;
    }
    for (std::size_t i = 0; i < count; ++i)
    {
        if (! std::isfinite (points[i].score) || points[i].score < 0.0 || points[i].score > 1.000001
            || points[i].x * points[i].x + points[i].y * points[i].y > 0.78 * 0.78 + 1.0e-9)
        {
            std::cerr << "Invalid hotspot candidate\n";
            return EXIT_FAILURE;
        }
        for (std::size_t j = 0; j < i; ++j)
            if (std::hypot (points[i].x - points[j].x, points[i].y - points[j].y) < 0.104)
            {
                std::cerr << "Hotspots are not spatially separated\n";
                return EXIT_FAILURE;
            }
    }
    return EXIT_SUCCESS;
}
