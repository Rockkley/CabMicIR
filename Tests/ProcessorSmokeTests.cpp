#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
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
    if (! condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
void setParameter (CabMicIRAudioProcessor& processor, const juce::String& id, float value)
{
    if (auto* parameter = processor.parameters.getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    else { std::cerr << "FAIL: missing parameter " << id << '\n'; ++failures; }
}
}

int main()
{
    auto processor = std::unique_ptr<CabMicIRAudioProcessor> (
        static_cast<CabMicIRAudioProcessor*> (createPluginFilter()));

    check (CabMicIRAudioProcessor::microphoneCount == 1,
           "processor has exactly one microphone path");
    check (processor->parameters.getParameter ("micBEnabled") == nullptr,
           "second microphone parameters are not exposed");
    setParameter (*processor, "distanceGainEnabled", 0.0f);
    setParameter (*processor, "distanceDelayEnabled", 1.0f);
    setParameter (*processor, "irSlot3Solo", 1.0f);
    setParameter (*processor, "irSlot5Mute", 1.0f);
    setParameter (*processor, "irSlot2Pan", -0.75f);
    setParameter (*processor, "irSlot7Pan", 0.60f);
    setParameter (*processor, "irSlot3Phase", 1.0f);

    const std::vector<juce::String> storedPaths {
        "/tmp/cabmicir-missing-test.wav", "__CABMICIR_EMPTY_SLOT__",
        "__CABMICIR_EMPTY_SLOT__", "__CABMICIR_EMPTY_SLOT__"
    };
    const std::vector<float> storedAngles { 12.5f, 64.0f, 111.0f, 156.0f };
    processor->setMicIRFilePaths (0, storedPaths);
    processor->setMicIRFileAngles (0, storedAngles);

    juce::MemoryBlock state;
    processor->getStateInformation (state);
    processor->setMicIRFilePaths (0, {});
    processor->setMicIRFileAngles (0, {});
    setParameter (*processor, "distanceGainEnabled", 1.0f);
    setParameter (*processor, "distanceDelayEnabled", 0.0f);
    setParameter (*processor, "irSlot3Solo", 0.0f);
    setParameter (*processor, "irSlot5Mute", 0.0f);
    setParameter (*processor, "irSlot2Pan", 0.0f);
    setParameter (*processor, "irSlot7Pan", 0.0f);
    setParameter (*processor, "irSlot3Phase", 0.0f);
    processor->setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    check (processor->parameters.getRawParameterValue ("distanceGainEnabled")->load() < 0.5f
           && processor->parameters.getRawParameterValue ("distanceDelayEnabled")->load() >= 0.5f,
           "distance gain and delay modes restore independently");
    check (processor->parameters.getRawParameterValue ("irSlot3Solo")->load() >= 0.5f
           && processor->parameters.getRawParameterValue ("irSlot5Mute")->load() >= 0.5f,
           "per-IR Solo and Mute restore");
    check (processor->parameters.getRawParameterValue ("irSlot3Phase")->load() >= 0.5f,
           "per-IR phase inversion restores from host state");
    check (processor->getMicIRFilePaths (0) == storedPaths
           && processor->getMicIRFileAngles (0) == storedAngles,
           "single-microphone IR paths and polar positions restore");

    // A real WAV must be decoded by setStateInformation before an editor exists.
    // Delete the source afterwards to prove the processor owns the decoded audio.
    const auto restoreFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getChildFile ("CabMicIR-state-restore-test.wav");
    restoreFile.deleteFile();
    juce::WavAudioFormat wavFormat;
    auto outputStream = std::unique_ptr<juce::FileOutputStream> (restoreFile.createOutputStream());
    auto* rawOutputStream = outputStream.release();
    auto* rawWriter = rawOutputStream != nullptr
        ? wavFormat.createWriterFor (rawOutputStream, 48000.0, 1, 24, {}, 0)
        : nullptr;
    if (rawWriter == nullptr)
        delete rawOutputStream;
    auto writer = std::unique_ptr<juce::AudioFormatWriter> (rawWriter);
    check (writer != nullptr, "temporary WAV writer is created");
    if (writer != nullptr)
    {
        juce::AudioBuffer<float> impulse (1, 64);
        impulse.clear();
        impulse.setSample (0, 0, 1.0f);
        check (writer->writeFromAudioSampleBuffer (impulse, 0, impulse.getNumSamples()),
               "temporary WAV impulse is written");
        writer.reset();
    }

    if (restoreFile.existsAsFile())
    {
        CabMicIRAudioProcessor stateSource;
        stateSource.setMicIRFilePaths (0, { restoreFile.getFullPathName() });
        stateSource.setMicIRFileAngles (0, { 45.0f });
        juce::MemoryBlock irState;
        stateSource.getStateInformation (irState);

        CabMicIRAudioProcessor restoredProcessor;
        restoredProcessor.setStateInformation (irState.getData(), static_cast<int> (irState.getSize()));
        check (restoredProcessor.hasMicImpulseResponses (0),
               "state restore loads IR audio in the processor without creating an editor");
        const auto cachedIRs = restoredProcessor.getMicImpulseResponses (0);
        check (cachedIRs.size() == 1 && cachedIRs[0].audio.getNumSamples() == 64
               && restoredProcessor.getMicIRSlotIndices (0) == std::vector<int> { 0 },
               "processor retains decoded IR samples and their original slot index");

        restoreFile.deleteFile();
        check (restoredProcessor.getMicImpulseResponses (0).size() == 1,
               "decoded IR remains available after the source WAV is removed");
        restoredProcessor.prepareToPlay (48000.0, 512);
        check (restoredProcessor.hasMicImpulseResponses (0),
               "prepareToPlay restores the cached IR without accessing the source file");

        std::this_thread::sleep_for (std::chrono::milliseconds (350));
        juce::MidiBuffer restoredMidi;
        juce::AudioBuffer<float> warmup (2, 512);
        for (int block = 0; block < 24; ++block)
        {
            warmup.clear();
            restoredProcessor.processBlock (warmup, restoredMidi);
        }
        juce::AudioBuffer<float> restoredRender (2, 512);
        restoredRender.clear();
        restoredRender.setSample (0, 0, 0.5f);
        restoredRender.setSample (1, 0, 0.5f);
        restoredProcessor.processBlock (restoredRender, restoredMidi);
        float restoredPeak = 0.0f;
        for (int channel = 0; channel < restoredRender.getNumChannels(); ++channel)
            for (int sample = 0; sample < restoredRender.getNumSamples(); ++sample)
                restoredPeak = std::max (restoredPeak, std::abs (restoredRender.getSample (channel, sample)));
        check (restoredPeak > 0.005f,
               "restored impulse renders audible wet audio after source WAV deletion and without an editor");
        restoredProcessor.releaseResources();
    }
    restoreFile.deleteFile();

    const auto centrePan = cabmicir::ConvolutionEngine::stereoBalanceGains (0.0f);
    const auto hardLeft = cabmicir::ConvolutionEngine::stereoBalanceGains (-1.0f);
    const auto hardRight = cabmicir::ConvolutionEngine::stereoBalanceGains (1.0f);
    check (std::abs (centrePan[0] - 1.0f) < 1.0e-6f && std::abs (centrePan[1] - 1.0f) < 1.0e-6f,
           "per-IR pan centre preserves both channels");
    check (std::abs (hardLeft[1]) < 1.0e-6f && std::abs (hardRight[0]) < 1.0e-6f,
           "per-IR pan reaches hard left and hard right");

    setParameter (*processor, "irSlot3Solo", 0.0f);
    setParameter (*processor, "irSlot5Mute", 0.0f);
    setParameter (*processor, "irSlot3Phase", 0.0f);
    setParameter (*processor, "distanceGainEnabled", 1.0f);
    setParameter (*processor, "distanceDelayEnabled", 1.0f);
    setParameter (*processor, "micAX", 50.0f);
    setParameter (*processor, "micAY", 50.0f);
    processor->setMicIRFileAngles (0, { 0.0f, 180.0f });
    processor->setMicIRSlotIndices (0, { 0, 1 });
    processor->prepareToPlay (48000.0, 512);

    cabmicir::WeightedImpulseResponse mainIR;
    mainIR.sampleRate = 48000.0; mainIR.weight = 1.0f; mainIR.id = "main";
    mainIR.audio.setSize (1, 128); mainIR.audio.clear(); mainIR.audio.setSample (0, 0, 1.0f);
    cabmicir::WeightedImpulseResponse secondIR;
    secondIR.sampleRate = 48000.0; secondIR.weight = 1.0f; secondIR.id = "second";
    secondIR.audio.setSize (1, 128); secondIR.audio.clear(); secondIR.audio.setSample (0, 0, 1.0f);
    setParameter (*processor, "irSlot2Pan", 0.0f);
    setParameter (*processor, "irSlot1Pan", 0.0f);
    setParameter (*processor, "irSlot2Phase", 1.0f);
    check (processor->setMicImpulseResponses (0, { mainIR, secondIR }),
           "single microphone accepts multiple parallel IRs");
    juce::AudioBuffer<float> activationBuffer (2, 512);
    activationBuffer.clear();
    juce::MidiBuffer activationMidi;
    processor->processBlock (activationBuffer, activationMidi);
    check (processor->hasMicImpulseResponses (0),
           "prepared IR command is consumed by the audio thread before activation");

    processor->releaseResources();
    processor->prepareToPlay (96000.0, 512);
    std::this_thread::sleep_for (std::chrono::milliseconds (350));
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, 512);
    bool allFinite = true;
    float peak = 0.0f;
    for (int block = 0; block < 100; ++block)
    {
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            for (int s = 0; s < audio.getNumSamples(); ++s)
                audio.setSample (ch, s, 0.1f);
        processor->processBlock (audio, midi);
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            for (int s = 0; s < audio.getNumSamples(); ++s)
            {
                const auto value = audio.getSample (ch, s);
                allFinite = allFinite && std::isfinite (value);
                // The convolution engine crossfades weights and phase over 50 ms.
                // Ignore the startup ramp and assert cancellation after it has settled.
                if (block >= 60) peak = std::max (peak, std::abs (value));
            }
    }
    check (allFinite, "parallel IR output contains only finite samples");
    check (peak < 0.002f, "inverting one of two identical, equidistant IRs cancels the parallel sum");

    setParameter (*processor, "irSlot2Phase", 0.0f);
    peak = 0.0f;
    for (int block = 0; block < 100; ++block)
    {
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            for (int s = 0; s < audio.getNumSamples(); ++s) audio.setSample (ch, s, 0.1f);
        processor->processBlock (audio, midi);
        if (block >= 28)
            for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                for (int s = 0; s < audio.getNumSamples(); ++s)
                    peak = std::max (peak, std::abs (audio.getSample (ch, s)));
    }
    check (peak > 0.01f, "parallel IR sum returns when per-IR phase inversion is disabled");

    setParameter (*processor, "bypass", 1.0f);
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        for (int s = 0; s < audio.getNumSamples(); ++s)
            audio.setSample (ch, s, 0.2345f);
    processor->processBlock (audio, midi);
    bool bypassTransparent = true;
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        for (int s = 0; s < audio.getNumSamples(); ++s)
            bypassTransparent = bypassTransparent
                && std::abs (audio.getSample (ch, s) - 0.2345f) < 1.0e-6f;
    check (bypassTransparent, "bypass passes input unchanged");

    // Exercise live IR replacement from a control thread while processBlock runs.
    // A failed try_lock in the old implementation exposed the unprocessed DI input.
    setParameter (*processor, "bypass", 0.0f);
    setParameter (*processor, "dryWet", 100.0f);
    cabmicir::WeightedImpulseResponse stressIR;
    stressIR.sampleRate = 96000.0;
    stressIR.weight = 1.0f;
    stressIR.id = "stress";
    stressIR.audio.setSize (1, 128);
    stressIR.audio.clear();
    // Deliberately quiet wet IR: any full-level output indicates that the
    // unprocessed dry input leaked through during an IR handoff.
    stressIR.audio.setSample (0, 0, 0.01f);
    check (processor->setMicImpulseResponses (0, { stressIR }),
           "initial stress-test IR is queued");
    juce::AudioBuffer<float> stressWarmup (2, 512);
    stressWarmup.clear();
    processor->processBlock (stressWarmup, midi);
    std::this_thread::sleep_for (std::chrono::milliseconds (350));

    std::atomic<int> acceptedUpdates { 0 };
    std::thread irUpdater ([&]
    {
        for (int update = 0; update < 32; ++update)
        {
            if (processor->setMicImpulseResponses (0, { stressIR }))
                acceptedUpdates.fetch_add (1, std::memory_order_relaxed);
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
    });

    bool replacementOutputFinite = true;
    float replacementPeak = 0.0f;
    juce::AudioBuffer<float> replacementAudio (2, 512);
    for (int block = 0; block < 100; ++block)
    {
        for (int channel = 0; channel < replacementAudio.getNumChannels(); ++channel)
            for (int sample = 0; sample < replacementAudio.getNumSamples(); ++sample)
                replacementAudio.setSample (channel, sample, 0.1f);
        processor->processBlock (replacementAudio, midi);
        for (int channel = 0; channel < replacementAudio.getNumChannels(); ++channel)
            for (int sample = 0; sample < replacementAudio.getNumSamples(); ++sample)
        {
            const auto value = replacementAudio.getSample (channel, sample);
            replacementOutputFinite = replacementOutputFinite && std::isfinite (value);
            replacementPeak = std::max (replacementPeak, std::abs (value));
        }
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }
    irUpdater.join();
    check (acceptedUpdates.load (std::memory_order_relaxed) > 0,
           "control thread can enqueue IR replacements during playback");
    check (replacementOutputFinite, "audio remains finite during concurrent IR replacement");
    check (replacementPeak < 0.08f,
           "concurrent IR replacement never leaks the unprocessed dry input");

    processor->releaseResources();

    if (failures == 0) std::cout << "All CabMicIR processor smoke tests passed.\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
