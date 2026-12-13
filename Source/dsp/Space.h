#pragma once
#include "Util.h"

namespace syr
{
/** Pulls an effect down while the voice is present and lets it bloom in the gaps. */
struct Ducker
{
    float env = 0, g = 1, a = 1, r = 1;
    void prepare (double sr) { a = onePoleCoef (8.0f, sr); r = onePoleCoef (260.0f, sr); env = 0; }
    inline float next (float key, float amount)
    {
        env += (key > env ? a : r) * (key - env);
        const float x = std::min (1.0f, env * 5.0f);
        return 1.0f - amount * 0.92f * x;
    }
};

class Echo
{
public:
    enum Mode { Digital, Tape, PingPong, Dub, Diffuse };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& d : line) d.prepare ((int) (sr * 4.1));
        static constexpr float ms[2][4] { { 7.3f, 11.9f, 17.7f, 25.1f }, { 8.1f, 13.3f, 19.3f, 23.9f } };
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < 4; ++k)
            {
                ap[c][k].prepare ((int) (sr * 0.03));
                apLen[c][k] = (int) (ms[c][k] * 0.001 * sr);
            }
        duck.prepare (sr);
        wow.set (sr, 0.63, 0.0); flutter.set (sr, 5.3, 0.3);
        mode = -1;
        cur = -1; fade = 0;
        reset();
    }
    void reset()
    {
        for (auto& d : line) d.clear();
        for (auto& c : ap) for (auto& k : c) k.clear();
        for (int c = 0; c < 2; ++c) { lp[c].reset(); lo[c].reset(); fb[c] = 0; }
        res.reset();
    }

    /** Writes the wet signal only. */
    void process (const float* l, const float* r, float* wl, float* wr, int n,
                  int newMode, float timeMs, float feedback, float tone, float duckAmt)
    {
        if (newMode != mode) { mode = newMode; reset(); }
        const float target = std::clamp ((float) (timeMs * 0.001 * sr), 16.0f, (float) (sr * 4.0));
        const bool glides = mode == Tape || mode == Dub;
        if (cur < 0) cur = next = target;

        const float cut = 900.0f * std::pow (20.0f, tone);
        const float cap = mode == Tape ? 6500.0f : mode == Dub ? 3800.0f : 20000.0f;
        const float hpHz = mode == Dub ? 260.0f : mode == Tape ? 130.0f : 70.0f;
        for (int c = 0; c < 2; ++c) { lp[c].setHz (sr, std::min (cut, cap)); lo[c].setHz (sr, hpHz); }
        if (mode == Dub) res.peak (sr, 900.0, 1.1, 4.0);

        const float glide = onePoleCoef (160.0f, sr), fadeInc = (float) (1.0 / (0.05 * sr));
        const float fbk = std::min (feedback, mode == Dub ? 0.97f : 0.95f);
        const float wowAmt = mode == Tape ? (float) (sr * 0.00055) : mode == Dub ? (float) (sr * 0.0003) : 0.0f;

        for (int i = 0; i < n; ++i)
        {
            if (glides) { cur += glide * (target - cur); next = cur; fade = 0; }
            else if (fade <= 0 && std::abs (target - cur) > 0.5f) { next = target; fade = fadeInc; }
            else if (fade > 0 && (fade += fadeInc) >= 1) { cur = next; fade = 0; }

            const float mod = wowAmt > 0 ? wowAmt * (wow.next() + 0.16f * flutter.next()) + wowAmt * 1.2f : 0.0f;
            float y[2];
            for (int c = 0; c < 2; ++c)
            {
                y[c] = line[c].read (cur + mod);
                if (fade > 0) y[c] = lerp (y[c], line[c].read (next + mod), fade);
                y[c] = lo[c].hp (lp[c].lp (y[c]));
            }
            if (mode == Dub) { y[0] = res.process (y[0], 0); y[1] = res.process (y[1], 1); }

            float in0 = l[i], in1 = r[i], f0 = y[0], f1 = y[1];
            if (mode == PingPong) { in0 = 0.5f * (l[i] + r[i]) * 1.3f; in1 = 0; f0 = y[1]; f1 = y[0]; }
            float w0 = in0 + f0 * fbk, w1 = in1 + f1 * fbk;
            if (mode == Tape)      { w0 = std::tanh (w0 * 1.3f) / 1.3f; w1 = std::tanh (w1 * 1.3f) / 1.3f; }
            else if (mode == Dub)  { w0 = std::tanh (w0 * 2.0f) * 0.5f; w1 = std::tanh (w1 * 2.0f) * 0.5f; }
            else                   { w0 = safety (w0); w1 = safety (w1); }
            if (mode == Diffuse)   { w0 = diffuse (0, w0); w1 = diffuse (1, w1); }
            line[0].push (w0);
            line[1].push (w1);

            const float g = duck.next (std::max (std::abs (l[i]), std::abs (r[i])), duckAmt);
            wl[i] = y[0] * g;
            wr[i] = y[1] * g;
        }
    }
private:
    static inline float safety (float x) { return std::abs (x) < 1.0f ? x : std::copysign (1.0f + std::tanh (std::abs (x) - 1.0f), x); }
    inline float diffuse (int c, float x)
    {
        for (int k = 0; k < 4; ++k)
        {
            const float d = ap[c][k].at (apLen[c][k] - 1);
            const float v = x - 0.58f * d;
            ap[c][k].push (v);
            x = d + 0.58f * v;
        }
        return x;
    }
    double sr = 48000;
    DelayLine line[2], ap[2][4];
    int apLen[2][4] {}, mode = -1;
    OnePole lp[2], lo[2];
    Biquad res;
    Lfo wow, flutter;
    Ducker duck;
    float cur = -1, next = 0, fade = 0, fb[2] {};
};

/**
    Feedback delay network reverb.

    Four rounds of eight-channel diffusion turn one impulse into thousands of echoes before it
    reaches the tank, so it is dense from the first millisecond with no metallic build-up. Eight
    slowly modulated tank lines then decay to a set RT60, with damping that tracks the tone control.
*/
class Reverb
{
public:
    enum Mode { Plate, Hall, Room, Chamber, Shimmer, Cloud };
    static constexpr int N = 8;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        pre[0].prepare ((int) (sr * 0.26)); pre[1].prepare ((int) (sr * 0.26));
        for (auto& s : diff) for (auto& d : s) d.prepare ((int) (sr * 0.12));
        for (auto& d : tank) d.prepare ((int) (sr * 0.24));
        for (int k = 0; k < N; ++k) lfo[k].set (sr, 0.31 + 0.097 * k, k / (double) N);
        shim.prepare ((int) (sr * 0.2));
        duck.prepare (sr);
        for (auto& f : inHp) f.setHz (sr, 110.0);
        shimHp.setHz (sr, 350.0); shimLp.setHz (sr, 7000.0);
        preSm.prepare (sr, 120.0f); preSm.snap (0);
        mode = -1; swap = 0;
        configure (Plate);
        reset();
    }
    void reset()
    {
        for (auto& d : pre) d.clear();
        for (auto& s : diff) for (auto& d : s) d.clear();
        for (auto& d : tank) d.clear();
        shim.clear();
        for (int k = 0; k < N; ++k) { damp[k].reset(); loCut[k].reset(); }
        for (auto& f : inHp) f.reset();
        shimHp.reset(); shimLp.reset(); shimPh = 0;
    }

    void process (const float* l, const float* r, float* wl, float* wr, int n,
                  int newMode, float decay, float preMs, float tone, float duckAmt)
    {
        if (mode < 0) { configure (newMode); reset(); }
        const auto& c = cfg();
        const float rt = decay * c.decayScale;

        float g[N], norm = 0;
        const float hfHz = lerp (1700.0f, 15000.0f, tone * tone) * c.bright;
        for (int k = 0; k < N; ++k)
        {
            g[k] = std::pow (10.0f, -3.0f * (float) len[k] / (float) (rt * sr));
            norm += g[k] * g[k] / N;
            damp[k].setHz (sr, std::min (hfHz * (1.0f + 0.04f * (float) k), 19000.0f));
            loCut[k].setHz (sr, 45.0);
        }
        // Keeps the apparent level steady as the decay gets longer.
        const float level = 0.85f * std::pow (std::max (1.0e-4f, 1.0f - norm), 0.38f);
        const float modDepth = (float) (sr * 0.001) * c.mod;
        preSm.target = std::clamp ((float) (preMs * 0.001 * sr), 1.0f, (float) (sr * 0.25));
        const float swapInc = (float) (1.0 / (0.02 * sr));
        const float shimWin = (float) (sr * 0.085);

        for (int i = 0; i < n; ++i)
        {
            // Changing character mutes, rebuilds and fades back in rather than tearing the tail.
            if (newMode != mode && swap <= 0) swap = 1;
            float fadeG = 1;
            if (swap > 0)
            {
                swap -= swapInc;
                if (newMode != mode) { fadeG = std::max (0.0f, swap); if (swap <= 0) { configure (newMode); reset(); swap = 1; wl[i] = wr[i] = 0; process (l + i, r + i, wl + i, wr + i, n - i, newMode, decay, preMs, tone, duckAmt); return; } }
                else fadeG = 1.0f - std::max (0.0f, swap);
            }

            pre[0].push (inHp[0].hp (l[i]));
            pre[1].push (inHp[1].hp (r[i]));
            const float pd = preSm.next();
            const float a = pre[0].read (pd), b = pre[1].read (pd);

            float x[N] { a, b, a, b, a, b, a, b };
            float early[2] { 0, 0 };
            for (int s = 0; s < 4; ++s)
            {
                float y[N];
                for (int k = 0; k < N; ++k) { diff[s][k].push (x[k]); y[k] = diff[s][(size_t) k].at (dlen[s][k]) * sign (s, k); }
                hadamard (y);
                for (int k = 0; k < N; ++k) x[k] = y[k];
                early[0] += x[s] * 0.5f; early[1] += x[7 - s] * 0.5f;
            }

            float t[N], sum = 0;
            for (int k = 0; k < N; ++k)
            {
                const float d = tank[k].read ((float) len[k] + modDepth * (1.0f + lfo[k].next()));
                t[k] = loCut[k].hp (damp[k].lp (d)) * g[k];
                sum += t[k];
            }
            const float house = sum * (-2.0f / N);

            float sh = 0;
            if (c.shimmer > 0)
            {
                shim.push (shimLp.lp (shimHp.hp ((t[0] + t[3] - t[5] + t[6]) * 0.5f)));
                shimPh += 1.0f / shimWin; // reading one sample further ahead per sample = up an octave
                if (shimPh >= 1) shimPh -= 1;
                const float p2 = shimPh >= 0.5f ? shimPh - 0.5f : shimPh + 0.5f;
                const float w = 0.5f - 0.5f * std::cos (2 * kPi * shimPh);
                sh = (shim.read (2 + (1 - shimPh) * shimWin) * w + shim.read (2 + (1 - p2) * shimWin) * (1 - w)) * c.shimmer;
            }
            for (int k = 0; k < N; ++k)
                tank[k].push (soft (t[k] + house + x[k] * 0.5f + ((k & 1) ? sh : -sh)));

            const float L = (t[0] - t[2] + t[4] - t[6]) * 0.7f + early[0] * c.early;
            const float R = (t[1] - t[3] + t[5] - t[7]) * 0.7f + early[1] * c.early;
            const float gg = duck.next (std::max (std::abs (l[i]), std::abs (r[i])), duckAmt) * level * fadeG;
            wl[i] = L * gg;
            wr[i] = R * gg;
        }
    }

private:
    struct Config { float diffMs, minMs, maxMs, decayScale, mod, bright, early, shimmer; };
    const Config& cfg() const
    {
        static constexpr Config t[6] {
            { 14.0f,  31.0f,  73.0f, 1.00f, 0.22f, 1.25f, 0.35f, 0.0f },   // Plate: dense, bright, immediate
            { 38.0f,  71.0f, 163.0f, 1.15f, 0.40f, 0.85f, 0.30f, 0.0f },   // Hall
            { 9.0f,   13.0f,  37.0f, 0.42f, 0.10f, 0.90f, 0.90f, 0.0f },   // Room
            { 19.0f,  29.0f,  67.0f, 0.75f, 0.16f, 0.75f, 0.55f, 0.0f },   // Chamber
            { 45.0f,  79.0f, 181.0f, 1.35f, 0.50f, 1.00f, 0.15f, 0.34f },  // Shimmer
            { 85.0f,  97.0f, 211.0f, 2.20f, 0.85f, 0.75f, 0.05f, 0.0f },   // Cloud: slow swell, very long
        };
        return t[std::clamp (mode, 0, 5)];
    }
    static float sign (int s, int k) { static constexpr uint8_t m[4] { 0b01101001, 0b10110010, 0b00111010, 0b11000101 }; return ((m[s] >> k) & 1) ? -1.0f : 1.0f; }

    void configure (int m)
    {
        mode = m;
        const auto& c = cfg();
        uint32_t rng = 0x9E3779B9u + (uint32_t) m * 7919u;
        auto rnd = [&] { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (rng & 0xffffff) / 16777216.0f; };
        // Each round is spread over an even grid, jittered, so no two paths coincide.
        for (int s = 0; s < 4; ++s)
        {
            const float span = c.diffMs * std::exp2 ((float) s * 0.5f - 1.0f);
            for (int k = 0; k < N; ++k) dlen[s][k] = std::clamp ((int) ((((float) k + rnd()) / N) * span * 0.001 * sr) + 1, 1, (int) (sr * 0.118));
        }
        for (int k = 0; k < N; ++k)
        {
            const float ms = c.minMs * std::pow (c.maxMs / c.minMs, ((float) k + 0.35f * rnd()) / (float) (N - 1));
            len[k] = std::min ((int) (ms * 0.001 * sr), (int) (sr * 0.22)) | 1;
        }
    }
    static inline void hadamard (float* v)
    {
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h * 2)
                for (int j = i; j < i + h; ++j) { const float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
        for (int i = 0; i < N; ++i) v[i] *= 0.35355339f;
    }
    static inline float soft (float x) { return std::abs (x) < 1.5f ? x : std::copysign (1.5f + std::tanh (std::abs (x) - 1.5f), x); }

    double sr = 48000;
    int mode = -1, len[N] {}, dlen[4][N] {};
    DelayLine pre[2], diff[4][N], tank[N], shim;
    OnePole damp[N], loCut[N], inHp[2], shimHp, shimLp;
    Lfo lfo[N];
    Ducker duck;
    Smooth preSm;
    float swap = 0, shimPh = 0;
};
} // namespace syr
