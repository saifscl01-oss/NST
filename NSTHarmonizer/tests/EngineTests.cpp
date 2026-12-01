// Engine test suite and offline renderer.
//
//   nsth_tests                       run all tests
//   nsth_tests --demos <dir>         also write demo WAVs (synthetic singer)
//   nsth_tests --render in.wav out.wav [presetIndex] [key 0-11] [scale 0-11]
//                                    run a real vocal through a factory preset
//   nsth_tests --list-presets
#include "../Source/dsp/FactoryPresets.h"
#include "../Source/dsp/HarmonizerEngine.h"
#include "TestSignals.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <numeric>
#include <string>
#include <vector>

using namespace nsth;
using namespace nsth::test;

namespace
{
constexpr double kSr = 48000.0;
int failures = 0;

void report (bool ok, const std::string& name, const std::string& detail)
{
    std::printf ("[%s] %-46s %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (! ok)
        ++failures;
}

struct Render
{
    std::vector<float> left, right, mono;
};

Render render (const EngineParams& p, const std::vector<float>& input, const std::bitset<128>& held = {}, int block = 256)
{
    HarmonizerEngine eng;
    eng.setParams (p); // sets quality before prepare
    eng.prepare (kSr, block);
    eng.setParams (p);
    eng.setHeldNotes (held);
    Render r;
    const int latency = eng.latencySamples();
    std::vector<float> in (input);
    in.resize (input.size() + (size_t) latency + 4096, 0.0f);
    r.left.resize (in.size());
    r.right.resize (in.size());
    for (size_t pos = 0; pos < in.size(); pos += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, in.size() - pos);
        eng.process (in.data() + pos, r.left.data() + pos, r.right.data() + pos, n);
    }
    r.mono.resize (in.size());
    for (size_t i = 0; i < in.size(); ++i)
        r.mono[i] = r.left[i] + r.right[i];
    return r;
}

EngineParams soloVoice (HarmonyMode mode, int interval, Quality q)
{
    EngineParams p;
    p.global.mode = mode;
    p.global.quality = q;
    p.global.leadLevelDb = -100.0f; // silence the lead so we measure the voice alone
    p.global.consonantLevel = 0.0f;
    auto& v = p.voices[0];
    v.enabled = true;
    v.interval = interval;
    v.levelDb = 0.0f;
    v.pan = 0.0f;
    v.retuneMs = 0.0f;
    v.strength = 1.0f;
    v.humanize = 0.0f;
    v.vibrato = 0.0f;
    return p;
}

const std::vector<Note> kMelody = {
    { -1, 0.25f }, { 60, 0.6f }, { 64, 0.6f }, { 67, 0.6f }, { 69, 0.6f }, { 65, 0.6f }, { 62, 0.6f }, { -1, 0.3f },
};

// Median absolute pitch error (cents) over the steady middle of each note.
struct NoteError
{
    float medianCents = 0;
    float worstNoteCents = 0;
    float voicedFraction = 0;
};

NoteError measure (const std::vector<float>& out, int latency, const std::vector<Note>& melody,
                   const std::function<float (float)>& expected)
{
    const int hop = 240;
    int frameOffset = 0;
    const auto track = pitchTrack (out, kSr, hop, frameOffset);

    NoteError e;
    std::vector<float> all;
    int voicedFrames = 0, totalFrames = 0;
    double t = 0.0;
    for (const auto& n : melody)
    {
        const double start = t, end = t + n.seconds;
        t = end;
        if (n.midi < 0)
            continue;
        const double a = start + 0.3 * n.seconds, b = end - 0.2 * n.seconds;
        std::vector<float> errs;
        for (size_t f = 0; f < track.size(); ++f)
        {
            const double time = ((double) f * hop + frameOffset - latency) / kSr;
            if (time < a || time > b)
                continue;
            ++totalFrames;
            if (track[f] < 0)
                continue;
            ++voicedFrames;
            errs.push_back (std::abs (track[f] - expected (n.midi)) * 100.0f);
        }
        if (errs.empty())
        {
            e.worstNoteCents = 9999;
            continue;
        }
        std::nth_element (errs.begin(), errs.begin() + (long) errs.size() / 2, errs.end());
        const float med = errs[errs.size() / 2];
        e.worstNoteCents = std::max (e.worstNoteCents, med);
        all.insert (all.end(), errs.begin(), errs.end());
    }
    if (! all.empty())
    {
        std::nth_element (all.begin(), all.begin() + (long) all.size() / 2, all.end());
        e.medianCents = all[all.size() / 2];
    }
    e.voicedFraction = totalFrames ? (float) voicedFrames / (float) totalFrames : 0.0f;
    return e;
}

std::string fmtErr (const NoteError& e)
{
    char buf[160];
    std::snprintf (buf, sizeof (buf), "median %.1fc, worst note %.1fc, voiced %.0f%%", e.medianCents, e.worstNoteCents, e.voicedFraction * 100.0f);
    return buf;
}

bool errOk (const NoteError& e) { return e.medianCents < 8.0f && e.worstNoteCents < 20.0f && e.voicedFraction > 0.9f; }

float rms (const std::vector<float>& x, size_t from, size_t to)
{
    double acc = 0;
    to = std::min (to, x.size());
    for (size_t i = from; i < to; ++i)
        acc += (double) x[i] * x[i];
    return (float) std::sqrt (acc / (double) std::max<size_t> (1, to - from));
}

// Spectral centroid via a naive DFT on a slice (for the formant test).
float centroid (const std::vector<float>& x, size_t from, size_t len)
{
    double num = 0, den = 0;
    for (int k = 1; k < 400; ++k)
    {
        const double f = k * 15.0;
        double re = 0, im = 0;
        for (size_t i = 0; i < len; i += 2)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * M_PI * (double) i / (double) len);
            const double ph = 2 * M_PI * f * (double) i / kSr;
            re += w * x[from + i] * std::cos (ph);
            im += w * x[from + i] * std::sin (ph);
        }
        const double mag = std::sqrt (re * re + im * im);
        num += f * mag;
        den += mag;
    }
    return (float) (num / (den + 1e-12));
}

// ------------------------------------------------------------------ tests

void testPitchDetector()
{
    PitchDetector pd;
    pd.prepare (kSr, 70.0f, 1100.0f);
    float worst = 0;
    for (float m : { 43.0f, 50.0f, 57.0f, 64.0f, 69.0f, 76.0f, 81.0f })
    {
        const auto sig = singMelody (kSr, { { m, 0.5f } }, vowelA());
        const auto r = pd.analyze (sig.data() + 12000);
        const float err = r.voiced ? std::abs (hzToMidi (r.frequency) - m) * 100.0f : 9999.0f;
        worst = std::max (worst, err);
    }
    char buf[64];
    std::snprintf (buf, sizeof (buf), "worst error %.2f cents (G2..A5)", worst);
    report (worst < 5.0f, "pitch detector accuracy", buf);
}

void testHarmonyAccuracy()
{
    const auto input = singMelody (kSr, kMelody, vowelA());
    Scale cMajor;
    cMajor.set (0, ScaleType::Major);

    struct Case
    {
        const char* name;
        HarmonyMode mode;
        int interval;
        Quality q;
        std::function<float (float)> expect;
    };
    const uint16_t cMaj = absoluteChordMask (0, ChordQuality::Major);
    const std::vector<Case> cases = {
        { "scale 3rd above (Mix)", HarmonyMode::Scale, 2, Quality::Mix, [&] (float m) { return (float) cMajor.transpose ((int) m, 2); } },
        { "scale 3rd above (Track)", HarmonyMode::Scale, 2, Quality::Track, [&] (float m) { return (float) cMajor.transpose ((int) m, 2); } },
        { "scale 4th below (Mix)", HarmonyMode::Scale, -3, Quality::Mix, [&] (float m) { return (float) cMajor.transpose ((int) m, -3); } },
        { "scale octave below (Mix)", HarmonyMode::Scale, -7, Quality::Mix, [] (float m) { return m - 12.0f; } },
        { "scale octave above (Track)", HarmonyMode::Scale, 7, Quality::Track, [] (float m) { return m + 12.0f; } },
        { "fixed +7 semitones (Mix)", HarmonyMode::Fixed, 7, Quality::Mix, [] (float m) { return m + 7.0f; } },
        { "chord C maj, 1 tone above (Mix)", HarmonyMode::Chord, 1, Quality::Mix, [&] (float m) { return (float) chordToneFrom ((int) m, 1, cMaj); } },
        { "chord C maj, 2 tones below (Track)", HarmonyMode::Chord, -2, Quality::Track, [&] (float m) { return (float) chordToneFrom ((int) m, -2, cMaj); } },
    };

    for (const auto& c : cases)
    {
        auto p = soloVoice (c.mode, c.interval, c.q);
        p.global.chordRoot = 0;
        p.global.chordQuality = ChordQuality::Major;
        const auto out = render (p, input);
        const auto e = measure (out.mono, HarmonizerEngine::latencyFor (c.q, kSr), kMelody, c.expect);
        report (errOk (e), c.name, fmtErr (e));
    }
}

void testMidiMode()
{
    const auto input = singMelody (kSr, kMelody, vowelA());
    auto p = soloVoice (HarmonyMode::Midi, 0, Quality::Mix);
    p.voices[1] = p.voices[0];
    std::bitset<128> held;
    held.set (52);
    held.set (59);

    // Voice 1 sings the lowest held note (E3), voice 2 the next (B3).
    auto p1 = p;
    p1.voices[1].enabled = true;
    p1.voices[1].mute = true;
    const auto out1 = render (p1, input, held);
    const auto e1 = measure (out1.mono, HarmonizerEngine::latencyFor (Quality::Mix, kSr), kMelody, [] (float) { return 52.0f; });
    report (errOk (e1), "MIDI mode voice 1 = lowest note (E3)", fmtErr (e1));

    auto p2 = p;
    p2.voices[1].enabled = true;
    p2.voices[0].mute = true;
    const auto out2 = render (p2, input, held);
    const auto e2 = measure (out2.mono, HarmonizerEngine::latencyFor (Quality::Mix, kSr), kMelody, [] (float) { return 59.0f; });
    report (errOk (e2), "MIDI mode voice 2 = next note (B3)", fmtErr (e2));

    const auto out3 = render (p1, input, {});
    const float level = rms (out3.mono, 0, out3.mono.size());
    char buf[64];
    std::snprintf (buf, sizeof (buf), "rms %.5f", level);
    report (level < 1e-3f, "MIDI mode silent with no notes held", buf);
}

void testLeadCorrection()
{
    // Lead sung 35 cents sharp; tuned lead should land on the notes.
    std::vector<Note> sharp = kMelody;
    for (auto& n : sharp)
        if (n.midi >= 0)
            n.midi += 0.35f;
    const auto input = singMelody (kSr, sharp, vowelA());
    EngineParams p;
    p.global.quality = Quality::Mix;
    p.global.leadCorrection = 1.0f;
    p.global.leadRetuneMs = 0.0f;
    const auto out = render (p, input);
    const auto e = measure (out.mono, HarmonizerEngine::latencyFor (Quality::Mix, kSr), sharp, [] (float m) { return std::round (m); });
    report (errOk (e), "lead correction pulls 35c-sharp lead in tune", fmtErr (e));
}

void testStrengthKeepsExpression()
{
    // With strength 0 a harmony should copy the lead's vibrato; with 1 and
    // instant retune it should flatten it.
    const std::vector<Note> mel = { { -1, 0.2f }, { 64, 1.5f }, { -1, 0.2f } };
    const auto input = singMelody (kSr, mel, vowelA(), 40.0f);
    auto measureVib = [&] (float strength)
    {
        auto p = soloVoice (HarmonyMode::Scale, 2, Quality::Mix);
        p.voices[0].strength = strength;
        const auto out = render (p, input);
        int off = 0;
        const auto tr = pitchTrack (out.mono, kSr, 240, off);
        std::vector<float> v;
        for (size_t f = 0; f < tr.size(); ++f)
        {
            const double t = ((double) f * 240 + off - HarmonizerEngine::latencyFor (Quality::Mix, kSr)) / kSr;
            if (t > 0.6 && t < 1.5 && tr[f] > 0)
                v.push_back (tr[f]);
        }
        const float mean = std::accumulate (v.begin(), v.end(), 0.0f) / (float) std::max<size_t> (1, v.size());
        float var = 0;
        for (float x : v)
            var += (x - mean) * (x - mean);
        return std::sqrt (var / (float) std::max<size_t> (1, v.size())) * 100.0f;
    };
    const float natural = measureVib (0.0f), tuned = measureVib (1.0f);
    char buf[96];
    std::snprintf (buf, sizeof (buf), "vibrato sd: strength0 %.1fc, strength1 %.1fc", natural, tuned);
    report (natural > 18.0f && tuned < 8.0f, "strength: natural vs hard-tuned", buf);
}

void testLevels()
{
    const std::vector<Note> mel = { { -1, 0.2f }, { 57, 1.2f }, { -1, 0.2f } };
    const auto input = singMelody (kSr, mel, vowelA());
    const float inRms = rms (input, (size_t) (0.4 * kSr), (size_t) (1.2 * kSr));
    for (int interval : { -12, -5, 0, 7, 12 })
    {
        auto p = soloVoice (HarmonyMode::Fixed, interval, Quality::Mix);
        const auto out = render (p, input);
        const size_t L = (size_t) HarmonizerEngine::latencyFor (Quality::Mix, kSr);
        // pan law: centre = -3 dB per side, so mono sum of L+R is +3 dB
        const float outRms = rms (out.left, (size_t) (0.4 * kSr) + L, (size_t) (1.2 * kSr) + L) * std::sqrt (2.0f);
        const float db = 20.0f * std::log10 (outRms / inRms);
        char buf[64];
        std::snprintf (buf, sizeof (buf), "%+.1f dB vs input", db);
        report (std::abs (db) < 3.0f, "level stays consistent at " + std::to_string (interval) + " st", buf);
    }
}

void testFormant()
{
    const std::vector<Note> mel = { { -1, 0.2f }, { 57, 1.0f }, { -1, 0.2f } };
    const auto input = singMelody (kSr, mel, vowelA());
    auto c = [&] (float formant)
    {
        auto p = soloVoice (HarmonyMode::Fixed, 0, Quality::Mix);
        p.voices[0].formantSemis = formant;
        const auto out = render (p, input);
        return centroid (out.left, (size_t) (0.6 * kSr) + (size_t) HarmonizerEngine::latencyFor (Quality::Mix, kSr), 4096);
    };
    const float down = c (-4.0f), mid = c (0.0f), up = c (4.0f);
    char buf[96];
    std::snprintf (buf, sizeof (buf), "centroid %.0f / %.0f / %.0f Hz", down, mid, up);
    report (down < mid * 0.92f && up > mid * 1.08f, "formant control moves spectral envelope", buf);

    // Formant preservation: a 5th down should keep roughly the same centroid
    // (a plain resampler would drop it by ~33%).
    auto p = soloVoice (HarmonyMode::Fixed, -7, Quality::Mix);
    const auto out = render (p, input);
    const float shifted = centroid (out.left, (size_t) (0.6 * kSr) + (size_t) HarmonizerEngine::latencyFor (Quality::Mix, kSr), 4096);
    std::snprintf (buf, sizeof (buf), "centroid 5th down %.0f Hz vs unshifted %.0f Hz", shifted, mid);
    report (shifted > mid * 0.85f && shifted < mid * 1.15f, "formants preserved when shifting down a 5th", buf);
}

void testLatencyAndDry()
{
    const auto input = singMelody (kSr, kMelody, vowelA());
    for (Quality q : { Quality::Track, Quality::Mix })
    {
        EngineParams p;
        p.global.quality = q;
        const auto out = render (p, input);
        const int L = HarmonizerEngine::latencyFor (q, kSr);
        const float g = std::cos ((float) M_PI * 0.25f);
        float maxErr = 0;
        for (size_t i = 0; i < input.size(); ++i)
            maxErr = std::max (maxErr, std::abs (out.left[i + (size_t) L] - input[i] * g));
        char buf[96];
        std::snprintf (buf, sizeof (buf), "latency %d samples (%.1f ms), max err %.2g", L, 1000.0 * L / kSr, maxErr);
        report (maxErr < 1e-5f, std::string ("dry lead is sample-aligned (") + (q == Quality::Track ? "Track" : "Mix") + ")", buf);
    }
}

void testSilenceAndNoise()
{
    std::vector<float> silence ((size_t) kSr * 2, 0.0f);
    EngineParams p;
    applyFactoryPreset (6, p);
    const auto out = render (p, silence);
    bool finite = true;
    float peak = 0;
    for (float v : out.mono)
    {
        finite = finite && std::isfinite (v);
        peak = std::max (peak, std::abs (v));
    }
    report (finite && peak < 1e-6f, "silence in, silence out", "");

    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (-0.5f, 0.5f);
    std::vector<float> noise ((size_t) kSr * 2);
    for (auto& v : noise)
        v = u (rng);
    const auto out2 = render (p, noise);
    finite = true;
    peak = 0;
    for (float v : out2.mono)
    {
        finite = finite && std::isfinite (v);
        peak = std::max (peak, std::abs (v));
    }
    char buf[64];
    std::snprintf (buf, sizeof (buf), "peak %.2f", peak);
    report (finite && peak < 4.0f, "white noise stays finite and bounded", buf);
}

void testBlockSizes()
{
    // Results must not depend on host buffer size.
    const auto input = singMelody (kSr, kMelody, vowelA());
    auto p = soloVoice (HarmonyMode::Scale, 2, Quality::Mix);
    const auto a = render (p, input, {}, 64);
    const auto b = render (p, input, {}, 1024);
    const auto c = render (p, input, {}, 333);
    float maxDiff = 0;
    for (size_t i = 0; i < std::min ({ a.mono.size(), b.mono.size(), c.mono.size() }); ++i)
        maxDiff = std::max ({ maxDiff, std::abs (a.mono[i] - b.mono[i]), std::abs (a.mono[i] - c.mono[i]) });
    char buf[64];
    std::snprintf (buf, sizeof (buf), "max diff %.2g", maxDiff);
    report (maxDiff < 1e-4f, "output independent of block size", buf);
}

void testPerformance()
{
    std::vector<Note> mel;
    for (int i = 0; i < 20; ++i)
        mel.push_back ({ (float) (55 + (i * 5) % 14), 0.5f, i % 3 == 0 });
    const auto input = singMelody (kSr, mel, vowelO(), 25.0f, 60.0f);
    EngineParams p;
    p.global.quality = Quality::Mix;
    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& vp = p.voices[(size_t) v];
        vp.enabled = true;
        vp.interval = (v % 2 ? 1 : -1) * (v + 1);
        vp.doubled = true;
        vp.formantSemis = (float) (v % 3) - 1.0f;
        vp.humanize = 0.5f;
        vp.vibrato = 0.2f;
    }
    p.global.leadCorrection = 1.0f;
    const auto t0 = std::chrono::steady_clock::now();
    const auto out = render (p, input, {}, 256);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double audio = (double) input.size() / kSr;
    char buf[128];
    std::snprintf (buf, sizeof (buf), "%.1fs audio in %.3fs = %.1f%% of one core (8 voices doubled + tuned lead)", audio, secs, 100.0 * secs / audio);
    report (secs / audio < 0.25, "real-time performance", buf);
}

// ------------------------------------------------------------------ demos

void writeDemos (const std::string& dir)
{
    std::vector<Note> mel = {
        { -1, 0.3f }, { 60, 0.5f }, { 62, 0.25f }, { 64, 0.5f, true }, { 67, 0.75f }, { 65, 0.5f },
        { 64, 0.5f }, { 62, 0.5f, true }, { 60, 1.0f }, { -1, 0.4f },
    };
    const auto input = singMelody (kSr, mel, vowelA(), 28.0f, 45.0f, 3);
    writeWav (dir + "/00_dry_lead.wav", input, nullptr, (int) kSr);
    const int picks[] = { 2, 6, 7, 13, 15 };
    for (int idx : picks)
    {
        EngineParams p;
        applyFactoryPreset (idx, p);
        const auto out = render (p, input);
        std::string name = factoryPresetInfo (idx).name;
        for (auto& ch : name)
            if (! std::isalnum ((unsigned char) ch))
                ch = '_';
        char fn[256];
        std::snprintf (fn, sizeof (fn), "%s/%02d_%s.wav", dir.c_str(), idx, name.c_str());
        writeWav (fn, out.left, &out.right, (int) kSr);
    }
    std::printf ("demo WAVs written to %s\n", dir.c_str());
}

int renderFile (int argc, char** argv)
{
    std::vector<float> input;
    int sr = 0;
    if (! readWav (argv[2], input, sr))
    {
        std::fprintf (stderr, "could not read %s\n", argv[2]);
        return 1;
    }
    EngineParams p;
    applyFactoryPreset (argc > 4 ? std::atoi (argv[4]) : 2, p);
    p.global.keyRoot = argc > 5 ? std::atoi (argv[5]) : 0;
    p.global.scale = (ScaleType) (argc > 6 ? std::atoi (argv[6]) : 0);
    HarmonizerEngine eng;
    eng.setParams (p);
    eng.prepare (sr, 512);
    eng.setParams (p);
    const int L = eng.latencySamples();
    input.resize (input.size() + (size_t) L, 0.0f);
    std::vector<float> l (input.size()), r (input.size());
    for (size_t pos = 0; pos < input.size(); pos += 512)
    {
        const int n = (int) std::min<size_t> (512, input.size() - pos);
        eng.process (input.data() + pos, l.data() + pos, r.data() + pos, n);
    }
    l.erase (l.begin(), l.begin() + L);
    r.erase (r.begin(), r.begin() + L);
    writeWav (argv[3], l, &r, sr);
    std::printf ("rendered with preset '%s'\n", factoryPresetInfo (argc > 4 ? std::atoi (argv[4]) : 2).name);
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "--list-presets")
    {
        for (int i = 0; i < numFactoryPresets(); ++i)
            std::printf ("%2d  %-20s [%s] %s\n", i, factoryPresetInfo (i).name, factoryPresetInfo (i).category, factoryPresetInfo (i).description);
        return 0;
    }
    if (argc > 3 && std::string (argv[1]) == "--render")
        return renderFile (argc, argv);

    testPitchDetector();
    testLatencyAndDry();
    testHarmonyAccuracy();
    testMidiMode();
    testLeadCorrection();
    testStrengthKeepsExpression();
    testLevels();
    testFormant();
    testSilenceAndNoise();
    testBlockSizes();
    testPerformance();

    if (argc > 2 && std::string (argv[1]) == "--demos")
        writeDemos (argv[2]);

    std::printf ("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
