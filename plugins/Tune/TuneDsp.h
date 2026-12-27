#pragma once
#include "PitchDetector.h"
#include "ShiftEngine.h"

/** Toonladders als masker van 12 bits: bit 0 = C, bit 11 = B. */
namespace scales
{
static constexpr const char* names[] = { "Chromatic", "Major", "Minor", "Harmonic minor",
                                         "Major pentatonic", "Minor pentatonic", "Blues", "Custom" };
static constexpr int custom = 7;

inline int mask (int scale, int key)
{
    static constexpr int fromC[] = { 0xfff, 0xab5, 0x5ad, 0x9ad, 0x295, 0x4a9, 0x4e9 };
    const int m = fromC[scale];
    return ((m << key) | (m >> (12 - key))) & 0xfff;
}
}

/** Autotune: meet de toonhoogte, kiest de dichtstbijzijnde toegestane noot en verschuift ernaartoe.
    Meting en verschuiving kijken naar hetzelfde stuk geluid, dus de correctie loopt niet achter. */
class TuneDsp
{
public:
    struct Params
    {
        int notes = 0xfff;       // toegestane noten
        float speedMs = 20.0f;   // tijd om naar de noot te glijden; 0 = robot
        float amount = 1.0f;     // 0..1
        float fine = 0.0f;       // stemming in halve tonen
        float formantRatio = 1.0f;
    };

    TuneDsp (int frameSize, double rate)
        : size (frameSize), sampleRate (rate), engine (frameSize, rate), detector (frameSize, rate),
          history ((size_t) frameSize)
    {
    }

    int latency() const { return engine.latency(); }
    int hopSize() const { return engine.hopSize(); }

    void reset()
    {
        engine.reset();
        std::fill (history.begin(), history.end(), 0.0f);
        position = count = 0;
        correction = detected = 0.0f;
        targetNote = kNone;
    }

    /** Geeft true als er een nieuwe meting is. */
    bool processSample (float* samples, float* dry, int numChannels, const Params& p)
    {
        history[(size_t) position] = numChannels > 1 ? 0.5f * (samples[0] + samples[1]) : samples[0];
        position = (position + 1) % size;

        const bool measured = ++count == engine.hopSize(); // gelijk met het frame van de engine
        if (measured)
        {
            count = 0;
            update (p);
        }
        engine.processSample (samples, dry, numChannels, { std::exp2 (correction / 12.0f), p.formantRatio, true });
        return measured;
    }

    /** Gemeten noot als MIDI-nummer met decimalen, 0 = geen toon. */
    float detectedNote() const { return detected; }
    float correctedNote() const { return detected > 0.0f ? detected + correction : 0.0f; }

private:
    static constexpr int kNone = -1000;

    void update (const Params& p)
    {
        const float hz = detector.detect ([this] (int i) { return history[(size_t) ((position + i) % size)]; });
        const float seconds = (float) (engine.hopSize() / sampleRate);

        if (hz <= 0.0f)
        {
            // Medeklinker of stilte: laat de correctie rustig los.
            detected = 0.0f;
            targetNote = kNone;
            correction *= std::exp (-seconds / 0.05f);
            return;
        }

        detected = 69.0f + 12.0f * std::log2 (hz / 440.0f);
        const float sung = detected - p.fine;
        targetNote = chooseNote (sung, p.notes);
        const float wanted = targetNote == kNone ? 0.0f : ((float) targetNote - sung) * p.amount;
        const float keep = p.speedMs > 0.0f ? std::exp (-seconds * 1000.0f / p.speedMs) : 0.0f;
        correction = wanted + (correction - wanted) * keep;
    }

    int chooseNote (float sung, int notes) const
    {
        const auto allowed = [notes] (int n) { return ((notes >> (((n % 12) + 12) % 12)) & 1) != 0; };
        const int middle = (int) std::lround (sung);
        int best = kNone;
        for (int n = middle - 12; n <= middle + 12; ++n)
            if (allowed (n) && (best == kNone || std::abs ((float) n - sung) < std::abs ((float) best - sung)))
                best = n;

        // Blijf bij de huidige noot zolang de stem op de grens zweeft.
        if (targetNote != kNone && allowed (targetNote)
            && std::abs ((float) targetNote - sung) < std::abs ((float) best - sung) + 0.2f)
            return targetNote;
        return best;
    }

    const int size;
    const double sampleRate;
    ShiftEngine engine;
    PitchDetector detector;
    std::vector<float> history;
    int position = 0, count = 0, targetNote = kNone;
    float correction = 0.0f, detected = 0.0f;
};
