#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace angel;

AngelVoiceProcessor::AngelVoiceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ANGELVOICE", createParameterLayout())
{
    applyPreset (apvts, factoryPresets()[0]);
}

bool AngelVoiceProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet(), i = l.getMainInputChannelSet();
    if (o != juce::AudioChannelSet::mono() && o != juce::AudioChannelSet::stereo()) return false;
    return o == i;
}

void AngelVoiceProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    engine.prepare (sr);
    voice.prepare (sr);
    fx.prepare (sr);
    dryL.prepare (engine.getLatency() + 16);
    dryR.prepare (engine.getLatency() + 16);
    rBypass.prepare (sr, 20.0f); rMix.prepare (sr, 20.0f);
    limRel = 1.0f - std::exp (-1.0f / (float) (0.100 * sr));
    limGain = 1.0f;
    smInit = false;
    setLatencySamples (engine.getLatency());
}

//==============================================================================
void AngelVoiceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, numSamples);
    if (numIn == 0 || numOut == 0) return;

    // ---- read parameters (once per block)
    using namespace ids;
    const float fem = rv (femininity), size_ = rv (ids::size), clar = rv (clarity);
    const float tPitch   = rv (pitch) + rv (fine) / 100.0f;
    const float tFormant = rv (formant) + fem * 3.0f + (0.5f - size_) * 4.0f;

    VoiceChain::Params v;
    v.hpfHz       = rv (hpf);
    v.lowShelfDb  = -rv (thinness) * 9.0f + (size_ - 0.5f) * 8.0f - fem * 2.0f;
    v.mudDb       = -(rv (mudCut) * 7.0f + clar * 3.0f);
    v.resonanceDb = rv (resonance) * 5.0f;
    v.harshDb     = -(rv (harshCut) * 7.0f + clar * 1.5f);
    v.presenceDb  = rv (presence) * 5.0f + clar * 2.5f + fem * 1.0f;
    v.brightDb    = rv (brightness) * 8.0f + fem * 2.0f;
    v.airDb       = rv (air) * 8.0f;
    v.exciter     = rv (air) * 0.6f;
    v.compAmount  = rv (compAmount);  v.compOn  = rb (compOn);
    v.deEssAmount = rv (deessAmount); v.deEssFreq = rv (deessFreq); v.deEssOn = rb (deessOn);
    v.sat         = rv (saturation);  v.satOn   = rb (satOn);

    double bpm = 140.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) if (*b > 20.0 && *b < 400.0) bpm = *b;
    static const float beats[6] = { 0.0f, 1.0f, 0.5f, 0.75f, 0.25f, 1.0f / 3.0f };
    const int sync = (int) rv (delaySync);
    FxChain::Params f;
    f.width = rv (width);       f.widthOn = rb (widthOn);
    f.micro = rv (micro);       f.microOn = rb (microOn);
    f.chorus = rv (chorus);     f.chorusOn = rb (chorusOn);
    f.texture = rv (texture);   f.textureOn = rb (textureOn);
    f.revMix = rv (reverbMix);  f.revSize = rv (reverbSize); f.revDamp = rv (reverbDamp); f.revOn = rb (reverbOn);
    f.delMix = rv (delayMix);   f.delFb = rv (delayFeedback); f.delOn = rb (delayOn);
    f.delMs  = (sync <= 0 || sync > 5) ? rv (delayTime) : (float) (60000.0 / bpm) * beats[sync];

    PitchEngine::Settings es;
    es.preserveFormants = rb (formantPreserve);
    es.strength = rv (tuneStrength);
    es.speed    = rv (tuneSpeed);
    es.key      = (int) rv (key);
    es.scaleIndex = (int) rv (scale);
    es.enabled  = true;
    const bool pitchEngineOn = rb (ids::engineOn);
    const float tMix = rv (mix), tOut = rv (output);

    if (! smInit)
    {
        smPitch = tPitch; smFormant = tFormant; smOut = tOut; smMix = tMix;
        smVoice = v; smFx = f; smInit = true;
        voice.setParams (smVoice); fx.setParams (smFx);
    }

    float* ch0 = buffer.getWritePointer (0);
    float* ch1 = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    const bool stereoIn = numIn > 1;
    const int latency = engine.getLatency();

    for (int start = 0; start < numSamples; start += kChunk)
    {
        const int n = std::min (kChunk, numSamples - start);
        const float k = 1.0f - std::exp (-(float) n / (float) (0.030 * sr));
        auto sl = [k] (float& s, float t) { s += k * (t - s); };

        sl (smPitch, tPitch); sl (smFormant, tFormant); sl (smOut, tOut); sl (smMix, tMix);
        sl (smVoice.hpfHz, v.hpfHz);       sl (smVoice.lowShelfDb, v.lowShelfDb); sl (smVoice.mudDb, v.mudDb);
        sl (smVoice.resonanceDb, v.resonanceDb); sl (smVoice.harshDb, v.harshDb); sl (smVoice.presenceDb, v.presenceDb);
        sl (smVoice.brightDb, v.brightDb); sl (smVoice.airDb, v.airDb);           sl (smVoice.exciter, v.exciter);
        sl (smVoice.compAmount, v.compAmount); sl (smVoice.deEssAmount, v.deEssAmount); sl (smVoice.deEssFreq, v.deEssFreq);
        sl (smVoice.sat, v.sat);
        smVoice.compOn = v.compOn; smVoice.deEssOn = v.deEssOn; smVoice.satOn = v.satOn;
        voice.setParams (smVoice);

        sl (smFx.width, f.width); sl (smFx.micro, f.micro); sl (smFx.chorus, f.chorus); sl (smFx.texture, f.texture);
        sl (smFx.revMix, f.revMix); sl (smFx.revSize, f.revSize); sl (smFx.revDamp, f.revDamp);
        sl (smFx.delMix, f.delMix); sl (smFx.delFb, f.delFb); smFx.delMs = f.delMs;
        smFx.widthOn = f.widthOn; smFx.microOn = f.microOn; smFx.chorusOn = f.chorusOn; smFx.textureOn = f.textureOn;
        smFx.revOn = f.revOn; smFx.delOn = f.delOn;
        fx.setParams (smFx);

        es.shiftSemis = smPitch; es.formantSemis = smFormant;
        engine.setSettings (es);

        float mono[kChunk], outL[kChunk], outR[kChunk], dryOutL[kChunk], dryOutR[kChunk];
        for (int i = 0; i < n; ++i)
        {
            const float l = ch0[start + i], r = stereoIn ? buffer.getReadPointer (1)[start + i] : l;
            dryL.write (l); dryR.write (r);
            dryOutL[i] = dryL.readLinear ((float) latency);
            dryOutR[i] = dryR.readLinear ((float) latency);

            const float x = stereoIn ? 0.5f * (l + r) : l;
            float y = engine.process (x);
            const float bp = rBypass.next (pitchEngineOn ? 0.0f : 1.0f);
            y += (engine.delayedInput() - y) * bp;
            mono[i] = voice.process (y);
        }

        fx.process (mono, outL, outR, n);

        const float og = juce::Decibels::decibelsToGain (smOut);
        for (int i = 0; i < n; ++i)
        {
            const float m = rMix.next (smMix);
            float L = (dryOutL[i] * (1.0f - m) + outL[i] * m) * og;
            float R = (dryOutR[i] * (1.0f - m) + outR[i] * m) * og;
            if (! ch1) L = 0.5f * (L + R);

            // safety limiter (ceiling -0.3 dB)
            const float peak = std::max (std::abs (L), std::abs (R));
            const float target = peak > 0.966f ? 0.966f / peak : 1.0f;
            if (target < limGain) limGain = target; else limGain += limRel * (target - limGain);
            L = juce::jlimit (-1.0f, 1.0f, L * limGain);
            R = juce::jlimit (-1.0f, 1.0f, R * limGain);

            ch0[start + i] = L;
            if (ch1) ch1[start + i] = R;
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* AngelVoiceProcessor::createEditor() { return new AngelVoiceEditor (*this); }

void AngelVoiceProcessor::setCurrentProgram (int index)
{
    if (index == currentProgram || index < 0 || index >= getNumPrograms()) return;
    loadFactoryPreset (index);
}

const juce::String AngelVoiceProcessor::getProgramName (int index)
{
    auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void AngelVoiceProcessor::loadFactoryPreset (int index)
{
    auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size()) return;
    currentProgram = index;
    currentPresetName = p[(size_t) index].name;
    applyPreset (apvts, p[(size_t) index]);
}

juce::File AngelVoiceProcessor::getUserPresetDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("ANGEL VOICE").getChildFile ("Presets");
}

juce::Array<juce::File> AngelVoiceProcessor::getUserPresetFiles() const
{
    auto dir = getUserPresetDir();
    juce::Array<juce::File> files;
    if (dir.isDirectory()) files = dir.findChildFiles (juce::File::findFiles, false, "*.avpreset");
    files.sort();
    return files;
}

bool AngelVoiceProcessor::saveUserPreset (const juce::String& name)
{
    auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto dir = getUserPresetDir();
    if (! dir.createDirectory()) return false;
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return false;
    currentPresetName = clean;
    return xml->writeTo (dir.getChildFile (clean + ".avpreset"));
}

bool AngelVoiceProcessor::loadUserPreset (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPresetName = file.getFileNameWithoutExtension();
            return true;
        }
    return false;
}

void AngelVoiceProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("presetName", currentPresetName, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void AngelVoiceProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            currentProgram = (int) vt.getProperty ("program", 0);
            currentPresetName = vt.getProperty ("presetName", "").toString();
            apvts.replaceState (vt);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AngelVoiceProcessor(); }
