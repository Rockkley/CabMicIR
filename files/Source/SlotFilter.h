#pragma once

#include <cmath>

namespace cabmicir
{
/** One-pole filter coefficients. At the ends of the knob range the filter is exactly
    transparent: a low-pass at 20 kHz used to cost about 2 dB at 16 kHz. */
inline constexpr float lowPassOffHz = 19999.5f;
inline constexpr float highPassOffHz = 0.5f;

inline float lowPassAlpha (float hz, double sampleRate) noexcept
{
    if (hz >= lowPassOffHz) return 1.0f;
    return 1.0f - std::exp (-6.283185307f * hz / static_cast<float> (sampleRate));
}

inline float highPassAlpha (float hz, double sampleRate) noexcept
{
    return std::exp (-6.283185307f * hz / static_cast<float> (sampleRate));
}
} // namespace cabmicir
