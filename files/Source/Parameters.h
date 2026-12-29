#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace cabmicir
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
juce::String slotParameterId (int slot, const char* suffix);   // "irSlot3Pan"
}
