#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace ravie::dsp
{
/**
    Détecteur de coups de kick, pensé pour les kicks saturés à longue queue (gabber, hardstyle).

    Un simple seuil (déclenche au-dessus, se réarme 6 dB en dessous) ne voit qu'un seul coup quand
    la queue saturée d'un kick reste à fond jusqu'au kick suivant : le signal ne redescend jamais.
    Ici, le détecteur se réarme aussi quand le niveau crête (fenêtre glissante d'environ 5 ms) chute
    de 6 dB sous son niveau récent : c'est le creux que fait chaque nouveau kick dans le grave pendant
    son balayage de hauteur. Il redéclenche alors quand le niveau remonte d'au moins 9 dB au-dessus
    de ce creux (et au-dessus du seuil). Les creux des passages à zéro d'une basse (30 Hz et plus) ne
    sont ni assez longs ni assez profonds pour redéclencher.

    Le signal donné doit être le grave (passe-bas vers 150 Hz) : c'est là que ce creux existe.
*/
class KickDetector
{
public:
    void prepare (double sampleRate) noexcept
    {
        chunkLen = std::max (1, (int) std::lround (sampleRate * 0.001)); // morceaux de 1 ms, fenêtre de 5 ms
        slowRelease = std::exp (-1.0f / (0.15f * (float) sampleRate));
        holdoffLen = (int) (0.1 * sampleRate);
        reset();
    }

    void reset() noexcept
    {
        chunks.fill (0.0f);
        chunkPos = 0;
        chunkIndex = 0;
        current = 0.0f;
        slow = 0.0f;
        state = armedAbsolute;
        dip = 0.0f;
        holdoff = 0;
    }

    /** x = échantillon du signal de détection, threshold = seuil linéaire. Renvoie true sur un nouveau coup. */
    bool process (float x, float threshold) noexcept
    {
        current = std::max (current, std::abs (x));
        float fast = current;
        for (float c : chunks)
            fast = std::max (fast, c);
        if (++chunkPos >= chunkLen)
        {
            chunks[(size_t) chunkIndex] = current;
            chunkIndex = (chunkIndex + 1) % (int) chunks.size();
            chunkPos = 0;
            current = 0.0f;
        }
        slow = std::max (fast, slow * slowRelease);

        if (holdoff > 0)
            --holdoff;
        if (state == fired)
        {
            if (holdoff == 0)
            {
                if (fast < threshold * 0.5f)
                    state = armedAbsolute;
                else if (fast < slow * 0.5f)
                {
                    state = armedDip;
                    dip = fast;
                }
            }
            return false;
        }
        if (state == armedDip)
            dip = std::min (dip, fast);
        const float need = state == armedAbsolute ? threshold : std::max (threshold, dip * 2.8f);
        if (fast > need && holdoff == 0)
        {
            state = fired;
            holdoff = holdoffLen;
            return true;
        }
        return false;
    }

    /** Niveau crête récent (pour l'affichage). */
    float getLevel() const noexcept { return slow; }

private:
    enum State { fired, armedAbsolute, armedDip };
    std::array<float, 5> chunks {};
    int chunkLen = 48, chunkPos = 0, chunkIndex = 0, holdoff = 0, holdoffLen = 4800;
    float current = 0.0f, slow = 0.0f, slowRelease = 0.999f, dip = 0.0f;
    State state = armedAbsolute;
};
} // namespace ravie::dsp
