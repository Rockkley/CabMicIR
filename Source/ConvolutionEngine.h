#pragma once
#include <juce_dsp/juce_dsp.h>
#include "FractionalDelay.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>
namespace cabmicir {
struct WeightedImpulseResponse { juce::AudioBuffer<float> audio; double sampleRate = 44100.0; float weight = 0.0f; juce::String id; };
struct PreparedImpulseResponseSet
{
    std::array<juce::AudioBuffer<float>, 8> audio;
    std::array<double, 8> sampleRates {};
    std::array<float, 8> weights {};
    std::array<bool, 8> stereo {};
    std::size_t count = 0;
};
/** Fixed-capacity pool of partitioned convolvers. */

class ConvolutionEngine {
public:
    static constexpr std::size_t maximumSimultaneousIRs = 8;
    ConvolutionEngine(); ~ConvolutionEngine();
    ConvolutionEngine (const ConvolutionEngine&) = delete;
    ConvolutionEngine& operator= (const ConvolutionEngine&) = delete;
    void prepare (double sampleRate, int maximumBlockSize, int channels, double crossfadeTimeMs = 50.0);
    void reset() noexcept;
    bool setImpulseResponses (const std::vector<WeightedImpulseResponse>& responses);
    /** Build this payload on a control thread, then consume it from process(). */
    static bool prepareImpulseResponseSet (const std::vector<WeightedImpulseResponse>& responses,
                                           PreparedImpulseResponseSet& destination);
    /** Wait-free handoff to JUCE Convolution; call only from the audio thread. */
    void setPreparedImpulseResponses (PreparedImpulseResponseSet& prepared) noexcept;
    void setTargetWeights (const std::vector<float>& weights) noexcept;
    void setTargetWeights (const std::array<float, maximumSimultaneousIRs>& weights, std::size_t count) noexcept;
    void setTargetSlotMix (std::size_t slot, float gain, double delayMs, float pan = 0.0f, bool invertPhase = false,
                           float volumeGain = 1.0f, float lowPassHz = 20000.0f, float highPassHz = 0.0f) noexcept;
    /** Stereo balance gains; centre leaves both channels unchanged. */
    static std::array<float, 2> stereoBalanceGains (float pan) noexcept;
    void clearImpulseResponses() noexcept;
    void setDryWet (float wet) noexcept;
    void setBypassed (bool shouldBypass) noexcept;
    void process (juce::AudioBuffer<float>& buffer) noexcept;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;
    float getSlotLevel (std::size_t slot) const noexcept;
    static double depthToDelayMs (double deltaY, double yUnitsPerMeter, double manualTrimMs = 0.0) noexcept;
private:
    struct Slot;
    std::array<std::unique_ptr<Slot>, maximumSimultaneousIRs> slots;
    juce::AudioBuffer<float> wetAccumulator, dryCopy;
    double currentSampleRate = 44100.0;
    int preparedChannels = 2, preparedBlockSize = 512;
    float currentWet = 1.0f;
    double smoothingCoefficient = 1.0;
    std::atomic<float> targetWet { 1.0f };
    std::atomic<bool> bypassed { false };
};
} // namespace cabmicir
