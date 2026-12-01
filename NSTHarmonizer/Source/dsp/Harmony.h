// Music theory helpers: scales, chords and the rules that turn the lead's
// pitch into a target note for each harmony voice.
#pragma once

#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <string>

namespace nsth
{

enum class ScaleType
{
    Major, NaturalMinor, HarmonicMinor, MelodicMinor, Dorian, Phrygian, Lydian,
    Mixolydian, MajorPentatonic, MinorPentatonic, Blues, Chromatic, NumScales
};

enum class ChordQuality
{
    Major, Minor, Dom7, Maj7, Min7, Sus2, Sus4, Dim, Aug, Add9, Maj6, Min6, Min7b5, NumQualities
};

enum class HarmonyMode
{
    Scale, // voices move a number of scale steps from the lead (Waves Harmony / Harmony Engine "scale interval")
    Chord, // voices take the Nth chord tone above/below the lead
    Midi,  // voices sing the notes held on the MIDI input
    Fixed, // fixed chromatic transposition in semitones
    NumModes
};

const char* scaleName (ScaleType);
const char* chordQualityName (ChordQuality);
const char* harmonyModeName (HarmonyMode);
const char* noteName (int pitchClass);
std::string midiNoteName (int midiNote); // e.g. "C#4"

// 12-bit pitch-class mask helpers (bit 0 = root).
uint16_t scaleMask (ScaleType);
uint16_t chordMask (ChordQuality);

class Scale
{
public:
    Scale() { set (0, ScaleType::Major); }
    void set (int rootPc, ScaleType type);

    bool contains (int midiNote) const;
    int numDegrees() const { return count; }

    // Nearest scale note to a fractional MIDI pitch. When `previous` is a
    // valid scale note we keep it unless the pitch moves `hysteresis` past
    // the halfway point, which stops flapping between neighbours.
    int snap (float midi, int previous = -1, float hysteresis = 0.2f) const;

    // Move `steps` scale degrees from `midiNote`. Notes outside the scale
    // keep their chromatic offset from the scale note below them.
    int transpose (int midiNote, int steps) const;

private:
    int degreeIndexOf (int midiNote, int& chromaticOffset) const; // absolute degree index
    int noteAtDegree (int degree) const;

    int root = 0;
    uint16_t mask = 0;
    std::array<int, 12> pcs {};
    int count = 0;
};

// Nth chord tone strictly above (n > 0) or below (n < 0) the reference
// note; n == 0 returns the reference. chordPcs is an absolute pitch-class mask.
int chordToneFrom (int referenceNote, int n, uint16_t chordPcs);

// Absolute pitch-class mask for a chord rooted on rootPc.
uint16_t absoluteChordMask (int rootPc, ChordQuality q);

// Attempt to name a chord from a set of held MIDI notes; returns false if empty.
bool chordFromNotes (const std::bitset<128>& notes, uint16_t& absMaskOut);

inline float midiToHz (float m) { return 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f); }
inline float hzToMidi (float hz) { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }

} // namespace nsth
