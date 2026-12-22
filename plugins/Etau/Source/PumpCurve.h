#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace etau
{
/**
    La courbe de la POMPE INTERNE : quatre points sur un tour (x = position 0..1, y = part de la Réduction
    max 0..1), reliés par des droites. Avant le premier et après le dernier, la hauteur est tenue.
*/
struct PumpCurve
{
    static constexpr int numPoints = 4;
    struct Point
    {
        float x, y;
    };
    static constexpr std::array<Point, numPoints> defaults { { { 0.0f, 1.0f }, { 0.12f, 1.0f }, { 0.45f, 0.35f }, { 0.85f, 0.0f } } };
    static constexpr double beats[] = { 0.25, 0.5, 1.0, 2.0, 4.0 }; // 1/16, 1/8, 1/4, 1/2, 1/1
    static constexpr int numRates = 5, defaultRate = 2;

    std::array<Point, numPoints> points = defaults;

    /** À appeler après avoir changé les points : un point ne passe jamais devant le précédent. */
    void sort() noexcept
    {
        for (size_t i = 1; i < points.size(); ++i)
            points[i].x = std::max (points[i].x, points[i - 1].x);
    }

    float at (float phase) const noexcept
    {
        if (phase <= points.front().x)
            return points.front().y;
        for (size_t i = 1; i < points.size(); ++i)
            if (phase < points[i].x)
            {
                const auto &a = points[i - 1], &b = points[i];
                return a.y + (b.y - a.y) * (phase - a.x) / (b.x - a.x);
            }
        return points.back().y;
    }

    /** Position dans le tour (0..1) à partir de la position du morceau : calée après un saut ou un changement de tempo. */
    static double phaseAt (double ppq, int rate) noexcept
    {
        const double turns = ppq / beats[std::clamp (rate, 0, numRates - 1)];
        return turns - std::floor (turns);
    }
};
} // namespace etau
