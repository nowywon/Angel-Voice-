#pragma once
#include "DspUtils.h"

namespace angel
{
//==============================================================================
// Mono vocal enhancement chain:
// HPF -> low shelf (thin/size) -> mud cut -> resonance -> harsh cut -> presence
//     -> compressor -> saturation -> brightness shelf -> air shelf + exciter -> de-esser
class VoiceChain
{
public:
    struct Params
    {
        float hpfHz = 90, lowShelfDb = 0, mudDb = 0, resonanceDb = 0, harshDb = 0, presenceDb = 0;
        float brightDb = 0, airDb = 0, exciter = 0;
        float compAmount = 0; bool compOn = true;
        float deEssAmount = 0, deEssFreq = 7000; bool deEssOn = true;
        float sat = 0; bool satOn = true;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        compAtk = std::exp (-1.0f / (float) (0.008 * sr));
        compRel = std::exp (-1.0f / (float) (0.120 * sr));
        dsAtk   = 1.0f - std::exp (-1.0f / (float) (0.0003 * sr));
        dsRel   = 1.0f - std::exp (-1.0f / (float) (0.030 * sr));
        dsGrAtk = std::exp (-1.0f / (float) (0.001 * sr));
        dsGrRel = std::exp (-1.0f / (float) (0.040 * sr));
        dcCoef  = 1.0f - std::exp (-2.0f * (float) kPi * 15.0f / (float) sr);
        for (auto* r : { &rComp, &rDs, &rSat }) r->prepare (sr, 15.0f);
        reset();
        forceUpdate = true;
    }

    void reset()
    {
        for (auto* b : { &hp1, &hp2, &lowSh, &mud, &reson, &harsh, &pres, &bright, &air, &exHp1, &exHp2, &dsBand })
            b->reset();
        grDb = 0; dsEnv = 0; dsGr = 0; dcState = 0;
    }

    void setParams (const Params& n)
    {
        auto ch = [this] (float a, float b) { return forceUpdate || std::abs (a - b) > 1.0e-4f; };
        if (ch (n.hpfHz, p.hpfHz))
        {
            hp1.setHighPass (sr, n.hpfHz, 0.5412);
            hp2.setHighPass (sr, n.hpfHz, 1.3066);
        }
        if (ch (n.lowShelfDb, p.lowShelfDb)) lowSh.setLowShelf (sr, 220.0, 0.7, n.lowShelfDb);
        if (ch (n.mudDb, p.mudDb))           mud.setPeaking (sr, 280.0, 0.9, n.mudDb);
        if (ch (n.resonanceDb, p.resonanceDb)) reson.setPeaking (sr, 1700.0, 1.0, n.resonanceDb);
        if (ch (n.harshDb, p.harshDb))       harsh.setPeaking (sr, 4300.0, 1.6, n.harshDb);
        if (ch (n.presenceDb, p.presenceDb)) pres.setPeaking (sr, 3000.0, 0.7, n.presenceDb);
        if (ch (n.brightDb, p.brightDb))     bright.setHighShelf (sr, 6500.0, 0.7, n.brightDb);
        if (ch (n.airDb, p.airDb))           air.setHighShelf (sr, 12000.0, 0.7, n.airDb);
        if (forceUpdate)
        {
            exHp1.setHighPass (sr, 5500.0, 0.7071);
            exHp2.setHighPass (sr, 9000.0, 0.7071);
        }
        if (ch (n.deEssFreq, p.deEssFreq)) dsBand.setBandPass (sr, n.deEssFreq, 1.4);

        const float a = n.compAmount;
        cThr = -10.0f - 16.0f * a;
        cRatio = 1.5f + 3.5f * a;
        cMakeup = -cThr * (1.0f - 1.0f / cRatio) * 0.45f;

        p = n; forceUpdate = false;
    }

    inline float process (float x)
    {
        // --- tone EQ
        float y = hp2.process (hp1.process (x));
        y = lowSh.process (y);
        y = mud.process (y);
        y = reson.process (y);
        y = harsh.process (y);
        y = pres.process (y);

        // --- transparent compressor (soft knee, log-domain smoothing, auto make-up)
        {
            const float lv = gainToDb (std::abs (y));
            const float over = lv - cThr, knee = 8.0f, slope = 1.0f / cRatio - 1.0f;
            float gr = 0.0f;
            if (2.0f * over > -knee)
                gr = (2.0f * std::abs (over) <= knee) ? slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee)
                                                     : slope * over;
            const float c = gr < grDb ? compAtk : compRel;
            grDb = c * grDb + (1.0f - c) * gr;
            const float yc = y * dbToGain (grDb + cMakeup);
            const float m = rComp.next (p.compOn && p.compAmount > 0.005f ? 1.0f : 0.0f);
            y += (yc - y) * m;
        }

        // --- subtle saturation (tanh + slight asymmetry, DC blocked)
        {
            const float s = p.sat, drive = 1.0f + 3.5f * s;
            const float biased = y + 0.12f * s * y * y;
            const float sat = std::tanh (drive * biased) / (0.8f * drive + 0.2f);
            dcState += dcCoef * (sat - dcState);
            const float ys = sat - dcState;
            const float m = rSat.next (p.satOn && s > 0.005f ? s : 0.0f);
            y = y * (1.0f - m) + ys * m;
        }

        // --- brightness + air
        y = bright.process (y);
        y = air.process (y);
        if (p.exciter > 0.001f)
        {
            const float e = exHp1.process (y);
            const float ex = exHp2.process (std::abs (e));
            y += ex * (6.0f * p.exciter);
        }

        // --- de-esser (band-split, only the sibilant band is attenuated)
        {
            const float b = dsBand.process (y);
            const float a = std::abs (b);
            dsEnv += (a > dsEnv ? dsAtk : dsRel) * (a - dsEnv);
            const float thr = -34.0f + (1.0f - p.deEssAmount) * 18.0f;
            const float over = std::max (0.0f, gainToDb (dsEnv) - thr);
            const float gr = std::max (-0.75f * over, -14.0f * p.deEssAmount);
            const float c = gr < dsGr ? dsGrAtk : dsGrRel;
            dsGr = c * dsGr + (1.0f - c) * gr;
            const float g = dbToGain (dsGr);
            const float m = rDs.next (p.deEssOn ? 1.0f : 0.0f);
            y -= b * (1.0f - g) * m;
        }
        return y;
    }

private:
    double sr = 44100.0;
    Params p;
    bool forceUpdate = true;
    Biquad hp1, hp2, lowSh, mud, reson, harsh, pres, bright, air, exHp1, exHp2, dsBand;
    float compAtk = 0.99f, compRel = 0.999f, grDb = 0, cThr = -10, cRatio = 2, cMakeup = 0;
    float dsAtk = 0.1f, dsRel = 0.001f, dsGrAtk = 0.9f, dsGrRel = 0.999f, dsEnv = 0, dsGr = 0;
    float dcCoef = 0.002f, dcState = 0;
    Ramp rComp, rDs, rSat;
};
} // namespace angel
