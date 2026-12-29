#pragma once

#include "../BlendModel.h"
#include "../SlotFilter.h"
#include <algorithm>
#include <complex>
#include <vector>

namespace cabmicir
{
/** Frequency-domain model of the blend on a fixed logarithmic grid. */
inline constexpr int responseBins = 512;
using Spectrum = std::vector<std::complex<float>>;

inline double responseFrequency (int bin) noexcept
{
    return 20.0 * std::pow (1000.0, static_cast<double> (bin) / (responseBins - 1));
}

/** Direct DFT of an IR at the grid frequencies. Evaluated at the file's own sample
    rate, so there is no resampling (and no aliasing) before the analysis. */
inline Spectrum makeSpectrum (const float* samples, std::size_t count, double sampleRate)
{
    Spectrum result (responseBins);
    const auto length = std::min<std::size_t> (count, 16384);

    for (int bin = 0; bin < responseBins; ++bin)
    {
        const auto frequency = responseFrequency (bin);
        if (frequency >= sampleRate * 0.5) continue;

        const auto step = std::polar (1.0, -6.283185307179586 * frequency / sampleRate);
        std::complex<double> rotation (1.0, 0.0), sum;
        for (std::size_t n = 0; n < length; ++n)
        {
            sum += static_cast<double> (samples[n]) * rotation;
            rotation *= step;
        }
        result[static_cast<std::size_t> (bin)] = std::complex<float> (sum);
    }
    return result;
}

using SlotSpectra = std::array<const Spectrum*, RadialMixer::maximumIRs>;

/** What one slot adds to the mono sum at one grid frequency. */
inline std::complex<double> slotContribution (const SlotMix& mix, const Spectrum& spectrum,
                                              int bin, double sampleRate) noexcept
{
    const auto frequency = responseFrequency (bin);
    const auto z1 = std::polar (1.0, -6.283185307179586 * frequency / sampleRate);
    std::complex<double> value (spectrum[static_cast<std::size_t> (bin)]);

    if (mix.highPassHz > highPassOffHz)
    {
        const double a = highPassAlpha (mix.highPassHz, sampleRate);
        value *= a * (1.0 - z1) / (1.0 - a * z1);
    }
    const double a = lowPassAlpha (mix.lowPassHz, sampleRate);
    if (a < 1.0)
        value *= a / (1.0 - (1.0 - a) * z1);

    const auto delay = std::polar (1.0, -6.283185307179586 * frequency * mix.delayMs * 0.001);
    return value * delay * static_cast<double> (mix.weight * mix.gain * mix.volume * mix.phase);
}

/** Magnitude of the summed blend in dB, one value per grid frequency. */
inline std::vector<float> blendMagnitudeDb (const BlendControls& controls, const SlotSpectra& spectra,
                                            double sampleRate)
{
    const auto mix = computeBlend (controls);
    std::vector<float> result (responseBins, -120.0f);

    for (int bin = 0; bin < responseBins; ++bin)
    {
        if (responseFrequency (bin) >= sampleRate * 0.5) continue;
        std::complex<double> sum;
        for (std::size_t i = 0; i < mix.size(); ++i)
            if (spectra[i] != nullptr && mix[i].weight > 0.0f)
                sum += slotContribution (mix[i], *spectra[i], bin, sampleRate);
        result[static_cast<std::size_t> (bin)]
            = static_cast<float> (20.0 * std::log10 (std::max (1.0e-6, std::abs (sum))));
    }
    return result;
}
} // namespace cabmicir
