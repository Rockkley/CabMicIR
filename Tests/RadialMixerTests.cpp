#include "RadialMixer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
int failures = 0;
void check (bool condition, const char* message)
{
    if (! condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
bool near (double a, double b, double epsilon = 1.0e-6)
{
    return std::abs (a - b) <= epsilon;
}
double angularGap (double a, double b)
{
    auto difference = std::fmod (std::abs (a - b), 360.0);
    return std::min (difference, 360.0 - difference);
}
}

int main()
{
    using namespace cabmicir;
    std::array<RadialMixer::IRControl, 8> impulses {};
    impulses[0] = { 0.0, true, false, false };
    impulses[2] = { 90.0, true, false, false };
    impulses[5] = { 180.0, true, false, false };

    const auto nearDistance = RadialMixer::distanceToIR ({ 0.78, 0.0 }, 0.0);
    const auto farDistance = RadialMixer::distanceToIR ({ -0.78, 0.0 }, 0.0);
    check (nearDistance < farDistance, "distance is smaller near the corresponding IR point");
    check (near (RadialMixer::distanceToIR ({ 0.0, 0.0 }, 0.0), 0.91 / 1.69),
           "centre distance follows the displayed radial geometry");

    RadialMixer::Settings settings;
    const auto nearSet = RadialMixer::calculate ({ 0.78, 0.0 }, impulses, settings);
    const auto farSet = RadialMixer::calculate ({ -0.78, 0.0 }, impulses, settings);
    check (nearSet[0].gain > farSet[0].gain, "distance gain rises near the selected IR");
    check (nearSet[0].delayMs < farSet[0].delayMs, "distance delay falls near the selected IR");
    const auto nearWeights = RadialMixer::equalAudibleWeights (impulses, nearSet);
    const auto farWeights = RadialMixer::equalAudibleWeights (impulses, farSet);
    check (nearWeights == farWeights,
           "DSP slot weights remain equal because gain and delay are applied independently in the signal path");
    const auto nearInfluence = RadialMixer::influenceWeights (impulses, nearSet);
    const auto farInfluence = RadialMixer::influenceWeights (impulses, farSet);
    check (nearInfluence[0] > farInfluence[0],
           "the closer IR receives a larger displayed influence share when gain and delay are distance-driven");

    settings.distanceControlsGain = false;
    const auto delayOnly = RadialMixer::calculate ({ 0.78, 0.0 }, impulses, settings);
    check (near (delayOnly[0].gain, 1.0), "gain toggle disables only distance-derived gain");
    settings.distanceControlsGain = true;
    settings.distanceControlsDelay = false;
    const auto gainOnly = RadialMixer::calculate ({ -0.78, 0.0 }, impulses, settings);
    check (gainOnly[0].gain < 1.0f && near (gainOnly[0].delayMs, 0.0),
           "delay toggle disables only distance-derived delay");

    impulses[2].muted = true;
    auto muted = RadialMixer::calculate ({ 0.0, 0.0 }, impulses, settings);
    check (! muted[2].audible && muted[2].gain > 0.0f,
           "mute removes an IR from the mix without losing its displayed distance values");
    impulses[0].solo = true;
    impulses[5].solo = true;
    auto solo = RadialMixer::calculate ({ 0.0, 0.0 }, impulses, settings);
    check (solo[0].audible && ! solo[2].audible && solo[5].audible,
           "multiple soloed IRs remain audible while other IRs are excluded");
    const auto soloWeights = RadialMixer::equalAudibleWeights (impulses, solo);
    check (near (soloWeights[0], 0.5) && near (soloWeights[2], 0.0)
           && near (soloWeights[5], 0.5),
           "DSP slot weights remain equal for the audible IRs");
    settings.distanceControlsGain = false;
    settings.distanceControlsDelay = true;
    const auto delayOnlyInfluence = RadialMixer::influenceWeights (impulses, delayOnly);
    check (delayOnlyInfluence[0] > 0.0f && near (delayOnlyInfluence[2], 0.0f),
           "displayed influence uses only delay when distance gain is disabled");
    settings.distanceControlsGain = true;
    settings.distanceControlsDelay = false;
    const auto gainOnlyInfluence = RadialMixer::influenceWeights (impulses, gainOnly);
    check (gainOnlyInfluence[0] > 0.0f && near (gainOnlyInfluence[2], 0.0f),
           "displayed influence uses only gain when distance delay is disabled");
    impulses[0].muted = true;
    solo = RadialMixer::calculate ({ 0.0, 0.0 }, impulses, settings);
    check (! solo[0].audible && solo[5].audible,
           "mute takes precedence over solo");
    const auto mutedWeights = RadialMixer::equalAudibleWeights (impulses, solo);
    check (near (mutedWeights[0], 0.0) && near (mutedWeights[2], 0.0)
           && near (mutedWeights[5], 1.0),
           "Mute and Solo gate only eligibility; the remaining audible IRs are equally weighted");

    std::array<RadialMixer::IRControl, 8> evenly {};
    evenly[0].loaded = true; evenly[3].loaded = true; evenly[7].loaded = true;
    RadialMixer::distributeEvenly (evenly);
    check (near (evenly[0].angleDegrees, -90.0)
           && near (evenly[3].angleDegrees, 30.0)
           && near (evenly[7].angleDegrees, 150.0),
           "equal spacing updates loaded points only");

    auto random = evenly;
    RadialMixer::distributeRandomly (random, 12345U);
    check (! near (random[0].angleDegrees, evenly[0].angleDegrees)
           || ! near (random[3].angleDegrees, evenly[3].angleDegrees)
           || ! near (random[7].angleDegrees, evenly[7].angleDegrees),
           "random distribution changes the loaded points");
    const auto gapA = angularGap (random[0].angleDegrees, random[3].angleDegrees);
    const auto gapB = angularGap (random[3].angleDegrees, random[7].angleDegrees);
    const auto gapC = angularGap (random[7].angleDegrees, random[0].angleDegrees);
    check (gapA > 10.0 && gapB > 10.0 && gapC > 10.0,
           "random distribution avoids overlapping neighbouring points");
    check (near (random[1].angleDegrees, 0.0) && near (random[2].angleDegrees, 0.0),
           "random distribution leaves empty slots unchanged");

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
