#pragma once

// Détection du tempo à partir du son (Prism Live, pour les vinyles ou une table sans Link).
//
// 1. Fonction d'attaques : 200 fois par seconde, on mesure l'énergie du grave (kick) et de tout
//    le signal ; ce qui compte, c'est l'augmentation d'énergie (dérivée du logarithme, partie positive).
// 2. Toutes les 0,5 s, sur les 6 dernières secondes : autocorrélation de cette fonction. Le décalage
//    qui ressemble le plus au signal (renforcé par son double, la mesure) donne la période du temps.
//    Le résultat est ramené dans la plage choisie [minBpm, 2 x minBpm[ (par défaut 90-180) :
//    les boutons /2 et x2 de Prism Live déplacent la plage (ex. 120-240 pour le gabber).
// 3. Phase : peigne à la période trouvée sur les attaques récentes -> où tombe le dernier temps.
//
// Tout tourne dans le fil audio (environ 0,2 ms de calcul toutes les 0,5 s), sans allocation.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace prism
{
class TempoDetector
{
public:
    static constexpr double frameRate = 200.0; // trames d'analyse par seconde
    static constexpr int historyFrames = 1200; // 6 s
    static constexpr int minFrames = 800;      // 4 s avant la première estimation
    static constexpr int estimateEvery = 100;  // toutes les 0,5 s

    struct Estimate
    {
        double bpm = 0.0;        // tempo ramené dans la plage
        double confidence = 0.0; // 0..1
        double phase = 0.0;      // fraction de temps écoulée depuis le dernier temps (à la fin du dernier bloc)
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        hop = sampleRate / frameRate;
        const double lowCut = 1.0 - std::exp (-2.0 * 3.14159265358979 * 150.0 / sampleRate);
        lowCoef = (float) lowCut;
        reset();
    }

    void reset()
    {
        onset.fill (0.0f);
        written = 0;
        acc = accLow = 0.0;
        accCount = 0.0;
        lp1 = lp2 = 0.0f;
        prevLog = prevLogLow = 0.0f;
        sinceEstimate = 0;
    }

    /** Plage de tempo : [minBpm, 2 x minBpm[ (minBpm entre 60 et 125). */
    std::atomic<double> minBpm { 90.0 };

    /** Analyse un bloc. Renvoie vrai quand une nouvelle estimation est prête (voir latest()). */
    bool process (const float* left, const float* right, int n) noexcept
    {
        bool fresh = false;
        for (int i = 0; i < n; ++i)
        {
            const float x = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
            lp1 += lowCoef * (x - lp1);
            lp2 += lowCoef * (lp1 - lp2);
            acc += (double) x * x;
            accLow += (double) lp2 * lp2;
            accCount += 1.0;
            if (accCount >= hop)
            {
                pushFrame();
                accCount -= hop;
                if (++sinceEstimate >= estimateEvery && written >= minFrames)
                {
                    sinceEstimate = 0;
                    framesAfter = 0;
                    samplesAfter = 0;
                    fresh = estimate() || fresh;
                }
            }
            ++samplesAfter;
        }
        if (fresh)
        {
            // La phase a été calculée à la dernière trame : on l'avance jusqu'à la fin du bloc
            current.phase = std::fmod (current.phase + samplesAfterEstimate() / sr * current.bpm / 60.0, 1.0);
        }
        return fresh;
    }

    const Estimate& latest() const noexcept { return current; }

    /** Ramène un tempo dans [lo, 2 lo[. */
    static double fold (double bpm, double lo) noexcept
    {
        if (bpm <= 0.0)
            return bpm;
        while (bpm < lo)
            bpm *= 2.0;
        while (bpm >= 2.0 * lo)
            bpm *= 0.5;
        return bpm;
    }

private:
    double samplesAfterEstimate() const noexcept { return (double) samplesAfter; }

    void pushFrame() noexcept
    {
        const float e = (float) (acc / std::max (1.0, accCount));
        const float eLow = (float) (accLow / std::max (1.0, accCount));
        acc = accLow = 0.0;
        const float l = std::log (1.0e-7f + e), lLow = std::log (1.0e-7f + eLow);
        const float flux = std::max (0.0f, l - prevLog), fluxLow = std::max (0.0f, lLow - prevLogLow);
        prevLog = l;
        prevLogLow = lLow;
        // Silence presque total : pas d'attaques (évite de « détecter » le bruit de fond)
        const float gate = e > 1.0e-6f ? 1.0f : 0.0f;
        onset[(size_t) (written % historyFrames)] = gate * (fluxLow + 0.5f * flux);
        ++written;
        ++framesAfter;
    }

    float at (long long index) const noexcept { return onset[(size_t) (index % historyFrames)]; }

    bool estimate() noexcept
    {
        const int count = (int) std::min<long long> (written, historyFrames);
        const long long first = written - count;
        // Copie centrée (moyenne retirée)
        double mean = 0.0;
        for (int i = 0; i < count; ++i)
            mean += at (first + i);
        mean /= count;
        for (int i = 0; i < count; ++i)
            work[(size_t) i] = (float) (at (first + i) - mean);

        auto autocorr = [&] (int lag) -> double
        {
            if (lag >= count)
                return 0.0;
            double s = 0.0;
            for (int i = lag; i < count; ++i)
                s += (double) work[(size_t) i] * work[(size_t) (i - lag)];
            return s / (count - lag);
        };
        const double r0 = autocorr (0);
        if (r0 <= 1.0e-9)
            return false;

        // Temps entre 60 et 240 BPM -> décalage de 50 à 200 trames
        const int minLag = (int) std::floor (frameRate * 60.0 / 240.0), maxLag = (int) std::ceil (frameRate * 60.0 / 60.0);
        for (int lag = 0; lag <= maxLag + 1; ++lag)
            ac[(size_t) lag] = lag >= minLag - 1 ? autocorr (lag) : 0.0;
        int best = -1;
        double bestScore = -1.0e30;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            // Le temps est renforcé par sa mesure (4 temps) et sa demi-mesure
            const double score = ac[(size_t) lag] + 0.5 * autocorr (2 * lag) + 0.25 * autocorr (4 * lag);
            if (score > bestScore)
            {
                bestScore = score;
                best = lag;
            }
        }
        if (best < 0)
            return false;
        // Interpolation parabolique autour du pic
        double period = best;
        if (best > minLag && best < maxLag)
        {
            const double a = ac[(size_t) best - 1], b = ac[(size_t) best], c = ac[(size_t) best + 1];
            const double d = a - 2.0 * b + c;
            if (d < 0.0)
                period += clampD (0.5 * (a - c) / d, -0.5, 0.5);
        }
        const double lo = std::clamp (minBpm.load (std::memory_order_relaxed), 60.0, 125.0);
        const double bpm = fold (60.0 * frameRate / period, lo);
        const double p = 60.0 * frameRate / bpm; // période (trames) du tempo replié

        // Phase : peigne sur les 4 dernières secondes, pour chaque décalage depuis la dernière trame
        const int combSpan = std::min (count, 800);
        const int steps = std::max (1, (int) std::ceil (p));
        double bestComb = -1.0;
        int bestOffset = 0;
        for (int off = 0; off < steps; ++off)
        {
            double s = 0.0;
            for (double t = off; t < combSpan; t += p)
            {
                const int k = (int) std::lround (t);
                if (k < count)
                    s += work[(size_t) (count - 1 - k)] + 0.5 * (k > 0 ? work[(size_t) (count - k)] : 0.0f);
            }
            combScores[(size_t) off] = s;
            if (s > bestComb)
            {
                bestComb = s;
                bestOffset = off;
            }
        }
        double offset = bestOffset;
        {
            const double a = combScores[(size_t) ((bestOffset - 1 + steps) % steps)], b = combScores[(size_t) bestOffset],
                         c = combScores[(size_t) ((bestOffset + 1) % steps)];
            const double d = a - 2.0 * b + c;
            if (d < 0.0)
                offset += clampD (0.5 * (a - c) / d, -0.5, 0.5);
        }

        current.bpm = bpm;
        current.confidence = std::clamp (ac[(size_t) best] / r0, 0.0, 1.0);
        // Le dernier temps est tombé « offset » trames avant la dernière trame (qui se termine maintenant)
        current.phase = std::fmod ((offset + 0.5) / p, 1.0);
        return true;
    }

    static double clampD (double v, double lo, double hi) noexcept { return std::min (hi, std::max (lo, v)); }

    double sr = 48000.0, hop = 240.0;
    float lowCoef = 0.02f;
    std::array<float, historyFrames> onset {};
    std::array<float, historyFrames> work {};
    std::array<double, 260> ac {};
    std::array<double, 260> combScores {};
    long long written = 0;
    double acc = 0.0, accLow = 0.0, accCount = 0.0;
    float lp1 = 0.0f, lp2 = 0.0f, prevLog = 0.0f, prevLogLow = 0.0f;
    int sinceEstimate = 0;
    long long framesAfter = 0, samplesAfter = 0;
    Estimate current;
};
} // namespace prism
