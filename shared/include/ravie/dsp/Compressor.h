#pragma once

#include <algorithm>
#include <cmath>

/*
    Moteur de compression commun (ETAU, puis Level et De-ess de LARYNX).
    Il ne touche pas au son : on lui donne un niveau de détection en dB, il rend une réduction en dB
    (positive). Chaque plugin choisit ce qu'il écoute et ce qu'il baisse.
*/
namespace ravie::dsp
{
/** Conversions rapides à écrire, sûres pour 0. */
inline float gainToDb (float g) noexcept { return g > 1.0e-6f ? 20.0f * std::log10 (g) : -120.0f; }
inline float dbToGain (float db) noexcept { return std::exp (db * 0.11512925464970229f); }

/** Coefficient d'un lissage exponentiel de constante de temps `seconds` (0 = instantané). */
inline float smoothingCoef (double seconds, double sampleRate) noexcept
{
    return seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * sampleRate));
}

class Compressor
{
public:
    /**
        Réduction voulue (dB, >= 0) pour un niveau donné, limitée à maxReduction.
        La limite est appliquée ici, avant le lissage : la réduction lissée ne peut donc jamais la dépasser.
    */
    static float staticReduction (float levelDb, float threshold, float ratio, float maxReduction, float knee = 0.0f) noexcept
    {
        const float slope = 1.0f - 1.0f / std::max (1.0f, ratio);
        const float over = levelDb - threshold;
        float r;
        if (knee > 0.0f && 2.0f * std::abs (over) <= knee)
        {
            const float x = over + 0.5f * knee;
            r = slope * x * x / (2.0f * knee);
        }
        else
            r = over > 0.0f ? slope * over : 0.0f;
        return std::min (r, maxReduction);
    }

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset() noexcept { hold = smooth = 0.0f; }

    /**
        Attaque et retour : temps pour faire 90 % du chemin. Un retour de 150 ms (ou d'une noire) veut
        donc dire que le son est pratiquement remonté au bout de 150 ms (ou d'une noire).
    */
    void setTimes (float attackMs, float releaseMs) noexcept
    {
        if (attackMs != lastAttack)
            attackCoef = smoothingCoef (attackMs * 0.001 / ln10, sampleRate);
        if (releaseMs != lastRelease)
            releaseCoef = smoothingCoef (releaseMs * 0.001 / ln10, sampleRate);
        lastAttack = attackMs;
        lastRelease = releaseMs;
    }

    /** Lisse la réduction voulue (dB, >= 0) : crête avec retour, puis attaque. */
    float process (float target) noexcept
    {
        hold = std::max (target, releaseCoef * hold + (1.0f - releaseCoef) * target);
        smooth = attackCoef * smooth + (1.0f - attackCoef) * hold;
        return smooth;
    }

    float currentReduction() const noexcept { return smooth; }

private:
    static constexpr double ln10 = 2.302585092994046;
    double sampleRate = 44100.0;
    float attackCoef = 0.0f, releaseCoef = 0.0f, lastAttack = -1.0f, lastRelease = -1.0f;
    float hold = 0.0f, smooth = 0.0f;
};

/** Suiveur d'enveloppe crête simple (attaque / retour en constantes de temps). */
class EnvelopeFollower
{
public:
    void prepare (double sampleRate, double attackSeconds, double releaseSeconds) noexcept
    {
        attack = 1.0f - smoothingCoef (attackSeconds, sampleRate);
        release = 1.0f - smoothingCoef (releaseSeconds, sampleRate);
        value = 0.0f;
    }
    void reset() noexcept { value = 0.0f; }
    float process (float level) noexcept
    {
        value += (level - value) * (level > value ? attack : release);
        return value;
    }

private:
    float attack = 1.0f, release = 1.0f, value = 0.0f;
};
} // namespace ravie::dsp
