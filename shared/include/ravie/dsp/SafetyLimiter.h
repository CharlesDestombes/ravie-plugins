#pragma once

#include <algorithm>
#include <cmath>

namespace ravie::dsp
{
/**
    Limiteur de sécurité stéréo (lié) : transparent sous le seuil, il empêche
    les réinjections extrêmes de faire exploser le niveau. Attaque instantanée
    (aucun dépassement possible), relâchement doux.
*/
class SafetyLimiter
{
public:
    void prepare (double sampleRate, float thresholdGain = 0.9f, float releaseMs = 150.0f) noexcept
    {
        threshold = thresholdGain;
        release = std::exp (-1.0f / (releaseMs * 0.001f * (float) sampleRate));
        envelope = 0.0f;
    }

    void process (float& l, float& r) noexcept
    {
        const float peak = std::max (std::abs (l), std::abs (r));
        if (! std::isfinite (peak)) // jamais de NaN / inf vers l'hôte
        {
            l = r = 0.0f;
            envelope = 0.0f;
            return;
        }
        envelope = peak > envelope ? peak : envelope * release + peak * (1.0f - release);
        if (envelope > threshold)
        {
            const float gain = threshold / envelope;
            l *= gain;
            r *= gain;
        }
    }

private:
    float threshold = 0.9f, release = 0.999f, envelope = 0.0f;
};
} // namespace ravie::dsp
