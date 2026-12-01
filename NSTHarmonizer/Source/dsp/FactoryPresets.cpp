#include "FactoryPresets.h"

#include <vector>

namespace nsth
{

namespace
{
struct V
{
    int interval;
    float levelDb = -5.0f;
    float pan = 0.0f;
    float formant = 0.0f;
    float humanize = 0.25f;
    float vibrato = 0.0f;
    bool doubled = false;
    float retuneMs = 25.0f;
    float strength = 0.85f;
};

struct Preset
{
    FactoryPresetInfo info;
    HarmonyMode mode;
    std::vector<V> voices;
    float leadCorrection = 0.0f;
    float leadRetuneMs = 30.0f;
    float consonants = 0.35f;
    float harmonyDb = 0.0f;
    float spread = 0.6f;
};

// Scale steps: 1 = 2nd, 2 = 3rd, 3 = 4th, 4 = 5th, 5 = 6th, 7 = octave.
const Preset presets[] = {
    { { "3rd Above", "Pop", "One clean harmony a diatonic 3rd above the lead." },
      HarmonyMode::Scale, { { 2, -4.0f, 0.15f } } },

    { { "3rd Below", "Pop", "One harmony a diatonic 3rd under the lead." },
      HarmonyMode::Scale, { { -2, -4.0f, -0.15f } } },

    { { "Pop 3rds & 5ths", "Pop", "Classic stacked pop harmony: 3rd and 5th above." },
      HarmonyMode::Scale, { { 2, -5.0f, -0.35f }, { 4, -6.0f, 0.35f } } },

    { { "Close Triad Down", "Pop", "Triad voiced under the lead: 4th and 6th below." },
      HarmonyMode::Scale, { { -3, -5.0f, -0.3f }, { -5, -6.0f, 0.3f } } },

    { { "Power 5ths", "Rock", "Open 5th above and below, big and anthemic." },
      HarmonyMode::Scale, { { 4, -6.0f, 0.4f, 0.0f, 0.3f }, { -3, -6.0f, -0.4f, 0.0f, 0.3f } } },

    { { "Octave Stack", "Rock", "Lead doubled an octave up and down." },
      HarmonyMode::Scale, { { 7, -8.0f, 0.2f, 0.0f, 0.2f }, { -7, -6.0f, -0.2f, 0.0f, 0.2f } } },

    { { "Gospel Choir", "Choir", "Five-part stack with loose, human timing." },
      HarmonyMode::Scale,
      { { 2, -7.0f, -0.25f, 0.0f, 0.45f, 0.05f, true },
        { 4, -8.0f, 0.25f, 0.0f, 0.45f, 0.05f, true },
        { -3, -7.0f, -0.55f, 0.0f, 0.45f, 0.05f },
        { -5, -8.0f, 0.55f, -1.0f, 0.45f, 0.05f },
        { -7, -9.0f, 0.0f, -1.5f, 0.4f } },
      0.0f, 30.0f, 0.25f, -1.0f, 0.7f },

    { { "Wide Doubles", "Doubles", "Natural unison doubles spread hard left and right." },
      HarmonyMode::Scale,
      { { 0, -4.0f, -0.85f, 0.0f, 0.65f, 0.0f, false, 60.0f, 0.0f },
        { 0, -4.0f, 0.85f, 0.0f, 0.65f, 0.0f, false, 60.0f, 0.0f } },
      0.0f, 30.0f, 0.5f },

    { { "Tight Tuned Doubles", "Doubles", "Pitch-locked unison doubles for a polished stack." },
      HarmonyMode::Scale,
      { { 0, -5.0f, -0.6f, 0.0f, 0.2f, 0.0f, false, 8.0f, 1.0f },
        { 0, -5.0f, 0.6f, 0.0f, 0.2f, 0.0f, false, 8.0f, 1.0f } },
      0.6f, 15.0f, 0.4f },

    { { "Chord Pad", "Chord", "Four voices on the chord tones around the lead (set the chord)." },
      HarmonyMode::Chord,
      { { 1, -7.0f, -0.3f, 0.0f, 0.35f }, { 2, -8.0f, 0.3f, 0.0f, 0.35f },
        { -1, -7.0f, -0.6f, 0.0f, 0.35f }, { -2, -8.0f, 0.6f, -1.0f, 0.35f } },
      0.0f, 30.0f, 0.2f },

    { { "Barbershop", "Chord", "Tight close-voiced chord: one tone above, two below." },
      HarmonyMode::Chord,
      { { 1, -6.0f, 0.3f, 0.0f, 0.15f, 0.1f }, { -1, -6.0f, -0.3f, 0.0f, 0.15f, 0.1f },
        { -2, -7.0f, 0.0f, -1.5f, 0.15f, 0.1f } },
      0.3f, 25.0f, 0.3f },

    { { "MIDI Choir", "MIDI", "Play chords on a MIDI track: up to four voices sing them." },
      HarmonyMode::Midi,
      { { 0, -6.0f, -0.6f, -1.0f, 0.35f, 0.0f, false, 15.0f, 1.0f },
        { 0, -6.0f, -0.2f, 0.0f, 0.35f, 0.0f, false, 15.0f, 1.0f },
        { 0, -6.0f, 0.2f, 0.0f, 0.35f, 0.0f, false, 15.0f, 1.0f },
        { 0, -6.0f, 0.6f, 1.0f, 0.35f, 0.0f, false, 15.0f, 1.0f } },
      0.0f, 30.0f, 0.25f },

    { { "MIDI Duet", "MIDI", "Two MIDI-played parts, doubled and wide." },
      HarmonyMode::Midi,
      { { 0, -5.0f, -0.4f, 0.0f, 0.3f, 0.0f, true, 15.0f, 1.0f },
        { 0, -5.0f, 0.4f, 0.0f, 0.3f, 0.0f, true, 15.0f, 1.0f } },
      0.0f, 30.0f, 0.3f },

    { { "Hard-Tune Stack", "Effect", "Robotic snapped lead plus 3rd, 5th and octave below." },
      HarmonyMode::Scale,
      { { 2, -6.0f, -0.4f, 0.0f, 0.0f, 0.0f, false, 0.0f, 1.0f },
        { 4, -7.0f, 0.4f, 0.0f, 0.0f, 0.0f, false, 0.0f, 1.0f },
        { -7, -6.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, 0.0f, 1.0f } },
      1.0f, 0.0f, 0.3f },

    { { "Deep Octave Down", "Character", "A darker, bigger-throated voice an octave below." },
      HarmonyMode::Scale, { { -7, -4.0f, 0.0f, -3.0f, 0.2f } } },

    { { "Girl Group Up", "Character", "Brighter, lighter voices a 3rd, 5th and octave up." },
      HarmonyMode::Scale,
      { { 2, -6.0f, -0.4f, 2.5f, 0.3f }, { 4, -7.0f, 0.4f, 2.5f, 0.3f }, { 7, -10.0f, 0.0f, 3.0f, 0.3f } } },

    { { "Ethereal 5ths", "Character", "Airy 5th and octave above with slow shimmer." },
      HarmonyMode::Scale,
      { { 4, -8.0f, -0.7f, 2.0f, 0.4f, 0.3f, true }, { 7, -10.0f, 0.7f, 2.0f, 0.4f, 0.3f, true } },
      0.0f, 30.0f, 0.1f, -2.0f, 0.9f },

    { { "Ad-lib Shadows", "Character", "Quiet, loose 3rd above and 4th below that trail the lead." },
      HarmonyMode::Scale,
      { { 2, -10.0f, -0.5f, 0.0f, 0.8f }, { -3, -10.0f, 0.5f, 0.0f, 0.8f } },
      0.0f, 30.0f, 0.1f },

    { { "Fixed 5th", "Fixed", "Strict parallel perfect 5th (ignores the key)." },
      HarmonyMode::Fixed, { { 7, -5.0f, 0.2f } } },

    { { "Fixed Octaves", "Fixed", "Strict octaves above and below." },
      HarmonyMode::Fixed, { { 12, -8.0f, 0.3f }, { -12, -6.0f, -0.3f } } },
};

constexpr int kNumPresets = (int) (sizeof (presets) / sizeof (presets[0]));
} // namespace

int numFactoryPresets() { return kNumPresets; }

FactoryPresetInfo factoryPresetInfo (int index)
{
    if (index < 0 || index >= kNumPresets)
        return { "", "", "" };
    return presets[index].info;
}

void applyFactoryPreset (int index, EngineParams& p)
{
    if (index < 0 || index >= kNumPresets)
        return;
    const Preset& pr = presets[index];

    p.global.mode = pr.mode;
    p.global.leadCorrection = pr.leadCorrection;
    p.global.leadRetuneMs = pr.leadRetuneMs;
    p.global.consonantLevel = pr.consonants;
    p.global.harmonyLevelDb = pr.harmonyDb;
    p.global.doubleSpread = pr.spread;
    p.global.leadLevelDb = 0.0f;
    p.global.leadPan = 0.0f;

    for (auto& v : p.voices)
        v = VoiceParams {};

    int i = 0;
    for (const auto& v : pr.voices)
    {
        auto& dst = p.voices[(size_t) i++];
        dst.enabled = true;
        dst.interval = v.interval;
        dst.levelDb = v.levelDb;
        dst.pan = v.pan;
        dst.formantSemis = v.formant;
        dst.humanize = v.humanize;
        dst.vibrato = v.vibrato;
        dst.doubled = v.doubled;
        dst.retuneMs = v.retuneMs;
        dst.strength = v.strength;
    }
}

} // namespace nsth
