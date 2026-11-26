#pragma once

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

namespace euclide
{
/** Sample importé sur une piste (stéréo, normalisé), partagé entre le thread audio et l'interface. */
struct SampleData : juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<SampleData>;
    std::vector<float> left, right;
    double rate = 44100.0;
};

/**
    Lecteur de sample d'une piste : TUNE transpose (vitesse de lecture), DECAY raccourcit
    (x1 et plus = le sample entier, en dessous = coupé avec un fondu), DRIVE sature.
*/
class SampleVoice
{
public:
    void prepare (float sampleRate) noexcept { fs = sampleRate; }
    bool isActive() const noexcept { return active; }

    void trigger (SampleData* d, float tuneSt, float decay, float drive, float velocity) noexcept
    {
        data = d;
        if (data == nullptr || data->left.size() < 2)
        {
            active = false;
            return;
        }
        pos = 0.0;
        step = data->rate / fs * std::exp2 (tuneSt / 12.0);
        const double len = (double) data->left.size();
        end = decay >= 1.0f ? len : len * std::max (0.05f, decay);
        fadeStart = decay >= 1.0f ? len : end * 0.7;
        gain = velocity;
        driveGain = 1.0f + drive * drive * 12.0f;
        driveNorm = 1.0f / std::tanh (driveGain);
        useDrive = drive > 0.005f;
        fade = 1.0f;
        fading = false;
        active = true;
    }

    /** Coupe en 3 ms (nouveau coup sur la même piste). */
    void fadeOut() noexcept
    {
        if (active)
            fading = true;
    }

    void process (float& outL, float& outR) noexcept
    {
        outL = outR = 0.0f;
        if (! active)
            return;
        const auto idx = (size_t) pos;
        if (pos >= end - 1.0 || idx + 1 >= data->left.size())
        {
            active = false;
            return;
        }
        const auto& d = *data;
        const float frac = (float) (pos - (double) idx);
        float l = d.left[idx] + (d.left[idx + 1] - d.left[idx]) * frac;
        float r = d.right[idx] + (d.right[idx + 1] - d.right[idx]) * frac;
        float g = gain;
        if (pos > fadeStart)
            g *= (float) ((end - pos) / std::max (1.0, end - fadeStart));
        if (fading)
        {
            fade -= 1.0f / (0.003f * fs);
            if (fade <= 0.0f)
            {
                active = false;
                return;
            }
            g *= fade;
        }
        if (useDrive)
        {
            l = std::tanh (l * driveGain) * driveNorm;
            r = std::tanh (r * driveGain) * driveNorm;
        }
        outL = l * g;
        outR = r * g;
        pos += step;
    }

private:
    SampleData::Ptr data; // la piste (ou la liste des anciens samples) garde aussi une référence : jamais libéré ici
    double pos = 0.0, step = 1.0, end = 0.0, fadeStart = 0.0;
    float fs = 88200.0f, gain = 1.0f, driveGain = 1.0f, driveNorm = 1.0f, fade = 1.0f;
    bool active = false, fading = false, useDrive = false;
};
} // namespace euclide
