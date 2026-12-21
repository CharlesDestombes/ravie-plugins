#pragma once

#include <ravie/dsp/LevelMeter.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace larynx
{
/**
    CALIBRER : mesure le volume perçu de 10 secondes de voix (les silences ne comptent pas) et donne le
    réglage d'entrée qui l'amène au niveau pour lequel les presets sont faits.

    Fil audio : listen(). Fil de l'interface : le reste. `state` dit à qui sont les mesures.
*/
class Calibrator
{
public:
    static constexpr int numBlocks = 100; // de 100 ms
    static constexpr float targetLufs = -20.0f, maxTrimDb = 30.0f;
    enum State { idle = 0, listening, ready };

    void prepare (double sampleRate) noexcept
    {
        for (auto& f : filters)
            f.prepare (sampleRate);
        blockLength = std::max (1, (int) std::lround (sampleRate * 0.1));
        accumulated = 0.0;
        count = 0;
    }

    void start() noexcept
    {
        state.store (idle);
        written.store (0);
        restart.store (true);
        state.store (listening, std::memory_order_release);
    }
    void cancel() noexcept { state.store (idle); }
    bool isListening() const noexcept { return state.load() == listening; }
    bool isReady() const noexcept { return state.load (std::memory_order_acquire) == ready; }
    float secondsLeft() const noexcept { return (float) (numBlocks - written.load()) * 0.1f; }

    void listen (float left, float right) noexcept
    {
        if (restart.exchange (false))
        {
            accumulated = 0.0;
            count = 0;
        }
        const double l = filters[0].process (left), r = filters[1].process (right);
        accumulated += 0.5 * (l * l + r * r);
        if (++count < blockLength)
            return;
        const double energy = accumulated / blockLength;
        accumulated = 0.0;
        count = 0;
        const int w = written.load (std::memory_order_relaxed);
        if (energy < silence || w >= numBlocks)
            return;
        blocks[(size_t) w] = energy;
        written.store (w + 1, std::memory_order_relaxed);
        if (w + 1 == numBlocks)
        {
            int expected = listening;
            state.compare_exchange_strong (expected, ready, std::memory_order_acq_rel);
        }
    }

    /** Réglage d'entrée conseillé (dB). Comme le LUFS, on ignore les blocs 10 dB sous la moyenne (respirations). */
    float recommendedTrim() const noexcept
    {
        auto meanAbove = [this] (double gate)
        {
            double s = 0.0;
            int n = 0;
            for (double e : blocks)
                if (e >= gate)
                {
                    s += e;
                    ++n;
                }
            return n > 0 ? s / n : 0.0;
        };
        const double mean = meanAbove (meanAbove (0.0) * 0.1);
        if (mean <= 0.0)
            return 0.0f;
        return std::clamp (targetLufs - (float) (10.0 * std::log10 (mean) - 0.691), -maxTrimDb, maxTrimDb);
    }

private:
    static constexpr double silence = 3.0e-7; // environ -65 dB
    std::array<ravie::dsp::KWeightingFilter, 2> filters;
    std::array<double, numBlocks> blocks {};
    std::atomic<int> state { idle }, written { 0 };
    std::atomic<bool> restart { false };
    double accumulated = 0.0;
    int count = 0, blockLength = 4800;
};
} // namespace larynx
