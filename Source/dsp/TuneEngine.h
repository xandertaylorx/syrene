#pragma once
#include "PitchDetector.h"
#include "Scales.h"

namespace syr
{
/**
    Pitch correction, formant shifting and harmonies.

    A causal take on pitch-synchronous overlap-add. One analysis pass tracks the period and
    drops phase-locked marks on the input; any number of synthesis voices then re-space grains
    cut at those marks. Moving the spacing moves the pitch, resampling inside a grain moves the
    formants, and neither touches the other, so a corrected vocal keeps its own throat.

    Grains are rendered sample by sample and marks ahead of "now" are extrapolated, so the
    delay is a free choice instead of several periods: 3 ms for tracking, 12 ms for mixing.

    Where nothing needs doing (unvoiced sounds, or tuning at zero) the grains line up with
    their own source and sum back to an exact copy of the input.
*/
class TuneEngine
{
public:
    static constexpr int kMaxHarm = 4, kTaps = 16, kPhases = 256, kGuard = 10;

    struct Params
    {
        float amount = 0, speedMs = 20, human = 0, formant = 0, pitch = 0;
        float flex = 0;      // 0 = always correct; higher leaves slides and runs alone until they settle near a note
        float vibrato = 0;   // 0 = retune flattens vibrato; 1 = the singer's vibrato rides on the corrected note
        int   key = 0, scale = 0;
        // The Voice module: a second render of the same grains, with its own pitch, formant and mode.
        bool  voiceOn = false;
        int   voiceMode = 0, voiceNote = 0;  // Transpose, Robot, Snap
        float voicePitch = 0, voiceFormant = 0;
        float harmLevel = 0, harmDetune = 0, harmSpread = 1, harmFormant = 0;
        int   harmMode = 0;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        detector.prepare (sr);
        int n = 4096;
        while (n < (int) (sr * 0.16)) n <<= 1;
        size = n; mask = n - 1;
        for (auto& r : ring) r.assign ((size_t) n * 2, 0.0f);
        buildSinc();
        harmGain.prepare (sr, 30.0f);
        setLatency (latency);
        reset();
    }

    void reset()
    {
        detector.reset();
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        now = size; markCount = 0; corr = 0; note = 0; noteAge = 0; wasVoiced = false;
        centre = 0; robotNote = -1; snapNote = 0; voiceCorr = 0;
        main.reset ((double) (now - latency));
        alter.reset ((double) (now - latency));
        for (int i = 0; i < kMaxHarm; ++i) { harm[i].reset ((double) now - latency - harmDelay (i)); harmShift[i] = 0; }
        harmGain.snap (0);
        histogram.fill (0);
    }

    static int latencyFor (double sampleRate, bool live) { return (int) std::lround (sampleRate * (live ? 0.003 : 0.012)); }
    void setLatency (int samples)
    {
        latency = samples;
        main.reset ((double) (now - latency));
        alter.reset ((double) (now - latency));
        for (int i = 0; i < kMaxHarm; ++i) harm[i].reset ((double) now - latency - harmDelay (i));
    }
    int getLatency() const { return latency; }

    void setParams (const Params& q) { p = q; harmGain.target = q.harmLevel; }

    /** Replaces l/r with the tuned voice and writes the harmonies, separately, to hl/hr.
        When the Voice module is on, its version of the voice goes to al/ar (which may be null otherwise). */
    void process (float* l, float* r, float* hl, float* hr, float* al, float* ar, int num)
    {
        const bool passthrough = p.amount <= 0.0005f && std::abs (p.pitch) < 0.005f && std::abs (p.formant) < 0.005f;
        const float mainFormant = std::exp2 (p.formant / 12.0f);
        const bool voice = p.voiceOn && al != nullptr && ar != nullptr;
        const bool voicePass = passthrough && p.voiceMode == 0 && std::abs (p.voicePitch) < 0.005f && std::abs (p.voiceFormant) < 0.005f;
        const float voiceFormant = std::exp2 ((p.formant + p.voiceFormant) / 12.0f);
        if (voice && ! alterLive) alter.reset ((double) (now - latency));
        alterLive = voice;
        const float harmFormant = std::exp2 (p.harmFormant / 12.0f);
        const auto voices = harmonyVoices (p.harmMode);

        for (int i = 0; i < num; ++i)
        {
            ++now;
            const int w = (int) (now & mask);
            ring[0][(size_t) w] = ring[0][(size_t) (w + size)] = l[i];
            ring[1][(size_t) w] = ring[1][(size_t) (w + size)] = r[i];

            if (detector.push (0.5f * (l[i] + r[i]))) track (voices);

            render (main, (double) (now - latency), passthrough, passthrough ? 0.0f : p.amount * corr + p.pitch, mainFormant, l[i], r[i]);
            if (voice)
            {
                if (voicePass) { al[i] = l[i]; ar[i] = r[i]; alter.reset ((double) (now - latency)); }
                else render (alter, (double) (now - latency), false, voiceShift(), voiceFormant, al[i], ar[i]);
            }

            hl[i] = hr[i] = 0;
            const float hg = harmGain.next();
            if (hg > 1.0e-4f)
            {
                for (int v = 0; v < voices.count; ++v)
                {
                    float a, b;
                    render (harm[v], (double) (now - latency - harmDelay (v)), false, harmShift[v], harmFormant, a, b);
                    const float g = hg * voices.gain * (detector.voiced ? 1.0f : 0.55f);
                    harmVoicedGain[v] += 0.002f * (g - harmVoicedGain[v]);
                    const float pan = voices.pan[v] * p.harmSpread;
                    hl[i] += a * harmVoicedGain[v] * std::min (1.0f, 1.0f - pan);
                    hr[i] += b * harmVoicedGain[v] * std::min (1.0f, 1.0f + pan);
                }
            }
            else
            {
                for (int v = 0; v < kMaxHarm; ++v)
                    if (harm[v].count > 0) { harm[v].reset ((double) now - latency - harmDelay (v)); harmVoicedGain[v] = 0; }
            }
        }
    }

    // For the display, read from the audio thread only.
    bool  isVoiced() const    { return detector.voiced; }
    float getPitch() const    { return inPitch; }
    int   getNote() const     { return note; }
    float getShift() const    { return p.amount * corr + p.pitch; }
    float voiceShift() const
    {
        if (p.voiceMode == 0) return p.amount * corr + p.pitch + p.voicePitch;
        return voiceCorr + p.voicePitch;
    }
    std::array<float, 12> histogram {};   // how long each pitch class has been sung, for key detection

private:
    struct Grain
    {
        double pos = 0;          // read position
        float rate = 1, t = 0, left = 1, right = 1; // t runs from -left to +right
        bool fixedPhase = false;
        float coef[kTaps] {};
    };

    struct Voice
    {
        static constexpr int kMax = 12;
        Grain g[kMax];
        int count = 0;
        double nextTs = 0, lastTs = 0;
        float half = 240;
        bool voiced = false;
        void reset (double u) { count = 0; nextTs = lastTs = u; half = 1; voiced = false; }
    };

    struct HarmonySet { int count = 0; int steps[kMaxHarm] {}; float pan[kMaxHarm] {}; float gain = 1; };

    static HarmonySet harmonyVoices (int mode)
    {
        // steps are scale degrees; +-100 marks a plain octave
        switch (mode)
        {
            case 0:  return { 2, { 2, 2 },            { -0.8f, 0.8f }, 0.62f };
            case 1:  return { 2, { 4, 4 },            { -0.8f, 0.8f }, 0.62f };
            case 2:  return { 2, { 2, 4 },            { -0.8f, 0.8f }, 0.75f };
            case 3:  return { 1, { -100 },            { 0.0f },        0.90f };
            case 4:  return { 2, { -100, 100 },       { -0.5f, 0.5f }, 0.70f };
            default: return { 4, { 2, 4, -3, -100 },  { -0.9f, 0.9f, 0.5f, -0.4f }, 0.55f };
        }
    }

    int harmDelay (int v) const { static constexpr float ms[kMaxHarm] { 6.0f, 11.0f, 15.0f, 9.0f }; return (int) (ms[v] * 0.001 * sr); }

    void buildSinc()
    {
        for (int ph = 0; ph <= kPhases; ++ph)
        {
            const double f = (double) ph / kPhases;
            double sum = 0;
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (double) (k - (kTaps / 2 - 1)) - f;
                const double s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPiD * x) / (kPiD * x);
                const double wx = x / (kTaps / 2);
                const double win = std::abs (wx) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos (kPiD * wx) + 0.08 * std::cos (2 * kPiD * wx);
                sinc[ph][k] = (float) (s * win);
                sum += s * win;
            }
            for (int k = 0; k < kTaps; ++k) sinc[ph][k] = (float) (sinc[ph][k] / sum);
        }
    }

    void phaseCoefs (float frac, float* out) const
    {
        const float x = frac * kPhases;
        const int i = std::min ((int) x, kPhases - 1);
        const float f = x - (float) i;
        for (int k = 0; k < kTaps; ++k) out[k] = sinc[i][k] + f * (sinc[i + 1][k] - sinc[i][k]);
    }

    /** Runs once per detector hop: note decision, correction glide and mark placement. */
    void track (const HarmonySet& set)
    {
        const float dtMs = (float) (1000.0 * detector.getHop() / sr);
        if (! detector.voiced)
        {
            wasVoiced = false;
            noteAge = 0;
            return;
        }

        const double T = detector.period;
        inPitch = 69.0f + 12.0f * (float) std::log2 (sr / T / 440.0);
        const auto& sc = kScales[(size_t) std::clamp (p.scale, 0, (int) kScales.size() - 1)];
        // Hold the current note through brief excursions (vibrato, scoops), but give way if the voice really has moved.
        // A vibrato peak or a scoop can cross the halfway point between notes for a few tens of milliseconds;
        // that is not a new note, so the current one is kept until the voice stays away or goes well past it.
        int target = quantise (inPitch, p.key, sc.mask, 0);
        if (wasVoiced && target != note)
        {
            disagree += dtMs;
            const bool near = std::abs (inPitch - (float) note) < 0.85f && inScale (note, p.key, sc.mask);
            const bool close = quantise (inPitch, p.key, sc.mask, note) == note;
            if (near && (disagree < 85.0f || (close && disagree < 150.0f))) target = note;
        }
        else disagree = 0;
        if (target != note) noteAge = 0;
        note = target;
        noteAge += dtMs;

        auto& h = histogram[(size_t) ((((int) std::lround (inPitch)) % 12 + 12) % 12)];
        h += dtMs * detector.clarity;

        // The centre of the note, with vibrato averaged out. It follows quickly while a note is new.
        if (! wasVoiced) centre = inPitch;
        else centre += (1.0f - std::exp (-dtMs / (noteAge < 140.0f ? 30.0f : 150.0f))) * (inPitch - centre);

        // Flex: no pull while the voice is far from any note (a slide, a run, a fall-off); full pull once it settles near one.
        float reach = 1.0f;
        if (p.flex > 0.001f)
        {
            const float outer = lerp (1.1f, 0.14f, p.flex), inner = outer * 0.38f;
            const float d = std::abs ((float) target - (p.vibrato > 0.001f ? centre : inPitch));
            const float x = clamp01 ((d - inner) / std::max (0.01f, outer - inner));
            reach = 1.0f - x * x * (3.0f - 2.0f * x);
        }
        // Vibrato: aim the note's centre at the target and let the wobble around it through.
        const float wobble = p.vibrato * std::clamp (inPitch - centre, -1.2f, 1.2f);

        // Humanise relaxes the pull once a note is being held, which lets vibrato through.
        const float want = reach * ((float) target - inPitch + wobble);
        const float tau = p.speedMs + p.human * 260.0f * clamp01 ((noteAge - 60.0f) / 200.0f);
        if (! wasVoiced) corr = p.speedMs < 1.0f ? want : want * std::exp (-p.speedMs / 60.0f);
        corr += (tau < 0.5f ? 1.0f : 1.0f - std::exp (-dtMs / tau)) * (want - corr);

        // Voice module targets, always instant: that is the point of Robot and Snap.
        if (p.voiceOn && p.voiceMode != 0)
        {
            int vt;
            if (p.voiceMode == 1)
            {
                // Robot: one note, in whichever octave the singer is nearest, so it stays in their register.
                const int pc = ((p.voiceNote % 12) + 12) % 12;
                vt = pc + 12 * (int) std::lround ((inPitch - (float) pc) / 12.0f);
                if (robotNote >= 0 && std::abs ((float) robotNote - inPitch) < 7.5f) vt = robotNote;
                robotNote = vt;
            }
            else
            {
                vt = quantise (inPitch, p.key, sc.mask, wasVoiced ? snapNote : 0);
                snapNote = vt;
            }
            voiceCorr = (float) vt - inPitch;
        }
        else voiceCorr = 0;

        drift += dtMs * 0.001f;
        for (int v = 0; v < set.count; ++v)
        {
            const int st = set.steps[v];
            const int hn = st == 100 ? note + 12 : st == -100 ? note - 12 : stepInScale (note, st, p.key, sc.parent);
            const float cents = p.harmDetune * ((v & 1) ? 0.14f : -0.14f) + p.harmDetune * 0.06f * std::sin (drift * (4.1f + (float) v * 0.7f) + (float) v * 2.0f);
            const float tgt = (float) hn - inPitch + cents;
            if (! wasVoiced) harmShift[v] = tgt;
            harmShift[v] += (1.0f - std::exp (-dtMs / 18.0f)) * (tgt - harmShift[v]);
        }

        placeMarks (T);
        wasVoiced = true;
    }

    void pushMark (double m)
    {
        marks[(size_t) (markCount & 63)] = m;
        ++markCount;
    }
    double mark (int back) const { return marks[(size_t) ((markCount - 1 - back) & 63)]; }

    void placeMarks (double T)
    {
        const float* x = detector.newest();
        const auto lag = [&] (double t) { return (int) ((double) now - t); }; // sample position -> offset into x

        if (! wasVoiced || markCount == 0 || (double) now - mark (0) > 3 * T + sr * 0.01)
        {
            // Start on the strongest point of the latest period, then fill in the past.
            int best = 0; float bv = -1;
            const int half = std::max (2, (int) (T * 0.08));
            for (int k = half; k < (int) T + half; ++k)
            {
                float e = 0;
                for (int j = -half; j <= half; j += 2) e += x[-(k + j)] * x[-(k + j)];
                if (e > bv) { bv = e; best = k; }
            }
            markCount = 0;
            const double m = (double) now - best;
            for (int k = 3; k >= 0; --k) pushMark (m - k * T);
            return;
        }

        const int search = std::max (2, (int) (T * 0.12)), hw = (int) (T * 0.5);
        while (mark (0) + T + search + hw + 2 <= (double) now)
        {
            // Line the next period up with the last one by correlation.
            const int a = lag (mark (0)), b = lag (mark (0) + T);
            const int strideC = std::max (1, (int) (sr / 16000.0));
            auto corrAt = [&] (int d, int stride)
            {
                float ab = 0, bb = 1.0e-9f;
                for (int j = -hw; j <= hw; j += stride) { const float u = x[-(a - j)], v = x[-(b - d - j)]; ab += u * v; bb += v * v; }
                return ab / std::sqrt (bb);
            };
            int bd = 0; float bv = -1.0e9f;
            for (int d = -search; d <= search; d += strideC) { const float c = corrAt (d, strideC); if (c > bv) { bv = c; bd = d; } }
            const int c0 = bd;
            bv = -1.0e9f;
            for (int d = c0 - strideC; d <= c0 + strideC; ++d) { const float c = corrAt (d, 1); if (c > bv) { bv = c; bd = d; } }
            const float cm = corrAt (bd - 1, 1), cp = corrAt (bd + 1, 1), den = cm - 2 * bv + cp;
            const double off = std::abs (den) > 1.0e-12f ? std::clamp (0.5f * (cm - cp) / den, -0.5f, 0.5f) : 0.0f;
            const double frac = ((double) now - (mark (0) + T) - b) - ((double) now - mark (0) - a); // lost to integer truncation
            pushMark (mark (0) + T + bd + off + frac);
        }
    }

    /** The analysis mark nearest `ts` that a grain is allowed to use without reading the future. */
    double markFor (double ts, double T, double maxOffset) const
    {
        double m;
        const double last = mark (0);
        const int avail = std::min (markCount, 60);
        if (ts >= last) m = last + std::round ((ts - last) / T) * T;
        else
        {
            int k = 0;
            while (k + 1 < avail && mark (k) > ts) ++k;
            m = mark (k);
            if (m > ts) m -= std::round ((m - ts) / T) * T;
            else if (k > 0 && mark (k - 1) - ts < ts - m) m = mark (k - 1);
        }
        while (m - ts > maxOffset) m -= T;
        return m;
    }

    inline void render (Voice& v, double u, bool passthrough, float shift, float formant, float& outL, float& outR)
    {
        while (v.nextTs - v.half <= u) spawn (v, u, passthrough, shift, formant);

        float sumL = 0, sumR = 0, sumW = 0;
        for (int i = 0; i < v.count;)
        {
            auto& g = v.g[i];
            if (g.t >= g.right) { g = v.g[--v.count]; continue; }
            const float x = g.t < 0 ? g.t / g.left : g.t / g.right;
            const float q = std::max (0.0f, 1.0f - x * x), w = q * q;

            const auto ip = (int64_t) std::floor (g.pos);
            const int base = (int) ((ip - (kTaps / 2 - 1)) & mask);
            float tmp[kTaps];
            const float* c = g.coef;
            if (! g.fixedPhase) { phaseCoefs ((float) (g.pos - (double) ip), tmp); c = tmp; }
            const float* a = ring[0].data() + base;
            const float* b = ring[1].data() + base;
            float sa = 0, sb = 0;
            for (int k = 0; k < kTaps; ++k) { sa += a[k] * c[k]; sb += b[k] * c[k]; }
            sumL += w * sa; sumR += w * sb; sumW += w;

            g.t += 1.0f;
            g.pos += g.rate;
            ++i;
        }
        const float n = 1.0f / std::max (sumW, 0.4f);
        outL = sumL * n;
        outR = sumR * n;
    }

    void spawn (Voice& v, double u, bool passthrough, float shift, float formant)
    {
        const bool voiced = detector.voiced && markCount > 0 && ! passthrough;
        double ts = v.nextTs, ta = ts, spacing;
        float half;
        float rate = passthrough ? 1.0f : formant;

        if (voiced)
        {
            const double T = detector.period;
            const double ratio = std::clamp ((double) std::exp2 (shift / 12.0f), 0.25, 4.0);
            spacing = T / ratio;
            half = (float) std::max (T, spacing * 0.65) / std::max (rate, 0.8f);
            const double maxOffset = (double) latency - kGuard - std::abs (rate - 1.0f) * half;

            if (! v.voiced)
            {
                // Entering a note: begin on a real mark so the join is seamless.
                const double m = markFor (ts, T, maxOffset);
                if (m >= v.lastTs + 1.0 && m >= u && std::abs (m - ts) < 0.5 * T) ts = m;
            }
            ta = markFor (ts, T, maxOffset);
        }
        else
        {
            half = (float) (sr * 0.005);
            spacing = half;
            if (std::abs (rate - 1.0f) < 1.0e-4f) rate = 1.0f;
            else ta = ts - std::max (0.0f, std::abs (rate - 1.0f) * half - (float) (latency - kGuard));
        }
        v.voiced = voiced;

        if (v.count < Voice::kMax)
        {
            auto& g = v.g[v.count++];
            g.left  = (float) std::max (1.0, ts - u);
            g.right = half;
            g.t     = (float) (u - ts);
            g.rate  = rate;
            g.pos   = ta + (u - ts) * rate;
            g.fixedPhase = rate == 1.0f;
            if (g.fixedPhase)
            {
                const double r = std::round (g.pos);
                if (std::abs (g.pos - r) < 1.0e-4) g.pos = r;
                phaseCoefs ((float) (g.pos - std::floor (g.pos)), g.coef);
            }
        }
        v.lastTs = ts;
        v.nextTs = ts + spacing;
        v.half   = half;
    }

    double sr = 48000;
    int size = 0, mask = 0, latency = 576;
    int64_t now = 0;
    std::vector<float> ring[2];
    float sinc[kPhases + 1][kTaps] {};

    PitchDetector detector;
    Params p;
    Voice main, alter, harm[kMaxHarm];
    float harmShift[kMaxHarm] {}, harmVoicedGain[kMaxHarm] {};
    Smooth harmGain;
    std::array<double, 64> marks {};
    int markCount = 0, note = 0;
    float corr = 0, inPitch = 0, noteAge = 0, drift = 0, disagree = 0, centre = 0, voiceCorr = 0;
    int robotNote = -1, snapNote = 0;
    bool alterLive = false;
    bool wasVoiced = false;
};
} // namespace syr
