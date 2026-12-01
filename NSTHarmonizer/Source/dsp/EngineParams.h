// Plain parameter structs shared by the DSP engine, the plugin and the tests.
#pragma once

#include "Harmony.h"

#include <array>

namespace nsth
{

constexpr int kNumVoices = 8;

enum class Quality
{
    Track, // ~12 ms latency, for monitoring while recording
    Mix    // ~50 ms latency (host-compensated), cleaner voices
};

struct VoiceParams
{
    bool enabled = false;
    int interval = 0;          // meaning depends on HarmonyMode (scale steps / chord tones / semitones)
    float levelDb = -3.0f;
    float pan = 0.0f;          // -1 .. +1
    float formantSemis = 0.0f; // "gender": + = smaller/brighter throat, - = bigger/darker
    float retuneMs = 20.0f;    // pitch-correction speed, 0 = instant snap
    float strength = 1.0f;     // 1 = hard tuned to target, 0 = keeps the lead's natural pitch movement
    float humanize = 0.2f;     // 0..1 random drift and timing looseness
    float vibrato = 0.0f;      // 0..1 extra vibrato depth
    bool doubled = false;      // add a second, slightly different singer on this part
    bool mute = false;
    bool solo = false;
};

struct GlobalParams
{
    HarmonyMode mode = HarmonyMode::Scale;
    int keyRoot = 0; // pitch class 0..11
    ScaleType scale = ScaleType::Major;

    int chordRoot = 0;
    ChordQuality chordQuality = ChordQuality::Major;
    bool chordFromMidi = false; // Chord mode: take the chord from held MIDI notes

    Quality quality = Quality::Mix;

    float leadLevelDb = 0.0f;
    float leadPan = 0.0f;
    float leadCorrection = 0.0f; // 0 = untouched dry lead, 1 = fully tuned lead
    float leadRetuneMs = 30.0f;

    float harmonyLevelDb = 0.0f;
    float consonantLevel = 0.35f; // how much of unvoiced sounds (s, t, breath) the harmonies copy
    float doubleSpread = 0.6f;    // stereo spread of doubled parts
};

struct EngineParams
{
    GlobalParams global;
    std::array<VoiceParams, kNumVoices> voices {};
};

} // namespace nsth
