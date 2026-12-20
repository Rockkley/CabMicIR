#pragma once
#include <juce_dsp/juce_dsp.h>
#include <atomic>

namespace cabmicir {
class ConvolutionEngine {
public:
    void prepare(double sampleRate, int maximumBlockSize);
    void loadImpulseResponse(juce::AudioBuffer<float>&& impulseResponse, double sourceSampleRate);
    void clear();
    void process(juce::AudioBuffer<float>& buffer);
    bool isReady() const noexcept { return ready_.load(std::memory_order_acquire); }
private:
    juce::dsp::Convolution convolution_;
    std::atomic<bool> ready_ { false };
    double preparedSampleRate_ = 44100.0;
};
}
