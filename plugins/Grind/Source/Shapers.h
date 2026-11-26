#pragma once

#include <algorithm>
#include <cmath>

/*
    Les 5 courbes de distorsion de GRIND. x a déjà reçu le gain de DRIVE.
    Toutes passent par 0 en 0 : le silence reste du silence (pas de souffle, pas de continu).
*/
namespace grind
{
enum ShaperType
{
    tube = 0, // tanh légèrement asymétrique : harmoniques paires, chaud
    clip,     // écrêtage dur : le carré du gabber
    fold,     // repli (wavefolder) : métallique, aigu qui chante
    rect,     // redressement mélangé : octave au-dessus, grain « rawstyle »
    crush,    // saturation douce + réduction de bits : sale, numérique
    numTypes
};

inline const char* typeName (int t) noexcept
{
    static const char* names[] = { "TUBE", "CLIP", "FOLD", "RECT", "CRUSH" };
    return t >= 0 && t < numTypes ? names[t] : "?";
}

/** Nombre de bits du mode CRUSH selon le drive (0..48 dB) : 16 bits à 0 dB, 3 bits à fond. */
inline float crushBits (float driveDb) noexcept { return std::clamp (16.0f - driveDb * 0.27f, 3.0f, 16.0f); }

inline float shape (int type, float x, float bits) noexcept
{
    switch (type)
    {
        case tube:
        {
            constexpr float bias = 0.25f;
            static const float offset = std::tanh (bias);
            static const float norm = 1.0f / (1.0f - offset); // crête à ~1 pour x grand positif
            return (std::tanh (x + bias) - offset) * norm * 0.8f;
        }
        case clip:
            return std::clamp (x, -1.0f, 1.0f);
        case fold:
            return std::sin (1.5707963f * x);
        case rect:
            return 0.55f * std::tanh (x) + 0.6f * std::tanh (std::abs (x)) * std::tanh (std::abs (x) * 3.0f);
        case crush:
        {
            const float q = std::exp2 (bits - 1.0f);
            return std::round (std::tanh (x) * q) / q;
        }
        default:
            return x;
    }
}
} // namespace grind
