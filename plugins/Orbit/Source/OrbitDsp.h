#pragma once

#include <ravie/dsp/FdnReverb.h>

#include <algorithm>
#include <array>
#include <cmath>

/*
    Briques de son d'ORBIT : transpositeur granulaire (pour les échos qui montent ou descendent et le
    shimmer) et phaser. La ligne de retard et la réverbe viennent de ravie/dsp/FdnReverb.h.
*/
namespace orbit
{
constexpr float twoPi = 6.28318530718f;

using ravie::dsp::DelayLine;
using ravie::dsp::Fdn;
using ravie::dsp::OnePole;

/**
    Transpositeur granulaire : deux têtes de lecture qui glissent dans une courte mémoire, en fondu
    sin² croisé (somme constante). ratio 2 = une octave au-dessus.
*/
class PitchShifter
{
public:
    void prepare (double fs)
    {
        window = (float) (0.06 * fs);
        line.prepare ((int) window + 8);
        phase = 0.0f;
    }
    void clear() { line.clear(); }
    void setRatio (float r) noexcept { ratio = r; }
    float process (float x) noexcept
    {
        line.push (x);
        if (ratio == 1.0f)
            return x;
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        float out = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            float p = phase + 0.5f * (float) k;
            p -= std::floor (p);
            const float w = std::sin (3.14159265f * p);
            out += line.read (1.0f + p * window) * w * w;
        }
        return out;
    }

private:
    DelayLine line;
    float window = 2880.0f, phase = 0.0f, ratio = 1.0f;
};

/** Phaser 6 étages, fréquence balayée de 150 Hz à 5 kHz (échelle exponentielle). */
class Phaser
{
public:
    void reset() { z = {}; fb = 0.0f; }
    /** lfo 0..1 (position du balayage), depth 0..1. */
    float process (float x, float lfo, float depth, float fs) noexcept
    {
        const float hz = 150.0f * std::pow (33.0f, lfo);
        const float t = std::tan (3.14159265f * std::min (hz, fs * 0.45f) / fs);
        const float a = (t - 1.0f) / (t + 1.0f);
        float y = x + fb * 0.5f * depth;
        for (auto& s : z)
        {
            const float out = a * y + s;
            s = y - a * out;
            y = out;
        }
        fb = y;
        return x + (y - x) * 0.5f * depth;
    }

private:
    std::array<float, 6> z {};
    float fb = 0.0f;
};
} // namespace orbit
