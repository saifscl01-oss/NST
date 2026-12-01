// YIN monophonic pitch detector (de Cheveigné & Kawahara, 2002) with an
// FFT-based difference function so it is cheap enough to run every few ms.
#pragma once

#include "FFT.h"

#include <complex>
#include <vector>

namespace nsth
{

class PitchDetector
{
public:
    struct Result
    {
        float frequency = 0.0f;  // Hz, 0 when unvoiced
        float confidence = 0.0f; // 1 - CMND minimum, 0..1
        bool voiced = false;
    };

    void prepare (double sampleRate, float minF0, float maxF0);

    // Number of contiguous samples analyze() reads.
    int requiredLength() const { return windowSize + maxLag; }

    // x must point to requiredLength() samples (oldest first).
    Result analyze (const float* x);

    float threshold = 0.15f;      // YIN absolute threshold
    float voicedLimit = 0.35f;    // CMND minimum above this = unvoiced
    float silenceRms = 0.0015f;   // about -56 dBFS

private:
    double sr = 48000.0;
    int minLag = 0, maxLag = 0, windowSize = 0;
    FFT fft;
    std::vector<std::complex<float>> bufA, bufB;
    std::vector<float> diff, cmnd, prefixSq;
};

} // namespace nsth
