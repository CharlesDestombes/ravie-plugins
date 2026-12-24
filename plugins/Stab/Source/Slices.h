#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

/*
    Découpe d'un sample en tranches : parts égales (4 à 32) ou une tranche par coup détecté (HITS).
    Les coups sont cherchés une seule fois, au chargement (jamais dans le thread audio) ; SENS choisit
    ensuite combien on en garde.
*/
namespace stab
{
struct Hit
{
    double position = 0.0; // fraction du sample
    float strength = 1.0f; // 0..1 (1 = le coup le plus franc)
};

constexpr int maxSlices = 64;
enum SliceMode { sliceOff = 0, slice4, slice8, slice16, slice32, sliceHits };

/** Force minimale d'un coup selon SENS (0..1). */
inline float hitThreshold (float sens) noexcept { return 0.6f * std::pow (0.05f, std::clamp (sens, 0.0f, 1.0f)); }

/** Débuts des tranches. Écrit dans `starts` (fractions du sample) et renvoie leur nombre. Sans allocation. */
inline int sliceStarts (const std::vector<Hit>& hits, int mode, float sens, double (&starts)[maxSlices]) noexcept
{
    if (mode <= sliceOff)
        return 0;
    if (mode < sliceHits)
    {
        const int count = 2 << mode;
        for (int i = 0; i < count; ++i)
            starts[i] = (double) i / count;
        return count;
    }
    const float threshold = hitThreshold (sens);
    int count = 0;
    for (auto& h : hits)
        if (count < maxSlices && (h.strength >= threshold || count == 0))
            starts[count++] = h.position;
    if (count == 0)
        starts[count++] = 0.0;
    return count;
}

/** Cherche les coups : montées soudaines d'énergie dans le grave, le médium ou l'aigu. */
inline std::vector<Hit> findHits (const float* l, const float* r, int length, double sampleRate)
{
    const int hop = std::max (16, (int) (0.003 * sampleRate));
    const int frames = length / hop;
    if (frames < 8)
        return { { 0.0, 1.0f } };

    // Niveau par trames de 3 ms dans trois bandes (coupures à 180 Hz et 3 kHz)
    std::vector<float> level[3];
    float loudest[3] = {};
    const float aLow = 1.0f - std::exp (-6.2831853f * 180.0f / (float) sampleRate), aHigh = 1.0f - std::exp (-6.2831853f * 3000.0f / (float) sampleRate);
    float low = 0.0f, low2 = 0.0f, mid = 0.0f;
    for (auto& v : level)
        v.assign ((size_t) frames, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        float sum[3] = {};
        for (int i = f * hop; i < (f + 1) * hop; ++i)
        {
            const float x = 0.5f * (l[i] + r[i]);
            low += (x - low) * aLow;
            low2 += (low - low2) * aLow;
            mid += (x - mid) * aHigh;
            const float bands[3] = { low2, mid - low2, x - mid };
            for (int b = 0; b < 3; ++b)
                sum[b] += bands[b] * bands[b];
        }
        for (int b = 0; b < 3; ++b)
        {
            level[b][(size_t) f] = std::sqrt (sum[b] / (float) hop);
            loudest[b] = std::max (loudest[b], level[b][(size_t) f]);
        }
    }

    // Nouveauté : de combien une bande dépasse son maximum des 30 ms d'avant
    const float top = std::max ({ loudest[0], loudest[1], loudest[2], 1.0e-9f });
    std::vector<float> novelty ((size_t) frames, 0.0f);
    for (int f = 0; f < frames; ++f)
        for (int b = 0; b < 3; ++b)
        {
            float before = 0.0f;
            for (int k = std::max (0, f - 10); k < f; ++k)
                before = std::max (before, level[b][(size_t) k]);
            const float ahead = std::max (level[b][(size_t) f], f + 1 < frames ? level[b][(size_t) f + 1] : 0.0f);
            const float scale = std::max (loudest[b], 0.1f * top); // une bande vide ne fabrique pas de coups
            const float gain = (ahead - before * 1.25f) / scale;
            novelty[(size_t) f] = std::max (novelty[(size_t) f], gain);
        }

    // Sommets : au moins 45 ms entre deux coups
    const int gap = std::max (1, (int) (0.045 * sampleRate / hop));
    std::vector<Hit> hits;
    float strongest = 1.0e-9f;
    for (int f = 0; f < frames; ++f)
    {
        const float v = novelty[(size_t) f];
        if (v < 0.015f)
            continue;
        bool best = true;
        for (int k = std::max (0, f - gap); best && k <= std::min (frames - 1, f + gap); ++k)
            best = k < f ? novelty[(size_t) k] < v : novelty[(size_t) k] <= v;
        if (! best)
            continue;
        // Début exact : premier échantillon qui sort du fond, puis passage par zéro juste avant
        const int from = std::max (0, (f - 1) * hop), to = std::min (length, (f + 3) * hop);
        auto mono = [&] (int i) { return 0.5f * (l[i] + r[i]); };
        float floorLevel = 0.0f, peak = 0.0f;
        for (int i = std::max (0, from - 2 * hop); i < from; ++i)
            floorLevel = std::max (floorLevel, std::abs (mono (i)));
        for (int i = from; i < to; ++i)
            peak = std::max (peak, std::abs (mono (i)));
        int at = f * hop;
        const float limit = floorLevel + 0.15f * std::max (0.0f, peak - floorLevel);
        for (int i = from; i < to; ++i)
            if (std::abs (mono (i)) > limit)
            {
                at = i;
                break;
            }
        for (int i = at; i > std::max (0, at - hop); --i)
            if (mono (i) * mono (i - 1) <= 0.0f)
            {
                at = i;
                break;
            }
        hits.push_back ({ (double) at / length, v });
        strongest = std::max (strongest, v);
    }
    for (auto& h : hits)
        h.strength /= strongest;
    // La première tranche part toujours du début : rien du sample n'est perdu
    if (hits.empty() || hits.front().position * length > 0.03 * sampleRate)
        hits.insert (hits.begin(), { 0.0, 1.0f });
    else
        hits.front() = { 0.0, 1.0f };
    return hits;
}
} // namespace stab
