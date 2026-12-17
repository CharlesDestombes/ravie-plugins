#pragma once

#include "Analyzer.h"

#include <algorithm>
#include <cmath>
#include <vector>

/*
    Bouton CALIBRER (appli autonome, RÉGLAGES > SON) : règle SENS tout seul sur 10 s du morceau en cours.

    On connaît le tempo de l'horloge : un morceau à 128 BPM avec un kick par temps a 128 kicks par minute.
    1. Une première écoute (SENS 50 %, sans grille) donne des kicks ; leur position dans le temps donne la
       phase (où tombe le temps).
    2. Chaque valeur de SENS est rejouée hors ligne, avec la grille des temps comme dans l'appli. On compte
       les kicks sur les temps (bons) et ceux à côté (une basse, une caisse claire : mauvais).
    3. On garde le SENS qui trouve le plus de temps sans faux kicks ; à égalité, le plus proche de 50 %.
    Si le morceau n'a pas un kick par temps sur ces 10 s (break, breakbeat), le réglage n'est pas changé.

    Pas de JUCE ici : le banc tools/tempo-kick-test teste la même fonction (--calibrer).
*/
namespace prism
{
struct KickCalibration
{
    enum Outcome { calibrated = 0, noTempo, tooQuiet, irregular };
    Outcome outcome = noTempo;
    float sensitivity = 0.5f; // valeur choisie (ou celle d'avant si ce n'est pas calibré)
    int onBeat = 0, offBeat = 0, expected = 0;
};

namespace calibration_detail
{
    /** Temps (en secondes, début du coup) des kicks reconnus. grid : phase en temps (0..1), tempo. */
    inline std::vector<double> kickTimes (const float* left, const float* right, int n, double sampleRate, float sens,
                                          bool useGrid, double phase, double bpm)
    {
        constexpr int block = 512;
        constexpr double decisionDelay = 0.018; // fenêtre d'examen du coup (Analyzer::prepare)
        Analyzer analyzer;
        analyzer.prepare (sampleRate);
        Features features;
        std::vector<double> times;
        uint32_t seen = 0;
        for (int pos = 0; pos < n; pos += block)
        {
            const int m = std::min (block, n - pos);
            analyzer.setBeatGrid (pos / sampleRate * bpm / 60.0 - phase, bpm, useGrid);
            analyzer.process (left + pos, right != nullptr ? right + pos : nullptr, m, sens, features);
            const uint32_t k = features.kickCount.load (std::memory_order_relaxed);
            for (; seen < k; ++seen)
                times.push_back ((pos + m) / sampleRate - decisionDelay);
        }
        return times;
    }

    /** Écart (en temps, -0,5..0,5) entre un instant et le temps le plus proche de la grille. */
    inline double beatError (double t, double phase, double bpm)
    {
        const double b = t * bpm / 60.0 - phase;
        return b - std::round (b);
    }

    /** Phase la plus fréquente des kicks (histogramme circulaire sur 32 cases, puis moyenne autour). */
    inline bool estimatePhase (const std::vector<double>& times, double bpm, double& phase)
    {
        if (times.size() < 6)
            return false;
        constexpr int bins = 32;
        int hist[bins] {};
        for (double t : times)
        {
            double f = t * bpm / 60.0;
            f -= std::floor (f);
            hist[std::min (bins - 1, (int) (f * bins))]++;
        }
        int best = 0, bestScore = -1;
        for (int b = 0; b < bins; ++b)
        {
            const int s = hist[(b + bins - 1) % bins] + 2 * hist[b] + hist[(b + 1) % bins];
            if (s > bestScore)
            {
                bestScore = s;
                best = b;
            }
        }
        // Moyenne circulaire des kicks proches de cette case
        const double centre = (best + 0.5) / bins;
        double sx = 0.0, sy = 0.0;
        int count = 0;
        for (double t : times)
        {
            double d = t * bpm / 60.0 - centre;
            d -= std::round (d);
            if (std::abs (d) <= 2.0 / bins)
            {
                const double a = 2.0 * 3.14159265358979 * (centre + d);
                sx += std::cos (a);
                sy += std::sin (a);
                ++count;
            }
        }
        if (count < 4)
            return false;
        phase = std::atan2 (sy, sx) / (2.0 * 3.14159265358979);
        phase -= std::floor (phase);
        return true;
    }
} // namespace calibration_detail

/** left / right : 10 s environ du morceau (right peut être nul). bpm : tempo de l'horloge. */
inline KickCalibration calibrateKick (const float* left, const float* right, int n, double sampleRate, double bpm, float currentSens)
{
    using namespace calibration_detail;
    KickCalibration result;
    result.sensitivity = currentSens;
    if (! (bpm >= 60.0 && bpm <= 220.0) || sampleRate <= 0.0)
        return result; // noTempo
    // Un morceau plus lent que 90 se compte souvent au double tempo par l'oreille : on garde le tempo tel quel

    const double skip = 0.5; // échauffement de l'analyse
    const double seconds = n / sampleRate;
    result.expected = (int) std::floor ((seconds - skip) * bpm / 60.0);
    if (result.expected < 8)
    {
        result.outcome = KickCalibration::tooQuiet;
        return result;
    }
    double peak = 0.0;
    for (int i = 0; i < n; ++i)
        peak = std::max (peak, (double) std::abs (left[i]));
    if (peak < 0.003) // environ -50 dB : pas de son
    {
        result.outcome = KickCalibration::tooQuiet;
        return result;
    }

    // 1. Phase des temps : avec le SENS d'aujourd'hui, puis plus haut et plus bas si besoin
    double phase = 0.0;
    bool found = false;
    for (float s : { currentSens, 0.5f, 0.8f, 0.25f })
        if (! found)
            found = estimatePhase (kickTimes (left, right, n, sampleRate, s, false, 0.0, bpm), bpm, phase);
    if (! found)
    {
        result.outcome = KickCalibration::irregular;
        return result;
    }

    // 2. Chaque SENS (0,05 à 0,95), joué avec la grille. Bon kick : à moins de 60 ms d'un temps.
    const double tolerance = std::min (0.25, 0.060 * bpm / 60.0);
    struct Try { float sens; int on, off; };
    std::vector<Try> tries;
    for (int step = 1; step <= 19; ++step)
    {
        const float s = 0.05f * (float) step;
        Try t { s, 0, 0 };
        std::vector<bool> taken ((size_t) (seconds * bpm / 60.0) + 4, false);
        for (double time : kickTimes (left, right, n, sampleRate, s, true, phase, bpm))
        {
            if (time < skip)
                continue;
            const double e = beatError (time, phase, bpm);
            const auto beat = (size_t) std::max (0.0, std::round (time * bpm / 60.0 - phase));
            if (std::abs (e) <= tolerance && beat < taken.size() && ! taken[beat])
            {
                taken[beat] = true; // un seul bon kick par temps
                ++t.on;
            }
            else
                ++t.off;
        }
        tries.push_back (t);
    }
    // 3. Score : temps trouvés moins deux fois les faux ; à égalité (à 1 près), le plus proche de 50 %
    auto score = [] (const Try& t) { return t.on - 2 * t.off; };
    int bestScore = -1000000;
    for (const auto& t : tries)
        bestScore = std::max (bestScore, score (t));
    const Try* best = nullptr;
    for (const auto& t : tries)
        if (score (t) >= bestScore - 1 && (best == nullptr || std::abs (t.sens - 0.5f) < std::abs (best->sens - 0.5f)))
            best = &t;
    result.onBeat = best->on;
    result.offBeat = best->off;
    // Il faut un vrai kick régulier : au moins 70 % des temps trouvés, et peu de faux
    if (best->on < (int) (0.7 * result.expected) || best->off > result.expected / 5)
    {
        result.outcome = KickCalibration::irregular;
        return result;
    }
    result.sensitivity = best->sens;
    result.outcome = KickCalibration::calibrated;
    return result;
}
} // namespace prism
