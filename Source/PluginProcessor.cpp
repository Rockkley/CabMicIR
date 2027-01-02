#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr const char* emptySlotPath = "__CABMICIR_EMPTY_SLOT__";   // state format since 0.3

float read (const std::atomic<float>* parameter) noexcept { return parameter->load (std::memory_order_relaxed); }
bool isOn (const std::atomic<float>* parameter) noexcept { return read (parameter) >= 0.5f; }
float defaultAngle (int slot) noexcept { return -90.0f + 45.0f * static_cast<float> (slot); }
}

CabMicIRAudioProcessor::CabMicIRAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "CabMicIRState", cabmicir::createParameterLayout())
{
    for (int slot = 0; slot < slotCount; ++slot)
        slotAngles[static_cast<std::size_t> (slot)].store (defaultAngle (slot));
    cacheParameterPointers();
}

void CabMicIRAudioProcessor::cacheParameterPointers()
{
    const auto raw = [this] (const juce::String& id) { return parameters.getRawParameterValue (id); };
    bypassParameter = raw ("bypass");
    dryWetParameter = raw ("dryWet");
    outputGainParameter = raw ("outputGainDb");
    distanceGainParameter = raw ("distanceGainEnabled");
    distanceDelayParameter = raw ("distanceDelayEnabled");
    maximumDelayParameter = raw ("maxDelayMs");
    alignOnsetsParameter = raw ("alignOnsets");
    positionPanParameter = raw ("panFollowsPosition");

    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto id = [slot] (const char* suffix) { return cabmicir::slotParameterId (slot, suffix); };
        slotParameters[static_cast<std::size_t> (slot)] = {
            raw (id ("Solo")), raw (id ("Mute")), raw (id ("Pan")), raw (id ("Phase")),
            raw (id ("VolumeDb")), raw (id ("LowPassHz")), raw (id ("HighPassHz")) };
    }

    mic = { raw ("micAEnabled"), raw ("micAX"), raw ("micAY"), raw ("micADepthCm"), raw ("micAGainDb"),
            raw ("micAPan"), raw ("micAPolarity"), raw ("micADelayMs"), raw ("micAUseDepthDelay") };
}

juce::AudioProcessorParameter* CabMicIRAudioProcessor::getBypassParameter() const
{
    return parameters.getParameter ("bypass");
}

cabmicir::BlendControls CabMicIRAudioProcessor::readControls() const noexcept
{
    cabmicir::BlendControls controls;
    controls.micX = static_cast<double> (read (mic.x)) / 50.0 - 1.0;
    controls.micY = static_cast<double> (read (mic.y)) / 50.0 - 1.0;
    controls.distanceControlsGain = isOn (distanceGainParameter);
    controls.distanceControlsDelay = isOn (distanceDelayParameter);
    controls.alignOnsets = isOn (alignOnsetsParameter);
    controls.panFollowsPosition = isOn (positionPanParameter);
    controls.maximumDelayMs = static_cast<double> (read (maximumDelayParameter));

    for (std::size_t i = 0; i < controls.slots.size(); ++i)
    {
        const auto& p = slotParameters[i];
        auto& slot = controls.slots[i];
        slot.solo = isOn (p.solo);
        slot.mute = isOn (p.mute);
        slot.invertPhase = isOn (p.invert);
        slot.pan = read (p.pan);
        slot.volumeDb = read (p.volumeDb);
        slot.lowPassHz = read (p.lowPass);
        slot.highPassHz = read (p.highPass);
        slot.angleDegrees = static_cast<double> (slotAngles[i].load (std::memory_order_relaxed));
    }
    return controls;
}

cabmicir::BlendControls CabMicIRAudioProcessor::getBlendControls() const
{
    auto controls = readControls();
    const std::lock_guard lock (stateMutex);
    for (std::size_t i = 0; i < assignments.size(); ++i)
        if (const auto& impulse = assignments[i].impulse)
        {
            controls.slots[i].occupied = true;
            controls.slots[i].onsetSeconds = impulse->onsetSeconds;
        }
    return controls;
}

float CabMicIRAudioProcessor::micDelayTargetMs() const noexcept
{
    auto milliseconds = read (mic.delayMs);
    if (isOn (mic.useDepthDelay))
        milliseconds += read (mic.depthCm) / 100.0f / 343.0f * 1000.0f;
    return milliseconds;
}

float CabMicIRAudioProcessor::micGainTarget() const noexcept
{
    return juce::Decibels::decibelsToGain (read (mic.gainDb)) * (isOn (mic.polarity) ? -1.0f : 1.0f);
}

void CabMicIRAudioProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    currentSampleRate.store (std::max (1.0, sampleRate));
    maximumBlockSize = std::max (1, maximumExpectedSamplesPerBlock);
    preparedInputChannels = juce::jlimit (1, 2, getTotalNumInputChannels());
    preparedOutputChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());
    wetBuffer.setSize (preparedOutputChannels, maximumBlockSize, false, false, true);

    {
        const std::lock_guard lock (stateMutex);
        engine.prepare (currentSampleRate.load(), maximumBlockSize, preparedOutputChannels);
    }

    micDelay.prepare (currentSampleRate.load(), preparedOutputChannels, 50.0, 20.0);
    for (auto* smoother : { &dryWetSmoother, &outputGainSmoother, &micGainSmoother, &micPanSmoother, &activeSmoother })
        smoother->reset (currentSampleRate.load(), 0.02);
    startOfStream = true;
}

void CabMicIRAudioProcessor::releaseResources() { reset(); }

void CabMicIRAudioProcessor::reset()
{
    engine.requestReset();
    resetRequested.store (true);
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

void CabMicIRAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < preparedOutputChannels)
        return;

    if (preparedInputChannels == 1 && preparedOutputChannels == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    for (int offset = 0; offset < numSamples; offset += maximumBlockSize)
        processChunk (buffer, offset, std::min (maximumBlockSize, numSamples - offset));
}

void CabMicIRAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer,
                                           int startSample, int numSamples) noexcept
{
    const auto occupied = engine.beginBlock();
    const auto engaged = occupied != 0 && ! isOn (bypassParameter) && isOn (mic.enabled);

    if (resetRequested.exchange (false))
        startOfStream = true;

    const auto dryWetTarget = juce::jlimit (0.0f, 1.0f, read (dryWetParameter) * 0.01f);
    const auto outputTarget = juce::Decibels::decibelsToGain (read (outputGainParameter));
    const auto panTarget = juce::jlimit (-1.0f, 1.0f, read (mic.pan));

    const auto snapToTargets = [&]
    {
        dryWetSmoother.setCurrentAndTargetValue (dryWetTarget);
        outputGainSmoother.setCurrentAndTargetValue (outputTarget);
        micGainSmoother.setCurrentAndTargetValue (micGainTarget());
        micPanSmoother.setCurrentAndTargetValue (panTarget);
        micDelay.reset();
        micDelay.setDelayMs (micDelayTargetMs());
        micDelay.snapToTarget();
    };

    if (startOfStream)
    {
        // The first block after prepare/reset starts exactly at the saved settings.
        startOfStream = false;
        activeSmoother.setCurrentAndTargetValue (engaged ? 1.0f : 0.0f);
        snapToTargets();
    }
    else if (engaged && juce::exactlyEqual (activeSmoother.getCurrentValue(), 0.0f) && ! activeSmoother.isSmoothing())
    {
        // Coming back from pass-through: start at the current settings and fade in.
        snapToTargets();
    }
    activeSmoother.setTargetValue (engaged ? 1.0f : 0.0f);
    metering.store (engaged, std::memory_order_relaxed);

    const auto passThrough = ! engaged && ! activeSmoother.isSmoothing();
    if (passThrough && ! engine.isFadingOut())
    {
        // Drop the old tails once, so they cannot replay when processing resumes.
        if (wasProcessing)
            engine.requestReset();
        wasProcessing = false;
        return;   // the buffer is the input, untouched
    }
    wasProcessing = true;

    auto controls = readControls();
    for (std::size_t i = 0; i < controls.slots.size(); ++i)
    {
        controls.slots[i].occupied = (occupied & (1u << i)) != 0;
        controls.slots[i].onsetSeconds = engine.onsetSeconds (i);
    }
    engine.process (buffer, startSample, numSamples, cabmicir::computeBlend (controls), wetBuffer);

    micDelay.setDelayMs (micDelayTargetMs());
    micDelay.process (wetBuffer, numSamples);

    dryWetSmoother.setTargetValue (dryWetTarget);
    outputGainSmoother.setTargetValue (outputTarget);
    micGainSmoother.setTargetValue (micGainTarget());
    micPanSmoother.setTargetValue (panTarget);

    for (int s = 0; s < numSamples; ++s)
    {
        const auto gain = micGainSmoother.getNextValue();
        const auto pan = micPanSmoother.getNextValue();
        // Same balance law for mono and stereo sources: centre is unity.
        const auto balance = preparedOutputChannels == 2 ? cabmicir::ConvolutionEngine::stereoBalanceGains (pan)
                                                         : std::array<float, 2> { 1.0f, 1.0f };
        const auto mix = dryWetSmoother.getNextValue();
        const auto dryGain = std::cos (mix * juce::MathConstants<float>::halfPi);
        const auto wetGain = std::sin (mix * juce::MathConstants<float>::halfPi);
        const auto output = outputGainSmoother.getNextValue();
        const auto active = activeSmoother.getNextValue();

        for (int channel = 0; channel < preparedOutputChannels; ++channel)
        {
            const auto input = buffer.getSample (channel, startSample + s);
            const auto wet = wetBuffer.getSample (channel, s) * gain * balance[static_cast<std::size_t> (channel)];
            const auto processed = (input * dryGain + wet * wetGain) * output;
            buffer.setSample (channel, startSample + s, input + (processed - input) * active);
        }
    }
}

juce::AudioProcessorEditor* CabMicIRAudioProcessor::createEditor()
{
    return new CabMicIRAudioProcessorEditor (*this);
}

// ---------------------------------------------------------------------------------------------
// IR slots

void CabMicIRAudioProcessor::assignLocked (int slot, const juce::String& path, cabmicir::IrPtr impulse)
{
    const auto index = static_cast<std::size_t> (slot);
    auto& assignment = assignments[index];
    const auto changed = assignment.impulse != impulse;
    assignment = { path, impulse };
    if (changed)
        engine.setImpulse (index, impulse);
    if (impulse != nullptr && path.isNotEmpty())
        impulseCache[path] = std::move (impulse);
    revision.fetch_add (1);
}

juce::Result CabMicIRAudioProcessor::loadIR (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= slotCount)
        return juce::Result::fail ("Invalid IR slot.");

    juce::String error;
    auto impulse = cabmicir::loadIrFile (file, error);      // always re-read an explicit choice
    if (impulse == nullptr)
        return juce::Result::fail (error);

    const std::lock_guard lock (stateMutex);
    assignLocked (slot, file.getFullPathName(), std::move (impulse));
    pruneCacheLocked();
    return juce::Result::ok();
}

void CabMicIRAudioProcessor::setSlotImpulse (int slot, cabmicir::IrPtr impulse, const juce::String& path)
{
    if (slot < 0 || slot >= slotCount) return;
    const std::lock_guard lock (stateMutex);
    assignLocked (slot, path, std::move (impulse));
    pruneCacheLocked();
}

void CabMicIRAudioProcessor::removeIR (int slot)
{
    if (slot < 0 || slot >= slotCount) return;
    const std::lock_guard lock (stateMutex);
    assignLocked (slot, {}, nullptr);
    slotAngles[static_cast<std::size_t> (slot)].store (defaultAngle (slot));
    pruneCacheLocked();
}

CabMicIRAudioProcessor::SlotInfo CabMicIRAudioProcessor::getSlotInfo (int slot) const
{
    if (slot < 0 || slot >= slotCount) return {};
    const std::lock_guard lock (stateMutex);
    const auto& assignment = assignments[static_cast<std::size_t> (slot)];
    return { assignment.path, assignment.impulse, getSlotAngle (slot) };
}

void CabMicIRAudioProcessor::setSlotAngle (int slot, float angleDegrees)
{
    if (slot < 0 || slot >= slotCount || ! std::isfinite (angleDegrees)) return;
    slotAngles[static_cast<std::size_t> (slot)].store (std::fmod (std::fmod (angleDegrees, 360.0f) + 360.0f, 360.0f));
}

float CabMicIRAudioProcessor::getSlotAngle (int slot) const noexcept
{
    return slot >= 0 && slot < slotCount ? slotAngles[static_cast<std::size_t> (slot)].load() : 0.0f;
}

float CabMicIRAudioProcessor::getIRSlotLevel (int slot) const noexcept
{
    return slot >= 0 && metering.load (std::memory_order_relaxed) ? engine.getSlotLevel (static_cast<std::size_t> (slot)) : 0.0f;
}

void CabMicIRAudioProcessor::collectGarbage()
{
    const std::lock_guard lock (stateMutex);
    engine.collectGarbage();
}

void CabMicIRAudioProcessor::pruneCacheLocked()
{
    juce::StringArray used;
    for (const auto& assignment : assignments)
        used.add (assignment.path);
    for (const auto& state : comparisonStates)
        for (const auto& file : state.getChildWithName ("IRFilePaths").getChildWithName ("MicA"))
            used.add (file.getProperty ("path").toString());

    for (auto entry = impulseCache.begin(); entry != impulseCache.end();)
        entry = used.contains (entry->first) ? std::next (entry) : impulseCache.erase (entry);
}

// ---------------------------------------------------------------------------------------------
// State, A/B

juce::ValueTree CabMicIRAudioProcessor::getUiState() const
{
    const std::lock_guard lock (stateMutex);
    return uiState.createCopy();
}

void CabMicIRAudioProcessor::setUiState (const juce::ValueTree& state)
{
    if (! state.hasType ("UI")) return;
    const std::lock_guard lock (stateMutex);
    uiState = state.createCopy();
}

juce::ValueTree CabMicIRAudioProcessor::captureStateLocked()
{
    auto state = parameters.copyState();
    state.setProperty ("stateVersion", currentStateVersion, nullptr);
    for (const auto* child : { "IRFilePaths", "AB", "UI" })
        state.removeChild (state.getChildWithName (child), nullptr);

    juce::ValueTree pathState ("IRFilePaths"), micNode ("MicA");
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto& path = assignments[static_cast<std::size_t> (slot)].path;
        juce::ValueTree fileNode ("File");
        fileNode.setProperty ("path", path.isNotEmpty() ? path : juce::String (emptySlotPath), nullptr);
        fileNode.setProperty ("angleDeg", getSlotAngle (slot), nullptr);
        micNode.addChild (fileNode, -1, nullptr);
    }
    pathState.addChild (micNode, -1, nullptr);
    state.addChild (pathState, -1, nullptr);
    return state;
}

void CabMicIRAudioProcessor::applyStateLocked (const juce::ValueTree& saved, bool useCachedImpulses,
                                               bool keepBypass)
{
    auto parameterState = saved.createCopy();
    const auto micNode = saved.getChildWithName ("IRFilePaths").getChildWithName ("MicA");
    for (const auto* child : { "IRFilePaths", "AB", "UI" })
        parameterState.removeChild (parameterState.getChildWithName (child), nullptr);

    const auto bypass = bypassParameter->load();
    const auto hasParameter = [&] (const char* id)
    {
        return parameterState.getChildWithProperty ("id", id).isValid();
    };
    const auto hadMaximumDelay = hasParameter ("maxDelayMs");
    const auto hadAlignment = hasParameter ("alignOnsets");
    const auto hadPositionPan = hasParameter ("panFollowsPosition");

    parameters.replaceState (parameterState);

    const auto setValue = [this] (const char* id, float value)
    {
        auto* parameter = parameters.getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };
    // Sessions saved before these existed must sound as they did.
    if (! hadMaximumDelay) setValue ("maxDelayMs", 12.0f);
    if (! hadAlignment) setValue ("alignOnsets", 0.0f);
    if (! hadPositionPan) setValue ("panFollowsPosition", 0.0f);
    if (keepBypass) setValue ("bypass", bypass);

    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto fileNode = micNode.getChild (slot);
        auto path = fileNode.getProperty ("path").toString();
        if (path == emptySlotPath) path.clear();
        setSlotAngle (slot, static_cast<float> (fileNode.getProperty ("angleDeg", defaultAngle (slot))));

        cabmicir::IrPtr impulse;
        if (path.isNotEmpty())
        {
            const auto cached = impulseCache.find (path);
            juce::String error;
            if (useCachedImpulses && cached != impulseCache.end())
                impulse = cached->second;
            else if (juce::File::isAbsolutePath (path))
                impulse = cabmicir::loadIrFile (juce::File (path), error);

            // The file has gone, but its audio is still in memory (host undo, preset switch).
            if (impulse == nullptr && cached != impulseCache.end())
                impulse = cached->second;
        }
        // A missing file keeps its path, so saving again does not lose the reference.
        assignLocked (slot, path, std::move (impulse));
    }
}

void CabMicIRAudioProcessor::selectComparisonSlot (int index)
{
    if (index < 0 || index > 1 || index == activeComparison.load()) return;
    const std::lock_guard lock (stateMutex);
    comparisonStates[static_cast<std::size_t> (activeComparison.load())] = captureStateLocked();
    activeComparison.store (index);
    // A comparison slot never visited yet starts as a copy of the current setup.
    if (const auto& target = comparisonStates[static_cast<std::size_t> (index)]; target.isValid())
        applyStateLocked (target, true, true);
    revision.fetch_add (1);
    pruneCacheLocked();
}

void CabMicIRAudioProcessor::getStateInformation (juce::MemoryBlock& destinationData)
{
    juce::ValueTree state;
    {
        const std::lock_guard lock (stateMutex);
        state = captureStateLocked();
        const auto active = activeComparison.load();
        juce::ValueTree comparison ("AB");
        comparison.setProperty ("active", active, nullptr);
        if (const auto& other = comparisonStates[static_cast<std::size_t> (1 - active)]; other.isValid())
            comparison.addChild (other.createCopy(), -1, nullptr);
        state.addChild (comparison, -1, nullptr);
        state.addChild (uiState.createCopy(), -1, nullptr);
    }
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destinationData);
}

void CabMicIRAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType().toString()))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid())
        return;

    const std::lock_guard lock (stateMutex);
    const auto comparison = state.getChildWithName ("AB");
    if (const auto ui = state.getChildWithName ("UI"); ui.isValid())
        uiState = ui.createCopy();
    const auto active = juce::jlimit (0, 1, static_cast<int> (comparison.getProperty ("active", 0)));
    comparisonStates = {};
    if (comparison.getNumChildren() > 0)
        comparisonStates[static_cast<std::size_t> (1 - active)] = comparison.getChild (0).createCopy();
    activeComparison.store (active);
    applyStateLocked (state, false, false);
    pruneCacheLocked();
}

// ---------------------------------------------------------------------------------------------
// Export

juce::Result CabMicIRAudioProcessor::exportBlend (const juce::File& destination) const
{
    auto controls = getBlendControls();
    const auto rate = currentSampleRate.load();

    cabmicir::ConvolutionEngine renderer;
    double longest = 0.0;
    for (int slot = 0; slot < slotCount; ++slot)
        if (const auto impulse = getSlotInfo (slot).impulse)
        {
            longest = std::max (longest, impulse->audio.getNumSamples() / impulse->sampleRate);
            renderer.setImpulse (static_cast<std::size_t> (slot), impulse);
        }
    if (longest <= 0.0)
        return juce::Result::fail ("Load at least one IR before exporting.");

    constexpr int renderBlock = 512;
    const auto length = static_cast<int> (std::ceil ((longest + 0.1) * rate));
    renderer.prepare (rate, renderBlock, 2);

    juce::AudioBuffer<float> input (2, renderBlock), wet (2, renderBlock), result (2, length);
    result.clear();
    const auto mix = cabmicir::computeBlend (controls);
    for (int offset = 0; offset < length; offset += renderBlock)
    {
        input.clear();
        if (offset == 0) { input.setSample (0, 0, 1.0f); input.setSample (1, 0, 1.0f); }
        renderer.beginBlock();
        renderer.process (input, 0, renderBlock, mix, wet);
        for (int ch = 0; ch < 2; ++ch)
            result.copyFrom (ch, offset, wet, ch, 0, std::min (renderBlock, length - offset));
    }

    int used = length;
    while (used > 1 && std::abs (result.getSample (0, used - 1)) < 1.0e-6f
                    && std::abs (result.getSample (1, used - 1)) < 1.0e-6f)
        --used;

    bool mono = true;
    for (int i = 0; i < used && mono; ++i)
        mono = std::abs (result.getSample (0, i) - result.getSample (1, i)) < 1.0e-7f;

    juce::TemporaryFile temporary (destination);
    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
        if (stream == nullptr)
            return juce::Result::fail ("Cannot write to " + destination.getFullPathName());

        juce::WavAudioFormat format;
        auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                          .withSampleRate (rate)
                                                          .withNumChannels (mono ? 1 : 2)
                                                          .withBitsPerSample (32)
                                                          .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (result, 0, used))
            return juce::Result::fail ("Failed to encode the WAV file.");
    }
    return temporary.overwriteTargetFileWithTemporary()
        ? juce::Result::ok()
        : juce::Result::fail ("Cannot replace " + destination.getFullPathName());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CabMicIRAudioProcessor();
}
