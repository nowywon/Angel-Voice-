#include "Parameters.h"
#include "PitchEngine.h"

namespace angel
{
const juce::StringArray delaySyncNames { "Free", "1/4", "1/8", "1/8 dotted", "1/16", "1/8 triplet" };

using Float = juce::AudioParameterFloat;
using Attr  = juce::AudioParameterFloatAttributes;

static juce::String fmt (float v, int dec, const juce::String& unit)
{
    return juce::String (v, dec) + (unit.isEmpty() ? "" : " " + unit);
}

static std::unique_ptr<Float> pct (const char* id, const char* name, float def)
{
    return std::make_unique<Float> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
        Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
              .withValueFromStringFunction ([] (const juce::String& t) { return t.retainCharacters ("0123456789.-").getFloatValue() / 100.0f; }));
}

static std::unique_ptr<Float> num (const char* id, const char* name, float lo, float hi, float def, float step,
                                   const juce::String& unit, int dec, float skewCentre = 0.0f)
{
    juce::NormalisableRange<float> r (lo, hi, step);
    if (skewCentre > 0.0f) r.setSkewForCentre (skewCentre);
    return std::make_unique<Float> (juce::ParameterID { id, 1 }, name, r, def,
        Attr().withStringFromValueFunction ([=] (float v, int) { return fmt (v, dec, unit); })
              .withValueFromStringFunction ([] (const juce::String& t) { return t.retainCharacters ("0123456789.-").getFloatValue(); }));
}

static std::unique_ptr<juce::AudioParameterBool> toggle (const char* id, const char* name, bool def)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace ids;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    // main macro controls
    p.push_back (pct (femininity, "Femininity", 0.60f));
    p.push_back (num (pitch, "Pitch", -12.0f, 12.0f, 4.0f, 0.01f, "st", 2));
    p.push_back (num (formant, "Formant", -12.0f, 12.0f, 1.0f, 0.01f, "st", 2));
    p.push_back (pct (brightness, "Brightness", 0.55f));
    p.push_back (pct (air, "Air", 0.50f));
    p.push_back (pct (tuneSpeed, "Auto-Tune Speed", 0.80f));
    p.push_back (pct (clarity, "Vocal Clarity", 0.55f));
    p.push_back (pct (width, "Stereo Width", 0.40f));
    p.push_back (pct (reverbMix, "Reverb", 0.20f));
    p.push_back (pct (delayMix, "Delay", 0.15f));

    // pitch engine
    p.push_back (toggle (engineOn, "Pitch Engine", true));
    p.push_back (num (fine, "Fine Tune", -100.0f, 100.0f, 0.0f, 0.1f, "ct", 1));
    p.push_back (pct (tuneStrength, "Tune Strength", 1.0f));
    {
        juce::StringArray keys; for (auto* k : kKeyNames) keys.add (k);
        p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { key, 1 }, "Key", keys, 0));
        juce::StringArray sc; for (auto& s : kScales) sc.add (s.name);
        p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { scale, 1 }, "Scale", sc, 0));
    }
    p.push_back (toggle (formantPreserve, "Formant Preserve", true));

    // voice character
    p.push_back (pct (thinness, "Thinness", 0.35f));
    p.push_back (pct (size, "Vocal Size", 0.40f));
    p.push_back (pct (resonance, "Resonance", 0.35f));

    // enhancement
    p.push_back (num (hpf, "High-Pass", 20.0f, 400.0f, 100.0f, 1.0f, "Hz", 0, 100.0f));
    p.push_back (pct (mudCut, "Mud Cut", 0.45f));
    p.push_back (pct (harshCut, "Harsh Control", 0.30f));
    p.push_back (pct (presence, "Presence", 0.40f));
    p.push_back (toggle (compOn, "Compressor On", true));
    p.push_back (pct (compAmount, "Compression", 0.40f));
    p.push_back (toggle (deessOn, "De-Esser On", true));
    p.push_back (pct (deessAmount, "De-Ess", 0.55f));
    p.push_back (num (deessFreq, "De-Ess Freq", 4000.0f, 10000.0f, 7000.0f, 10.0f, "Hz", 0, 6500.0f));
    p.push_back (toggle (satOn, "Saturation On", true));
    p.push_back (pct (saturation, "Saturation", 0.20f));

    // creative fx
    p.push_back (toggle (widthOn, "Width On", true));
    p.push_back (toggle (microOn, "Micro-Pitch On", true));
    p.push_back (pct (micro, "Micro-Pitch", 0.30f));
    p.push_back (toggle (chorusOn, "Chorus On", true));
    p.push_back (pct (chorus, "Chorus", 0.25f));
    p.push_back (toggle (textureOn, "Airy Texture On", true));
    p.push_back (pct (texture, "Airy Texture", 0.20f));
    p.push_back (toggle (reverbOn, "Reverb On", true));
    p.push_back (pct (reverbSize, "Reverb Size", 0.50f));
    p.push_back (pct (reverbDamp, "Reverb Damping", 0.50f));
    p.push_back (toggle (delayOn, "Delay On", true));
    p.push_back (num (delayTime, "Delay Time", 40.0f, 1000.0f, 300.0f, 1.0f, "ms", 0, 300.0f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { delaySync, 1 }, "Delay Sync", delaySyncNames, 2));
    p.push_back (pct (delayFeedback, "Delay Feedback", 0.35f));

    // output
    p.push_back (pct (mix, "Dry/Wet", 1.0f));
    p.push_back (num (output, "Output", -24.0f, 12.0f, 0.0f, 0.1f, "dB", 1));

    return { p.begin(), p.end() };
}

//==============================================================================
// FACTORY PRESETS. Values are real units (semitones, Hz, 0..1, choice index, 0/1).
// Anything not listed keeps its default. To add a preset, copy a block below.
const std::vector<PresetDef>& factoryPresets()
{
    using namespace ids;
    static const std::vector<PresetDef> presets = {
        { "SPAZMA INSPIRED", {
            { femininity, 0.72f }, { pitch, 5.0f }, { formant, 1.5f }, { brightness, 0.66f }, { air, 0.62f },
            { tuneSpeed, 0.88f }, { tuneStrength, 1.0f }, { clarity, 0.62f }, { width, 0.45f }, { reverbMix, 0.22f }, { delayMix, 0.15f },
            { thinness, 0.55f }, { size, 0.35f }, { resonance, 0.45f }, { hpf, 110.0f }, { mudCut, 0.5f }, { harshCut, 0.35f }, { presence, 0.45f },
            { compAmount, 0.5f }, { deessAmount, 0.6f }, { saturation, 0.25f },
            { microOn, 1 }, { micro, 0.30f }, { chorusOn, 1 }, { chorus, 0.25f }, { textureOn, 1 }, { texture, 0.25f },
            { reverbSize, 0.55f }, { delayTime, 300.0f }, { delaySync, 2 }, { delayFeedback, 0.35f } } },

        { "ANGEL", {
            { femininity, 0.85f }, { pitch, 9.0f }, { formant, 2.0f }, { brightness, 0.72f }, { air, 0.90f },
            { tuneSpeed, 0.60f }, { tuneStrength, 0.90f }, { clarity, 0.50f }, { width, 0.65f }, { reverbMix, 0.40f }, { delayMix, 0.25f },
            { thinness, 0.70f }, { size, 0.20f }, { resonance, 0.50f }, { hpf, 130.0f }, { mudCut, 0.55f }, { harshCut, 0.40f }, { presence, 0.35f },
            { compAmount, 0.40f }, { deessAmount, 0.65f }, { saturation, 0.12f },
            { microOn, 1 }, { micro, 0.40f }, { chorusOn, 1 }, { chorus, 0.35f }, { textureOn, 1 }, { texture, 0.50f },
            { reverbSize, 0.78f }, { reverbDamp, 0.60f }, { delayTime, 300.0f }, { delaySync, 3 }, { delayFeedback, 0.40f } } },

        { "UNDERGROUND TRAP", {
            { femininity, 0.50f }, { pitch, 4.0f }, { formant, 1.5f }, { brightness, 0.75f }, { air, 0.50f },
            { tuneSpeed, 1.0f }, { tuneStrength, 1.0f }, { clarity, 0.75f }, { width, 0.50f }, { reverbMix, 0.15f }, { delayMix, 0.20f },
            { thinness, 0.40f }, { size, 0.45f }, { resonance, 0.40f }, { hpf, 110.0f }, { mudCut, 0.55f }, { harshCut, 0.50f }, { presence, 0.65f },
            { compAmount, 0.70f }, { deessAmount, 0.70f }, { saturation, 0.50f },
            { microOn, 1 }, { micro, 0.25f }, { chorusOn, 0 }, { textureOn, 1 }, { texture, 0.15f },
            { reverbSize, 0.45f }, { delayTime, 300.0f }, { delaySync, 3 }, { delayFeedback, 0.30f } } },

        { "SOFT FEMININE", {
            { femininity, 0.80f }, { pitch, 5.0f }, { formant, 2.0f }, { brightness, 0.45f }, { air, 0.55f },
            { tuneSpeed, 0.55f }, { tuneStrength, 0.80f }, { clarity, 0.45f }, { width, 0.50f }, { reverbMix, 0.30f }, { delayMix, 0.10f },
            { thinness, 0.50f }, { size, 0.30f }, { resonance, 0.55f }, { hpf, 100.0f }, { mudCut, 0.45f }, { harshCut, 0.40f }, { presence, 0.30f },
            { compAmount, 0.35f }, { deessAmount, 0.60f }, { saturation, 0.10f },
            { microOn, 1 }, { micro, 0.20f }, { chorusOn, 1 }, { chorus, 0.30f }, { textureOn, 1 }, { texture, 0.20f },
            { reverbSize, 0.60f }, { delayTime, 300.0f }, { delaySync, 2 }, { delayFeedback, 0.30f } } },

        { "HIGH MELODY", {
            { femininity, 0.62f }, { pitch, 7.0f }, { formant, 2.0f }, { brightness, 0.62f }, { air, 0.55f },
            { tuneSpeed, 0.92f }, { tuneStrength, 1.0f }, { clarity, 0.60f }, { width, 0.45f }, { reverbMix, 0.25f }, { delayMix, 0.25f },
            { thinness, 0.50f }, { size, 0.35f }, { resonance, 0.40f }, { hpf, 120.0f }, { mudCut, 0.50f }, { harshCut, 0.35f }, { presence, 0.50f },
            { compAmount, 0.55f }, { deessAmount, 0.60f }, { saturation, 0.30f },
            { microOn, 1 }, { micro, 0.30f }, { chorusOn, 1 }, { chorus, 0.20f }, { textureOn, 0 },
            { reverbSize, 0.60f }, { delayTime, 300.0f }, { delaySync, 2 }, { delayFeedback, 0.38f } } },

        { "NATURAL HIGH", {
            { femininity, 0.25f }, { pitch, 2.0f }, { formant, 1.0f }, { brightness, 0.40f }, { air, 0.35f },
            { tuneSpeed, 0.35f }, { tuneStrength, 0.60f }, { clarity, 0.40f }, { width, 0.20f }, { reverbMix, 0.10f }, { delayMix, 0.0f },
            { thinness, 0.20f }, { size, 0.45f }, { resonance, 0.25f }, { hpf, 90.0f }, { mudCut, 0.35f }, { harshCut, 0.25f }, { presence, 0.30f },
            { compAmount, 0.30f }, { deessAmount, 0.45f }, { saturation, 0.10f },
            { microOn, 0 }, { chorusOn, 0 }, { textureOn, 0 }, { delayOn, 0 }, { reverbSize, 0.40f } } },
    };
    return presets;
}

void applyPreset (juce::AudioProcessorValueTreeState& apvts, const PresetDef& preset)
{
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());

    for (auto& kv : preset.values)
        if (auto* r = apvts.getParameter (kv.first))
            r->setValueNotifyingHost (r->convertTo0to1 (kv.second));
}
} // namespace angel
