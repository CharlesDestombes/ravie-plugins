#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cmath>

namespace verdict
{
/**
    Masquage kick / basse : compare la piste où est VERDICT avec ce qui arrive dans son entrée sidechain.
    Le grave (30-320 Hz) est coupé en 12 bandes ; dans chaque bande on suit l'enveloppe des deux signaux
    et on mesure la part du temps où ils occupent la bande ensemble et au même niveau (le conflit).
    0 % : chacun a sa place. 100 % : les deux jouent en même temps, aussi fort, dans la même bande.
*/
class MaskingAnalyzer
{
public:
    static constexpr int numBands = 12;
    static constexpr float lowHz = 30.0f, highHz = 320.0f;

    static float bandHz (int i) noexcept
    {
        return lowHz * std::pow (highHz / lowHz, (float) i / (float) (numBands - 1));
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int b = 0; b < numBands; ++b)
        {
            // Passe-bande d'environ 1/3 d'octave (SVF en TPT)
            const double g = std::tan (juce::MathConstants<double>::pi * juce::jmin ((double) bandHz (b), fs * 0.45) / fs);
            const double k = 1.0 / 3.0;
            coefG[(size_t) b] = (float) g;
            coefK[(size_t) b] = (float) k;
            coefA1[(size_t) b] = (float) (1.0 / (1.0 + g * (g + k)));
        }
        attack = 1.0f - std::exp (-1.0f / (0.004f * (float) fs));
        release = 1.0f - std::exp (-1.0f / (0.080f * (float) fs));
        // Moyennes glissantes sur ~3 s, mises à jour tous les "hop" échantillons
        leak = 1.0f - std::exp (-(float) hop / (3.0f * (float) fs));
        reset();
    }

    void reset()
    {
        for (auto& s : state)
            s = {};
        env = {};
        accT = {};
        accS = {};
        accC = {};
        counter = 0;
        sideActive = 0.0f;
        for (int b = 0; b < numBands; ++b)
        {
            trackDb[(size_t) b].store (-120.0f);
            sideDb[(size_t) b].store (-120.0f);
            conflict[(size_t) b].store (0.0f);
        }
        overall.store (0.0f);
        hasSide.store (false);
    }

    /** side == nullptr : pas d'entrée sidechain branchée. */
    void process (const float* l, const float* r, const float* sl, const float* sr, int n) noexcept
    {
        if (sl == nullptr)
        {
            if (hasSide.load (std::memory_order_relaxed))
                hasSide.store (false);
            return;
        }
        for (int i = 0; i < n; ++i)
        {
            const float in[2] = { 0.5f * (l[i] + r[i]), 0.5f * (sl[i] + (sr != nullptr ? sr[i] : sl[i])) };
            for (int b = 0; b < numBands; ++b)
            {
                const auto bi = (size_t) b;
                for (int s = 0; s < 2; ++s)
                {
                    auto& st = state[(size_t) s][bi];
                    // SVF : sortie passe-bande
                    const float v3 = in[s] - st.ic2;
                    const float v1 = coefA1[bi] * (st.ic1 + coefG[bi] * v3);
                    const float v2 = st.ic2 + coefG[bi] * v1;
                    st.ic1 = 2.0f * v1 - st.ic1;
                    st.ic2 = 2.0f * v2 - st.ic2;
                    const float a = std::abs (v1 * coefK[bi]); // gain unitaire au centre
                    float& e = env[(size_t) s][bi];
                    e += (a > e ? attack : release) * (a - e);
                }
            }
            if (++counter >= hop)
            {
                counter = 0;
                accumulate();
            }
        }
    }

    // --- Affichage (thread de l'interface) ---
    std::array<std::atomic<float>, numBands> trackDb {}, sideDb {}, conflict {};
    std::atomic<float> overall { 0.0f };
    std::atomic<bool> hasSide { false };

private:
    void accumulate() noexcept
    {
        float sideSum = 0.0f;
        for (int b = 0; b < numBands; ++b)
        {
            const auto bi = (size_t) b;
            const float t = env[0][bi], s = env[1][bi];
            accT[bi] += leak * (t * t - accT[bi]);
            accS[bi] += leak * (s * s - accS[bi]);
            // Recouvrement : la plus discrète des deux, compté seulement quand elles sont à peu près
            // au même niveau (pleinement à égalité, plus du tout quand l'une domine de 12 dB)
            const float m = juce::jmin (t, s), mx = juce::jmax (t, s);
            const float closeness = mx > 1.0e-9f ? juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (m / mx, -100.0f) / 12.0f) : 0.0f;
            accC[bi] += leak * (m * m * closeness - accC[bi]);
            sideSum += s;
        }
        sideActive += leak * ((sideSum > 1.0e-4f ? 1.0f : 0.0f) - sideActive);

        // Publication : niveaux moyens en dB, et conflit = recouvrement / la plus discrète des deux,
        // pondéré par l'importance de la bande pour chacune (pleine à -6 dB de sa bande la plus forte,
        // nulle à -24 dB) : un reste de clic du kick sous une basse ne compte presque pas.
        std::array<float, numBands> dT {}, dS {};
        float maxT = -120.0f, maxS = -120.0f;
        for (int b = 0; b < numBands; ++b)
        {
            const auto bi = (size_t) b;
            dT[bi] = juce::Decibels::gainToDecibels (std::sqrt (accT[bi]), -120.0f);
            dS[bi] = juce::Decibels::gainToDecibels (std::sqrt (accS[bi]), -120.0f);
            maxT = juce::jmax (maxT, dT[bi]);
            maxS = juce::jmax (maxS, dS[bi]);
        }
        float worst = 0.0f;
        for (int b = 0; b < numBands; ++b)
        {
            const auto bi = (size_t) b;
            const float t = accT[bi], s = accS[bi];
            trackDb[bi].store (dT[bi], std::memory_order_relaxed);
            sideDb[bi].store (dS[bi], std::memory_order_relaxed);
            constexpr float floor = 1.0e-6f; // -60 dB : en dessous, la bande est vide
            const float quieter = juce::jmin (t, s);
            float c = (t > floor && s > floor && quieter > 0.0f) ? juce::jlimit (0.0f, 1.0f, accC[bi] / quieter) : 0.0f;
            const float relT = juce::jlimit (0.0f, 1.0f, (dT[bi] - maxT + 24.0f) / 18.0f);
            const float relS = juce::jlimit (0.0f, 1.0f, (dS[bi] - maxS + 24.0f) / 18.0f);
            c *= juce::jmin (relT, relS);
            conflict[bi].store (c, std::memory_order_relaxed);
            worst = juce::jmax (worst, c);
        }
        overall.store (worst, std::memory_order_relaxed);
        hasSide.store (sideActive > 0.05f, std::memory_order_relaxed);
    }

    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
    };

    static constexpr int hop = 32;
    double fs = 48000.0;
    std::array<float, numBands> coefG {}, coefK {}, coefA1 {};
    std::array<std::array<Svf, numBands>, 2> state {};
    std::array<std::array<float, numBands>, 2> env {};
    std::array<float, numBands> accT {}, accS {}, accC {};
    float attack = 0.01f, release = 0.001f, leak = 0.001f, sideActive = 0.0f;
    int counter = 0;
};
} // namespace verdict
