#pragma once
#include "Util.h"

namespace syr
{
/**
    Low-latency monophonic pitch tracker.

    Works on the normalised square difference function with a window that scales with the
    lag under test, so high voices are tracked in a few milliseconds and only low notes pay
    for a long window. The coarse search runs decimated (~12 kHz); the winner is then refined
    at the full sample rate, which brings the error down to around a cent.
*/
class PitchDetector
{
public:
    static constexpr double kMinHz = 62.0, kMaxHz = 1100.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        D = std::max (1, (int) std::lround (sr / 12000.0));
        dsr = sr / D;
        minLag = std::max (4, (int) std::floor (dsr / kMaxHz));
        maxLag = (int) std::ceil (dsr / kMinHz);
        lp1.lowpass (sr, 1900.0, 0.5412);
        lp2.lowpass (sr, 1900.0, 1.3066);
        hp.highpass (sr, 55.0);

        int n = 1024;
        while (n < (int) (sr * 0.09)) n <<= 1;
        fullSize = n;
        full.assign ((size_t) n * 2, 0.0f);

        n = 256;
        while (n < (int) (dsr * 0.09)) n <<= 1;
        decSize = n;
        dec.assign ((size_t) n * 2, 0.0f);

        energy.assign ((size_t) decSize + 1, 0.0f);
        nsdf.assign ((size_t) maxLag + 3, 0.0f);
        hop = std::max (16, (int) (sr * 0.0025));
        reset();
    }

    void reset()
    {
        lp1.reset(); lp2.reset(); hp.reset();
        std::fill (full.begin(), full.end(), 0.0f);
        std::fill (dec.begin(), dec.end(), 0.0f);
        fw = dw = dcount = hcount = 0;
        voiced = false; period = 0; clarity = 0; jumpCount = 0;
    }

    /** Feeds one sample; returns true when a fresh estimate is ready. */
    inline bool push (float x)
    {
        x = lp2.process (lp1.process (hp.process (x, 0), 0), 0);
        full[(size_t) fw] = full[(size_t) (fw + fullSize)] = x;
        if (++fw == fullSize) fw = 0;

        if (++dcount >= D)
        {
            dcount = 0;
            dec[(size_t) dw] = dec[(size_t) (dw + decSize)] = x;
            if (++dw == decSize) dw = 0;
        }
        if (++hcount >= hop) { hcount = 0; analyse(); return true; }
        return false;
    }

    int  getHop() const { return hop; }

    /** Newest-aligned pointer into the filtered full-rate history: p[0] is the newest sample, p[-k] is k samples ago. */
    const float* newest() const { return full.data() + fw + fullSize - 1; }

    bool  voiced = false;
    float period = 0;   // in samples at the full rate
    float clarity = 0;

private:
    void analyse()
    {
        const float* x = dec.data() + dw + decSize - 1; // x[-k]
        const int minW = (int) (dsr * 0.008), maxW = (int) (dsr * 0.020);

        // running energy so each lag's normalisation is O(1)
        energy[0] = 0;
        const int span = std::min (decSize - 1, maxLag + maxW + 2);
        for (int i = 0; i < span; ++i) energy[(size_t) i + 1] = energy[(size_t) i] + x[-i] * x[-i];

        const float rms = std::sqrt (energy[(size_t) maxW] / (float) maxW);
        if (rms < 0.0012f) { voiced = false; clarity = 0; return; }

        float best = 0;
        for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
        {
            const int W = std::clamp (lag * 3 / 2, minW, maxW);
            const float* a = x - W + 1;
            const float* b = a - lag;
            float acc = 0;
            for (int i = 0; i < W; ++i) acc += a[i] * b[i];
            const float e = energy[(size_t) W] + energy[(size_t) (lag + W)] - energy[(size_t) lag];
            nsdf[(size_t) lag] = e > 1.0e-9f ? 2.0f * acc / e : 0.0f;
        }

        // Peaks count only after the function has first dipped, which skips the lag-zero lobe.
        const float prevLag = voiced ? period / (float) D : 0.0f;
        auto score = [&] (int lag)
        {
            float v = nsdf[(size_t) lag];
            if (prevLag > 0 && std::abs ((float) lag - prevLag) < prevLag * 0.12f + 1.0f) v += 0.06f;
            return v;
        };
        auto isPeak = [&] (int lag)
        {
            return nsdf[(size_t) lag] > 0.3f && nsdf[(size_t) lag] >= nsdf[(size_t) lag - 1] && nsdf[(size_t) lag] > nsdf[(size_t) lag + 1];
        };
        int start = minLag;
        while (start < maxLag && nsdf[(size_t) start] > 0.5f && nsdf[(size_t) start] <= nsdf[(size_t) start - 1]) ++start;

        for (int lag = start; lag <= maxLag; ++lag)
            if (isPeak (lag)) best = std::max (best, score (lag));

        int pick = 0;
        for (int lag = start; lag <= maxLag && pick == 0; ++lag)
            if (isPeak (lag) && score (lag) >= best * 0.9f) pick = lag;

        clarity = pick > 0 ? nsdf[(size_t) pick] : 0.0f;
        if (pick == 0 || clarity < (voiced ? 0.70f : 0.84f)) { voiced = false; jumpCount = 0; return; }

        const float p = refine (pick * D);

        // A sudden large jump has to survive a second look before it is believed.
        if (voiced && std::abs (p / period - 1.0f) > 0.3f && ++jumpCount < 3) return;
        jumpCount = 0;
        period = p;
        voiced = true;
    }

    float refine (int lag0) const
    {
        const float* x = newest();
        const int W = std::clamp (lag0 * 3 / 2, (int) (sr * 0.008), (int) (sr * 0.020));
        float v[40] {};
        const int r = std::min (D + 1, 18), n = 2 * r + 1;
        int bi = r;
        for (int k = 0; k < n; ++k)
        {
            const int lag = std::max (2, lag0 - r + k);
            const float* a = x - W + 1;
            const float* b = a - lag;
            float ab = 0, e = 0;
            for (int i = 0; i < W; ++i) { ab += a[i] * b[i]; e += a[i] * a[i] + b[i] * b[i]; }
            v[k] = e > 1.0e-9f ? 2 * ab / e : 0;
            if (v[k] > v[bi]) bi = k;
        }
        float off = 0;
        if (bi > 0 && bi < n - 1)
        {
            const float den = v[bi - 1] - 2 * v[bi] + v[bi + 1];
            if (std::abs (den) > 1.0e-9f) off = std::clamp (0.5f * (v[bi - 1] - v[bi + 1]) / den, -0.5f, 0.5f);
        }
        return (float) (lag0 - r + bi) + off;
    }

    double sr = 48000, dsr = 12000;
    int D = 4, minLag = 10, maxLag = 200, hop = 120;
    int fullSize = 0, decSize = 0, fw = 0, dw = 0, dcount = 0, hcount = 0, jumpCount = 0;
    Biquad lp1, lp2, hp;
    std::vector<float> full, dec, energy, nsdf;
};
} // namespace syr
