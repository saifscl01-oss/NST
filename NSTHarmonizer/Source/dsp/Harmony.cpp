#include "Harmony.h"

#include <cmath>
#include <cstdlib>

namespace nsth
{

namespace
{
inline int floorDiv (int a, int b)
{
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0)))
        --q;
    return q;
}

uint16_t maskOf (std::initializer_list<int> pcs)
{
    uint16_t m = 0;
    for (int p : pcs)
        m |= (uint16_t) (1u << (p % 12));
    return m;
}

inline uint16_t rotate (uint16_t mask, int by)
{
    by = ((by % 12) + 12) % 12;
    return (uint16_t) (((mask << by) | (mask >> (12 - by))) & 0x0FFF);
}
} // namespace

const char* scaleName (ScaleType t)
{
    switch (t)
    {
        case ScaleType::Major: return "Major";
        case ScaleType::NaturalMinor: return "Minor";
        case ScaleType::HarmonicMinor: return "Harmonic Minor";
        case ScaleType::MelodicMinor: return "Melodic Minor";
        case ScaleType::Dorian: return "Dorian";
        case ScaleType::Phrygian: return "Phrygian";
        case ScaleType::Lydian: return "Lydian";
        case ScaleType::Mixolydian: return "Mixolydian";
        case ScaleType::MajorPentatonic: return "Major Pentatonic";
        case ScaleType::MinorPentatonic: return "Minor Pentatonic";
        case ScaleType::Blues: return "Blues";
        case ScaleType::Chromatic: return "Chromatic";
        default: return "?";
    }
}

const char* chordQualityName (ChordQuality q)
{
    switch (q)
    {
        case ChordQuality::Major: return "maj";
        case ChordQuality::Minor: return "min";
        case ChordQuality::Dom7: return "7";
        case ChordQuality::Maj7: return "maj7";
        case ChordQuality::Min7: return "m7";
        case ChordQuality::Sus2: return "sus2";
        case ChordQuality::Sus4: return "sus4";
        case ChordQuality::Dim: return "dim";
        case ChordQuality::Aug: return "aug";
        case ChordQuality::Add9: return "add9";
        case ChordQuality::Maj6: return "6";
        case ChordQuality::Min6: return "m6";
        case ChordQuality::Min7b5: return "m7b5";
        default: return "?";
    }
}

const char* harmonyModeName (HarmonyMode m)
{
    switch (m)
    {
        case HarmonyMode::Scale: return "Scale";
        case HarmonyMode::Chord: return "Chord";
        case HarmonyMode::Midi: return "MIDI";
        case HarmonyMode::Fixed: return "Fixed";
        default: return "?";
    }
}

const char* noteName (int pc)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((pc % 12) + 12) % 12];
}

std::string midiNoteName (int midi)
{
    return std::string (noteName (midi)) + std::to_string (floorDiv (midi, 12) - 1);
}

uint16_t scaleMask (ScaleType t)
{
    switch (t)
    {
        case ScaleType::Major: return maskOf ({ 0, 2, 4, 5, 7, 9, 11 });
        case ScaleType::NaturalMinor: return maskOf ({ 0, 2, 3, 5, 7, 8, 10 });
        case ScaleType::HarmonicMinor: return maskOf ({ 0, 2, 3, 5, 7, 8, 11 });
        case ScaleType::MelodicMinor: return maskOf ({ 0, 2, 3, 5, 7, 9, 11 });
        case ScaleType::Dorian: return maskOf ({ 0, 2, 3, 5, 7, 9, 10 });
        case ScaleType::Phrygian: return maskOf ({ 0, 1, 3, 5, 7, 8, 10 });
        case ScaleType::Lydian: return maskOf ({ 0, 2, 4, 6, 7, 9, 11 });
        case ScaleType::Mixolydian: return maskOf ({ 0, 2, 4, 5, 7, 9, 10 });
        case ScaleType::MajorPentatonic: return maskOf ({ 0, 2, 4, 7, 9 });
        case ScaleType::MinorPentatonic: return maskOf ({ 0, 3, 5, 7, 10 });
        case ScaleType::Blues: return maskOf ({ 0, 3, 5, 6, 7, 10 });
        case ScaleType::Chromatic:
        default: return 0x0FFF;
    }
}

uint16_t chordMask (ChordQuality q)
{
    switch (q)
    {
        case ChordQuality::Major: return maskOf ({ 0, 4, 7 });
        case ChordQuality::Minor: return maskOf ({ 0, 3, 7 });
        case ChordQuality::Dom7: return maskOf ({ 0, 4, 7, 10 });
        case ChordQuality::Maj7: return maskOf ({ 0, 4, 7, 11 });
        case ChordQuality::Min7: return maskOf ({ 0, 3, 7, 10 });
        case ChordQuality::Sus2: return maskOf ({ 0, 2, 7 });
        case ChordQuality::Sus4: return maskOf ({ 0, 5, 7 });
        case ChordQuality::Dim: return maskOf ({ 0, 3, 6 });
        case ChordQuality::Aug: return maskOf ({ 0, 4, 8 });
        case ChordQuality::Add9: return maskOf ({ 0, 2, 4, 7 });
        case ChordQuality::Maj6: return maskOf ({ 0, 4, 7, 9 });
        case ChordQuality::Min6: return maskOf ({ 0, 3, 7, 9 });
        case ChordQuality::Min7b5: return maskOf ({ 0, 3, 6, 10 });
        default: return maskOf ({ 0 });
    }
}

uint16_t absoluteChordMask (int rootPc, ChordQuality q)
{
    return rotate (chordMask (q), rootPc);
}

void Scale::set (int rootPc, ScaleType type)
{
    root = ((rootPc % 12) + 12) % 12;
    mask = scaleMask (type);
    count = 0;
    for (int i = 0; i < 12; ++i)
        if (mask & (1u << i))
            pcs[(size_t) count++] = i;
}

bool Scale::contains (int midiNote) const
{
    const int rel = ((midiNote - root) % 12 + 12) % 12;
    return (mask & (1u << rel)) != 0;
}

int Scale::snap (float midi, int previous, float hysteresis) const
{
    const int base = (int) std::floor (midi);
    int best = base;
    float bestDist = 1e9f;
    for (int n = base - 2; n <= base + 3; ++n)
    {
        if (! contains (n))
            continue;
        const float d = std::abs (midi - (float) n);
        if (d < bestDist)
        {
            bestDist = d;
            best = n;
        }
    }

    if (previous >= 0 && previous != best && contains (previous))
    {
        const float dPrev = std::abs (midi - (float) previous);
        if (dPrev - bestDist < hysteresis && dPrev < 1.5f)
            return previous;
    }
    return best;
}

int Scale::degreeIndexOf (int midiNote, int& chromaticOffset) const
{
    const int rel = midiNote - root;
    const int oct = floorDiv (rel, 12);
    const int pc = rel - 12 * oct;
    int idx = 0;
    for (int i = 0; i < count; ++i)
        if (pcs[(size_t) i] <= pc)
            idx = i;
    chromaticOffset = pc - pcs[(size_t) idx];
    return oct * count + idx;
}

int Scale::noteAtDegree (int degree) const
{
    const int oct = floorDiv (degree, count);
    const int i = degree - oct * count;
    return root + 12 * oct + pcs[(size_t) i];
}

int Scale::transpose (int midiNote, int steps) const
{
    int offset = 0;
    const int deg = degreeIndexOf (midiNote, offset);
    return noteAtDegree (deg + steps) + offset;
}

int chordToneFrom (int ref, int n, uint16_t pcsMask)
{
    if (n == 0 || (pcsMask & 0x0FFF) == 0)
        return ref;
    const int dir = n > 0 ? 1 : -1;
    int remaining = std::abs (n);
    int note = ref;
    for (int guard = 0; guard < 96; ++guard)
    {
        note += dir;
        const int pc = ((note % 12) + 12) % 12;
        if (pcsMask & (1u << pc))
            if (--remaining == 0)
                return note;
    }
    return ref;
}

bool chordFromNotes (const std::bitset<128>& notes, uint16_t& absMaskOut)
{
    absMaskOut = 0;
    for (int i = 0; i < 128; ++i)
        if (notes.test ((size_t) i))
            absMaskOut |= (uint16_t) (1u << (i % 12));
    return absMaskOut != 0;
}

} // namespace nsth
