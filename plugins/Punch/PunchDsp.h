#pragma once
#include <algorithm>
#include <cmath>

/** Transient shaper. Bevat geen JUCE-code, zodat hij los te testen is.

    Eén envelope volgt het niveau (stereo gekoppeld). Twee vertraagde kopieën
    daarvan geven aan waar we in het geluid zitten:
      - bij een aanslag loopt de traag stijgende kopie achter  -> attack
      - bij het uitsterven blijft de traag dalende kopie hangen -> sustain
    Het verschil is een verhouding in dB, dus het effect hangt niet af van het
    ingangsvolume en is nul bij een constante toon. */
class PunchDsp
{
public:
    struct Params
    {
        float attack = 0.0f;   // -1..1
        float sustain = 0.0f;  // -1..1
        float drive = 0.0f;    // 0..1
        float mix = 1.0f;      // 0..1
        float outputDb = 0.0f;
    };

    void prepare (double sampleRate)
    {
        releaseCoef  = coef (sampleRate, 0.030);
        slowRiseCoef = coef (sampleRate, 0.020);
        slowFallCoef = coef (sampleRate, 0.300);
        gainCoef     = coef (sampleRate, 0.0005);
        paramCoef    = coef (sampleRate, 0.020);
        reset();
    }

    void reset()
    {
        env = slowRise = slowFall = kFloor;
        gainDb = 0.0f;
        current = target;
    }

    void setParams (const Params& p) { target = p; }

    /** right mag nullptr zijn (mono). */
    void process (float* left, float* right, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            smoothParams();
            const float l = left[i];
            const float r = right != nullptr ? right[i] : l;

            const float level = std::max (std::abs (l), std::abs (r)) + kFloor;
            env      = std::max (level, env * releaseCoef);
            slowRise = env > slowRise ? env + (slowRise - env) * slowRiseCoef : env;
            slowFall = std::max (env, slowFall * slowFallCoef);

            const float attackDb  = std::min (toDb (env / slowRise), kMaxAttackDb);
            const float sustainDb = std::min (toDb (slowFall / env), kMaxSustainDb);
            const float wantedDb  = current.attack * attackDb + current.sustain * sustainDb;
            gainDb = wantedDb + (gainDb - wantedDb) * gainCoef;

            const float gain = fromDb (gainDb);
            const float out  = fromDb (current.outputDb);
            left[i] = out * (l + current.mix * (saturate (l * gain) - l));
            if (right != nullptr)
                right[i] = out * (r + current.mix * (saturate (r * gain) - r));
        }
    }

private:
    static constexpr float kFloor = 1.0e-5f; // -100 dB: ruis wordt niet opgepompt
    static constexpr float kMaxAttackDb = 15.0f;
    static constexpr float kMaxSustainDb = 24.0f;

    static float coef (double sr, double seconds) { return (float) std::exp (-1.0 / (sr * seconds)); }
    static float toDb (float x)   { return 20.0f * std::log10 (x); }
    static float fromDb (float x) { return std::pow (10.0f, x * 0.05f); }

    float saturate (float x) const
    {
        if (current.drive < 1.0e-4f)
            return x;
        const float g = 1.0f + 7.0f * current.drive;
        const float blend = std::min (1.0f, current.drive * 5.0f); // vloeiend vanaf 0
        return x + blend * (std::tanh (g * x) / std::tanh (g) - x);
    }

    void smoothParams()
    {
        const auto go = [this] (float& c, float t) { c = t + (c - t) * paramCoef; };
        go (current.attack, target.attack);
        go (current.sustain, target.sustain);
        go (current.drive, target.drive);
        go (current.mix, target.mix);
        go (current.outputDb, target.outputDb);
    }

    float releaseCoef = 0, slowRiseCoef = 0, slowFallCoef = 0, gainCoef = 0, paramCoef = 0;
    float env = kFloor, slowRise = kFloor, slowFall = kFloor, gainDb = 0;
    Params current, target;
};
