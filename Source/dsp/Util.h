#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace syr
{
constexpr float  kPi  = 3.14159265358979323846f;
constexpr double kPiD = 3.14159265358979323846;

inline float dbToGain (float db)  { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)   { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float clamp01 (float x)    { return std::clamp (x, 0.0f, 1.0f); }

inline float onePoleCoef (float ms, double sr)
{
    return ms <= 0.0f ? 1.0f : 1.0f - (float) std::exp (-1.0 / (0.001 * ms * sr));
}

/** One-pole parameter smoother. */
struct Smooth
{
    float z = 0, target = 0, a = 1;
    void prepare (double sr, float ms)  { a = onePoleCoef (ms, sr); }
    void snap (float v)                 { z = target = v; }
    float next()                        { z += a * (target - z); return z; }
    /** Advances n steps in one go, for control-rate use. */
    float skip (int n)
    {
        z = target + (z - target) * std::pow (1.0f - a, (float) n);
        if (std::abs (z - target) < 1.0e-6f) z = target;
        return z;
    }
};

/** Transposed direct-form II biquad with stereo state (RBJ designs). */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float s1[2] {}, s2[2] {};

    void reset() { s1[0] = s1[1] = s2[0] = s2[1] = 0; }

    inline float process (float x, int ch)
    {
        const float y = b0 * x + s1[ch];
        s1[ch] = b1 * x - a1 * y + s2[ch];
        s2[ch] = b2 * x - a2 * y;
        return y;
    }

    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        const double n = 1.0 / A0;
        b0 = (float) (B0 * n); b1 = (float) (B1 * n); b2 = (float) (B2 * n);
        a1 = (float) (A1 * n); a2 = (float) (A2 * n);
    }

    static double omega (double sr, double f) { return 2.0 * kPiD * std::clamp (f, 5.0, sr * 0.48) / sr; }

    void lowpass (double sr, double f, double q = 0.70710678)
    {
        const double w = omega (sr, f), c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass (double sr, double f, double q = 0.70710678)
    {
        const double w = omega (sr, f), c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double sr, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = omega (sr, f), c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double sr, double f, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = omega (sr, f), c = std::cos (w);
        const double al = std::sin (w) * 0.70710678, r = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r),
             (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
    }
    void highShelf (double sr, double f, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = omega (sr, f), c = std::cos (w);
        const double al = std::sin (w) * 0.70710678, r = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r),
             (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r);
    }
};

/** One-pole lowpass. */
struct OnePole
{
    float z = 0, a = 1;
    void setHz (double sr, double hz) { a = 1.0f - (float) std::exp (-2.0 * kPiD * std::min (hz, sr * 0.49) / sr); }
    inline float lp (float x) { z += a * (x - z); return z; }
    inline float hp (float x) { return x - lp (x); }
    void reset() { z = 0; }
};

/** Power-of-two delay line with cubic interpolated reads. */
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void prepare (int maxSamples)
    {
        int n = 16;
        while (n < maxSamples + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1; w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x) { w = (w + 1) & mask; buf[(size_t) w] = x; }
    /** d = 0 is the most recently pushed sample. */
    inline float at (int d) const { return buf[(size_t) ((w - d) & mask)]; }
    inline float read (float d) const
    {
        d = std::clamp (d, 1.0f, (float) (mask - 4));
        const int i = (int) d;
        const float f = d - (float) i;
        const float xm = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c = (x1 - xm) * 0.5f, v = x0 - x1, ww = c + v, a = ww + v + (x2 - x0) * 0.5f, b = ww + a;
        return ((a * f - b) * f + c) * f + x0;
    }
};

/** Sine LFO using a rotating phasor: no trig in the audio loop. */
struct Lfo
{
    float s = 0, c = 1, ds = 0, dc = 1;
    void set (double sr, double hz, double phase)
    {
        ds = (float) std::sin (2 * kPiD * hz / sr); dc = (float) std::cos (2 * kPiD * hz / sr);
        s = (float) std::sin (2 * kPiD * phase);    c = (float) std::cos (2 * kPiD * phase);
    }
    inline float next()
    {
        const float ns = s * dc + c * ds, nc = c * dc - s * ds;
        const float g = 1.5f - 0.5f * (ns * ns + nc * nc); // keep it on the unit circle
        s = ns * g; c = nc * g;
        return s;
    }
};
} // namespace syr
