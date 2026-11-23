#pragma once

#include <cmath>

namespace ravie::dsp
{
/**
    Filtre passe-bas 4 pôles "diode ladder" (topologie de la TB-303), en ZDF / TPT.
    Modèle de Zavalishin, coefficients d'après la note de W. Pirkle.

    Contrairement au ladder à transistors, les 4 étages sont couplés entre eux :
    la résonance est plus "piquante", tombe un peu sous la fréquence de coupure,
    et les graves s'amincissent quand elle monte — le son acid.

    - k : 0 → ~17 (auto-oscillation vers 17)
    - saturation : "dureté" de la tanh placée dans la boucle (0 = linéaire, 1 = douce, 8 = dure).
      Normalisée : n'agit que sur les signaux forts, pas sur la résonance.
*/
class DiodeLadderFilter
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = (float) sampleRate;
        reset();
        setCutoff (1000.0f);
    }

    void reset() noexcept
    {
        for (auto& s : stages)
            s.z = 0.0f;
    }

    void setCutoff (float hz) noexcept
    {
        const float g = std::tan (3.14159265f * hz / fs);

        const float G4 = 0.5f * g / (1.0f + g);
        const float G3 = 0.5f * g / (1.0f + g - 0.5f * g * G4);
        const float G2 = 0.5f * g / (1.0f + g - 0.5f * g * G3);
        const float G1 = g / (1.0f + g - g * G2);

        gamma = G4 * G3 * G2 * G1;
        sg[0] = G4 * G3 * G2;
        sg[1] = G4 * G3;
        sg[2] = G4;
        sg[3] = 1.0f;

        const float alpha = g / (1.0f + g);
        for (auto& s : stages)
            s.alpha = alpha;

        stages[0].beta = 1.0f / (1.0f + g - g * G2);
        stages[1].beta = 1.0f / (1.0f + g - 0.5f * g * G3);
        stages[2].beta = 1.0f / (1.0f + g - 0.5f * g * G4);
        stages[3].beta = 1.0f / (1.0f + g);

        stages[0].gamma = 1.0f + G1 * G2;
        stages[1].gamma = 1.0f + G2 * G3;
        stages[2].gamma = 1.0f + G3 * G4;
        stages[3].gamma = 1.0f;

        stages[0].delta = g;
        stages[1].delta = 0.5f * g;
        stages[2].delta = 0.5f * g;
        stages[3].delta = 0.0f;

        stages[0].epsilon = G2;
        stages[1].epsilon = G3;
        stages[2].epsilon = G4;
        stages[3].epsilon = 0.0f;

        stages[0].a0 = 1.0f;
        stages[1].a0 = stages[2].a0 = stages[3].a0 = 0.5f;
    }

    void setResonance (float newK) noexcept { k = newK; }
    void setSaturation (float amount) noexcept { saturation = amount; }

    float process (float x) noexcept
    {
        stages[3].feedback = 0.0f;
        stages[2].feedback = stages[3].feedbackOutput();
        stages[1].feedback = stages[2].feedbackOutput();
        stages[0].feedback = stages[1].feedbackOutput();

        const float sigma = sg[0] * stages[0].feedbackOutput() + sg[1] * stages[1].feedbackOutput()
                          + sg[2] * stages[2].feedbackOutput() + sg[3] * stages[3].feedbackOutput();

        float u = (x - k * sigma) / (1.0f + k * gamma);
        // tanh normalisée : gain petit-signal = 1, donc le drive ne change pas la résonance
        if (saturation > 0.0f)
            u = std::tanh (saturation * u) / saturation;

        return stages[3].tick (stages[2].tick (stages[1].tick (stages[0].tick (u))));
    }

private:
    struct Stage
    {
        float alpha = 0, beta = 0, gamma = 1, delta = 0, epsilon = 0, a0 = 1;
        float feedback = 0, z = 0;

        float feedbackOutput() const noexcept { return beta * (z + feedback * delta); }

        float tick (float x) noexcept
        {
            x = x * gamma + feedback + epsilon * feedbackOutput();
            const float v = (a0 * x - z) * alpha;
            const float lp = v + z;
            z = v + lp;
            return lp;
        }
    };

    Stage stages[4];
    float sg[4] {};
    float gamma = 0.0f, k = 0.0f, saturation = 0.0f;
    float fs = 44100.0f;
};
} // namespace ravie::dsp
