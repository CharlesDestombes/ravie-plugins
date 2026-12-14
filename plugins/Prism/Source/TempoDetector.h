#pragma once

// Détection du tempo à partir du son (Prism Live, pour les vinyles ou une table sans Link).
//
// 1. Fonction d'attaques : 200 fois par seconde, on mesure l'énergie de trois bandes : le grave
//    (< 120 Hz), le « punch » du kick (100-300 Hz, là où passe la chute de hauteur du kick) et tout
//    le signal. Ce qui compte, c'est l'augmentation d'énergie (dérivée du logarithme, partie positive).
//    Le punch pèse autant que le grave : une basse roulante tape dans le grave mais peu dans le punch,
//    le temps se cale donc sur le kick et pas sur la basse.
// 2. Toutes les 0,5 s, estimation grossière : autocorrélation sur les 8 dernières secondes. Plusieurs
//    candidats (le meilleur pic, ses voisins, et leurs rapports x2, /2, x3/2, x2/3, x4/3, x3/4).
// 3. Estimation fine par « pliage » : on replie les 12 dernières secondes d'attaques sur un temps
//    (histogramme de la position dans le temps, les secondes récentes pèsent plus). Au bon tempo, tous
//    les kicks tombent dans la même case : le pic est le plus haut. Le tempo est cherché au centième de
//    BPM, ce qui donne un BPM exact et stable, et le pic donne directement la phase (où tombe le temps).
//    Le résultat est ramené dans la plage choisie [minBpm, 2 x minBpm[ (par défaut 90-180) :
//    les boutons /2 et x2 de Prism Live déplacent la plage (ex. 120-240 pour le gabber).
// 4. TempoFollower (plus bas) : l'horloge de l'appli suit ces estimations. Une fois calée, elle ne
//    bouge plus que très peu (moyenne des estimations), et un BPM rond est préféré quand il est à
//    moins de 0,05 BPM : 128 et pas 127,98.
//
// Tout tourne dans le fil audio (moins de 1 ms de calcul toutes les 0,5 s), sans allocation.
// Banc d'essai : tools/tempo-kick-test (boucles synthétiques, BPM trouvé, calage des temps).

#include <ravie/dsp/Biquad.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

#define PRISM_TEMPO_FOLLOWER 1

namespace prism
{
class TempoDetector
{
public:
    static constexpr double frameRate = 200.0; // trames d'analyse par seconde
    static constexpr int historyFrames = 2400; // 12 s
    static constexpr int coarseFrames = 1600;  // 8 s pour l'estimation grossière
    static constexpr int minFrames = 800;      // 4 s avant la première estimation
    static constexpr int estimateEvery = 100;  // toutes les 0,5 s

    struct Estimate
    {
        double bpm = 0.0;        // tempo ramené dans la plage
        double confidence = 0.0; // 0..1
        double phase = 0.0;      // fraction de temps écoulée depuis le dernier temps (à la fin du dernier bloc)
        bool fromKicks = false;  // rythme peu net, confirmé seulement par les kicks reconnus (mix très dense)
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        hop = sampleRate / frameRate;
        subA.setLowpass (sampleRate, 120.0, 0.707);
        subB.setLowpass (sampleRate, 120.0, 0.707);
        punchHp.setHighpass (sampleRate, 100.0, 0.707);
        punchLp.setLowpass (sampleRate, 300.0, 0.707);
        // Poids des trames repliées : les secondes récentes comptent plus (constante de 3 s)
        for (int a = 0; a < historyFrames; ++a)
            weight[(size_t) a] = (float) std::exp (-a / (3.0 * frameRate));
        reset();
    }

    void reset()
    {
        onset.fill (0.0f);
        rawRecent.fill (0.0f);
        kickFrames.fill (0);
        kickPos = 0;
        subFrames.fill (0.0f);
        punchFrames.fill (0.0f);
        written = 0;
        acc = accSub = accPunch = 0.0;
        accCount = 0.0;
        prevLog = prevLogSub = prevLogPunch = 0.0f;
        sinceEstimate = 0;
        samplesAfter = 0;
        for (auto* f : { &subA, &subB, &punchHp, &punchLp })
            f->reset();
        current = {};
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
            const float s = subB.process (subA.process (x));
            const float p = punchLp.process (punchHp.process (x));
            acc += (double) x * x;
            accSub += (double) s * s;
            accPunch += (double) p * p;
            accCount += 1.0;
            ++samplesAfter;
            if (accCount >= hop)
            {
                pushFrame();
                accCount -= hop;
                if (++sinceEstimate >= estimateEvery && written >= minFrames)
                {
                    sinceEstimate = 0;
                    samplesAfter = 0;
                    fresh = estimate() || fresh;
                }
            }
        }
        if (fresh)
        {
            // La phase a été calculée à la dernière trame : on l'avance jusqu'à la fin du bloc
            current.phase = std::fmod (current.phase + (double) samplesAfter / sr * current.bpm / 60.0, 1.0);
        }
        return fresh;
    }

    const Estimate& latest() const noexcept { return current; }

    /** Un kick vient d'être reconnu (Analyzer, dans ce bloc, environ 12 ms après son début). Les kicks
        reconnus décident sur quelle double-croche tombe le temps : sans eux, une basse roulante très
        attaquée peut attirer le temps un quart de temps à côté. */
    void noteKick() noexcept
    {
        kickFrames[(size_t) (kickPos++ % (int) kickFrames.size())] = written - 3;
    }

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
    void pushFrame() noexcept
    {
        const double count = std::max (1.0, accCount);
        // Le grave se mesure sur 20 ms et le punch sur 10 ms : une trame de 5 ms est plus courte qu'une
        // période de sub (46 Hz = 22 ms), son énergie y ondulerait et ferait de fausses attaques.
        const size_t slot = (size_t) (written % 4);
        subFrames[slot] = (float) (accSub / count);
        punchFrames[slot] = (float) (accPunch / count);
        const float e = (float) (acc / count);
        const float eSub = 0.25f * (subFrames[0] + subFrames[1] + subFrames[2] + subFrames[3]);
        const float ePunch = 0.5f * (punchFrames[slot] + punchFrames[(slot + 3) % 4]);
        acc = accSub = accPunch = 0.0;
        const float l = std::log (1.0e-7f + e), lSub = std::log (1.0e-7f + eSub), lPunch = std::log (1.0e-7f + ePunch);
        const float flux = std::max (0.0f, l - prevLog), fluxSub = std::max (0.0f, lSub - prevLogSub),
                    fluxPunch = std::max (0.0f, lPunch - prevLogPunch);
        prevLog = l;
        prevLogSub = lSub;
        prevLogPunch = lPunch;
        // Silence presque total : pas d'attaques (évite de « détecter » le bruit de fond)
        const float gate = e > 1.0e-6f ? 1.0f : 0.0f;
        // Seule une montée plus franche que celle des 50 dernières ms compte : un son qui gonfle
        // lentement (basse qui revient après le sidechain, nappe qui ondule) ne fait pas d'attaques.
        const float raw = gate * (fluxSub + fluxPunch + 0.4f * flux);
        float recent = 0.0f;
        for (float v : rawRecent)
            recent += v;
        recent /= (float) rawRecent.size();
        rawRecent[(size_t) (written % (long long) rawRecent.size())] = raw;
        onset[(size_t) (written % historyFrames)] = std::max (0.0f, raw - 1.5f * recent);
        ++written;
    }

    float at (long long index) const noexcept { return onset[(size_t) (index % historyFrames)]; }

    /** Pliage : hauteur du pic (attaque moyenne à la meilleure phase, moins la moyenne) au tempo bpm.
        ageOfBeat reçoit le nombre de trames écoulées depuis le dernier temps. */
    double foldScore (double bpm, int count, double* ageOfBeat = nullptr) noexcept
    {
        const double p = 60.0 * frameRate / bpm;
        const double inv = (double) bins / p;
        hist.fill (0.0);
        double total = 0.0, weights = 0.0;
        for (int a = 0; a < count; ++a)
        {
            const float v = work[(size_t) a];
            const double w = weight[(size_t) a];
            weights += w;
            if (v <= 0.0f)
                continue;
            const double pos = a * inv;
            const double fl = std::floor (pos);
            const double frac = pos - fl;
            const int b = (int) ((long long) fl % bins);
            const double wv = w * v;
            hist[(size_t) b] += wv * (1.0 - frac);
            hist[(size_t) ((b + 1) % bins)] += wv * frac;
            total += wv;
        }
        // Lissage sur 3 cases (le kick n'est pas une impulsion d'une trame)
        int best = 0;
        double bestV = -1.0;
        for (int b = 0; b < bins; ++b)
        {
            const double v = 0.25 * hist[(size_t) ((b + bins - 1) % bins)] + 0.5 * hist[(size_t) b] + 0.25 * hist[(size_t) ((b + 1) % bins)];
            smooth[(size_t) b] = v;
            if (v > bestV)
            {
                bestV = v;
                best = b;
            }
        }
        if (ageOfBeat != nullptr)
        {
            const double a = smooth[(size_t) ((best + bins - 1) % bins)], b = smooth[(size_t) best], c = smooth[(size_t) ((best + 1) % bins)];
            const double d = a - 2.0 * b + c;
            double pos = best + (d < 0.0 ? clampD (0.5 * (a - c) / d, -0.5, 0.5) : 0.0);
            pos = std::fmod (pos + bins, (double) bins);
            *ageOfBeat = pos / inv;
        }
        // Part des attaques qui tombent sur la grille des doubles-croches de ce temps : en 4/4, presque
        // tout ; au faux tempo des 2/3 (piège des basses roulantes), un tiers seulement.
        double onGrid = 0.0;
        for (int k = 0; k < 4; ++k)
            for (int j = -1; j <= 1; ++j)
                onGrid += hist[(size_t) ((best + k * bins / 4 + j + bins) % bins)];
        const double fit = total > 0.0 ? onGrid / total : 0.0;
        lastFit = fit;
        // Nombre de temps couverts : le pic se mesure par temps (comparable entre deux tempos)
        const double beats = weights / p;
        return beats > 0.0 ? (bestV - total / bins) / beats * fit : 0.0;
    }

    bool estimate() noexcept
    {
        const int count = (int) std::min<long long> (written, historyFrames);
        // Attaques, de la plus récente (indice 0) à la plus ancienne
        for (int a = 0; a < count; ++a)
            work[(size_t) a] = at (written - 1 - a);

        // --- Estimation grossière : autocorrélation à 100 trames/s sur les 8 dernières secondes
        const int cN = std::min (count, coarseFrames) / 2;
        double mean = 0.0;
        for (int i = 0; i < cN; ++i)
        {
            coarse[(size_t) i] = work[(size_t) (2 * i)] + work[(size_t) (2 * i + 1)];
            mean += coarse[(size_t) i];
        }
        mean /= std::max (1, cN);
        for (int i = 0; i < cN; ++i)
            coarse[(size_t) i] -= (float) mean;
        auto autocorr = [&] (int lag) -> double {
            if (lag >= cN)
                return 0.0;
            double s = 0.0;
            for (int i = lag; i < cN; ++i)
                s += (double) coarse[(size_t) i] * coarse[(size_t) (i - lag)];
            return s / (cN - lag);
        };
        const double r0 = autocorr (0);
        if (r0 <= 1.0e-9)
            return false;
        // Temps entre 60 et 240 BPM -> décalage de 25 à 100 trames (100 trames/s)
        constexpr int minLag = 25, maxLag = 100;
        for (int lag = minLag - 1; lag <= 2 * maxLag + 2; ++lag)
            ac[(size_t) lag] = autocorr (lag);
        for (int lag = minLag; lag <= maxLag; ++lag)
            score[(size_t) lag] = ac[(size_t) lag] + 0.5 * ac[(size_t) (2 * lag)] + 0.25 * (4 * lag < cN ? autocorr (4 * lag) : 0.0);

        // Les 3 meilleurs pics, et leurs rapports simples : candidats à départager par pliage
        const double lo = std::clamp (minBpm.load (std::memory_order_relaxed), 60.0, 125.0);
        int numCand = 0;
        std::array<double, 40> cand {};
        auto addCandidate = [&] (double bpm) {
            bpm = fold (bpm, lo);
            for (int i = 0; i < numCand; ++i)
                if (std::abs (cand[(size_t) i] - bpm) / bpm < 0.01)
                    return;
            if (numCand < (int) cand.size())
                cand[(size_t) numCand++] = bpm;
        };
        // Le tempo déjà trouvé reste candidat (pas de saut sur une estimation grossière ratée)
        if (current.bpm > 0.0)
            addCandidate (current.bpm);
        std::array<int, 3> peaks { -1, -1, -1 };
        for (int lag = minLag + 1; lag < maxLag; ++lag)
        {
            const double v = score[(size_t) lag];
            if (v <= score[(size_t) lag - 1] || v < score[(size_t) lag + 1])
                continue;
            for (int k = 0; k < 3; ++k)
                if (peaks[(size_t) k] < 0 || v > score[(size_t) peaks[(size_t) k]])
                {
                    for (int j = 2; j > k; --j)
                        peaks[(size_t) j] = peaks[(size_t) j - 1];
                    peaks[(size_t) k] = lag;
                    break;
                }
        }
        static constexpr double ratios[] = { 1.0, 2.0, 0.5, 1.5, 2.0 / 3.0, 4.0 / 3.0, 0.75 };
        for (int k : peaks)
        {
            if (k < 0)
                continue;
            double lag = k;
            const double a = score[(size_t) k - 1], b = score[(size_t) k], c = score[(size_t) k + 1];
            const double d = a - 2.0 * b + c;
            if (d < 0.0)
                lag += clampD (0.5 * (a - c) / d, -0.5, 0.5);
            for (double r : ratios)
                addCandidate (6000.0 / lag * r);
        }

        // --- Pliage : chaque candidat est essayé de -2 % à +2 % par pas de 0,2 %
        double bestBpm = 0.0, bestScore = -1.0e30;
        for (int i = 0; i < numCand; ++i)
            for (int s = -10; s <= 10; ++s)
            {
                const double t = cand[(size_t) i] * (1.0 + 0.002 * s);
                const double v = foldScore (t, count);
                // À hauteur presque égale, on préfère le tempo dans la plage (évite 2 x ou / 2 au bord)
                const double inRange = (t >= lo && t < 2.0 * lo) ? 1.0 : 0.97;
                if (v * inRange > bestScore)
                {
                    bestScore = v * inRange;
                    bestBpm = t;
                }
            }
        if (bestBpm <= 0.0)
            return false;
        // Affinage : on mesure l'instant exact de chaque temps des 12 dernières secondes (centre de
        // gravité des attaques autour du temps attendu) et on trace la droite qui passe au mieux par
        // ces instants : sa pente est la durée exacte du temps, au millième de BPM près.
        double p = 60.0 * frameRate / bestBpm;
        double age0 = 0.0;
        foldScore (bestBpm, count, &age0);
        for (int pass = 0; pass < 3; ++pass)
        {
            // Instants mesurés des temps, du plus récent au plus ancien
            const double half = p * 0.12;
            int numBeats = 0;
            for (int k = 0; k < (int) beatK.size(); ++k)
            {
                const double expected = age0 + k * p;
                if (expected + half >= count)
                    break;
                const int a0 = std::max (0, (int) std::ceil (expected - half)), a1 = (int) std::floor (expected + half);
                double w = 0.0, wm = 0.0;
                for (int a = a0; a <= a1; ++a)
                {
                    const double v = (double) work[(size_t) a] * work[(size_t) a]; // le pic compte plus que les bords
                    w += v;
                    wm += v * a;
                }
                if (w <= 1.0e-12)
                    continue;
                beatK[(size_t) numBeats] = k;
                beatAt[(size_t) numBeats] = wm / w;
                beatW[(size_t) numBeats] = std::sqrt (w) * std::exp (-expected / (regressionSeconds * frameRate));
                ++numBeats;
            }
            // Droite des moindres carrés. Après un changement de tempo, les temps d'avant s'écartent
            // de la droite : on s'arrête aux trois premiers temps de suite qui s'en écartent du même côté de plus de 3 trames.
            double slope = p, icept = age0;
            int used = numBeats;
            for (int fit = 0; fit < 2; ++fit)
            {
                double sw = 0.0, sk = 0.0, sm = 0.0, skk = 0.0, skm = 0.0;
                for (int i = 0; i < used; ++i)
                {
                    const double ww = beatW[(size_t) i], k = beatK[(size_t) i], m = beatAt[(size_t) i];
                    sw += ww;
                    sk += ww * k;
                    sm += ww * m;
                    skk += ww * k * k;
                    skm += ww * k * m;
                }
                const double den = sw * skk - sk * sk;
                if (sw <= 0.0 || den <= 1.0e-9)
                    break;
                slope = (sw * skm - sk * sm) / den;
                icept = (sm - slope * sk) / sw;
                int bad = 0, cut = used;
                double lastRes = 0.0;
                for (int i = 0; i < used; ++i)
                {
                    const double res = beatAt[(size_t) i] - (icept + slope * beatK[(size_t) i]);
                    bad = std::abs (res) > 3.0 && (bad == 0 || res * lastRes > 0.0) ? bad + 1 : 0;
                    lastRes = res;
                    if (bad == 3)
                    {
                        cut = std::max (8, i - 2);
                        break;
                    }
                }
                if (cut >= used)
                    break;
                used = cut;
            }
            if (std::abs (slope - p) > 0.03 * p) // mesure incohérente : on garde le pliage
                break;
            p = slope;
            age0 = icept;
        }
        // Les kicks reconnus disent quelle double-croche est le temps (s'il y en a assez de récents)
        {
            int votes[4] {};
            int total = 0;
            for (long long f : kickFrames)
            {
                const double age = (double) (written - 1 - f);
                if (f <= 0 || age < 0.0 || age >= count)
                    continue;
                double slot = (age - age0) / (p / 4.0); // en doubles-croches depuis le temps supposé
                slot -= 4.0 * std::floor (slot / 4.0);
                const int j = (int) std::lround (slot) % 4;
                if (std::abs (slot - std::round (slot)) < 0.3)
                {
                    ++votes[j];
                    ++total;
                }
            }
            int best = 0;
            for (int j = 1; j < 4; ++j)
                if (votes[j] > votes[best])
                    best = j;
            // age = age0 + j quarts : le kick tombe j doubles-croches AVANT le temps supposé
            if (best != 0 && total >= 4 && votes[best] >= 2 * votes[0] && votes[best] * 2 >= total)
                age0 += best * p / 4.0;
        }
        // Le dernier temps est tombé age0 trames avant la fin (si age0 < 0, le temps est « à venir » : un temps plus tôt)
        while (age0 < 0.0)
            age0 += p;
        age0 = std::fmod (age0, p);
        const double bpm = fold (60.0 * frameRate / p, lo);
        if (std::abs (bpm - 60.0 * frameRate / p) > 1.0e-9)
        {
            // Le tempo replié n'est pas celui mesuré (cas rare : bord de plage) : phase par pliage
            foldScore (bpm, count, &age0);
            p = 60.0 * frameRate / bpm;
        }
        const double peak = foldScore (bpm, count);
        const double age = age0;

        current.bpm = bpm;
        // Confiance : part des attaques qui tombent sur la grille des doubles-croches de ce tempo
        // (au hasard : environ 25 %) et pic net au-dessus de la moyenne
        double sum = 0.0, weights = 0.0;
        for (int a = 0; a < count; ++a)
        {
            sum += weight[(size_t) a] * work[(size_t) a];
            weights += weight[(size_t) a];
        }
        const double perBeat = sum / std::max (1.0e-9, weights / p);
        lastContrast = perBeat > 1.0e-9 ? peak / std::max (lastFit, 1.0e-3) / perBeat : 0.0;
        // Confiance : il faut à la fois des attaques sur la grille des doubles-croches de ce tempo (au
        // hasard : environ 25 %) et un pic net (le temps ressort au-dessus du reste). Une intro sans
        // rythme reste sous 0,12 (seuil du TempoFollower).
        current.confidence = peak > 0.0 ? std::clamp (std::min ((lastContrast - 0.04) / 0.1, (lastFit - 0.3) / 0.2), 0.0, 1.0) : 0.0;
        // Mix très dense (tout est compressé, les attaques se noient) : si les kicks reconnus tombent
        // régulièrement sur les temps de ce tempo, c'est une preuve suffisante.
        {
            int on = 0, total = 0;
            for (long long f : kickFrames)
            {
                const double a = (double) (written - 1 - f);
                if (f <= 0 || a < 0.0 || a >= count)
                    continue;
                double d = (a - age0) / p;
                d -= std::round (d);
                ++total;
                on += std::abs (d) * p < 0.035 * frameRate && std::abs (d) < 0.1 ? 1 : 0;
            }
            lastKickFit = total > 0 ? (double) on / total : 0.0;
            const double kickConfidence = clampD ((lastKickFit - 0.6) / 0.25, 0.0, 1.0) * clampD ((total - 6) / 4.0, 0.0, 1.0);
            current.fromKicks = current.confidence < 0.12 && kickConfidence > 0.2;
            current.confidence = std::max (current.confidence, 0.6 * kickConfidence);
        }
        // Le dernier temps est tombé « age » trames avant la fin de la dernière trame
        current.phase = std::fmod ((age + attackDelay) / p, 1.0);
        return true;
    }

    static double clampD (double v, double lo, double hi) noexcept { return std::min (hi, std::max (lo, v)); }

    static constexpr int bins = 48;
    // Mesure fine : les temps des ~3 dernières secondes comptent le plus (suit un changement de tempo)
    static constexpr double regressionSeconds = 3.0;
    // Le centre des attaques mesurées tombe environ 1 trame avant le début du kick (grave mesuré sur 20 ms)
    static constexpr double attackDelay = 0.9;
    double sr = 48000.0, hop = 240.0;
    ravie::dsp::Biquad subA, subB, punchHp, punchLp;
    std::array<float, historyFrames> onset {};
    std::array<float, historyFrames> work {};
    std::array<float, historyFrames> weight {};
    std::array<float, coarseFrames / 2> coarse {};
    std::array<double, 210> ac {};
    std::array<double, 110> score {};
    std::array<double, bins> hist {}, smooth {};
    std::array<float, 10> rawRecent {};
    std::array<double, 64> beatK {}, beatAt {}, beatW {};
    std::array<long long, 16> kickFrames {};
    int kickPos = 0;
    std::array<float, 4> subFrames {}, punchFrames {};
    long long written = 0;
    double acc = 0.0, accSub = 0.0, accPunch = 0.0, accCount = 0.0;
    float prevLog = 0.0f, prevLogSub = 0.0f, prevLogPunch = 0.0f;
    int sinceEstimate = 0;
    long long samplesAfter = 0;
    double lastFit = 0.0, lastContrast = 0.0, lastKickFit = 0.0;
    Estimate current;
};

//==============================================================================
/** L'horloge de Prism Live suit le tempo détecté : calage rapide, puis tempo tenu sans dérive. */
class TempoFollower
{
public:
    bool locked = false; // l'horloge suit un tempo sûr (affiché « CALÉ »)

    void reset() noexcept
    {
        locked = false;
        jumpVotes = 0;
        jumpCandidate = 0.0;
        steady = 0;
        lastOut = 0.0;
        phaseVotes = 0;
        uncertain = 0;
    }

    /** À chaque bloc, après TempoDetector::process : ajuste bpm et ppq (position au début du bloc).
        kicksPresent : un kick a été entendu dans les 2 dernières mesures (Analyzer). Sans kick, c'est un
        break : la basse ou les hats ne doivent pas décaler l'horloge. */
    void follow (const TempoDetector::Estimate& est, bool fresh, int n, double sampleRate, double& ppq, double& bpm,
                 bool kicksPresent = true) noexcept
    {
        if (! fresh)
            return;
        // Tempo changé ailleurs (TAP, x2, /2, Link...) : on repart de là
        if (std::abs (bpm - lastOut) > 1.0e-9)
        {
            raw = bpm;
            steady = 0;
        }
        const bool rhythm = est.confidence >= 0.12;
        if (! rhythm || ! kicksPresent)
        {
            // Plus de rythme net, ou plus de kick. Horloge calée depuis longtemps : c'est un break, on
            // tient la cadence jusqu'à 30 s sans rien changer (volant d'inertie).
            if (steady >= 8 && uncertain < 60)
            {
                ++uncertain;
                return;
            }
            if (! rhythm)
            {
                locked = false;
                steady = 0;
                return;
            }
            // Du rythme sans kick depuis longtemps (ou jamais calé) : on suit quand même
        }
        else
            uncertain = 0;
        const double d = est.bpm;
        bool take = false;
        if (std::abs (d - bpm) / bpm < 0.03)
        {
            // Même tempo : on moyenne de plus en plus (estimations déjà au centième près)
            steady = std::min (steady + 1, 12);
            // (estimation confirmée seulement par les kicks : moins précise, elle compte trois fois moins)
            const double gain = std::max (0.15, 1.0 / (1.0 + steady)) * (est.fromKicks ? 0.3 : 1.0);
            raw += (d - raw) * (locked ? gain : 1.0);
            jumpVotes = 0;
            take = true;
        }
        else
        {
            // Nouveau tempo (enchaînement, autre morceau) : il faut 3 estimations d'accord (1,5 s)
            jumpVotes = std::abs (d - jumpCandidate) / d < 0.01 ? jumpVotes + 1 : 1;
            jumpCandidate = d;
            if (jumpVotes >= 3)
            {
                raw = d;
                steady = 0;
                jumpVotes = 0;
                take = true;
            }
            else if (jumpVotes >= 2)
                locked = false;
        }
        if (! take)
            return;
        locked = true;
        // BPM rond préféré quand il est tout près (les morceaux électroniques le sont presque toujours)
        const double rounded = std::round (raw);
        bpm = std::abs (raw - rounded) < 0.05 ? rounded : raw;
        lastOut = bpm;
        // Phase : le temps détecté doit tomber sur un temps de l'horloge (fin du bloc)
        const double ppqEnd = ppq + n / sampleRate * bpm / 60.0;
        double err = est.phase - (ppqEnd - std::floor (ppqEnd));
        err -= std::round (err);
        if (steady >= 8 && std::abs (err) > 0.12)
        {
            // Horloge calée depuis longtemps et grand écart soudain : c'est presque toujours un break
            // (plus de kick, la basse ou les hats prennent le dessus). On garde la cadence (volant
            // d'inertie) ; il faut 8 s d'écart constant pour recaler (nouveau morceau mal calé).
            phaseVotes = std::abs (err - phaseCandidate) < 0.06 ? phaseVotes + 1 : 1;
            phaseCandidate = err;
            if (phaseVotes < 16)
                return;
            phaseVotes = 0;
            ppq += err;
            return;
        }
        phaseVotes = 0;
        ppq += std::clamp ((steady > 3 ? 0.35 : 0.6) * err, -0.15, 0.15);
    }

private:
    double raw = 120.0, lastOut = 0.0, jumpCandidate = 0.0, phaseCandidate = 0.0;
    int jumpVotes = 0, steady = 0, phaseVotes = 0, uncertain = 0;
};
} // namespace prism
