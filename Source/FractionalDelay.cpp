#include "FractionalDelay.h"
#include <algorithm>
#include <cmath>

namespace cabmicir
{
void FractionalDelay::prepare (double newSampleRate, int newChannels,
                               double maximumDelayMs, double smoothingTimeMs)
{
    sampleRate = std::max (1.0, newSampleRate);
    channels = juce::jlimit (1, 2, newChannels);
    maximumDelaySamples = std::max (1.0, sampleRate * std::max (0.0, maximumDelayMs) * 0.001);
    const auto capacity = static_cast<std::size_t> (std::ceil (maximumDelaySamples)) + 8U;
    ringBuffers.assign (static_cast<std::size_t> (channels), std::vector<float> (capacity, 0.0f));
    writePosition = 0;
    currentDelaySamples = targetDelaySamples = 0.0;
    currentGain = targetGain = 1.0f;
    const auto smoothingSamples = std::max (1.0, sampleRate * smoothingTimeMs * 0.001);
    smoothingCoefficient = 1.0 - std::exp (-1.0 / smoothingSamples);
}

void FractionalDelay::reset() noexcept
{
    for (auto& channel : ringBuffers) std::fill (channel.begin(), channel.end(), 0.0f);
    writePosition = 0;
}

void FractionalDelay::setDelaySamples (double samples) noexcept
{
    targetDelaySamples = juce::jlimit (0.0, maximumDelaySamples, samples);
}
void FractionalDelay::setDelayMs (double milliseconds) noexcept
{
    setDelaySamples (milliseconds * sampleRate * 0.001);
}
void FractionalDelay::setGain (float newGain) noexcept
{
    targetGain = juce::jlimit (-4.0f, 4.0f, newGain);
}

float FractionalDelay::readInterpolated (int channel, double delaySamples) const noexcept
{
    const auto& data = ringBuffers[static_cast<std::size_t> (channel)];
    const auto size = static_cast<long long> (data.size());
    const auto integerDelay = static_cast<long long> (std::floor (delaySamples));
    const auto fraction = delaySamples - static_cast<double> (integerDelay);
    const auto base = static_cast<long long> (writePosition) - integerDelay;
    const auto at = [&] (long long offset) noexcept
    {
        auto index = (base + offset) % size;
        if (index < 0) index += size;
        return data[static_cast<std::size_t> (index)];
    };

    // Causal four-point Lagrange interpolation. All taps are the current or
    // previous samples; no unwritten/future ring-buffer locations are read.
    const auto x = -fraction;
    const auto c0 = (x + 1.0) * (x + 2.0) * (x + 3.0) / 6.0;
    const auto c1 = -x * (x + 2.0) * (x + 3.0) / 2.0;
    const auto c2 = x * (x + 1.0) * (x + 3.0) / 2.0;
    const auto c3 = -x * (x + 1.0) * (x + 2.0) / 6.0;
    return static_cast<float> (c0 * at (0) + c1 * at (-1) + c2 * at (-2) + c3 * at (-3));
}

void FractionalDelay::advanceSmoothers() noexcept
{
    currentDelaySamples += (targetDelaySamples - currentDelaySamples) * smoothingCoefficient;
    currentGain += (targetGain - currentGain) * static_cast<float> (smoothingCoefficient);
    if (std::abs (targetDelaySamples - currentDelaySamples) < 1.0e-5) currentDelaySamples = targetDelaySamples;
    if (std::abs (targetGain - currentGain) < 1.0e-6f) currentGain = targetGain;
}

float FractionalDelay::processSample (int channel, float input) noexcept
{
    if (channel < 0 || channel >= channels || ringBuffers.empty()) return input;
    auto& data = ringBuffers[static_cast<std::size_t> (channel)];
    data[writePosition] = input;
    if (channel == 0) advanceSmoothers();
    const auto output = readInterpolated (channel, currentDelaySamples) * currentGain;
    if (channel == channels - 1) writePosition = (writePosition + 1U) % data.size();
    return output;
}

void FractionalDelay::process (juce::AudioBuffer<float>& buffer) noexcept
{
    process (buffer, buffer.getNumSamples());
}

void FractionalDelay::process (juce::AudioBuffer<float>& buffer, int requestedSamples) noexcept
{
    const auto numChannels = std::min (channels, buffer.getNumChannels());
    const auto numSamples = std::min (buffer.getNumSamples(), std::max (0, requestedSamples));
    for (int sample = 0; sample < numSamples; ++sample)
    {
        advanceSmoothers();
        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& data = ringBuffers[static_cast<std::size_t> (channel)];
            data[writePosition] = buffer.getSample (channel, sample);
            buffer.setSample (channel, sample, readInterpolated (channel, currentDelaySamples) * currentGain);
        }
        writePosition = (writePosition + 1U) % ringBuffers.front().size();
    }
}
} // namespace cabmicir
