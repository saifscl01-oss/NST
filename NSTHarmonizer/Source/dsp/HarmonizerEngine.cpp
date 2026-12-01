#include "HarmonizerEngine.h"

#include <algorithm>
#include <cmath>

namespace nsth
{

namespace
{
constexpr float kMinF0 = 70.0f;
constexpr float kMaxF0 = 1100.0f;
constexpr float kPi = 3.14159265358979f;

inline float dbToGain (float db) { return db <= -99.0f ? 0.0f : std::pow (10.0f, db / 20.0f); }
} // namespace

HarmonizerEngine::HarmonizerEngine()
{
    streams.resize (1 + 2 * kNumVoices);
}

int HarmonizerEngine::latencyFor (Quality q, double sampleRate)
{
    return (int) std::lround ((q == Quality::Track ? 0.0125 : 0.05) * sampleRate);
}

void HarmonizerEngine::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = std::max (1, maxBlockSize);
    detector.prepare (sr, kMinF0, kMaxF0);
    minPeriod = (float) (sr / kMaxF0);
    maxPeriod = (float) (sr / kMinF0);
    hop = std::max (32, (int) std::lround (0.005 * sr));
    unvoicedSpacing = std::max (16, (int) std::lround (0.005 * sr));
    maxDelay = (int) std::lround (0.045 * sr);

    inRing.assign (kInSize, 0.0f);
    analysisBuf.assign ((size_t) detector.requiredLength(), 0.0f);
    estimates.assign (kEstSize, {});
    marks.assign (kMarkSize, {});
    for (auto& st : streams)
        st.acc.assign (kAccSize, 0.0f);

    streams[0].voice = -1;
    for (int v = 0; v < kNumVoices; ++v)
    {
        streams[(size_t) (1 + 2 * v)].voice = v;
        streams[(size_t) (1 + 2 * v)].second = false;
        streams[(size_t) (2 + 2 * v)].voice = v;
        streams[(size_t) (2 + 2 * v)].second = true;
    }

    configureQuality();
}

void HarmonizerEngine::configureQuality()
{
    currentQuality = params.global.quality;
    latency = latencyFor (currentQuality, sr);
    const int req = detector.requiredLength();
    // Pitch estimates describe the centre of the analysis window. In Mix
    // mode we label them truthfully (accurate, needs lookahead). In Track
    // mode we label them later than they really are, trading accuracy at
    // note changes for low latency.
    labelOffset = currentQuality == Quality::Mix ? req / 2 : req / 5;
    reset();
}

void HarmonizerEngine::reset()
{
    std::fill (inRing.begin(), inRing.end(), 0.0f);
    writePos = 0;
    nextHop = detector.requiredLength();
    estCount = 0;
    markCount = 0;
    lastLeadNote = -1;

    uint32_t seed = 0x9E3779B9u;
    for (auto& st : streams)
    {
        std::fill (st.acc.begin(), st.acc.end(), 0.0f);
        st.started = false;
        st.nextSyn = 0.0;
        st.markHint = 0;
        st.corr = 0.0f;
        st.wasVoiced = false;
        st.gain = 0.0f;
        st.lastDt = 0.005f;
        seed = seed * 1664525u + 1013904223u;
        st.rng = seed | 1u;
        st.vibPhase = randUniform (st) * 2.0f * kPi;
        st.vibRate = 4.8f + 1.4f * randUniform (st);
        st.drift = st.driftTarget = 0.0f;
        st.driftTimer = 0.0f;
        st.delayBase = randUniform (st);
        st.delay = st.delayTarget = 0.0f;
        st.delayTimer = 0.0f;
        st.detuneCents = (st.second ? 1.0f : -0.4f) * (4.0f + 4.0f * randUniform (st)) * ((st.voice & 1) ? -1.0f : 1.0f);
    }
}

void HarmonizerEngine::setParams (const EngineParams& p)
{
    const bool qualityChanged = p.global.quality != currentQuality;
    params = p;
    scale.set (p.global.keyRoot, p.global.scale);

    // MIDI mode: voices are assigned to held notes in order of enabled voices.
    int slot = 0;
    for (int v = 0; v < kNumVoices; ++v)
        midiSlot[(size_t) v] = p.voices[(size_t) v].enabled ? slot++ : -1;

    if (qualityChanged)
        configureQuality();
}

float HarmonizerEngine::randUniform (Stream& st)
{
    // xorshift32
    uint32_t x = st.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    st.rng = x;
    return (float) (x >> 8) / 16777216.0f;
}

float HarmonizerEngine::inputAt (double pos) const
{
    const double fl = std::floor (pos);
    const auto i = (int64_t) fl;
    const float f = (float) (pos - fl);
    const float a = inRing[(size_t) (i & (kInSize - 1))];
    const float b = inRing[(size_t) ((i + 1) & (kInSize - 1))];
    return a + (b - a) * f;
}

// ---------------------------------------------------------------- analysis

void HarmonizerEngine::runAnalysis (int64_t hopEnd)
{
    const int req = detector.requiredLength();
    const int64_t start = hopEnd - req;
    for (int i = 0; i < req; ++i)
        analysisBuf[(size_t) i] = inRing[(size_t) ((start + i) & (kInSize - 1))];

    const auto r = detector.analyze (analysisBuf.data());
    Estimate e;
    e.time = hopEnd - labelOffset;
    e.voiced = r.voiced;
    e.midi = r.voiced ? hzToMidi (r.frequency) : 0.0f;

    // Simple octave-jump guard: a lone estimate an octave away from a
    // voiced neighbour is usually a YIN octave error.
    if (e.voiced && estCount > 0)
    {
        const auto& prev = estimates[(size_t) ((estCount - 1) % kEstSize)];
        if (prev.voiced)
        {
            const float d = e.midi - prev.midi;
            if (std::abs (std::abs (d) - 12.0f) < 0.6f && r.confidence < 0.93f)
                e.midi -= 12.0f * (d > 0 ? 1.0f : -1.0f);
        }
    }

    estimates[(size_t) (estCount % kEstSize)] = e;
    ++estCount;
}

bool HarmonizerEngine::estimateAt (int64_t t, Estimate& out) const
{
    if (estCount == 0)
        return false;
    const int64_t first = std::max<int64_t> (0, estCount - kEstSize);
    const auto& newest = estimates[(size_t) ((estCount - 1) % kEstSize)];
    if (t > newest.time)
        return false;

    // Estimates are evenly spaced by `hop`, so index directly.
    const auto& oldest = estimates[(size_t) (first % kEstSize)];
    if (t <= oldest.time)
    {
        out = oldest;
        return true;
    }
    int64_t idx = first + (t - oldest.time) / hop;
    idx = std::clamp<int64_t> (idx, first, estCount - 2);
    const auto& a = estimates[(size_t) (idx % kEstSize)];
    const auto& b = estimates[(size_t) ((idx + 1) % kEstSize)];
    const float frac = std::clamp ((float) (t - a.time) / (float) std::max<int64_t> (1, b.time - a.time), 0.0f, 1.0f);

    if (a.voiced && b.voiced && std::abs (a.midi - b.midi) < 1.0f)
    {
        out = a;
        out.midi = a.midi + (b.midi - a.midi) * frac;
    }
    else
    {
        out = frac < 0.5f ? a : b;
    }
    out.time = t;
    return true;
}

int64_t HarmonizerEngine::refineMark (int64_t last, float lastPeriod, float period, bool onset) const
{
    const int P = (int) period;
    if (onset)
    {
        // Voicing onset: pick the strongest positive peak in one period.
        const int64_t from = last + unvoicedSpacing / 2;
        int64_t best = from;
        float bestVal = -1e9f;
        for (int i = 0; i < P; ++i)
        {
            const float v = inRing[(size_t) ((from + i) & (kInSize - 1))];
            if (v > bestVal)
            {
                bestVal = v;
                best = from + i;
            }
        }
        return best;
    }

    // Steady voicing: maximise waveform similarity with the previous
    // period (keeps marks on the same point of each cycle), lightly biased
    // towards the predicted position.
    const int64_t pred = last + (int64_t) std::lround (0.5f * (period + lastPeriod));
    const int r = std::max (1, P / 4);
    const int half = std::max (4, P / 2);
    const int step = P > 200 ? 2 : 1;

    float refEnergy = 0.0f;
    for (int j = -half; j < half; j += step)
    {
        const float a = inRing[(size_t) ((last + j) & (kInSize - 1))];
        refEnergy += a * a;
    }

    int64_t best = pred;
    float bestScore = -1e9f;
    for (int c = -r; c <= r; ++c)
    {
        const int64_t cand = pred + c;
        float dot = 0.0f, en = 0.0f;
        for (int j = -half; j < half; j += step)
        {
            const float a = inRing[(size_t) ((last + j) & (kInSize - 1))];
            const float b = inRing[(size_t) ((cand + j) & (kInSize - 1))];
            dot += a * b;
            en += b * b;
        }
        const float norm = std::sqrt (refEnergy * en) + 1e-12f;
        const float dist = (float) c / (float) r;
        const float score = dot / norm - 0.15f * dist * dist;
        if (score > bestScore)
        {
            bestScore = score;
            best = cand;
        }
    }
    return best;
}

void HarmonizerEngine::placeMarks()
{
    for (int guard = 0; guard < 256; ++guard)
    {
        if (markCount == 0)
        {
            if (estCount == 0)
                return;
            const auto& firstEst = estimates[(size_t) (std::max<int64_t> (0, estCount - kEstSize) % kEstSize)];
            Mark m;
            m.pos = std::max<int64_t> (firstEst.time, 0);
            m.period = (float) unvoicedSpacing;
            m.voiced = false;
            marks[0] = m;
            markCount = 1;
            continue;
        }

        const Mark& last = marks[(size_t) ((markCount - 1) % kMarkSize)];
        const float lastSpan = last.voiced ? last.period : (float) unvoicedSpacing;

        Estimate e;
        if (! estimateAt (last.pos + (int64_t) lastSpan, e))
            return;

        Mark m;
        if (e.voiced)
        {
            const float period = std::clamp ((float) (sr / midiToHz (e.midi)), minPeriod, maxPeriod);
            const bool onset = ! last.voiced;
            // Make sure the samples the search reads have arrived.
            const int64_t needed = onset ? last.pos + unvoicedSpacing / 2 + (int64_t) period + 1
                                         : last.pos + (int64_t) (1.75f * std::max (period, last.period)) + 2;
            if (needed >= writePos)
                return;
            m.pos = refineMark (last.pos, last.voiced ? last.period : period, period, onset);
            m.pos = std::max (m.pos, last.pos + (int64_t) (0.5f * period));
            m.period = period;
            m.voiced = true;
            m.midi = e.midi;
            m.leadNote = scale.snap (e.midi, lastLeadNote);
            lastLeadNote = m.leadNote;
        }
        else
        {
            m.pos = last.pos + unvoicedSpacing;
            if (m.pos + unvoicedSpacing >= writePos)
                return;
            m.period = (float) unvoicedSpacing;
            m.voiced = false;
            m.midi = last.midi;
            m.leadNote = last.leadNote;
        }

        marks[(size_t) (markCount % kMarkSize)] = m;
        ++markCount;
    }
}

// --------------------------------------------------------------- synthesis

int64_t HarmonizerEngine::findMark (Stream& st, double s) const
{
    if (markCount == 0)
        return -1;
    const int64_t oldest = std::max<int64_t> (0, markCount - kMarkSize + 8);
    auto available = [&] (int64_t i)
    {
        const Mark& m = marks[(size_t) (i % kMarkSize)];
        return m.pos + (int64_t) std::ceil (m.period) + 2 < writePos;
    };

    int64_t i = std::clamp<int64_t> (st.markHint, oldest, markCount - 1);
    while (i > oldest && ! available (i))
        --i;
    if (! available (i))
        return -1;

    // Walk backwards if the hint is ahead of s, forwards while closer.
    while (i > oldest && (double) marks[(size_t) (i % kMarkSize)].pos > s
           && std::abs ((double) marks[(size_t) ((i - 1) % kMarkSize)].pos - s) < std::abs ((double) marks[(size_t) (i % kMarkSize)].pos - s))
        --i;
    while (i + 1 < markCount && available (i + 1)
           && std::abs ((double) marks[(size_t) ((i + 1) % kMarkSize)].pos - s) <= std::abs ((double) marks[(size_t) (i % kMarkSize)].pos - s))
        ++i;

    st.markHint = i;
    return i;
}

bool HarmonizerEngine::voiceTarget (int voice, const Mark& m, float& target) const
{
    const auto& g = params.global;
    const auto& vp = params.voices[(size_t) voice];
    switch (g.mode)
    {
        case HarmonyMode::Scale:
            target = (float) scale.transpose (m.leadNote, vp.interval);
            return true;

        case HarmonyMode::Fixed:
            target = (float) (m.leadNote + vp.interval);
            return true;

        case HarmonyMode::Chord:
        {
            uint16_t mask = absoluteChordMask (g.chordRoot, g.chordQuality);
            if (g.chordFromMidi && ! chordFromNotes (heldNotes, mask))
                return false;
            target = (float) chordToneFrom (m.leadNote, vp.interval, mask);
            return true;
        }

        case HarmonyMode::Midi:
        {
            const int slot = midiSlot[(size_t) voice];
            if (slot < 0)
                return false;
            int seen = 0;
            for (int n = 0; n < 128; ++n)
            {
                if (heldNotes.test ((size_t) n))
                {
                    if (seen == slot)
                    {
                        target = (float) n;
                        return true;
                    }
                    ++seen;
                }
            }
            return false;
        }

        default:
            return false;
    }
}

void HarmonizerEngine::updateHumanize (Stream& st, const VoiceParams& vp, float dt)
{
    st.vibPhase += 2.0f * kPi * st.vibRate * dt;
    if (st.vibPhase > 2.0f * kPi)
        st.vibPhase -= 2.0f * kPi;

    st.driftTimer -= dt;
    if (st.driftTimer <= 0.0f)
    {
        st.driftTarget = 2.0f * randUniform (st) - 1.0f;
        st.driftTimer = 0.25f + 0.6f * randUniform (st);
    }
    st.drift += (st.driftTarget - st.drift) * (1.0f - std::exp (-dt / 0.18f));

    st.delayTimer -= dt;
    if (st.delayTimer <= 0.0f)
    {
        const float hum = vp.humanize;
        const float baseMs = st.second ? 10.0f + 14.0f * st.delayBase : 9.0f * hum * st.delayBase;
        const float wobbleMs = (st.second ? 5.0f : 4.0f) * hum * (2.0f * randUniform (st) - 1.0f);
        st.delayTarget = std::clamp ((baseMs + wobbleMs) * 0.001f * (float) sr, 0.0f, (float) maxDelay);
        st.delayTimer = 0.4f + 0.8f * randUniform (st);
    }
}

bool HarmonizerEngine::streamWanted (const Stream& st) const
{
    if (st.voice < 0)
        return params.global.leadCorrection > 0.001f;

    bool anySolo = false;
    for (const auto& v : params.voices)
        anySolo = anySolo || (v.enabled && v.solo);

    const auto& vp = params.voices[(size_t) st.voice];
    if (! vp.enabled || vp.mute || (anySolo && ! vp.solo))
        return false;
    return ! st.second || vp.doubled;
}

void HarmonizerEngine::synthesise (Stream& st, int64_t tEnd)
{
    const bool wanted = streamWanted (st);
    if (! wanted && st.gain < 1e-4f)
    {
        st.started = false;
        return;
    }
    if (markCount == 0)
        return;

    const auto& g = params.global;
    const bool isLead = st.voice < 0;
    static const VoiceParams leadVp {};
    const VoiceParams& vp = isLead ? leadVp : params.voices[(size_t) st.voice];

    if (! st.started || st.nextSyn < (double) (tEnd - (int64_t) (2.0f * maxPeriod)))
    {
        st.started = true;
        st.nextSyn = (double) std::max<int64_t> (tEnd - hop, 0);
        st.markHint = markCount - 1;
        st.wasVoiced = false;
        if (st.gain < 1e-4f)
            std::fill (st.acc.begin(), st.acc.end(), 0.0f);
    }

    for (int guard = 0; guard < 64; ++guard)
    {
        const int64_t idx = findMark (st, st.nextSyn);
        if (idx < 0)
            return;
        const Mark& m = marks[(size_t) (idx % kMarkSize)];

        const float formant = (m.voiced && ! isLead) ? std::pow (2.0f, vp.formantSemis / 12.0f) : 1.0f;
        // Grain half-length in output samples. Formant-down stretches the
        // grain, but we cap it at one period so it never spans two glottal
        // pulses (which would smear the source's harmonics back in).
        const float hs = m.period / std::max (formant, 1.0f);
        if (st.nextSyn - hs >= (double) tEnd)
            return; // not needed yet

        const float dt = st.lastDt;
        float ratio = 1.0f;
        float gainTarget = 0.0f;

        if (m.voiced)
        {
            float target = 0.0f;
            bool hasTarget;
            float strength, retuneMs;
            if (isLead)
            {
                target = (float) m.leadNote;
                hasTarget = true;
                strength = g.leadCorrection;
                retuneMs = g.leadRetuneMs;
            }
            else
            {
                hasTarget = voiceTarget (st.voice, m, target);
                strength = vp.strength;
                retuneMs = vp.retuneMs;
            }

            if (hasTarget)
            {
                const float desired = target + (1.0f - strength) * (m.midi - (float) m.leadNote);
                const float desiredOffset = desired - m.midi;
                if (! st.wasVoiced)
                    st.corr = desiredOffset;
                else
                {
                    const float a = retuneMs <= 0.5f ? 1.0f : 1.0f - std::exp (-dt * 1000.0f / retuneMs);
                    st.corr += (desiredOffset - st.corr) * a;
                }
                gainTarget = 1.0f;
            }

            float hum = 0.0f;
            if (! isLead)
            {
                updateHumanize (st, vp, dt);
                const float vibCents = (35.0f * vp.vibrato + 5.0f * vp.humanize) * std::sin (st.vibPhase);
                const float driftCents = 16.0f * vp.humanize * st.drift;
                const float detune = st.detuneCents * (0.4f + vp.humanize);
                hum = (vibCents + driftCents + detune) / 100.0f;
            }

            const float shift = std::clamp (st.corr + hum, -24.0f, 24.0f);
            ratio = std::pow (2.0f, shift / 12.0f);
            st.lastOutMidi = m.midi + shift;
            st.wasVoiced = true;
        }
        else
        {
            gainTarget = isLead ? 1.0f : g.consonantLevel;
            st.wasVoiced = false;
        }

        if (! wanted)
            gainTarget = 0.0f;
        st.gain += (gainTarget - st.gain) * (1.0f - std::exp (-dt / 0.012f));

        const float synthPeriod = m.period / ratio;
        const auto s = (int64_t) std::llround (st.nextSyn);

        if (st.gain > 1e-4f)
        {
            // Keep loudness constant: grain energy scales with hs, grain
            // density with 1/synthPeriod.
            const float amp = st.gain * (m.voiced ? std::sqrt (synthPeriod / hs) : 1.0f);
            const int n = (int) hs;
            const float invHs = 1.0f / hs;
            for (int k = -n; k <= n; ++k)
            {
                const float w = 0.5f + 0.5f * std::cos (kPi * (float) k * invHs);
                const float x = formant == 1.0f ? inRing[(size_t) ((m.pos + k) & (kInSize - 1))]
                                                : inputAt ((double) m.pos + (double) k * formant);
                st.acc[(size_t) ((s + k) & (kAccSize - 1))] += w * x * amp;
            }
        }

        st.nextSyn += synthPeriod;
        st.lastDt = synthPeriod / (float) sr;
    }
}

// ------------------------------------------------------------------ process

void HarmonizerEngine::process (const float* in, float* outL, float* outR, int numSamples)
{
    const auto& g = params.global;
    const float leadGain = dbToGain (g.leadLevelDb);
    const float leadL = leadGain * std::cos ((g.leadPan + 1.0f) * kPi * 0.25f);
    const float leadR = leadGain * std::sin ((g.leadPan + 1.0f) * kPi * 0.25f);
    const bool leadTuned = g.leadCorrection > 0.001f;
    const float harmGain = dbToGain (g.harmonyLevelDb);

    // Per-stream pan/gain for this block.
    std::array<float, 1 + 2 * kNumVoices> gL {}, gR {};
    for (size_t i = 1; i < streams.size(); ++i)
    {
        const auto& st = streams[i];
        const auto& vp = params.voices[(size_t) st.voice];
        float pan = vp.pan;
        float level = dbToGain (vp.levelDb) * harmGain;
        if (vp.doubled)
        {
            pan = std::clamp (pan + (st.second ? 1.0f : -1.0f) * g.doubleSpread * 0.5f, -1.0f, 1.0f);
            level *= 0.75f;
        }
        gL[i] = level * std::cos ((pan + 1.0f) * kPi * 0.25f);
        gR[i] = level * std::sin ((pan + 1.0f) * kPi * 0.25f);
    }

    int done = 0;
    while (done < numSamples)
    {
        const int chunk = std::min (64, numSamples - done);
        for (int i = 0; i < chunk; ++i)
            inRing[(size_t) ((writePos + i) & (kInSize - 1))] = in[done + i];
        writePos += chunk;

        while (writePos >= nextHop)
        {
            runAnalysis (nextHop);
            nextHop += hop;
        }
        placeMarks();

        const int64_t tEnd = writePos - latency;
        for (auto& st : streams)
            synthesise (st, tEnd);

        // Smooth humanize delays once per chunk.
        const float delayAlpha = 1.0f - std::exp (-(float) chunk / (0.25f * (float) sr));
        for (auto& st : streams)
            st.delay += (st.delayTarget - st.delay) * delayAlpha;

        for (int i = 0; i < chunk; ++i)
        {
            const int64_t t = tEnd - chunk + i;
            float l = 0.0f, r = 0.0f;
            if (t >= 0)
            {
                if (leadTuned)
                {
                    const float v = streams[0].acc[(size_t) (t & (kAccSize - 1))];
                    l += v * leadL;
                    r += v * leadR;
                }
                else
                {
                    const float v = inRing[(size_t) (t & (kInSize - 1))];
                    l += v * leadL;
                    r += v * leadR;
                }

                for (size_t si = 1; si < streams.size(); ++si)
                {
                    auto& st = streams[si];
                    if (! st.started && st.gain < 1e-4f)
                        continue;
                    const double rp = (double) t - st.delay;
                    const double fl = std::floor (rp);
                    const auto ri = (int64_t) fl;
                    const float f = (float) (rp - fl);
                    const float a = st.acc[(size_t) (ri & (kAccSize - 1))];
                    const float b = st.acc[(size_t) ((ri + 1) & (kAccSize - 1))];
                    const float v = a + (b - a) * f;
                    l += v * gL[si];
                    r += v * gR[si];
                }
            }

            // Clear history that can no longer be read.
            const int64_t clearAt = t - maxDelay - 4;
            for (auto& st : streams)
                st.acc[(size_t) (clearAt & (kAccSize - 1))] = 0.0f;

            outL[done + i] = l;
            outR[done + i] = r;
        }
        done += chunk;
    }

    // UI status.
    if (markCount > 0)
    {
        const Mark& m = marks[(size_t) ((markCount - 1) % kMarkSize)];
        stat.voiced.store (m.voiced);
        stat.inputMidi.store (m.midi);
        stat.leadNote.store (m.voiced ? m.leadNote : -1);
        for (int v = 0; v < kNumVoices; ++v)
        {
            const auto& st = streams[(size_t) (1 + 2 * v)];
            stat.voiceMidi[(size_t) v].store (st.lastOutMidi);
            stat.voiceSounding[(size_t) v].store (st.gain > 0.05f && m.voiced);
        }
    }
}

} // namespace nsth
