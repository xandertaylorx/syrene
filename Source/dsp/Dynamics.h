#pragma once
#include "Util.h"

namespace syr
{
/** Downward expander with hold. Amount 0 = off. */
class Gate
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        att = onePoleCoef (0.6f, sr); rel = onePoleCoef (25.0f, sr);
        open = onePoleCoef (1.5f, sr); close = onePoleCoef (110.0f, sr);
        reset();
    }
    void reset() { env = 0; g = 1; hold = 0; }
    void process (float* l, float* r, int n, float amount)
    {
        if (amount <= 0.001f && g > 0.9999f) { g = 1; return; }
        const float thrDb = lerp (-72.0f, -24.0f, amount), range = amount <= 0.001f ? 0.0f : 45.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::abs (l[i]), std::abs (r[i]));
            env += (x > env ? att : rel) * (x - env);
            if ((i & 7) == 0)
            {
                const float under = thrDb - gainToDb (env);
                if (under <= 0) hold = (int) (0.07 * sr / 8);
                else if (hold > 0) --hold;
                tgt = hold > 0 ? 1.0f : dbToGain (-std::min (range, under * 2.5f));
            }
            g += (tgt > g ? open : close) * (tgt - g);
            l[i] *= g; r[i] *= g;
        }
    }
private:
    double sr = 48000;
    float env = 0, g = 1, tgt = 1, att = 1, rel = 1, open = 1, close = 1;
    int hold = 0;
};

/** Feed-forward stereo-linked compressor with automatic make-up, driven by one amount. */
class Compressor
{
public:
    enum Mode { Smooth, Punch, Crush, Opto, Glue };

    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { gr = slow = 0; grDb = 0; }

    /** speed 0.5 is each type's own timing; lower is slower and smoother, higher is faster and more aggressive. */
    void process (float* l, float* r, int n, float amount, int mode, float blend, float speed = 0.5f)
    {
        if (amount <= 0.001f && gr < 0.01f) { grDb = 0; return; }

        // Opto: slow, program-dependent release that never grabs. Glue: low ratio, slow attack, holds a vocal together.
        struct Set { float ratio, knee, att, rel, thrLo, thrHi, memory; };
        static constexpr Set sets[5] { { 3.0f, 12.0f, 9.0f, 160.0f, -12.0f, -36.0f, 0.7f },
                                       { 4.5f, 6.0f, 2.5f, 70.0f, -10.0f, -32.0f, 0.7f },
                                       { 14.0f, 3.0f, 0.25f, 45.0f, -12.0f, -40.0f, 0.7f },
                                       { 3.5f, 14.0f, 14.0f, 240.0f, -10.0f, -34.0f, 0.9f },
                                       { 2.0f, 10.0f, 28.0f, 300.0f, -8.0f, -38.0f, 0.6f } };
        const auto& s = sets[std::clamp (mode, 0, 4)];
        const float time = std::exp2 ((0.5f - clamp01 (speed)) * 3.0f);
        const float thr = lerp (s.thrLo, s.thrHi, amount), on = std::min (1.0f, amount * 12.0f);
        const float slope = (1.0f - 1.0f / s.ratio) * on;
        const float a = onePoleCoef (s.att * time, sr), rl = onePoleCoef (s.rel * time, sr), rs = onePoleCoef (s.rel * time * 5.0f, sr), as = onePoleCoef (90.0f, sr);

        auto curve = [&] (float db)
        {
            const float over = db - thr;
            if (over <= -s.knee * 0.5f) return 0.0f;
            if (over >= s.knee * 0.5f)  return slope * over;
            const float k = over + s.knee * 0.5f;
            return slope * k * k / (2.0f * s.knee);
        };
        // Make-up restores the level of a healthy vocal peak, so turning the dial changes density, not volume.
        const float makeup = dbToGain (curve (-11.0f) * (mode == Crush ? 0.96f : 0.86f));
        const float dry = 1.0f - blend;

        for (int i = 0; i < n; ++i)
        {
            const float want = curve (gainToDb (std::max (std::abs (l[i]), std::abs (r[i]))));
            slow += (want > slow ? as : rs) * (want - slow);            // remembers sustained compression
            const float tgt = std::max (want, slow * s.memory);
            gr += (tgt > gr ? a : rl) * (tgt - gr);
            const float g = std::exp (gr * -0.11512925f) * makeup * blend + dry;
            l[i] *= g; r[i] *= g;
        }
        grDb = gr;
    }
    float grDb = 0;
private:
    double sr = 48000;
    float gr = 0, slow = 0;
};

/**
    Vocal rider. Learns the singer's average level over a few seconds, then turns quiet words up and
    loud ones down towards it before the compressor sees them, the way an engineer rides a fader.
    It holds still in the gaps, so breaths and room noise are never pulled up.
*/
class Rider
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fast = onePoleCoef (150.0f, sr); avg = onePoleCoef (3000.0f, sr); move = onePoleCoef (110.0f, sr);
        reset();
    }
    void reset() { ms = 0; mean = -24.0f; gDb = 0; g = 1; primed = false; }
    void process (float* l, float* r, int n, float amount)
    {
        if (amount <= 0.001f && std::abs (gDb) < 0.01f) { gDb = 0; g = 1; return; }
        const float range = 10.0f * amount;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (l[i] * l[i] + r[i] * r[i]);
            ms += fast * (x - ms);
            if ((i & 15) == 0)
            {
                const float db = 10.0f * std::log10 (ms + 1.0e-12f);
                float want = gDb;
                if (db > -50.0f)
                {
                    if (! primed) { mean = db; primed = true; }
                    mean += avg * 16.0f * (db - mean);
                    want = std::clamp (mean - db, -range, range);
                }
                gDb += std::min (1.0f, move * 16.0f) * (want - gDb);
                g = dbToGain (gDb);
            }
            l[i] *= g; r[i] *= g;
        }
    }
    float gainDb() const { return gDb; }
private:
    double sr = 48000;
    float ms = 0, mean = -24, gDb = 0, g = 1, fast = 1, avg = 1, move = 1;
    bool primed = false;
};

/** Split-band de-esser. Reacts to the balance of highs to body, so it works the same at any level. */
class DeEsser
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        hp.highpass (sr, 5200.0); side.highpass (sr, 5800.0);
        af = onePoleCoef (0.5f, sr); rf = onePoleCoef (30.0f, sr);
        reset();
    }
    void reset() { hp.reset(); side.reset(); eh = el = 0; g = 1; }
    void process (float* l, float* r, int n, float amount)
    {
        if (amount <= 0.001f && g > 0.9999f) { g = 1; hp.reset(); return; }
        const float thr = lerp (-5.0f, -17.0f, amount), range = amount * 16.0f;
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]);
            const float h = std::abs (side.process (m, 0)), f = std::abs (m);
            eh += (h > eh ? af : rf) * (h - eh);
            el += (f > el ? af : rf) * (f - el);
            if ((i & 7) == 0)
            {
                const float over = eh > 0.0008f ? gainToDb (eh / (el + 1.0e-6f)) - thr : 0.0f;
                tgt = dbToGain (-std::clamp (over * 1.6f, 0.0f, range));
            }
            g += (tgt < g ? af : rf * 0.8f) * (tgt - g);
            l[i] -= (1.0f - g) * hp.process (l[i], 0);
            r[i] -= (1.0f - g) * hp.process (r[i], 1);
        }
    }
private:
    double sr = 48000;
    Biquad hp, side;
    float eh = 0, el = 0, g = 1, tgt = 1, af = 1, rf = 1;
};

/** Zero-latency output safety: a fast limiter followed by a gentle clip that only touches the last dB. */
class Limiter
{
public:
    void prepare (double sampleRate) { rel = onePoleCoef (90.0f, sampleRate); g = 1; }
    void reset() { g = 1; }
    void process (float* l, float* r, int n)
    {
        constexpr float ceil = 0.966f, knee = 0.89f;
        for (int i = 0; i < n; ++i)
        {
            const float pk = std::max (std::abs (l[i]), std::abs (r[i]));
            const float want = pk > knee ? (knee + (ceil - knee) * std::tanh ((pk - knee) / (ceil - knee) * 0.5f)) / pk : 1.0f;
            if (want < g) g = want; else g += rel * (want - g);
            l[i] *= g; r[i] *= g;
        }
    }
private:
    float g = 1, rel = 1;
};
} // namespace syr
