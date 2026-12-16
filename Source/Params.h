#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Scales.h"

namespace syr
{
enum Module { mTune, mVoice, mLayers, mDynamics, mWarmth, mEcho, mReverb, kNumModules };

/** Parameter-ID prefix of each module, in Module order. */
inline constexpr const char* kModulePrefix[kNumModules] { "tune_", "voice_", "lay_", "dyn_", "warm_", "echo_", "rev_" };

inline const juce::StringArray kKeyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline const juce::StringArray kHarmonyNames { "Third Up", "Fifth Up", "Third + Fifth", "Low Octave", "Octaves", "Choir" };
inline const juce::StringArray kCompNames { "Smooth", "Punch", "Crush", "Opto", "Glue" };
inline const juce::StringArray kVoiceNames { "Transpose", "Robot", "Snap" };
inline const juce::StringArray kEraNames { "Now", "1980s", "1970s" };
inline const juce::StringArray kWarmthNames { "Tape", "Tube", "Console", "Grit" };
inline const juce::StringArray kEchoNames { "Digital", "Tape", "Ping Pong", "Dub", "Diffuse" };
inline const juce::StringArray kReverbNames { "Plate", "Hall", "Room", "Chamber", "Shimmer", "Cloud", "Vocal Plate", "Dark Plate", "Bright Hall", "Concert Hall", "Ambience", "Gated", "Chorus Space", "Sanctuary" };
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
    f ("tune_flex", "Flex", 0, 1, 0, pct);
    f ("tune_vibrato", "Vibrato", 0, 1.5f, 0, pct);
    f ("tune_formant", "Formant", -12, 12, 0, semi);
    f ("tune_pitch", "Pitch", -12, 12, 0, semi);

    b ("voice_on", "Voice On", false);
    f ("voice_mix", "Voice Mix", 0, 1, 1, pct);
    c ("voice_mode", "Voice Mode", kVoiceNames, 0);
    f ("voice_pitch", "Voice Pitch", -12, 12, 0, semi);
    f ("voice_formant", "Voice Formant", -12, 12, 0, semi);
    b ("voice_link", "Formant Link", false);
    c ("voice_note", "Robot Note", kKeyNames, 0);
    f ("voice_drive", "Voice Drive", 0, 1, 0, pct);
    f ("voice_tone", "Voice Tone", -1, 1, 0, pct);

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
    f ("dyn_speed", "Speed", 0, 1, 0.5f, pct);
    f ("dyn_rider", "Rider", 0, 1, 0, pct);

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
    f ("rev_size", "Size", 0, 1, 0.5f, pct);
    f ("rev_mod", "Modulation", 0, 1, 0.5f, pct);
    c ("rev_era", "Era", kEraNames, 0);
    return out;
}

/** Factory presets list only what differs from the defaults. Key, scale, latency and gains are left to the song. */
struct Preset { const char* group; const char* name; const char* values; };
inline constexpr Preset kPresets[] {
    { "Start", "Signature", "" },
    { "Start", "Blank", "tune_amount=0 dyn_comp=0 dyn_deess=0 dyn_lowcut=20 warm_drive=0 warm_clarity=0 warm_presence=0 warm_air=0 rev_mix=0 lay_level=0 lay_double=0 echo_mix=0" },

    { "Lead", "Radio Ready", "tune_amount=1 tune_speed=14 tune_human=0.35 tune_vibrato=0.4 dyn_comp=0.55 dyn_mode=1 dyn_deess=0.5 dyn_lowcut=95 dyn_rider=0.4 warm_drive=0.3 warm_mode=2 warm_clarity=0.4 warm_presence=2 warm_air=4 lay_on=1 lay_level=0 lay_double=0.22 lay_detune=9 rev_mode=6 rev_mix=0.13 rev_decay=1.4 rev_pre=35 rev_duck=0.45 echo_on=1 echo_mix=0.1 echo_div=5 echo_fb=0.25 echo_duck=0.7" },
    { "Lead", "Pop Gloss", "tune_amount=1 tune_speed=22 tune_human=0.45 tune_flex=0.25 tune_vibrato=0.6 dyn_comp=0.45 dyn_mode=3 dyn_deess=0.45 dyn_lowcut=100 dyn_rider=0.45 warm_drive=0.2 warm_mode=1 warm_clarity=0.35 warm_presence=1.5 warm_air=4.5 lay_on=1 lay_level=0 lay_double=0.16 lay_detune=8 rev_mode=6 rev_mix=0.16 rev_decay=1.6 rev_pre=30 rev_duck=0.4 echo_on=1 echo_mode=4 echo_mix=0.08 echo_div=6 echo_duck=0.7" },
    { "Lead", "Invisible Fix", "tune_amount=1 tune_speed=28 tune_human=0.35 tune_flex=0.2 tune_vibrato=0.9 dyn_comp=0.4 dyn_mode=3 dyn_rider=0.5 dyn_deess=0.4 warm_drive=0.15 warm_mode=1 warm_air=3 rev_mode=6 rev_mix=0.14 rev_decay=1.4 rev_pre=28 rev_duck=0.35" },
    { "Lead", "Pitch Rescue", "tune_amount=1 tune_speed=16 tune_human=0.2 tune_vibrato=0.75 dyn_comp=0.45 dyn_mode=3 dyn_rider=0.55 dyn_deess=0.45 warm_drive=0.2 warm_mode=1 warm_presence=1.5 warm_air=3 rev_mode=6 rev_mix=0.16 rev_decay=1.7 rev_pre=30 rev_duck=0.4" },
    { "Lead", "Natural Polish", "tune_amount=0.85 tune_speed=45 tune_human=0.6 tune_flex=0.35 tune_vibrato=1 dyn_comp=0.3 dyn_mode=3 dyn_rider=0.35 dyn_deess=0.3 warm_drive=0.15 warm_mode=1 warm_air=2.5 rev_mode=3 rev_mix=0.14 rev_decay=1.2" },
    { "Lead", "R&B Silk", "tune_amount=1 tune_speed=12 tune_human=0.25 tune_flex=0.55 tune_vibrato=0.6 dyn_comp=0.45 dyn_mode=3 dyn_deess=0.5 dyn_rider=0.4 warm_drive=0.25 warm_mode=1 warm_body=1 warm_clarity=0.3 warm_air=5 lay_on=1 lay_level=0 lay_double=0.2 rev_mode=8 rev_mix=0.2 rev_decay=2.2 rev_pre=40 rev_duck=0.45 echo_on=1 echo_mode=4 echo_mix=0.1 echo_div=6 echo_duck=0.7" },
    { "Lead", "Silk Ballad", "tune_amount=0.8 tune_speed=50 tune_human=0.6 tune_flex=0.3 tune_vibrato=1 dyn_comp=0.42 dyn_mode=3 dyn_rider=0.45 warm_drive=0.25 warm_mode=1 warm_body=1.5 warm_air=3.5 rev_mode=9 rev_mix=0.24 rev_decay=3.2 rev_pre=48 rev_duck=0.35 echo_on=1 echo_mode=4 echo_mix=0.1 echo_fb=0.3" },
    { "Lead", "Rap Upfront", "tune_amount=0.4 tune_speed=40 dyn_comp=0.65 dyn_mode=1 dyn_gate=0.25 dyn_deess=0.5 dyn_lowcut=105 dyn_rider=0.5 dyn_speed=0.65 warm_drive=0.4 warm_mode=2 warm_clarity=0.5 warm_presence=3 warm_air=2 rev_mode=10 rev_mix=0.12 rev_decay=0.7 lay_on=1 lay_level=0 lay_double=0.18" },
    { "Lead", "Drill Lead", "tune_amount=1 tune_speed=6 tune_human=0.05 dyn_comp=0.7 dyn_mode=1 dyn_speed=0.7 dyn_deess=0.55 dyn_lowcut=120 dyn_gate=0.2 warm_drive=0.45 warm_mode=2 warm_clarity=0.5 warm_presence=3 warm_air=4 lay_on=1 lay_level=0 lay_double=0.2 echo_on=1 echo_mode=2 echo_mix=0.12 echo_div=2 echo_fb=0.3 echo_duck=0.75 rev_mode=6 rev_mix=0.1 rev_decay=1.1" },
    { "Lead", "Rock Grit", "tune_amount=0.5 tune_speed=40 tune_vibrato=1 dyn_comp=0.6 dyn_mode=1 dyn_deess=0.35 dyn_lowcut=110 warm_drive=0.55 warm_mode=3 warm_body=1 warm_clarity=0.3 warm_presence=3 warm_air=1 echo_on=1 echo_mode=1 echo_sync=0 echo_time=120 echo_mix=0.15 echo_fb=0.15 echo_duck=0.2 rev_mode=3 rev_mix=0.12 rev_decay=1" },
    { "Lead", "Intimate", "tune_amount=0.7 tune_speed=55 tune_human=0.6 tune_flex=0.4 tune_vibrato=1 dyn_comp=0.5 dyn_mode=3 dyn_rider=0.6 dyn_deess=0.45 warm_drive=0.2 warm_mode=1 warm_body=2 warm_air=3 rev_mode=10 rev_mix=0.12 rev_decay=0.6" },
    { "Lead", "Podcast Voice", "tune_on=0 dyn_comp=0.6 dyn_mode=3 dyn_rider=0.6 dyn_gate=0.4 dyn_deess=0.45 dyn_lowcut=85 warm_drive=0.22 warm_mode=1 warm_body=2 warm_clarity=0.45 warm_presence=2 warm_air=1 rev_on=0" },

    { "Tuned", "Hard Tune", "tune_amount=1 tune_speed=0 tune_human=0 dyn_comp=0.6 dyn_mode=1 dyn_deess=0.5 warm_drive=0.35 warm_mode=2 warm_clarity=0.4 warm_presence=2 warm_air=5 lay_on=1 lay_level=0 lay_double=0.3 echo_on=1 echo_mode=2 echo_mix=0.16 echo_div=5 echo_duck=0.6 rev_mix=0.2 rev_decay=2.2 rev_duck=0.4" },
    { "Tuned", "Robot Rap", "tune_amount=1 tune_speed=0 tune_human=0 dyn_comp=0.62 dyn_mode=1 dyn_speed=0.7 dyn_deess=0.55 dyn_lowcut=110 warm_drive=0.38 warm_mode=2 warm_clarity=0.45 warm_presence=2.5 warm_air=4 echo_on=1 echo_mode=2 echo_mix=0.14 echo_div=2 echo_fb=0.3 echo_duck=0.7 rev_mode=6 rev_mix=0.14 rev_decay=1.5 rev_duck=0.45" },
    { "Tuned", "Trap Melody", "tune_amount=1 tune_speed=3 tune_human=0.05 dyn_comp=0.62 dyn_mode=1 dyn_deess=0.55 dyn_lowcut=120 warm_drive=0.3 warm_clarity=0.5 warm_air=6 echo_on=1 echo_mix=0.2 echo_div=3 echo_fb=0.4 echo_tone=0.45 echo_duck=0.65 rev_mode=1 rev_mix=0.22 rev_decay=2.8 rev_duck=0.5" },
    { "Tuned", "Melodic Runs", "tune_amount=1 tune_speed=4 tune_human=0.1 tune_flex=0.5 dyn_comp=0.55 dyn_mode=1 dyn_deess=0.5 dyn_lowcut=110 warm_drive=0.3 warm_air=5 lay_on=1 lay_level=0 lay_double=0.2 echo_on=1 echo_mode=4 echo_mix=0.14 echo_div=3 echo_duck=0.7 rev_mode=8 rev_mix=0.2 rev_decay=2.4 rev_duck=0.5" },
    { "Tuned", "Glide Tune", "tune_amount=1 tune_speed=80 tune_human=0 dyn_comp=0.5 warm_drive=0.3 warm_air=4 rev_mode=1 rev_mix=0.22 rev_decay=2.6 rev_duck=0.4 echo_on=1 echo_mode=4 echo_mix=0.12" },
    { "Tuned", "Low Phantom", "tune_amount=1 tune_speed=0 tune_human=0 tune_pitch=-5 tune_formant=-4 dyn_comp=0.6 dyn_mode=1 warm_drive=0.5 warm_body=3 rev_mode=7 rev_mix=0.25 rev_decay=4" },
    { "Tuned", "Helium", "tune_amount=1 tune_speed=0 tune_human=0 tune_pitch=5 tune_formant=5 dyn_comp=0.5 warm_air=3 lay_on=1 lay_level=0 lay_double=0.4 rev_mix=0.18" },

    { "Voice FX", "Chipmunk", "voice_on=1 voice_pitch=7 voice_link=1 dyn_comp=0.5 warm_air=3 rev_mode=6 rev_mix=0.14" },
    { "Voice FX", "Giant", "voice_on=1 voice_pitch=-7 voice_link=1 voice_drive=0.2 dyn_comp=0.55 warm_drive=0.35 warm_body=2 rev_mode=9 rev_mix=0.2 rev_decay=2.8" },
    { "Voice FX", "Demon", "tune_amount=1 tune_speed=0 tune_human=0 voice_on=1 voice_pitch=-12 voice_formant=-4 voice_drive=0.55 voice_tone=-0.35 dyn_comp=0.6 dyn_mode=2 warm_drive=0.4 warm_mode=3 rev_mode=7 rev_mix=0.26 rev_decay=3.5" },
    { "Voice FX", "Octave Down Blend", "voice_on=1 voice_mix=0.45 voice_pitch=-12 voice_tone=-0.2 dyn_comp=0.5 warm_drive=0.3 warm_body=1.5 rev_mix=0.16" },
    { "Voice FX", "Octave Up Blend", "voice_on=1 voice_mix=0.3 voice_pitch=12 voice_tone=0.3 dyn_comp=0.45 warm_air=4 rev_mode=4 rev_mix=0.2 rev_decay=3" },
    { "Voice FX", "Robot Monotone", "voice_on=1 voice_mode=1 voice_drive=0.25 dyn_comp=0.6 dyn_mode=1 warm_drive=0.35 warm_mode=2 echo_on=1 echo_mode=2 echo_mix=0.14 echo_div=2 rev_mode=2 rev_mix=0.12" },
    { "Voice FX", "Snap Machine", "tune_on=0 voice_on=1 voice_mode=2 voice_drive=0.2 dyn_comp=0.6 dyn_mode=1 warm_drive=0.3 warm_air=5 echo_on=1 echo_mode=2 echo_mix=0.14 echo_div=5 rev_mode=6 rev_mix=0.16" },
    { "Voice FX", "Deeper Throat", "voice_on=1 voice_formant=-3 dyn_comp=0.45 warm_body=1.5 rev_mix=0.14" },
    { "Voice FX", "Lighter Throat", "voice_on=1 voice_formant=3 dyn_comp=0.45 warm_air=3 rev_mix=0.14" },
    { "Voice FX", "Alien", "voice_on=1 voice_pitch=5 voice_formant=-6 voice_drive=0.35 voice_tone=0.3 echo_on=1 echo_mode=4 echo_mix=0.2 rev_mode=12 rev_mix=0.3 rev_decay=3" },
    { "Voice FX", "Baby Talk", "voice_on=1 voice_pitch=5 voice_formant=7 dyn_comp=0.45 rev_mode=10 rev_mix=0.12" },
    { "Voice FX", "Radio Robot", "voice_on=1 voice_mode=2 voice_drive=0.6 voice_tone=0.5 dyn_lowcut=300 dyn_comp=0.7 dyn_mode=2 warm_drive=0.5 warm_mode=3 warm_body=-8 warm_air=-6 rev_on=0" },

    { "Stacks", "Third Harmony", "tune_amount=1 tune_speed=12 lay_on=1 lay_level=0.45 lay_mode=0 lay_double=0.25 rev_mix=0.2 rev_decay=2" },
    { "Stacks", "Prismatic", "tune_amount=1 tune_speed=0 tune_human=0 lay_on=1 lay_level=0.85 lay_mode=5 lay_double=0.4 lay_detune=16 dyn_comp=0.6 warm_drive=0.35 rev_mode=1 rev_mix=0.25 rev_decay=3.5" },
    { "Stacks", "Octave Shadow", "tune_amount=1 tune_speed=8 lay_on=1 lay_level=0.5 lay_mode=3 lay_formant=-2 lay_double=0.2 warm_drive=0.4 rev_mix=0.16" },
    { "Stacks", "Wide Double", "lay_on=1 lay_level=0 lay_double=0.75 lay_detune=18 rev_mix=0.12" },
    { "Stacks", "Gospel Stack", "tune_amount=1 tune_speed=15 tune_vibrato=0.7 lay_on=1 lay_level=0.6 lay_mode=2 lay_double=0.3 lay_detune=12 dyn_comp=0.5 dyn_mode=3 rev_mode=9 rev_mix=0.26 rev_decay=2.8 rev_pre=40" },

    { "Space", "Big Vocal Plate", "rev_mode=6 rev_mix=0.24 rev_decay=2.4 rev_pre=35 rev_tone=0.7 rev_duck=0.35" },
    { "Space", "Concert Hall", "rev_mode=9 rev_mix=0.24 rev_decay=3 rev_pre=40 rev_size=0.6 rev_duck=0.3" },
    { "Space", "Eighties Plate", "rev_mode=0 rev_era=1 rev_mix=0.24 rev_decay=2.2 rev_pre=30 rev_mod=0.6 dyn_comp=0.5 warm_drive=0.3 warm_mode=2" },
    { "Space", "Seventies Hall", "rev_mode=1 rev_era=2 rev_mix=0.26 rev_decay=2.8 rev_pre=25 rev_mod=0.65 warm_drive=0.35 warm_mode=0" },
    { "Space", "Gated Drama", "rev_mode=11 rev_mix=0.3 rev_decay=1.4 rev_size=0.6 rev_duck=0 rev_era=1 dyn_comp=0.6 dyn_mode=1" },
    { "Space", "Chorus Space", "rev_mode=12 rev_mix=0.28 rev_decay=2.6 rev_mod=0.7 rev_pre=30 echo_on=1 echo_mode=4 echo_mix=0.12" },
    { "Space", "Sanctuary", "rev_mode=13 rev_mix=0.36 rev_decay=7 rev_pre=50 rev_size=0.75 rev_duck=0.4 rev_tone=0.5" },
    { "Space", "Shimmer Choir", "tune_amount=1 tune_speed=20 lay_on=1 lay_level=0.4 lay_mode=2 lay_double=0.3 rev_mode=4 rev_mix=0.42 rev_decay=6 rev_pre=40 rev_tone=0.75 rev_duck=0.3 echo_on=1 echo_mode=4 echo_mix=0.15" },
    { "Space", "Drift Cloud", "dyn_comp=0.5 warm_drive=0.3 rev_mode=5 rev_mix=0.5 rev_decay=9 rev_tone=0.5 rev_duck=0.35 echo_on=1 echo_mode=1 echo_mix=0.25 echo_div=6 echo_fb=0.5" },
    { "Space", "Dub Throw", "echo_on=1 echo_mode=3 echo_mix=0.42 echo_div=3 echo_fb=0.68 echo_tone=0.5 echo_duck=0.6 warm_drive=0.35 rev_mode=3 rev_mix=0.16" },
    { "Space", "Slapback", "echo_on=1 echo_mode=1 echo_sync=0 echo_time=112 echo_mix=0.28 echo_fb=0.12 echo_duck=0 warm_drive=0.4 warm_mode=1 rev_mode=2 rev_mix=0.1 rev_decay=0.9" },

    { "Character", "Telephone", "dyn_lowcut=400 dyn_comp=0.8 dyn_mode=2 warm_drive=0.7 warm_mode=3 warm_body=-12 warm_clarity=0 warm_presence=9 warm_air=-12 rev_on=0" },
    { "Character", "Torn Tape", "tune_amount=0.5 dyn_comp=0.7 dyn_mode=2 warm_drive=0.85 warm_mode=0 warm_body=2 warm_air=-3 echo_on=1 echo_mode=1 echo_mix=0.2 echo_fb=0.45 echo_tone=0.35 rev_mode=3 rev_era=2 rev_mix=0.18 rev_tone=0.35" },
    { "Character", "Crushed Parallel", "dyn_comp=0.9 dyn_mode=2 dyn_blend=0.5 warm_drive=0.5 warm_mode=3 warm_clarity=0.4 warm_air=3" },
};

/** Presets for one module. They reset only that module's controls (never the key or scale) and switch it on. */
struct ModulePreset { int module; const char* name; const char* values; };
inline constexpr ModulePreset kModulePresets[] {
    { mTune, "Gentle",          "tune_amount=0.6 tune_speed=70 tune_human=0.7 tune_flex=0.3 tune_vibrato=1" },
    { mTune, "Invisible Fix",   "tune_amount=1 tune_speed=28 tune_human=0.35 tune_flex=0.2 tune_vibrato=0.9" },
    { mTune, "Pitch Rescue",    "tune_amount=1 tune_speed=16 tune_human=0.2 tune_vibrato=0.75" },
    { mTune, "Pop Gloss",       "tune_amount=1 tune_speed=22 tune_human=0.45 tune_flex=0.25 tune_vibrato=0.6" },
    { mTune, "Ballad",          "tune_amount=0.85 tune_speed=45 tune_human=0.6 tune_flex=0.3 tune_vibrato=1" },
    { mTune, "R&B Runs",        "tune_amount=1 tune_speed=12 tune_human=0.25 tune_flex=0.55 tune_vibrato=0.6" },
    { mTune, "Live Stage",      "tune_amount=1 tune_speed=35 tune_human=0.4 tune_flex=0.3 tune_vibrato=0.8" },
    { mTune, "Melodic Trap",    "tune_amount=1 tune_speed=3 tune_human=0.05" },
    { mTune, "Melodic Runs",    "tune_amount=1 tune_speed=4 tune_human=0.1 tune_flex=0.5" },
    { mTune, "Hard Tune",       "tune_amount=1 tune_speed=0 tune_human=0" },
    { mTune, "Glide",           "tune_amount=1 tune_speed=80 tune_human=0" },
    { mTune, "Deep Voice",      "tune_amount=1 tune_speed=20 tune_pitch=-3 tune_formant=-2" },

    { mVoice, "Chipmunk",          "voice_pitch=7 voice_link=1" },
    { mVoice, "Giant",             "voice_pitch=-7 voice_link=1 voice_drive=0.2" },
    { mVoice, "Demon",             "voice_pitch=-12 voice_formant=-4 voice_drive=0.55 voice_tone=-0.35" },
    { mVoice, "Octave Down Blend", "voice_mix=0.45 voice_pitch=-12 voice_tone=-0.2" },
    { mVoice, "Octave Up Blend",   "voice_mix=0.3 voice_pitch=12 voice_tone=0.3" },
    { mVoice, "Fifth Up Blend",    "voice_mix=0.4 voice_pitch=7" },
    { mVoice, "Robot",             "voice_mode=1 voice_drive=0.25" },
    { mVoice, "Snap",              "voice_mode=2" },
    { mVoice, "Snap Grit",         "voice_mode=2 voice_drive=0.5 voice_tone=0.3" },
    { mVoice, "Deeper Throat",     "voice_formant=-3" },
    { mVoice, "Lighter Throat",    "voice_formant=3" },
    { mVoice, "Alien",             "voice_pitch=5 voice_formant=-6 voice_drive=0.35 voice_tone=0.3" },
    { mVoice, "Baby Talk",         "voice_pitch=5 voice_formant=7" },
    { mVoice, "Lo-Fi Mouth",       "voice_formant=2 voice_drive=0.7 voice_tone=0.6" },

    { mLayers, "Third Up",       "lay_level=0.45 lay_mode=0 lay_double=0.25" },
    { mLayers, "Fifth Up",       "lay_level=0.4 lay_mode=1 lay_double=0.2" },
    { mLayers, "Full Chord",     "lay_level=0.55 lay_mode=2 lay_double=0.3" },
    { mLayers, "Low Octave",     "lay_level=0.5 lay_mode=3 lay_formant=-2 lay_double=0.2" },
    { mLayers, "Octaves",        "lay_level=0.45 lay_mode=4 lay_double=0.25" },
    { mLayers, "Choir",          "lay_level=0.8 lay_mode=5 lay_double=0.4 lay_detune=16" },
    { mLayers, "Tight Double",   "lay_level=0 lay_double=0.3 lay_detune=6" },
    { mLayers, "Wide Double",    "lay_level=0 lay_double=0.75 lay_detune=18" },
    { mLayers, "Ghost Harmony",  "lay_level=0.25 lay_mode=2 lay_double=0.15 lay_formant=2" },

    { mDynamics, "Gentle Leveling", "dyn_comp=0.3 dyn_mode=3 dyn_rider=0.5 dyn_deess=0.3" },
    { mDynamics, "Pop Vocal",       "dyn_comp=0.5 dyn_mode=3 dyn_rider=0.45 dyn_deess=0.45 dyn_lowcut=100" },
    { mDynamics, "Rap Upfront",     "dyn_comp=0.65 dyn_mode=1 dyn_speed=0.65 dyn_rider=0.5 dyn_gate=0.25 dyn_deess=0.5 dyn_lowcut=105" },
    { mDynamics, "Fast Bite",       "dyn_comp=0.6 dyn_mode=1 dyn_speed=0.85 dyn_deess=0.45 dyn_lowcut=100" },
    { mDynamics, "Opto Smooth",     "dyn_comp=0.55 dyn_mode=3 dyn_speed=0.4 dyn_deess=0.35" },
    { mDynamics, "Glue",            "dyn_comp=0.45 dyn_mode=4 dyn_deess=0.35" },
    { mDynamics, "Parallel Smash",  "dyn_comp=0.9 dyn_mode=2 dyn_blend=0.45 dyn_deess=0.4" },
    { mDynamics, "Broadcast",       "dyn_comp=0.6 dyn_mode=3 dyn_rider=0.7 dyn_gate=0.35 dyn_deess=0.45 dyn_lowcut=85" },
    { mDynamics, "Rider Only",      "dyn_comp=0 dyn_rider=0.8 dyn_deess=0.3" },
    { mDynamics, "Whisper Lift",    "dyn_comp=0.75 dyn_mode=3 dyn_speed=0.35 dyn_rider=0.6 dyn_deess=0.6" },
    { mDynamics, "Noisy Room",      "dyn_comp=0.45 dyn_gate=0.55 dyn_deess=0.4 dyn_lowcut=120" },
    { mDynamics, "Harsh Esses",     "dyn_comp=0.4 dyn_deess=0.8" },

    { mWarmth, "Clean Air",     "warm_drive=0.08 warm_mode=2 warm_clarity=0.3 warm_presence=1 warm_air=4" },
    { mWarmth, "Tape Glow",     "warm_drive=0.35 warm_mode=0 warm_body=1.5 warm_air=2" },
    { mWarmth, "Tube Warmth",   "warm_drive=0.3 warm_mode=1 warm_body=1 warm_clarity=0.2 warm_air=3" },
    { mWarmth, "Console Edge",  "warm_drive=0.4 warm_mode=2 warm_clarity=0.45 warm_presence=2.5 warm_air=3" },
    { mWarmth, "Bright Pop",    "warm_drive=0.25 warm_mode=2 warm_clarity=0.5 warm_presence=2 warm_air=6" },
    { mWarmth, "Dark Velvet",   "warm_drive=0.3 warm_mode=1 warm_body=2.5 warm_presence=-1 warm_air=-1" },
    { mWarmth, "Grit",          "warm_drive=0.6 warm_mode=3 warm_presence=2" },
    { mWarmth, "Radio",         "warm_drive=0.7 warm_mode=3 warm_body=-12 warm_presence=9 warm_air=-12" },

    { mEcho, "Quarter",         "echo_mix=0.18 echo_div=5 echo_fb=0.3 echo_duck=0.6" },
    { mEcho, "Dotted Eighth",   "echo_mix=0.16 echo_div=3 echo_fb=0.35 echo_duck=0.65" },
    { mEcho, "Ping Pong",       "echo_mix=0.16 echo_mode=2 echo_div=2 echo_fb=0.35 echo_duck=0.7" },
    { mEcho, "Triplet Bounce",  "echo_mix=0.15 echo_mode=2 echo_div=4 echo_fb=0.3 echo_duck=0.7" },
    { mEcho, "Slapback",        "echo_mix=0.28 echo_mode=1 echo_sync=0 echo_time=112 echo_fb=0.12 echo_duck=0" },
    { mEcho, "Tape Echo",       "echo_mix=0.22 echo_mode=1 echo_div=5 echo_fb=0.45 echo_tone=0.4" },
    { mEcho, "Dub Throw",       "echo_mix=0.42 echo_mode=3 echo_div=3 echo_fb=0.68 echo_tone=0.5 echo_duck=0.6" },
    { mEcho, "Diffuse Wash",    "echo_mix=0.2 echo_mode=4 echo_div=6 echo_fb=0.45 echo_duck=0.5" },

    { mReverb, "Vocal Plate",     "rev_mode=6 rev_mix=0.18 rev_decay=1.8 rev_pre=30 rev_duck=0.35" },
    { mReverb, "Smooth Plate",    "rev_mode=6 rev_mix=0.2 rev_decay=2.4 rev_pre=40 rev_tone=0.45 rev_mod=0.7" },
    { mReverb, "Dark Plate",      "rev_mode=7 rev_mix=0.2 rev_decay=2.2 rev_pre=25" },
    { mReverb, "Bright Hall",     "rev_mode=8 rev_mix=0.2 rev_decay=2.4 rev_pre=40 rev_duck=0.35" },
    { mReverb, "Concert Hall",    "rev_mode=9 rev_mix=0.22 rev_decay=3 rev_pre=40 rev_size=0.6" },
    { mReverb, "Ballad Hall",     "rev_mode=9 rev_mix=0.26 rev_decay=3.8 rev_pre=55 rev_tone=0.55 rev_duck=0.3" },
    { mReverb, "Vocal Chamber",   "rev_mode=3 rev_mix=0.18 rev_decay=1.4 rev_pre=20" },
    { mReverb, "Small Room",      "rev_mode=2 rev_mix=0.14 rev_decay=0.8 rev_size=0.4" },
    { mReverb, "Ambience",        "rev_mode=10 rev_mix=0.16 rev_decay=0.6 rev_duck=0" },
    { mReverb, "Rap Ambience",    "rev_mode=10 rev_mix=0.12 rev_decay=0.5 rev_duck=0.3 rev_size=0.35" },
    { mReverb, "Trap Plate",      "rev_mode=6 rev_mix=0.16 rev_decay=1.4 rev_pre=20 rev_duck=0.55" },
    { mReverb, "Eighties Plate",  "rev_mode=0 rev_era=1 rev_mix=0.24 rev_decay=2.2 rev_pre=30 rev_mod=0.6" },
    { mReverb, "Eighties Hall",   "rev_mode=8 rev_era=1 rev_mix=0.24 rev_decay=2.8 rev_pre=35 rev_mod=0.6" },
    { mReverb, "Seventies Plate", "rev_mode=7 rev_era=2 rev_mix=0.24 rev_decay=2.2 rev_pre=20 rev_mod=0.65" },
    { mReverb, "Seventies Hall",  "rev_mode=1 rev_era=2 rev_mix=0.26 rev_decay=2.8 rev_pre=25 rev_mod=0.65" },
    { mReverb, "Gated Drama",     "rev_mode=11 rev_mix=0.3 rev_decay=1.4 rev_size=0.6 rev_duck=0 rev_era=1" },
    { mReverb, "Chorus Space",    "rev_mode=12 rev_mix=0.26 rev_decay=2.6 rev_mod=0.7 rev_pre=30" },
    { mReverb, "Sanctuary",       "rev_mode=13 rev_mix=0.34 rev_decay=7 rev_pre=50 rev_size=0.75 rev_duck=0.4 rev_tone=0.5" },
    { mReverb, "Endless Cloud",   "rev_mode=5 rev_mix=0.45 rev_decay=12 rev_tone=0.5 rev_duck=0.4 rev_size=0.8" },
    { mReverb, "Shimmer Heaven",  "rev_mode=4 rev_mix=0.36 rev_decay=6 rev_pre=40 rev_tone=0.75 rev_duck=0.3" },
};

} // namespace syr
