#pragma once
#include "Util.h"
#include <juce_dsp/juce_dsp.h>

namespace syr
{
/** Four saturation characters, run at 4x to keep aliasing out of the vocal. */
class Warmth
{
public:
    enum Mode { Tape, Tube, Console, Grit };

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        os.initProcessing ((size_t) maxBlock);
        drive.snap (0); drive.prepare (sr * 4.0, 20.0f);
        for (auto& d : dc) d.setHz (sr, 8.0);
        lo.prepare (sr);
        reset();
    }
    void reset() { os.reset(); for (auto& d : dc) d.reset(); lo.reset(); }
    int latency() const { return (int) std::lround (os.getLatencyInSamples()); }

    void process (float* l, float* r, int n, float amount, int mode)
    {
        drive.target = amount;
        float* chans[2] { l, r };
        juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);

        // Tape hits its low mids harder; the boost is undone on the way out.
        const float bump = mode == Tape ? 2.5f * amount : mode == Console ? 1.5f * amount : 0.0f;
        lo.pre (l, r, n, bump);

        auto up = os.processSamplesUp (block);
        const int m = (int) up.getNumSamples();
        float* a = up.getChannelPointer (0);
        float* b = up.getChannelPointer (1);
        if (drive.z > 1.0e-4f || amount > 1.0e-4f)
        {
            switch (mode)
            {
                case Tape:    run<Tape> (a, b, m); break;
                case Tube:    run<Tube> (a, b, m); break;
                case Console: run<Console> (a, b, m); break;
                default:      run<Grit> (a, b, m); break;
            }
        }
        os.processSamplesDown (block);
        lo.post (l, r, n, bump * 0.6f); // leave a little of the weight in

        for (int i = 0; i < n; ++i) { l[i] = dc[0].hp (l[i]); r[i] = dc[1].hp (r[i]); }
    }

private:
    template <int M> static inline float shape (float x)
    {
        if constexpr (M == Tape)         return std::tanh (x);
        else if constexpr (M == Tube)    { constexpr float k = 0.35f; constexpr float tk = 0.33637554f; return (std::tanh (x + k) - tk) / (1.0f - tk * tk); }
        else if constexpr (M == Console) return x / std::sqrt (1.0f + x * x);
        else                             { const float c = std::clamp (x, -1.6f, 1.6f); const float f = c - 0.130f * c * c * c; return 0.75f * f + 0.25f * std::sin (2.6f * f); }
    }

    template <int M> void run (float* a, float* b, int n)
    {
        constexpr float top = M == Grit ? 9.0f : M == Tube ? 5.0f : 6.0f;
        constexpr float ref = 0.28f; // loudness-matched around a typical vocal level
        constexpr float trim = M == Grit ? -5.5f : -3.5f; // what saturation adds in density, taken back in level
        for (int i = 0; i < n;)
        {
            const int end = std::min (n, i + 16);
            const float d = drive.z, g = 1.0f + (top - 1.0f) * d * d + d;
            const float comp = ref / std::max (0.05f, 0.5f * (shape<M> (ref * g) - shape<M> (-ref * g)));
            const float wet = std::min (1.0f, d * 6.0f), c = lerp (1.0f, comp, 0.92f) * dbToGain (trim * d);
            for (; i < end; ++i)
            {
                drive.next();
                a[i] = lerp (a[i], shape<M> (a[i] * g) * c, wet);
                b[i] = lerp (b[i], shape<M> (b[i] * g) * c, wet);
            }
        }
    }

    struct LowBump
    {
        double sr = 48000; Biquad up, dn; float cu = -1, cd = -1;
        void prepare (double s) { sr = s; cu = cd = -1; }
        void reset() { up.reset(); dn.reset(); }
        void pre (float* l, float* r, int n, float db)
        {
            if (std::abs (db - cu) > 0.01f) { cu = db; up.lowShelf (sr, 260.0, db); }
            for (int i = 0; i < n; ++i) { l[i] = up.process (l[i], 0); r[i] = up.process (r[i], 1); }
        }
        void post (float* l, float* r, int n, float db)
        {
            if (std::abs (db - cd) > 0.01f) { cd = db; dn.lowShelf (sr, 260.0, -db); }
            for (int i = 0; i < n; ++i) { l[i] = dn.process (l[i], 0); r[i] = dn.process (r[i], 1); }
        }
    } lo;

    double sr = 48000;
    juce::dsp::Oversampling<float> os { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    Smooth drive;
    OnePole dc[2];
};

/** The vocal EQ: low cut, body, clarity (clears mud), presence and air. */
class Tone
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); for (auto& c : cache) c = -999; }
    void reset() { for (auto& f : lc) f.reset(); body.reset(); mud.reset(); pres.reset(); air.reset(); }

    void lowCut (float* l, float* r, int n, float hz)
    {
        if (changed (0, hz)) { lc[0].highpass (sr, hz, 0.5412); lc[1].highpass (sr, hz, 1.3066); }
        if (hz < 21.0f) { lc[0].reset(); lc[1].reset(); return; }
        for (int i = 0; i < n; ++i) { l[i] = lc[1].process (lc[0].process (l[i], 0), 0); r[i] = lc[1].process (lc[0].process (r[i], 1), 1); }
    }
    void eq (float* l, float* r, int n, float bodyDb, float clarity, float presDb, float airDb)
    {
        if (changed (1, bodyDb))  body.lowShelf (sr, 190.0, bodyDb);
        if (changed (2, clarity)) mud.peak (sr, 340.0, 0.9, -9.0 * clarity);
        if (changed (3, presDb))  pres.peak (sr, 3600.0, 0.75, presDb);
        if (changed (4, airDb))   air.highShelf (sr, 10500.0, airDb);
        for (int i = 0; i < n; ++i)
        {
            l[i] = air.process (pres.process (mud.process (body.process (l[i], 0), 0), 0), 0);
            r[i] = air.process (pres.process (mud.process (body.process (r[i], 1), 1), 1), 1);
        }
    }
private:
    bool changed (int i, float v) { if (std::abs (cache[i] - v) < 1.0e-4f) return false; cache[i] = v; return true; }
    double sr = 48000;
    Biquad lc[2], body, mud, pres, air;
    float cache[5] { -999, -999, -999, -999, -999 };
};

/** Two detuned, delayed copies thrown to the sides: instant double-tracking that folds to mono cleanly. */
class Doubler
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.prepare ((int) (sr * 0.12));
        hp.highpass (sr, 160.0);
        gain.prepare (sr, 25.0f);
        reset();
    }
    void reset() { line.clear(); hp.reset(); ph[0] = 0.13f; ph[1] = 0.61f; gain.snap (0); }

    void process (float* l, float* r, int n, float amount, float cents, float spread)
    {
        gain.target = amount * 0.85f;
        const float win = (float) (sr * 0.045), base[2] { (float) (sr * 0.011), (float) (sr * 0.018) };
        const float rate[2] { std::exp2 (-cents / 1200.0f), std::exp2 (cents / 1200.0f) };
        const float other = 1.0f - spread;
        for (int i = 0; i < n; ++i)
        {
            line.push (hp.process (0.5f * (l[i] + r[i]), 0));
            const float g = gain.next();
            if (g < 1.0e-4f) continue;
            float v[2];
            for (int k = 0; k < 2; ++k)
            {
                ph[k] += (1.0f - rate[k]) / win;
                ph[k] -= std::floor (ph[k]);
                const float p2 = ph[k] >= 0.5f ? ph[k] - 0.5f : ph[k] + 0.5f;
                const float w = 1.0f - std::abs (2.0f * ph[k] - 1.0f);
                v[k] = line.read (base[k] + ph[k] * win) * w + line.read (base[k] + p2 * win) * (1.0f - w);
            }
            l[i] += g * (v[0] + other * v[1]);
            r[i] += g * (v[1] + other * v[0]);
        }
    }
private:
    double sr = 48000;
    DelayLine line;
    Biquad hp;
    float ph[2] {};
    Smooth gain;
};
} // namespace syr
