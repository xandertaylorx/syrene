#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Scales.h"

namespace syr
{
enum Module { mTune, mLayers, mDynamics, mWarmth, mEcho, mReverb, kNumModules };

inline const juce::StringArray kKeyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline const juce::StringArray kHarmonyNames { "Third Up", "Fifth Up", "Third + Fifth", "Low Octave", "Octaves", "Choir" };
inline const juce::StringArray kCompNames { "Smooth", "Punch", "Crush" };
inline const juce::StringArray kWarmthNames { "Tape", "Tube", "Console", "Grit" };
inline const juce::StringArray kEchoNames { "Digital", "Tape", "Ping Pong", "Dub", "Diffuse" };
inline const juce::StringArray kReverbNames { "Plate", "Hall", "Room", "Chamber", "Shimmer", "Cloud" };
inline const juce::StringArray kDivNames { "1/16", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1/2 D", "1/1" };
inline constexpr float kDivBeats[] { 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f };
inline const juce::StringArray kLatencyNames { "Live", "Studio" };

inline juce::StringArray scaleNames()
{
    juce::StringArray s;
    for (auto& x : kScales) s.add (x.name);
    return s;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout out;

    enum Unit { pct, dB, dBs, ms, sec, hz, semi, cents };
    auto text = [] (Unit u)
    {
        return [u] (float v, int) -> String
        {
            auto sgn = [] (float x, int dp) { return (x > 0.0001f ? "+" : "") + String (std::abs (x) < 0.05f ? 0.0f : x, dp); };
            switch (u)
            {
                case pct:   return String (roundToInt (v * 100)) + "%";
                case dB:
                case dBs:   return sgn (v, 1) + " dB";
                case ms:    return String (roundToInt (v)) + " ms";
                case sec:   return String (v, v < 10 ? 2 : 1) + " s";
                case hz:    return v < 20.5f ? String ("Off") : String (roundToInt (v)) + " Hz";
                case semi:  return sgn (v, 1) + " st";
                case cents: return String (roundToInt (v)) + " ct";
            }
            return String (v);
        };
    };
    auto parse = [] (Unit u)
    {
        return [u] (const String& s) -> float
        {
            const float v = s.retainCharacters ("0123456789.-").getFloatValue();
            if (u == pct) return v * 0.01f;
            if (u == hz && s.containsIgnoreCase ("k")) return v * 1000.0f;
            return v;
        };
    };
    auto f = [&] (const char* id, const char* name, float lo, float hi, float def, Unit u, float centre = 0)
    {
        NormalisableRange<float> r (lo, hi);
        if (centre > 0) r.setSkewForCentre (centre);
        out.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                 AudioParameterFloatAttributes().withStringFromValueFunction (text (u)).withValueFromStringFunction (parse (u))));
    };
    auto c = [&] (const char* id, const char* name, const StringArray& items, int def) { out.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto b = [&] (const char* id, const char* name, bool def) { out.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    b ("bypass", "Bypass", false);
    b ("wet_only", "Wet Only", false);
    c ("latency", "Latency Mode", kLatencyNames, 0);
    f ("in_gain", "Input", -24, 24, 0, dB);
    f ("out_gain", "Output", -24, 24, 0, dB);

    b ("tune_on", "Tune On", true);
    f ("tune_amount", "Tune Amount", 0, 1, 0.8f, pct);
    c ("tune_key", "Key", kKeyNames, 0);
    c ("tune_scale", "Scale", scaleNames(), 0);
    f ("tune_speed", "Retune Speed", 0, 400, 25, ms, 60);
    f ("tune_human", "Humanize", 0, 1, 0.3f, pct);
    f ("tune_formant", "Formant", -12, 12, 0, semi);
    f ("tune_pitch", "Pitch", -12, 12, 0, semi);

    b ("lay_on", "Layers On", false);
    f ("lay_level", "Harmony Level", 0, 1, 0.4f, pct);
    c ("lay_mode", "Harmony", kHarmonyNames, 0);
    f ("lay_double", "Double", 0, 1, 0.3f, pct);
    f ("lay_detune", "Detune", 0, 40, 12, cents);
    f ("lay_spread", "Spread", 0, 1, 1, pct);
    f ("lay_formant", "Harmony Formant", -12, 12, 0, semi);

    b ("dyn_on", "Dynamics On", true);
    f ("dyn_comp", "Compress", 0, 1, 0.35f, pct);
    c ("dyn_mode", "Compressor", kCompNames, 0);
    f ("dyn_gate", "Gate", 0, 1, 0, pct);
    f ("dyn_deess", "De-Ess", 0, 1, 0.35f, pct);
    f ("dyn_lowcut", "Low Cut", 20, 400, 80, hz, 110);
    f ("dyn_blend", "Blend", 0, 1, 1, pct);

    b ("warm_on", "Warmth On", true);
    f ("warm_drive", "Warmth", 0, 1, 0.22f, pct);
    c ("warm_mode", "Saturation", kWarmthNames, 0);
    f ("warm_body", "Body", -12, 12, 0, dBs);
    f ("warm_clarity", "Clarity", 0, 1, 0.2f, pct);
    f ("warm_presence", "Presence", -12, 12, 1, dBs);
    f ("warm_air", "Air", -12, 12, 2, dBs);

    b ("echo_on", "Echo On", false);
    f ("echo_mix", "Echo Mix", 0, 1, 0.2f, pct);
    c ("echo_mode", "Echo Type", kEchoNames, 0);
    b ("echo_sync", "Echo Sync", true);
    f ("echo_time", "Echo Time", 20, 2000, 350, ms, 350);
    c ("echo_div", "Echo Division", kDivNames, 5);
    f ("echo_fb", "Feedback", 0, 1, 0.35f, pct);
    f ("echo_tone", "Echo Tone", 0, 1, 0.6f, pct);
    f ("echo_duck", "Echo Duck", 0, 1, 0.4f, pct);

    b ("rev_on", "Reverb On", true);
    f ("rev_mix", "Reverb Mix", 0, 1, 0.16f, pct);
    c ("rev_mode", "Reverb Type", kReverbNames, 0);
    f ("rev_decay", "Decay", 0.2f, 15, 1.8f, sec, 2.5f);
    f ("rev_pre", "Pre-Delay", 0, 200, 22, ms, 50);
    f ("rev_tone", "Reverb Tone", 0, 1, 0.6f, pct);
    f ("rev_duck", "Reverb Duck", 0, 1, 0.2f, pct);
    return out;
}

/** Factory presets list only what differs from the defaults. Key, scale, latency and gains are left to the song. */
struct Preset { const char* group; const char* name; const char* values; };
inline constexpr Preset kPresets[] {
    { "Start", "Signature", "" },
    { "Start", "Blank", "tune_amount=0 dyn_comp=0 dyn_deess=0 dyn_lowcut=20 warm_drive=0 warm_clarity=0 warm_presence=0 warm_air=0 rev_mix=0 lay_level=0 lay_double=0 echo_mix=0" },

    { "Lead", "Radio Ready", "tune_amount=1 tune_speed=14 tune_human=0.35 dyn_comp=0.55 dyn_mode=1 dyn_deess=0.5 dyn_lowcut=95 warm_drive=0.3 warm_mode=2 warm_clarity=0.4 warm_presence=2 warm_air=4 lay_on=1 lay_level=0 lay_double=0.22 lay_detune=9 rev_mix=0.13 rev_decay=1.4 rev_pre=35 rev_duck=0.45 echo_on=1 echo_mix=0.1 echo_div=5 echo_fb=0.25 echo_duck=0.7" },
    { "Lead", "Natural Polish", "tune_amount=0.6 tune_speed=70 tune_human=0.7 dyn_comp=0.3 dyn_deess=0.3 warm_drive=0.15 warm_mode=1 warm_air=2.5 rev_mode=3 rev_mix=0.14 rev_decay=1.2" },
    { "Lead", "Silk Ballad", "tune_amount=0.7 tune_speed=60 tune_human=0.6 dyn_comp=0.42 warm_drive=0.25 warm_mode=1 warm_body=1.5 warm_air=3.5 rev_mode=1 rev_mix=0.26 rev_decay=3.2 rev_pre=48 rev_duck=0.35 echo_on=1 echo_mode=4 echo_mix=0.1 echo_fb=0.3" },
    { "Lead", "Rap Upfront", "tune_amount=0.4 tune_speed=40 dyn_comp=0.65 dyn_mode=1 dyn_gate=0.25 dyn_deess=0.5 dyn_lowcut=105 warm_drive=0.4 warm_mode=2 warm_clarity=0.5 warm_presence=3 warm_air=2 rev_mode=2 rev_mix=0.08 rev_decay=0.7 lay_on=1 lay_level=0 lay_double=0.18" },
    { "Lead", "Podcast Voice", "tune_on=0 dyn_comp=0.6 dyn_gate=0.4 dyn_deess=0.45 dyn_lowcut=85 warm_drive=0.22 warm_mode=1 warm_body=2 warm_clarity=0.45 warm_presence=2 warm_air=1 rev_on=0" },

    { "Tuned", "Hard Tune", "tune_amount=1 tune_speed=0 tune_human=0 dyn_comp=0.6 dyn_mode=1 dyn_deess=0.5 warm_drive=0.35 warm_mode=2 warm_clarity=0.4 warm_presence=2 warm_air=5 lay_on=1 lay_level=0 lay_double=0.3 echo_on=1 echo_mode=2 echo_mix=0.16 echo_div=5 echo_duck=0.6 rev_mix=0.2 rev_decay=2.2 rev_duck=0.4" },
    { "Tuned", "Trap Melody", "tune_amount=1 tune_speed=3 tune_human=0.05 dyn_comp=0.62 dyn_mode=1 dyn_deess=0.55 dyn_lowcut=120 warm_drive=0.3 warm_clarity=0.5 warm_air=6 echo_on=1 echo_mix=0.2 echo_div=3 echo_fb=0.4 echo_tone=0.45 echo_duck=0.65 rev_mode=1 rev_mix=0.22 rev_decay=2.8 rev_duck=0.5" },
    { "Tuned", "Low Phantom", "tune_amount=1 tune_speed=0 tune_human=0 tune_pitch=-5 tune_formant=-4 dyn_comp=0.6 dyn_mode=1 warm_drive=0.5 warm_body=3 rev_mode=1 rev_mix=0.25 rev_decay=4" },
    { "Tuned", "Helium", "tune_amount=1 tune_speed=0 tune_human=0 tune_pitch=5 tune_formant=5 dyn_comp=0.5 warm_air=3 lay_on=1 lay_level=0 lay_double=0.4 rev_mix=0.18" },

    { "Stacks", "Third Harmony", "tune_amount=1 tune_speed=12 lay_on=1 lay_level=0.45 lay_mode=0 lay_double=0.25 rev_mix=0.2 rev_decay=2" },
    { "Stacks", "Prismatic", "tune_amount=1 tune_speed=0 tune_human=0 lay_on=1 lay_level=0.85 lay_mode=5 lay_double=0.4 lay_detune=16 dyn_comp=0.6 warm_drive=0.35 rev_mode=1 rev_mix=0.25 rev_decay=3.5" },
    { "Stacks", "Octave Shadow", "tune_amount=1 tune_speed=8 lay_on=1 lay_level=0.5 lay_mode=3 lay_formant=-2 lay_double=0.2 warm_drive=0.4 rev_mix=0.16" },
    { "Stacks", "Wide Double", "lay_on=1 lay_level=0 lay_double=0.75 lay_detune=18 rev_mix=0.12" },

    { "Space", "Shimmer Choir", "tune_amount=1 tune_speed=20 lay_on=1 lay_level=0.4 lay_mode=2 lay_double=0.3 rev_mode=4 rev_mix=0.42 rev_decay=6 rev_pre=40 rev_tone=0.75 rev_duck=0.3 echo_on=1 echo_mode=4 echo_mix=0.15" },
    { "Space", "Drift Cloud", "dyn_comp=0.5 warm_drive=0.3 rev_mode=5 rev_mix=0.5 rev_decay=9 rev_tone=0.5 rev_duck=0.35 echo_on=1 echo_mode=1 echo_mix=0.25 echo_div=6 echo_fb=0.5" },
    { "Space", "Dub Throw", "echo_on=1 echo_mode=3 echo_mix=0.42 echo_div=3 echo_fb=0.68 echo_tone=0.5 echo_duck=0.6 warm_drive=0.35 rev_mode=3 rev_mix=0.16" },
    { "Space", "Slapback", "echo_on=1 echo_mode=1 echo_sync=0 echo_time=112 echo_mix=0.28 echo_fb=0.12 echo_duck=0 warm_drive=0.4 warm_mode=1 rev_mode=2 rev_mix=0.1 rev_decay=0.9" },

    { "Character", "Telephone", "dyn_lowcut=400 dyn_comp=0.8 dyn_mode=2 warm_drive=0.7 warm_mode=3 warm_body=-12 warm_clarity=0 warm_presence=9 warm_air=-12 rev_on=0" },
    { "Character", "Torn Tape", "tune_amount=0.5 dyn_comp=0.7 dyn_mode=2 warm_drive=0.85 warm_mode=0 warm_body=2 warm_air=-3 echo_on=1 echo_mode=1 echo_mix=0.2 echo_fb=0.45 echo_tone=0.35 rev_mode=3 rev_mix=0.18 rev_tone=0.35" },
    { "Character", "Crushed Parallel", "dyn_comp=0.9 dyn_mode=2 dyn_blend=0.5 warm_drive=0.5 warm_mode=3 warm_clarity=0.4 warm_air=3" },
};
} // namespace syr
