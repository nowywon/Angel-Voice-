// Offline DSP test harness: synthetic male-like vowel -> PitchEngine / full plugin processor.
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Source/PitchEngine.h"
#include "../Source/PluginProcessor.h"
#include "../Source/FxChain.h"
#include <cstdio>

using namespace angel;

static std::vector<float> makeVoice (double sr, double f0, double seconds, double vibCents = 0.0)
{
    const int n = (int) (sr * seconds);
    std::vector<float> out ((size_t) n);
    Biquad f1, f2, f3;
    f1.setBandPass (sr, 700.0, 6.0);  f2.setBandPass (sr, 1200.0, 8.0);  f3.setBandPass (sr, 2600.0, 10.0);
    double ph = 0;
    for (int i = 0; i < n; ++i)
    {
        const double f = f0 * std::pow (2.0, vibCents / 1200.0 * std::sin (2 * kPi * 5.0 * i / sr));
        ph += f / sr; if (ph >= 1.0) ph -= 1.0;
        // glottal-like pulse: asymmetric
        const float src = (float) (ph < 0.4 ? std::sin (kPi * ph / 0.4) * (1.0 - ph / 0.4 * 0.3) : -0.15 * std::sin (kPi * (ph - 0.4) / 0.6));
        out[(size_t) i] = 0.6f * (f1.process (src) + 0.8f * f2.process (src) + 0.5f * f3.process (src)) * 0.5f;
    }
    return out;
}

static double estimateF0 (const std::vector<float>& x, double sr, int from, int len)
{
    const int lo = (int) (sr / 900), hi = (int) (sr / 70);
    std::vector<double> c ((size_t) hi + 1, 0.0);
    double best = -1;
    for (int lag = lo; lag < hi; ++lag)
    {
        double s = 0, e1 = 0, e2 = 0;
        for (int i = 0; i < len; ++i) { const double a = x[(size_t) (from + i)], b = x[(size_t) (from + i + lag)]; s += a * b; e1 += a * a; e2 += b * b; }
        c[(size_t) lag] = s / std::sqrt (e1 * e2 + 1e-12);
        best = std::max (best, c[(size_t) lag]);
    }
    for (int lag = lo + 1; lag < hi - 1; ++lag)   // first local maximum close to the global one (avoids octave-down picks)
        if (c[(size_t) lag] >= 0.93 * best && c[(size_t) lag] >= c[(size_t) lag - 1] && c[(size_t) lag] >= c[(size_t) lag + 1])
            return sr / lag;
    return 0.0;
}

static double centroid (const std::vector<float>& x, int from, int len, double sr)
{
    // crude spectral centroid via DFT on 4096 samples (up to 8 kHz)
    const int N = 4096; double num = 0, den = 0;
    for (int k = 1; k < N / 2; ++k)
    {
        const double f = k * sr / N; if (f > 8000) break;
        double re = 0, im = 0;
        for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPi * i / N); const double v = x[(size_t) (from + i)] * w; re += v * std::cos (2 * kPi * k * i / N); im -= v * std::sin (2 * kPi * k * i / N); }
        const double m = std::sqrt (re * re + im * im); num += f * m; den += m;
    }
    return num / den;
}

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf ("  FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } else { std::printf ("  ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static std::vector<float> runEngine (const std::vector<float>& in, double sr, PitchEngine::Settings s)
{
    PitchEngine e; e.prepare (sr); e.setSettings (s);
    std::vector<float> out (in.size());
    for (size_t i = 0; i < in.size(); ++i) out[i] = e.process (in[i]);
    return out;
}

int main()
{
    for (double sr : { 44100.0, 48000.0 })
    {
        std::printf ("== sample rate %.0f\n", sr);
        const double f0 = 125.0;
        auto in = makeVoice (sr, f0, 2.5);
        const int from = (int) (sr * 1.2), len = (int) (sr * 0.5);

        PitchEngine::Settings s; s.strength = 0; s.speed = 1; s.shiftSemis = 5;
        auto out = runEngine (in, sr, s);
        double fo = estimateF0 (out, sr, from, len);
        std::printf ("  in f0 %.1f -> out f0 %.1f (expected %.1f)\n", f0, fo, f0 * std::pow (2.0, 5.0 / 12));
        CHECK (std::abs (1200 * std::log2 (fo / (f0 * std::pow (2.0, 5.0 / 12)))) < 25.0, "+5 st shift accurate within 25 cents");

        double cIn = centroid (in, from, 4096, sr), cOut = centroid (out, from, 4096, sr);
        std::printf ("  spectral centroid in %.0f Hz, out %.0f Hz\n", cIn, cOut);

        s.shiftSemis = 0; s.strength = 1; s.speed = 1;   // chromatic hard tune
        auto in2 = makeVoice (sr, 120.0, 2.5);           // between B2 (123.47) and A#2 (116.54)
        auto out2 = runEngine (in2, sr, s);
        fo = estimateF0 (out2, sr, from, len);
        std::printf ("  tune: in 120.0 -> out %.2f (nearest B2 = 123.47)\n", fo);
        CHECK (std::abs (1200 * std::log2 (fo / 123.47)) < 20.0, "hard tune snaps to nearest note");

        s.shiftSemis = 0; s.strength = 0; s.formantSemis = 4; s.preserveFormants = true;
        auto out3 = runEngine (in, sr, s);
        fo = estimateF0 (out3, sr, from, len);
        double c3 = centroid (out3, from, 4096, sr);
        std::printf ("  formant +4 st: f0 %.1f (should stay %.1f), centroid %.0f -> %.0f\n", fo, f0, cIn, c3);
        CHECK (std::abs (1200 * std::log2 (fo / f0)) < 25.0, "formant shift leaves pitch unchanged");
        CHECK (c3 > cIn * 1.1, "formant shift raises spectral centroid");

        // amplitude stability + no NaN
        double rmsIn = 0, rmsOut = 0; bool bad = false;
        for (int i = from; i < from + len; ++i) { rmsIn += in[(size_t) i] * in[(size_t) i]; rmsOut += out[(size_t) i] * out[(size_t) i]; if (! std::isfinite (out[(size_t) i])) bad = true; }
        std::printf ("  rms ratio out/in = %.2f\n", std::sqrt (rmsOut / rmsIn));
        CHECK (! bad && std::sqrt (rmsOut / rmsIn) > 0.6 && std::sqrt (rmsOut / rmsIn) < 1.6, "output level sane and finite");

        // vibrato input, speed 0.5 strength 1: should be flatter than input
        auto vib = makeVoice (sr, 220.0, 3.0, 40.0);
        PitchEngine::Settings sv; sv.strength = 1; sv.speed = 1.0;
        auto ov = runEngine (vib, sr, sv);
        double fa = estimateF0 (ov, sr, (int) (sr * 1.5), (int) (sr * 0.05)), fb = estimateF0 (ov, sr, (int) (sr * 1.6), (int) (sr * 0.05));
        std::printf ("  vibrato flatten: f0 %.1f / %.1f (A3 = 220.0)\n", fa, fb);
    }

    // ---- effect level calibration (informational)
    {
        std::printf ("== fx levels (white-ish noise in, rms 0.1)\n");
        const double sr = 48000.0;
        auto measure = [&] (const char* name, FxChain::Params p)
        {
            FxChain fx; fx.prepare (sr); fx.setParams (p);
            juce::Random r (1); double ei = 0, eo = 0; long cnt = 0;
            for (int blk = 0; blk < 750; ++blk)
            {
                float in[64], L[64], R[64];
                for (int i = 0; i < 64; ++i) in[i] = (r.nextFloat() * 2 - 1) * 0.173f;
                fx.process (in, L, R, 64);
                if (blk > 300) for (int i = 0; i < 64; ++i) { ei += in[i] * in[i]; eo += 0.5 * (L[i] * L[i] + R[i] * R[i]); ++cnt; }
            }
            std::printf ("  %-10s out/in rms = %.2f (%.1f dB)\n", name, std::sqrt (eo / ei), 10 * std::log10 (eo / ei));
        };
        FxChain::Params base; base.widthOn = false; base.microOn = false; base.chorusOn = false; base.textureOn = false; base.revOn = false; base.delOn = false;
        measure ("dry", base);
        auto p = base; p.revOn = true; p.revMix = 1; measure ("reverb100", p);
        p.revMix = 0.25f; measure ("reverb25", p);
        p = base; p.delOn = true; p.delMix = 1; p.delFb = 0.4f; measure ("delay100", p);
        p = base; p.widthOn = true; p.width = 1; measure ("width", p);
        p = base; p.chorusOn = true; p.chorus = 1; measure ("chorus", p);
        p = base; p.microOn = true; p.micro = 1; measure ("micro", p);
    }

    // ---- full plugin processor smoke test, all presets
    std::printf ("== full processor\n");
    AngelVoiceProcessor proc;
    const double sr = 48000.0; proc.setRateAndBufferSizeDetails (sr, 512); proc.prepareToPlay (sr, 512);
    auto voice = makeVoice (sr, 120.0, 3.0, 20.0);
    int pi = 0;
    for (auto& pr : factoryPresets())
    {
        proc.loadFactoryPreset (pi++);
        proc.reset();
        proc.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
        double peak = 0, rms = 0; long cnt = 0; bool bad = false;
        for (size_t pos = 0; pos + 512 <= voice.size(); pos += 512)
        {
            for (int i = 0; i < 512; ++i) { buf.setSample (0, i, voice[pos + (size_t) i]); buf.setSample (1, i, voice[pos + (size_t) i]); }
            proc.processBlock (buf, midi);
            if (pos > (size_t) sr)
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i)
                { const float v = buf.getSample (c, i); if (! std::isfinite (v)) bad = true; peak = std::max (peak, (double) std::abs (v)); rms += v * v; ++cnt; }
        }
        std::printf ("  preset %-18s peak %.3f rms %.3f %s\n", pr.name, peak, std::sqrt (rms / cnt), bad ? "NaN!" : "");
        CHECK (! bad && peak <= 1.0 && rms / cnt > 1e-6, "preset '%s' finite, bounded, audible", pr.name);
    }

    // random parameter stress
    juce::Random rnd (42);
    juce::AudioBuffer<float> buf (2, 333); juce::MidiBuffer midi; bool bad = false; double peak = 0;
    for (int iter = 0; iter < 200; ++iter)
    {
        for (auto* p : proc.getParameters()) p->setValueNotifyingHost (rnd.nextFloat());
        for (int i = 0; i < 333; ++i) { const float v = voice[(size_t) ((iter * 333 + i) % (int) voice.size())]; buf.setSample (0, i, v); buf.setSample (1, i, v); }
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 333; ++i) { const float v = buf.getSample (c, i); if (! std::isfinite (v)) bad = true; peak = std::max (peak, (double) std::abs (v)); }
    }
    CHECK (! bad && peak <= 1.0, "random parameter stress (200 blocks of 333): finite, peak %.3f", peak);

    // CPU
    {
        proc.loadFactoryPreset (0); proc.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> b (2, 512);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = (int) (sr * 10 / 512);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float v = voice[(size_t) ((k * 512 + i) % (int) voice.size())]; b.setSample (0, i, v); b.setSample (1, i, v); }
            proc.processBlock (b, midi);
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("  CPU: 10 s of audio in %.0f ms -> %.1f%% of one core\n", ms, ms / 100.0);
    }
    std::printf ("%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures);
    return failures ? 1 : 0;
}
