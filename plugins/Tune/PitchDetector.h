#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>
#include "Fft.h"

/** Herkent de toonhoogte van één stem (McLeod-methode: genormaliseerde autocorrelatie). */
class PitchDetector
{
public:
    PitchDetector (int windowSize, double rate)
        : size (windowSize), sampleRate (rate),
          minLag (std::max (2, (int) (rate / 1100.0))), maxLag (std::min (windowSize / 2, (int) (rate / 60.0))),
          fft (windowSize * 2), work ((size_t) windowSize * 2), nsdf ((size_t) maxLag + 2)
    {
    }

    /** Frequentie in Hz, of 0 als er geen duidelijke toon is. `at(i)` geeft sample i, oud naar nieuw. */
    template <typename Source>
    float detect (Source&& at)
    {
        double energy = 0.0;
        for (int i = 0; i < size; ++i)
        {
            const float v = at (i);
            work[(size_t) i] = v;
            energy += (double) v * v;
        }
        if (energy / size < 3.0e-6) // onder ongeveer -55 dB
            return 0.0f;

        // m = energie van beide overlappende stukken, telkens bijgewerkt per lag.
        std::fill (work.begin() + size, work.end(), std::complex<float>());
        double m = 2.0 * energy;
        for (size_t lag = 0; lag < nsdf.size(); ++lag)
        {
            nsdf[lag] = (float) m;
            const double first = work[lag].real(), last = work[(size_t) size - 1 - lag].real();
            m -= first * first + last * last;
        }

        fft.forward (work.data());
        for (auto& z : work)
            z = std::norm (z);
        fft.inverse (work.data());
        for (size_t lag = 0; lag < nsdf.size(); ++lag)
            nsdf[lag] = nsdf[lag] > 1.0e-9f ? 2.0f * work[lag].real() / (float) (2 * size) / nsdf[lag] : 0.0f;

        // Sla de piek rond lag 0 over; neem daarna de eerste piek die bijna de hoogste is.
        int start = 1;
        while (start < maxLag && nsdf[(size_t) start] > 0.0f)
            ++start;
        start = std::max (start, minLag);

        float highest = 0.0f;
        for (int i = start; i <= maxLag; ++i)
            if (isPeak (i))
                highest = std::max (highest, nsdf[(size_t) i]);
        if (highest < 0.8f)
            return 0.0f;

        for (int i = start; i <= maxLag; ++i)
            if (isPeak (i) && nsdf[(size_t) i] >= 0.92f * highest)
            {
                const float a = nsdf[(size_t) i - 1], b = nsdf[(size_t) i], c = nsdf[(size_t) i + 1];
                const float curve = a - 2.0f * b + c;
                const float offset = curve < 0.0f ? 0.5f * (a - c) / curve : 0.0f;
                return (float) (sampleRate / ((double) i + offset));
            }
        return 0.0f;
    }

private:
    bool isPeak (int i) const
    {
        return nsdf[(size_t) i] > nsdf[(size_t) i - 1] && nsdf[(size_t) i] >= nsdf[(size_t) i + 1];
    }

    const int size;
    const double sampleRate;
    const int minLag, maxLag;
    Fft fft;
    std::vector<std::complex<float>> work;
    std::vector<float> nsdf;
};
