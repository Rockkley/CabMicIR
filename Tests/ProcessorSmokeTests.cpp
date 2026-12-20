#include "PluginProcessor.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

namespace
{
int failures = 0;

void check (bool condition, const char* message)
{
    if (! condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void setParameter (CabMicIRAudioProcessor& processor, const juce::String& id, float value)
{
    if (auto* parameter = processor.parameters.getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    else
    {
        std::cerr << "FAIL: missing parameter " << id << '\n';
        ++failures;
    }
}
}

int main()
{
    auto processor = std::unique_ptr<CabMicIRAudioProcessor> (
        static_cast<CabMicIRAudioProcessor*> (createPluginFilter()));

    // The UI microphone archetype is an APVTS choice and must survive host state recall.
    setParameter (*processor, "micModel", 5.0f);
    setParameter (*processor, "distanceGainEnabled", 0.0f);
    setParameter (*processor, "distanceDelayEnabled", 1.0f);
    setParameter (*processor, "irSlot3Solo", 1.0f);
    setParameter (*processor, "irSlot5Mute", 1.0f);
    setParameter (*processor, "irSlot2Pan", -0.75f);
    setParameter (*processor, "irSlot7Pan", 0.60f);
    const std::vector<juce::String> storedPaths {
        "/tmp/cabmicir-missing-test.wav",
        "__CABMICIR_EMPTY_SLOT__",
        "__CABMICIR_EMPTY_SLOT__",
        "__CABMICIR_EMPTY_SLOT__",
        "__CABMICIR_EMPTY_SLOT__",
        "__CABMICIR_EMPTY_SLOT__",
        "__CABMICIR_EMPTY_SLOT__"
    };
    processor->setMicIRFilePaths (0, storedPaths);
    processor->setMicIRFilePaths (1, storedPaths);
    const std::vector<float> storedAngles { 12.5f, 64.0f, 111.0f, 156.0f, 205.0f, 251.0f, 310.0f };
    processor->setMicIRFileAngles (0, storedAngles);
    processor->setMicIRFileAngles (1, storedAngles);

    juce::MemoryBlock state;
    processor->getStateInformation (state);
    processor->setMicIRFilePaths (0, {});
    processor->setMicIRFilePaths (1, {});
    processor->setMicIRFileAngles (0, {});
    processor->setMicIRFileAngles (1, {});
    setParameter (*processor, "micModel", 0.0f);
    setParameter (*processor, "distanceGainEnabled", 1.0f);
    setParameter (*processor, "distanceDelayEnabled", 0.0f);
    setParameter (*processor, "irSlot3Solo", 0.0f);
    setParameter (*processor, "irSlot5Mute", 0.0f);
    setParameter (*processor, "irSlot2Pan", 0.0f);
    setParameter (*processor, "irSlot7Pan", 0.0f);
    processor->setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    check (std::abs (processor->parameters.getRawParameterValue ("micModel")->load() - 5.0f) < 0.01f,
           "microphone model choice is restored from host state");
    check (processor->parameters.getRawParameterValue ("distanceGainEnabled")->load() < 0.5f
           && processor->parameters.getRawParameterValue ("distanceDelayEnabled")->load() >= 0.5f,
           "distance gain and delay modes are saved independently in host state");
    check (processor->parameters.getRawParameterValue ("irSlot3Solo")->load() >= 0.5f
           && processor->parameters.getRawParameterValue ("irSlot5Mute")->load() >= 0.5f,
           "per-IR Solo and Mute states are restored from host state");
    check (std::abs (processor->parameters.getRawParameterValue ("irSlot2Pan")->load() + 0.75f) < 0.01f
           && std::abs (processor->parameters.getRawParameterValue ("irSlot7Pan")->load() - 0.60f) < 0.01f,
           "independent per-IR pan positions are restored from host state");
    const auto centrePan = cabmicir::ConvolutionEngine::stereoBalanceGains (0.0f);
    const auto hardLeft = cabmicir::ConvolutionEngine::stereoBalanceGains (-1.0f);
    const auto hardRight = cabmicir::ConvolutionEngine::stereoBalanceGains (1.0f);
    check (std::abs (centrePan[0] - 1.0f) < 1.0e-6f && std::abs (centrePan[1] - 1.0f) < 1.0e-6f,
           "per-IR pan centre preserves both channel levels");
    check (std::abs (hardLeft[0] - 1.0f) < 1.0e-6f && std::abs (hardLeft[1]) < 1.0e-6f
           && std::abs (hardRight[0]) < 1.0e-6f && std::abs (hardRight[1] - 1.0f) < 1.0e-6f,
           "per-IR pan reaches independent hard-left and hard-right positions");
    setParameter (*processor, "irSlot3Solo", 0.0f);
    setParameter (*processor, "irSlot5Mute", 0.0f);
    setParameter (*processor, "irSlot2Pan", 0.0f);
    setParameter (*processor, "irSlot7Pan", 0.0f);
    setParameter (*processor, "distanceGainEnabled", 1.0f);
    setParameter (*processor, "distanceDelayEnabled", 1.0f);
    check (processor->getMicIRFilePaths (0) == storedPaths
           && processor->getMicIRFilePaths (1) == storedPaths,
           "missing and empty IR slot paths are preserved for both microphone paths");
    check (processor->getMicIRFileAngles (0) == storedAngles
           && processor->getMicIRFileAngles (1) == storedAngles,
           "custom polar IR positions are preserved for both microphone paths");

    constexpr int blockSize = 512;
    processor->setMicIRFileAngles (0, { 0.0f, 180.0f });
    processor->setMicIRFileAngles (1, { 0.0f, 180.0f });
    processor->setMicIRSlotIndices (0, { 0, 1 });
    processor->setMicIRSlotIndices (1, { 0, 1 });
    setParameter (*processor, "micAX", 100.0f);
    setParameter (*processor, "micAY", 50.0f);
    setParameter (*processor, "micBX", 0.0f);
    setParameter (*processor, "micBY", 50.0f);
    setParameter (*processor, "micBEnabled", 1.0f);
    processor->prepareToPlay (48000.0, blockSize);

    cabmicir::WeightedImpulseResponse mainIR;
    mainIR.sampleRate = 48000.0;
    mainIR.weight = 1.0f;
    mainIR.id = "test-main";
    mainIR.audio.setSize (1, 128);
    mainIR.audio.clear();
    mainIR.audio.setSample (0, 0, 1.0f);

    cabmicir::WeightedImpulseResponse silentIR;
    silentIR.sampleRate = 48000.0;
    silentIR.weight = 1.0f;
    silentIR.id = "test-zero";
    silentIR.audio.setSize (1, 128);
    silentIR.audio.clear();

    check (processor->setMicImpulseResponses (0, { mainIR, silentIR }),
           "Mic A accepts two test impulse responses");
    check (processor->setMicImpulseResponses (1, { silentIR, mainIR }),
           "Mic B accepts its own independent impulse-response set");
    processor->setMicImpulseResponseWeights (0, { 1.0f, 0.0f });
    processor->setMicImpulseResponseWeights (1, { 0.0f, 1.0f });
    check (processor->hasMicImpulseResponses (0) && processor->hasMicImpulseResponses (1),
           "both microphone convolution engines can be active independently");

    // Force a full engine rebuild at a different sample rate. Mic A is beside the
    // east IR point and Mic B beside the west point; each audio-thread blend must
    // select its own dominant impulse with the editor closed.
    processor->releaseResources();
    processor->prepareToPlay (96000.0, blockSize);
    std::this_thread::sleep_for (std::chrono::milliseconds (350));

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, blockSize);
    float lastBlockPeak = 0.0f;
    bool allFinite = true;

    for (int block = 0; block < 30; ++block)
    {
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int sample = 0; sample < blockSize; ++sample)
                audio.setSample (channel, sample, 0.1f);

        processor->processBlock (audio, midi);

        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const auto value = audio.getSample (channel, sample);
                allFinite = allFinite && std::isfinite (value);
                if (block >= 28)
                    lastBlockPeak = std::max (lastBlockPeak, std::abs (value));
            }
    }

    check (allFinite, "convolution output contains only finite samples");
    check (lastBlockPeak > 0.07f,
           "audio-thread radial blend favours the nearest IR with editor closed after a 48-to-96 kHz rebuild");

    // Bypass must be sample-transparent after active convolution processing.
    setParameter (*processor, "bypass", 1.0f);
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        for (int sample = 0; sample < blockSize; ++sample)
            audio.setSample (channel, sample, 0.2345f);
    processor->processBlock (audio, midi);

    bool bypassIsTransparent = true;
    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
        for (int sample = 0; sample < blockSize; ++sample)
            bypassIsTransparent = bypassIsTransparent
                && std::abs (audio.getSample (channel, sample) - 0.2345f) < 1.0e-6f;

    check (bypassIsTransparent, "bypass passes the input through unchanged");

    processor->releaseResources();

    if (failures == 0)
        std::cout << "All CabMicIR processor smoke tests passed.\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
