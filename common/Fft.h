#pragma once
#include <cmath>
#include <complex>
#include <utility>
#include <vector>

/** Kleine radix-2 FFT, zodat de DSP geen JUCE nodig heeft. Niet geschaald. */
class Fft
{
public:
    explicit Fft (int fftSize) : size (fftSize), twiddles ((size_t) fftSize / 2), reversed ((size_t) fftSize)
    {
        for (size_t i = 0; i < twiddles.size(); ++i)
        {
            const double a = -6.283185307179586 * (double) i / size;
            twiddles[i] = { (float) std::cos (a), (float) std::sin (a) };
        }
        for (int i = 1, j = 0; i < size; ++i)
        {
            int bit = size >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            reversed[(size_t) i] = j;
        }
    }

    void forward (std::complex<float>* x) const { run (x, 1.0f); }
    void inverse (std::complex<float>* x) const { run (x, -1.0f); }

private:
    void run (std::complex<float>* x, float sign) const
    {
        for (int i = 0; i < size; ++i)
            if (i < reversed[(size_t) i])
                std::swap (x[i], x[reversed[(size_t) i]]);

        for (int half = 1; half < size; half *= 2)
        {
            const int step = size / (2 * half);
            for (int start = 0; start < size; start += 2 * half)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = twiddles[(size_t) (k * step)];
                    const float wr = w.real(), wi = sign * w.imag();
                    auto& a = x[start + k];
                    auto& b = x[start + k + half];
                    const float br = b.real() * wr - b.imag() * wi, bi = b.real() * wi + b.imag() * wr;
                    b = { a.real() - br, a.imag() - bi };
                    a = { a.real() + br, a.imag() + bi };
                }
        }
    }

    int size;
    std::vector<std::complex<float>> twiddles;
    std::vector<int> reversed;
};
