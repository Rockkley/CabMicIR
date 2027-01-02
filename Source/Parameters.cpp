#include "Parameters.h"

namespace cabmicir
{
namespace
{
using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

void addBool (Layout& layout, const juce::String& id, const juce::String& name, bool value, int version = 1)
{
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, version }, name, value));
}

void addFloat (Layout& layout, const juce::String& id, const juce::String& name,
               juce::NormalisableRange<float> range, float value, int version = 1)
{
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, version }, name, range, value));
}
}

juce::String slotParameterId (int slot, const char* suffix)
{
    return "irSlot" + juce::String (slot + 1) + suffix;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Layout layout;
    addBool (layout, "bypass", "Bypass", false);
    addFloat (layout, "dryWet", "Dry / Wet", { 0.0f, 100.0f, 0.01f }, 100.0f);
    addFloat (layout, "outputGainDb", "Output Gain", { -24.0f, 12.0f, 0.01f }, 0.0f);
    addBool (layout, "distanceGainEnabled", "Distance Controls IR Gain", true);
    addBool (layout, "distanceDelayEnabled", "Distance Controls IR Delay", true);
    addFloat (layout, "maxDelayMs", "Maximum Distance Delay", { 0.0f, 24.0f, 0.1f }, 24.0f, 2);
    addBool (layout, "alignOnsets", "Align IR Onsets", false, 2);
    addBool (layout, "panFollowsPosition", "Pan Follows IR Position", false, 3);
    addFloat (layout, "phaseToleranceDegrees", "Phase Alignment Tolerance", { 0.0f, 90.0f, 1.0f }, 35.0f);

    for (int slot = 0; slot < 8; ++slot)
    {
        const auto name = "IR " + juce::String (slot + 1);
        addBool (layout, slotParameterId (slot, "Solo"), name + " Solo", false);
        addBool (layout, slotParameterId (slot, "Mute"), name + " Mute", false);
        addFloat (layout, slotParameterId (slot, "Pan"), name + " Pan", { -1.0f, 1.0f, 0.001f }, 0.0f);
        addBool (layout, slotParameterId (slot, "Phase"), name + " Invert Phase", false);
        addFloat (layout, slotParameterId (slot, "VolumeDb"), name + " Volume", { -24.0f, 12.0f, 0.01f }, 0.0f);
        addFloat (layout, slotParameterId (slot, "LowPassHz"), name + " Low-pass",
                  { 500.0f, 20000.0f, 1.0f, 0.35f }, 20000.0f);
        addFloat (layout, slotParameterId (slot, "HighPassHz"), name + " High-pass",
                  { 0.0f, 2000.0f, 1.0f, 0.35f }, 0.0f);
    }

    addBool (layout, "micAEnabled", "Mic Enabled", true);
    addFloat (layout, "micAX", "Mic X Position", { 0.0f, 100.0f, 0.01f }, 50.0f);
    addFloat (layout, "micAY", "Mic Y Position", { 0.0f, 100.0f, 0.01f }, 50.0f);
    addFloat (layout, "micADepthCm", "Mic Depth", { 0.0f, 100.0f, 0.01f }, 0.0f);
    addFloat (layout, "micAGainDb", "Mic Gain", { -60.0f, 12.0f, 0.01f }, 0.0f);
    addFloat (layout, "micAPan", "Mic Pan", { -1.0f, 1.0f, 0.001f }, 0.0f);
    addBool (layout, "micAPolarity", "Mic Invert Polarity", false);
    addFloat (layout, "micADelayMs", "Mic Delay", { 0.0f, 20.0f, 0.001f }, 0.0f);
    addBool (layout, "micAUseDepthDelay", "Mic Use Depth Delay", true);
    return layout;
}
} // namespace cabmicir
