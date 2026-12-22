#pragma once

#include <ravie/dsp/Compressor.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <vector>

namespace etau
{
/**
    SEUIL AUTO : enregistre 10 s du niveau qui déclenche chaque bande (une crête par milliseconde),
    puis cherche le seuil pour lequel les passages forts atteignent tout juste la Réduction max.

    Pour ça on rejoue la vraie compression (attaque, retour, ratio) sur l'enveloppe enregistrée : un
    simple calcul sur le niveau se tromperait dès que l'attaque est lente ou les coups brefs.

    Fil audio : listen(). Fil de l'interface : start(), cancel(), isReady(), thresholdFor(). Aucun verrou :
    `state` dit à qui sont les tableaux.
*/
class AutoThreshold
{
public:
    static constexpr int numBands = 3, lengthMs = 10000;
    enum State { idle = 0, listening, ready };

    void prepare (double sampleRate)
    {
        // Un changement de fréquence en pleine écoute l'annule : les millisecondes ne voudraient plus rien dire
        if (state.load() == listening)
            state.store (idle);
        for (auto& e : envelope)
            e.resize ((size_t) lengthMs, 0.0f);
        samplesPerSlot = std::max (1, (int) std::lround (sampleRate * 0.001));
        slotMs = 1000.0 * samplesPerSlot / sampleRate;
    }

    void start() noexcept
    {
        state.store (idle);
        restart.store (true);
        written.store (0);
        state.store (listening, std::memory_order_release);
    }
    void cancel() noexcept { state.store (idle); }
    bool isListening() const noexcept { return state.load() == listening; }
    bool isReady() const noexcept { return state.load (std::memory_order_acquire) == ready; }
    float secondsLeft() const noexcept { return (float) (lengthMs - written.load()) * 0.001f; }

    /** Fil audio, à chaque échantillon : niveau (gain) qui déclenche chaque bande. L'écoute n'avance que s'il y a du son. */
    void listen (const std::array<float, numBands>& level) noexcept
    {
        if (restart.exchange (false))
        {
            peak = {};
            count = 0;
            silentSlots = 1000;
        }
        for (int b = 0; b < numBands; ++b)
            peak[(size_t) b] = std::max (peak[(size_t) b], level[(size_t) b]);
        if (++count < samplesPerSlot)
            return;
        count = 0;
        const bool heard = *std::max_element (peak.begin(), peak.end()) > audible;
        silentSlots = heard ? 0 : silentSlots + 1;
        const int w = written.load (std::memory_order_relaxed);
        if (silentSlots < 1000 && w < lengthMs)
        {
            for (int b = 0; b < numBands; ++b)
                envelope[(size_t) b][(size_t) w] = peak[(size_t) b];
            written.store (w + 1, std::memory_order_relaxed);
            if (w + 1 == lengthMs)
            {
                int expected = listening;
                state.compare_exchange_strong (expected, ready, std::memory_order_acq_rel);
            }
        }
        peak = {};
    }

    /** Seuil pour une bande, ou `current` si rien ne permet de le calculer (bande muette, ratio 1:1, Réduction max 0). */
    float thresholdFor (int band, float current, float ratio, float maxReduction, float attackMs, float releaseMs) const
    {
        if (ratio < 1.05f || maxReduction < 0.1f)
            return current;
        const auto& env = envelope[(size_t) band];
        std::vector<float> levels;
        levels.reserve (env.size());
        for (float v : env)
            levels.push_back (ravie::dsp::gainToDb (v));
        const auto activeCount = (size_t) std::count_if (levels.begin(), levels.end(), [] (float l) { return l > audibleDb; });
        if (activeCount < 100) // moins de 0,1 s de son
            return current;

        // Plus le seuil descend, plus la réduction monte : on cherche par dichotomie
        float lo = -60.0f, hi = 0.0f;
        for (int k = 0; k < 16; ++k)
        {
            const float mid = 0.5f * (lo + hi);
            (loudReduction (levels, activeCount, mid, ratio, maxReduction, attackMs, releaseMs) >= maxReduction - 0.25f ? lo : hi) = mid;
        }
        return lo;
    }

    /** Réduction atteinte dans les passages forts : dépassée pendant 5 % du temps où il y a du son. */
    float loudReduction (const std::vector<float>& levels, size_t activeCount, float threshold, float ratio, float maxReduction,
                         float attackMs, float releaseMs) const
    {
        ravie::dsp::Compressor comp;
        comp.prepare (1000.0 / slotMs);
        comp.setTimes (attackMs, releaseMs);
        std::vector<float> red (levels.size());
        for (size_t i = 0; i < levels.size(); ++i)
            red[i] = comp.process (ravie::dsp::Compressor::staticReduction (levels[i], threshold, ratio, maxReduction));
        const size_t rank = std::min (red.size() - 1, activeCount / 20);
        std::nth_element (red.begin(), red.begin() + (std::ptrdiff_t) rank, red.end(), std::greater<float>());
        return red[rank];
    }

private:
    static constexpr float audible = 1.0e-3f, audibleDb = -60.0f;
    std::array<std::vector<float>, numBands> envelope;
    std::atomic<int> state { idle }, written { 0 };
    std::atomic<bool> restart { false };
    // fil audio
    std::array<float, numBands> peak {};
    int count = 0, samplesPerSlot = 48, silentSlots = 1000;
    double slotMs = 1.0;
};
} // namespace etau
