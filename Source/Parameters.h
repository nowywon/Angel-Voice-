#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace ids
{
#define AV_ID(name) inline constexpr const char* name = #name;
// main
AV_ID (femininity) AV_ID (pitch) AV_ID (formant) AV_ID (brightness) AV_ID (air)
AV_ID (tuneSpeed) AV_ID (clarity) AV_ID (width) AV_ID (reverbMix) AV_ID (delayMix)
// pitch engine
AV_ID (engineOn) AV_ID (fine) AV_ID (tuneStrength) AV_ID (key) AV_ID (scale) AV_ID (formantPreserve)
// voice character
AV_ID (thinness) AV_ID (size) AV_ID (resonance)
// enhance
AV_ID (hpf) AV_ID (mudCut) AV_ID (harshCut) AV_ID (presence)
AV_ID (compOn) AV_ID (compAmount) AV_ID (deessOn) AV_ID (deessAmount) AV_ID (deessFreq) AV_ID (satOn) AV_ID (saturation)
// fx
AV_ID (widthOn) AV_ID (microOn) AV_ID (micro) AV_ID (chorusOn) AV_ID (chorus) AV_ID (textureOn) AV_ID (texture)
AV_ID (reverbOn) AV_ID (reverbSize) AV_ID (reverbDamp)
AV_ID (delayOn) AV_ID (delayTime) AV_ID (delaySync) AV_ID (delayFeedback)
// output
AV_ID (mix) AV_ID (output)
#undef AV_ID
}

namespace angel
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

struct PresetDef
{
    const char* name;
    std::vector<std::pair<const char*, float>> values; // real (denormalised) values; choice = index; bool = 0/1
};

const std::vector<PresetDef>& factoryPresets();

// resets every parameter to default then applies the preset overrides
void applyPreset (juce::AudioProcessorValueTreeState& apvts, const PresetDef& preset);

extern const juce::StringArray delaySyncNames;
} // namespace angel
