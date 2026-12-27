#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "ConvolutionEngine.h"
#include "FractionalDelay.h"

#include <array>
#include <cstdint>
#include <atomic>
#include <mutex>
#include <vector>

class CabMicIRAudioProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int microphoneCount = 1;

    CabMicIRAudioProcessor();
    ~CabMicIRAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destinationData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /**
        Replace the IR blend for one microphone. Call from the message/control
        thread, never from processBlock(). An empty vector clears that mic.
    */
    bool setMicImpulseResponses (int microphoneIndex,
                                 const std::vector<cabmicir::WeightedImpulseResponse>& responses);
    /** Clear one mic's IR set from a control/message thread. */
    void clearMicImpulseResponses (int microphoneIndex) noexcept;
    bool hasMicImpulseResponses (int microphoneIndex) const noexcept;
    void setMicImpulseResponseWeights (int microphoneIndex, const std::vector<float>& weights);
    void setMicIRFilePaths (int microphoneIndex, const std::vector<juce::String>& paths);
    std::vector<juce::String> getMicIRFilePaths (int microphoneIndex) const;
    std::vector<cabmicir::WeightedImpulseResponse> getMicImpulseResponses (int microphoneIndex) const;
    std::vector<int> getMicIRSlotIndices (int microphoneIndex) const;
    void setMicIRFileAngles (int microphoneIndex, const std::vector<float>& angles);
    std::vector<float> getMicIRFileAngles (int microphoneIndex) const;
    void setMicIRSlotIndices (int microphoneIndex, const std::vector<int>& slotIndices);
    float getIRSlotLevel (int slot) const noexcept;

    juce::AudioProcessorValueTreeState parameters;

private:
    struct MicParameterPointers
    {
        std::atomic<float>* enabled = nullptr;
        std::atomic<float>* x = nullptr;
        std::atomic<float>* y = nullptr;
        std::atomic<float>* depthCm = nullptr;
        std::atomic<float>* gainDb = nullptr;
        std::atomic<float>* pan = nullptr;
        std::atomic<float>* polarity = nullptr;
        std::atomic<float>* delayMs = nullptr;
        std::atomic<float>* useDepthDelay = nullptr;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void cacheParameterPointers();
    void processFloatChunk (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;
    static float readParameter (const std::atomic<float>* parameter, float fallback = 0.0f) noexcept;
    bool queuePreparedIRSet (std::size_t microphoneIndex,
                             const std::vector<cabmicir::WeightedImpulseResponse>& responses);
    void applyPendingIRSet (std::size_t microphoneIndex) noexcept;

    struct PendingIRSet
    {
        cabmicir::PreparedImpulseResponseSet prepared;
        std::array<int, 8> slotIndices {};
        std::array<float, 8> slotAngles {};
        std::uint64_t generation = 0;
        std::atomic<int> state { 0 }; // 0 free, 1 control-thread writing, 2 ready, 3 audio-thread consuming
    };

    static constexpr int currentStateVersion = 3;
    std::array<std::unique_ptr<cabmicir::ConvolutionEngine>, microphoneCount> convolutionEngines;
    std::array<std::array<PendingIRSet, 2>, microphoneCount> pendingIRSets {};
    std::atomic<std::uint64_t> nextIRSetGeneration { 1 };
    std::array<std::atomic<std::uint64_t>, microphoneCount> requestedIRGenerations {};
    std::atomic<bool> audioPrepared { false };
    std::array<cabmicir::FractionalDelay, microphoneCount> fractionalDelays;
    std::array<std::atomic<bool>, microphoneCount> micHasIR {};
    std::array<std::atomic<bool>, microphoneCount> micDelayResetRequested {};
    std::array<std::atomic<bool>, microphoneCount> micEngineResetRequested {};
    std::array<std::vector<cabmicir::WeightedImpulseResponse>, microphoneCount> loadedImpulseResponses;
    std::array<std::vector<juce::String>, microphoneCount> savedIRFilePaths;
    std::array<std::vector<float>, microphoneCount> savedIRFileAngles;
    std::array<std::vector<int>, microphoneCount> savedIRSlotIndices;
    std::array<std::atomic<int>, microphoneCount> activeIRResponseCounts {};
    std::array<std::array<std::atomic<int>, 8>, microphoneCount> activeIRSlotIndices {};
    std::array<std::array<std::atomic<float>, 8>, microphoneCount> activeIRSlotAngles {};
    std::array<float, microphoneCount> lastRadialMicX { -1000.0f };
    std::array<float, microphoneCount> lastRadialMicY { -1000.0f };
    mutable std::mutex impulseResponseMutex;
    std::array<juce::AudioBuffer<float>, microphoneCount> micScratchBuffers;
    juce::AudioBuffer<float> dryScratchBuffer;
    juce::AudioBuffer<float> wetScratchBuffer;
    juce::AudioBuffer<float> doublePrecisionScratch;

    std::array<MicParameterPointers, microphoneCount> micParameterPointers {};
    std::atomic<float>* bypassParameter = nullptr;
    std::atomic<float>* dryWetParameter = nullptr;
    std::atomic<float>* outputGainParameter = nullptr;
    std::atomic<float>* distanceGainEnabledParameter = nullptr;
    std::atomic<float>* distanceDelayEnabledParameter = nullptr;
    std::array<std::atomic<float>*, 8> irSlotSoloParameters {};
    std::array<std::atomic<float>*, 8> irSlotMuteParameters {};
    std::array<std::atomic<float>*, 8> irSlotPanParameters {};
    std::array<std::atomic<float>*, 8> irSlotPhaseParameters {};
    std::array<std::atomic<float>*, 8> irSlotVolumeParameters {};
    std::array<std::atomic<float>*, 8> irSlotLowPassParameters {};
    std::array<std::atomic<float>*, 8> irSlotHighPassParameters {};
    std::array<std::atomic<float>, 8> irSlotLevels {};

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dryWetSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGainSmoother;
    std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>, microphoneCount> micGainSmoothers;
    std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>, microphoneCount> micPanSmoothers;

    double currentSampleRate = 44100.0;
    int maximumBlockSize = 512;
    int preparedInputChannels = 2;
    int preparedOutputChannels = 2;
    std::array<bool, microphoneCount> micWasActiveOnAudioThread {};
    bool wasBypassedOnAudioThread = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessor)
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
