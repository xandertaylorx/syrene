#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace syr
{
// Bit n set = n semitones above the key is allowed.
struct Scale { const char* name; uint16_t mask; uint16_t parent; }; // parent = seven-note scale used for harmonies, 0 = fixed intervals

constexpr uint16_t bits (std::initializer_list<int> l) { uint16_t m = 0; for (int i : l) m = (uint16_t) (m | (1 << i)); return m; }
constexpr uint16_t kMajor = bits ({ 0, 2, 4, 5, 7, 9, 11 }), kMinor = bits ({ 0, 2, 3, 5, 7, 8, 10 }), kHarm = bits ({ 0, 2, 3, 5, 7, 8, 11 }),
                   kDorian = bits ({ 0, 2, 3, 5, 7, 9, 10 }), kMixo = bits ({ 0, 2, 4, 5, 7, 9, 10 }),
                   kPhryg = bits ({ 0, 1, 3, 5, 7, 8, 10 }), kLydian = bits ({ 0, 2, 4, 6, 7, 9, 11 });

inline constexpr std::array<Scale, 11> kScales { {
    { "Chromatic",        0x0fff, 0 },
    { "Major",            kMajor, kMajor },
    { "Minor",            kMinor, kMinor },
    { "Harmonic Minor",   kHarm,  kHarm },
    { "Dorian",           kDorian, kDorian },
    { "Mixolydian",       kMixo,  kMixo },
    { "Major Pentatonic", bits ({ 0, 2, 4, 7, 9 }), kMajor },
    { "Minor Pentatonic", bits ({ 0, 3, 5, 7, 10 }), kMinor },
    { "Blues",            bits ({ 0, 3, 5, 6, 7, 10 }), kMinor },
    { "Phrygian",         kPhryg, kPhryg },
    { "Lydian",           kLydian, kLydian },
} };

inline constexpr std::array<const char*, 12> kNotes { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

inline bool inScale (int midiNote, int key, uint16_t mask)
{
    return ((mask >> ((((midiNote - key) % 12) + 12) % 12)) & 1) != 0;
}

/** Nearest allowed note, biased to hold the previous one so notes don't flutter at a boundary. */
inline int quantise (float pitch, int key, uint16_t mask, int previous)
{
    const int base = (int) std::lround (pitch);
    int best = base;
    float bestD = 1.0e9f;
    for (int n = base - 6; n <= base + 6; ++n)
        if (inScale (n, key, mask))
        {
            const float d = std::abs (pitch - (float) n);
            if (d < bestD) { bestD = d; best = n; }
        }
    if (previous > 0 && previous != best && inScale (previous, key, mask)
        && std::abs (pitch - (float) previous) < bestD + 0.24f)
        return previous;
    return best;
}

/** Moves `steps` scale degrees from a note. */
inline int stepInScale (int note, int steps, int key, uint16_t parent)
{
    if (parent == 0)
    {
        static constexpr int up[8] { 0, 2, 4, 5, 7, 9, 11, 12 };
        const int s = std::abs (steps) > 7 ? 7 : std::abs (steps);
        return steps >= 0 ? note + up[s] : note - (s == 3 ? 5 : up[s]);
    }
    const int dir = steps < 0 ? -1 : 1;
    for (int left = std::abs (steps); left > 0;)
    {
        note += dir;
        if (inScale (note, key, parent)) --left;
    }
    return note;
}
} // namespace syr
