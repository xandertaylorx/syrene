// Syrene test and render tool.
//   SyreneTests                                  run every check
//   SyreneTests --render in.wav out.wav "Preset" [key scale [param=value ...]]
//   SyreneTests --shot out.png <module 0-6> "Preset" [in.wav seconds]
//   SyreneTests --soak <seconds> [still]         run the real window with live audio and constant changes (or just leave it open)
#include "PluginEditor.h"
#include <cstdio>

using namespace syr;
static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}
static float cents (double a, double b) { return (float) (1200.0 * std::log2 (a / b)); }
using Buf = juce::AudioBuffer<float>;

/** A glottal pulse train through three vowel formants, with optional vibrato: enough like a voice to be fair. */
static std::vector<float> voice (double sr, double secs, std::function<double (double)> hz, float amp = 0.3f)
{
    const int n = (int) (sr * secs);
    std::vector<float> x ((size_t) n);
    Biquad f[3], tilt;
    f[0].peak (sr, 650, 5, 16); f[1].peak (sr, 1150, 7, 14); f[2].peak (sr, 2700, 8, 12); tilt.lowpass (sr, 900, 0.6);
    double ph = 0;
    float mx = 1.0e-6f;
    for (int i = 0; i < n; ++i)
    {
        const double h = hz (i / sr);
        ph += h / sr; ph -= std::floor (ph);
        double s = 0;
        for (int k = 1; k * h < std::min (sr * 0.45, 14000.0); ++k) s += std::sin (2 * kPiD * k * ph) / k;
        float y = tilt.process ((float) s, 0);
        for (auto& b : f) y = b.process (y, 0);
        x[(size_t) i] = y;
        mx = std::max (mx, std::abs (y));
    }
    const int fade = (int) (sr * 0.01);
    for (int i = 0; i < n; ++i) x[(size_t) i] *= amp / mx * std::min (1.0f, (float) std::min (i, n - 1 - i) / (float) fade);
    return x;
}

/** Independent frequency measurement: scans a windowed DFT around a guess, so the tuner isn't marking its own homework. */
static double measure (const float* x, int n, double sr, double guess, double rangeCents = 80)
{
    auto mag = [&] (double f)
    {
        double re = 0, im = 0;
        for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * i / n), a = 2 * kPiD * f * i / sr; re += x[i] * w * std::cos (a); im += x[i] * w * std::sin (a); }
        return re * re + im * im;
    };
    double best = guess, bm = -1;
    for (double step = 8, centre = 0, span = rangeCents; step > 0.2; span = step * 1.5, step /= 4, centre = cents (best, guess))
        for (double c = centre - span; c <= centre + span; c += step) { const double f = guess * std::exp2 (c / 1200), m = mag (f); if (m > bm) { bm = m; best = f; } }
    return best;
}

static void setP (Processor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static int presetNamed (const juce::String& n) { for (int i = 0; i < (int) std::size (kPresets); ++i) if (n == kPresets[i].name) return i; return 0; }

static Buf run (Processor& p, const std::vector<float>& in, double sr, int block = 256, double tail = 0)
{
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);
    const int n = (int) in.size() + (int) (tail * sr);
    Buf out (2, n); out.clear();
    for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, in.data(), (int) in.size());
    juce::MidiBuffer m;
    for (int i = 0; i < n; i += block)
    {
        float* ch[2] { out.getWritePointer (0, i), out.getWritePointer (1, i) };
        Buf b (ch, 2, std::min (block, n - i));
        p.processBlock (b, m);
    }
    return out;
}
static bool finite (const Buf& b) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }

static void testTransparency()
{
    std::puts ("\nTransparency and latency");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto in = voice (sr, 1.0, [] (double t) { return 180 + 30 * std::sin (5 * t); });
        TuneEngine t; t.prepare (sr); t.setLatency (TuneEngine::latencyFor (sr, true));
        TuneEngine::Params tp; t.setParams (tp);
        auto l = in, r = in; std::vector<float> hl (in.size()), hr (in.size());
        for (size_t i = 0; i < in.size(); i += 32) t.process (&l[i], &r[i], &hl[i], &hr[i], nullptr, nullptr, (int) std::min<size_t> (32, in.size() - i));
        double err = 0, e = 0;
        const size_t lat = (size_t) t.getLatency();
        for (size_t i = lat + 2000; i < in.size(); ++i) { const double d = l[i] - in[i - lat]; err += d * d; e += in[i - lat] * in[i - lat]; }
        const double db = 10 * std::log10 (err / e + 1e-20);
        check (db < -90, "tuner at zero nulls against the input at " + juce::String (sr / 1000, 1) + " kHz: " + juce::String (db, 1) + " dB");
    }
    for (int mode = 0; mode < 2; ++mode)
        for (double sr : { 44100.0, 48000.0, 192000.0 })
        {
            Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "latency", (float) mode);
            std::vector<float> imp ((size_t) (sr * 0.2), 0.0f); imp[(size_t) (sr * 0.1)] = 0.5f;
            auto o = run (p, imp, sr);
            int pk = 0; for (int i = 0; i < o.getNumSamples(); ++i) if (std::abs (o.getSample (0, i)) > std::abs (o.getSample (0, pk))) pk = i;
            const int got = pk - (int) (sr * 0.1), said = p.getLatencySamples();
            check (std::abs (got - said) <= 1, juce::String (mode ? "Studio" : "Live") + " at " + juce::String (sr / 1000, 1) + " kHz: reports " + juce::String (said) + " samples (" + juce::String (1000.0 * said / sr, 2) + " ms), measured " + juce::String (got));
        }
    {
        Processor p; setP (p, "bypass", 1);
        auto in = voice (48000, 0.5, [] (double) { return 220.0; });
        auto o = run (p, in, 48000); float worst = 0;
        for (int i = 4000; i < o.getNumSamples(); ++i) worst = std::max (worst, std::abs (o.getSample (0, i) - in[(size_t) (i - p.getLatencySamples())]));
        check (worst < 1e-6f, "bypass is bit-exact and latency-matched");
    }
}

static void testTuning()
{
    std::puts ("\nPitch correction");
    for (int mode = 0; mode < 2; ++mode)
    {
        float worst = 0; juce::String detail;
        for (int note = 41; note <= 79; note += 2)
            for (float off : { -42.0f, -18.0f, 23.0f, 40.0f })
            {
                const double sr = 48000, target = 440 * std::exp2 ((note - 69) / 12.0);
                Processor p; p.loadFactoryPreset (presetNamed ("Blank"));
                setP (p, "latency", (float) mode); setP (p, "tune_amount", 1); setP (p, "tune_speed", 0); setP (p, "tune_human", 0);
                auto in = voice (sr, 0.9, [&] (double) { return target * std::exp2 (off / 1200); });
                auto o = run (p, in, sr);
                const float e = cents (measure (o.getReadPointer (0) + 14400, 24000, sr, target), target);
                if (std::abs (e) > std::abs (worst)) { worst = e; detail = " (note " + juce::String (note) + ", " + juce::String (off) + " ct off)"; }
            }
        check (std::abs (worst) < 3, juce::String (mode ? "Studio" : "Live") + ": 80 off-key notes F2-G5, worst error " + juce::String (worst, 2) + " ct" + detail);
    }
    {
        // C major: an F# that sits nearer F should land on F, never on the black key.
        Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "tune_amount", 1); setP (p, "tune_speed", 0); setP (p, "tune_human", 0); setP (p, "tune_scale", 1);
        auto o = run (p, voice (48000, 0.9, [] (double) { return 440 * std::exp2 ((65.8 - 69) / 12.0); }), 48000);
        const double f4 = 440 * std::exp2 ((65 - 69) / 12.0);
        check (std::abs (cents (measure (o.getReadPointer (0) + 14400, 24000, 48000, f4), f4)) < 3, "scale lock pulls an F# to F in C major");
    }
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "tune_pitch", 7);
        auto o = run (p, voice (48000, 1.0, [] (double) { return 220.0; }), 48000);
        const double want = 220 * std::exp2 (7 / 12.0);
        check (std::abs (cents (measure (o.getReadPointer (0) + 14400, 24000, 48000, want), want)) < 4, "pitch shift +7 st is in tune");
        // Formants: energy near the 650 Hz resonance should stay put while the pitch moves.
        auto band = [&] (const float* x, double f) { Biquad b; b.peak (48000, f, 3, 30); double e = 0, t = 0; for (int i = 0; i < 24000; ++i) { const float y = b.process (x[i], 0); e += y * y; t += x[i] * x[i]; } return e / t; };
        const float* x = o.getReadPointer (0) + 14400;
        check (band (x, 660) > band (x, 975), "formants hold their place under a +7 st shift");
    }
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "tune_amount", 1); setP (p, "tune_speed", 0); setP (p, "tune_scale", 1);
        setP (p, "lay_on", 1); setP (p, "lay_level", 1); setP (p, "lay_mode", 0); setP (p, "lay_detune", 0);
        auto o = run (p, voice (48000, 1.0, [] (double) { return 261.63; }), 48000);
        auto power = [&] (double f) { double re = 0, im = 0; const float* x = o.getReadPointer (0) + 14400; for (int i = 0; i < 24000; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPiD * i / 24000.0); re += w * x[i] * std::cos (2 * kPiD * f * i / 48000); im += w * x[i] * std::sin (2 * kPiD * f * i / 48000); } return 10 * std::log10 (re * re + im * im + 1e-12); };
        check (power (329.63) > power (311.13) + 15, "harmony over C in C major is a major third (E, not E flat)");
    }
}

/** Pitch over time in cents relative to `ref`, from short overlapping windows. */
static std::vector<float> track (const float* x, int n, double sr, double ref, int win = 1024, int hop = 480)
{
    // Normalised autocorrelation within an octave around ref, refined by a parabola.
    std::vector<float> out;
    const int lo = (int) (sr / (ref * 1.4)), hi = (int) (sr / (ref / 1.4));
    for (int i = hi; i + win <= n; i += hop)
    {
        auto ac = [&] (int lag) { double ab = 0, e = 0; for (int k = 0; k < win; ++k) { ab += x[i + k] * x[i + k - lag]; e += x[i + k] * x[i + k] + x[i + k - lag] * x[i + k - lag]; } return 2 * ab / (e + 1e-12); };
        int best = lo; double bv = -2;
        for (int lag = lo; lag <= hi; ++lag) { const double v = ac (lag); if (v > bv) { bv = v; best = lag; } }
        const double m = ac (best - 1), p = ac (best + 1), den = m - 2 * bv + p;
        const double lag = best + (std::abs (den) > 1e-12 ? 0.5 * (m - p) / den : 0.0);
        out.push_back (cents (sr / lag, ref));
    }
    return out;
}

static void testExpressiveTuning()
{
    std::puts ("\nNatural tuning, Voice and Rider");
    const double sr = 48000, a3 = 220.0, sharp = a3 * std::exp2 (30 / 1200.0);
    // A held note sung 30 cents sharp with a 40-cent, 5.5 Hz vibrato.
    auto vib = voice (sr, 2.0, [&] (double t) { return sharp * std::exp2 (40 * std::sin (2 * kPiD * 5.5 * t) / 1200); });
    auto depth = [&] (float vibrato, float& mean)
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank"));
        setP (p, "tune_amount", 1); setP (p, "tune_speed", 0); setP (p, "tune_human", 0); setP (p, "tune_vibrato", vibrato);
        auto o = run (p, vib, sr);
        auto tr = track (o.getReadPointer (0) + 24000, 48000, sr, a3);
        float lo = 1e9f, hi = -1e9f; mean = 0;
        for (auto c : tr) { lo = std::min (lo, c); hi = std::max (hi, c); mean += c / (float) tr.size(); }
        return 0.5f * (hi - lo);
    };
    float m0 = 0, m1 = 0;
    const float d0 = depth (0, m0), d1 = depth (1, m1);
    check (d0 < 10, "Vibrato 0% flattens a 40-cent vibrato to " + juce::String (d0, 1) + " ct");
    check (d1 > 22 && std::abs (m1) < 6, "Vibrato 100% keeps it (" + juce::String (d1, 1) + " ct) around the corrected note (centre " + juce::String (m1, 1) + " ct)");

    {
        // A slow slide between notes: Flex should leave most of it alone.
        auto slide = [&] (float flex)
        {
            TuneEngine t; t.prepare (sr); t.setLatency (TuneEngine::latencyFor (sr, true));
            TuneEngine::Params tp; tp.amount = 1; tp.speedMs = 0; tp.flex = flex; t.setParams (tp);
            auto in = voice (sr, 1.5, [] (double tm) { return 200.0 * std::exp2 (tm * 5 / 12); });
            auto l = in, r = in; std::vector<float> hl (in.size()), hr (in.size());
            double sum = 0; int cnt = 0;
            for (size_t i = 0; i < in.size(); i += 32)
            {
                t.process (&l[i], &r[i], &hl[i], &hr[i], nullptr, nullptr, (int) std::min<size_t> (32, in.size() - i));
                if (i > (size_t) (sr * 0.2) && t.isVoiced()) { sum += std::abs (t.getShift()); ++cnt; }
            }
            return (float) (sum / std::max (1, cnt));
        };
        const float f0 = slide (0), f1 = slide (0.8f);
        check (f1 < f0 * 0.5f, "Flex leaves a slide mostly untouched: average pull " + juce::String (juce::roundToInt (f0 * 100)) + " ct without, " + juce::String (juce::roundToInt (f1 * 100)) + " ct with");
    }

    auto sung = [&] (std::initializer_list<std::pair<const char*, float>> v, double in, double want)
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "tune_on", 0);
        for (auto& [id, x] : v) setP (p, id, x);
        auto o = run (p, voice (sr, 1.0, [&] (double) { return in; }), sr);
        return cents (measure (o.getReadPointer (0) + 14400, 24000, sr, want), want);
    };
    {
        const float e = sung ({ { "voice_on", 1 }, { "voice_mode", 1 }, { "voice_note", 0 } }, 220 * std::exp2 (0.4 / 12), 261.63);
        check (std::abs (e) < 4, "Robot puts an A3 on the nearest C (C4), off by " + juce::String (e, 2) + " ct");
        const float s2 = sung ({ { "voice_on", 1 }, { "voice_mode", 2 } }, 220 * std::exp2 (0.77 / 12), 233.08);
        check (std::abs (s2) < 4, "Snap pulls a sharp A3 to A#3 with Tune switched off, off by " + juce::String (s2, 2) + " ct");
        const float t2 = sung ({ { "voice_on", 1 }, { "voice_pitch", 12 }, { "voice_link", 1 } }, 220, 440);
        check (std::abs (t2) < 4, "Voice transposes an octave up, off by " + juce::String (t2, 2) + " ct");
    }
    {
        // Voice at its defaults is a clean copy of the tuned voice.
        auto in = voice (sr, 0.8, [] (double t) { return 180 + 20 * std::sin (5 * t); });
        Processor a, b; a.loadFactoryPreset (presetNamed ("Blank")); b.loadFactoryPreset (presetNamed ("Blank")); setP (b, "voice_on", 1);
        auto x = run (a, in, sr, 64), y = run (b, in, sr, 64);
        float d = 0; for (int i = 0; i < x.getNumSamples(); ++i) d = std::max (d, std::abs (x.getSample (0, i) - y.getSample (0, i)));
        check (d < 1e-4f, "Voice at its defaults changes nothing (" + juce::String (gainToDb (d + 1e-9f), 0) + " dB difference)");
    }
    {
        // Phrases alternating 18 dB apart: the rider should close most of that gap.
        auto in = voice (sr, 8.0, [] (double t) { return 190 + 6 * std::sin (33 * t); }, 0.4f);
        for (size_t i = 0; i < in.size(); ++i) if ((i / (size_t) sr) % 2 == 1) in[i] *= 0.125f;
        auto gap = [&] (float rider)
        {
            Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "dyn_rider", rider);
            auto o = run (p, in, sr);
            return gainToDb (o.getRMSLevel (0, (int) (sr * 6.3), (int) (sr * 0.5))) - gainToDb (o.getRMSLevel (0, (int) (sr * 7.3), (int) (sr * 0.5)));
        };
        const float g0 = gap (0), g1 = gap (1);
        check (g1 < g0 - 8, "Rider narrows an " + juce::String (g0, 1) + " dB jump between phrases to " + juce::String (g1, 1) + " dB");
    }
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Pop Gloss")); setP (p, "tune_key", 4);
        const float flex = p.apvts.getRawParameterValue ("tune_flex")->load(), comp = p.apvts.getRawParameterValue ("dyn_comp")->load();
        int idx = 0; for (int i = 0; i < (int) std::size (kModulePresets); ++i) if (juce::String (kModulePresets[i].name) == "Sanctuary") idx = i;
        p.loadModulePreset (idx);
        const bool rest = p.apvts.getRawParameterValue ("tune_flex")->load() == flex && p.apvts.getRawParameterValue ("dyn_comp")->load() == comp
                       && p.apvts.getRawParameterValue ("tune_key")->load() == 4.0f;
        check (rest && p.apvts.getRawParameterValue ("rev_mode")->load() == 13.0f && p.apvts.getRawParameterValue ("rev_on")->load() > 0.5f,
               "a Reverb preset changes only the reverb");
        bool fin = true;
        for (int i = 0; i < (int) std::size (kModulePresets); ++i)
        {
            Processor q; q.loadModulePreset (i);
            fin &= finite (run (q, voice (48000, 0.4, [] (double t) { return 150 + 200 * t; }, 0.8f), 48000, 256, 0.2));
        }
        check (fin, juce::String ((int) std::size (kModulePresets)) + " module presets all run clean");
    }
}

static void testSafety()
{
    std::puts ("\nStability");
    juce::Random rnd (3);
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        bool fin = true; float peak = 0;
        for (int i = 0; i < (int) std::size (kPresets); ++i)
        {
            Processor p; p.loadFactoryPreset (i);
            auto in = voice (sr, 0.6, [] (double t) { return 120 + 500 * t; }, 0.9f);
            for (size_t k = in.size() / 2; k < in.size() * 3 / 4; ++k) in[k] = rnd.nextFloat() * 2 - 1;
            auto o = run (p, in, sr, 128, 0.3);
            fin &= finite (o); peak = std::max (peak, o.getMagnitude (0, o.getNumSamples()));
        }
        check (fin && peak <= 1.0f, "all presets finite and under 0 dBFS at " + juce::String (sr / 1000, 1) + " kHz, loudest peak " + juce::String (gainToDb (peak), 2) + " dBFS");
    }
    for (int rv = 0; rv < kReverbNames.size(); ++rv)
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank"));
        setP (p, "rev_mix", 0.5f); setP (p, "rev_mode", (float) rv); setP (p, "rev_decay", 15); setP (p, "rev_tone", 1); setP (p, "rev_duck", 0);
        auto o = run (p, voice (48000, 1.0, [] (double) { return 200.0; }), 48000, 512, 24.0);
        const float a = o.getRMSLevel (0, 48000 * 2, 48000), b = o.getRMSLevel (0, 48000 * 23, 48000);
        check (finite (o) && b < a, kReverbNames[rv] + " decays at maximum settings: " + juce::String (gainToDb (a), 1) + " -> " + juce::String (gainToDb (b), 1) + " dB over 21 s");
    }
    for (int ec = 0; ec < kEchoNames.size(); ++ec)
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank")); setP (p, "echo_on", 1); setP (p, "echo_mix", 0.5f); setP (p, "echo_mode", (float) ec); setP (p, "echo_fb", 1); setP (p, "echo_tone", 1); setP (p, "echo_duck", 0);
        auto o = run (p, voice (48000, 1.0, [] (double) { return 200.0; }), 48000, 512, 20.0);
        const float a = o.getRMSLevel (0, 48000 * 2, 48000), b = o.getRMSLevel (0, 48000 * 19, 48000);
        check (finite (o) && (ec == 3 ? b < 0.6f : b < a), kEchoNames[ec] + (ec == 3 ? " echo at 100% feedback self-oscillates but stays bounded: " : " echo at 100% feedback still decays: ") + juce::String (gainToDb (a), 1) + " -> " + juce::String (gainToDb (b), 1) + " dB");
    }
    {
        Processor p; p.setPlayConfigDetails (2, 2, 48000, 64); p.prepareToPlay (48000, 64);
        auto in = voice (48000, 6.0, [] (double t) { return 150 + 60 * std::sin (3 * t); });
        bool fin = true; juce::MidiBuffer m;
        for (int i = 0; i + 480 <= (int) in.size();)
        {
            for (int k = 0; k < 4; ++k) { auto* q = p.getParameters()[rnd.nextInt (p.getParameters().size())]; q->setValueNotifyingHost (rnd.nextFloat()); }
            const int n = 1 + rnd.nextInt (480);
            Buf b (2, n); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in.data() + i, n);
            if (rnd.nextInt (200) == 0) b.setSample (0, 0, std::numeric_limits<float>::quiet_NaN());
            p.processBlock (b, m); fin &= finite (b) && b.getMagnitude (0, n) <= 1.0f; i += n;
        }
        check (fin, "survives random automation of every parameter, odd block sizes and NaN input");
    }
    {
        auto in = voice (48000, 1.0, [] (double t) { return 170 + 20 * std::sin (6 * t); });
        Processor a, b; auto x = run (a, in, 48000, 64), y = run (b, in, 48000, 1024);
        float d = 0; for (int i = 0; i < x.getNumSamples(); ++i) d = std::max (d, std::abs (x.getSample (0, i) - y.getSample (0, i)));
        check (d < 1e-5f, "output doesn't depend on the host's buffer size");
    }
    {
        Processor a, b; a.loadFactoryPreset (presetNamed ("Prismatic")); setP (a, "tune_key", 5);
        juce::MemoryBlock s; a.getStateInformation (s); b.setStateInformation (s.getData(), (int) s.getSize());
        bool same = a.presetName() == b.presetName();
        for (int i = 0; i < a.getParameters().size(); ++i) same &= std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) < 1e-5f;
        check (same, "session state saves and restores");
        a.loadFactoryPreset (2);
        check (a.apvts.getRawParameterValue ("tune_key")->load() == 5.0f, "changing preset keeps the song's key");
    }
    {
        Processor p; p.loadFactoryPreset (presetNamed ("Blank"));
        static const int mel[] { 62, 64, 66, 67, 69, 71, 73, 74, 69, 66, 62, 62, 69, 74 };
        run (p, voice (48000, 7.0, [] (double t) { return 440 * std::exp2 ((mel[(int) (t * 2) % 14] - 69) / 12.0); }), 48000);
        int k = -1, s = -1; const bool ok = p.detectKey (k, s);
        check (ok && k == 2 && s == 1, "key finder hears a D major melody as " + (k >= 0 ? kKeyNames[k] + " " + scaleNames()[s] : juce::String ("nothing")));
    }
}

static void testLevels()
{
    std::puts ("\nLevel matching (change in loudness from 0 to full)");
    auto in = voice (48000, 1.5, [] (double t) { return 190 + 6 * std::sin (33 * t); }, 0.35f);
    auto rms = [&] (std::initializer_list<std::pair<const char*, float>> v) { Processor p; p.loadFactoryPreset (presetNamed ("Blank")); for (auto& [id, x] : v) setP (p, id, x); auto o = run (p, in, 48000); return gainToDb (o.getRMSLevel (0, 24000, 40000)); };
    const float base = rms ({});
    for (int m = 0; m < kCompNames.size(); ++m) { const float d = rms ({ { "dyn_comp", 1 }, { "dyn_mode", (float) m } }) - base; check (std::abs (d) < 6, "compressor " + kCompNames[m] + ": " + juce::String (d, 1) + " dB"); }
    for (int m = 0; m < 4; ++m) { const float d = rms ({ { "warm_drive", 1 }, { "warm_mode", (float) m } }) - base; check (std::abs (d) < 4, "warmth " + kWarmthNames[m] + ": " + juce::String (d, 1) + " dB"); }
    for (int m = 0; m < kReverbNames.size(); ++m) { const float d = rms ({ { "rev_mix", 1 }, { "rev_mode", (float) m }, { "rev_duck", 0 } }) - base; std::printf ("        reverb %s fully wet: %.1f dB\n", kReverbNames[m].toRawUTF8(), d); }
}

static void bench()
{
    std::puts ("\nCPU (share of one core, 48 kHz, 64-sample buffer)");
    auto in = voice (48000, 10.0, [] (double t) { return 170 + 20 * std::sin (6 * t); });
    for (auto name : { "Blank", "Signature", "Radio Ready", "Prismatic", "Shimmer Choir", "Demon", "Sanctuary" })
    {
        Processor p; p.loadFactoryPreset (presetNamed (name));
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (p, in, 48000, 64);
        const double pct = (juce::Time::getMillisecondCounterHiRes() - t0) / 100.0;
        check (pct < 40, juce::String (name).paddedRight (' ', 14) + juce::String (pct, 2) + "%");
    }
    Orb orb; OrbState s; s.level = 0.6f; s.high = 0.4f; s.echo = 0.3f;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 200; ++i) { orb.advance (0.016f, s); orb.render(); }
    std::printf ("        orb frame: %.2f ms\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 200.0);
}

static std::vector<float> readWav (const juce::String& path, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (path)));
    if (r == nullptr) { std::fprintf (stderr, "can't read %s\n", path.toRawUTF8()); std::exit (1); }
    sr = r->sampleRate;
    Buf b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return { b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples() };
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray a; for (int i = 1; i < argc; ++i) a.add (juce::String::fromUTF8 (argv[i]));

    if (a[0] == "--render")
    {
        double sr = 48000; auto in = readWav (a[1], sr);
        Processor p; p.loadFactoryPreset (presetNamed (a[3]));
        for (int i = 6; i < a.size(); ++i) setP (p, a[i].upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), a[i].fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        if (a.size() > 5) { setP (p, "tune_key", a[4].getFloatValue()); setP (p, "tune_scale", a[5].getFloatValue()); }
        auto o = run (p, in, sr, 256, 3.0);
        auto f = juce::File::getCurrentWorkingDirectory().getChildFile (a[2]); f.deleteFile();
        std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
        juce::WavAudioFormat wav;
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        return w != nullptr && w->writeFromAudioSampleBuffer (o, 0, o.getNumSamples()) ? 0 : 1;
    }
    if (a[0] == "--shot")
    {
        Processor p; p.loadFactoryPreset (presetNamed (a[3]));
        double sr = 48000;
        auto in = a.size() > 4 ? readWav (a[4], sr) : voice (sr, 2.0, [] (double t) { return 212 + 5 * std::sin (34 * t); }, 0.45f);
        const double stop = a.size() > 5 ? a[5].getDoubleValue() : 1.6;
        p.setPlayConfigDetails (2, 2, sr, 800); p.prepareToPlay (sr, 800);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<Editor*> (ed.get());
        e->setSize (Editor::W, Editor::H); e->selectModule (a[2].getIntValue());
        juce::MidiBuffer m;
        for (int i = 0; i + 800 <= (int) in.size() && i < stop * sr; i += 800)
        {
            Buf b (2, 800); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in.data() + i, 800);
            p.processBlock (b, m); e->step (800.0f / (float) sr);
        }
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        auto f = juce::File::getCurrentWorkingDirectory().getChildFile (a[1]); f.deleteFile();
        auto os = f.createOutputStream();
        return juce::PNGImageFormat().writeImageToStream (img, *os) ? 0 : 1;
    }

    if (a[0] == "--soak")
    {
        // Opens the real editor in a window with audio on its own thread, then pokes at everything.
        struct Audio final : juce::Thread
        {
            Audio (Processor& q) : Thread ("audio"), p (q), in (voice (48000, 4.0, [] (double t) { return 200 + 60 * std::sin (2 * t) + 6 * std::sin (34 * t); })) { p.setPlayConfigDetails (2, 2, 48000, 480); p.prepareToPlay (48000, 480); startThread(); }
            ~Audio() override { stopThread (2000); }
            void run() override
            {
                juce::MidiBuffer m; size_t pos = 0;
                while (! threadShouldExit())
                {
                    Buf b (2, 480); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in.data() + pos, 480);
                    p.processBlock (b, m); if (! finite (b)) bad = true; pos = (pos + 480) % (in.size() - 480); wait (10);
                }
            }
            Processor& p; std::vector<float> in; std::atomic<bool> bad { false };
        };
        struct Poke final : juce::Timer
        {
            Poke (Processor& q, double secs) : p (q), end (juce::Time::getMillisecondCounterHiRes() + secs * 1000) { open(); startTimer (120); }
            void open() { ed.reset (p.createEditor()); ed->addToDesktop (juce::ComponentPeer::windowHasTitleBar); ed->setTopLeftPosition (80, 80); ed->setVisible (true); }
            void timerCallback() override
            {
                ++n; auto* e = dynamic_cast<Editor*> (ed.get());
                if (still) { if (juce::Time::getMillisecondCounterHiRes() > end) { stopTimer(); ed.reset(); juce::MessageManager::getInstance()->stopDispatchLoop(); } return; }
                e->selectModule (n % kNumModules);
                if (n % 3 == 0) p.stepPreset (1);
                if (n % 5 == 0) setP (p, "echo_sync", (float) (n / 5 % 2));
                if (n % 11 == 0) e->setSize (Editor::W * (70 + n % 60) / 100, Editor::H * (70 + n % 60) / 100);
                if (n % 25 == 0) { ed.reset(); open(); }
                if (juce::Time::getMillisecondCounterHiRes() > end) { stopTimer(); ed.reset(); juce::MessageManager::getInstance()->stopDispatchLoop(); }
            }
            Processor& p; double end; int n = 0; bool still = false; std::unique_ptr<juce::AudioProcessorEditor> ed;
        };
        Processor p; Audio audio (p); Poke poke (p, std::max (2.0, a[1].getDoubleValue()));
        poke.still = a[2] == "still";
        juce::MessageManager::getInstance()->runDispatchLoop();
        std::printf ("soak: %d steps, audio %s\n", poke.n, audio.bad ? "BAD" : "clean");
        return audio.bad ? 1 : 0;
    }

    testTransparency(); testTuning(); testExpressiveTuning(); testSafety(); testLevels(); bench();
    std::printf ("\n%s\n", failures == 0 ? "All checks passed." : (juce::String (failures) + " checks failed.").toRawUTF8());
    return failures == 0 ? 0 : 1;
}
