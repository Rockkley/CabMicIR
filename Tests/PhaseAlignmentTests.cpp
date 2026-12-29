#include "PhaseAlignmentAnalyzer.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace cabmicir;

namespace
{
int failures = 0;
void check (bool condition, const char* message)
{
    if (! condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
}

int main()
{
    std::vector<float> signal (4096);
    for (std::size_t i = 0; i < signal.size(); ++i)
    {
        const auto t = static_cast<double> (i) / 48000.0;
        signal[i] = static_cast<float> (std::exp (-t * 900.0) * std::sin (6.283185307179586 * 1100.0 * t));
    }
    const auto spectrum = makeSpectrum (signal.data(), signal.size(), 48000.0);

    BlendControls controls;
    SlotSpectra spectra {};
    for (std::size_t i = 0; i < 2; ++i)
    {
        controls.slots[i].occupied = true;
        controls.slots[i].angleDegrees = 180.0 * static_cast<double> (i);
        spectra[i] = &spectrum;
    }

    const auto centre = PhaseAlignmentAnalyzer::evaluate (controls, spectra, 48000.0);
    check (centre.phaseDeviationDegrees < 0.01 && centre.score > 0.999,
           "identical IRs at equal distance are fully in phase");

    controls.micX = 0.6;
    const auto off = PhaseAlignmentAnalyzer::evaluate (controls, spectra, 48000.0);
    check (off.phaseDeviationDegrees > 20.0 && off.score < 0.9, "unequal delays are measured as phase deviation");

    controls.micX = 0.0;
    controls.slots[1].invertPhase = true;
    check (PhaseAlignmentAnalyzer::evaluate (controls, spectra, 48000.0).score < 0.01, "inverted copy cancels");
    controls.slots[1].invertPhase = false;

    std::size_t count = 0;
    const auto points = PhaseAlignmentAnalyzer::findBestPoints (controls, spectra, 48000.0, 35.0, count);
    check (count > 0 && count <= PhaseAlignmentAnalyzer::maximumPoints, "candidates are found with two IRs");
    for (std::size_t i = 0; i < count; ++i)
    {
        check (points[i].phaseDeviationDegrees <= 35.0, "candidates respect the tolerance");
        check (points[i].x * points[i].x + points[i].y * points[i].y <= 1.0 + 1.0e-9, "candidates are in the field");
        check (i == 0 || points[i].phaseDeviationDegrees >= points[i - 1].phaseDeviationDegrees, "sorted");
    }

    // Onset alignment removes the offset of a late IR.
    controls.distanceControlsDelay = false;
    std::vector<float> late (signal.size());
    for (std::size_t i = 48; i < late.size(); ++i) late[i] = signal[i - 48];
    const auto lateSpectrum = makeSpectrum (late.data(), late.size(), 48000.0);
    spectra[1] = &lateSpectrum;
    controls.slots[1].onsetSeconds = 0.001;
    const auto unaligned = PhaseAlignmentAnalyzer::evaluate (controls, spectra, 48000.0);
    controls.alignOnsets = true;
    const auto aligned = PhaseAlignmentAnalyzer::evaluate (controls, spectra, 48000.0);
    check (aligned.phaseDeviationDegrees < 0.5 && unaligned.phaseDeviationDegrees > 20.0, "onset alignment");

    const auto response = blendMagnitudeDb (controls, spectra, 48000.0);
    check (response.size() == static_cast<std::size_t> (responseBins), "response curve size");

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
