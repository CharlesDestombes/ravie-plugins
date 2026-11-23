#pragma once

#include <cmath>
#include <vector>

namespace ravie::dsp
{
/**
    Delay stéréo ping-pong : l'entrée (mono) part à gauche, chaque répétition change de côté.
    Filtre passe-bas dans la boucle (répétitions de plus en plus sombres) et légère saturation.
    Le temps est lissé : le changer en cours de route fait un effet "bande" qui glisse.
*/
class PingPongDelay
{
public:
    void prepare (double sampleRate, double maxSeconds)
    {
        fs = (float) sampleRate;
        size = (int) (sampleRate * maxSeconds) + 4;
        left.assign ((size_t) size, 0.0f);
        right.assign ((size_t) size, 0.0f);
        writePos = 0;
        lpL = lpR = 0.0f;
        timeSlew = 1.0f - std::exp (-1.0f / (0.12f * fs));
        setDamping (6000.0f);
    }

    void reset()
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        lpL = lpR = 0.0f;
    }

    void setDelaySamples (float samples) noexcept
    {
        target = samples < 1.0f ? 1.0f : (samples > (float) (size - 4) ? (float) (size - 4) : samples);
        if (current <= 0.0f)
            current = target;
    }

    void setFeedback (float fb) noexcept { feedback = fb; }

    void setDamping (float hz) noexcept { lpCoef = 1.0f - std::exp (-6.2831853f * hz / fs); }

    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        current += (target - current) * timeSlew;

        const float rl = read (left, current);
        const float rr = read (right, current);

        lpL += (rl - lpL) * lpCoef;
        lpR += (rr - lpR) * lpCoef;

        const float mono = 0.5f * (inL + inR);
        left[(size_t) writePos] = std::tanh (mono + feedback * lpR);
        right[(size_t) writePos] = std::tanh (feedback * lpL);

        if (++writePos >= size)
            writePos = 0;

        outL = rl;
        outR = rr;
    }

private:
    float read (const std::vector<float>& buf, float delay) const noexcept
    {
        float pos = (float) writePos - delay;
        while (pos < 0.0f)
            pos += (float) size;
        const int i0 = (int) pos;
        const int i1 = i0 + 1 >= size ? 0 : i0 + 1;
        const float frac = pos - (float) i0;
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * frac;
    }

    std::vector<float> left, right;
    int size = 1, writePos = 0;
    float fs = 44100.0f;
    float target = 1.0f, current = 0.0f, timeSlew = 0.001f;
    float feedback = 0.0f, lpCoef = 0.5f, lpL = 0.0f, lpR = 0.0f;
};
} // namespace ravie::dsp
