#include "Parameters.h"

namespace nsth::params
{

using APVTS = juce::AudioProcessorValueTreeState;

juce::String voiceId (int v, const char* suffix)
{
    return "v" + juce::String (v + 1) + "_" + suffix;
}

namespace
{
juce::StringArray noteNames()
{
    juce::StringArray a;
    for (int i = 0; i < 12; ++i)
        a.add (noteName (i));
    return a;
}

juce::StringArray scaleNames()
{
    juce::StringArray a;
    for (int i = 0; i < (int) ScaleType::NumScales; ++i)
        a.add (scaleName ((ScaleType) i));
    return a;
}

juce::StringArray chordNames()
{
    juce::StringArray a;
    for (int i = 0; i < (int) ChordQuality::NumQualities; ++i)
        a.add (chordQualityName ((ChordQuality) i));
    return a;
}

juce::StringArray modeNames()
{
    juce::StringArray a;
    for (int i = 0; i < (int) HarmonyMode::NumModes; ++i)
        a.add (harmonyModeName ((HarmonyMode) i));
    return a;
}

juce::NormalisableRange<float> msRange() // 0-400 ms, more resolution at the fast end
{
    juce::NormalisableRange<float> r (0.0f, 400.0f, 0.1f);
    r.setSkewForCentre (40.0f);
    return r;
}

juce::NormalisableRange<float> dbRange()
{
    juce::NormalisableRange<float> r (-60.0f, 6.0f, 0.1f);
    r.setSkewForCentre (-12.0f);
    return r;
}

auto dbAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
        [] (float v, int) { return v <= -59.9f ? juce::String ("-inf") : juce::String (v, 1); });
}

auto pctAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; });
}

auto msAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (
        [] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; });
}

auto panAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
    {
        const int p = juce::roundToInt (v * 100.0f);
        return p == 0 ? juce::String ("C") : (p < 0 ? "L" + juce::String (-p) : "R" + juce::String (p));
    });
}

auto stAttr()
{
    return juce::AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction (
        [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; });
}

inline float dbFromParam (float v) { return v <= -59.9f ? -100.0f : v; }
} // namespace

APVTS::ParameterLayout createLayout()
{
    APVTS::ParameterLayout layout;
    using namespace juce;

    auto global = std::make_unique<AudioProcessorParameterGroup> ("global", "Global", "|");
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Harmony Mode", modeNames(), 0));
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { key, 1 }, "Key", noteNames(), 0));
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { scale, 1 }, "Scale", scaleNames(), 0));
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { chordRoot, 1 }, "Chord Root", noteNames(), 0));
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { chordQuality, 1 }, "Chord Type", chordNames(), 0));
    global->addChild (std::make_unique<AudioParameterBool> (ParameterID { chordFromMidi, 1 }, "Chord From MIDI", false));
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { quality, 1 }, "Quality",
                                                              StringArray { "Track (low latency)", "Mix (best quality)" }, 1));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { leadLevel, 1 }, "Lead Level", dbRange(), 0.0f, dbAttr()));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { leadPan, 1 }, "Lead Pan", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, panAttr()));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { leadCorrection, 1 }, "Lead Tuning", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pctAttr()));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { leadRetune, 1 }, "Lead Retune Speed", msRange(), 30.0f, msAttr()));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { harmonyLevel, 1 }, "Harmony Level", dbRange(), 0.0f, dbAttr()));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { consonants, 1 }, "Harmony Consonants", NormalisableRange<float> (0.0f, 1.0f), 0.35f, pctAttr()));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { spread, 1 }, "Double Spread", NormalisableRange<float> (0.0f, 1.0f), 0.6f, pctAttr()));
    layout.add (std::move (global));

    for (int v = 0; v < kNumVoices; ++v)
    {
        const String n = "Voice " + String (v + 1) + " ";
        auto g = std::make_unique<AudioProcessorParameterGroup> ("voice" + String (v + 1), "Voice " + String (v + 1), "|");
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { voiceId (v, vOn), 1 }, n + "On", v < 2));
        g->addChild (std::make_unique<AudioParameterInt> (ParameterID { voiceId (v, vInterval), 1 }, n + "Interval", -24, 24, v == 0 ? 2 : (v == 1 ? 4 : 0)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vLevel), 1 }, n + "Level", dbRange(), -5.0f, dbAttr()));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vPan), 1 }, n + "Pan", NormalisableRange<float> (-1.0f, 1.0f), v % 2 ? 0.35f : -0.35f, panAttr()));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vFormant), 1 }, n + "Gender", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, stAttr()));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vRetune), 1 }, n + "Retune Speed", msRange(), 25.0f, msAttr()));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vStrength), 1 }, n + "Tuning Strength", NormalisableRange<float> (0.0f, 1.0f), 0.85f, pctAttr()));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vHumanize), 1 }, n + "Humanize", NormalisableRange<float> (0.0f, 1.0f), 0.25f, pctAttr()));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { voiceId (v, vVibrato), 1 }, n + "Vibrato", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pctAttr()));
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { voiceId (v, vDouble), 1 }, n + "Double", false));
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { voiceId (v, vMute), 1 }, n + "Mute", false));
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { voiceId (v, vSolo), 1 }, n + "Solo", false));
        layout.add (std::move (g));
    }
    return layout;
}

Snapshot::Snapshot (APVTS& s)
{
    auto get = [&s] (const juce::String& id)
    {
        auto* p = s.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };
    pMode = get (mode);
    pKey = get (key);
    pScale = get (scale);
    pChordRoot = get (chordRoot);
    pChordQuality = get (chordQuality);
    pChordFromMidi = get (chordFromMidi);
    pQuality = get (quality);
    pLeadLevel = get (leadLevel);
    pLeadPan = get (leadPan);
    pLeadCorr = get (leadCorrection);
    pLeadRetune = get (leadRetune);
    pHarmLevel = get (harmonyLevel);
    pConsonants = get (consonants);
    pSpread = get (spread);
    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& vp = voices[(size_t) v];
        vp.on = get (voiceId (v, vOn));
        vp.interval = get (voiceId (v, vInterval));
        vp.level = get (voiceId (v, vLevel));
        vp.pan = get (voiceId (v, vPan));
        vp.formant = get (voiceId (v, vFormant));
        vp.retune = get (voiceId (v, vRetune));
        vp.strength = get (voiceId (v, vStrength));
        vp.humanize = get (voiceId (v, vHumanize));
        vp.vibrato = get (voiceId (v, vVibrato));
        vp.dbl = get (voiceId (v, vDouble));
        vp.mute = get (voiceId (v, vMute));
        vp.solo = get (voiceId (v, vSolo));
    }
}

void Snapshot::read (EngineParams& out) const
{
    auto& g = out.global;
    g.mode = (HarmonyMode) juce::roundToInt (pMode->load());
    g.keyRoot = juce::roundToInt (pKey->load());
    g.scale = (ScaleType) juce::roundToInt (pScale->load());
    g.chordRoot = juce::roundToInt (pChordRoot->load());
    g.chordQuality = (ChordQuality) juce::roundToInt (pChordQuality->load());
    g.chordFromMidi = pChordFromMidi->load() > 0.5f;
    g.quality = pQuality->load() > 0.5f ? Quality::Mix : Quality::Track;
    g.leadLevelDb = dbFromParam (pLeadLevel->load());
    g.leadPan = pLeadPan->load();
    g.leadCorrection = pLeadCorr->load();
    g.leadRetuneMs = pLeadRetune->load();
    g.harmonyLevelDb = dbFromParam (pHarmLevel->load());
    g.consonantLevel = pConsonants->load();
    g.doubleSpread = pSpread->load();

    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto& s = voices[(size_t) v];
        auto& d = out.voices[(size_t) v];
        d.enabled = s.on->load() > 0.5f;
        d.interval = juce::roundToInt (s.interval->load());
        d.levelDb = dbFromParam (s.level->load());
        d.pan = s.pan->load();
        d.formantSemis = s.formant->load();
        d.retuneMs = s.retune->load();
        d.strength = s.strength->load();
        d.humanize = s.humanize->load();
        d.vibrato = s.vibrato->load();
        d.doubled = s.dbl->load() > 0.5f;
        d.mute = s.mute->load() > 0.5f;
        d.solo = s.solo->load() > 0.5f;
    }
}

void writeToState (APVTS& s, const EngineParams& p)
{
    auto set = [&s] (const juce::String& id, float value)
    {
        if (auto* param = s.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    auto db = [] (float v) { return juce::jmax (-60.0f, v); };
    const auto& g = p.global;
    set (mode, (float) (int) g.mode);
    set (key, (float) g.keyRoot);
    set (scale, (float) (int) g.scale);
    set (chordRoot, (float) g.chordRoot);
    set (chordQuality, (float) (int) g.chordQuality);
    set (chordFromMidi, g.chordFromMidi ? 1.0f : 0.0f);
    set (quality, g.quality == Quality::Mix ? 1.0f : 0.0f);
    set (leadLevel, db (g.leadLevelDb));
    set (leadPan, g.leadPan);
    set (leadCorrection, g.leadCorrection);
    set (leadRetune, g.leadRetuneMs);
    set (harmonyLevel, db (g.harmonyLevelDb));
    set (consonants, g.consonantLevel);
    set (spread, g.doubleSpread);
    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto& d = p.voices[(size_t) v];
        set (voiceId (v, vOn), d.enabled ? 1.0f : 0.0f);
        set (voiceId (v, vInterval), (float) d.interval);
        set (voiceId (v, vLevel), db (d.levelDb));
        set (voiceId (v, vPan), d.pan);
        set (voiceId (v, vFormant), d.formantSemis);
        set (voiceId (v, vRetune), d.retuneMs);
        set (voiceId (v, vStrength), d.strength);
        set (voiceId (v, vHumanize), d.humanize);
        set (voiceId (v, vVibrato), d.vibrato);
        set (voiceId (v, vDouble), d.doubled ? 1.0f : 0.0f);
        set (voiceId (v, vMute), d.mute ? 1.0f : 0.0f);
        set (voiceId (v, vSolo), d.solo ? 1.0f : 0.0f);
    }
}

std::pair<int, int> intervalRange (HarmonyMode m)
{
    switch (m)
    {
        case HarmonyMode::Scale: return { -14, 14 };
        case HarmonyMode::Chord: return { -6, 6 };
        case HarmonyMode::Fixed: return { -24, 24 };
        case HarmonyMode::Midi:
        case HarmonyMode::NumModes:
        default: return { 0, 0 };
    }
}

juce::String intervalLabel (HarmonyMode m, int i)
{
    switch (m)
    {
        case HarmonyMode::Scale:
        {
            static const char* names[] = { "Unison", "2nd", "3rd", "4th", "5th", "6th", "7th", "Octave",
                                           "9th", "10th", "11th", "12th", "13th", "14th", "2 Oct" };
            if (i == 0)
                return "Unison";
            return juce::String (names[juce::jlimit (0, 14, std::abs (i))]) + (i > 0 ? " up" : " down");
        }
        case HarmonyMode::Chord:
            if (i == 0)
                return "Unison";
            return "Chord " + juce::String (i > 0 ? "+" : "") + juce::String (i);
        case HarmonyMode::Fixed:
            return (i > 0 ? "+" : "") + juce::String (i) + " st";
        case HarmonyMode::Midi:
        case HarmonyMode::NumModes:
        default:
            return "MIDI note";
    }
}

} // namespace nsth::params
