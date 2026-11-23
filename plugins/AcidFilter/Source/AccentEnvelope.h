#pragma once

#include <algorithm>
#include <cmath>

namespace acidfilter
{
/**
    Enveloppe de filtre façon 303 :
    - déclenchée (séquenceur / MIDI) : saut à 1 puis décroissance exponentielle ;
      une note accentuée a un decay court et alimente le "sweep" d'accent,
      qui s'accumule quand les accents s'enchaînent ;
    - ou suiveur d'enveloppe (mode INPUT) : suit le niveau du signal entrant.
*/
class AccentEnvelope
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = (float) sampleRate;
        accentSmooth = 1.0f - std::exp (-1.0f / (0.03f * fs));
        followerAttack = 1.0f - std::exp (-1.0f / (0.003f * fs));
        cachedDecayMs = -1.0f;
        reset();
    }

    void reset() noexcept
    {
        env = accentCv = 0.0f;
        accented = false;
    }

    void setDecayMs (float ms) noexcept
    {
        if (std::abs (ms - cachedDecayMs) < 0.001f)
            return;
        cachedDecayMs = ms;
        coef = std::exp (-4.6f / (ms * 0.001f * fs));
        coefAccent = std::exp (-4.6f / (std::min (ms, 200.0f) * 0.001f * fs));
    }

    void setAccentAmount (float a) noexcept { accentAmount = a; }

    void trigger (bool accent) noexcept
    {
        env = 1.0f;
        accented = accent;
    }

    /** Mode déclenché : à appeler à chaque échantillon. */
    float tickTriggered() noexcept
    {
        env *= accented ? coefAccent : coef;
        const float target = accented ? accentAmount * env : 0.0f;
        accentCv += (target - accentCv) * accentSmooth;
        return env;
    }

    /** Mode suiveur : level = niveau d'entrée déjà mis à l'échelle (0..1). */
    float tickFollower (float level) noexcept
    {
        level = std::min (level, 1.0f);
        env += (level - env) * (level > env ? followerAttack : 1.0f - coef);
        accentCv += (0.0f - accentCv) * accentSmooth;
        return env;
    }

    float getEnvelope() const noexcept { return env; }
    float getAccentCv() const noexcept { return accentCv; }

private:
    float fs = 44100.0f;
    float env = 0.0f, accentCv = 0.0f, accentAmount = 0.5f;
    bool accented = false;
    float coef = 0.999f, coefAccent = 0.999f, cachedDecayMs = -1.0f;
    float accentSmooth = 0.001f, followerAttack = 0.01f;
};
} // namespace acidfilter
