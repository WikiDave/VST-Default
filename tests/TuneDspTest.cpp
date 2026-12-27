#include "TuneDsp.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>

static int failures = 0;
static void check (bool ok, const char* name, double value)
{
    std::printf ("%s  %s (%.3f)\n", ok ? "OK  " : "FOUT", name, value);
    failures += ok ? 0 : 1;
}

using Signal = std::vector<float>;
static constexpr double tau = 6.283185307179586;
static double sr = 48000;
static int frame = 2048;

static double hz (double note) { return 440 * std::exp2 ((note - 69) / 12); }

// Stemachtige toon met boventonen; `note(t)` is de gezongen MIDI-noot.
static Signal sing (double seconds, const std::function<double (double)>& note)
{
    Signal x ((size_t) (seconds * sr));
    double phase = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double f = hz (note ((double) i / sr));
        phase += f / sr;
        double v = 0;
        for (int h = 1; h <= 20 && h * f < 0.45 * sr; ++h)
            v += (std::exp (-std::pow ((h * f - 600) / 400, 2)) + 0.4 / h) * std::sin (tau * h * phase);
        x[i] = (float) (0.15 * v);
    }
    return x;
}

static Signal run (Signal x, const TuneDsp::Params& p, Signal* right = nullptr)
{
    TuneDsp dsp (frame, sr);
    for (size_t i = 0; i < x.size(); ++i)
    {
        float s[2] = { x[i], right ? (*right)[i] : 0.0f }, dry[2];
        dsp.processSample (s, dry, right ? 2 : 1, p);
        x[i] = s[0];
        if (right) (*right)[i] = s[1];
    }
    return x;
}

// Toonhoogteverloop (MIDI-noot) vanaf tijdstip `from`.
static std::vector<double> track (const Signal& x, double from)
{
    PitchDetector d (frame, sr);
    std::vector<double> notes;
    for (size_t s = (size_t) (from * sr); s + (size_t) frame < x.size(); s += (size_t) frame / 8)
    {
        const float f = d.detect ([&] (int i) { return x[s + (size_t) i]; });
        notes.push_back (f > 0 ? 69 + 12 * std::log2 (f / 440) : 0);
    }
    return notes;
}

static double furthest (const std::vector<double>& notes, double from)
{
    double worst = 0;
    for (double n : notes) worst = std::max (worst, std::abs (n - from));
    return worst;
}

// Argument: samplerate, zodat de tests per samplerate tegelijk kunnen draaien.
int main (int argc, char** argv)
{
    const std::vector<double> rates = argc > 1 ? std::vector<double> { std::atof (argv[1]) }
                                               : std::vector<double> { 44100.0, 48000.0, 96000.0 };
    for (double rate : rates)
    {
        sr = rate;
        frame = rate > 50000 ? 4096 : 2048;
        std::printf ("-- %.0f Hz\n", rate);

        double worst = 0;
        for (double n = 40; n <= 81; n += 1.37)
            worst = std::max (worst, furthest (track (sing (0.4, [n] (double) { return n; }), 0.05), n));
        check (worst < 0.05, "toonherkenning E2 t/m A5, grootste fout in halve tonen", worst);

        std::mt19937 random (1);
        std::normal_distribution<float> normal (0, 0.1f);
        Signal noise ((size_t) sr);
        for (auto& v : noise) v = normal (random);
        check (furthest (track (noise, 0), 0) == 0, "ruis is geen toon", furthest (track (noise, 0), 0));

        TuneDsp::Params robot; robot.speedMs = 0;
        for (double n : { 40.3, 45.35, 57.3, 69.3, 80.7 })
        {
            const auto y = run (sing (1.5, [n] (double) { return n; }), robot);
            const double off = furthest (track (y, 0.5), std::round (n));
            std::printf ("   noot %.2f: ", n);
            check (off < 0.05, "vals gezongen wordt zuiver, fout", off);
        }

        // Bij het lage register mag het volume niet gaan zweven.
        const auto low = run (sing (2, [] (double) { return 40.4; }), robot);
        double lo = 1e9, hi = 0;
        for (size_t s = low.size() / 2; s + (size_t) (sr * 0.05) < low.size(); s += (size_t) (sr * 0.05))
        {
            double e = 0;
            for (size_t i = 0; i < (size_t) (sr * 0.05); ++i) e += low[s + i] * low[s + i];
            lo = std::min (lo, e); hi = std::max (hi, e);
        }
        check (10 * std::log10 (hi / lo) < 1.5, "lage stem houdt stabiel volume (dB verschil)", 10 * std::log10 (hi / lo));

        TuneDsp::Params major = robot; major.notes = scales::mask (1, 0);
        check (furthest (track (run (sing (1.5, [] (double) { return 61.3; }), major), 0.5), 62) < 0.05, "C majeur: Cis+30 gaat naar D", 0);
        check (scales::mask (1, 7) == scales::mask (2, 4) && scales::mask (1, 0) == scales::mask (2, 9), "G majeur = E mineur, C majeur = A mineur", 0);

        TuneDsp::Params half = robot; half.amount = 0.5f;
        check (furthest (track (run (sing (1.5, [] (double) { return 60.4; }), half), 0.5), 60.2) < 0.05, "Amount 50% corrigeert half", 0);
        TuneDsp::Params fine = robot; fine.fine = 0.2f;
        check (furthest (track (run (sing (1.5, [] (double) { return 60.0; }), fine), 0.5), 60.2) < 0.05, "Fine verschuift de stemming", 0);

        const auto vibrato = sing (2, [] (double t) { return 60 + 0.35 * std::sin (tau * 5.5 * t); });
        TuneDsp::Params slow; slow.speedMs = 300;
        const double flat = furthest (track (run (vibrato, robot), 0.5), 60), natural = furthest (track (run (vibrato, slow), 0.5), 60);
        check (flat < 0.12, "Speed 0 strijkt vibrato glad", flat);
        check (natural > 0.25, "Speed 300 laat vibrato leven", natural);

        // Glijden over een octaaf moet een trapje worden.
        const auto steps = track (run (sing (4, [] (double t) { return 57 + 3 * t; }), robot), 0.3);
        int onNote = 0;
        for (double n : steps) onNote += std::abs (n - std::round (n)) < 0.1;
        check (onNote > 0.8 * (double) steps.size(), "glijtoon wordt trapje, deel op een noot", (double) onNote / (double) steps.size());

        // Zuiver gezongen: er mag niets veranderen.
        TuneDsp::Params off; off.amount = 0;
        const auto x = sing (1, [] (double t) { return 60 + t; });
        const auto same = run (x, off);
        double error = 0;
        for (size_t i = (size_t) frame * 2; i < x.size(); ++i) error = std::max (error, (double) std::abs (same[i] - x[i - (size_t) frame]));
        check (error < 1e-3, "Amount 0 is gelijk aan het origineel", error);

        const auto none = run (x, [&] { auto p = robot; p.notes = 0; return p; }());
        check (std::isfinite (none.back()), "geen noten gekozen: blijft werken", none.back());
        float silent = 0;
        for (float v : run (Signal ((size_t) sr, 0.0f), robot)) silent = std::max (silent, std::abs (v));
        check (silent < 1e-9f, "stilte blijft stil", silent);

        Signal right = x;
        const auto begin = std::chrono::steady_clock::now();
        run (x, robot, &right);
        std::printf ("      CPU stereo: %.1f%% van realtime\n", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count());
    }
    return failures == 0 ? 0 : 1;
}
