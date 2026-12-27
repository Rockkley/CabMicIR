#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RadialMixer.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float minimumMicGainDb = -60.0f;
constexpr float maximumMicGainDb = 12.0f;
constexpr float maximumManualDelayMs = 20.0f;
constexpr double maximumDepthDelayMs = 30.0;

juce::String micParameterId (int microphoneIndex, const juce::String& suffix)
{
    const auto prefix = microphoneIndex == 0 ? "micA" : "micB";
    return juce::String (prefix) + suffix;
}

void addMicParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout,
                       int microphoneIndex,
                       bool enabledByDefault)
{
    const auto prefix = "Mic ";
    const auto id = [microphoneIndex] (const juce::String& suffix)
    {
        return juce::ParameterID { micParameterId (microphoneIndex, suffix), 1 };
    };

    layout.add (std::make_unique<juce::AudioParameterBool> (
        id ("Enabled"), juce::String (prefix) + "Enabled", enabledByDefault));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        id ("X"), juce::String (prefix) + "X Position", juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f),
        enabledByDefault ? 50.0f : 72.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        id ("Y"), juce::String (prefix) + "Y Position", juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 50.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        id ("DepthCm"), juce::String (prefix) + "Depth", juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        id ("GainDb"), juce::String (prefix) + "Gain", juce::NormalisableRange<float> (minimumMicGainDb, maximumMicGainDb, 0.01f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        id ("Pan"), juce::String (prefix) + "Pan", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        id ("Polarity"), juce::String (prefix) + "Invert Polarity", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        id ("DelayMs"), juce::String (prefix) + "Delay", juce::NormalisableRange<float> (0.0f, maximumManualDelayMs, 0.001f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        id ("UseDepthDelay"), juce::String (prefix) + "Use Depth Delay", true));
}
}

CabMicIRAudioProcessor::CabMicIRAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "CabMicIRState", createParameterLayout())
{
    for (auto& engine : convolutionEngines)
        engine = std::make_unique<cabmicir::ConvolutionEngine>();

    cacheParameterPointers();

    dryWetSmoother.setCurrentAndTargetValue (1.0f);
    outputGainSmoother.setCurrentAndTargetValue (1.0f);
    for (int i = 0; i < microphoneCount; ++i)
    {
        micGainSmoothers[static_cast<std::size_t> (i)].setCurrentAndTargetValue (1.0f);
        micPanSmoothers[static_cast<std::size_t> (i)].setCurrentAndTargetValue (0.0f);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout
CabMicIRAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "dryWet", 1 }, "Dry / Wet",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 100.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGainDb", 1 }, "Output Gain",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "distanceGainEnabled", 1 }, "Distance Controls IR Gain", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "distanceDelayEnabled", 1 }, "Distance Controls IR Delay", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "phaseToleranceDegrees", 1 }, "Phase Alignment Tolerance",
        juce::NormalisableRange<float> (0.0f, 90.0f, 1.0f), 35.0f));
    for (int slot = 0; slot < 8; ++slot)
    {
        const auto prefix = "irSlot" + juce::String (slot + 1);
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { prefix + "Solo", 1 }, "IR " + juce::String (slot + 1) + " Solo", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { prefix + "Mute", 1 }, "IR " + juce::String (slot + 1) + " Mute", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { prefix + "Pan", 1 }, "IR " + juce::String (slot + 1) + " Pan",
            juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { prefix + "Phase", 1 }, "IR " + juce::String (slot + 1) + " Invert Phase", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { prefix + "VolumeDb", 1 }, "IR " + juce::String (slot + 1) + " Volume",
            juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { prefix + "LowPassHz", 1 }, "IR " + juce::String (slot + 1) + " Low-pass",
            juce::NormalisableRange<float> (500.0f, 20000.0f, 1.0f, 0.35f), 20000.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { prefix + "HighPassHz", 1 }, "IR " + juce::String (slot + 1) + " High-pass",
            juce::NormalisableRange<float> (0.0f, 2000.0f, 1.0f, 0.35f), 0.0f));
    }

    juce::StringArray microphoneModels;
    microphoneModels.add ("Auto — from IR filename");
    microphoneModels.add ("Dynamic — pencil");
    microphoneModels.add ("Dynamic — ball grille");
    microphoneModels.add ("Condenser — large diaphragm");
    microphoneModels.add ("Condenser — pencil");
    microphoneModels.add ("Ribbon — rectangular");
    microphoneModels.add ("Vintage broadcast");
    microphoneModels.add ("Unknown");

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "micModel", 1 }, "Microphone Model", microphoneModels, 0));

    addMicParameters (layout, 0, true);
    return layout;
}

void CabMicIRAudioProcessor::cacheParameterPointers()
{
    bypassParameter = parameters.getRawParameterValue ("bypass");
    dryWetParameter = parameters.getRawParameterValue ("dryWet");
    outputGainParameter = parameters.getRawParameterValue ("outputGainDb");
    distanceGainEnabledParameter = parameters.getRawParameterValue ("distanceGainEnabled");
    distanceDelayEnabledParameter = parameters.getRawParameterValue ("distanceDelayEnabled");
    for (int slot = 0; slot < 8; ++slot)
    {
        const auto prefix = "irSlot" + juce::String (slot + 1);
        irSlotSoloParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "Solo");
        irSlotMuteParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "Mute");
        irSlotPanParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "Pan");
        irSlotPhaseParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "Phase");
        irSlotVolumeParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "VolumeDb");
        irSlotLowPassParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "LowPassHz");
        irSlotHighPassParameters[static_cast<std::size_t> (slot)] = parameters.getRawParameterValue (prefix + "HighPassHz");
    }

    for (int i = 0; i < microphoneCount; ++i)
    {
        auto& cache = micParameterPointers[static_cast<std::size_t> (i)];
        cache.enabled = parameters.getRawParameterValue (micParameterId (i, "Enabled"));
        cache.x = parameters.getRawParameterValue (micParameterId (i, "X"));
        cache.y = parameters.getRawParameterValue (micParameterId (i, "Y"));
        cache.depthCm = parameters.getRawParameterValue (micParameterId (i, "DepthCm"));
        cache.gainDb = parameters.getRawParameterValue (micParameterId (i, "GainDb"));
        cache.pan = parameters.getRawParameterValue (micParameterId (i, "Pan"));
        cache.polarity = parameters.getRawParameterValue (micParameterId (i, "Polarity"));
        cache.delayMs = parameters.getRawParameterValue (micParameterId (i, "DelayMs"));
        cache.useDepthDelay = parameters.getRawParameterValue (micParameterId (i, "UseDepthDelay"));
    }
}

float CabMicIRAudioProcessor::readParameter (const std::atomic<float>* parameter, float fallback) noexcept
{
    return parameter != nullptr ? parameter->load (std::memory_order_relaxed) : fallback;
}

void CabMicIRAudioProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    audioPrepared.store (false, std::memory_order_release);
    currentSampleRate = std::max (1.0, sampleRate);
    maximumBlockSize = std::max (1, maximumExpectedSamplesPerBlock);
    preparedInputChannels = juce::jlimit (1, 2, getTotalNumInputChannels());
    preparedOutputChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());

    dryScratchBuffer.setSize (preparedOutputChannels, maximumBlockSize, false, false, true);
    wetScratchBuffer.setSize (preparedOutputChannels, maximumBlockSize, false, false, true);
    doublePrecisionScratch.setSize (preparedOutputChannels, maximumBlockSize, false, false, true);

    {
        const std::lock_guard<std::mutex> lock (impulseResponseMutex);
        for (int i = 0; i < microphoneCount; ++i)
        {
            const auto index = static_cast<std::size_t> (i);
            micScratchBuffers[index].setSize (preparedOutputChannels, maximumBlockSize, false, false, true);
            convolutionEngines[index]->prepare (currentSampleRate, maximumBlockSize, preparedOutputChannels, 50.0);
            convolutionEngines[index]->setDryWet (1.0f);
            fractionalDelays[index].prepare (currentSampleRate, preparedOutputChannels,
                                             maximumDepthDelayMs + maximumManualDelayMs, 20.0);

            const auto& cachedResponses = loadedImpulseResponses[index];
            const auto restored = ! cachedResponses.empty()
                && convolutionEngines[index]->setImpulseResponses (cachedResponses);
            for (std::size_t slot = 0; slot < activeIRSlotIndices[index].size(); ++slot)
            {
                activeIRSlotIndices[index][slot].store (
                    slot < savedIRSlotIndices[index].size() ? savedIRSlotIndices[index][slot] : static_cast<int> (slot),
                    std::memory_order_release);
                activeIRSlotAngles[index][slot].store (
                    slot < savedIRFileAngles[index].size() ? savedIRFileAngles[index][slot]
                        : -90.0f + 45.0f * static_cast<float> (slot),
                    std::memory_order_release);
            }
            activeIRResponseCounts[index].store (restored ? static_cast<int> (cachedResponses.size()) : 0,
                                                 std::memory_order_release);
            micHasIR[index].store (restored, std::memory_order_release);
            micDelayResetRequested[index].store (true, std::memory_order_release);
            micEngineResetRequested[index].store (false, std::memory_order_release);
        }
    }

    const auto rampSeconds = 0.02;
    dryWetSmoother.reset (currentSampleRate, rampSeconds);
    outputGainSmoother.reset (currentSampleRate, rampSeconds);
    dryWetSmoother.setCurrentAndTargetValue (readParameter (dryWetParameter, 100.0f) * 0.01f);
    outputGainSmoother.setCurrentAndTargetValue (
        juce::Decibels::decibelsToGain (readParameter (outputGainParameter, 0.0f)));

    for (int i = 0; i < microphoneCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        const auto& cache = micParameterPointers[index];
        auto& gain = micGainSmoothers[index];
        auto& pan = micPanSmoothers[index];
        const auto polarity = readParameter (cache.polarity, 0.0f) >= 0.5f ? -1.0f : 1.0f;
        gain.reset (currentSampleRate, rampSeconds);
        pan.reset (currentSampleRate, rampSeconds);
        gain.setCurrentAndTargetValue (
            juce::Decibels::decibelsToGain (readParameter (cache.gainDb, 0.0f)) * polarity);
        pan.setCurrentAndTargetValue (juce::jlimit (-1.0f, 1.0f, readParameter (cache.pan, 0.0f)));
    }

    audioPrepared.store (true, std::memory_order_release);
}

void CabMicIRAudioProcessor::releaseResources()
{
    audioPrepared.store (false, std::memory_order_release);
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    for (int i = 0; i < microphoneCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        for (auto& pending : pendingIRSets[index])
            pending.state.store (0, std::memory_order_release);
        convolutionEngines[index]->reset();
        fractionalDelays[index].reset();
        micWasActiveOnAudioThread[index] = false;
        wasBypassedOnAudioThread = false;
    }
}

bool CabMicIRAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto inputChannels = layouts.getMainInputChannelSet();
    const auto outputChannels = layouts.getMainOutputChannelSet();

    // Guitar cabinets commonly receive mono guitar input and produce stereo output.
    if (inputChannels == juce::AudioChannelSet::mono())
        return outputChannels == juce::AudioChannelSet::mono()
            || outputChannels == juce::AudioChannelSet::stereo();

    return inputChannels == juce::AudioChannelSet::stereo()
        && outputChannels == juce::AudioChannelSet::stereo();
}

bool CabMicIRAudioProcessor::queuePreparedIRSet (
    std::size_t microphoneIndex,
    const std::vector<cabmicir::WeightedImpulseResponse>& responses)
{
    if (microphoneIndex >= microphoneCount)
        return false;

    auto& slots = pendingIRSets[microphoneIndex];
    PendingIRSet* destination = nullptr;

    // Prefer an unused slot. If both are occupied by a ready-but-not-yet-consumed
    // command, replace the older pending command with the newest user choice.
    for (auto& slot : slots)
    {
        int expected = 0;
        if (slot.state.compare_exchange_strong (expected, 1, std::memory_order_acq_rel))
        {
            destination = &slot;
            break;
        }
    }
    if (destination == nullptr)
    {
        for (auto& slot : slots)
        {
            int expected = 2;
            if (slot.state.compare_exchange_strong (expected, 1, std::memory_order_acq_rel))
            {
                destination = &slot;
                break;
            }
        }
    }
    if (destination == nullptr)
        return false;

    if (! cabmicir::ConvolutionEngine::prepareImpulseResponseSet (responses, destination->prepared))
    {
        destination->state.store (0, std::memory_order_release);
        return false;
    }

    destination->slotIndices.fill (-1);
    destination->slotAngles.fill (0.0f);
    const auto& savedSlots = savedIRSlotIndices[microphoneIndex];
    const auto& savedAngles = savedIRFileAngles[microphoneIndex];
    for (std::size_t i = 0; i < destination->prepared.count; ++i)
    {
        destination->slotIndices[i] = i < savedSlots.size()
            ? savedSlots[i] : static_cast<int> (i);
        const auto slot = destination->slotIndices[i];
        if (slot >= 0 && slot < 8 && static_cast<std::size_t> (slot) < savedAngles.size())
            destination->slotAngles[i] = savedAngles[static_cast<std::size_t> (slot)];
        else if (slot >= 0 && slot < 8)
            destination->slotAngles[i] = -90.0f + 45.0f * static_cast<float> (slot);
    }

    destination->generation = nextIRSetGeneration.fetch_add (1, std::memory_order_relaxed);
    requestedIRGenerations[microphoneIndex].store (destination->generation, std::memory_order_release);
    destination->state.store (2, std::memory_order_release);
    return true;
}

void CabMicIRAudioProcessor::applyPendingIRSet (std::size_t microphoneIndex) noexcept
{
    if (microphoneIndex >= microphoneCount)
        return;

    auto& slots = pendingIRSets[microphoneIndex];
    PendingIRSet* newest = nullptr;

    // Claim ready commands before inspecting their payload. Once state == 3,
    // the control thread cannot replace or modify the command.
    for (auto& slot : slots)
    {
        int ready = 2;
        if (! slot.state.compare_exchange_strong (ready, 3, std::memory_order_acq_rel))
            continue;

        if (newest == nullptr || slot.generation > newest->generation)
        {
            if (newest != nullptr)
                newest->state.store (0, std::memory_order_release);
            newest = &slot;
        }
        else
        {
            slot.state.store (0, std::memory_order_release);
        }
    }

    if (newest == nullptr)
        return;

    const auto generation = newest->generation;
    if (generation != requestedIRGenerations[microphoneIndex].load (std::memory_order_acquire))
    {
        newest->state.store (0, std::memory_order_release);
        return;
    }

    const auto count = newest->prepared.count;
    convolutionEngines[microphoneIndex]->setPreparedImpulseResponses (newest->prepared);
    for (std::size_t i = 0; i < activeIRSlotIndices[microphoneIndex].size(); ++i)
    {
        activeIRSlotIndices[microphoneIndex][i].store (newest->slotIndices[i], std::memory_order_release);
        activeIRSlotAngles[microphoneIndex][i].store (newest->slotAngles[i], std::memory_order_release);
    }

    activeIRResponseCounts[microphoneIndex].store (static_cast<int> (count), std::memory_order_release);
    micHasIR[microphoneIndex].store (count > 0, std::memory_order_release);
    if (generation != requestedIRGenerations[microphoneIndex].load (std::memory_order_acquire))
    {
        activeIRResponseCounts[microphoneIndex].store (0, std::memory_order_release);
        micHasIR[microphoneIndex].store (false, std::memory_order_release);
    }
    micDelayResetRequested[microphoneIndex].store (true, std::memory_order_release);
    micEngineResetRequested[microphoneIndex].store (count == 0, std::memory_order_release);
    newest->state.store (0, std::memory_order_release);
}

bool CabMicIRAudioProcessor::setMicImpulseResponses (
    int microphoneIndex, const std::vector<cabmicir::WeightedImpulseResponse>& responses)
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return false;

    const auto index = static_cast<std::size_t> (microphoneIndex);
    if (responses.empty())
    {
        clearMicImpulseResponses (microphoneIndex);
        return true;
    }

    if (responses.size() > cabmicir::ConvolutionEngine::maximumSimultaneousIRs)
        return false;

    double totalWeight = 0.0;
    for (const auto& response : responses)
    {
        if (! std::isfinite (response.weight) || response.weight < 0.0f
            || ! std::isfinite (response.sampleRate) || response.sampleRate <= 0.0
            || response.audio.getNumSamples() <= 0
            || response.audio.getNumChannels() < 1 || response.audio.getNumChannels() > 2)
            return false;
        totalWeight += response.weight;
    }
    if (! std::isfinite (totalWeight) || totalWeight <= 0.0)
        return false;

    std::vector<cabmicir::WeightedImpulseResponse> cached;
    cached.reserve (responses.size());
    for (const auto& response : responses)
    {
        cabmicir::WeightedImpulseResponse copy;
        copy.sampleRate = response.sampleRate;
        copy.weight = response.weight;
        copy.id = response.id;
        copy.audio.setSize (response.audio.getNumChannels(), response.audio.getNumSamples());
        for (int channel = 0; channel < response.audio.getNumChannels(); ++channel)
            copy.audio.copyFrom (channel, 0, response.audio, channel, 0, response.audio.getNumSamples());
        cached.push_back (std::move (copy));
    }

    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    if (audioPrepared.load (std::memory_order_acquire))
    {
        if (! queuePreparedIRSet (index, cached))
            return false;
        loadedImpulseResponses[index] = std::move (cached);
        return true;
    }

    // Before playback starts, it is safe to prepare the engine directly. The
    // host will call prepareToPlay() before the first audio callback.
    const auto success = convolutionEngines[index]->setImpulseResponses (cached);
    if (success)
    {
        loadedImpulseResponses[index] = std::move (cached);
        for (std::size_t i = 0; i < activeIRSlotIndices[index].size(); ++i)
        {
            activeIRSlotIndices[index][i].store (
                i < savedIRSlotIndices[index].size() ? savedIRSlotIndices[index][i] : static_cast<int> (i),
                std::memory_order_release);
            activeIRSlotAngles[index][i].store (
                i < savedIRFileAngles[index].size() ? savedIRFileAngles[index][i]
                    : -90.0f + 45.0f * static_cast<float> (i),
                std::memory_order_release);
        }
        activeIRResponseCounts[index].store (static_cast<int> (loadedImpulseResponses[index].size()),
                                             std::memory_order_release);
        micDelayResetRequested[index].store (true, std::memory_order_release);
        micHasIR[index].store (true, std::memory_order_release);
    }
    return success;
}

void CabMicIRAudioProcessor::clearMicImpulseResponses (int microphoneIndex) noexcept
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return;

    const auto index = static_cast<std::size_t> (microphoneIndex);
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    micHasIR[index].store (false, std::memory_order_release);
    activeIRResponseCounts[index].store (0, std::memory_order_release);
    loadedImpulseResponses[index].clear();
    savedIRFilePaths[index].clear();
    savedIRSlotIndices[index].clear();
    savedIRFileAngles[index].clear();
    for (auto& slot : activeIRSlotIndices[index])
        slot.store (-1, std::memory_order_release);

    if (audioPrepared.load (std::memory_order_acquire))
    {
        // Queue an empty set. Convolution objects are only touched by the audio
        // thread while the host is running.
        const std::vector<cabmicir::WeightedImpulseResponse> empty;
        if (! queuePreparedIRSet (index, empty))
            requestedIRGenerations[index].store (nextIRSetGeneration.fetch_add (1, std::memory_order_relaxed),
                                                 std::memory_order_release);
    }
    else
    {
        convolutionEngines[index]->clearImpulseResponses();
    }

    micDelayResetRequested[index].store (true, std::memory_order_release);
    micEngineResetRequested[index].store (true, std::memory_order_release);
}

bool CabMicIRAudioProcessor::hasMicImpulseResponses (int microphoneIndex) const noexcept
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return false;
    return micHasIR[static_cast<std::size_t> (microphoneIndex)].load (std::memory_order_acquire);
}

float CabMicIRAudioProcessor::getIRSlotLevel (int slot) const noexcept
{
    return slot >= 0 && slot < 8
        ? irSlotLevels[static_cast<std::size_t> (slot)].load (std::memory_order_acquire)
        : 0.0f;
}

void CabMicIRAudioProcessor::setMicImpulseResponseWeights (int microphoneIndex, const std::vector<float>& weights)
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return;

    const auto index = static_cast<std::size_t> (microphoneIndex);
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);

    // Keep the last user-selected blend in the cached IR descriptors. prepareToPlay()
    // rebuilds the convolution engines on a sample-rate / bus-layout change, and must
    // restore the current spatial blend rather than reverting to equal weights.
    auto& cachedResponses = loadedImpulseResponses[index];
    for (std::size_t i = 0; i < cachedResponses.size(); ++i)
    {
        const auto valid = i < weights.size() && std::isfinite (weights[i]) && weights[i] > 0.0f;
        cachedResponses[i].weight = valid ? weights[i] : 0.0f;
    }

    convolutionEngines[index]->setTargetWeights (weights);
}

void CabMicIRAudioProcessor::setMicIRFilePaths (int microphoneIndex, const std::vector<juce::String>& paths)
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return;
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    savedIRFilePaths[static_cast<std::size_t> (microphoneIndex)] = paths;
}

std::vector<juce::String> CabMicIRAudioProcessor::getMicIRFilePaths (int microphoneIndex) const
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return {};
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    return savedIRFilePaths[static_cast<std::size_t> (microphoneIndex)];
}

std::vector<cabmicir::WeightedImpulseResponse>
CabMicIRAudioProcessor::getMicImpulseResponses (int microphoneIndex) const
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return {};
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    return loadedImpulseResponses[static_cast<std::size_t> (microphoneIndex)];
}

std::vector<int> CabMicIRAudioProcessor::getMicIRSlotIndices (int microphoneIndex) const
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return {};
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    return savedIRSlotIndices[static_cast<std::size_t> (microphoneIndex)];
}

void CabMicIRAudioProcessor::setMicIRFileAngles (int microphoneIndex, const std::vector<float>& angles)
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return;
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    auto& stored = savedIRFileAngles[static_cast<std::size_t> (microphoneIndex)];
    stored.clear();
    stored.reserve (angles.size());
    for (std::size_t i = 0; i < angles.size(); ++i)
    {
        const auto angle = angles[i];
        const auto safeAngle = std::isfinite (angle) ? std::fmod (angle + 3600.0f, 360.0f) : 0.0f;
        stored.push_back (safeAngle);
        if (i < activeIRSlotAngles[static_cast<std::size_t> (microphoneIndex)].size())
            activeIRSlotAngles[static_cast<std::size_t> (microphoneIndex)][i].store (safeAngle, std::memory_order_release);
    }
}

std::vector<float> CabMicIRAudioProcessor::getMicIRFileAngles (int microphoneIndex) const
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return {};
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    return savedIRFileAngles[static_cast<std::size_t> (microphoneIndex)];
}

void CabMicIRAudioProcessor::setMicIRSlotIndices (int microphoneIndex, const std::vector<int>& slotIndices)
{
    if (microphoneIndex < 0 || microphoneIndex >= microphoneCount)
        return;
    const auto index = static_cast<std::size_t> (microphoneIndex);
    const std::lock_guard<std::mutex> lock (impulseResponseMutex);
    savedIRSlotIndices[index] = slotIndices;
}

void CabMicIRAudioProcessor::processFloatChunk (juce::AudioBuffer<float>& buffer,
                                                int startSample, int numSamples) noexcept
{
    for (std::size_t i = 0; i < microphoneCount; ++i)
        applyPendingIRSet (i);

    // Publish one complete meter snapshot after processing. Clearing the atomics
    // at block start exposed a transient all-zero frame to the editor.
    std::array<float, 8> completedSlotLevels {};
    const auto publishSlotLevels = [this, &completedSlotLevels]() noexcept
    {
        for (std::size_t slot = 0; slot < completedSlotLevels.size(); ++slot)
            irSlotLevels[slot].store (completedSlotLevels[slot], std::memory_order_release);
    };

    const auto isBypassed = readParameter (bypassParameter, 0.0f) >= 0.5f;
    if (isBypassed)
    {
        if (! wasBypassedOnAudioThread)
        {
            for (int i = 0; i < microphoneCount; ++i)
            {
                const auto index = static_cast<std::size_t> (i);
                convolutionEngines[index]->reset();
                fractionalDelays[index].reset();
                micWasActiveOnAudioThread[index] = false;
            }
        }
        wasBypassedOnAudioThread = true;
        publishSlotLevels();
        return;
    }
    wasBypassedOnAudioThread = false;

    // Recalculate the per-IR spatial controls from APVTS on the audio thread.
    // This keeps distance gain/delay, Solo and Mute active even with the editor closed.
    cabmicir::RadialMixer::Settings spatialSettings;
    spatialSettings.distanceControlsGain = readParameter (distanceGainEnabledParameter, 1.0f) >= 0.5f;
    spatialSettings.distanceControlsDelay = readParameter (distanceDelayEnabledParameter, 1.0f) >= 0.5f;
    spatialSettings.maximumDelayMs = 12.0;
    spatialSettings.minimumGainAtCentre = 0.20;

    for (int microphoneIndex = 0; microphoneIndex < microphoneCount; ++microphoneIndex)
    {
        const auto index = static_cast<std::size_t> (microphoneIndex);
        const auto responseCount = static_cast<std::size_t> (juce::jlimit (0, 8, activeIRResponseCounts[index].load (std::memory_order_acquire)));
        const auto micX = readParameter (micParameterPointers[index].x,
                                         microphoneIndex == 0 ? 50.0f : 72.0f);
        const auto micY = readParameter (micParameterPointers[index].y, 50.0f);
        lastRadialMicX[index] = micX;
        lastRadialMicY[index] = micY;

        std::array<float, cabmicir::ConvolutionEngine::maximumSimultaneousIRs> weights {};
        if (responseCount == 0)
        {
            convolutionEngines[index]->setTargetWeights (weights, 0);
            continue;
        }

        const auto count = std::min (responseCount, weights.size());
        std::array<cabmicir::RadialMixer::IRControl, cabmicir::RadialMixer::maximumIRs> controls {};
        for (std::size_t responseIndex = 0; responseIndex < count; ++responseIndex)
        {
            const auto slot = activeIRSlotIndices[index][responseIndex].load (std::memory_order_acquire);
            if (slot < 0 || slot >= 8) continue;

            const auto defaultAngle = -90.0 + 45.0 * static_cast<double> (slot);
            const auto angle = slot >= 0 && slot < 8 ? static_cast<double> (activeIRSlotAngles[index][static_cast<std::size_t> (slot)].load (std::memory_order_acquire)) : defaultAngle;
            controls[responseIndex].angleDegrees = angle;
            controls[responseIndex].loaded = true;
            controls[responseIndex].solo = readParameter (
                irSlotSoloParameters[static_cast<std::size_t> (slot)], 0.0f) >= 0.5f;
            controls[responseIndex].muted = readParameter (
                irSlotMuteParameters[static_cast<std::size_t> (slot)], 0.0f) >= 0.5f;
        }

        // The UI and RadialMixer now use the full unit-radius field.
        // Retaining the legacy 0.78 multiplier here compressed every DSP
        // position toward the centre and prevented the mic reaching the rim.
        const auto microphonePoint = cabmicir::RadialMixer::Point {
            static_cast<double> (micX) / 50.0 - 1.0,
            static_cast<double> (micY) / 50.0 - 1.0
        };
        const auto spatialResults = cabmicir::RadialMixer::calculate (
            microphonePoint, controls, spatialSettings);

        const auto audibleWeights = cabmicir::RadialMixer::equalAudibleWeights (controls, spatialResults);
        for (std::size_t responseIndex = 0; responseIndex < count; ++responseIndex)
        {
            const auto& result = spatialResults[responseIndex];
            const auto slot = activeIRSlotIndices[index][responseIndex].load (std::memory_order_acquire);
            const auto irPan = slot >= 0 && slot < 8
                ? readParameter (irSlotPanParameters[static_cast<std::size_t> (slot)], 0.0f)
                : 0.0f;
            const auto slotIndex = static_cast<std::size_t> (juce::jlimit (0, 7, slot));
            const auto invertPhase = slot >= 0 && slot < 8
                && readParameter (irSlotPhaseParameters[slotIndex], 0.0f) >= 0.5f;
            const auto volumeDb = readParameter (irSlotVolumeParameters[slotIndex], 0.0f);
            const auto volumeGain = juce::Decibels::decibelsToGain (volumeDb);
            const auto lowPassHz = readParameter (irSlotLowPassParameters[slotIndex], 20000.0f);
            const auto highPassHz = readParameter (irSlotHighPassParameters[slotIndex], 0.0f);
            weights[responseIndex] = audibleWeights[responseIndex];
            convolutionEngines[index]->setTargetSlotMix (
                responseIndex, result.gain, result.delayMs, irPan, invertPhase,
                volumeGain, lowPassHz, highPassHz);
        }

        convolutionEngines[index]->setTargetWeights (weights, count);
}

    std::array<bool, microphoneCount> activeMics {};
    bool anyActiveMic = false;
    for (int i = 0; i < microphoneCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        const auto engineResetRequested = micEngineResetRequested[index].exchange (false, std::memory_order_acq_rel);
        if (engineResetRequested)
            convolutionEngines[index]->reset();
        const auto& cache = micParameterPointers[index];
        activeMics[index] = readParameter (cache.enabled, i == 0 ? 1.0f : 0.0f) >= 0.5f
            && micHasIR[index].load (std::memory_order_acquire);
        if (micWasActiveOnAudioThread[index] && ! activeMics[index])
        {
            if (! engineResetRequested)
                convolutionEngines[index]->reset();
            fractionalDelays[index].reset();
        }
        micWasActiveOnAudioThread[index] = activeMics[index];
        anyActiveMic = anyActiveMic || activeMics[index];

        const auto gainDb = readParameter (cache.gainDb, 0.0f);
        const auto polarity = readParameter (cache.polarity, 0.0f) >= 0.5f ? -1.0f : 1.0f;
        micGainSmoothers[index].setTargetValue (juce::Decibels::decibelsToGain (gainDb) * polarity);
        micPanSmoothers[index].setTargetValue (juce::jlimit (-1.0f, 1.0f, readParameter (cache.pan, 0.0f)));
    }

    // Until an IR is assigned, the plugin remains a transparent pass-through.
    if (! anyActiveMic)
    {
        publishSlotLevels();
        return;
    }

    for (int channel = 0; channel < preparedOutputChannels; ++channel)
        dryScratchBuffer.copyFrom (channel, 0, buffer, channel, startSample, numSamples);

    wetScratchBuffer.clear (0, numSamples);

    for (int i = 0; i < microphoneCount; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        auto& micBuffer = micScratchBuffers[index];
        if (! activeMics[index])
        {
            micGainSmoothers[index].skip (numSamples);
            micPanSmoothers[index].skip (numSamples);
            continue;
        }

        for (int channel = 0; channel < preparedOutputChannels; ++channel)
            micBuffer.copyFrom (channel, 0, buffer, channel, startSample, numSamples);

        convolutionEngines[index]->process (micBuffer, numSamples);

        // Publish the independent post-convolution/post-distance-gain/post-delay
        // contribution for each original IR slot, not the radial blend coefficient.
        const auto meterCount = static_cast<std::size_t> (juce::jlimit (0, 8, activeIRResponseCounts[index].load (std::memory_order_acquire)));
        for (std::size_t responseIndex = 0; responseIndex < meterCount; ++responseIndex)
        {
            const auto slot = activeIRSlotIndices[index][responseIndex].load (std::memory_order_acquire);
            if (slot >= 0 && slot < 8)
            {
                // Several microphone engines can contribute to the same IR slot.
                // Keep the strongest current contribution instead of letting a
                // later, quieter engine overwrite a valid non-zero meter reading.
                const auto measuredLevel = convolutionEngines[index]->getSlotLevel (responseIndex);
                auto& completedLevel = completedSlotLevels[static_cast<std::size_t> (slot)];
                completedLevel = std::max (completedLevel, measuredLevel);
            }
        }

        if (micDelayResetRequested[index].exchange (false, std::memory_order_acq_rel))
            fractionalDelays[index].reset();

        const auto& cache = micParameterPointers[index];
        const auto manualDelayMs = static_cast<double> (readParameter (cache.delayMs, 0.0f));
        double targetDelayMs = manualDelayMs;
        if (readParameter (cache.useDepthDelay, 1.0f) >= 0.5f)
        {
            const auto depthCm = static_cast<double> (readParameter (cache.depthCm, 0.0f));
            targetDelayMs = cabmicir::ConvolutionEngine::depthToDelayMs (depthCm, 100.0, manualDelayMs);
        }
        fractionalDelays[index].setDelayMs (targetDelayMs);
        fractionalDelays[index].process (micBuffer, numSamples);

        for (int sample = 0; sample < numSamples; ++sample)
        {
            const auto gain = micGainSmoothers[index].getNextValue();
            const auto pan = micPanSmoothers[index].getNextValue();

            if (preparedOutputChannels == 1)
            {
                wetScratchBuffer.addSample (0, sample, micBuffer.getSample (0, sample) * gain);
            }
            else if (preparedInputChannels == 1)
            {
                const auto angle = (static_cast<double> (pan) + 1.0) * juce::MathConstants<double>::pi * 0.25;
                const auto leftGain = static_cast<float> (std::cos (angle));
                const auto rightGain = static_cast<float> (std::sin (angle));
                wetScratchBuffer.addSample (0, sample, micBuffer.getSample (0, sample) * gain * leftGain);
                wetScratchBuffer.addSample (1, sample, micBuffer.getSample (1, sample) * gain * rightGain);
            }
            else
            {
                const auto leftBalance = pan > 0.0f
                    ? std::cos (pan * juce::MathConstants<float>::halfPi) : 1.0f;
                const auto rightBalance = pan < 0.0f
                    ? std::cos (-pan * juce::MathConstants<float>::halfPi) : 1.0f;
                wetScratchBuffer.addSample (0, sample, micBuffer.getSample (0, sample) * gain * leftBalance);
                wetScratchBuffer.addSample (1, sample, micBuffer.getSample (1, sample) * gain * rightBalance);
            }
        }
    }

    const auto dryWetTarget = juce::jlimit (0.0f, 1.0f, readParameter (dryWetParameter, 100.0f) * 0.01f);
    const auto outputGainTarget = juce::Decibels::decibelsToGain (readParameter (outputGainParameter, 0.0f));
    dryWetSmoother.setTargetValue (dryWetTarget);
    outputGainSmoother.setTargetValue (outputGainTarget);

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const auto mix = dryWetSmoother.getNextValue();
        const auto dryGain = std::cos (mix * juce::MathConstants<float>::halfPi);
        const auto wetGain = std::sin (mix * juce::MathConstants<float>::halfPi);
        const auto outputGain = outputGainSmoother.getNextValue();
        for (int channel = 0; channel < preparedOutputChannels; ++channel)
        {
            const auto dry = dryScratchBuffer.getSample (channel, sample);
            const auto wet = wetScratchBuffer.getSample (channel, sample);
            buffer.setSample (channel, startSample + sample, (dry * dryGain + wet * wetGain) * outputGain);
        }
    }

    publishSlotLevels();
}

void CabMicIRAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();

    // JUCE represents mono-in/stereo-out as a two-channel process buffer. Populate
    // the output-only channel from the mono input before running either DSP path.
    if (preparedInputChannels == 1 && preparedOutputChannels == 2 && buffer.getNumChannels() >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    for (int offset = 0; offset < numSamples; offset += maximumBlockSize)
        processFloatChunk (buffer, offset, std::min (maximumBlockSize, numSamples - offset));
}

void CabMicIRAudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();
    const auto availableChannels = std::min (buffer.getNumChannels(), preparedOutputChannels);

    for (int offset = 0; offset < numSamples; offset += maximumBlockSize)
    {
        const auto blockSamples = std::min (maximumBlockSize, numSamples - offset);
        for (int channel = 0; channel < availableChannels; ++channel)
        {
            const auto sourceChannel = preparedInputChannels == 1 ? 0 : channel;
            for (int sample = 0; sample < blockSamples; ++sample)
                doublePrecisionScratch.setSample (channel, sample,
                    static_cast<float> (buffer.getSample (sourceChannel, offset + sample)));
        }

        if (preparedInputChannels == 1 && preparedOutputChannels == 2)
            doublePrecisionScratch.copyFrom (1, 0, doublePrecisionScratch, 0, 0, blockSamples);

        processFloatChunk (doublePrecisionScratch, 0, blockSamples);

        for (int channel = 0; channel < availableChannels; ++channel)
            for (int sample = 0; sample < blockSamples; ++sample)
                buffer.setSample (channel, offset + sample,
                    static_cast<double> (doublePrecisionScratch.getSample (channel, sample)));
    }
}

juce::AudioProcessorEditor* CabMicIRAudioProcessor::createEditor()
{
    return new CabMicIRAudioProcessorEditor (*this);
}

void CabMicIRAudioProcessor::getStateInformation (juce::MemoryBlock& destinationData)
{
    auto state = parameters.copyState();
    state.setProperty ("stateVersion", currentStateVersion + 1, nullptr);
    const auto oldPathState = state.getChildWithName ("IRFilePaths");
    if (oldPathState.isValid()) state.removeChild (oldPathState, nullptr);
    {
        const std::lock_guard<std::mutex> lock (impulseResponseMutex);
        juce::ValueTree pathState ("IRFilePaths");
        for (int mic = 0; mic < microphoneCount; ++mic)
        {
            juce::ValueTree micNode (mic == 0 ? "MicA" : "MicB");
            const auto& paths = savedIRFilePaths[static_cast<std::size_t> (mic)];
            const auto& angles = savedIRFileAngles[static_cast<std::size_t> (mic)];
            for (std::size_t i = 0; i < paths.size(); ++i)
            {
                juce::ValueTree fileNode ("File");
                fileNode.setProperty ("path", paths[i], nullptr);
                if (i < angles.size())
                    fileNode.setProperty ("angleDeg", angles[i], nullptr);
                micNode.addChild (fileNode, -1, nullptr);
            }
            pathState.addChild (micNode, -1, nullptr);
        }
        state.addChild (pathState, -1, nullptr);
    }
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destinationData);
}

void CabMicIRAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (parameters.state.getType().toString()))
        {
            auto restoredState = juce::ValueTree::fromXml (*xml);
            if (restoredState.isValid())
            {
                const auto pathState = restoredState.getChildWithName ("IRFilePaths");
                std::array<std::vector<juce::String>, microphoneCount> restoredPaths;
                std::array<std::vector<float>, microphoneCount> restoredAngles;
                for (int mic = 0; mic < microphoneCount; ++mic)
                {
                    const auto micNode = pathState.getChildWithName (mic == 0 ? "MicA" : "MicB");
                    for (int child = 0; child < micNode.getNumChildren(); ++child)
                    {
                        const auto fileNode = micNode.getChild (child);
                        const auto path = fileNode.getProperty ("path").toString();
                        if (path.isNotEmpty())
                        {
                            restoredPaths[static_cast<std::size_t> (mic)].push_back (path);
                            const auto defaultAngle = -90.0f + 45.0f * static_cast<float> (child);
                            const auto angle = static_cast<float> (fileNode.getProperty ("angleDeg", defaultAngle));
                            restoredAngles[static_cast<std::size_t> (mic)].push_back (
                                std::isfinite (angle) ? angle : defaultAngle);
                        }
                    }
                }
                // Keep file metadata out of APVTS's parameter tree; it is serialized
                // alongside the parameter tree as a separate, versioned extension.
                if (pathState.isValid()) restoredState.removeChild (pathState, nullptr);
                parameters.replaceState (restoredState);

                // Restore decoded audio in the processor, not in the editor. Hosts
                // commonly render a project before creating its plug-in window.
                // Keep decoded buffers resident so reopening the editor never
                // depends on the original files still being present.
                juce::AudioFormatManager formatManager;
                formatManager.registerBasicFormats();
                std::vector<cabmicir::WeightedImpulseResponse> restoredResponses;
                std::vector<int> restoredSlotIndices;
                for (int slot = 0; slot < 8; ++slot)
                {
                    const auto micIndex = static_cast<std::size_t> (0);
                    if (static_cast<std::size_t> (slot) >= restoredPaths[micIndex].size())
                        break;
                    const juce::File file (restoredPaths[micIndex][static_cast<std::size_t> (slot)]);
                    if (! file.existsAsFile() || ! file.hasFileExtension (".wav"))
                        continue;

                    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
                    if (reader == nullptr || reader->lengthInSamples <= 0
                        || ! std::isfinite (reader->sampleRate)
                        || reader->lengthInSamples > reader->sampleRate * 30.0)
                        continue;

                    const auto channels = static_cast<int> (
                        juce::jlimit (1, 2, static_cast<int> (reader->numChannels)));
                    cabmicir::WeightedImpulseResponse response;
                    response.sampleRate = reader->sampleRate;
                    response.weight = 1.0f;
                    response.id = file.getFileName();
                    response.audio.setSize (channels, static_cast<int> (reader->lengthInSamples));
                    if (! reader->read (&response.audio, 0, response.audio.getNumSamples(), 0, true, channels > 1))
                        continue;

                    restoredResponses.push_back (std::move (response));
                    restoredSlotIndices.push_back (slot);
                }

                if (restoredResponses.empty())
                {
                    clearMicImpulseResponses (0);
                    setMicIRSlotIndices (0, restoredSlotIndices);
                    setMicIRFileAngles (0, restoredAngles[0]);
                    setMicIRFilePaths (0, restoredPaths[0]);
                }
                else
                {
                    // Publish slot geometry before publishing the active response count.
                    setMicIRSlotIndices (0, restoredSlotIndices);
                    setMicIRFileAngles (0, restoredAngles[0]);
                    setMicIRFilePaths (0, restoredPaths[0]);
                    setMicImpulseResponses (0, restoredResponses);
                }
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CabMicIRAudioProcessor();
}
