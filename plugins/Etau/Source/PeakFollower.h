#pragma once

#include <ravie/dsp/Compressor.h>
#include <ravie/dsp/Svf.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace etau
{
/**
    SUIVEUR 303 : cherche la résonance d'une ligne acid entre 300 Hz et 5 kHz.

    Un banc de filtres au sixième d'octave mesure le son. Un pic est net s'il est le plus fort de la zone,
    6 dB au-dessus du reste (tout ce qui est à plus d'une demi-octave de lui), et 3 dB au-dessus de ses
    voisins à une demi-octave : la pente d'un son sans résonance ne passe donc pas pour un pic.
*/
class PeakFollower
{
public:
    static constexpr float lowestHz = 300.0f, highestHz = 5000.0f;

    void prepare (double sampleRate) noexcept
    {
        coef = 1.0f - ravie::dsp::smoothingCoef (0.015, sampleRate);
        for (int k = 0; k < numFilters; ++k)
            filters[(size_t) k].set (sampleRate, std::exp2 (logHz ((float) k)), 8.0);
        reset();
    }

    void reset() noexcept
    {
        for (auto& f : filters)
            f.reset();
        power = {};
    }

    void push (float x) noexcept
    {
        for (int k = 0; k < numFilters; ++k)
        {
            const float b = filters[(size_t) k].process (x).band;
            power[(size_t) k] += (b * b - power[(size_t) k]) * coef;
        }
    }

    /** Met à jour `log2Hz` avec la fréquence du pic. Renvoie false, sans y toucher, s'il n'y a pas de pic net. */
    bool findPeak (float& log2Hz) const noexcept
    {
        int best = half;
        for (int k = half; k < numFilters - half; ++k)
            if (power[(size_t) k] > power[(size_t) best])
                best = k;
        const float p = power[(size_t) best];
        if (p < 1.0e-8f || p < 2.0f * std::max (power[(size_t) (best - half)], power[(size_t) (best + half)]))
            return false;
        float rest = 0.0f;
        int count = 0;
        for (int k = 0; k < numFilters; ++k)
            if (std::abs (k - best) > half)
            {
                rest += power[(size_t) k];
                ++count;
            }
        if (p < 4.0f * rest / (float) count) // 6 dB
            return false;
        // Entre deux filtres : sommet de la parabole qui passe par les trois plus proches
        const auto dB = [this] (int k) { return 0.5f * ravie::dsp::gainToDb (power[(size_t) k]); };
        const float a = dB (best - 1), b = dB (best), c = dB (best + 1), bend = a - 2.0f * b + c;
        const float shift = bend < -1.0e-3f ? std::clamp (0.5f * (a - c) / bend, -0.5f, 0.5f) : 0.0f;
        log2Hz = std::clamp (logHz ((float) best + shift), std::log2 (lowestHz), std::log2 (highestHz));
        return true;
    }

private:
    static constexpr int half = 3;                                   // une demi-octave, en filtres
    static constexpr int numFilters = 25 + 2 * half;                 // 300 Hz à 4,8 kHz, plus une demi-octave de chaque côté
    static float logHz (float k) noexcept { return std::log2 (lowestHz) + (k - (float) half) / 6.0f; }

    std::array<ravie::dsp::Svf, (size_t) numFilters> filters;
    std::array<float, (size_t) numFilters> power {};
    float coef = 0.001f;
};
} // namespace etau
