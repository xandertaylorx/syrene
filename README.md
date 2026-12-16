# Syrene

**A complete vocal chain in one plugin.** Tuning, voice shaping, harmonies, dynamics, warmth, echo and reverb, behind one dial and a handful of knobs.

**[Try it in your browser](https://xandertaylorx.github.io/syrene/)** or [download it](https://github.com/xandertaylorx/syrene/releases/latest).

![Syrene showing the Tune, Voice and Reverb modules](docs/syrene.png)

[![Build](https://github.com/xandertaylorx/syrene/actions/workflows/build.yml/badge.svg)](https://github.com/xandertaylorx/syrene/actions/workflows/build.yml)

## Formats

| | Windows | macOS | Linux |
|---|---|---|---|
| **VST3**: FL Studio, Ableton Live, Cubase, REAPER, Studio One, Bitwig and others | ✓ | ✓ (Apple silicon and Intel) | ✓ |
| **Audio Unit**: Logic Pro, GarageBand | | ✓ | |
| **Standalone app** | ✓ | ✓ | ✓ |

VST3 is the one format that works on every system. Logic and GarageBand only load Audio Units, so the Mac build includes one. Pro Tools needs AAX, which requires Avid's signing programme and is not included.

## What's inside

| Module | Big dial | Knobs | Types |
|---|---|---|---|
| **Tune** | Amount | Retune, Humanize, Flex, Vibrato, Formant, Pitch | 12 keys, 11 scales, Find Key |
| **Voice** | Mix | Pitch, Formant, Drive, Tone | Transpose, Robot, Snap; formant link; robot note |
| **Layers** | Harmony level | Double, Detune, Spread, Formant | Third, Fifth, Third + Fifth, Low Octave, Octaves, Choir |
| **Dynamics** | Compress | Rider, Speed, De-Ess, Gate, Low Cut, Blend | Smooth, Punch, Crush, Opto, Glue |
| **Warmth** | Drive | Body, Clarity, Presence, Air | Tape, Tube, Console, Grit |
| **Echo** | Mix | Time (free or synced), Feedback, Tone, Duck | Digital, Tape, Ping Pong, Dub, Diffuse |
| **Reverb** | Mix | Decay, Size, Pre-Delay, Tone, Mod, Duck | Plate, Vocal Plate, Dark Plate, Hall, Bright Hall, Concert Hall, Room, Chamber, Ambience, Gated, Chorus Space, Shimmer, Cloud, Sanctuary; Era: Now, 1980s, 1970s |

- **Tuning that keeps the voice.** Pitch and formants move independently, so a corrected vocal still sounds like the singer. Retune at 0 ms is the hard, robotic effect.
- **Correction you can't hear.** Flex leaves slides, runs and fall-offs alone and only takes hold as the voice settles near a note. Vibrato keeps the singer's own vibrato riding on the corrected note instead of flattening it. Humanize relaxes the pull on long held notes. Brief vibrato peaks never flip the note.
- **Voice.** Shift pitch and formant separately or linked, for chipmunk, giant, deeper or lighter voices. Robot sings everything on one note; Snap is instant hard tuning that works even with Tune switched off. Drive, Tone and Mix shape it, so it also makes octave and fifth doubles.
- **A vocal rider.** Rider learns the singer's average level and turns quiet words up and loud ones down before the compressor, the way an engineer rides a fader. Speed makes any compressor type slower and smoother or faster and more aggressive.
- **Vintage reverb.** Fourteen reverb types, plus an Era switch that darkens, coarsens and chorus-modulates the sound the way early digital units did. Size and Mod change the space and its movement.
- **Find Key.** Sing for a few seconds and click it to set the key and scale.
- **Harmonies in key.** Parts follow the scale, so a third is major or minor wherever the song needs it.
- **Ducking on echo and reverb.** Effects stay out of the way of the words and bloom in the gaps.
- **An orb that shows the sound.** Lows swell it, mids ripple it and highs make it glitter. Warmth turns it amber, echo sends out rings, and harmonies add folds.
- **135 presets.** 52 full-chain presets at the top, and a Presets button on every module that loads 8 to 20 presets for that module alone, without touching the rest of the chain. Changing preset never touches your key, scale or gain. Save your own from the preset menu.

## Using it

- Click a name to open that module. Click its lamp to switch it on or off.
- Drag up or down on any dial. Hold Shift for fine control, double-click to reset, or double-click a label to type a value.
- The bars on either side are the input and output meters. Drag the bead to set the gain.
- **Wet Only** outputs just the echo and reverb, for use on a send.
- The button at the bottom switches latency mode: **Live** for recording, **Studio** for mixing.

## Performance

Measured by the test suite on an Apple silicon Mac at 48 kHz with a 64-sample buffer:

| | |
|---|---|
| Latency, Live | 3.1 ms |
| Latency, Studio | 12.1 ms |
| CPU, typical preset | about 3.5% of one core (4% with the Voice module on) |
| Tuning error on steady test tones, F2 to G5 | under 0.2 cents |

Latency is reported to the host, so tracks stay aligned. Real singing moves, so expect the tuner to settle within a few cents rather than a fraction of one.

## Install

Download the latest release for [macOS](https://github.com/xandertaylorx/syrene/releases/latest/download/Syrene-macOS.zip), [Windows](https://github.com/xandertaylorx/syrene/releases/latest/download/Syrene-Windows.zip) or [Linux](https://github.com/xandertaylorx/syrene/releases/latest/download/Syrene-Linux.zip), or see [all releases](https://github.com/xandertaylorx/syrene/releases). Unzip it, copy the plugin here, then rescan in your DAW:

| | |
|---|---|
| Windows | `C:\Program Files\Common Files\VST3` |
| macOS, VST3 | `~/Library/Audio/Plug-Ins/VST3` |
| macOS, Audio Unit | `~/Library/Audio/Plug-Ins/Components` |
| Linux | `~/.vst3` |

The builds are not signed with a paid developer certificate, so macOS blocks downloaded copies until you clear the flag:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Syrene.vst3 ~/Library/Audio/Plug-Ins/Components/Syrene.component
```

## Build it yourself

You need CMake 3.22 or newer and a C++20 compiler. [JUCE](https://juce.com) is downloaded automatically.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DSYRENE_INSTALL=ON
cmake --build build --config Release
```

`SYRENE_INSTALL` copies the result into your plugin folders. On Linux, install the libraries listed in [build.yml](.github/workflows/build.yml) first.

The test tool checks tuning accuracy, latency, stability, level matching and CPU. It can also process a file without a DAW:

```bash
./build/SyreneTests_artefacts/Release/SyreneTests
./build/SyreneTests_artefacts/Release/SyreneTests --render vocal.wav out.wav "Radio Ready"
```

## How the code is laid out

| | |
|---|---|
| [`Source/dsp/TuneEngine.h`](Source/dsp/TuneEngine.h) | Pitch correction, formants and harmonies (pitch-synchronous overlap-add) |
| [`Source/dsp/PitchDetector.h`](Source/dsp/PitchDetector.h) | Pitch tracking |
| [`Source/dsp/Dynamics.h`](Source/dsp/Dynamics.h) | Gate, compressor, de-esser, output limiter |
| [`Source/dsp/Color.h`](Source/dsp/Color.h) | Saturation (4x oversampled), EQ, doubler |
| [`Source/dsp/Space.h`](Source/dsp/Space.h) | Echo and reverb |
| [`Source/ui/Orb.h`](Source/ui/Orb.h) | The visualizer |
| [`Source/Params.h`](Source/Params.h) | Every parameter and factory preset |

## The website

[`site/`](site) is the page at [xandertaylorx.github.io/syrene](https://xandertaylorx.github.io/syrene/). Its demo runs the headers in `Source/dsp`, compiled to WebAssembly by [`web/build.sh`](web/build.sh). Run that script after changing the DSP, the parameters or the presets. [`web/check.mjs`](web/check.mjs) renders every preset through both the plugin and the browser engine and compares them.

## Licence

[AGPL-3.0](LICENSE), as required by JUCE's open-source licence. The Geist typeface is under the [SIL Open Font License](Assets/Geist-OFL.txt). VST is a registered trademark of Steinberg Media Technologies GmbH. The demo voices in `site/audio` are from [VocalSet](https://zenodo.org/records/1442513) (Wilkins, Seetharaman, Wahl and Pardo, CC BY 4.0), with levels adjusted. Mona Sans is under the [SIL Open Font License](site/fonts/mona-sans-OFL.txt).
