// NSTHarmonizer DSP engine.
//
// One monophonic lead vocal in, up to 8 harmony voices out. Each voice is
// generated with real-time TD-PSOLA (pitch-synchronous overlap-add):
//
//   input -> YIN pitch tracking -> pitch marks (one per glottal period)
//         -> per voice: target note -> pitch correction (retune speed,
//            strength) -> humanize -> grain re-spacing (pitch) and grain
//            resampling (formant / "gender") -> stereo mix
//
// PSOLA keeps the singer's formants by construction, so harmonies a 5th
// below do not turn muddy and a 3rd above does not sound chipmunked; the
// formant control moves them on purpose.
//
// The engine has a fixed latency (Track or Mix quality) that the plugin
// reports to the host. It allocates everything in prepare(): process() is
// real-time safe.
#pragma once

#include "EngineParams.h"
#include "Harmony.h"
#include "PitchDetector.h"

#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <vector>

namespace nsth
{

class HarmonizerEngine
{
public:
    HarmonizerEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Call from the audio thread before process(). Changing quality resets
    // the engine and changes latencySamples().
    void setParams (const EngineParams& p);
    void setHeldNotes (const std::bitset<128>& notes) { heldNotes = notes; }

    int latencySamples() const { return latency; }
    static int latencyFor (Quality q, double sampleRate);

    // Mono in, stereo out. outL/outR may not alias `in`.
    void process (const float* in, float* outL, float* outR, int numSamples);

    // Read-only status for the UI (written by the audio thread).
    struct Status
    {
        std::atomic<float> inputMidi { 0.0f };
        std::atomic<bool> voiced { false };
        std::atomic<int> leadNote { -1 };
        std::array<std::atomic<float>, kNumVoices> voiceMidi {};
        std::array<std::atomic<bool>, kNumVoices> voiceSounding {};
    };
    const Status& status() const { return stat; }

private:
    struct Mark
    {
        int64_t pos = 0;
        float period = 0.0f; // analysis period in samples
        float midi = 0.0f;   // detected pitch (fractional MIDI)
        bool voiced = false;
        int leadNote = -1;   // lead pitch snapped to the key
    };

    struct Estimate
    {
        int64_t time = 0;
        float midi = 0.0f;
        bool voiced = false;
    };

    struct Stream
    {
        int voice = -1; // -1 = lead
        bool second = false; // the "double" of a voice
        std::vector<float> acc;
        double nextSyn = 0.0;
        bool started = false;
        int64_t markHint = 0;
        float corr = 0.0f;
        bool wasVoiced = false;
        float gain = 0.0f;
        float lastDt = 0.005f;
        float lastOutMidi = 0.0f;
        // humanize state
        uint32_t rng = 1;
        float vibPhase = 0.0f, vibRate = 5.5f;
        float drift = 0.0f, driftTarget = 0.0f, driftTimer = 0.0f;
        float delay = 0.0f, delayTarget = 0.0f, delayBase = 0.0f, delayTimer = 0.0f;
        float detuneCents = 0.0f;
    };

    void configureQuality();
    void runAnalysis (int64_t hopEnd);
    void placeMarks();
    bool estimateAt (int64_t t, Estimate& out) const;
    int64_t refineMark (int64_t last, float lastPeriod, float period, bool onset) const;
    float inputAt (double pos) const;
    int64_t findMark (Stream& st, double s) const;
    void synthesise (Stream& st, int64_t tEnd);
    bool voiceTarget (int voice, const Mark& m, float& targetMidi) const;
    void updateHumanize (Stream& st, const VoiceParams& vp, float dt);
    float randUniform (Stream& st);
    bool streamWanted (const Stream& st) const;

    double sr = 48000.0;
    int maxBlock = 512;
    PitchDetector detector;
    EngineParams params;
    Quality currentQuality = Quality::Mix;
    Scale scale;
    std::bitset<128> heldNotes;
    std::array<int, kNumVoices> midiSlot {}; // MIDI mode: which held note each voice sings

    static constexpr int kInSize = 1 << 17;
    static constexpr int kAccSize = 1 << 16;
    static constexpr int kMarkSize = 4096;
    static constexpr int kEstSize = 512;

    std::vector<float> inRing;
    std::vector<float> analysisBuf;
    int64_t writePos = 0;
    int64_t nextHop = 0;
    int hop = 256;
    int latency = 0;
    int labelOffset = 0;
    int unvoicedSpacing = 240;
    float minPeriod = 40.0f, maxPeriod = 600.0f;
    int maxDelay = 2000;

    std::vector<Estimate> estimates;
    int64_t estCount = 0;
    std::vector<Mark> marks;
    int64_t markCount = 0;
    int lastLeadNote = -1;

    std::vector<Stream> streams; // [0] = lead, then voice A/B pairs
    Status stat;
};

} // namespace nsth
