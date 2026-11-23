#pragma once

#include <cmath>

namespace ravie::dsp
{
/**
    Filtre passe-bas résonant 4 pôles (ladder) en topologie "zero-delay feedback",
    avec saturation tanh sur l'entrée de la boucle de résonance.
    La saturation dompte la résonance et donne le grain "squelchy" de l'acid.
*/
class LadderFilter
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = (float) sampleRate;
        reset();
    }

    void reset() noexcept { s1 = s2 = s3 = s4 = 0.0f; }

    void setCutoff (float hz) noexcept
    {
        g = std::tan (3.14159265f * hz / fs);
        G = g / (1.0f + g);
    }

    /** k : 0 = pas de résonance, ~4 = auto-oscillation. */
    void setResonance (float newK) noexcept { k = newK; }

    float process (float x) noexcept
    {
        const float G2 = G * G;
        const float G3 = G2 * G;
        const float G4 = G3 * G;
        const float inv = 1.0f / (1.0f + g);

        // Estimation de la sortie (résolution de la boucle sans retard)
        const float S = (G3 * s1 + G2 * s2 + G * s3 + s4) * inv;
        const float y4estimate = (G4 * x + S) / (1.0f + k * G4);

        const float u = std::tanh (x - k * y4estimate);

        const float y1 = onePole (u, s1);
        const float y2 = onePole (y1, s2);
        const float y3 = onePole (y2, s3);
        const float y4 = onePole (y3, s4);

        // Compensation partielle de la perte de graves due à la résonance
        return y4 * (1.0f + 0.5f * k);
    }

private:
    float onePole (float in, float& s) const noexcept
    {
        const float v = (in - s) * G;
        const float y = v + s;
        s = y + v;
        return y;
    }

    float fs = 44100.0f;
    float g = 0.0f, G = 0.0f, k = 0.0f;
    float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;
};
} // namespace ravie::dsp
