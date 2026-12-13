#pragma once
#include "Theme.h"

namespace syr
{
/** What the orb is reacting to, already smoothed for display. */
struct OrbState
{
    float level = 0, low = 0, mid = 0, high = 0, bend = 0;         // the sound
    float warmth = 0, layers = 0, echo = 0, reverb = 0, squash = 0; // what is being done to it
};

/**
    Folded satin that moves with the voice.

    A domain-warped field is cut into folds, each shaded from a lit rim to a deep shadow. Lows swell
    the cloth, mids ripple it, highs put light on it, and pitch correction leans it. Every effect
    leaves its own mark: warmth turns the shadows amber, echo sends rings outward, reverb softens
    the light, harmonies add folds.

    Rendered on the CPU, a row at a time in loops the compiler can vectorise. It costs a fraction of
    a millisecond and cannot fail in a host with a fragile graphics context.
*/
class Orb
{
public:
    static constexpr int S = 264;

    Orb() { buildPalettes(); }

    void advance (float dt, const OrbState& s)
    {
        auto ease = [dt] (float& v, float target, float up, float down) { v += (1.0f - std::exp (-dt / (target > v ? up : down))) * (target - v); };
        ease (st.level, s.level, 0.04f, 0.30f); ease (st.low, s.low, 0.06f, 0.35f);
        ease (st.mid, s.mid, 0.05f, 0.25f);     ease (st.high, s.high, 0.03f, 0.18f);
        ease (st.bend, s.bend, 0.06f, 0.06f);   ease (st.warmth, s.warmth, 0.2f, 0.2f);
        ease (st.layers, s.layers, 0.3f, 0.3f); ease (st.echo, s.echo, 0.2f, 0.2f);
        ease (st.reverb, s.reverb, 0.2f, 0.2f); ease (st.squash, s.squash, 0.05f, 0.2f);
        // The flow speeds up with the voice but never jumps, because it is time itself that bends.
        t += dt * (0.35f + 2.6f * st.level);
        ring += dt * 5.0f;
    }

    const juce::Image& render()
    {
        juce::Image::BitmapData px (image, juce::Image::BitmapData::writeOnly);
        const float ang = 0.62f + 0.14f * std::sin (t * 0.11f) + 0.22f * st.bend;
        const float ca = std::cos (ang), sa = std::sin (ang);
        const float swell = 0.46f + 0.34f * st.low, rip = 0.13f * st.mid, freq = 1.05f + 0.42f * st.layers + 0.10f * st.level;
        const float rings = st.echo * (0.05f + 0.26f * st.level), soft = std::min (0.75f, st.reverb * 0.9f);
        const float lum = 0.58f + 0.46f * std::min (1.0f, st.level * 1.5f), spark = 0.10f + 0.9f * st.high;
        const float squeeze = 1.0f + 0.16f * st.squash;

        float lut[257][3];
        for (int i = 0; i <= 256; ++i)
            for (int c = 0; c < 3; ++c)
            {
                const float a = cool[i][c] + (amber[i][c] - cool[i][c]) * st.warmth * 0.8f;
                const float b = coolSoft[i][c] + (amberSoft[i][c] - coolSoft[i][c]) * st.warmth * 0.8f;
                lut[i][c] = (a + (b - a) * soft) * lum * 255.0f;
            }

        const float inv = 2.0f / (float) S;
        for (int y = 0; y < S; ++y)
        {
            const float fy = ((float) y + 0.5f) * inv - 1.0f;
            float ph[S], sh[S];
            for (int x = 0; x < S; ++x)
            {
                const float fx = ((float) x + 0.5f) * inv - 1.0f;
                const float r2 = fx * fx + fy * fy;
                const float lens = (0.86f + 0.24f * r2) * squeeze; // slight magnification, like looking into glass
                const float px_ = fx * lens, py_ = fy * lens;
                const float u = px_ * ca + py_ * sa, v = py_ * ca - px_ * sa;
                const float w1 = fsin (1.9f * v + 0.31f * t + 0.9f * fsin (1.4f * u - 0.23f * t));
                const float w2 = fsin (2.5f * u + 1.2f * v - 0.19f * t + 1.1f * w1);
                const float w3 = fsin (4.6f * v - 2.1f * u + 1.35f * t + 1.6f * w2);
                const float w4 = fsin (9.0f * r2 - ring);
                ph[x] = (u * 1.25f + swell * w1 + 0.26f * w2 + rip * w3 + rings * w4) * freq + 0.045f * t;
                // Edge falloff and a soft window reflection near the top.
                const float e = std::clamp ((1.0f - r2) * 2.3f, 0.0f, 1.0f);
                const float hx = fx + 0.28f, hy = fy + 0.46f;
                sh[x] = 0.22f + 0.78f * e * (2.0f - e) + 0.16f * std::max (0.0f, 1.0f - 4.5f * (hx * hx + 2.2f * hy * hy));
            }
            auto* line = px.getLinePointer (y);
            for (int x = 0; x < S; ++x)
            {
                const float f = (ph[x] - std::floor (ph[x])) * 256.0f;
                const int i = std::min (255, (int) f);
                const float k = f - (float) i;
                noise = noise * 1664525u + 1013904223u;
                const float n = (float) (noise >> 24) * (1.0f / 255.0f) - 0.5f;
                // Highs glitter along the lit side of each fold.
                const float lit = lut[i][1] * (1.0f / 255.0f);
                const float gr = 1.0f + n * (0.045f + 0.15f * spark * lit * lit);
                const float m = sh[x] * gr;
                auto* p = reinterpret_cast<juce::PixelARGB*> (line + x * px.pixelStride);
                auto q = [&] (int c) { return (uint8_t) std::clamp ((lut[i][c] + (lut[i + 1][c] - lut[i][c]) * k) * m, 0.0f, 255.0f); };
                p->setARGB (255, q (0), q (1), q (2));
            }
        }
        return image;
    }

private:
    /** Parabolic sine, accurate to about 0.1%, branch-free. */
    static inline float fsin (float x)
    {
        x *= 0.15915494f;
        x -= std::floor (x + 0.5f);
        const float y = x * (8.0f - 16.0f * std::abs (x));
        return y * (0.775f + 0.225f * std::abs (y));
    }

    struct Stop { float at; juce::uint32 rgb; };
    static void fill (float (&out)[257][3], const Stop* s, int n)
    {
        for (int i = 0; i <= 256; ++i)
        {
            const float x = (float) i / 256.0f;
            int k = 0;
            while (k < n - 2 && x > s[k + 1].at) ++k;
            float f = juce::jlimit (0.0f, 1.0f, (x - s[k].at) / (s[k + 1].at - s[k].at));
            f = f * f * (3 - 2 * f);
            const juce::Colour a (s[k].rgb), b (s[k + 1].rgb);
            out[i][0] = juce::jmap (f, a.getFloatRed(), b.getFloatRed());
            out[i][1] = juce::jmap (f, a.getFloatGreen(), b.getFloatGreen());
            out[i][2] = juce::jmap (f, a.getFloatBlue(), b.getFloatBlue());
        }
    }
    static void blur (const float (&in)[257][3], float (&out)[257][3])
    {
        for (int i = 0; i <= 256; ++i)
            for (int c = 0; c < 3; ++c)
            {
                float a = 0, w = 0;
                for (int d = -40; d <= 40; ++d) { const float k = 41.0f - (float) std::abs (d); a += in[(i + d + 512) % 256][c] * k; w += k; }
                out[i][c] = a / w;
            }
    }
    void buildPalettes()
    {
        static constexpr Stop blue[]  { { 0.000f, 0xffe9f8ff }, { 0.022f, 0xff9fd0ee }, { 0.055f, 0xff0a1c44 }, { 0.16f, 0xff123c7c }, { 0.32f, 0xff2f78b8 },
                                        { 0.52f, 0xff9cc6dd }, { 0.74f, 0xffe6eff2 }, { 0.90f, 0xffc3d8e2 }, { 0.975f, 0xff86b2cc }, { 1.0f, 0xffe9f8ff } };
        static constexpr Stop warm[]  { { 0.000f, 0xfffff3df }, { 0.022f, 0xfff2c48d }, { 0.055f, 0xff2b0f1c }, { 0.16f, 0xff6a2430 }, { 0.32f, 0xffbd5a3c },
                                        { 0.52f, 0xffe8ab74 }, { 0.74f, 0xfff8ead6 }, { 0.90f, 0xffebcfae }, { 0.975f, 0xffd49a6a }, { 1.0f, 0xfffff3df } };
        fill (cool, blue, (int) std::size (blue));
        fill (amber, warm, (int) std::size (warm));
        blur (cool, coolSoft);
        blur (amber, amberSoft);
    }

    juce::Image image { juce::Image::ARGB, S, S, true, juce::SoftwareImageType() };
    float cool[257][3], amber[257][3], coolSoft[257][3], amberSoft[257][3];
    OrbState st;
    float t = 21.0f, ring = 0;
    uint32_t noise = 0x1234567;
};
} // namespace syr
