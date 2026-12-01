// Host-automatable parameters and the mapping to the DSP engine's structs.
#pragma once

#include <JuceHeader.h>

#include "EngineParams.h"

namespace nsth::params
{

// Global parameter IDs
inline constexpr const char* mode = "mode";
inline constexpr const char* key = "key";
inline constexpr const char* scale = "scale";
inline constexpr const char* chordRoot = "chordRoot";
inline constexpr const char* chordQuality = "chordQuality";
inline constexpr const char* chordFromMidi = "chordFromMidi";
inline constexpr const char* quality = "quality";
inline constexpr const char* leadLevel = "leadLevel";
inline constexpr const char* leadPan = "leadPan";
inline constexpr const char* leadCorrection = "leadCorrection";
inline constexpr const char* leadRetune = "leadRetune";
inline constexpr const char* harmonyLevel = "harmonyLevel";
inline constexpr const char* consonants = "consonants";
inline constexpr const char* spread = "spread";

// Per-voice parameter suffixes; full ID is "v<1-8>_<suffix>".
inline constexpr const char* vOn = "on";
inline constexpr const char* vInterval = "interval";
inline constexpr const char* vLevel = "level";
inline constexpr const char* vPan = "pan";
inline constexpr const char* vFormant = "formant";
inline constexpr const char* vRetune = "retune";
inline constexpr const char* vStrength = "strength";
inline constexpr const char* vHumanize = "humanize";
inline constexpr const char* vVibrato = "vibrato";
inline constexpr const char* vDouble = "double";
inline constexpr const char* vMute = "mute";
inline constexpr const char* vSolo = "solo";

juce::String voiceId (int voiceIndex, const char* suffix); // voiceIndex 0-based

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Lock-free view of all parameters for the audio thread.
class Snapshot
{
public:
    explicit Snapshot (juce::AudioProcessorValueTreeState& state);
    void read (EngineParams& out) const;

private:
    struct VoicePtrs
    {
        std::atomic<float>*on, *interval, *level, *pan, *formant, *retune, *strength, *humanize, *vibrato, *dbl, *mute, *solo;
    };
    std::atomic<float>*pMode, *pKey, *pScale, *pChordRoot, *pChordQuality, *pChordFromMidi, *pQuality, *pLeadLevel,
        *pLeadPan, *pLeadCorr, *pLeadRetune, *pHarmLevel, *pConsonants, *pSpread;
    std::array<VoicePtrs, kNumVoices> voices {};
};

// Write an EngineParams back into the host parameters (used by presets).
void writeToState (juce::AudioProcessorValueTreeState& state, const EngineParams& p);

// Text for an interval value as shown in the current harmony mode.
juce::String intervalLabel (HarmonyMode mode, int interval);
std::pair<int, int> intervalRange (HarmonyMode mode);

} // namespace nsth::params
