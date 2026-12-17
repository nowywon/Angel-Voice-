#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "PitchEngine.h"
#include "VoiceChain.h"
#include "FxChain.h"

class AngelVoiceProcessor : public juce::AudioProcessor
{
public:
    AngelVoiceProcessor();
    ~AngelVoiceProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ANGEL VOICE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return (int) angel::factoryPresets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // presets (used by the editor)
    void loadFactoryPreset (int index);
    static juce::File getUserPresetDir();
    juce::Array<juce::File> getUserPresetFiles() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);

    float getDetectedMidi() const { return engine.dispInMidi.load(); }
    float getOutputMidi() const   { return engine.dispOutMidi.load(); }
    int   getLatencyMs() const    { return (int) std::lround (1000.0 * engine.getLatency() / std::max (1.0, sr)); }

    juce::AudioProcessorValueTreeState apvts;
    juce::String currentPresetName { "SPAZMA INSPIRED" };

private:
    std::atomic<float>* raw (const char* id) const { return apvts.getRawParameterValue (id); }
    float rv (const char* id) const { return raw (id)->load(); }
    bool  rb (const char* id) const { return raw (id)->load() > 0.5f; }

    static constexpr int kChunk = angel::FxChain::kChunk;

    double sr = 44100.0;
    int currentProgram = 0;

    angel::PitchEngine engine;
    angel::VoiceChain  voice;
    angel::FxChain     fx;
    angel::DelayLine   dryL, dryR;
    angel::Ramp        rBypass, rMix;

    // block-rate smoothed values
    bool smInit = false;
    float smPitch = 0, smFormant = 0, smOut = 0, smMix = 1;
    angel::VoiceChain::Params smVoice;
    angel::FxChain::Params    smFx;
    float limGain = 1.0f, limRel = 0.001f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AngelVoiceProcessor)
};
