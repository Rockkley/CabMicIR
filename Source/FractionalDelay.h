#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

namespace cabmicir {
class FractionalDelay {
public:
    void prepare(double sampleRate, float maximumDelayMilliseconds);
    void reset();
    void process(juce::AudioBuffer<float>& buffer, int numSamples, float delayMilliseconds);
private:
    std::vector<std::array<float, 2>> ring_;
    std::size_t writePosition_ = 0;
    double sampleRate_ = 44100.0;
    float maximumDelayMilliseconds_ = 50.0f;
};
}
