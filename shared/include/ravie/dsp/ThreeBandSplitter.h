#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace ravie::dsp
{
/**
    Séparation en trois bandes par filtres de Linkwitz-Riley 24 dB/oct, avec compensation de phase :
    les graves passent aussi par le passe-tout de la coupure haute. La somme des trois bandes est donc
    un passe-tout : volume parfaitement plat, seule la phase tourne.

    Filtres en structure TPT (comme juce::dsp::LinkwitzRileyFilter) : on peut déplacer les coupures
    pendant que le son passe, sans clic.
*/
class ThreeBandSplitter
{
public:
    static constexpr int maxChannels = 2;
    using Bands = std::array<float, 3>;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        lastLow = lastHigh = -1.0f;
        reset();
    }

    void reset() noexcept { state = {}; }

    void setFrequencies (float lowHz, float highHz) noexcept
    {
        if (lowHz != lastLow)
            low.set (sampleRate, lowHz);
        if (highHz != lastHigh)
            high.set (sampleRate, highHz);
        lastLow = lowHz;
        lastHigh = highHz;
    }

    Bands process (int ch, float x) noexcept
    {
        auto& s = state[(size_t) ch];
        Bands b;
        float rest;
        low.split (s.data(), x, b[0], rest);
        high.split (s.data() + 4, rest, b[1], b[2]);
        b[0] = high.allpass (s.data() + 8, b[0]);
        return b;
    }

    /** Part (0..1) de chaque bande à une fréquence donnée. Les trois bandes sont en phase : la somme vaut 1. */
    static Bands weightsAt (float hz, float lowHz, float highHz) noexcept
    {
        auto lp = [] (float f, float fc) { const float r = f / fc; return 1.0f / (1.0f + r * r * r * r); };
        const float l = lp (hz, lowHz), m = lp (hz, highHz);
        return { l, (1.0f - l) * m, (1.0f - l) * (1.0f - m) };
    }

private:
    struct Coefs
    {
        float g = 0.1f, k = 1.41421356f, h = 0.8f;

        void set (double fs, double hz) noexcept
        {
            g = (float) std::tan (3.141592653589793 * std::clamp (hz, 5.0, fs * 0.49) / fs);
            h = 1.0f / (1.0f + g * (g + k));
        }

        void stage (float* s, float x, float& lo, float& bd, float& hi) const noexcept
        {
            hi = (x - (g + k) * s[0] - s[1]) * h;
            const float v1 = g * hi;
            bd = v1 + s[0];
            s[0] = bd + v1;
            const float v2 = g * bd;
            lo = v2 + s[1];
            s[1] = lo + v2;
        }

        void split (float* s, float x, float& lowOut, float& highOut) const noexcept
        {
            float l1, b1, h1, l2, b2, h2;
            stage (s, x, l1, b1, h1);
            stage (s + 2, l1, l2, b2, h2);
            lowOut = l2;
            highOut = l1 - k * b1 + h1 - l2; // passe-tout moins le grave
        }

        float allpass (float* s, float x) const noexcept
        {
            float l, b, hOut;
            stage (s, x, l, b, hOut);
            return l - k * b + hOut;
        }
    };

    double sampleRate = 44100.0;
    float lastLow = -1.0f, lastHigh = -1.0f;
    Coefs low, high;
    std::array<std::array<float, 10>, maxChannels> state {};
};
} // namespace ravie::dsp
