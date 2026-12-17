#pragma once
#include "DspUtils.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace angel
{
//==============================================================================
// Two-tap pitch shifter (delay-line "detune") used for the micro-pitch effect
class Detuner
{
public:
    void prepare (double sr)
    {
        W = (float) (0.030 * sr);
        dl.prepare ((int) W + 16);
        phase = 0.0f;
    }
    void clear() { dl.clear(); phase = 0.0f; }
    inline float process (float x, float ratio)
    {
        dl.write (x);
        phase += (1.0f - ratio) / W;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f; p2 -= std::floor (p2);
        const float g1 = 0.5f - 0.5f * std::cos (2.0f * (float) kPi * phase);
        const float g2 = 1.0f - g1;
        return g1 * dl.readCubic (phase * W + 3.0f) + g2 * dl.readCubic (p2 * W + 3.0f);
    }
private:
    DelayLine dl; float W = 1000.0f, phase = 0.0f;
};

//==============================================================================
// Stereo creative effects: micro-pitch, chorus, width, airy texture, delay, reverb
class FxChain
{
public:
    static constexpr int kChunk = 64;

    struct Params
    {
        float width = 0;      bool widthOn = true;
        float micro = 0;      bool microOn = false;
        float chorus = 0;     bool chorusOn = false;
        float texture = 0;    bool textureOn = false;
        float revMix = 0, revSize = 0.5f, revDamp = 0.5f; bool revOn = true;
        float delMix = 0, delMs = 300, delFb = 0.35f;     bool delOn = true;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        detL.prepare (sr); detR.prepare (sr);
        chL.prepare ((int) (0.05 * sr)); chR.prepare ((int) (0.05 * sr));
        preDelay.prepare ((int) (0.05 * sr));
        dlyL.prepare ((int) (2.1 * sr)); dlyR.prepare ((int) (2.1 * sr));
        const int base[4] = { 113, 181, 281, 419 }, base2[4] = { 131, 199, 311, 457 };
        for (int i = 0; i < 4; ++i)
        {
            apL[i].prepare ((int) (base[i]  * sr / 44100.0), 0.5f);
            apR[i].prepare ((int) (base2[i] * sr / 44100.0), 0.5f);
        }
        sideHp.setHighPass (sr, 250.0, 0.7071);
        noiseHpL.setHighPass (sr, 6000.0, 0.7071); noiseHpR.setHighPass (sr, 6000.0, 0.7071);
        noiseLpL.setLowPass  (sr, 15000.0, 0.7071); noiseLpR.setLowPass (sr, 15000.0, 0.7071);
        revHp.setHighPass (sr, 220.0, 0.7071); revLp.setLowPass (sr, 9000.0, 0.7071);
        for (auto* b : { &fbHpL, &fbHpR }) b->setHighPass (sr, 160.0, 0.7071);
        for (auto* b : { &fbLpL, &fbLpR }) b->setLowPass (sr, 5500.0, 0.7071);
        for (auto* r : { &rWidth, &rMicro, &rChorus, &rTex, &rRev, &rDel }) r->prepare (sr, 20.0f);
        envAtk = 1.0f - std::exp (-1.0f / (float) (0.004 * sr));
        envRel = 1.0f - std::exp (-1.0f / (float) (0.080 * sr));
        delSmooth = 1.0f - std::exp (-1.0f / (float) (0.060 * sr));
        reverb.reset();
        reset();
    }

    void reset()
    {
        for (auto* d : { &detL, &detR }) d->clear();
        for (auto* d : { &chL, &chR, &preDelay, &dlyL, &dlyR }) d->clear();
        for (auto& a : apL) a.clear();
        for (auto& a : apR) a.clear();
        for (auto* b : { &sideHp, &noiseHpL, &noiseHpR, &noiseLpL, &noiseLpR, &revHp, &revLp, &fbHpL, &fbHpR, &fbLpL, &fbLpR }) b->reset();
        reverb.reset();
        lfo1 = 0.0; lfo2 = 0.37; env = 0; curDelay = 0;
    }

    void setParams (const Params& n)
    {
        if (std::abs (n.revSize - p.revSize) > 1e-4f || std::abs (n.revDamp - p.revDamp) > 1e-4f || firstSet)
        {
            juce::Reverb::Parameters rp;
            rp.roomSize = 0.30f + 0.65f * n.revSize;
            rp.damping  = 0.25f + 0.65f * n.revDamp;
            rp.wetLevel = 1.0f / 3.0f * kReverbTrim;
            rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
            reverb.setParameters (rp);
        }
        p = n;
        if (firstSet) curDelay = p.delMs * 0.001f * (float) sr;
        firstSet = false;
    }

    // mono input -> stereo output, n <= kChunk
    void process (const float* in, float* outL, float* outR, int n)
    {
        const float srF = (float) sr;
        const float delTarget = std::min (p.delMs * 0.001f * srF, 2.0f * srF);
        float revSendL[kChunk], revSendR[kChunk];

        for (int i = 0; i < n; ++i)
        {
            const float x = in[i];
            float L = x, R = x;

            // ---- micro pitch (opposite detune on each side)
            {
                const float m = rMicro.next (p.microOn ? p.micro : 0.0f);
                if (m > 0.001f)
                {
                    const float cents = 5.0f + 11.0f * m;
                    const float up = std::exp2 (cents / 1200.0f), dn = std::exp2 (-cents / 1200.0f);
                    const float a = detL.process (x, up), b = detR.process (x, dn);
                    const float mix = 0.55f * m;
                    L = x * (1.0f - mix * 0.6f) + a * mix;
                    R = x * (1.0f - mix * 0.6f) + b * mix;
                }
                else { detL.process (x, 1.0f); detR.process (x, 1.0f); }
            }

            // ---- chorus (2 voices, one per side)
            {
                chL.write (L); chR.write (R);
                lfo1 += 0.33 / sr; if (lfo1 >= 1.0) lfo1 -= 1.0;
                lfo2 += 0.27 / sr; if (lfo2 >= 1.0) lfo2 -= 1.0;
                const float m = rChorus.next (p.chorusOn ? p.chorus : 0.0f);
                if (m > 0.001f)
                {
                    const float depth = (0.0025f + 0.0030f * m) * srF;
                    const float dL = 0.013f * srF + depth * std::sin ((float) (2.0 * kPi * lfo1));
                    const float dR = 0.016f * srF + depth * std::sin ((float) (2.0 * kPi * lfo2) + 1.3f);
                    const float comp = 1.0f / (1.0f + 0.5f * m);
                    L = (L + 0.5f * m * chL.readCubic (dL)) * comp;
                    R = (R + 0.5f * m * chR.readCubic (dR)) * comp;
                }
            }

            // ---- stereo widening: decorrelated side signal + side gain
            {
                const float w = rWidth.next (p.widthOn ? p.width : 0.0f);
                const float mono = 0.5f * (L + R);
                float a = mono, b = mono;
                for (int k = 0; k < 4; ++k) { a = apL[k].process (a); b = apR[k].process (b); }
                const float side = sideHp.process (0.5f * (a - b));
                float mid = 0.5f * (L + R), sd = 0.5f * (L - R);
                sd = sd * (1.0f + 0.6f * w) + side * (0.9f * w);
                L = mid + sd; R = mid - sd;
            }

            // ---- airy texture: high-passed noise following the voice envelope
            {
                const float a = std::abs (x);
                env += (a > env ? envAtk : envRel) * (a - env);
                const float t = rTex.next (p.textureOn ? p.texture : 0.0f);
                const float nl = noiseLpL.process (noiseHpL.process (rnd()));
                const float nr = noiseLpR.process (noiseHpR.process (rnd()));
                const float g = t * 1.4f * std::min (env * 4.0f, 0.5f);
                L += nl * g; R += nr * g;
            }

            // ---- ping-pong delay (tone-filtered feedback)
            {
                curDelay += delSmooth * (delTarget - curDelay);
                const float d = std::max (curDelay, 32.0f);
                const float dl = dlyL.readCubic (d), dr = dlyR.readCubic (d);
                const float fb = clampf (p.delFb, 0.0f, 0.88f);
                const float in2 = 0.5f * (L + R);
                dlyL.write (in2 + fb * fbLpR.process (fbHpR.process (dr)));
                dlyR.write (fb * fbLpL.process (fbHpL.process (dl)));
                const float m = rDel.next (p.delOn ? p.delMix : 0.0f);
                L += dl * m * 0.8f; R += dr * m * 0.8f;
            }

            // ---- reverb send (pre-delay + filtering), return added below
            {
                const float s = 0.5f * (L + R);
                preDelay.write (revLp.process (revHp.process (s)));
                const float sd = preDelay.readLinear (0.015f * srF);
                revSendL[i] = revSendR[i] = sd;
            }
            outL[i] = L; outR[i] = R;
        }

        // ---- reverb
        reverb.processStereo (revSendL, revSendR, n);
        for (int i = 0; i < n; ++i)
        {
            const float m = rRev.next (p.revOn ? p.revMix : 0.0f);
            outL[i] += revSendL[i] * m * 1.5f;
            outR[i] += revSendR[i] * m * 1.5f;
        }
    }

    static constexpr float kReverbTrim = 1.0f;

private:
    inline float rnd()
    {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (float) (int32_t) seed * (1.0f / 2147483648.0f);
    }

    double sr = 44100.0;
    Params p; bool firstSet = true;
    Detuner detL, detR;
    DelayLine chL, chR, preDelay, dlyL, dlyR;
    Allpass apL[4], apR[4];
    Biquad sideHp, noiseHpL, noiseHpR, noiseLpL, noiseLpR, revHp, revLp, fbHpL, fbHpR, fbLpL, fbLpR;
    Ramp rWidth, rMicro, rChorus, rTex, rRev, rDel;
    juce::Reverb reverb;
    double lfo1 = 0, lfo2 = 0.37;
    float env = 0, envAtk = 0.01f, envRel = 0.001f, curDelay = 0, delSmooth = 0.001f;
    uint32_t seed = 0x1234567u;
};
} // namespace angel
