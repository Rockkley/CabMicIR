#pragma once

#include "RadialMixer.h"
#include <array>
#include <cmath>

namespace cabmicir
{
/** Everything that decides how the loaded IRs are mixed. JUCE-free, so the audio
    thread, the WAV export, the analyzer and the editor share one definition. */
struct SlotControls
{
    bool occupied = false, solo = false, mute = false, invertPhase = false;
    float pan = 0.0f, volumeDb = 0.0f, lowPassHz = 20000.0f, highPassHz = 0.0f;
    double angleDegrees = 0.0, onsetSeconds = 0.0;
    bool operator== (const SlotControls&) const = default;
};

struct BlendControls
{
    double micX = 0.0, micY = 0.0;          // -1..1
    bool distanceControlsGain = true, distanceControlsDelay = true, alignOnsets = false;
    bool panFollowsPosition = false;
    double maximumDelayMs = 12.0;
    std::array<SlotControls, RadialMixer::maximumIRs> slots {};
    bool operator== (const BlendControls&) const = default;
};

struct SlotMix
{
    float weight = 0.0f, gain = 1.0f, volume = 1.0f, phase = 1.0f, pan = 0.0f;
    float lowPassHz = 20000.0f, highPassHz = 0.0f;
    double delayMs = 0.0;
};

using BlendMix = std::array<SlotMix, RadialMixer::maximumIRs>;

/** The pan of an IR placed at this angle: left rim -1, right rim +1, top and bottom centre. */
inline float panForAngle (double angleDegrees) noexcept
{
    const auto pan = static_cast<float> (std::cos (angleDegrees * 3.14159265358979323846 / 180.0));
    return std::fabs (pan) < 1.0e-6f ? 0.0f : pan;
}

static constexpr double maximumAlignmentDelayMs = 20.0;
static constexpr double maximumDistanceDelayMs = 24.0;

inline BlendMix computeBlend (const BlendControls& controls) noexcept
{
    std::array<RadialMixer::IRControl, RadialMixer::maximumIRs> impulses {};
    double latestOnset = 0.0;

    for (std::size_t i = 0; i < impulses.size(); ++i)
    {
        const auto& slot = controls.slots[i];
        impulses[i] = { slot.angleDegrees, slot.occupied, slot.mute, slot.solo };
        // Muted slots count too, so that muting never shifts the other IRs in time.
        if (slot.occupied && slot.onsetSeconds > latestOnset)
            latestOnset = slot.onsetSeconds;
    }

    RadialMixer::Settings settings;
    settings.distanceControlsGain = controls.distanceControlsGain;
    settings.distanceControlsDelay = controls.distanceControlsDelay;
    settings.maximumDelayMs = controls.maximumDelayMs;

    const auto results = RadialMixer::calculate ({ controls.micX, controls.micY }, impulses, settings);
    const auto weights = RadialMixer::equalAudibleWeights (impulses, results);

    BlendMix mix {};
    for (std::size_t i = 0; i < mix.size(); ++i)
    {
        const auto& slot = controls.slots[i];
        if (! slot.occupied)
            continue;

        double alignmentMs = 0.0;
        if (controls.alignOnsets)
            alignmentMs = std::fmin (maximumAlignmentDelayMs, (latestOnset - slot.onsetSeconds) * 1000.0);

        mix[i] = { weights[i], results[i].gain, std::pow (10.0f, slot.volumeDb / 20.0f),
                   slot.invertPhase ? -1.0f : 1.0f,
                   controls.panFollowsPosition ? panForAngle (slot.angleDegrees) : slot.pan, slot.lowPassHz, slot.highPassHz,
                   results[i].delayMs + alignmentMs };
    }
    return mix;
}
} // namespace cabmicir
