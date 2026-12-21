#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace ravie::dsp
{
/** Crête affichée : montée immédiate, descente régulière (indépendante de la taille des blocs). */
class PeakMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        dbPerSample = 26.0f / (float) sampleRate; // ~26 dB par seconde
        level.store (0.0f, std::memory_order_relaxed);
    }

    /** Fil audio : crête du bloc. */
    void push (float blockPeak, int numSamples) noexcept
    {
        const float fallen = level.load (std::memory_order_relaxed) * std::exp (-dbPerSample * (float) numSamples * 0.1151293f);
        level.store (std::max (blockPeak, fallen < 1.0e-6f ? 0.0f : fallen), std::memory_order_relaxed);
    }

    float get() const noexcept { return level.load (std::memory_order_relaxed); }

private:
    std::atomic<float> level { 0.0f };
    float dbPerSample = 0.0005f;
};

/** Filtre de pondération K (ITU-R BS.1770) : le niveau mesuré suit le volume perçu. */
class KWeightingFilter
{
public:
    void prepare (double fs) noexcept
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (3.141592653589793 * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                      2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (3.141592653589793 * f0 / fs);
            const double d = 1.0 + K / Q + K * K;
            highpass = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / d, (1.0 - K / Q + K * K) / d };
        }
        reset();
    }

    void reset() noexcept { z = {}; }
    double process (double x) noexcept { return highpass.run (shelf.run (x, z[0], z[1]), z[2], z[3]); }

private:
    struct Section
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double run (double x, double& z1, double& z2) const noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    Section shelf, highpass;
    std::array<double, 4> z {};
};

/**
    Écart de volume perçu entre deux signaux (son d'origine / son traité), pour le bypass à volume égal.
    Les deux énergies sont intégrées sur ~3 s avec la même pondération : le rapport est juste dès le
    début. En silence, la mesure est gelée.
*/
class LoudnessMatcher
{
public:
    void prepare (double sampleRate) noexcept
    {
        for (auto& f : ref)
            f.prepare (sampleRate);
        for (auto& f : proc)
            f.prepare (sampleRate);
        coef = 1.0 - std::exp (-1.0 / (3.0 * sampleRate));
        gateCoef = 1.0 - std::exp (-1.0 / (0.05 * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        for (auto& f : ref)
            f.reset();
        for (auto& f : proc)
            f.reset();
        refEnergy = procEnergy = gate = 0.0;
    }

    /** frozen : les signaux sont suivis mais la mesure ne bouge plus (solo, écoute de la différence). */
    void process (float refL, float refR, float procL, float procR, bool frozen) noexcept
    {
        const double a = ref[0].process (refL), b = ref[1].process (refR);
        const double c = proc[0].process (procL), d = proc[1].process (procR);
        const double er = a * a + b * b, ep = c * c + d * d;
        gate += (er - gate) * gateCoef;
        if (frozen || gate < 1.0e-7) // ~ -70 dB
            return;
        refEnergy += (er - refEnergy) * coef;
        procEnergy += (ep - procEnergy) * coef;
    }

    /** Gain à appliquer au son d'origine pour qu'il sonne aussi fort que le son traité. */
    float matchGain() const noexcept
    {
        if (refEnergy < 1.0e-12 || procEnergy < 1.0e-12)
            return 1.0f;
        return (float) std::clamp (std::sqrt (procEnergy / refEnergy), 0.0316, 31.6); // +/- 30 dB
    }

private:
    std::array<KWeightingFilter, 2> ref, proc;
    double refEnergy = 0.0, procEnergy = 0.0, gate = 0.0, coef = 0.0, gateCoef = 0.0;
};
} // namespace ravie::dsp
