#pragma once

#include "LevelMeter.h"

namespace ravie::dsp
{
/**
    Dernier étage commun à ETAU et LARYNX : choisit ce qu'on entend, avec des fondus de 10 ms.
    - normal     : le son traité ;
    - Différence : ce que le plugin a retiré ou ajouté (son d'origine aligné - son traité) ;
    - Bypass     : le son d'origine, remis au même volume perçu que le son traité.
*/
class CompareStage
{
public:
    void prepare (double sampleRate, bool bypassed, bool difference) noexcept
    {
        matcher.prepare (sampleRate);
        step = 1.0f / (0.01f * (float) sampleRate);
        gainCoef = 1.0f - (float) std::exp (-1.0 / (0.05 * sampleRate));
        bypassMix = bypassed ? 1.0f : 0.0f;
        diffMix = difference ? 1.0f : 0.0f;
        gain = 1.0f;
        started = false;
        counter = 0;
    }

    void setModes (bool bypassed, bool difference, bool freezeMatching) noexcept
    {
        bypassTarget = bypassed ? 1.0f : 0.0f;
        diffTarget = difference ? 1.0f : 0.0f;
        frozen = freezeMatching;
    }

    /**
        original : entrée du plugin (retardée de sa latence) ; aligned : la même en phase avec le son traité ;
        out : le son traité (sortie comprise), remplacé par ce qu'on doit entendre. diffGain : gain de Sortie,
        pour que la différence soit au niveau où on l'entend dans le mix.
    */
    void process (float origL, float origR, float alignedL, float alignedR, float diffGain, float& outL, float& outR) noexcept
    {
        matcher.process (origL, origR, outL, outR, frozen);
        if (--counter <= 0)
        {
            counter = 32;
            targetGain = matcher.matchGain();
            if (! started && targetGain != 1.0f)
            {
                gain = targetGain; // première mesure : pas de glissement depuis 1
                started = true;
            }
        }
        gain += (targetGain - gain) * gainCoef;
        advance (diffMix, diffTarget);
        advance (bypassMix, bypassTarget);
        if (diffMix > 0.0f)
        {
            outL += ((alignedL * diffGain - outL) - outL) * diffMix;
            outR += ((alignedR * diffGain - outR) - outR) * diffMix;
        }
        if (bypassMix > 0.0f)
        {
            outL += (origL * gain - outL) * bypassMix;
            outR += (origR * gain - outR) * bypassMix;
        }
    }

    float currentMatchGain() const noexcept { return gain; }

private:
    void advance (float& v, float target) const noexcept
    {
        v = v < target ? std::min (target, v + step) : std::max (target, v - step);
    }

    LoudnessMatcher matcher;
    float step = 0.002f, gainCoef = 0.001f, gain = 1.0f, targetGain = 1.0f;
    float bypassMix = 0.0f, diffMix = 0.0f, bypassTarget = 0.0f, diffTarget = 0.0f;
    bool frozen = false, started = false;
    int counter = 0;
};
} // namespace ravie::dsp
