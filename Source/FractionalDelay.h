#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace cabmicir
{
/** Per-channel fractional delay with cubic interpolation and smoothed delay/gain. */
class FractionalDelay
{
public:
    void prepare (double sampleRate, int channels, double maximumDelayMs,
                  double smoothingTimeMs = 20.0);
    void reset() noexcept;
    /** Jump to the target delay and gain without gliding (start of playback). */
    void snapToTarget() noexcept { currentDelaySamples = targetDelaySamples; currentGain = targetGain; }
    void setDelaySamples (double samples) noexcept;
    void setDelayMs (double milliseconds) noexcept;
    void setGain (float newGain) noexcept;
    float processSample (int channel, float input) noexcept;
    void process (juce::AudioBuffer<float>& buffer) noexcept;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;
    double getCurrentDelaySamples() const noexcept { return currentDelaySamples; }
    double getTargetDelaySamples() const noexcept { return targetDelaySamples; }

private:
    float readInterpolated (int channel, double delaySamples) const noexcept;
    void advanceSmoothers() noexcept;
    double sampleRate = 44100.0, maximumDelaySamples = 1.0;
    double currentDelaySamples = 0.0, targetDelaySamples = 0.0;
    double smoothingCoefficient = 1.0;
    float currentGain = 1.0f, targetGain = 1.0f;
    int channels = 0;
    std::size_t writePosition = 0;
    std::vector<std::vector<float>> ringBuffers;
};
} // namespace cabmicir
