// Syrene's signal chain for the browser: the plugin's own DSP headers, compiled to WebAssembly.
// The order and wiring follow Processor::processChunk in Source/PluginProcessor.cpp; keep the two in step.
// web/check.mjs renders through both and compares them.
#include "params.gen.h"
#include "../Source/dsp/TuneEngine.h"
#include "../Source/dsp/Dynamics.h"
#include "../Source/dsp/Color.h"
#include "../Source/dsp/Space.h"
#include <memory>
#define EXPORT(name) extern "C" __attribute__ ((export_name (#name)))

using namespace syr;
namespace
{
constexpr float kDivBeats[] { 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f };
constexpr int kChunk = 32, kMaxBlock = 128;
enum SmoothId { sIn, sOut, sBypass, sWetOnly, sTuneAmt, sFormant, sPitch, sHarm, sDouble, sDetune, sSpread, sHarmFormant,
                sComp, sGate, sDeess, sLowCut, sBlend, sDrive, sBody, sClarity, sPresence, sAir,
                sEchoMix, sEchoFb, sEchoTone, sEchoDuck, sRevMix, sRevDecay, sRevTone, sRevDuck, kNumSmooth };
enum Tel { tLevel, tLow, tMid, tHigh, tPitch, tNote, tShift, tGr, tIn, tOut, tLatency, tHist, kNumTel = tHist + 12 };

float q[kNumParams], bufIn[2][kMaxBlock], bufOut[2][kMaxBlock], tel[kNumTel];

struct Engine
{
    double sr, bpm = 120;
    bool liveMode;
    TuneEngine tune;
    Gate gate; Compressor comp; DeEsser deess; Limiter limiter;
    Warmth warmth; Tone tone; Doubler doubler;
    Echo echo; Reverb reverb;
    DelayLine dry[2];
    OnePole bandLo, bandHi;
    float eLevel = 0, eLow = 0, eMid = 0, eHigh = 0;
    bool echoIdle = true, reverbIdle = true, snapNext = true;
    std::array<Smooth, kNumSmooth> sm;

    explicit Engine (double rate) : sr (rate), liveMode (q[p_latency] < 0.5f)
    {
        tune.prepare (sr); tune.setLatency (TuneEngine::latencyFor (sr, liveMode));
        gate.prepare (sr); comp.prepare (sr); deess.prepare (sr); limiter.prepare (sr);
        warmth.prepare (sr, kChunk); tone.prepare (sr); doubler.prepare (sr);
        echo.prepare (sr); reverb.prepare (sr);
        for (auto& d : dry) d.prepare ((int) (sr * 0.02) + 64);
        bandLo.setHz (sr, 320.0); bandHi.setHz (sr, 3200.0);
        for (auto& s : sm) s.prepare (sr, 22.0f);
        sm[sLowCut].prepare (sr, 40.0f); sm[sRevDecay].prepare (sr, 80.0f);
    }

    void block (int total)
    {
        const bool live = q[p_latency] < 0.5f;
        if (live != liveMode) { liveMode = live; tune.setLatency (TuneEngine::latencyFor (sr, live)); }
        float pkIn = 0, pkOut = 0;
        for (int pos = 0; pos < total; pos += kChunk)
        {
            const int n = std::min (kChunk, total - pos);
            float l[kChunk], r[kChunk];
            const float g = dbToGain (q[p_in_gain]);
            for (int i = 0; i < n; ++i)
            {
                const float a = bufIn[0][pos + i], b = bufIn[1][pos + i];
                l[i] = std::isfinite (a) ? std::clamp (a, -8.0f, 8.0f) : 0.0f;
                r[i] = std::isfinite (b) ? std::clamp (b, -8.0f, 8.0f) : 0.0f;
                pkIn = std::max (pkIn, std::max (std::abs (l[i]), std::abs (r[i])) * g);
            }
            chunk (l, r, n);
            for (int i = 0; i < n; ++i) { bufOut[0][pos + i] = l[i]; bufOut[1][pos + i] = r[i]; pkOut = std::max (pkOut, std::max (std::abs (l[i]), std::abs (r[i]))); }
        }
        tel[tLevel] = eLevel; tel[tLow] = eLow; tel[tMid] = eMid; tel[tHigh] = eHigh;
        tel[tPitch] = tune.isVoiced() ? tune.getPitch() : 0.0f;
        tel[tNote] = tune.isVoiced() ? (float) tune.getNote() : -1.0f;
        tel[tShift] = tune.getShift(); tel[tGr] = comp.grDb;
        tel[tIn] = std::max (tel[tIn], pkIn); tel[tOut] = std::max (tel[tOut], pkOut);
        tel[tLatency] = (float) (1000.0 * (tune.getLatency() + warmth.latency()) / sr);
        for (size_t i = 0; i < 12; ++i) tel[tHist + i] = tune.histogram[i];
    }

    void chunk (float* l, float* r, int n)
    {
        auto set = [this] (SmoothId id, float v) { sm[id].target = v; };
        const float tn = q[p_tune_on], ly = q[p_lay_on], dy = q[p_dyn_on], wm = q[p_warm_on], ec = q[p_echo_on], rv = q[p_rev_on];
        set (sIn, dbToGain (q[p_in_gain])); set (sOut, dbToGain (q[p_out_gain])); set (sBypass, q[p_bypass]); set (sWetOnly, q[p_wet_only]);
        set (sTuneAmt, q[p_tune_amount] * tn); set (sFormant, q[p_tune_formant] * tn); set (sPitch, q[p_tune_pitch] * tn);
        set (sHarm, q[p_lay_level] * ly); set (sDouble, q[p_lay_double] * ly); set (sDetune, q[p_lay_detune]); set (sSpread, q[p_lay_spread]); set (sHarmFormant, q[p_lay_formant]);
        set (sComp, q[p_dyn_comp] * dy); set (sGate, q[p_dyn_gate] * dy); set (sDeess, q[p_dyn_deess] * dy); set (sLowCut, dy > 0.5f ? q[p_dyn_lowcut] : 20.0f); set (sBlend, q[p_dyn_blend]);
        set (sDrive, q[p_warm_drive] * wm); set (sBody, q[p_warm_body] * wm); set (sClarity, q[p_warm_clarity] * wm); set (sPresence, q[p_warm_presence] * wm); set (sAir, q[p_warm_air] * wm);
        set (sEchoMix, q[p_echo_mix] * ec); set (sEchoFb, q[p_echo_fb] * 0.98f); set (sEchoTone, q[p_echo_tone]); set (sEchoDuck, q[p_echo_duck]);
        set (sRevMix, q[p_rev_mix] * rv); set (sRevDecay, q[p_rev_decay]); set (sRevTone, q[p_rev_tone]); set (sRevDuck, q[p_rev_duck]);

        auto before = [this] (SmoothId id) { return snapNext ? sm[id].target : sm[id].z; };
        const float inG0 = before (sIn), outG0 = before (sOut), byp0 = before (sBypass), wo0 = before (sWetOnly), em0 = before (sEchoMix), rm0 = before (sRevMix);
        if (snapNext) { for (auto& s : sm) s.snap (s.target); snapNext = false; }
        else for (auto& s : sm) s.skip (n);
        const auto v = [this] (SmoothId id) { return sm[id].z; };
        const float inv = 1.0f / (float) n;
        auto ramp = [inv] (float a, float b, int i) { return a + (b - a) * (float) (i + 1) * inv; };

        float dl[kChunk], dr[kChunk];
        const int lat = tune.getLatency() + warmth.latency();
        for (int i = 0; i < n; ++i)
        {
            dry[0].push (l[i]); dry[1].push (r[i]);
            dl[i] = dry[0].at (lat); dr[i] = dry[1].at (lat);
            const float g = ramp (inG0, v (sIn), i);
            l[i] *= g; r[i] *= g;
        }

        gate.process (l, r, n, v (sGate));
        TuneEngine::Params tp;
        tp.amount = v (sTuneAmt); tp.speedMs = q[p_tune_speed]; tp.human = q[p_tune_human]; tp.formant = v (sFormant); tp.pitch = v (sPitch);
        tp.key = (int) q[p_tune_key]; tp.scale = (int) q[p_tune_scale];
        tp.harmLevel = v (sHarm); tp.harmMode = (int) q[p_lay_mode]; tp.harmDetune = v (sDetune); tp.harmSpread = v (sSpread); tp.harmFormant = v (sHarmFormant);
        tune.setParams (tp);
        float hl[kChunk], hr[kChunk];
        tune.process (l, r, hl, hr, nullptr, nullptr, n);
        for (int i = 0; i < n; ++i) { l[i] += hl[i]; r[i] += hr[i]; }

        tone.lowCut (l, r, n, v (sLowCut));
        comp.process (l, r, n, v (sComp), (int) q[p_dyn_mode], v (sBlend));
        warmth.process (l, r, n, v (sDrive), (int) q[p_warm_mode]);
        tone.eq (l, r, n, v (sBody), v (sClarity), v (sPresence), v (sAir));
        deess.process (l, r, n, v (sDeess));
        doubler.process (l, r, n, v (sDouble), v (sDetune), v (sSpread));

        float ewl[kChunk] {}, ewr[kChunk] {}, rwl[kChunk] {}, rwr[kChunk] {};
        const float em1 = v (sEchoMix), rm1 = v (sRevMix);
        if (em0 > 1.0e-5f || em1 > 1.0e-5f)
        {
            if (echoIdle) { echo.reset(); echoIdle = false; }
            const float ms = q[p_echo_sync] > 0.5f ? (float) (60000.0 / bpm) * kDivBeats[(int) q[p_echo_div]] : q[p_echo_time];
            echo.process (l, r, ewl, ewr, n, (int) q[p_echo_mode], ms, v (sEchoFb), v (sEchoTone), v (sEchoDuck));
        }
        else echoIdle = true;

        const auto dryGain = [] (float m) { return std::min (1.0f, 2.0f * (1.0f - m)); };
        const auto wetGain = [] (float m) { return std::min (1.0f, 2.0f * m); };
        for (int i = 0; i < n; ++i)
        {
            const float m = ramp (em0, em1, i), d = dryGain (m), w = wetGain (m);
            ewl[i] *= w; ewr[i] *= w; l[i] *= d; r[i] *= d;
        }
        if (rm0 > 1.0e-5f || rm1 > 1.0e-5f)
        {
            if (reverbIdle) { reverb.reset(); reverbIdle = false; }
            float sl[kChunk], srr[kChunk];
            for (int i = 0; i < n; ++i) { sl[i] = l[i] + 0.7f * ewl[i]; srr[i] = r[i] + 0.7f * ewr[i]; }
            reverb.process (sl, srr, rwl, rwr, n, (int) q[p_rev_mode], v (sRevDecay), q[p_rev_pre], v (sRevTone), v (sRevDuck));
        }
        else reverbIdle = true;

        for (int i = 0; i < n; ++i)
        {
            const float m = ramp (rm0, rm1, i), d = dryGain (m), w = wetGain (m), direct = d * (1.0f - ramp (wo0, v (sWetOnly), i)), g = ramp (outG0, v (sOut), i);
            l[i] = (l[i] * direct + ewl[i] * d + rwl[i] * w) * g;
            r[i] = (r[i] * direct + ewr[i] * d + rwr[i] * w) * g;
            if (! std::isfinite (l[i] + r[i])) { l[i] = r[i] = 0; snapNext = true; }
        }
        limiter.process (l, r, n);
        if (byp0 > 0 || v (sBypass) > 0)
            for (int i = 0; i < n; ++i) { const float b = ramp (byp0, v (sBypass), i); l[i] = lerp (l[i], dl[i], b); r[i] = lerp (r[i], dr[i], b); }

        const float a = onePoleCoef (12.0f, sr), rel = onePoleCoef (140.0f, sr);
        auto follow = [&] (float& e, float x) { x = std::abs (x); e += (x > e ? a : rel) * (x - e); };
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]), lo = bandLo.lp (m), hi = bandHi.hp (m);
            follow (eLevel, m); follow (eLow, lo); follow (eHigh, hi); follow (eMid, m - lo - hi);
        }
    }
};
std::unique_ptr<Engine> engine;
} // namespace

EXPORT (init) void init (float sampleRate) { std::copy_n (kDefaults, (int) kNumParams, q); engine = std::make_unique<Engine> ((double) sampleRate); }
EXPORT (params) float* params() { return q; }
EXPORT (input) float* input (int c) { return bufIn[c]; }
EXPORT (output) float* output (int c) { return bufOut[c]; }
EXPORT (telemetry) float* telemetry() { return tel; }
EXPORT (clear_peaks) void clearPeaks() { tel[tIn] = tel[tOut] = 0; }
EXPORT (clear_histogram) void clearHistogram() { engine->tune.histogram.fill (0); }
EXPORT (process) void process (int n) { engine->block (std::min (n, kMaxBlock)); }
