#include "ShiftEngine.h"
#include <chrono>
#include <cstdio>
#include <functional>

static int failures = 0;
static void check (bool ok, const char* name, double value)
{
    std::printf ("%s  %s (%.4f)\n", ok ? "OK  " : "FOUT", name, value);
    failures += ok ? 0 : 1;
}

static constexpr double tau = 6.283185307179586, sr = 48000;
using Signal = std::vector<float>;

static Signal make (double seconds, const std::function<double (double)>& f)
{
    Signal x ((size_t) (seconds * sr));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) f ((double) i / sr);
    return x;
}

static ShiftEngine::Params params (double semitones, bool keep = false, double formant = 0)
{
    return { (float) std::exp2 (semitones / 12), (float) std::exp2 (formant / 12), keep };
}

static Signal run (Signal x, ShiftEngine::Params p, int size, Signal* right = nullptr)
{
    ShiftEngine e (size, sr);
    for (size_t i = 0; i < x.size(); ++i)
    {
        float s[2] = { x[i], right ? (*right)[i] : 0.0f }, dry[2];
        e.processSample (s, dry, right ? 2 : 1, p);
        x[i] = s[0];
        if (right) (*right)[i] = s[1];
    }
    return x;
}

// Amplitude van één frequentie, gemeten met een Hann-venster over het stabiele deel.
static double amplitude (const Signal& x, double freq)
{
    const size_t a = x.size() / 2, n = x.size() - a;
    double re = 0, im = 0, sum = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (tau * (double) i / (double) n);
        re += w * x[a + i] * std::cos (tau * freq * (double) i / sr);
        im += w * x[a + i] * std::sin (tau * freq * (double) i / sr);
        sum += w;
    }
    return 2 * std::hypot (re, im) / sum;
}

static double db (double x) { return 20 * std::log10 (x + 1e-12); }

static double power (const Signal& x)
{
    double e = 0;
    for (size_t i = x.size() / 2; i < x.size(); ++i) e += x[i] * x[i];
    return e / (double) (x.size() - x.size() / 2);
}

int main()
{
    for (int size : { 4096, 2048 })
    {
        std::printf ("-- frame %d\n", size);
        const auto chord = make (2, [] (double t) { return 0.2 * (std::sin (tau * 220 * t) + std::sin (tau * 277.18 * t) + std::sin (tau * 329.63 * t)); });

        const auto same = run (chord, params (0), size);
        double error = 0;
        for (size_t i = (size_t) size * 2; i < chord.size(); ++i)
            error = std::max (error, (double) std::abs (same[i] - chord[i - (size_t) size]));
        check (error < 0.003, "0 semitonen: gelijk aan origineel, latency klopt", error);

        const auto sine = make (2, [] (double t) { return 0.5 * std::sin (tau * 440 * t); });
        for (double st : { -24.0, -12.0, -5.0, 0.5, 7.0, 12.0, 24.0 })
        {
            const auto y = run (sine, params (st), size);
            const double a = amplitude (y, 440 * std::exp2 (st / 12));
            const double rest = std::max (1e-12, power (y) - a * a / 2);
            std::printf ("   %+5.1f st: ", st);
            check (std::abs (db (a / 0.5)) < 0.5 && 10 * std::log10 (rest / (a * a / 2)) < -35, "toon juist en schoon, rest in dB", 10 * std::log10 (rest / (a * a / 2)));
        }

        // De snelle stand kan lage, dicht op elkaar liggende tonen niet scheiden; test die twee octaven hoger.
        const double octave = size == 4096 ? 1 : 4;
        const auto notes = make (2, [&] (double t) { t *= octave; return 0.2 * (std::sin (tau * 220 * t) + std::sin (tau * 277.18 * t) + std::sin (tau * 329.63 * t)); });
        const auto up = run (notes, params (4), size);
        double worst = 0;
        for (double f : { 220.0, 277.18, 329.63 })
            worst = std::max (worst, std::abs (db (amplitude (up, f * octave * std::exp2 (4 / 12.0)) / 0.2)));
        check (worst < 1.5, "akkoord: alle tonen verschoven en even luid", worst);

        Signal right = chord;
        for (auto& v : right) v *= -0.5f;
        const auto left = run (chord, params (5), size, &right);
        error = 0;
        for (size_t i = 0; i < left.size(); ++i) error = std::max (error, (double) std::abs (right[i] + 0.5f * left[i]));
        check (error < 1e-4, "stereobeeld blijft gelijk", error);

        const auto high = make (2, [] (double t) { return 0.5 * std::sin (tau * 15000 * t); });
        check (db (std::sqrt (power (run (high, params (12), size)))) < -60, "geen aliasing", db (std::sqrt (power (run (high, params (12), size)))));

        // Klinkerachtige toon: 150 Hz met een formant rond 1200 Hz.
        const auto vowel = make (2, [] (double t) {
            double v = 0;
            for (int h = 1; h < 40; ++h) v += 0.1 * std::exp (-std::pow ((h * 150.0 - 1200) / 350, 2)) * std::sin (tau * h * 150 * t + h * h);
            return v; });
        const auto centre = [] (const Signal& x, double f0) {
            double a = 0, b = 0;
            for (int h = 1; h * f0 < 6000; ++h) { const double m = std::pow (amplitude (x, h * f0), 2); a += m * h * f0; b += m; }
            return a / b; };
        const double moved = centre (run (vowel, params (7), size), 150 * std::exp2 (7 / 12.0));
        const double kept = centre (run (vowel, params (7, true), size), 150 * std::exp2 (7 / 12.0));
        const double only = centre (run (vowel, params (0, false, 7), size), 150);
        check (std::abs (moved - 1798) < 90, "zonder Keep schuift de formant mee (Hz)", moved);
        check (std::abs (kept - 1200) < 120, "met Keep blijft de formant staan (Hz)", kept);
        check (std::abs (only - 1798) < 200, "Formant verschuift alleen de klankkleur (Hz)", only);

        // Klap na 0,5 s moet op zijn plek blijven.
        const auto hit = make (1, [] (double t) { t -= 0.5; return t < 0 ? 0.0 : 0.8 * std::exp (-t / 0.03) * std::sin (tau * 300 * t); });
        const auto shifted = run (hit, params (5), size);
        size_t top = 0;
        for (size_t i = 0; i < shifted.size(); ++i) if (std::abs (shifted[i]) > std::abs (shifted[top])) top = i;
        const double offset = ((double) top - size) / sr * 1000 - 500;
        check (std::abs (offset) < 10, "aanslag blijft op tijd (ms)", offset);

        // Knoppen wild bewegen.
        ShiftEngine e (size, sr);
        float peak = 0; bool finite = true;
        for (size_t i = 0; i < chord.size(); ++i)
        {
            float s = chord[i], dry;
            e.processSample (&s, &dry, 1, params (24 * std::sin (0.0007 * (double) i), (i / 3000) % 2 == 0, 12 * std::sin (0.0003 * (double) i)));
            finite = finite && std::isfinite (s);
            peak = std::max (peak, std::abs (s));
        }
        check (finite && peak < 3, "snel draaien aan de knoppen blijft binnen de perken", peak);

        float silent = 0;
        for (float v : run (Signal (48000, 0.0f), params (7, true, 5), size)) silent = std::max (silent, std::abs (v));
        check (silent < 1e-9f, "stilte blijft stil", silent);

        Signal r2 = chord;
        const auto begin = std::chrono::steady_clock::now();
        run (chord, params (7, true), size, &r2);
        const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count() / 2;
        std::printf ("      CPU stereo met formanten: %.1f%% van realtime\n", load * 100);
    }
    return failures == 0 ? 0 : 1;
}
