#include "PunchDsp.h"
#include <cstdio>
#include <vector>

static int failures = 0;
static void check (bool ok, const char* name, double value)
{
    std::printf ("%s  %s (%.3f)\n", ok ? "OK  " : "FOUT", name, value);
    failures += ok ? 0 : 1;
}

static constexpr double pi = 3.14159265358979;

// Drumachtige klap na 100 ms stilte, met uitstervende staart.
static std::vector<float> hit (double sr, float amp = 0.25f)
{
    std::vector<float> x ((size_t) sr);
    for (size_t i = (size_t) (sr * 0.1); i < x.size(); ++i)
    {
        const double t = (double) i / sr - 0.1;
        x[i] = amp * (float) (std::exp (-t / 0.12) * std::sin (2 * pi * 200 * t));
    }
    return x;
}

static std::vector<float> run (std::vector<float> x, PunchDsp::Params p, double sr)
{
    PunchDsp dsp;
    dsp.setParams (p);
    dsp.prepare (sr);
    dsp.process (x.data(), nullptr, (int) x.size());
    return x;
}

// Niveauverschil in dB tussen b en a, binnen een tijdvenster.
static double change (const std::vector<float>& a, const std::vector<float>& b, double sr, double t0, double t1)
{
    double ea = 0, eb = 0;
    for (auto i = (size_t) (t0 * sr); i < (size_t) (t1 * sr); ++i) { ea += a[i] * a[i]; eb += b[i] * b[i]; }
    return 10 * std::log10 (eb / ea);
}

int main()
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        std::printf ("-- %.0f Hz\n", sr);
        const auto x = hit (sr);
        const auto onset = [&] (const auto& y) { return change (x, y, sr, 0.100, 0.110); };
        const auto tail  = [&] (const auto& y) { return change (x, y, sr, 0.350, 0.500); };

        double diff = 0;
        const auto neutral = run (x, {}, sr);
        for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, (double) std::abs (neutral[i] - x[i]));
        check (diff < 1e-6, "neutraal verandert niets", diff);

        const auto up = run (x, { 1, 0, 0, 1, 0 }, sr), down = run (x, { -1, 0, 0, 1, 0 }, sr);
        check (onset (up) > 6, "attack + versterkt de aanslag", onset (up));
        check (onset (down) < -6, "attack - verzacht de aanslag", onset (down));
        check (std::abs (tail (up)) < 1, "attack laat de staart met rust", tail (up));

        const auto longer = run (x, { 0, 1, 0, 1, 0 }, sr), shorter = run (x, { 0, -1, 0, 1, 0 }, sr);
        check (tail (longer) > 6, "sustain + verlengt de staart", tail (longer));
        check (tail (shorter) < -6, "sustain - verkort de staart", tail (shorter));
        check (std::abs (onset (longer)) < 1, "sustain laat de aanslag met rust", onset (longer));

        const auto quiet = hit (sr, 0.025f);
        const double q = change (quiet, run (quiet, { 1, 0, 0, 1, 0 }, sr), sr, 0.100, 0.110);
        check (std::abs (q - onset (up)) < 0.5, "effect hangt niet af van volume", q - onset (up));

        std::vector<float> tone ((size_t) sr);
        for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * (float) std::sin (2 * pi * 100 * (double) i / sr);
        const double steady = change (tone, run (tone, { 1, 1, 0, 1, 0 }, sr), sr, 0.5, 0.9);
        check (std::abs (steady) < 1.5, "constante toon blijft vrijwel gelijk", steady);

        bool finite = true;
        for (float v : run (hit (sr, 4.0f), { 1, 1, 1, 1, 12 }, sr)) finite = finite && std::isfinite (v);
        for (float v : run (std::vector<float> (1000, 0.0f), { 1, 1, 1, 1, 12 }, sr)) finite = finite && v == 0.0f;
        check (finite, "extreme standen: geen NaN, stilte blijft stil", finite);
    }
    return failures == 0 ? 0 : 1;
}
