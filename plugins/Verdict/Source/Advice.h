#pragma once

#include <juce_core/juce_core.h>

#include "Analyzer.h"
#include "Spectral.h"

#include <algorithm>
#include <vector>

namespace verdict
{
enum class Severity { ok, info, warning, problem };

struct Remark
{
    Severity severity;
    juce::String text;
};

/**
    Remarques spectrales en français : compare l'équilibre tonal du mix à la cible
    (référence ou profil de genre), zone par zone, en signalant le tiers d'octave le plus éloigné.
*/
inline std::vector<Remark> spectralRemarks (const TonalProfile& mix, const TonalProfile& target, float tolerance = 2.5f)
{
    std::vector<Remark> out;
    if (! mix.valid || ! target.valid)
        return out;

    struct Zone { float lo, hi; const char* plus; const char* minus; };
    static const Zone zones[] = {
        { 20, 60, "trop de sub : risque de saturer en club et en voiture", "manque de sub : le kick n'a pas de poids" },
        { 60, 150, "basses trop presentes : ca gronde, ca masque le kick", "manque de corps dans le grave" },
        { 150, 500, "ca bave : bas-mediums boueux", "manque de chaleur, son maigre" },
        { 500, 2000, "son nasal, effet 'boite'", "creux dans les mediums : voix et leads en retrait" },
        { 2000, 5000, "dur et agressif a l'oreille (fatigue)", "manque de presence et de mordant" },
        { 5000, 10000, "tres brillant, voire sifflant", "son terne" },
        { 10000, 20001, "trop d'air : aigus fatigants", "manque d'air" },
    };

    const auto& c = thirdCentres();
    for (const auto& z : zones)
    {
        int worst = -1;
        float worstDiff = 0.0f, sum = 0.0f;
        int count = 0;
        for (int i = 0; i < numThirds; ++i)
        {
            if (c[(size_t) i] < z.lo || c[(size_t) i] >= z.hi)
                continue;
            const float tol = std::max (tolerance, target.thirdsStd[(size_t) i]);
            const float d = mix.thirdsDb[(size_t) i] - target.thirdsDb[(size_t) i];
            sum += d;
            ++count;
            if (std::abs (d) > tol && std::abs (d) > std::abs (worstDiff))
            {
                worst = i;
                worstDiff = d;
            }
        }
        if (worst < 0 || count == 0)
            continue;
        // On ne signale que si la zone entière penche dans le même sens
        if ((sum / (float) count) * worstDiff <= 0.0f)
            continue;

        const float hz = c[(size_t) worst];
        const juce::String where = hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 0 : 1) + " kHz" : juce::String ((int) hz) + " Hz";
        out.push_back ({ std::abs (worstDiff) > 5.0f ? Severity::problem : Severity::warning,
                         (worstDiff > 0 ? "+" : "") + juce::String (worstDiff, 1) + " dB vers " + where + " -> "
                             + (worstDiff > 0 ? z.plus : z.minus) });
    }

    // Largeur stéréo du grave
    const float subWidthDiff = mix.sideRatioDb[0] - target.sideRatioDb[0];
    if (subWidthDiff > 6.0f && mix.sideRatioDb[0] > -20.0f)
        out.push_back ({ Severity::warning, "Sub plus large que la cible (+" + juce::String (subWidthDiff, 1) + " dB de side) : risque en mono" });

    if (out.empty())
        out.push_back ({ Severity::ok, "Equilibre tonal proche de la cible (tolerance +/-" + juce::String (tolerance, 1) + " dB)" });
    return out;
}

/** Un réglage d'EQ suggéré pour rapprocher le mix de la cible. */
struct EqMove
{
    float hz = 1000.0f, gainDb = 0.0f, q = 1.0f;
    int type = 0; // 0 = cloche, 1 = shelf grave, 2 = shelf aigu
    float centreIndex = 0.0f, widthThirds = 3.0f;
};

/** Réponse approchée d'un réglage, en dB, au tiers d'octave i (gaussienne en échelle log). */
inline float eqMoveResponse (const EqMove& m, float i)
{
    if (m.type == 1)
        return m.gainDb / (1.0f + std::exp ((i - m.centreIndex) / (m.widthThirds * 0.35f)));
    if (m.type == 2)
        return m.gainDb / (1.0f + std::exp (-(i - m.centreIndex) / (m.widthThirds * 0.35f)));
    const float x = (i - m.centreIndex) / (m.widthThirds * 0.5f);
    return m.gainDb * std::exp (-x * x);
}

/**
    Propose au plus 5 réglages d'EQ larges (on corrige des tendances, pas chaque tiers d'octave) :
    on lisse l'écart cible - mix, on prend la plus grosse bosse, on la retire, on recommence.
*/
inline std::vector<EqMove> eqSuggestions (const TonalProfile& mix, const TonalProfile& target, int maxMoves = 5)
{
    std::vector<EqMove> moves;
    if (! mix.valid || ! target.valid)
        return moves;
    const auto& c = thirdCentres();
    std::array<float, numThirds> want {}, smooth {};
    for (int i = 0; i < numThirds; ++i)
        want[(size_t) i] = juce::jlimit (-9.0f, 9.0f, target.thirdsDb[(size_t) i] - mix.thirdsDb[(size_t) i]);
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int i = 0; i < numThirds; ++i)
        {
            const float a = want[(size_t) juce::jmax (0, i - 1)], b = want[(size_t) i], d = want[(size_t) juce::jmin (numThirds - 1, i + 1)];
            smooth[(size_t) i] = 0.25f * a + 0.5f * b + 0.25f * d;
        }
        want = smooth;
    }
    auto residual = want;
    for (int k = 0; k < maxMoves; ++k)
    {
        int peak = -1;
        float best = 0.0f;
        for (int i = 0; i < numThirds; ++i)
        {
            const float tol = std::max (1.5f, target.thirdsStd[(size_t) i] * 0.75f);
            if (std::abs (residual[(size_t) i]) > tol && std::abs (residual[(size_t) i]) > std::abs (best))
            {
                peak = i;
                best = residual[(size_t) i];
            }
        }
        if (peak < 0)
            break;
        // largeur : tiers d'octave voisins qui penchent du même côté à plus de la moitié du pic
        int lo = peak, hi = peak;
        while (lo > 0 && residual[(size_t) (lo - 1)] * best > 0.0f && std::abs (residual[(size_t) (lo - 1)]) > std::abs (best) * 0.5f) --lo;
        while (hi < numThirds - 1 && residual[(size_t) (hi + 1)] * best > 0.0f && std::abs (residual[(size_t) (hi + 1)]) > std::abs (best) * 0.5f) ++hi;

        EqMove m;
        m.widthThirds = (float) juce::jmax (2, hi - lo + 1);
        m.centreIndex = 0.5f * (float) (lo + hi);
        m.gainDb = best;
        if (lo == 0 && c[(size_t) peak] < 120.0f)
        {
            m.type = 1;
            m.centreIndex = (float) hi + 0.5f;
        }
        else if (hi == numThirds - 1 && c[(size_t) peak] > 6000.0f)
        {
            m.type = 2;
            m.centreIndex = (float) lo - 0.5f;
        }
        const int ci = juce::jlimit (0, numThirds - 1, juce::roundToInt (m.centreIndex));
        m.hz = c[(size_t) ci];
        const float octaves = m.widthThirds / 3.0f, n = std::pow (2.0f, octaves);
        m.q = m.type == 0 ? juce::jlimit (0.3f, 4.0f, std::sqrt (n) / (n - 1.0f)) : 0.7f;
        moves.push_back (m);
        for (int i = 0; i < numThirds; ++i)
            residual[(size_t) i] -= eqMoveResponse (m, (float) i);
    }
    std::sort (moves.begin(), moves.end(), [] (const EqMove& a, const EqMove& b) { return a.hz < b.hz; });
    return moves;
}

inline juce::String describe (const EqMove& m)
{
    const juce::String where = m.hz >= 1000.0f ? juce::String (m.hz / 1000.0f, m.hz >= 10000.0f ? 0 : 1) + " kHz" : juce::String ((int) m.hz) + " Hz";
    const juce::String gain = (m.gainDb > 0 ? "+" : "") + juce::String (m.gainDb, 1) + " dB";
    if (m.type == 1) return "Shelf grave  " + gain + " sous " + where;
    if (m.type == 2) return "Shelf aigu   " + gain + " au-dessus de " + where;
    return "Cloche       " + gain + " a " + where + "  (Q " + juce::String (m.q, 1) + ")";
}

/** Alertes automatiques (indépendantes de la cible). */
inline std::vector<Remark> alerts (const Snapshot& s, float integrated, float truePeak, float shortTermMax)
{
    std::vector<Remark> out;
    if (s.frames < 20)
    {
        out.push_back ({ Severity::info, "Lance la lecture : l'analyse a besoin de quelques secondes de son" });
        return out;
    }
    if (s.rumbleDb > -10.0f)
        out.push_back ({ Severity::warning, "Grondement sous 25 Hz (" + juce::String (s.rumbleDb, 1) + " dB / basses) : un filtre passe-haut liberera de la marge" });
    if (s.dcOffset > 0.01f) // -40 dBFS
        out.push_back ({ Severity::problem, "Offset DC detecte (" + juce::String (juce::Decibels::gainToDecibels (s.dcOffset), 1) + " dBFS) : signal decentre" });

    const auto& a = s.average;
    if (a.valid)
    {
        const float harsh = a.bandsDb[4] - a.bandsDb[3];
        if (harsh > 1.0f)
            out.push_back ({ Severity::warning, "Durete probable dans les 2-5 kHz (" + juce::String (harsh, 1) + " dB au-dessus des mediums)" });
        if (a.sideRatioDb[0] > -12.0f || a.sideRatioDb[1] > -10.0f)
            out.push_back ({ Severity::problem, "Basses trop larges en stereo : elles s'affaiblissent en mono (club, telephone)" });
        for (int b = 0; b < numBands; ++b)
        {
            const float monoLoss = -10.0f * std::log10 (1.0f + std::pow (10.0f, a.sideRatioDb[(size_t) b] / 10.0f));
            if (monoLoss < -3.0f && b >= 2)
                out.push_back ({ Severity::warning, juce::String (bands()[(size_t) b].name) + " : perte de " + juce::String (-monoLoss, 1)
                                                         + " dB en mono (phase / stereo tres large)" });
        }
    }
    if (s.sibilanceDb > 14.0f)
        out.push_back ({ Severity::warning, "Sifflantes probables : pics reguliers dans les 5-9 kHz (+" + juce::String (s.sibilanceDb, 1) + " dB)" });
    if (s.correlationMin < -0.2f)
        out.push_back ({ Severity::problem, "Correlation negative par moments (" + juce::String (s.correlationMin, 2) + ") : des elements disparaissent en mono" });
    if (truePeak > -1.0f)
        out.push_back ({ Severity::problem, "True peak a " + juce::String (truePeak, 1) + " dBTP : au-dessus de -1, risque de distorsion a l'encodage MP3/AAC" });
    if (s.clippedSamples > 0)
        out.push_back ({ Severity::warning, juce::String ((int) s.clippedSamples) + " echantillons a 0 dBFS (ecretage)" });
    if (integrated > -6.0f)
        out.push_back ({ Severity::warning, "Master tres fort (" + juce::String (integrated, 1) + " LUFS) : il sera fortement baisse sur les plateformes" });
    juce::ignoreUnused (shortTermMax);

    if (out.empty())
        out.push_back ({ Severity::ok, "Aucune alerte" });
    return out;
}
} // namespace verdict
