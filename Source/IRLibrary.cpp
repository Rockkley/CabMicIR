#include "IRLibrary.h"
#include <algorithm>
#include <cmath>

namespace cabmicir {
namespace {
constexpr double maximumIRSeconds = 4.0;
constexpr int maximumIRSamples = 192000;

juce::String positionText(const PositionPoint& p) {
    return "x " + juce::String(p.x, 2) + " / depth " + juce::String(p.depth * 100.0f, 0) + " cm";
}
}

bool IRLibrary::parseTaggedValue(const juce::String& name, const juce::String& tag, float& value) {
    const auto lower = name.toLowerCase();
    const int position = lower.indexOf(tag);
    if (position < 0)
        return false;

    const auto tail = lower.substring(position + tag.length());
    int length = 0;
    while (length < tail.length()) {
        const auto ch = tail[length];
        const bool accepted = (ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.';
        if (!accepted)
            break;
        ++length;
    }
    if (length == 0)
        return false;

    value = tail.substring(0, length).getFloatValue();
    return std::isfinite(value);
}

bool IRLibrary::loadFiles(const juce::Array<juce::File>& files, juce::String& error) {
    if (files.isEmpty()) {
        error = "No IR files selected.";
        return false;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::vector<IRPoint> loaded;
    loaded.reserve(static_cast<std::size_t>(files.size()));

    for (int fileIndex = 0; fileIndex < files.size(); ++fileIndex) {
        const auto& file = files.getReference(fileIndex);
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr || reader->sampleRate <= 0.0)
            continue;

        const auto requestedSamples = static_cast<int>(std::min<double>(
            static_cast<double>(reader->lengthInSamples),
            std::min(reader->sampleRate * maximumIRSeconds, static_cast<double>(maximumIRSamples))));
        if (requestedSamples <= 0)
            continue;

        IRPoint point;
        point.audio.setSize(2, requestedSamples);
        point.audio.clear();
        if (!reader->read(&point.audio, 0, requestedSamples, 0, true, reader->numChannels > 1))
            continue;

        if (reader->numChannels == 1)
            point.audio.copyFrom(1, 0, point.audio, 0, 0, requestedSamples);

        point.sampleRate = reader->sampleRate;
        point.name = file.getFileNameWithoutExtension();

        float parsedX = 0.0f, parsedDepth = 0.5f;
        const bool hasX = parseTaggedValue(point.name, "_x", parsedX);
        const bool hasDepth = parseTaggedValue(point.name, "_d", parsedDepth);

        if (hasX)
            point.position.x = std::clamp(parsedX, -1.0f, 1.0f);
        else if (files.size() > 1)
            point.position.x = -1.0f + 2.0f * static_cast<float>(fileIndex) / static_cast<float>(files.size() - 1);
        else
            point.position.x = 0.0f;

        point.position.depth = hasDepth ? std::clamp(parsedDepth, 0.0f, 1.0f) : 0.5f;
        loaded.push_back(std::move(point));
    }

    if (loaded.empty()) {
        error = "No readable WAV, AIFF or supported audio IR files were found.";
        return false;
    }

    points_.swap(loaded);
    error.clear();
    return true;
}

void IRLibrary::clear() {
    points_.clear();
}

juce::String IRLibrary::getSummary() const {
    if (points_.empty())
        return "No IR set loaded";

    juce::String result = juce::String(points_.size()) + " IR";
    if (points_.size() != 1)
        result += "s";
    result += " loaded";
    if (points_.size() == 1)
        result += " · " + positionText(points_.front().position);
    else
        result += " · 2D interpolation";
    return result;
}

juce::AudioBuffer<float> IRLibrary::createInterpolated(float x, float depth, double targetSampleRate) const {
    if (points_.empty())
        return {};
    if (targetSampleRate <= 0.0)
        targetSampleRate = points_.front().sampleRate;

    std::vector<PositionPoint> positions;
    positions.reserve(points_.size());
    for (const auto& point : points_)
        positions.push_back(point.position);

    const auto weights = PositionInterpolator::calculate(positions, x, depth, 4);
    if (weights.empty())
        return {};

    int outputLength = 0;
    for (const auto& weight : weights) {
        const auto& point = points_[weight.index];
        const auto converted = static_cast<int>(std::ceil(
            static_cast<double>(point.audio.getNumSamples()) * targetSampleRate / point.sampleRate));
        outputLength = std::max(outputLength, converted);
    }

    outputLength = std::clamp(outputLength, 1, static_cast<int>(targetSampleRate * maximumIRSeconds));
    juce::AudioBuffer<float> result(2, outputLength);
    result.clear();

    for (const auto& weight : weights) {
        const auto& point = points_[weight.index];
        const int sourceLength = point.audio.getNumSamples();
        const double sourceStep = point.sampleRate / targetSampleRate;

        for (int outputSample = 0; outputSample < outputLength; ++outputSample) {
            const double sourcePosition = static_cast<double>(outputSample) * sourceStep;
            const int index0 = static_cast<int>(sourcePosition);
            if (index0 >= sourceLength)
                break;
            const int index1 = std::min(index0 + 1, sourceLength - 1);
            const float fraction = static_cast<float>(sourcePosition - index0);

            for (int channel = 0; channel < 2; ++channel) {
                const float a = point.audio.getSample(channel, index0);
                const float b = point.audio.getSample(channel, index1);
                result.addSample(channel, outputSample, (a + (b - a) * fraction) * weight.weight);
            }
        }
    }
    return result;
}
}
