#include "FractionalDelay.h"
#include <algorithm>
#include <cmath>

namespace cabmicir {
void FractionalDelay::prepare(double sampleRate, float maximumDelayMilliseconds) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    maximumDelayMilliseconds_ = juce::jmax(0.0f, maximumDelayMilliseconds);
    const auto capacity = static_cast<std::size_t>(
        std::ceil(sampleRate_ * static_cast<double>(maximumDelayMilliseconds_) / 1000.0)) + 4u;
    ring_.assign(std::max<std::size_t>(capacity, 8u), { 0.0f, 0.0f });
    writePosition_ = 0;
}

void FractionalDelay::reset() {
    std::fill(ring_.begin(), ring_.end(), std::array<float, 2> { 0.0f, 0.0f });
    writePosition_ = 0;
}

void FractionalDelay::process(juce::AudioBuffer<float>& buffer, int numSamples, float delayMilliseconds) {
    if (ring_.empty() || buffer.getNumChannels() < 2 || numSamples <= 0)
        return;

    const double maximumSamples = sampleRate_ * static_cast<double>(maximumDelayMilliseconds_) / 1000.0;
    const double delaySamples = std::clamp(
        static_cast<double>(delayMilliseconds) * sampleRate_ / 1000.0, 0.0, maximumSamples);
    const auto ringSize = static_cast<double>(ring_.size());

    for (int i = 0; i < numSamples; ++i) {
        ring_[writePosition_][0] = buffer.getSample(0, i);
        ring_[writePosition_][1] = buffer.getSample(1, i);

        double readPosition = static_cast<double>(writePosition_) - delaySamples;
        if (readPosition < 0.0)
            readPosition += ringSize;

        const auto index0 = static_cast<std::size_t>(readPosition);
        const auto index1 = (index0 + 1u) % ring_.size();
        const float fraction = static_cast<float>(readPosition - static_cast<double>(index0));

        for (int channel = 0; channel < 2; ++channel) {
            const float a = ring_[index0][static_cast<std::size_t>(channel)];
            const float b = ring_[index1][static_cast<std::size_t>(channel)];
            buffer.setSample(channel, i, a + (b - a) * fraction);
        }

        writePosition_ = (writePosition_ + 1u) % ring_.size();
    }
}
}
