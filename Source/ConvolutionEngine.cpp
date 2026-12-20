#include "ConvolutionEngine.h"

namespace cabmicir {
void ConvolutionEngine::prepare(double sampleRate, int maximumBlockSize) {
    preparedSampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = preparedSampleRate_;
    spec.maximumBlockSize = static_cast<juce::uint32>(juce::jmax(1, maximumBlockSize));
    spec.numChannels = 2;
    convolution_.prepare(spec);
}

void ConvolutionEngine::loadImpulseResponse(juce::AudioBuffer<float>&& impulseResponse, double sourceSampleRate) {
    if (impulseResponse.getNumSamples() <= 0) {
        clear();
        return;
    }
    const auto rate = sourceSampleRate > 0.0 ? sourceSampleRate : preparedSampleRate_;
    convolution_.loadImpulseResponse(
        std::move(impulseResponse), rate,
        juce::dsp::Convolution::Stereo::yes,
        juce::dsp::Convolution::Trim::yes,
        0, juce::dsp::Convolution::Normalise::no);
    ready_.store(true, std::memory_order_release);
}

void ConvolutionEngine::clear() {
    ready_.store(false, std::memory_order_release);
}

void ConvolutionEngine::process(juce::AudioBuffer<float>& buffer) {
    if (!isReady() || buffer.getNumChannels() < 2 || buffer.getNumSamples() <= 0)
        return;
    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::ProcessContextReplacing<float> context(block);
    convolution_.process(context);
}
}
