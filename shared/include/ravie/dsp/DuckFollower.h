#pragma once

#include <algorithm>
#include <cmath>

namespace ravie::dsp
{
/**
    Suiveur de ducking : dit de combien (0..1) creuser un effet selon le niveau d'un signal (le son
    sec ou le kick en sidechain).

    Le creusement se mesure par rapport au niveau crête récent du signal, pas en dBFS absolus :
    plein creusement quand le signal est à sa crête, plus rien quand il est retombé de RANGE dB
    (12 dB). Avec un seuil absolu, un kick fort gardait l'enveloppe au-dessus du seuil entre deux
    coups et l'effet restait creusé en permanence au lieu de respirer ; et le résultat dépendait
    du fader du kick. En dessous de -60 dBFS (silence), rien n'est creusé.
*/
class DuckFollower
{
public:
    void prepare (double sampleRate, float attackSeconds, float releaseSeconds) noexcept
    {
        attack = 1.0f - std::exp (-1.0f / (attackSeconds * (float) sampleRate));
        release = 1.0f - std::exp (-1.0f / (releaseSeconds * (float) sampleRate));
        peakRelease = std::exp (-1.0f / (2.0f * (float) sampleRate)); // la crête de référence oublie en ~2 s
        reset();
    }

    void reset() noexcept { env = peak = 0.0f; }

    /** level = niveau crête de l'échantillon (>= 0). Renvoie la part de creusement 0..1. */
    float process (float level) noexcept
    {
        env += (level - env) * (level > env ? attack : release);
        peak = std::max (env, peak * peakRelease);
        if (env < 1.0e-3f)
            return 0.0f;
        const float belowPeakDb = 20.0f * std::log10 (peak / env);
        return std::clamp (1.0f - belowPeakDb / rangeDb, 0.0f, 1.0f);
    }

    static constexpr float rangeDb = 12.0f;

private:
    float env = 0.0f, peak = 0.0f, attack = 0.1f, release = 0.001f, peakRelease = 0.9999f;
};
} // namespace ravie::dsp
