#include "IrData.h"

namespace cabmicir
{
namespace
{
double findOnsetSeconds (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    const auto threshold = 0.1f * audio.getMagnitude (0, audio.getNumSamples());
    if (threshold <= 0.0f) return 0.0;

    for (int i = 0; i < audio.getNumSamples(); ++i)
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            if (std::abs (audio.getSample (ch, i)) >= threshold)
                return i / sampleRate;
    return 0.0;
}
}

IrData::IrData (juce::AudioBuffer<float> samples, double rate)
    : audio (std::move (samples)), sampleRate (rate), onsetSeconds (findOnsetSeconds (audio, rate))
{
}

const Spectrum& IrData::spectrum() const
{
    std::call_once (spectrumOnce, [this]
    {
        cachedSpectrum = makeSpectrum (audio.getReadPointer (0),
                                       static_cast<std::size_t> (audio.getNumSamples()), sampleRate);
    });
    return cachedSpectrum;
}

IrPtr loadIrFile (const juce::File& file, juce::String& error)
{
    error = {};
    if (! file.existsAsFile() || ! file.hasFileExtension ("wav"))
    {
        error = "Choose a valid WAV impulse response.";
        return nullptr;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->lengthInSamples <= 0 || ! (reader->sampleRate > 0.0)
        || reader->lengthInSamples > static_cast<juce::int64> (reader->sampleRate * 30.0))
    {
        error = "Could not read this WAV file or its duration is invalid.";
        return nullptr;
    }

    const auto channels = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
    juce::AudioBuffer<float> samples (channels, static_cast<int> (reader->lengthInSamples));

    if (! reader->read (&samples, 0, samples.getNumSamples(), 0, true, channels > 1))
    {
        error = "Failed to decode the selected WAV impulse.";
        return nullptr;
    }

    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples.getNumSamples(); ++i)
            if (! std::isfinite (samples.getSample (ch, i)))
            {
                error = "The WAV file contains invalid samples.";
                return nullptr;
            }

    return std::make_shared<const IrData> (std::move (samples), reader->sampleRate);
}
} // namespace cabmicir
