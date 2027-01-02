// Runs the real processor and checks what comes out of it.
#include "PluginProcessor.h"

#include <atomic>
#include <cmath>
#include <iostream>
#include <tuple>
#include <memory>
#include <thread>
#include <vector>

namespace
{
using Processor = CabMicIRAudioProcessor;
int failures = 0;

void check (bool condition, const juce::String& message)
{
    if (! condition) { std::cerr << "FAIL: " << message << std::endl; ++failures; }
}

std::unique_ptr<Processor> makeProcessor()
{
    return std::unique_ptr<Processor> (static_cast<Processor*> (createPluginFilter()));
}

void set (Processor& p, const juce::String& id, float value)
{
    if (auto* parameter = p.parameters.getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    else
        check (false, "missing parameter " + id);
}

float get (Processor& p, const juce::String& id) { return p.parameters.getRawParameterValue (id)->load(); }

/** Distance processing off: the IRs are summed exactly as stored. */
void makeNeutral (Processor& p)
{
    set (p, "distanceGainEnabled", 0.0f);
    set (p, "distanceDelayEnabled", 0.0f);
}

cabmicir::IrPtr delta (int position, float amplitude, int length = 2048)
{
    juce::AudioBuffer<float> audio (1, length);
    audio.clear();
    audio.setSample (0, position, amplitude);
    return std::make_shared<const cabmicir::IrData> (std::move (audio), 48000.0);
}

cabmicir::IrPtr noise (int seed, int length = 1500)
{
    juce::Random random (seed);
    juce::AudioBuffer<float> audio (1, length);
    for (int i = 0; i < length; ++i)
        audio.setSample (0, i, (random.nextFloat() - 0.5f) * std::exp (-i / 200.0f));
    return std::make_shared<const cabmicir::IrData> (std::move (audio), 48000.0);
}

juce::File writeWav (const juce::String& name, const cabmicir::IrData& ir)
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    juce::WavAudioFormat format;
    auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
        .withSampleRate (ir.sampleRate).withNumChannels (1).withBitsPerSample (32)
        .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    writer->writeFromAudioSampleBuffer (ir.audio, 0, ir.audio.getNumSamples());
    return file;
}

/** Feeds a unit impulse and returns the left output. */
std::vector<float> impulseResponse (Processor& p, int length = 4096, int blockSize = 512)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, blockSize);
    std::vector<float> result;
    for (int offset = 0; offset < length; offset += blockSize)
    {
        block.clear();
        if (offset == 0) { block.setSample (0, 0, 1.0f); block.setSample (1, 0, 1.0f); }
        p.processBlock (block, midi);
        result.insert (result.end(), block.getReadPointer (0), block.getReadPointer (0) + blockSize);
    }
    result.resize (static_cast<std::size_t> (length));
    return result;
}

void runSilence (Processor& p, int blocks)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, 512);
    for (int i = 0; i < blocks; ++i) { block.clear(); p.processBlock (block, midi); }
}

/** Processes constant input and returns the last block's first sample. */
float runDc (Processor& p, float level, int blocks)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (block.getWritePointer (ch), level, 512);
        p.processBlock (block, midi);
    }
    return block.getSample (0, 511);
}

std::size_t peakIndex (const std::vector<float>& values)
{
    std::size_t best = 0;
    for (std::size_t i = 1; i < values.size(); ++i)
        if (std::abs (values[i]) > std::abs (values[best])) best = i;
    return best;
}

void restoresSoundWithoutEditor()
{
    const auto file = writeWav ("cabmicir-restore.wav", *delta (10, 0.5f));
    auto first = makeProcessor();
    makeNeutral (*first);
    check (first->loadIR (2, file).wasOk(), "a WAV loads into a slot");
    first->setSlotAngle (2, 33.0f);
    juce::MemoryBlock state;
    first->getStateInformation (state);

    auto second = makeProcessor();
    second->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    second->prepareToPlay (48000.0, 512);
    const auto output = impulseResponse (*second);
    check (peakIndex (output) == 10 && std::abs (output[10] - 0.5f) < 1.0e-4f,
           "a recalled session sounds in the very first block without opening the editor");
    check (std::abs (second->getSlotAngle (2) - 33.0f) < 1.0e-4f, "IR angle is recalled");

    file.deleteFile();
    second->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    check (second->getSlotInfo (2).impulse != nullptr, "an IR already in memory survives its file being removed");

    auto third = makeProcessor();
    third->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    check (third->getSlotInfo (2).impulse == nullptr && third->getSlotInfo (2).path == file.getFullPathName(),
           "a missing file is reported and its path kept");
    juce::MemoryBlock again;
    third->getStateInformation (again);
    auto fourth = makeProcessor();
    fourth->setStateInformation (again.getData(), static_cast<int> (again.getSize()));
    check (fourth->getSlotInfo (2).path == file.getFullPathName(), "saving again does not lose the missing path");
}

/** Many hosts prepare first and set the state afterwards, then render faster than real time:
    the IR must be live from the very first block, never an unloaded (pass-through) convolver. */
void restoresAfterPrepare()
{
    const auto file = writeWav ("cabmicir-order.wav", *delta (0, 0.25f));
    auto source = makeProcessor();
    makeNeutral (*source);
    source->loadIR (0, file);
    juce::MemoryBlock state;
    source->getStateInformation (state);

    auto p = makeProcessor();
    p->prepareToPlay (48000.0, 512);
    p->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, 512);
    float loudest = 0.0f, quietest = 1.0f;
    for (int i = 0; i < 100; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (block.getWritePointer (ch), 0.4f, 512);
        p->processBlock (block, midi);
        const auto range = juce::FloatVectorOperations::findMinAndMax (block.getReadPointer (0), 512);
        loudest = std::max (loudest, range.getEnd());
        quietest = std::min (quietest, range.getStart());
    }
    check (std::abs (loudest - 0.1f) < 1.0e-5f && std::abs (quietest - 0.1f) < 1.0e-5f,
           "state set after prepare is exact from the first sample: " + juce::String (quietest) + " .. " + juce::String (loudest));
    file.deleteFile();
}

/** An IR loaded during playback into any slot must use that slot's own angle. */
void usesTheSlotAngleForIrsLoadedWhilePlaying()
{
    const auto arrival = [] (bool loadWhilePlaying)
    {
        auto p = makeProcessor();
        set (*p, "distanceGainEnabled", 0.0f);
        set (*p, "micAX", 90.0f);
        if (loadWhilePlaying) p->prepareToPlay (48000.0, 512);
        p->setSlotAngle (3, 180.0f);
        p->setSlotImpulse (3, delta (0, 1.0f), "far");
        if (! loadWhilePlaying) p->prepareToPlay (48000.0, 512);
        runSilence (*p, 100);
        return peakIndex (impulseResponse (*p));
    };
    const auto expected = arrival (false), actual = arrival (true);
    check (expected > 400 && actual == expected,
           "distance delay follows the slot angle: " + juce::String (actual) + " vs " + juce::String (expected));
}

void followsSampleRateChanges()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    p->setSlotImpulse (5, delta (100, 1.0f), "at 100 samples of 48 kHz");
    p->prepareToPlay (48000.0, 512);
    check (peakIndex (impulseResponse (*p)) == 100, "native rate");
    p->releaseResources();
    p->prepareToPlay (96000.0, 256);
    const auto at = static_cast<int> (peakIndex (impulseResponse (*p, 4096, 256)));
    check (std::abs (at - 200) <= 2, "the IR is resampled after a rate change, peak at " + juce::String (at));
}

void loadsLegacyState()
{
    const auto file = writeWav ("cabmicir-legacy.wav", *delta (0, 1.0f));
    juce::XmlElement xml ("CabMicIRState");
    xml.setAttribute ("stateVersion", 4);
    auto* parameter = xml.createNewChildElement ("PARAM");
    parameter->setAttribute ("id", "irSlot2VolumeDb");
    parameter->setAttribute ("value", -6.0);
    auto* mic = xml.createNewChildElement ("IRFilePaths")->createNewChildElement ("MicA");
    for (int i = 0; i < 8; ++i)
    {
        auto* node = mic->createNewChildElement ("File");
        node->setAttribute ("path", i == 1 ? file.getFullPathName() : juce::String ("__CABMICIR_EMPTY_SLOT__"));
        node->setAttribute ("angleDeg", 10.0 * i);
    }
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (xml, state);

    auto p = makeProcessor();
    set (*p, "maxDelayMs", 3.0f);
    set (*p, "alignOnsets", 1.0f);
    p->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    check (p->getSlotInfo (1).impulse != nullptr && p->getSlotInfo (0).path.isEmpty(), "0.10 slot layout is read");
    check (std::abs (get (*p, "irSlot2VolumeDb") + 6.0f) < 0.01f, "0.10 parameters are read");
    check (std::abs (get (*p, "maxDelayMs") - 12.0f) < 0.01f && get (*p, "alignOnsets") < 0.5f,
           "new parameters default to the old behaviour for old sessions");
    file.deleteFile();
}

void isNeutralAtDefaults()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    p->setSlotImpulse (0, delta (0, 1.0f), "delta");
    p->prepareToPlay (48000.0, 512);
    const auto output = impulseResponse (*p);
    check (std::abs (output[0] - 1.0f) < 1.0e-5f, "a unit IR passes the first sample at unity");
    float rest = 0.0f;
    for (std::size_t i = 1; i < output.size(); ++i) rest = std::max (rest, std::abs (output[i]));
    check (rest < 1.0e-5f, "filters at the ends of their range do not colour the sound");
}

void startsWithoutGlide()
{
    auto p = makeProcessor();
    set (*p, "distanceGainEnabled", 0.0f);
    p->setSlotImpulse (0, delta (0, 1.0f), "delta");
    p->prepareToPlay (48000.0, 512);
    const auto output = impulseResponse (*p);
    const auto expected = 0.91 / 1.91 * 24.0 * 48.0;   // centre of the field to the rim
    check (std::abs (static_cast<double> (peakIndex (output)) - expected) <= 1.0 && std::abs (output[peakIndex (output)]) > 0.6f,
           "distance delay is exact from the first sample, peak at " + juce::String (peakIndex (output)));
}

void monoToStereoIsUnity()
{
    auto p = makeProcessor();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::mono());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    check (p->setBusesLayout (layout), "mono to stereo layout is accepted");
    makeNeutral (*p);
    p->setSlotImpulse (0, delta (0, 1.0f), "delta");
    p->prepareToPlay (48000.0, 512);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, 512);
    block.clear();
    juce::FloatVectorOperations::fill (block.getWritePointer (0), 0.5f, 512);
    p->processBlock (block, midi);
    check (std::abs (block.getSample (0, 511) - 0.5f) < 1.0e-5f && std::abs (block.getSample (1, 511) - 0.5f) < 1.0e-5f,
           "mono input is not attenuated on a stereo output");
}

void bypassesSmoothly()
{
    auto p = makeProcessor();
    check (p->getBypassParameter() != nullptr, "host bypass is wired to the Bypass parameter");
    makeNeutral (*p);
    p->setSlotImpulse (0, delta (0, 0.25f), "quarter");
    p->prepareToPlay (48000.0, 512);
    check (std::abs (runDc (*p, 0.4f, 4) - 0.1f) < 1.0e-5f, "wet signal before bypass");

    const auto largestStep = [&] (float bypass)
    {
        set (*p, "bypass", bypass);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block (2, 512);
        float previous = bypass > 0.5f ? 0.1f : 0.4f, step = 0.0f;
        for (int i = 0; i < 6; ++i)
        {
            for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (block.getWritePointer (ch), 0.4f, 512);
            p->processBlock (block, midi);
            for (int s = 0; s < 512; ++s)
            {
                step = std::max (step, std::abs (block.getSample (0, s) - previous));
                previous = block.getSample (0, s);
            }
        }
        return std::pair { step, previous };
    };
    const auto on = largestStep (1.0f);
    check (on.first < 0.01f && on.second == 0.4f, "bypass fades to the untouched input without a click");
    const auto off = largestStep (0.0f);
    check (off.first < 0.01f && std::abs (off.second - 0.1f) < 1.0e-5f, "leaving bypass fades back without a click");
}

void neverLeaksDrySignalDuringEdits()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    const auto ir = delta (0, 0.25f);
    p->setSlotImpulse (0, ir, "a");
    p->prepareToPlay (48000.0, 512);
    runDc (*p, 0.4f, 4);

    std::atomic<bool> done { false };
    std::atomic<int> edits { 0 };
    std::thread editor ([&]
    {
        while (! done)
        {
            p->setSlotImpulse (0, delta (0, 0.25f), "a");     // a new voice every time
            p->setSlotAngle (0, static_cast<float> (edits % 360));
            juce::MemoryBlock state;
            p->getStateInformation (state);
            p->getSlotInfo (0);
            ++edits;
        }
    });

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, 512);
    float worst = 0.0f;
    for (int i = 0; i < 4000 || edits < 100; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (block.getWritePointer (ch), 0.4f, 512);
        p->processBlock (block, midi);
        for (int s = 0; s < 512; ++s) worst = std::max (worst, std::abs (block.getSample (0, s) - 0.1f));
        if (i % 16 == 0) std::this_thread::yield();
    }
    done = true;
    editor.join();
    std::cout << "  concurrent edits during playback: " << edits.load() << ", worst deviation " << worst << std::endl;
    check (worst < 1.0e-4f, "editing while playing never lets the dry signal or a gap through");
}

/** Everything the UI and host can do at once, while audio runs. Mainly for sanitizer builds. */
void survivesRandomOperations()
{
    auto p = makeProcessor();
    p->setSlotImpulse (0, noise (1), "one");
    p->prepareToPlay (48000.0, 128);

    std::atomic<bool> done { false };
    std::atomic<int> operations { 0 };
    std::thread editor ([&]
    {
        juce::Random random (11);
        while (! done)
        {
            const auto slot = random.nextInt (Processor::slotCount);
            switch (random.nextInt (8))
            {
                case 0: p->setSlotImpulse (slot, noise (operations % 7, 200 + random.nextInt (3000)), "x"); break;
                case 1: p->removeIR (slot); break;
                case 2: p->selectComparisonSlot (random.nextInt (2)); break;
                case 3: p->reset(); break;
                case 4: p->collectGarbage(); p->getIRSlotLevel (slot); break;
                case 5: p->getBlendControls(); break;
                case 6: p->setSlotAngle (slot, random.nextFloat() * 360.0f); break;
                default: p->parameters.getParameter ("bypass")->setValueNotifyingHost (random.nextBool() ? 1.0f : 0.0f); break;
            }
            ++operations;
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
    });

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, 128);
    juce::Random input (12);
    bool sane = true;
    for (int i = 0; i < 3000 || operations < 500; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < 128; ++s) block.setSample (ch, s, input.nextFloat() - 0.5f);
        p->processBlock (block, midi);
        for (int s = 0; s < 128; ++s)
            sane = sane && std::isfinite (block.getSample (0, s)) && std::abs (block.getSample (0, s)) < 8.0f;
        if (i % 8 == 0) std::this_thread::yield();
    }
    done = true;
    editor.join();
    std::cout << "  random operations during playback: " << operations.load() << std::endl;
    check (sane, "output stays finite and bounded under random operations");
}

void exportMatchesPlayback()
{
    auto p = makeProcessor();
    p->setSlotImpulse (0, noise (1), "one");
    p->setSlotImpulse (3, noise (2), "two");
    p->setSlotAngle (0, 20.0f);
    p->setSlotAngle (3, 200.0f);
    set (*p, "micAX", 71.0f);
    set (*p, "micAY", 38.0f);
    set (*p, "irSlot1LowPassHz", 6000.0f);
    set (*p, "irSlot4HighPassHz", 120.0f);
    set (*p, "irSlot4VolumeDb", -4.0f);
    p->prepareToPlay (48000.0, 512);
    const auto played = impulseResponse (*p);

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("cabmicir-export.wav");
    check (p->exportBlend (file).wasOk(), "export succeeds");
    juce::String error;
    const auto exported = cabmicir::loadIrFile (file, error);
    check (exported != nullptr && exported->audio.getNumChannels() == 1, "export is a readable mono WAV");
    if (exported == nullptr) return;

    float difference = 0.0f;
    for (std::size_t i = 0; i < played.size(); ++i)
    {
        const auto value = static_cast<int> (i) < exported->audio.getNumSamples()
                               ? exported->audio.getSample (0, static_cast<int> (i)) : 0.0f;
        difference = std::max (difference, std::abs (played[i] - value));
    }
    std::cout << "  export vs playback, largest difference: " << difference << std::endl;
    check (difference < 1.0e-5f, "the exported WAV is what the plugin plays");
    file.deleteFile();
}

void comparesTwoSetups()
{
    const auto one = writeWav ("cabmicir-a.wav", *delta (5, 1.0f));
    const auto two = writeWav ("cabmicir-b.wav", *delta (50, 1.0f));
    auto p = makeProcessor();
    makeNeutral (*p);
    p->prepareToPlay (48000.0, 512);
    p->loadIR (0, one);
    p->selectComparisonSlot (1);
    check (p->getSlotInfo (0).path == one.getFullPathName(), "B starts as a copy of A");
    p->loadIR (0, two);
    set (*p, "irSlot1VolumeDb", -6.0f);

    p->selectComparisonSlot (0);
    runSilence (*p, 100);
    check (peakIndex (impulseResponse (*p)) == 5 && std::abs (get (*p, "irSlot1VolumeDb")) < 0.01f, "A is restored");

    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto q = makeProcessor();
    q->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    q->selectComparisonSlot (1);
    check (q->getSlotInfo (0).path == two.getFullPathName() && std::abs (get (*q, "irSlot1VolumeDb") + 6.0f) < 0.01f,
           "B survives saving the project");
    one.deleteFile();
    two.deleteFile();
}

void playsLongImpulsesExactly()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    const auto ir = noise (5, 40000);
    p->setSlotImpulse (0, ir, "long");
    p->prepareToPlay (48000.0, 64);
    const auto output = impulseResponse (*p, 40000, 64);
    float difference = 0.0f;
    for (int i = 0; i < 40000; ++i)
        difference = std::max (difference, std::abs (output[static_cast<std::size_t> (i)] - ir->audio.getSample (0, i)));
    check (difference < 1.0e-5f, "a long IR is convolved exactly, difference " + juce::String (difference));
}

void alignsOnsets()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    p->setSlotImpulse (0, delta (10, 1.0f), "early");
    p->setSlotImpulse (1, delta (58, 1.0f), "late");
    set (*p, "alignOnsets", 1.0f);
    p->prepareToPlay (48000.0, 512);
    const auto output = impulseResponse (*p);
    check (std::abs (output[58] - 1.0f) < 1.0e-4f && std::abs (output[10]) < 1.0e-4f, "onsets coincide when aligned");
}

void keepsPhaseInversionAndSlotsIndependent()
{
    auto p = makeProcessor();
    p->setSlotImpulse (0, delta (0, 1.0f), "one");
    p->setSlotImpulse (1, delta (0, 1.0f), "two");
    p->setSlotAngle (0, 0.0f);
    p->setSlotAngle (1, 180.0f);
    set (*p, "irSlot2Phase", 1.0f);
    p->prepareToPlay (96000.0, 512);
    check (std::abs (runDc (*p, 0.1f, 100)) < 0.002f, "an inverted equidistant copy cancels");
    set (*p, "irSlot2Phase", 0.0f);
    check (std::abs (runDc (*p, 0.1f, 100)) > 0.01f, "the sum returns");

    p->removeIR (0);
    check (p->getSlotInfo (0).path.isEmpty() && p->getSlotInfo (1).impulse != nullptr, "removal does not move other slots");
    p->removeIR (1);
    check (runDc (*p, 0.3f, 40) == 0.3f, "with no IRs the input passes through untouched");
}

void keepsWindowSettingsOutsideComparison()
{
    auto p = makeProcessor();
    juce::ValueTree ui ("UI");
    ui.setProperty ("width", 1234, nullptr);
    ui.setProperty ("graph", false, nullptr);
    p->setUiState (ui);
    p->selectComparisonSlot (1);
    ui.setProperty ("width", 1500, nullptr);
    p->setUiState (ui);
    p->selectComparisonSlot (0);
    check (static_cast<int> (p->getUiState()["width"]) == 1500, "switching A/B does not move the window");
    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto q = makeProcessor();
    q->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    check (static_cast<int> (q->getUiState()["width"]) == 1500 && ! static_cast<bool> (q->getUiState()["graph"]),
           "window settings are saved with the project");
}

void pansByPosition()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    check (std::abs (get (*p, "maxDelayMs") - 24.0f) < 0.01f, "maximum delay starts at the top of its range");
    p->setSlotImpulse (0, delta (0, 1.0f), "one");
    set (*p, "irSlot1Pan", 0.5f);
    p->setSlotAngle (0, 180.0f);
    set (*p, "panFollowsPosition", 1.0f);
    p->prepareToPlay (48000.0, 512);
    const auto sides = [&]
    {
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block (2, 512);
        for (int i = 0; i < 60; ++i)
        {
            for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (block.getWritePointer (ch), 0.4f, 512);
            p->processBlock (block, midi);
        }
        return std::pair { block.getSample (0, 511), block.getSample (1, 511) };
    };
    auto [left, right] = sides();
    check (std::abs (left - 0.4f) < 1.0e-4f && std::abs (right) < 1.0e-4f, "an IR on the left rim plays left");
    p->setSlotAngle (0, 0.0f);
    std::tie (left, right) = sides();
    check (std::abs (left) < 1.0e-4f && std::abs (right - 0.4f) < 1.0e-4f, "moved to the right rim it plays right");
    p->setSlotAngle (0, 270.0f);
    std::tie (left, right) = sides();
    check (std::abs (left - 0.4f) < 1.0e-4f && std::abs (right - 0.4f) < 1.0e-4f, "at the top it is centred");
    set (*p, "panFollowsPosition", 0.0f);
    std::tie (left, right) = sides();
    check (left < 0.35f && std::abs (right - 0.4f) < 1.0e-4f && std::abs (get (*p, "irSlot1Pan") - 0.5f) < 1.0e-3f,
           "switching the mode off brings back the manual pan");
}

void resetClearsTails()
{
    auto p = makeProcessor();
    makeNeutral (*p);
    p->setSlotImpulse (0, delta (1500, 1.0f), "long");
    p->prepareToPlay (48000.0, 512);
    impulseResponse (*p, 512);
    p->reset();
    float peak = 0.0f;
    for (const auto value : [&] { juce::MidiBuffer midi; juce::AudioBuffer<float> block (2, 4096); block.clear();
                                  p->processBlock (block, midi);    // larger than the prepared size
                                  return std::vector<float> (block.getReadPointer (0), block.getReadPointer (0) + 4096); }())
        peak = std::max (peak, std::abs (value));
    check (peak < 1.0e-6f, "reset() discards the convolution tail");
}
}

int main()
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;

    restoresSoundWithoutEditor();
    restoresAfterPrepare();
    usesTheSlotAngleForIrsLoadedWhilePlaying();
    followsSampleRateChanges();
    loadsLegacyState();
    isNeutralAtDefaults();
    startsWithoutGlide();
    monoToStereoIsUnity();
    bypassesSmoothly();
    neverLeaksDrySignalDuringEdits();
    survivesRandomOperations();
    exportMatchesPlayback();
    comparesTwoSetups();
    playsLongImpulsesExactly();
    alignsOnsets();
    keepsPhaseInversionAndSlotsIndependent();
    resetClearsTails();
    pansByPosition();
    keepsWindowSettingsOutsideComparison();

    if (failures == 0) std::cout << "All CabMicIR processor tests passed." << std::endl;
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
