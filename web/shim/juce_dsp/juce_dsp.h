#pragma once
// Stands in for JUCE when the DSP is compiled for the browser. Color.h needs one thing from juce_dsp:
// its 4x polyphase-IIR oversampler. This reproduces that filter with the coefficients JUCE designs for
// Oversampling<float> { 2, 2, filterHalfBandPolyphaseIIR, true, true }, so both builds sound the same.
#include <cmath>
#include <cstddef>
#include <vector>

namespace juce::dsp
{
template <typename T> struct AudioBlock
{
    AudioBlock (T* const* c, size_t, size_t n) : ch { c[0], c[1] }, num (n) {}
    T* getChannelPointer (size_t c) const { return ch[c]; }
    size_t getNumSamples() const { return num; }
    T* ch[2]; size_t num;
};

template <typename T> class Oversampling
{
public:
    enum FilterType { filterHalfBandFIREquiripple, filterHalfBandPolyphaseIIR };
    Oversampling (size_t, size_t, FilterType, bool, bool) {}

    void initProcessing (size_t maxBlock) { for (int c = 0; c < 2; ++c) { x2[c].assign (maxBlock * 2, 0); x4[c].assign (maxBlock * 4, 0); } reset(); }
    void reset() { for (auto& c : ch) c = {}; }
    float getLatencyInSamples() const { return 6.0f; }

    AudioBlock<T> processSamplesUp (const AudioBlock<T>& in)
    {
        const int n = (int) in.getNumSamples();
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            up (in.ch[c], x2[c].data(), n, kUp0, 4, 7, s.up0);
            up (x2[c].data(), x4[c].data(), n * 2, kUp1, 3, 5, s.up1);
        }
        T* p[2] { x4[0].data(), x4[1].data() };
        return { p, 2, (size_t) n * 4 };
    }
    void processSamplesDown (AudioBlock<T>& out)
    {
        const int n = (int) out.getNumSamples();
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            down (x4[c].data(), x2[c].data(), n * 2, kDown1, 2, 4, s.down1, s.d1);
            down (x2[c].data(), out.ch[c], n, kDown0, 3, 6, s.down0, s.d0);
            // First-order Thiran allpass: rounds the filters' delay up to a whole number of samples.
            for (int i = 0; i < n; ++i)
            {
                const T x = out.ch[c][i], a = kInt == 0 ? x : s.x1, b = kInt == 0 ? s.x1 : s.x2;
                s.x2 = s.x1; s.x1 = x;
                out.ch[c][i] = s.y1 = b + kAlpha * (a - s.y1);
            }
        }
    }

private:
    static constexpr T kUp0[7]   { 0.045728147f, 0.332501113f, 0.663202047f, 0.933855832f, 0.168087542f, 0.504485726f, 0.803780854f };
    static constexpr T kDown0[6] { 0.0542175248f, 0.383087337f, 0.748720944f, 0.196797967f, 0.573136389f, 0.914293706f };
    static constexpr T kUp1[5]   { 0.0542307794f, 0.398796976f, 0.86291784f, 0.199699581f, 0.621096849f };
    static constexpr T kDown1[4] { 0.0707659498f, 0.51316756f, 0.257853091f, 0.817317367f };
    static constexpr T kDelay = 1.5673275f;
    static constexpr int kInt = kDelay >= 1.618f ? 1 : 0;
    static constexpr T kFrac = kDelay - (T) kInt, kAlpha = (1 - kFrac) / (1 + kFrac);

    static inline T chain (T x, const T* k, T* z, int from, int to)
    {
        for (int i = from; i < to; ++i) { const T y = k[i] * x + z[i]; z[i] = x - k[i] * y; x = y; }
        return x;
    }
    static void up (const T* in, T* out, int n, const T* k, int direct, int total, T* z)
    {
        for (int i = 0; i < n; ++i) { const T x = in[i]; out[2 * i] = chain (x, k, z, 0, direct); out[2 * i + 1] = chain (x, k, z, direct, total); }
    }
    static void down (const T* in, T* out, int n, const T* k, int direct, int total, T* z, T& delay)
    {
        for (int i = 0; i < n; ++i)
        {
            const T a = chain (in[2 * i], k, z, 0, direct), b = chain (in[2 * i + 1], k, z, direct, total);
            out[i] = (delay + a) * (T) 0.5; delay = b;
        }
    }

    struct Channel { T up0[7] {}, up1[5] {}, down0[6] {}, down1[4] {}, d0 = 0, d1 = 0, x1 = 0, x2 = 0, y1 = 0; } ch[2];
    std::vector<T> x2[2], x4[2];
};
} // namespace juce::dsp
