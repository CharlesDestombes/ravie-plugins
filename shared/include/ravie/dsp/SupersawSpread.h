#pragma once

#include <algorithm>
#include <array>

namespace ravie::dsp
{
/**
    Répartition des dents de scie d'un supersaw, de -1 à +1 autour de la note.
    CLASSIC : écarts réguliers. Les battements entre scies ont tous des multiples de la même période :
    le son « tourne » de façon audible et se répète.
    JP : écarts irréguliers et légèrement dissymétriques, relevés sur le Roland JP-8000
    (scies à -0,1100 -0,0629 -0,0195 0 +0,0199 +0,0622 +0,1075). Rien ne retombe en phase : la nappe
    reste dense, trois scies serrées au centre gardent la note stable. L'écart total est celui de CLASSIC.
*/
enum class SawSpread { classic = 0, jp = 1 };

inline float jpSawPosition (int index, int count) noexcept
{
    static constexpr std::array<float, 3> three { -1.0f, 0.0f, 0.9766f };
    static constexpr std::array<float, 5> five { -1.0f, -0.3712f, 0.0f, 0.3480f, 0.9766f };
    static constexpr std::array<float, 7> seven { -1.0f, -0.5716f, -0.1774f, 0.0f, 0.1810f, 0.5650f, 0.9766f };
    static constexpr std::array<float, 9> nine { -1.0f, -0.7431f, -0.4627f, -0.1774f, 0.0f, 0.1810f, 0.4419f, 0.7193f, 0.9766f };
    const auto i = (size_t) std::clamp (index, 0, std::max (0, count - 1));
    switch (count)
    {
        case 3: return three[i];
        case 5: return five[i];
        case 7: return seven[i];
        case 9: return nine[i];
        default: return count > 1 ? 2.0f * (float) i / (float) (count - 1) - 1.0f : 0.0f;
    }
}
} // namespace ravie::dsp
