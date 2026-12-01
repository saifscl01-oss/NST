// Minimal iterative radix-2 complex FFT used by the pitch detector.
// Kept dependency-free so the DSP core builds and tests without JUCE.
#pragma once

#include <cmath>
#include <complex>
#include <vector>

namespace nsth
{

class FFT
{
public:
    void prepare (int sizePow2)
    {
        n = sizePow2;
        bitrev.assign ((size_t) n, 0);
        int bits = 0;
        while ((1 << bits) < n)
            ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b))
                    r |= 1 << (bits - 1 - b);
            bitrev[(size_t) i] = r;
        }
        twiddle.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
        {
            const double a = -2.0 * M_PI * i / n;
            twiddle[(size_t) i] = { (float) std::cos (a), (float) std::sin (a) };
        }
    }

    int size() const { return n; }

    // In-place transform. inverse = true computes the unnormalised inverse.
    void transform (std::complex<float>* data, bool inverse) const
    {
        for (int i = 0; i < n; ++i)
        {
            const int j = bitrev[(size_t) i];
            if (j > i)
                std::swap (data[i], data[j]);
        }

        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2;
            const int step = n / len;
            for (int i = 0; i < n; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    auto w = twiddle[(size_t) (k * step)];
                    if (inverse)
                        w = std::conj (w);
                    const auto u = data[i + k];
                    const auto v = data[i + k + half] * w;
                    data[i + k] = u + v;
                    data[i + k + half] = u - v;
                }
            }
        }
    }

private:
    int n = 0;
    std::vector<int> bitrev;
    std::vector<std::complex<float>> twiddle;
};

} // namespace nsth
