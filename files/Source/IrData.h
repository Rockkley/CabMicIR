#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "Analysis/Response.h"
#include <memory>
#include <mutex>

namespace cabmicir
{
/** An immutable, decoded impulse response. Shared by the engine, A/B snapshots,
    export and analysis; never touched by the audio thread except for onsetSeconds. */
class IrData
{
public:
    IrData (juce::AudioBuffer<float> samples, double rate);

    const juce::AudioBuffer<float> audio;
    const double sampleRate;
    const double onsetSeconds;   // first sample above -20 dB relative to the peak

    /** Computed on first use (off the audio thread) and cached. */
    const Spectrum& spectrum() const;

private:
    mutable std::once_flag spectrumOnce;
    mutable Spectrum cachedSpectrum;
};

using IrPtr = std::shared_ptr<const IrData>;

/** Returns nullptr and fills error when the file is not a usable WAV impulse. */
IrPtr loadIrFile (const juce::File& file, juce::String& error);
} // namespace cabmicir
