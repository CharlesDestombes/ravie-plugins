#pragma once

#include <algorithm>
#include <cmath>

namespace ravie::dsp
{
/**
    Filtre d'état « topology preserving » 12 dB/oct (passe-bas, passe-bande, passe-haut en même temps).
    Contrairement à un biquad, sa fréquence peut bouger à chaque échantillon sans claquer.
*/
class Svf
{
public:
    struct Out
    {
        float low, band, high; // band : gain 1 à la fréquence centrale
    };

    void reset() noexcept { s1 = s2 = 0.0f; }

    void set (double sampleRate, double hz, double q) noexcept
    {
        g = (float) std::tan (3.141592653589793 * std::clamp (hz, 5.0, sampleRate * 0.49) / sampleRate);
        k = (float) (1.0 / q);
        h = 1.0f / (1.0f + g * (g + k));
    }

    Out process (float x) noexcept
    {
        const float high = (x - (g + k) * s1 - s2) * h;
        const float v1 = g * high;
        const float band = v1 + s1;
        s1 = band + v1;
        const float v2 = g * band;
        const float low = v2 + s2;
        s2 = low + v2;
        return { low, k * band, high };
    }

private:
    float g = 0.1f, k = 1.414f, h = 0.8f, s1 = 0.0f, s2 = 0.0f;
};

/** Passe-haut 6 dB/oct (même structure), pour les plateaux aigus. */
class OnePoleHighpass
{
public:
    void reset() noexcept { s = 0.0f; }
    void set (double sampleRate, double hz) noexcept
    {
        const double g = std::tan (3.141592653589793 * std::clamp (hz, 1.0, sampleRate * 0.49) / sampleRate);
        G = (float) (g / (1.0 + g));
    }
    float process (float x) noexcept
    {
        const float v = (x - s) * G;
        const float low = v + s;
        s = low + v;
        return x - low;
    }

private:
    float G = 0.1f, s = 0.0f;
};
} // namespace ravie::dsp
