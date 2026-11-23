#pragma once

#include <cmath>

namespace ravie::dsp
{
/** Biquad (formules RBJ), forme directe transposée II. */
class Biquad
{
public:
    void reset() noexcept { z1 = z2 = 0.0f; }

    void setPeak (double fs, double hz, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.141592653589793 * clampHz (hz, fs) / fs;
        const double alpha = std::sin (w) / (2.0 * q);
        const double c = std::cos (w);
        set (1.0 + alpha * A, -2.0 * c, 1.0 - alpha * A, 1.0 + alpha / A, -2.0 * c, 1.0 - alpha / A);
    }

    void setLowpass (double fs, double hz, double q) noexcept
    {
        const double w = 2.0 * 3.141592653589793 * clampHz (hz, fs) / fs;
        const double alpha = std::sin (w) / (2.0 * q);
        const double c = std::cos (w);
        set ((1.0 - c) * 0.5, 1.0 - c, (1.0 - c) * 0.5, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }

    void setHighpass (double fs, double hz, double q) noexcept
    {
        const double w = 2.0 * 3.141592653589793 * clampHz (hz, fs) / fs;
        const double alpha = std::sin (w) / (2.0 * q);
        const double c = std::cos (w);
        set ((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }

    float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

private:
    static double clampHz (double hz, double fs) noexcept { return hz < 10.0 ? 10.0 : (hz > fs * 0.49 ? fs * 0.49 : hz); }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        b0 = (float) (nb0 / na0);
        b1 = (float) (nb1 / na0);
        b2 = (float) (nb2 / na0);
        a1 = (float) (na1 / na0);
        a2 = (float) (na2 / na0);
    }

    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;
};
} // namespace ravie::dsp
