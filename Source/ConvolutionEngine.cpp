#include "ConvolutionEngine.h"
#include <algorithm>
#include <cmath>
namespace cabmicir {
struct ConvolutionEngine::Slot {
    juce::dsp::Convolution convolver;
    juce::AudioBuffer<float> work;
    std::atomic<float> targetWeight { 0.0f };
    float currentWeight = 0.0f;
    FractionalDelay spatialDelay;
    std::atomic<float> targetPan { 0.0f };
    float currentPan = 0.0f;
    std::atomic<bool> invertPhase { false };
    float currentPhase = 1.0f;
    std::atomic<float> outputLevel { 0.0f };
    std::atomic<float> targetVolume { 1.0f };
    std::atomic<float> targetLowPassHz { 20000.0f };
    std::atomic<float> targetHighPassHz { 0.0f };
    float currentVolume = 1.0f;
    float currentLowPassHz = 20000.0f, currentHighPassHz = 0.0f;
    std::array<float, 2> lowPassState {}, highPassInputState {}, highPassOutputState {};
};
ConvolutionEngine::ConvolutionEngine() { for (auto& slot : slots) slot = std::make_unique<Slot>(); }
ConvolutionEngine::~ConvolutionEngine() = default;
void ConvolutionEngine::prepare (double sampleRate, int maximumBlockSize, int channels, double crossfadeTimeMs)
{
    currentSampleRate = std::max (1.0, sampleRate);
    preparedChannels = juce::jlimit (1, 2, channels);
    preparedBlockSize = std::max (1, maximumBlockSize);
    const auto rampSamples = std::max (1.0, currentSampleRate * crossfadeTimeMs * 0.001);
    smoothingCoefficient = 1.0 - std::exp (-1.0 / rampSamples);
    wetAccumulator.setSize (preparedChannels, preparedBlockSize);
    dryCopy.setSize (preparedChannels, preparedBlockSize);
    juce::dsp::ProcessSpec spec { currentSampleRate, static_cast<juce::uint32> (preparedBlockSize), static_cast<juce::uint32> (preparedChannels) };
    for (auto& slot : slots) {
        slot->convolver.prepare (spec); slot->work.setSize (preparedChannels, preparedBlockSize);
        slot->spatialDelay.prepare (currentSampleRate, preparedChannels, 12.0, 20.0);
        slot->convolver.reset(); slot->spatialDelay.reset(); slot->outputLevel.store (0.0f, std::memory_order_release); slot->currentWeight = 0.0f;
        slot->targetPan.store (0.0f, std::memory_order_relaxed);
        slot->currentPan = 0.0f;
        slot->currentPhase = 1.0f; slot->currentVolume = 1.0f; slot->currentLowPassHz = 20000.0f; slot->currentHighPassHz = 0.0f;
        slot->lowPassState = {}; slot->highPassInputState = {}; slot->highPassOutputState = {};
        slot->targetVolume.store (1.0f, std::memory_order_relaxed); slot->targetLowPassHz.store (20000.0f, std::memory_order_relaxed); slot->targetHighPassHz.store (0.0f, std::memory_order_relaxed);
        slot->targetWeight.store (0.0f, std::memory_order_relaxed);
    }
    currentWet = targetWet.load (std::memory_order_relaxed);
}
void ConvolutionEngine::reset() noexcept
{
    for (auto& slot : slots) { slot->convolver.reset(); slot->spatialDelay.reset(); slot->work.clear(); slot->outputLevel.store (0.0f, std::memory_order_release); slot->currentWeight = 0.0f; slot->currentPan = slot->targetPan.load (std::memory_order_relaxed); slot->currentPhase = 1.0f; slot->lowPassState = {}; slot->highPassInputState = {}; slot->highPassOutputState = {}; }
    wetAccumulator.clear(); dryCopy.clear();
}
bool ConvolutionEngine::setImpulseResponses (const std::vector<WeightedImpulseResponse>& responses)
{
    if (responses.size() > maximumSimultaneousIRs) return false;
    double totalWeight = 0.0;
    for (const auto& response : responses) {
        if (response.audio.getNumSamples() <= 0 || response.audio.getNumChannels() < 1
            || response.audio.getNumChannels() > 2 || ! std::isfinite (response.sampleRate)
            || response.sampleRate <= 0.0 || ! std::isfinite (response.weight) || response.weight < 0.0f)
            return false;
        totalWeight += response.weight;
    }
    if (! responses.empty() && (! std::isfinite (totalWeight) || totalWeight <= 0.0))
        return false;

    for (auto& slot : slots) slot->targetWeight.store (0.0f, std::memory_order_release);
    for (std::size_t i = 0; i < responses.size(); ++i) {
        const auto& response = responses[i];
        juce::AudioBuffer<float> copy (response.audio.getNumChannels(), response.audio.getNumSamples());
        for (int ch = 0; ch < response.audio.getNumChannels(); ++ch)
            copy.copyFrom (ch, 0, response.audio, ch, 0, response.audio.getNumSamples());
        slots[i]->convolver.loadImpulseResponse (std::move (copy), response.sampleRate,
            response.audio.getNumChannels() == 2 ? juce::dsp::Convolution::Stereo::yes : juce::dsp::Convolution::Stereo::no,
            juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        const auto normalisedWeight = totalWeight > 0.0
            ? static_cast<float> (static_cast<double> (response.weight) / totalWeight) : 0.0f;
        slots[i]->targetWeight.store (normalisedWeight, std::memory_order_release);
    }
    return true;
}

bool ConvolutionEngine::prepareImpulseResponseSet (
    const std::vector<WeightedImpulseResponse>& responses,
    PreparedImpulseResponseSet& destination)
{
    if (responses.size() > maximumSimultaneousIRs)
        return false;

    double totalWeight = 0.0;
    for (const auto& response : responses)
    {
        if (response.audio.getNumSamples() <= 0 || response.audio.getNumChannels() < 1
            || response.audio.getNumChannels() > 2 || ! std::isfinite (response.sampleRate)
            || response.sampleRate <= 0.0 || ! std::isfinite (response.weight) || response.weight < 0.0f)
            return false;
        totalWeight += response.weight;
    }
    if (! responses.empty() && (! std::isfinite (totalWeight) || totalWeight <= 0.0))
        return false;

    destination.count = responses.size();
    for (std::size_t i = 0; i < responses.size(); ++i)
    {
        const auto& response = responses[i];
        auto& buffer = destination.audio[i];
        buffer.setSize (response.audio.getNumChannels(), response.audio.getNumSamples(), false, false, true);
        for (int channel = 0; channel < response.audio.getNumChannels(); ++channel)
            buffer.copyFrom (channel, 0, response.audio, channel, 0, response.audio.getNumSamples());
        destination.sampleRates[i] = response.sampleRate;
        destination.stereo[i] = response.audio.getNumChannels() == 2;
        destination.weights[i] = static_cast<float> (static_cast<double> (response.weight) / totalWeight);
    }
    for (std::size_t i = responses.size(); i < maximumSimultaneousIRs; ++i)
    {
        destination.audio[i].setSize (0, 0);
        destination.sampleRates[i] = 0.0;
        destination.weights[i] = 0.0f;
        destination.stereo[i] = false;
    }
    return true;
}

void ConvolutionEngine::setPreparedImpulseResponses (PreparedImpulseResponseSet& prepared) noexcept
{
    for (auto& slot : slots)
        slot->targetWeight.store (0.0f, std::memory_order_release);

    const auto count = std::min (prepared.count, maximumSimultaneousIRs);
    for (std::size_t i = 0; i < count; ++i)
    {
        // JUCE documents this rvalue overload as wait-free and specifically
        // intended to transfer a preallocated IR buffer from the audio thread.
        slots[i]->convolver.loadImpulseResponse (std::move (prepared.audio[i]),
            prepared.sampleRates[i],
            prepared.stereo[i] ? juce::dsp::Convolution::Stereo::yes : juce::dsp::Convolution::Stereo::no,
            juce::dsp::Convolution::Trim::no,
            juce::dsp::Convolution::Normalise::no);
        slots[i]->targetWeight.store (prepared.weights[i], std::memory_order_release);
    }
    prepared.count = 0;
}
void ConvolutionEngine::setTargetWeights (const std::vector<float>& weights) noexcept
{
    const auto count = std::min (weights.size(), slots.size());
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        if (std::isfinite (weights[i]) && weights[i] > 0.0f)
            sum += static_cast<double> (weights[i]);
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        const auto valid = i < count && std::isfinite (weights[i]) && weights[i] > 0.0f;
        const auto value = valid && sum > 0.0
            ? static_cast<float> (static_cast<double> (weights[i]) / sum) : 0.0f;
        slots[i]->targetWeight.store (value, std::memory_order_release);
    }
}

void ConvolutionEngine::setTargetWeights (
    const std::array<float, maximumSimultaneousIRs>& weights, std::size_t requestedCount) noexcept
{
    const auto count = std::min (requestedCount, slots.size());
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        if (std::isfinite (weights[i]) && weights[i] > 0.0f)
            sum += static_cast<double> (weights[i]);
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        const auto valid = i < count && std::isfinite (weights[i]) && weights[i] > 0.0f;
        const auto value = valid && sum > 0.0
            ? static_cast<float> (static_cast<double> (weights[i]) / sum) : 0.0f;
        slots[i]->targetWeight.store (value, std::memory_order_release);
    }
}
void ConvolutionEngine::clearImpulseResponses() noexcept
{
    for (auto& slot : slots)
    {
        slot->targetWeight.store (0.0f, std::memory_order_release);
        slot->outputLevel.store (0.0f, std::memory_order_release);
    }
}

float ConvolutionEngine::getSlotLevel (std::size_t index) const noexcept
{
    return index < slots.size()
        ? slots[index]->outputLevel.load (std::memory_order_acquire) : 0.0f;
}

void ConvolutionEngine::setTargetSlotMix (std::size_t index, float gain, double delayMs, float pan, bool invertPhase, float volumeGain, float lowPassHz, float highPassHz) noexcept
{
    if (index >= slots.size()) return;
    slots[index]->spatialDelay.setGain (gain);
    slots[index]->targetVolume.store (juce::jlimit (0.0f, 4.0f, std::isfinite (volumeGain) ? volumeGain : 1.0f), std::memory_order_release);
    slots[index]->targetLowPassHz.store (juce::jlimit (500.0f, 20000.0f, std::isfinite (lowPassHz) ? lowPassHz : 20000.0f), std::memory_order_release);
    slots[index]->targetHighPassHz.store (juce::jlimit (0.0f, 2000.0f, std::isfinite (highPassHz) ? highPassHz : 0.0f), std::memory_order_release);
    slots[index]->spatialDelay.setDelayMs (delayMs);
    slots[index]->invertPhase.store (invertPhase, std::memory_order_release);
    slots[index]->targetPan.store (juce::jlimit (-1.0f, 1.0f, std::isfinite (pan) ? pan : 0.0f),
                                   std::memory_order_release);
}

std::array<float, 2> ConvolutionEngine::stereoBalanceGains (float pan) noexcept
{
    const auto position = juce::jlimit (-1.0f, 1.0f, std::isfinite (pan) ? pan : 0.0f);
    const auto left = position > 0.0f
        ? std::cos (position * juce::MathConstants<float>::halfPi) : 1.0f;
    const auto right = position < 0.0f
        ? std::cos (-position * juce::MathConstants<float>::halfPi) : 1.0f;
    return { left, right };
}
void ConvolutionEngine::setDryWet (float wet) noexcept { targetWet.store (juce::jlimit (0.0f, 1.0f, wet), std::memory_order_release); }
void ConvolutionEngine::setBypassed (bool shouldBypass) noexcept { bypassed.store (shouldBypass, std::memory_order_release); }
void ConvolutionEngine::process (juce::AudioBuffer<float>& buffer) noexcept
{
    process (buffer, buffer.getNumSamples());
}
void ConvolutionEngine::process (juce::AudioBuffer<float>& buffer, int requestedSamples) noexcept
{
    const auto channels = std::min (preparedChannels, buffer.getNumChannels());
    const auto samples = std::min ({ preparedBlockSize, buffer.getNumSamples(), std::max (0, requestedSamples) });
    if (channels <= 0 || samples <= 0 || bypassed.load (std::memory_order_acquire)) return;
    for (int ch = 0; ch < channels; ++ch)
        dryCopy.copyFrom (ch, 0, buffer, ch, 0, samples);
    wetAccumulator.clear (0, samples);
    for (auto& slot : slots) {
        const auto target = slot->targetWeight.load (std::memory_order_acquire);
        if (target <= 0.0f && slot->currentWeight <= 0.0f)
        {
            slot->outputLevel.store (0.0f, std::memory_order_release);
            continue;
        }
        slot->work.clear (0, samples);
        for (int ch = 0; ch < channels; ++ch) slot->work.copyFrom (ch, 0, buffer, ch, 0, samples);
        juce::dsp::AudioBlock<float> block (slot->work);
        auto activeBlock = block.getSubBlock (0, static_cast<std::size_t> (samples));
        juce::dsp::ProcessContextReplacing<float> context (activeBlock);
        slot->convolver.process (context);
        slot->spatialDelay.process (slot->work, samples);
        auto* const* source = slot->work.getArrayOfWritePointers();
        auto* const* destination = wetAccumulator.getArrayOfWritePointers();
        auto weight = slot->currentWeight;
        auto pan = slot->currentPan;
        const auto panTarget = slot->targetPan.load (std::memory_order_acquire);
        const auto phaseTarget = slot->invertPhase.load (std::memory_order_acquire) ? -1.0f : 1.0f;
        auto phase = slot->currentPhase;
        auto volume = slot->currentVolume;
        auto lowPassHz = slot->currentLowPassHz;
        auto highPassHz = slot->currentHighPassHz;
        const auto volumeTarget = slot->targetVolume.load (std::memory_order_acquire);
        const auto lowPassTarget = slot->targetLowPassHz.load (std::memory_order_acquire);
        const auto highPassTarget = slot->targetHighPassHz.load (std::memory_order_acquire);
        double levelEnergy = 0.0;
        int levelSamples = 0;
        for (int s = 0; s < samples; ++s) {
            phase += (phaseTarget - phase) * static_cast<float> (smoothingCoefficient);
            volume += (volumeTarget - volume) * static_cast<float> (smoothingCoefficient);
            lowPassHz += (lowPassTarget - lowPassHz) * static_cast<float> (smoothingCoefficient);
            highPassHz += (highPassTarget - highPassHz) * static_cast<float> (smoothingCoefficient);
            weight += (target - weight) * static_cast<float> (smoothingCoefficient);
            pan += (panTarget - pan) * static_cast<float> (smoothingCoefficient);
            const auto panGains = channels > 1 ? stereoBalanceGains (pan)
                                               : std::array<float, 2> { 1.0f, 1.0f };
            const auto lpAlpha = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                * juce::jlimit (500.0f, 20000.0f, lowPassHz) / static_cast<float> (currentSampleRate));
            const auto hpAlpha = std::exp (-2.0f * juce::MathConstants<float>::pi
                * juce::jlimit (0.0f, 2000.0f, highPassHz) / static_cast<float> (currentSampleRate));
            for (int ch = 0; ch < channels; ++ch)
            {
                auto sample = source[ch][s];
                auto& lpState = slot->lowPassState[static_cast<std::size_t> (ch)];
                auto& hpInput = slot->highPassInputState[static_cast<std::size_t> (ch)];
                auto& hpOutput = slot->highPassOutputState[static_cast<std::size_t> (ch)];
                const auto highPassed = highPassHz <= 0.5f ? sample : hpAlpha * (hpOutput + sample - hpInput);
                hpInput = sample;
                hpOutput = highPassed;
                lpState += lpAlpha * (highPassed - lpState);
                source[ch][s] = lpState;
                const auto channelPan = ch == 0 ? panGains[0] : panGains[1];
                const auto contribution = source[ch][s] * channelPan * weight * phase * volume;
                destination[ch][s] += contribution;
                levelEnergy += static_cast<double> (contribution) * contribution;
                ++levelSamples;
            }
        }
        const auto rms = levelSamples > 0
            ? static_cast<float> (std::sqrt (levelEnergy / static_cast<double> (levelSamples))) : 0.0f;
        const auto targetLevel = rms > 1.0e-6f
            ? juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (rms) + 48.0f) / 48.0f)
            : 0.0f;
        // Publish the measured block RMS directly; do not smooth the release.
        slot->outputLevel.store (targetLevel, std::memory_order_release);
        if (std::abs (target - weight) < 1.0e-6f)
            weight = target;
        slot->currentWeight = weight;
        slot->currentPan = std::abs (panTarget - pan) < 1.0e-5f ? panTarget : pan;
        slot->currentPhase = std::abs (phaseTarget - phase) < 1.0e-5f ? phaseTarget : phase;
        slot->currentVolume = volume;
        slot->currentLowPassHz = lowPassHz;
        slot->currentHighPassHz = highPassHz;
    }
    auto wet = currentWet;
    const auto wetTarget = targetWet.load (std::memory_order_acquire);
    auto* const* dry = dryCopy.getArrayOfReadPointers();
    auto* const* processed = wetAccumulator.getArrayOfReadPointers();
    for (int s = 0; s < samples; ++s) {
        wet += (wetTarget - wet) * static_cast<float> (smoothingCoefficient);
        const auto dryGain = 1.0f - wet;
        for (int ch = 0; ch < channels; ++ch) buffer.setSample (ch, s, dry[ch][s] * dryGain + processed[ch][s] * wet);
    }
    if (std::abs (wetTarget - wet) < 1.0e-6f)
        wet = wetTarget;
    currentWet = wet;
}
double ConvolutionEngine::depthToDelayMs (double deltaY, double yUnitsPerMeter, double manualTrimMs) noexcept
{
    if (! std::isfinite (deltaY) || ! std::isfinite (yUnitsPerMeter) || yUnitsPerMeter <= 0.0 || ! std::isfinite (manualTrimMs)) return manualTrimMs;
    return (deltaY / yUnitsPerMeter) / 343.0 * 1000.0 + manualTrimMs;
}
} // namespace cabmicir
