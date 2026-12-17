#pragma once
#include "DspUtils.h"
#include <array>
#include <atomic>

namespace angel
{
//==============================================================================
// Scales
constexpr uint16_t scaleMask (std::initializer_list<int> l)
{
    uint16_t m = 0;
    for (int i : l) m = (uint16_t) (m | (1u << i));
    return m;
}

struct ScaleDef { const char* name; uint16_t mask; };
inline const ScaleDef kScales[] = {
    { "Chromatic",        0x0FFF },
    { "Major",            scaleMask ({ 0, 2, 4, 5, 7, 9, 11 }) },
    { "Minor",            scaleMask ({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "Harmonic Minor",   scaleMask ({ 0, 2, 3, 5, 7, 8, 11 }) },
    { "Dorian",           scaleMask ({ 0, 2, 3, 5, 7, 9, 10 }) },
    { "Pentatonic Minor", scaleMask ({ 0, 3, 5, 7, 10 }) },
    { "Pentatonic Major", scaleMask ({ 0, 2, 4, 7, 9 }) },
    { "Blues",            scaleMask ({ 0, 3, 5, 6, 7, 10 }) },
};
constexpr int kNumScales = (int) (sizeof (kScales) / sizeof (kScales[0]));
inline const char* const kKeyNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

// midiNote may be fractional; returns the nearest allowed (integer) MIDI note
inline double quantizeToScale (double midiNote, int key, uint16_t mask)
{
    if (mask == 0x0FFF) return std::round (midiNote);
    const int base = (int) std::floor (midiNote);
    double best = std::round (midiNote), bd = 1.0e9;
    for (int n = base - 3; n <= base + 4; ++n)
    {
        const int pc = (((n - key) % 12) + 12) % 12;
        if (mask & (1u << pc))
        {
            const double d = std::abs (midiNote - (double) n);
            if (d < bd) { bd = d; best = (double) n; }
        }
    }
    return best;
}

//==============================================================================
// YIN fundamental frequency estimator working on a 12 kHz-ish decimated signal
class YinDetector
{
public:
    struct Result { bool voiced = false; float period = 0.0f; };

    void prepare (double sampleRate)
    {
        decim   = std::max (1, (int) std::lround (sampleRate / 12000.0));
        const double srd = sampleRate / decim;
        minLag  = std::max (2, (int) std::floor (srd / 950.0));
        maxLag  = (int) std::ceil (srd / 70.0);
        W       = maxLag * 2;
        total   = W + maxLag + 2;
        ring.assign (4096, 0.0f);
        lin.assign ((size_t) total, 0.0f);
        d.assign ((size_t) maxLag + 2, 0.0f);
        dp.assign ((size_t) maxLag + 2, 0.0f);
        reset();
    }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); w = 0; acc = 0; cnt = 0; filled = 0; }

    inline void push (float x)
    {
        acc += x;
        if (++cnt >= decim)
        {
            ring[(size_t) (w++ & 4095)] = acc / (float) decim;
            acc = 0; cnt = 0; ++filled;
        }
    }

    Result detect()
    {
        Result r;
        if (filled < total) return r;
        double mean = 0;
        for (int i = 0; i < total; ++i) { lin[(size_t) i] = ring[(size_t) ((w - total + i) & 4095)]; mean += lin[(size_t) i]; }
        const float m = (float) (mean / total);
        double energy = 0;
        for (auto& v : lin) { v -= m; energy += (double) v * v; }
        if (energy / total < 1.0e-8) return r;

        const float* x = lin.data();
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            float s = 0;
            const float* a = x; const float* b = x + tau;
            for (int j = 0; j < W; ++j) { const float df = a[j] - b[j]; s += df * df; }
            d[(size_t) tau] = s;
        }
        dp[0] = 1.0f;
        float run = 0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            run += d[(size_t) tau];
            dp[(size_t) tau] = run > 1.0e-12f ? d[(size_t) tau] * (float) tau / run : 1.0f;
        }

        int est = -1;
        const float thresh = 0.18f;
        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            if (dp[(size_t) tau] < thresh)
            {
                while (tau + 1 <= maxLag && dp[(size_t) tau + 1] < dp[(size_t) tau]) ++tau;
                est = tau; break;
            }
        }
        if (est < 0)
        {
            float mn = 1e9f; int am = -1;
            for (int tau = minLag; tau <= maxLag; ++tau) if (dp[(size_t) tau] < mn) { mn = dp[(size_t) tau]; am = tau; }
            if (am > 0 && mn < 0.27f) est = am; else return r;
        }
        float tf = (float) est;
        if (est > 1 && est < maxLag)
        {
            const float s0 = dp[(size_t) est - 1], s1 = dp[(size_t) est], s2 = dp[(size_t) est + 1];
            const float den = s0 - 2 * s1 + s2;
            if (std::abs (den) > 1.0e-9f) tf += clampf (0.5f * (s0 - s2) / den, -1.0f, 1.0f);
        }
        r.voiced = true;
        r.period = tf * (float) decim;
        return r;
    }

private:
    int decim = 4, minLag = 10, maxLag = 170, W = 340, total = 520;
    std::vector<float> ring, lin, d, dp;
    int64_t w = 0; float acc = 0; int cnt = 0; int filled = 0;
};

//==============================================================================
// Real-time pitch-synchronous (PSOLA style) pitch + formant shifter with
// scale quantisation ("auto-tune"). Monophonic. Fixed latency.
class PitchEngine
{
public:
    struct Settings
    {
        float shiftSemis = 0.0f;     // transposition (semitones, incl. fine tune)
        float formantSemis = 0.0f;   // formant shift (semitones)
        bool  preserveFormants = true;
        float strength = 1.0f;       // 0..1 amount of correction
        float speed = 0.7f;          // 0..1, 1 = instant
        int   key = 0;               // 0 = C
        int   scaleIndex = 0;
        bool  enabled = true;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        latency = (int) std::lround (0.038 * sr);
        unvoicedPeriod = (float) (0.010 * sr);
        inBuf.assign (1u << 16, 0.0f);   inMask = inBuf.size() - 1;
        olaBuf.assign (1u << 14, 0.0f);  olaMask = olaBuf.size() - 1;
        wsBuf.assign (1u << 14, 0.0f);
        hopSize = 256;
        det.prepare (sr);
        reset();
    }

    void reset()
    {
        std::fill (inBuf.begin(), inBuf.end(), 0.0f);
        std::fill (olaBuf.begin(), olaBuf.end(), 0.0f);
        std::fill (wsBuf.begin(), wsBuf.end(), 0.0f);
        det.reset();
        wp = 0; readPos = 0; hopCount = 0;
        nextEpoch = (double) latency;
        markCount = 0; lastMark = 0; lastMarkVoiced = false; pol = 1.0f;
        voicedState = false; voicedHold = 0; curPeriod = unvoicedPeriod; havePeriod = false;
        med = { 0, 0, 0 }; medCount = 0;
        pendingValid = false; corrSm = 0.0f; unvoicedRun = 1 << 20;
    }

    void setSettings (const Settings& s) { st = s; }
    int  getLatency() const { return latency; }

    float delayedInput() const
    {
        const int64_t i = wp - 1 - latency;
        return i >= 0 ? inBuf[(size_t) i & inMask] : 0.0f;
    }

    // for UI: detected / output MIDI note (<=0 when unvoiced)
    std::atomic<float> dispInMidi { 0.0f }, dispOutMidi { 0.0f };

    float process (float x)
    {
        inBuf[(size_t) wp & inMask] = x;
        ++wp;
        det.push (x);
        if (++hopCount >= hopSize) { hopCount = 0; analyse(); }

        for (;;)
        {
            if (! pendingValid) { pendingValid = prepareGrain(); if (! pendingValid) break; }
            if (pending.e - pending.half > (double) readPos) break;
            renderGrain();
            pendingValid = false;
        }

        const size_t i = (size_t) readPos & olaMask;
        const float w = wsBuf[i];
        const float y = olaBuf[i] / std::max (w, 0.3f);
        olaBuf[i] = 0.0f; wsBuf[i] = 0.0f;
        ++readPos;
        return y;
    }

private:
    struct Mark { int64_t pos = 0; float period = 0; bool voiced = false; };
    struct Grain { double e = 0, half = 0, center = 0, fr = 1, tout = 1; float corrNew = 0; bool voiced = false; };

    //----------------------------------------------------------------------
    void analyse()
    {
        double e2 = 0;
        const int n = 384;
        for (int k = 0; k < n; ++k) { const float v = inBuf[(size_t) (wp - 1 - k) & inMask]; e2 += (double) v * v; }
        const bool loud = std::sqrt (e2 / n) > 0.0008;

        const auto r = det.detect();
        if (r.voiced && loud)
        {
            med[(size_t) (medCount++ % 3)] = r.period;
            float p = r.period;
            if (medCount >= 3)
            {
                auto a = med; std::sort (a.begin(), a.end()); p = a[1];
            }
            curPeriod = havePeriod ? curPeriod + 0.6f * (p - curPeriod) : p;
            if (std::abs (p / curPeriod - 1.0f) > 0.25f) curPeriod = p;
            havePeriod = true;
            voicedState = true; voicedHold = 3;
        }
        else if (voicedHold > 0) --voicedHold;
        else { voicedState = false; havePeriod = false; medCount = 0; }

        generateMarks();
    }

    void addMark (int64_t pos, float period, bool voiced)
    {
        marks[(size_t) (markCount & 511)] = { pos, period, voiced };
        ++markCount;
    }

    void generateMarks()
    {
        for (;;)
        {
            const float T = voicedState ? curPeriod : unvoicedPeriod;
            const int64_t pred = lastMark + (int64_t) std::lround (T);
            const int64_t hw = voicedState ? (int64_t) (0.3f * T) : 0;
            if (pred + hw + 3 >= wp) break;

            int64_t m = pred;
            if (voicedState)
            {
                if (! lastMarkVoiced)
                {
                    float best = -1;
                    for (int64_t i = pred - hw; i <= pred + hw; ++i)
                    {
                        const float v = inBuf[(size_t) i & inMask];
                        if (std::abs (v) > best) { best = std::abs (v); pol = v >= 0 ? 1.0f : -1.0f; }
                    }
                }
                float best = -1e9f;
                for (int64_t i = pred - hw; i <= pred + hw; ++i)
                {
                    const float v = pol * (inBuf[(size_t) (i - 1) & inMask] + 2.0f * inBuf[(size_t) i & inMask]
                                           + inBuf[(size_t) (i + 1) & inMask]);
                    if (v > best) { best = v; m = i; }
                }
            }
            addMark (m, T, voicedState);
            lastMark = m; lastMarkVoiced = voicedState;
        }
    }

    //----------------------------------------------------------------------
    bool prepareGrain()
    {
        if (markCount == 0) return false;
        const double e = std::max (nextEpoch, (double) readPos);
        const double ta = e - (double) latency;

        int64_t k = markCount - 1;
        const int64_t lo = std::max<int64_t> (0, markCount - 500);
        while (k > lo && marks[(size_t) (k & 511)].pos > ta) --k;
        int64_t best = k;
        if (k + 1 < markCount && std::abs ((double) marks[(size_t) ((k + 1) & 511)].pos - ta)
                                   < std::abs ((double) marks[(size_t) (k & 511)].pos - ta))
            best = k + 1;
        const Mark& mk = marks[(size_t) (best & 511)];

        Grain g;
        g.e = e;
        g.voiced = mk.voiced;
        const double Tin = mk.voiced ? (double) mk.period : (double) unvoicedPeriod;
        g.center = mk.voiced ? (double) mk.pos : ta;

        double ratio = 1.0;
        g.corrNew = corrSm;
        if (mk.voiced && st.enabled)
        {
            const double fin = sr / Tin;
            const double midi = 69.0 + 12.0 * std::log2 (fin / 440.0);
            const double midiSh = midi + (double) st.shiftSemis;
            const int si = std::min (std::max (st.scaleIndex, 0), kNumScales - 1);
            const double tgt = quantizeToScale (midiSh, st.key, kScales[si].mask);
            const float corrTarget = (float) ((tgt - midiSh) * 100.0 * (double) st.strength);

            if (unvoicedRun > (int) (0.08 * sr)) g.corrNew = 0.0f;
            const double tau = 0.5 * std::pow (1.0 - (double) st.speed, 2.0);
            const float alpha = tau < 1.0e-4 ? 1.0f : (float) (1.0 - std::exp (-Tin / (sr * tau)));
            g.corrNew += alpha * (corrTarget - g.corrNew);

            const double totalCents = (double) st.shiftSemis * 100.0 + (double) g.corrNew;
            ratio = std::exp2 (totalCents / 1200.0);
            ratio = std::min (std::max (ratio, 0.25), 4.0);
            dispInMidi.store ((float) midi);
            dispOutMidi.store ((float) (midi + totalCents / 100.0));
        }
        else if (! mk.voiced)
        {
            dispInMidi.store (0.0f); dispOutMidi.store (0.0f);
        }

        double fr = std::exp2 ((double) st.formantSemis / 12.0);
        if (! st.preserveFormants) fr *= ratio;
        if (! st.enabled) fr = 1.0;
        fr = std::min (std::max (fr, 0.4), 2.5);
        g.fr = fr;

        g.tout = mk.voiced ? Tin / ratio : (double) unvoicedPeriod;
        g.tout = std::max (g.tout, sr / 1500.0);
        g.half = std::min (std::max (std::max (Tin / fr, 0.9 * g.tout), 16.0), 2.5 * (sr / 75.0));
        pending = g;
        return true;
    }

    void renderGrain()
    {
        const Grain& g = pending;
        int64_t j0 = (int64_t) std::ceil (g.e - g.half);
        const int64_t j1 = (int64_t) std::floor (g.e + g.half);
        j0 = std::max (j0, readPos);
        const double posMax = (double) (wp - 3), posMin = (double) (wp - (int64_t) inBuf.size() + 8);
        const float invHalf = (float) (kPi / g.half);
        for (int64_t j = j0; j <= j1; ++j)
        {
            const double dt = (double) j - g.e;
            const float w = 0.5f + 0.5f * std::cos ((float) dt * invHalf);
            double p = g.center + dt * g.fr;
            p = std::min (std::max (p, posMin), posMax);
            const float s = cubicAt (inBuf, inMask, p);
            olaBuf[(size_t) j & olaMask] += w * s;
            wsBuf[(size_t) j & olaMask]  += w;
        }
        nextEpoch = g.e + g.tout;
        corrSm = g.corrNew;
        if (g.voiced) unvoicedRun = 0;
        else unvoicedRun = std::min (unvoicedRun + (int) g.tout, 1 << 20);
    }

    //----------------------------------------------------------------------
    double sr = 44100.0;
    int latency = 1676, hopSize = 256, hopCount = 0;
    float unvoicedPeriod = 441.0f;
    Settings st;
    YinDetector det;

    std::vector<float> inBuf, olaBuf, wsBuf;
    size_t inMask = 0, olaMask = 0;
    int64_t wp = 0, readPos = 0;
    double nextEpoch = 0;

    std::array<Mark, 512> marks;
    int64_t markCount = 0, lastMark = 0;
    bool lastMarkVoiced = false;
    float pol = 1.0f;

    bool voicedState = false; int voicedHold = 0;
    float curPeriod = 441.0f; bool havePeriod = false;
    std::array<float, 3> med { 0, 0, 0 }; int medCount = 0;

    Grain pending; bool pendingValid = false;
    float corrSm = 0.0f; int unvoicedRun = 1 << 20;
};
} // namespace angel
