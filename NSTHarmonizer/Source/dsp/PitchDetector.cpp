#include "PitchDetector.h"

#include <algorithm>
#include <cmath>

namespace nsth
{

void PitchDetector::prepare (double sampleRate, float minF0, float maxF0)
{
    sr = sampleRate;
    maxLag = (int) std::ceil (sr / minF0);
    minLag = std::max (2, (int) std::floor (sr / maxF0));
    windowSize = maxLag;

    int n = 1;
    while (n < windowSize + maxLag)
        n <<= 1;
    fft.prepare (n);
    bufA.assign ((size_t) n, {});
    bufB.assign ((size_t) n, {});
    diff.assign ((size_t) maxLag + 2, 0.0f);
    cmnd.assign ((size_t) maxLag + 2, 1.0f);
    prefixSq.assign ((size_t) (windowSize + maxLag + 1), 0.0f);
}

PitchDetector::Result PitchDetector::analyze (const float* x)
{
    Result res;
    const int total = windowSize + maxLag;
    const int n = fft.size();

    // Prefix sums of squares for the energy terms of the difference function.
    prefixSq[0] = 0.0f;
    double acc = 0.0;
    for (int i = 0; i < total; ++i)
    {
        acc += (double) x[i] * x[i];
        prefixSq[(size_t) i + 1] = (float) acc;
    }

    const float rms = std::sqrt (prefixSq[(size_t) windowSize] / (float) windowSize);
    if (rms < silenceRms)
        return res;

    // Cross-correlation r(tau) = sum_{j<W} x[j] x[j+tau] via FFT.
    for (int i = 0; i < n; ++i)
    {
        bufA[(size_t) i] = { i < windowSize ? x[i] : 0.0f, 0.0f };
        bufB[(size_t) i] = { i < total ? x[i] : 0.0f, 0.0f };
    }
    fft.transform (bufA.data(), false);
    fft.transform (bufB.data(), false);
    for (int i = 0; i < n; ++i)
        bufB[(size_t) i] = std::conj (bufA[(size_t) i]) * bufB[(size_t) i];
    fft.transform (bufB.data(), true);
    const float invN = 1.0f / (float) n;

    const float e0 = prefixSq[(size_t) windowSize];
    diff[0] = 0.0f;
    cmnd[0] = 1.0f;
    double running = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        const float r = bufB[(size_t) tau].real() * invN;
        const float eTau = prefixSq[(size_t) (tau + windowSize)] - prefixSq[(size_t) tau];
        const float d = std::max (0.0f, e0 + eTau - 2.0f * r);
        diff[(size_t) tau] = d;
        running += d;
        cmnd[(size_t) tau] = running > 0.0 ? (float) (d * tau / running) : 1.0f;
    }

    // First dip below threshold, then walk to its local minimum.
    int best = -1;
    for (int tau = minLag; tau < maxLag; ++tau)
    {
        if (cmnd[(size_t) tau] < threshold)
        {
            while (tau + 1 < maxLag && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        best = minLag;
        for (int tau = minLag + 1; tau < maxLag; ++tau)
            if (cmnd[(size_t) tau] < cmnd[(size_t) best])
                best = tau;
    }

    const float minVal = cmnd[(size_t) best];
    res.confidence = std::clamp (1.0f - minVal, 0.0f, 1.0f);
    if (minVal > voicedLimit)
        return res;

    // Parabolic interpolation around the minimum.
    float tauF = (float) best;
    if (best > 1 && best < maxLag)
    {
        const float a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
        const float den = a - 2.0f * b + c;
        if (std::abs (den) > 1e-9f)
            tauF += std::clamp (0.5f * (a - c) / den, -0.5f, 0.5f);
    }

    res.frequency = (float) (sr / tauF);
    res.voiced = true;
    return res;
}

} // namespace nsth
