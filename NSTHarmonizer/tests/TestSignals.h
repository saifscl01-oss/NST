// Test utilities: a synthetic "singer" (glottal pulses through vowel
// formant filters), WAV I/O, and an offline pitch analyser.
#pragma once

#include "../Source/dsp/Harmony.h"
#include "../Source/dsp/PitchDetector.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace nsth::test
{

struct Note
{
    float midi;      // < 0 = rest
    float seconds;
    bool consonantBefore = false; // short "s"-like noise burst before the note
};

struct Vowel
{
    float f[4];
    float bw[4];
};

inline Vowel vowelA() { return { { 730, 1090, 2440, 3400 }, { 90, 110, 160, 200 } }; }
inline Vowel vowelO() { return { { 570, 840, 2410, 3300 }, { 80, 100, 160, 200 } }; }

class Resonator
{
public:
    void set (double sr, float freq, float bw)
    {
        const double r = std::exp (-M_PI * bw / sr);
        const double th = 2.0 * M_PI * freq / sr;
        a1 = (float) (-2.0 * r * std::cos (th));
        a2 = (float) (r * r);
        g = (float) (1.0 - r) * 2.0f;
    }
    float process (float x)
    {
        const float y = g * x - a1 * y1 - a2 * y2;
        y2 = y1;
        y1 = y;
        return y;
    }

private:
    float a1 = 0, a2 = 0, g = 1, y1 = 0, y2 = 0;
};

// Renders a sung melody. vibratoCents > 0 adds natural vibrato; glideMs
// adds portamento between notes. Returns mono float samples.
inline std::vector<float> singMelody (double sr, const std::vector<Note>& notes, Vowel vowel,
                                      float vibratoCents = 0.0f, float glideMs = 0.0f, uint32_t seed = 1)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> gauss (0.0f, 1.0f);

    std::vector<float> out;
    Resonator res[4];
    for (int i = 0; i < 4; ++i)
        res[i].set (sr, vowel.f[i], vowel.bw[i]);
    Resonator hiss;
    hiss.set (sr, 6500.0f, 2500.0f);

    double phase = 0.0;
    float currentMidi = -1.0f;
    float vibPhase = 0.0f;
    float env = 0.0f;
    double lastGlottal = 0.0;

    for (const auto& n : notes)
    {
        if (n.consonantBefore)
        {
            const int len = (int) (0.07 * sr);
            for (int i = 0; i < len; ++i)
            {
                const float w = std::sin ((float) M_PI * (float) i / (float) len);
                out.push_back (0.25f * w * hiss.process (gauss (rng)));
            }
        }

        const int len = (int) (n.seconds * sr);
        for (int i = 0; i < len; ++i)
        {
            const float targetEnv = n.midi >= 0 ? 1.0f : 0.0f;
            env += (targetEnv - env) * 0.002f;

            if (n.midi >= 0)
            {
                if (currentMidi < 0)
                    currentMidi = n.midi;
                const float glideAlpha = glideMs > 0 ? 1.0f - std::exp (-1.0f / (0.001f * glideMs * (float) sr)) : 1.0f;
                currentMidi += (n.midi - currentMidi) * glideAlpha;
            }

            float sample = 0.0f;
            if (currentMidi >= 0)
            {
                vibPhase += 2.0f * (float) M_PI * 5.5f / (float) sr;
                const float m = currentMidi + vibratoCents / 100.0f * std::sin (vibPhase);
                const double f0 = 440.0 * std::pow (2.0, (m - 69.0) / 12.0);
                phase += f0 / sr;
                if (phase >= 1.0)
                    phase -= 1.0;
                // Rosenberg glottal pulse (opening 40%, closing to 60%),
                // differentiated for lip radiation.
                const double tp = 0.4, tc = 0.6;
                double g;
                if (phase < tp)
                    g = 0.5 * (1.0 - std::cos (M_PI * phase / tp));
                else if (phase < tc)
                    g = std::cos (0.5 * M_PI * (phase - tp) / (tc - tp));
                else
                    g = 0.0;
                const double dg = (g - lastGlottal) * 20.0;
                lastGlottal = g;
                g = dg;
                sample = (float) g + 0.02f * gauss (rng);
            }

            float y = sample;
            float acc = 0.0f;
            for (auto& r : res)
                acc += r.process (y);
            out.push_back (0.35f * env * acc);
        }
    }

    // Normalise to -6 dBFS peak.
    float peak = 1e-9f;
    for (float v : out)
        peak = std::max (peak, std::abs (v));
    for (float& v : out)
        v *= 0.5f / peak;
    return out;
}

// Frame-wise pitch track (fractional MIDI, -1 when unvoiced).
inline std::vector<float> pitchTrack (const std::vector<float>& x, double sr, int hop, int& frameOffsetOut)
{
    PitchDetector pd;
    pd.prepare (sr, 60.0f, 1400.0f);
    const int len = pd.requiredLength();
    frameOffsetOut = len / 2;
    std::vector<float> track;
    for (size_t start = 0; start + (size_t) len <= x.size(); start += (size_t) hop)
    {
        const auto r = pd.analyze (x.data() + start);
        track.push_back (r.voiced ? hzToMidi (r.frequency) : -1.0f);
    }
    return track;
}

inline void writeWav (const std::string& path, const std::vector<float>& left, const std::vector<float>* right, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f)
        return;
    const int ch = right ? 2 : 1;
    const uint32_t frames = (uint32_t) left.size();
    const uint32_t dataBytes = frames * (uint32_t) ch * 2;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f);
    w32 (36 + dataBytes);
    std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16);
    w16 (1);
    w16 ((uint16_t) ch);
    w32 ((uint32_t) sr);
    w32 ((uint32_t) (sr * ch * 2));
    w16 ((uint16_t) (ch * 2));
    w16 (16);
    std::fwrite ("data", 1, 4, f);
    w32 (dataBytes);
    for (uint32_t i = 0; i < frames; ++i)
    {
        for (int c = 0; c < ch; ++c)
        {
            const float v = c == 0 ? left[i] : (*right)[i];
            const auto s = (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f);
            std::fwrite (&s, 2, 1, f);
        }
    }
    std::fclose (f);
}

// Reads 16/24-bit PCM or 32-bit float WAV, mixed to mono.
inline bool readWav (const std::string& path, std::vector<float>& out, int& srOut)
{
    FILE* f = std::fopen (path.c_str(), "rb");
    if (! f)
        return false;
    std::vector<uint8_t> d;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread (buf, 1, sizeof (buf), f)) > 0)
        d.insert (d.end(), buf, buf + n);
    std::fclose (f);
    if (d.size() < 44 || std::string ((char*) d.data(), 4) != "RIFF")
        return false;

    auto rd16 = [&] (size_t o) { return (uint16_t) (d[o] | (d[o + 1] << 8)); };
    auto rd32 = [&] (size_t o) { return (uint32_t) (d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | ((uint32_t) d[o + 3] << 24)); };

    size_t pos = 12;
    int fmt = 0, ch = 0, bits = 0;
    while (pos + 8 <= d.size())
    {
        const std::string id ((char*) d.data() + pos, 4);
        const uint32_t sz = rd32 (pos + 4);
        if (id == "fmt ")
        {
            fmt = rd16 (pos + 8);
            ch = rd16 (pos + 10);
            srOut = (int) rd32 (pos + 12);
            bits = rd16 (pos + 22);
            if (fmt == 0xFFFE)
                fmt = rd16 (pos + 32);
        }
        else if (id == "data")
        {
            const size_t bps = (size_t) bits / 8;
            const size_t frames = std::min<size_t> (sz, d.size() - pos - 8) / (bps * (size_t) ch);
            out.assign (frames, 0.0f);
            for (size_t i = 0; i < frames; ++i)
            {
                float acc = 0.0f;
                for (int c = 0; c < ch; ++c)
                {
                    const size_t o = pos + 8 + (i * (size_t) ch + (size_t) c) * bps;
                    float v = 0.0f;
                    if (fmt == 3 && bits == 32)
                    {
                        uint32_t u = rd32 (o);
                        std::memcpy (&v, &u, 4);
                    }
                    else if (bits == 16)
                        v = (float) (int16_t) rd16 (o) / 32768.0f;
                    else if (bits == 24)
                        v = (float) ((int32_t) ((d[o] << 8) | (d[o + 1] << 16) | ((uint32_t) d[o + 2] << 24)) >> 8) / 8388608.0f;
                    acc += v;
                }
                out[i] = acc / (float) ch;
            }
            return true;
        }
        pos += 8 + sz + (sz & 1);
    }
    return false;
}

} // namespace nsth::test
