#pragma once
#include "PositionInterpolator.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>

namespace cabmicir {
class IRLibrary {
public:
    bool loadFiles(const juce::Array<juce::File>& files, juce::String& error);
    void clear();
    bool isEmpty() const noexcept { return points_.empty(); }
    int getNumIRs() const noexcept { return static_cast<int>(points_.size()); }
    juce::String getSummary() const;
    juce::AudioBuffer<float> createInterpolated(float x, float depth, double targetSampleRate) const;
private:
    struct IRPoint {
        PositionPoint position;
        double sampleRate = 44100.0;
        juce::String name;
        juce::AudioBuffer<float> audio;
    };
    static bool parseTaggedValue(const juce::String& name, const juce::String& tag, float& value);
    std::vector<IRPoint> points_;
};
}
