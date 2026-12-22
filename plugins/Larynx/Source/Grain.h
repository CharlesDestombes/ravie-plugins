#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace larynx
{
enum Grain { warm = 0, crunch, gabber, numGrains };

/** Les trois courbes de saturation. x a déjà reçu le drive ; elles passent toutes par 0. */
inline float saturate (int grain, float x) noexcept
{
    switch (grain)
    {
        case warm: // tanh légèrement asymétrique : arrondit, harmoniques paires
        {
            constexpr float bias = 0.2f, offset = 0.19737532f, slope = 0.96104298f; // tanh (0,2) et sa pente
            return (std::tanh (x + bias) - offset) / slope;
        }
        case crunch: // coude plus franc, symétrique : les consonnes et le haut-médium ressortent
        {
            const float a = std::abs (x);
            return x / std::sqrt (std::sqrt (1.0f + a * a * a * a));
        }
        default: // écrêtage dur avec un repli : plus rien ne dépasse
        {
            const float c = std::clamp (2.0f * x, -1.0f, 1.0f);
            return c - 0.22f * std::sin (3.14159265f * c);
        }
    }
}

/**
    Compensation de volume : pour une voix d'un niveau donné et un drive donné, de combien la courbe
    change le volume moyen. Calculé une fois pour une répartition d'amplitudes de type voix (Laplace) :
    la compensation suit donc le drive instantanément, sans poursuivre le son ni défaire l'écrasement.
*/
class GrainLoudness
{
public:
    static const GrainLoudness& get()
    {
        static const GrainLoudness table;
        return table;
    }

    /** Volume efficace en sortie (linéaire) pour un volume efficace `drivenRms` après drive. */
    float outputRms (int grain, float drivenRms) const noexcept
    {
        if (! (drivenRms > 1.0e-5f)) // silence, ou valeur invalide venue d'une entrée cassée
            return ratio[(size_t) grain][0] * 1.0e-5f;
        const float db = 20.0f * std::log10 (drivenRms);
        const float pos = std::clamp ((db - lowestDb) / stepDb, 0.0f, (float) size - 1.001f);
        const int i = (int) pos;
        const auto& t = ratio[(size_t) grain];
        const float r = t[(size_t) i] + (t[(size_t) i + 1] - t[(size_t) i]) * (pos - (float) i);
        return r * drivenRms;
    }

private:
    GrainLoudness()
    {
        constexpr int points = 400;
        for (int g = 0; g < numGrains; ++g)
            for (int i = 0; i < size; ++i)
            {
                const double rms = std::pow (10.0, (lowestDb + stepDb * (float) i) / 20.0);
                double e = 0.0, mean = 0.0;
                for (int k = 0; k < points; ++k)
                {
                    const double u = (k + 0.5) / points; // quantiles de |x|, loi de Laplace
                    const double x = -std::log (1.0 - u) * rms / std::sqrt (2.0);
                    for (double s : { -1.0, 1.0 })
                    {
                        const double y = saturate (g, (float) (s * x));
                        e += y * y;
                        mean += y;
                    }
                }
                e /= 2.0 * points;
                mean /= 2.0 * points;
                ratio[(size_t) g][(size_t) i] = (float) (std::sqrt (std::max (1.0e-20, e - mean * mean)) / rms);
            }
    }

    static constexpr int size = 101;
    static constexpr float lowestDb = -60.0f, stepDb = 1.0f;
    std::array<std::array<float, size>, numGrains> ratio {};
};
} // namespace larynx
