#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>
#include "Fft.h"

/** Polyfone pitch shifter (phase vocoder met vastgekoppelde pieken), zonder JUCE.

    Elk stukje geluid (frame) wordt eerst uitgerekt door de fase van elke
    spectrale piek door te draaien, en daarna rond zijn midden teruggeresampled.
    De lengte blijft zo gelijk en de toonhoogte verandert exact met `ratio`.
    Bins rond een piek draaien mee met die piek en beide kanalen krijgen dezelfde
    draaiing, waardoor klank en stereobeeld heel blijven. */
class ShiftEngine
{
public:
    struct Params
    {
        float ratio = 1.0f;         // 2 = octaaf omhoog; 0.25..4
        float formantRatio = 1.0f;  // verschuiving van de klankkleur
        bool keepFormants = false;  // klankkleur niet laten meebewegen met de toonhoogte
    };

    ShiftEngine (int frameSize, double sampleRate)
        : N (frameSize), hop (frameSize / 8), bins (frameSize / 2 + 1),
          lifter (std::max (8, std::min (frameSize / 4, (int) (sampleRate * 0.0016)))),
          fft (frameSize), fft2 (frameSize * 2),
          window ((size_t) N + 1), weight ((size_t) N * 2), work ((size_t) N * 2),
          magnitude ((size_t) bins), previousMagnitude ((size_t) bins),
          rotation ((size_t) bins), newRotation ((size_t) bins), logEnvelope ((size_t) bins)
    {
        for (int i = 0; i <= N; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) N);
        for (auto& c : channels)
        {
            c.input.resize ((size_t) N);
            c.output.resize ((size_t) N * 2);
            c.spectrum.resize ((size_t) bins);
            c.previous.resize ((size_t) bins);
        }
        peaks.reserve ((size_t) bins);
        reset();
    }

    int latency() const { return N; }
    int hopSize() const { return hop; }

    void reset()
    {
        for (auto& c : channels)
        {
            std::fill (c.input.begin(), c.input.end(), 0.0f);
            std::fill (c.output.begin(), c.output.end(), 0.0f);
            std::fill (c.previous.begin(), c.previous.end(), Complex());
        }
        std::fill (weight.begin(), weight.end(), 0.0f);
        std::fill (rotation.begin(), rotation.end(), 0.0f);
        std::fill (previousMagnitude.begin(), previousMagnitude.end(), 0.0f);
        inputPos = outputPos = hopCount = 0;
    }

    /** Verwerkt één sample per kanaal ter plekke; `dry` krijgt het even lang vertraagde origineel. */
    void processSample (float* samples, float* dry, int numChannels, const Params& p)
    {
        for (int c = 0; c < numChannels; ++c)
        {
            auto& slot = channels[(size_t) c].input[(size_t) inputPos];
            dry[c] = slot;
            slot = samples[c];
        }
        inputPos = (inputPos + 1) % N;

        if (++hopCount == hop)
        {
            hopCount = 0;
            processFrame (numChannels, p);
        }

        auto& w = weight[(size_t) outputPos];
        for (int c = 0; c < numChannels; ++c)
        {
            auto& o = channels[(size_t) c].output[(size_t) outputPos];
            samples[c] = o / std::max (w, 0.25f);
            o = 0.0f;
        }
        w = 0.0f;
        outputPos = (outputPos + 1) % (2 * N);
    }

private:
    using Complex = std::complex<float>;
    static constexpr float kTwoPi = 6.2831853071795865f;

    struct Channel
    {
        std::vector<float> input, output;
        std::vector<Complex> spectrum, previous;
    };

    static float wrap (float phase) { return phase - kTwoPi * std::round (phase / kTwoPi); }
    static float magnitudeOf (Complex z) { return std::sqrt (z.real() * z.real() + z.imag() * z.imag()); }

    void processFrame (int numChannels, const Params& p)
    {
        const float ratio = std::min (4.0f, std::max (0.25f, p.ratio));

        // Analyse, met het midden van het frame op index 0 zodat fases daar gelden.
        // Links is het reële deel en rechts het imaginaire: zo doet één FFT beide kanalen.
        const auto& left = channels[0].input;
        const auto& right = channels[1].input;
        for (int i = 0; i < N; ++i)
        {
            const auto from = (size_t) ((inputPos + i) & (N - 1));
            const float w = window[(size_t) i];
            work[(size_t) ((i + N / 2) & (N - 1))] = { left[from] * w, numChannels > 1 ? right[from] * w : 0.0f };
        }
        fft.forward (work.data());
        for (int k = 0; k < bins; ++k)
        {
            const auto a = work[(size_t) k], b = std::conj (work[(size_t) ((N - k) & (N - 1))]);
            const auto sum = a + b, difference = a - b;
            channels[0].spectrum[(size_t) k] = 0.5f * sum;
            channels[1].spectrum[(size_t) k] = { 0.5f * difference.imag(), -0.5f * difference.real() };
            magnitude[(size_t) k] = magnitudeOf (channels[0].spectrum[(size_t) k])
                                  + magnitudeOf (channels[1].spectrum[(size_t) k]);
        }

        updateRotation (numChannels, ratio);

        const float formantScale = (p.keepFormants ? 1.0f : ratio) * p.formantRatio;
        const bool shapeFormants = std::abs (formantScale / ratio - 1.0f) > 1.0e-4f;
        if (shapeFormants)
            computeEnvelope();

        // Alles wat na het verschuiven boven Nyquist komt, zou vouwen: weglaten.
        const int lastBin = std::min (bins - 2, (int) ((float) (bins - 1) / ratio) - 1);

        std::fill (work.begin(), work.end(), Complex());
        for (int k = 1; k <= lastBin; ++k)
        {
            float gain = 1.0f / (float) N;
            if (shapeFormants)
            {
                const float source = std::min ((float) (bins - 1), (float) k * ratio / formantScale);
                const float change = envelopeAt (source) - logEnvelope[(size_t) k];
                gain *= std::exp (std::min (3.5f, std::max (-7.0f, change)));
            }
            const float cs = std::cos (rotation[(size_t) k]) * gain, sn = std::sin (rotation[(size_t) k]) * gain;
            const auto turn = [cs, sn] (Complex z) -> Complex {
                return { z.real() * cs - z.imag() * sn, z.real() * sn + z.imag() * cs }; };
            const auto l = turn (channels[0].spectrum[(size_t) k]), r = turn (channels[1].spectrum[(size_t) k]);
            work[(size_t) k] = { l.real() - r.imag(), l.imag() + r.real() };
            work[(size_t) (2 * N - k)] = { l.real() + r.imag(), r.real() - l.imag() };
        }
        fft2.inverse (work.data()); // dubbele lengte = 2x oversampled
        overlapAdd (numChannels, ratio);

        for (auto& c : channels)
            c.previous.swap (c.spectrum);
        std::copy (magnitude.begin(), magnitude.end(), previousMagnitude.begin());
    }

    void overlapAdd (int numChannels, float ratio)
    {
        // Het frame hoort bij de laatste N ingangssamples; de uitgang loopt N achter.
        const float edge = std::max (1.0f, ratio);
        const int mask = 2 * N - 1;
        for (int i = 1; i < N; ++i)
        {
            const float t = (float) (i - N / 2);
            const float synthesisPos = t * edge + (float) (N / 2);
            if (synthesisPos <= 0.0f || synthesisPos >= (float) N)
                continue;
            const float w = windowAt (synthesisPos);

            const float pos = t * ratio * 2.0f;
            const float base = std::floor (pos);
            const float f = pos - base;
            const int j = (int) base;
            const auto a = work[(size_t) ((j - 1) & mask)], b = work[(size_t) (j & mask)],
                       c = work[(size_t) ((j + 1) & mask)], d = work[(size_t) ((j + 2) & mask)];
            const auto cubic = [f] (float v0, float v1, float v2, float v3) {
                return v1 + 0.5f * f * (v2 - v0 + f * (2 * v0 - 5 * v1 + 4 * v2 - v3 + f * (3 * (v1 - v2) + v3 - v0))); };

            const auto target = (size_t) ((outputPos + 1 + i) & mask);
            channels[0].output[target] += w * cubic (a.real(), b.real(), c.real(), d.real());
            if (numChannels > 1)
                channels[1].output[target] += w * cubic (a.imag(), b.imag(), c.imag(), d.imag());
            weight[target] += w * windowAt (t * ratio + (float) (N / 2));
        }
    }

    void updateRotation (int numChannels, float ratio)
    {
        // Een aanslag: fases terug naar het origineel, dan blijft hij scherp.
        float rise = 0.0f, total = 1.0e-9f;
        for (size_t k = 0; k < (size_t) bins; ++k)
        {
            rise += std::max (0.0f, magnitude[k] - previousMagnitude[k]);
            total += magnitude[k];
        }
        if (rise > 0.5f * total)
        {
            std::fill (rotation.begin(), rotation.end(), 0.0f);
            return;
        }

        peaks.clear();
        for (int k = 1; k < bins - 1; ++k)
        {
            const float m = magnitude[(size_t) k];
            if (m > 1.0e-7f && m > magnitude[(size_t) k - 1] && m >= magnitude[(size_t) k + 1]
                && (k < 2 || m > magnitude[(size_t) k - 2]) && (k > bins - 3 || m >= magnitude[(size_t) k + 2]))
                peaks.push_back (k);
        }
        if (peaks.empty())
            return;

        int start = 0;
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const int peak = peaks[i];

            // Echte frequentie uit de fasesprong sinds het vorige frame, via het luidste kanaal.
            size_t loudest = 0;
            if (numChannels > 1
                && std::norm (channels[1].spectrum[(size_t) peak]) > std::norm (channels[0].spectrum[(size_t) peak]))
                loudest = 1;
            const auto now = channels[loudest].spectrum[(size_t) peak], before = channels[loudest].previous[(size_t) peak];
            const float expected = kTwoPi * (float) ((peak * hop) % N) / (float) N;
            const float deviation = wrap (std::arg (now) - std::arg (before) - expected);
            const float advance = kTwoPi * (float) peak * (float) hop / (float) N + deviation;
            const float angle = wrap (rotation[(size_t) peak] + advance * (ratio - 1.0f));

            // Het gebied van een piek loopt tot het dal vóór de volgende piek.
            int end = bins;
            if (i + 1 < peaks.size())
                end = (int) (std::min_element (magnitude.begin() + peak, magnitude.begin() + peaks[i + 1]) - magnitude.begin());
            for (int k = start; k < end; ++k)
                newRotation[(size_t) k] = angle;
            start = end;
        }
        rotation.swap (newRotation);
    }

    // Gladde omhullende van het spectrum (cepstrum): de klankkleur zonder de boventonen.
    void computeEnvelope()
    {
        for (int k = 0; k < bins; ++k)
        {
            const float v = std::log (magnitude[(size_t) k] + 1.0e-6f);
            work[(size_t) k] = v;
            if (k > 0 && k < N / 2)
                work[(size_t) (N - k)] = v;
        }
        fft.inverse (work.data());
        for (int i = 0; i < N; ++i)
        {
            const int q = std::min (i, N - i);
            const float w = q < lifter ? 0.5f + 0.5f * std::cos (0.5f * kTwoPi * (float) q / (float) lifter) : 0.0f;
            work[(size_t) i] *= w / (float) N;
        }
        fft.forward (work.data());
        for (int k = 0; k < bins; ++k)
            logEnvelope[(size_t) k] = work[(size_t) k].real();
    }

    float envelopeAt (float bin) const
    {
        const int i = std::min (bins - 2, (int) bin);
        const float f = bin - (float) i;
        return logEnvelope[(size_t) i] * (1.0f - f) + logEnvelope[(size_t) i + 1] * f;
    }

    float windowAt (float pos) const
    {
        if (pos <= 0.0f || pos >= (float) N)
            return 0.0f;
        const auto i = (size_t) pos;
        const float f = pos - (float) i;
        return window[i] * (1.0f - f) + window[i + 1] * f;
    }

    const int N, hop, bins, lifter;
    Fft fft, fft2;
    std::array<Channel, 2> channels;
    std::vector<float> window, weight;
    std::vector<Complex> work;
    std::vector<float> magnitude, previousMagnitude, rotation, newRotation, logEnvelope;
    std::vector<int> peaks;
    int inputPos = 0, outputPos = 0, hopCount = 0;
};
