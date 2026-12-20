#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

CabMicIRAudioProcessor::CabMicIRAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "CabMicIRParameters", createParameterLayout()) {
    startTimerHz(20);
}

const juce::String CabMicIRAudioProcessor::getName() const {
    return JucePlugin_Name;
}

juce::AudioProcessorValueTreeState::ParameterLayout CabMicIRAudioProcessor::createParameterLayout() {
    using FloatParameter = juce::AudioParameterFloat;
    using BoolParameter = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto addFloat = [&layout](const char* id, const char* name,
                                    float minimum, float maximum, float initial, float step) {
        layout.add(std::make_unique<FloatParameter>(
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float>(minimum, maximum, step), initial));
    };
    const auto addBool = [&layout](const char* id, const char* name, bool initial) {
        layout.add(std::make_unique<BoolParameter>(juce::ParameterID { id, 1 }, name, initial));
    };

    addBool("micAEnable", "Mic A Enabled", true);
    addFloat("micAX", "Mic A Horizontal Position", -1.0f, 1.0f, -0.35f, 0.001f);
    addFloat("micADepth", "Mic A Depth", 0.0f, 1.0f, 0.5f, 0.001f);
    addFloat("micALevel", "Mic A Level", -24.0f, 12.0f, 0.0f, 0.1f);
    addFloat("micAPan", "Mic A Pan", -1.0f, 1.0f, 0.0f, 0.01f);
    addBool("micAPhase", "Mic A Polarity Invert", false);
    addFloat("micADelay", "Mic A Additional Delay", 0.0f, 20.0f, 0.0f, 0.01f);

    addBool("micBEnable", "Mic B Enabled", false);
    addFloat("micBX", "Mic B Horizontal Position", -1.0f, 1.0f, 0.35f, 0.001f);
    addFloat("micBDepth", "Mic B Depth", 0.0f, 1.0f, 0.5f, 0.001f);
    addFloat("micBLevel", "Mic B Level", -24.0f, 12.0f, -6.0f, 0.1f);
    addFloat("micBPan", "Mic B Pan", -1.0f, 1.0f, 0.0f, 0.01f);
    addBool("micBPhase", "Mic B Polarity Invert", false);
    addFloat("micBDelay", "Mic B Additional Delay", 0.0f, 20.0f, 0.0f, 0.01f);

    addFloat("mix", "Wet Dry Mix", 0.0f, 100.0f, 100.0f, 0.1f);
    addFloat("output", "Output Level", -24.0f, 12.0f, 0.0f, 0.1f);
    return layout;
}

float CabMicIRAudioProcessor::getParameterValue(const juce::String& parameterID) const {
    if (const auto* value = parameters.getRawParameterValue(parameterID))
        return value->load(std::memory_order_relaxed);
    return 0.0f;
}

bool CabMicIRAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();
    if (input != output)
        return false;
    return input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo();
}

void CabMicIRAudioProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) {
    currentSampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int maximumBlockSamples = juce::jmax(1, maximumExpectedSamplesPerBlock);
    dryBuffer_.setSize(2, maximumBlockSamples, false, false, true);
    micABuffer_.setSize(2, maximumBlockSamples, false, false, true);
    micBBuffer_.setSize(2, maximumBlockSamples, false, false, true);

    for (int i = 0; i < 2; ++i) {
        convolution_[static_cast<std::size_t>(i)].prepare(currentSampleRate_, maximumBlockSamples);
        delays_[static_cast<std::size_t>(i)].prepare(currentSampleRate_, 50.0f);
    }

    const juce::ScopedLock lock(irLock_);
    rebuildImpulseResponse(0);
    rebuildImpulseResponse(1);
}

void CabMicIRAudioProcessor::releaseResources() {
    for (auto& delay : delays_)
        delay.reset();
}

void CabMicIRAudioProcessor::applyMicControls(juce::AudioBuffer<float>& audio, int numSamples,
                                               float levelDb, float pan, bool invertPhase) {
    const float level = juce::Decibels::decibelsToGain(levelDb);
    const float leftBalance = pan > 0.0f ? 1.0f - pan : 1.0f;
    const float rightBalance = pan < 0.0f ? 1.0f + pan : 1.0f;
    const float polarity = invertPhase ? -1.0f : 1.0f;
    audio.applyGain(0, 0, numSamples, level * leftBalance * polarity);
    audio.applyGain(1, 0, numSamples, level * rightBalance * polarity);
}

void CabMicIRAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    const int samples = buffer.getNumSamples();
    const int inputChannels = juce::jmax(1, getTotalNumInputChannels());
    const int outputChannels = getTotalNumOutputChannels();
    if (samples <= 0)
        return;

    // These buffers are preallocated in prepareToPlay; avoid per-block heap allocation.
    dryBuffer_.setSize(2, samples, false, false, true);
    micABuffer_.setSize(2, samples, false, false, true);
    micBBuffer_.setSize(2, samples, false, false, true);

    for (int channel = 0; channel < 2; ++channel) {
        const int sourceChannel = juce::jmin(channel, inputChannels - 1);
        if (sourceChannel < buffer.getNumChannels())
            dryBuffer_.copyFrom(channel, 0, buffer, sourceChannel, 0, samples);
        else
            dryBuffer_.clear(channel, 0, samples);
        micABuffer_.copyFrom(channel, 0, dryBuffer_, channel, 0, samples);
        micBBuffer_.copyFrom(channel, 0, dryBuffer_, channel, 0, samples);
    }

    const bool micAActive = getParameterValue("micAEnable") > 0.5f && convolution_[0].isReady();
    const bool micBActive = getParameterValue("micBEnable") > 0.5f && convolution_[1].isReady();
    const int activeCount = static_cast<int>(micAActive) + static_cast<int>(micBActive);

    if (micAActive) {
        convolution_[0].process(micABuffer_);
        const float delay = getParameterValue("micADelay") + getParameterValue("micADepth") * (1000.0f / 343.0f);
        delays_[0].process(micABuffer_, samples, delay);
        applyMicControls(micABuffer_, samples, getParameterValue("micALevel"),
                         getParameterValue("micAPan"), getParameterValue("micAPhase") > 0.5f);
    } else {
        micABuffer_.clear();
    }

    if (micBActive) {
        convolution_[1].process(micBBuffer_);
        const float delay = getParameterValue("micBDelay") + getParameterValue("micBDepth") * (1000.0f / 343.0f);
        delays_[1].process(micBBuffer_, samples, delay);
        applyMicControls(micBBuffer_, samples, getParameterValue("micBLevel"),
                         getParameterValue("micBPan"), getParameterValue("micBPhase") > 0.5f);
    } else {
        micBBuffer_.clear();
    }

    const float wet = getParameterValue("mix") * 0.01f;
    const float dry = 1.0f - wet;
    const float outputGain = juce::Decibels::decibelsToGain(getParameterValue("output"));
    const float normalise = activeCount > 1 ? 0.5f : 1.0f;

    for (int sample = 0; sample < samples; ++sample) {
        float wetLeft = 0.0f, wetRight = 0.0f;
        if (activeCount > 0) {
            if (micAActive) {
                wetLeft += micABuffer_.getSample(0, sample);
                wetRight += micABuffer_.getSample(1, sample);
            }
            if (micBActive) {
                wetLeft += micBBuffer_.getSample(0, sample);
                wetRight += micBBuffer_.getSample(1, sample);
            }
            wetLeft *= normalise;
            wetRight *= normalise;
        } else {
            wetLeft = dryBuffer_.getSample(0, sample);
            wetRight = dryBuffer_.getSample(1, sample);
        }

        const float left = (dryBuffer_.getSample(0, sample) * dry + wetLeft * wet) * outputGain;
        const float right = (dryBuffer_.getSample(1, sample) * dry + wetRight * wet) * outputGain;

        if (outputChannels == 1 || buffer.getNumChannels() == 1)
            buffer.setSample(0, sample, 0.5f * (left + right));
        else {
            buffer.setSample(0, sample, left);
            buffer.setSample(1, sample, right);
        }
    }

    for (int channel = 2; channel < buffer.getNumChannels(); ++channel)
        buffer.clear(channel, 0, samples);
}

void CabMicIRAudioProcessor::timerCallback() {
    for (int i = 0; i < 2; ++i) {
        const juce::String prefix = i == 0 ? "micA" : "micB";
        const float x = getParameterValue(prefix + "X");
        const float depth = getParameterValue(prefix + "Depth");
        const auto index = static_cast<std::size_t>(i);

        if (std::abs(x - lastX_[index]) > 0.002f || std::abs(depth - lastDepth_[index]) > 0.002f) {
            const juce::ScopedLock lock(irLock_);
            if (!irLibraries_[index].isEmpty())
                rebuildImpulseResponse(i);
            lastX_[index] = x;
            lastDepth_[index] = depth;
        }
    }
}

void CabMicIRAudioProcessor::rebuildImpulseResponse(int micIndex) {
    const auto index = static_cast<std::size_t>(micIndex);
    if (irLibraries_[index].isEmpty()) {
        convolution_[index].clear();
        return;
    }

    const juce::String xID = micIndex == 0 ? "micAX" : "micBX";
    const juce::String depthID = micIndex == 0 ? "micADepth" : "micBDepth";
    const float x = getParameterValue(xID);
    const float depth = getParameterValue(depthID);
    auto interpolated = irLibraries_[index].createInterpolated(x, depth, currentSampleRate_);
    if (interpolated.getNumSamples() > 0)
        convolution_[index].loadImpulseResponse(std::move(interpolated), currentSampleRate_);
    lastX_[index] = x;
    lastDepth_[index] = depth;
}

void CabMicIRAudioProcessor::loadIRFiles(int micIndex, const juce::Array<juce::File>& files) {
    if (micIndex < 0 || micIndex > 1 || files.isEmpty())
        return;

    juce::Array<juce::File> stableFiles;
    const juce::String folderName = micIndex == 0 ? "Mic A" : "Mic B";
    auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("CabMicIR Spatial").getChildFile(folderName);
    directory.createDirectory();

    for (const auto& source : files) {
        if (!source.existsAsFile())
            continue;

        auto destination = directory.getChildFile(source.getFileName());
        if (destination.existsAsFile() && destination.getSize() != source.getSize())
            destination = directory.getNonexistentChildFile(
                source.getFileNameWithoutExtension(), source.getFileExtension(), false);
        if (source.getFullPathName() != destination.getFullPathName())
            source.copyFileTo(destination);
        stableFiles.add(destination.existsAsFile() ? destination : source);
    }

    if (stableFiles.isEmpty())
        return;

    juce::String error;
    const juce::ScopedLock lock(irLock_);
    if (!irLibraries_[static_cast<std::size_t>(micIndex)].loadFiles(stableFiles, error)) {
        juce::Logger::writeToLog("CabMicIR Spatial: " + error);
        return;
    }

    irPaths_[micIndex].clear();
    for (const auto& file : stableFiles)
        irPaths_[micIndex].add(file.getFullPathName());
    rebuildImpulseResponse(micIndex);
}

juce::String CabMicIRAudioProcessor::getIRDescription(int micIndex) const {
    if (micIndex < 0 || micIndex > 1)
        return {};
    const juce::ScopedLock lock(irLock_);
    return irLibraries_[static_cast<std::size_t>(micIndex)].getSummary();
}

void CabMicIRAudioProcessor::getStateInformation(juce::MemoryBlock& destinationData) {
    auto state = parameters.copyState();
    {
        const juce::ScopedLock lock(irLock_);
        state.setProperty("micAPaths", irPaths_[0].joinIntoString(juce::String::charToString('\n')), nullptr);
        state.setProperty("micBPaths", irPaths_[1].joinIntoString(juce::String::charToString('\n')), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destinationData);
}

void CabMicIRAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        auto restored = juce::ValueTree::fromXml(*xml);
        if (restored.isValid() && restored.hasType(parameters.state.getType())) {
            const auto pathsA = restored.getProperty("micAPaths").toString();
            const auto pathsB = restored.getProperty("micBPaths").toString();
            parameters.replaceState(restored);

            const auto restore = [this](int micIndex, const juce::String& text) {
                juce::StringArray lines;
                lines.addLines(text);
                juce::Array<juce::File> files;
                for (const auto& line : lines) {
                    const auto path = line.trim();
                    if (path.isNotEmpty() && juce::File(path).existsAsFile())
                        files.add(juce::File(path));
                }
                if (!files.isEmpty())
                    loadIRFiles(micIndex, files);
            };
            restore(0, pathsA);
            restore(1, pathsB);
        }
    }
}

juce::AudioProcessorEditor* CabMicIRAudioProcessor::createEditor() {
    return new CabMicIREditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new CabMicIRAudioProcessor();
}
