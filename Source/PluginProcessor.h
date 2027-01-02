#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "ConvolutionEngine.h"
#include "FractionalDelay.h"

#include <array>
#include <atomic>
#include <map>
#include <mutex>

class CabMicIRAudioProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int slotCount = static_cast<int> (cabmicir::ConvolutionEngine::maximumSlots);

    struct SlotInfo
    {
        juce::String path;          // empty: nothing assigned
        cabmicir::IrPtr impulse;    // null with a path: the file is missing
        float angleDegrees = 0.0f;
    };

    CabMicIRAudioProcessor();
    ~CabMicIRAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorParameter* getBypassParameter() const override;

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

    // IR slots. Call from any thread except the audio thread.
    juce::Result loadIR (int slot, const juce::File& file);
    void setSlotImpulse (int slot, cabmicir::IrPtr impulse, const juce::String& path);
    void removeIR (int slot);
    SlotInfo getSlotInfo (int slot) const;
    void setSlotAngle (int slot, float angleDegrees);
    float getSlotAngle (int slot) const noexcept;
    /** Increases whenever the slot contents change, so an open editor can follow. */
    std::uint32_t getRevision() const noexcept { return revision.load(); }
    float getIRSlotLevel (int slot) const noexcept;
    void collectGarbage();

    /** The current blend as the editor, analyzer and exporter see it. */
    cabmicir::BlendControls getBlendControls() const;
    double getCurrentSampleRate() const noexcept { return currentSampleRate.load(); }

    /** Window size and view switches. Stored in the project, not part of A/B. */
    juce::ValueTree getUiState() const;
    void setUiState (const juce::ValueTree& state);

    // A/B comparison of the whole setup (bypass excluded).
    int getActiveComparisonSlot() const noexcept { return activeComparison.load(); }
    void selectComparisonSlot (int index);

    /** Writes the blend's impulse response (slot processing only; no mic strip,
        dry/wet, output gain or bypass) as a 32-bit float WAV. */
    juce::Result exportBlend (const juce::File& destination) const;

    juce::AudioProcessorValueTreeState parameters;

private:
    struct SlotParameters
    {
        std::atomic<float>* solo = nullptr;
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* pan = nullptr;
        std::atomic<float>* invert = nullptr;
        std::atomic<float>* volumeDb = nullptr;
        std::atomic<float>* lowPass = nullptr;
        std::atomic<float>* highPass = nullptr;
    };

    struct MicParameters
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

    struct Assignment { juce::String path; cabmicir::IrPtr impulse; };

    static constexpr int currentStateVersion = 5;

    void cacheParameterPointers();
    cabmicir::BlendControls readControls() const noexcept;   // parameters and angles only
    void processChunk (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;
    float micDelayTargetMs() const noexcept;
    float micGainTarget() const noexcept;

    // The *Locked functions expect stateMutex to be held.
    void assignLocked (int slot, const juce::String& path, cabmicir::IrPtr impulse);
    juce::ValueTree captureStateLocked();
    void applyStateLocked (const juce::ValueTree& state, bool useCachedImpulses, bool keepBypass);
    void pruneCacheLocked();

    cabmicir::ConvolutionEngine engine;
    // Never taken by the audio thread. Recursive: a host may ask for the state from inside a
    // parameter notification sent while a preset or A/B switch is being applied.
    mutable std::recursive_mutex stateMutex;
    std::array<Assignment, slotCount> assignments;
    juce::ValueTree uiState { "UI" };
    std::map<juce::String, cabmicir::IrPtr> impulseCache;     // keeps A/B switching off the disk
    std::array<juce::ValueTree, 2> comparisonStates;
    std::atomic<int> activeComparison { 0 };
    std::array<std::atomic<float>, slotCount> slotAngles;
    std::atomic<std::uint32_t> revision { 0 };

    std::array<SlotParameters, slotCount> slotParameters {};
    MicParameters mic {};
    std::atomic<float>* bypassParameter = nullptr;
    std::atomic<float>* dryWetParameter = nullptr;
    std::atomic<float>* outputGainParameter = nullptr;
    std::atomic<float>* distanceGainParameter = nullptr;
    std::atomic<float>* distanceDelayParameter = nullptr;
    std::atomic<float>* maximumDelayParameter = nullptr;
    std::atomic<float>* alignOnsetsParameter = nullptr;
    std::atomic<float>* positionPanParameter = nullptr;

    cabmicir::FractionalDelay micDelay;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float> dryWetSmoother, outputGainSmoother, micGainSmoother, micPanSmoother;
    juce::SmoothedValue<float> activeSmoother;               // 0: input passed through, 1: processed
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<bool> resetRequested { false };
    std::atomic<bool> metering { false };
    bool startOfStream = true;
    bool wasProcessing = false;
    int maximumBlockSize = 512;
    int preparedInputChannels = 2;
    int preparedOutputChannels = 2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CabMicIRAudioProcessor)
};
