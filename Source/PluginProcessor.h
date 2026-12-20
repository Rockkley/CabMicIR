#pragma once

#include "ConvolutionEngine.h"
#include "FractionalDelay.h"
#include "IRLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

class CabMicIRAudioProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    CabMicIRAudioProcessor();
    ~CabMicIRAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destinationData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void loadIRFiles(int micIndex, const juce::Array<juce::File>& files);
    juce::String getIRDescription(int micIndex) const;
    float getParameterValue(const juce::String& parameterID) const;

    juce::AudioProcessorValueTreeState parameters;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void timerCallback() override;
    void rebuildImpulseResponse(int micIndex);
    void applyMicControls(juce::AudioBuffer<float>& audio, int numSamples,
                          float levelDb, float pan, bool invertPhase);

    std::array<cabmicir::IRLibrary, 2> irLibraries_;
    std::array<cabmicir::ConvolutionEngine, 2> convolution_;
    std::array<cabmicir::FractionalDelay, 2> delays_;
    mutable juce::CriticalSection irLock_;

    juce::StringArray irPaths_[2];
    std::array<float, 2> lastX_ { -0.35f, 0.35f };
    std::array<float, 2> lastDepth_ { 0.5f, 0.5f };

    juce::AudioBuffer<float> dryBuffer_;
    juce::AudioBuffer<float> micABuffer_;
    juce::AudioBuffer<float> micBBuffer_;
    double currentSampleRate_ = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabMicIRAudioProcessor)
};
