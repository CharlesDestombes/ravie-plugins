#pragma once

#include <ravie/dsp/Biquad.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

/*
    Analyse du son pour PRISM (thread audio, aucune allocation) :
    - KICK : il ne faut pas confondre le kick avec la basse (basse roulante, basse en contretemps,
      sub qui revient après le sidechain). Trois indices, appris sur le morceau en cours :
        1. une montée franche dans le grave (< 120 Hz) : x2 en moins de 25 ms (un sub qui revient
           doucement après le sidechain ne compte pas) ;
        2. le « punch » : un kick est une note qui tombe de ~170 Hz à ~50 Hz, il tape fort entre 100
           et 300 Hz dans ses premières millisecondes ; une note de basse, beaucoup moins ;
        3. la grille des temps (tempo de l'hôte, de Link ou détecté dans le son, voir setBeatGrid) :
           un coup sur le temps est un kick dès qu'il a le niveau habituel des kicks ; hors du temps,
           il doit avoir le niveau ET le punch des kicks du morceau (breakbeat : OK ; basse : non).
           Sans grille (tempo pas encore calé), il faut en plus trois coups « kick » régulièrement espacés.
      Le retard du son sur la grille (latence de la carte son, d'une table) est mesuré tout seul.
      Les kicks reconnus servent ensuite au tempo (TempoDetector::noteKick) et aux breaks (samplesSinceKick).
      Banc d'essai : tools/tempo-kick-test.
      Décision 12 ms après le début du coup (le temps de mesurer le punch).
    - HATS : même principe sur les aigus (> 6 kHz).
    - Bandes SUB / BASS / MID / HIGH / AIR : niveau RMS lissé, normalisé par le maximum récent
      de chaque bande -> valeurs 0..1 qui « respirent » avec la musique.
    Le résultat est publié dans des atomiques lus par le rendu graphique.
*/
namespace prism
{
enum Band
{
    sub = 0,
    bass,
    mid,
    high,
    air,
    numBands
};

#define PRISM_ANALYZER_GRID 1

struct Features
{
    std::atomic<uint32_t> kickCount { 0 }, hatCount { 0 };
    std::atomic<float> kickStrength { 0.0f }, hatStrength { 0.0f }, level { 0.0f };
    std::atomic<float> bands[numBands] {};
};

class Analyzer
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = (float) sampleRate;
        lowA.setLowpass (sampleRate, 120.0, 0.707);
        lowB.setLowpass (sampleRate, 120.0, 0.707);
        hatA.setHighpass (sampleRate, 6000.0, 0.707);
        hatB.setHighpass (sampleRate, 6000.0, 0.707);
        const double edges[numBands + 1] = { 20.0, 60.0, 250.0, 2000.0, 8000.0, 20000.0 };
        for (int b = 0; b < numBands; ++b)
        {
            bandHp[b].setHighpass (sampleRate, edges[b], 0.707);
            bandLp[b].setLowpass (sampleRate, std::min (edges[b + 1], sampleRate * 0.45), 0.707);
            bandHp[b].reset();
            bandLp[b].reset();
            bandEnv[b] = 0.0f;
            bandPeak[b] = 1.0e-4f;
        }
        punchHp.setHighpass (sampleRate, 100.0, 0.707);
        punchLp.setLowpass (sampleRate, 300.0, 0.707);
        for (auto* f : { &lowA, &lowB, &hatA, &hatB, &punchHp, &punchLp })
            f->reset();
        kd = KickDetector {};
        kd.tick = std::max (1, (int) std::lround (sampleRate / 1000.0));
        kd.window = (int) std::lround (0.018 * sampleRate);
        kd.refractory = (int) std::lround (0.09 * sampleRate);
        kd.warmup = (int) (0.25 * sampleRate);
        hat = Onset {};
        // Échauffement : le contrôle de gain a besoin d'un quart de seconde pour connaître le niveau
        hat.holdoff = (int) (0.25 * sampleRate);
        levelEnv = 0.0f;
        lowSlow = kickMusicLevel = lowMax = 0.0f;
        auto coef = [this] (float ms) { return 1.0f - std::exp (-1.0f / (ms * 0.001f * fs)); };
        levelDecay = std::exp (std::log (0.5f) / (60.0f * fs));
        referenceDecay = std::exp (std::log (0.5f) / (30.0f * fs));
        subMaxDecay = std::exp (std::log (0.5f) / 2000.0f); // par milliseconde : moitié en 2 s
        hatFastA = coef (0.5f);
        hatFastR = coef (12.0f);
        hatSlow = coef (90.0f);
        bandSmooth = coef (45.0f);
        peakDecay = std::exp (-1.0f / (3.0f * fs));
        refractoryHat = (int) (0.045f * fs);
    }

    /** Grille des temps pour le bloc qui vient : position (en temps) au début du bloc, tempo, et si on
        peut s'y fier (hôte en lecture, Link, tempo détecté calé). Sans grille, le kick se reconnaît
        seulement à son niveau et à son punch. */
    void setBeatGrid (double ppqAtBlockStart, double bpm, bool valid) noexcept
    {
        gridPpq = ppqAtBlockStart;
        gridBpm = bpm;
        gridValid = valid && bpm > 30.0;
    }

    /** Retard mesuré du son sur la grille (en temps) : un kick sur le temps k arrive à la position k + ce retard. */
    double gridOffsetBeats() const noexcept { return kd.offsetBeats; }

    /** Temps écoulé depuis le dernier kick (en échantillons), pour savoir si le morceau est dans un break. */
    long long samplesSinceKick() const noexcept { return kd.sinceKick; }

    /** Filet de sécurité : la musique joue à plein (grave aussi fort que quand les kicks passaient, ou que
        le plus fort des 30 dernières secondes) mais aucun kick n'est reconnu depuis 4 s. Ce n'est pas un
        break (le grave y baisse nettement) : c'est un kick que la détection ne reconnaît pas. L'appli fait
        alors battre les lumières sur l'horloge plutôt que de les laisser figées. */
    bool kicksMissing() const noexcept
    {
        const float usual = kickMusicLevel > 0.0f ? std::min (kickMusicLevel, lowMax) : lowMax;
        return kd.sinceKick > (long long) (4.0f * fs) && lowSlow > 1.0e-3f && lowSlow > 0.8f * usual;
    }

    /** sensitivity 0..1 : plus haut = détecte des coups plus faibles. */
    void process (const float* left, const float* right, int n, float sensitivity, Features& out) noexcept
    {
        const double beatsPerSample = gridBpm / 60.0 / fs;
        const float hatThreshold = 0.5f - sensitivity * 0.3f;
        float kickMax = 0.0f, hatMax = 0.0f;
        uint32_t kicks = 0, hats = 0;

        for (int i = 0; i < n; ++i)
        {
            const float x = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];

            const float lo = std::abs (lowB.process (lowA.process (x)));
            const float pu = std::abs (punchLp.process (punchHp.process (x)));
            float strength = 0.0f;
            if (detectKick (lo, pu, gridPpq + i * beatsPerSample, sensitivity, strength))
            {
                ++kicks;
                kickMax = std::max (kickMax, strength);
            }
            const float hi = std::abs (hatB.process (hatA.process (x)));
            if (detect (hat, hi, hatFastA, hatFastR, hatSlow, hatThreshold, 1.6f, refractoryHat))
            {
                ++hats;
                hatMax = std::max (hatMax, hat.strength);
            }

            for (int b = 0; b < numBands; ++b)
            {
                const float y = bandLp[b].process (bandHp[b].process (x));
                bandEnv[b] += (y * y - bandEnv[b]) * bandSmooth;
            }
            levelEnv += (x * x - levelEnv) * bandSmooth;
        }

        // Chaque bande est comparée à son propre maximum récent, mais jamais à moins d'un quart du
        // maximum de la bande la plus forte : une bande presque vide (une fuite de filtre) reste basse.
        float strongest = 1.0e-4f;
        for (int b = 0; b < numBands; ++b)
        {
            const float rms = std::sqrt (std::max (0.0f, bandEnv[b]));
            bandPeak[b] = std::max (rms, bandPeak[b] * std::pow (peakDecay, (float) n));
            bandPeak[b] = std::max (bandPeak[b], 1.0e-4f);
            strongest = std::max (strongest, bandPeak[b]);
        }
        for (int b = 0; b < numBands; ++b)
        {
            const float rms = std::sqrt (std::max (0.0f, bandEnv[b]));
            const float norm = std::min (1.0f, rms / std::max (bandPeak[b], strongest * 0.25f));
            const float gate = std::clamp ((rms - 2.0e-4f) * 2000.0f, 0.0f, 1.0f); // silence = 0
            out.bands[b].store (std::pow (norm, 1.5f) * gate, std::memory_order_relaxed);
        }
        out.level.store (std::sqrt (std::max (0.0f, levelEnv)), std::memory_order_relaxed);
        // Niveau du grave (moyenne sur 1 s), celui des passages avec kick, et le plus fort récent
        {
            const float low = std::sqrt (std::max (0.0f, bandEnv[0] + bandEnv[1]));
            lowSlow += (low - lowSlow) * std::min (1.0f, (float) n / fs);
            kickMusicLevel *= std::pow (levelDecay, (float) n);
            if (kd.sinceKick < (long long) (0.5f * fs))
                kickMusicLevel = std::max (kickMusicLevel, lowSlow);
            lowMax = std::max (lowSlow, lowMax * std::pow (referenceDecay, (float) n));
        }
        if (kicks > 0)
        {
            out.kickStrength.store (kickMax, std::memory_order_relaxed);
            out.kickCount.fetch_add (kicks, std::memory_order_release);
        }
        if (hats > 0)
        {
            out.hatStrength.store (hatMax, std::memory_order_relaxed);
            out.hatCount.fetch_add (hats, std::memory_order_release);
        }
    }

private:
    struct Onset
    {
        float fast = 0.0f, slow = 0.0f, peak = 1.0e-4f, strength = 0.0f, hitLevel = 0.0f;
        int holdoff = 0;
        bool armed = true;
    };

    struct KickDetector
    {
        // Enveloppes sans ondulation : maximum de |x| par milliseconde, puis maximum glissant sur 12 ms
        // (grave : une demi-période de 40 Hz) et 6 ms (punch)
        static constexpr int histSize = 48;
        std::array<float, histSize> subMs {}, punchMs {}, subEnv {}, punchEnv {};
        float curSub = 0.0f, curPunch = 0.0f;
        int histPos = 0, tickCount = 0, tick = 48;
        // Coup en cours d'examen
        bool examining = false;
        int examLeft = 0, window = 576;
        float peakSub = 0.0f, peakPunch = 0.0f, startPunch = 0.0f;
        double startPpq = 0.0;
        bool startGrid = false;
        // Repères (voir decideKick) et retard du son sur la grille
        static constexpr int historySize = 24;
        std::array<float, historySize> history {};
        std::array<long long, historySize> historyClock {};
        int historyPos = 0, historyCount = 0;
        float reference = 0.0f, kickLevel = 0.0f;
        double offsetBeats = 0.0;
        int learned = 0, candidates = 0;
        std::array<long long, 8> strongTimes {}; // coups « kick » sans grille (horloge en échantillons)
        int strongPos = 0;
        // Coups nets et réguliers qui ne passent pas (le niveau du morceau a changé)
        long long streakClock = 0, streakGap = 0;
        float streakForce = 0.0f;
        int streak = 0;
        int holdoff = 0, refractory = 4320, warmup = 12000;
        float subMax = 0.0f;
        long long sinceKick = 1LL << 40, clock = 0;
    };

    bool detectKick (float lo, float pu, double ppqNow, float sensitivity, float& strength) noexcept
    {
        auto& k = kd;
        k.curSub = std::max (k.curSub, lo);
        k.curPunch = std::max (k.curPunch, pu);
        ++k.sinceKick;
        ++k.clock;
        if (k.holdoff > 0)
            --k.holdoff;
        if (k.warmup > 0)
            --k.warmup;
        // Les repères se perdent lentement (break, morceau plus calme)
        k.reference *= referenceDecay;
        k.kickLevel *= levelDecay;

        bool hit = false;
        if (++k.tickCount < k.tick)
            return false;
        k.tickCount = 0;
        const int n = KickDetector::histSize;
        k.subMs[(size_t) k.histPos] = k.curSub;
        k.punchMs[(size_t) k.histPos] = k.curPunch;
        k.curSub = k.curPunch = 0.0f;
        float sub = 0.0f, punch = 0.0f;
        for (int j = 0; j < 12; ++j)
            sub = std::max (sub, k.subMs[(size_t) ((k.histPos - j + n) % n)]);
        for (int j = 0; j < 6; ++j)
            punch = std::max (punch, k.punchMs[(size_t) ((k.histPos - j + n) % n)]);
        // Creux des 30 dernières ms (avant cette milliseconde)
        float lowSub = 1.0e9f, lowPunch = 1.0e9f;
        for (int j = 1; j <= 30; ++j)
        {
            lowSub = std::min (lowSub, k.subEnv[(size_t) ((k.histPos - j + n) % n)]);
            lowPunch = std::min (lowPunch, k.punchEnv[(size_t) ((k.histPos - j + n) % n)]);
        }
        k.subEnv[(size_t) k.histPos] = sub;
        k.punchEnv[(size_t) k.histPos] = punch;
        k.histPos = (k.histPos + 1) % n;

        if (k.examining)
        {
            // Un vrai coup qui démarre pendant l'examen d'un coup plus faible (souvent une note de basse
            // juste avant le kick) : on repart de lui, sinon le kick serait vu en retard ou pas du tout.
            if (punch > 2.5f * std::max (k.startPunch, 1.0e-4f) && punch > k.peakPunch && sub > 0.15f * k.subMax)
            {
                k.examLeft = k.window;
                k.peakSub = sub;
                k.peakPunch = k.startPunch = punch;
                k.startPpq = ppqNow;
                k.startGrid = gridValid;
                return false;
            }
            k.peakSub = std::max (k.peakSub, sub);
            k.peakPunch = std::max (k.peakPunch, punch);
            k.examLeft -= k.tick;
            if (k.examLeft <= 0)
            {
                k.examining = false;
                hit = decideKick (sensitivity, strength);
                if (! hit)
                    k.holdoff = k.refractory / 6; // même coup : pas de deuxième examen
            }
            return hit;
        }
        // Début d'un coup : le grave double vite, ou le punch monte (x2,5) avec du grave
        // Le grave du coup doit compter : au moins 20 % du plus fort grave des 2 dernières secondes
        k.subMax = std::max (sub, k.subMax * subMaxDecay);
        const float floorLevel = std::max (1.0e-3f, 0.15f * k.subMax);
        // Attaque rapide : le kick double en quelques ms ; une note de basse lente (nappe, intro) non
        const float sub6 = k.subEnv[(size_t) ((k.histPos - 7 + n) % n)];
        const bool subRise = sub > 2.0f * std::max (lowSub, 1.0e-4f) && sub > 1.4f * sub6;
        // (sur un sub continu, le sidechain fait même baisser le grave au moment du kick : seul le punch monte)
        const bool punchRise = punch > 2.5f * std::max (lowPunch, 1.0e-4f);
        if (k.holdoff == 0 && k.warmup == 0 && sub > floorLevel && (subRise || punchRise))
        {
            k.examining = true;
            k.examLeft = k.window;
            k.peakSub = sub;
            k.peakPunch = k.startPunch = punch;
            k.startPpq = ppqNow;
            k.startGrid = gridValid;
        }
        return false;
    }

    bool decideKick (float sensitivity, float& strength) noexcept
    {
        auto& k = kd;
        // Force « kick » d'un coup : son punch (100-300 Hz), jamais plus que 2,5 fois son grave, et un peu
        // moins si le punch est faible devant le grave. Une note de basse, même aussi grave et forte qu'un
        // kick, a peu de punch ; un bruit sans grave (caisse claire, voix, intro filtrée) n'a pas de grave.
        const float ratio = k.peakPunch / std::max (k.peakSub, 1.0e-6f);
        const float force = std::min (k.peakPunch, 2.5f * k.peakSub) * std::sqrt (std::clamp (ratio, 0.3f, 1.2f) / 1.2f);

        // Trois repères, dont aucun ne peut rester bloqué :
        //  - contraste : la force comparée aux coups graves des dernières secondes (médiane des 24 derniers),
        //    un kick sort nettement du lot ;
        //  - niveau du kick : moyenne des kicks reconnus, oubliée de moitié en 60 s ; une note de basse dans
        //    un break, bien plus faible, ne passe pas pour un kick ;
        //  - plus fort coup récent (tous coups confondus), pour ignorer les miettes.
        float sorted[KickDetector::historySize];
        int count = 0;
        const long long now = k.clock - k.window, maxAge = (long long) (1.5 * fs);
        for (int i = 0; i < std::min (k.historyCount, KickDetector::historySize); ++i)
            if (now - k.historyClock[(size_t) i] < maxAge)
                sorted[count++] = k.history[(size_t) i];
        float median = force;
        if (count >= 4)
        {
            std::nth_element (sorted, sorted + count / 2, sorted + count);
            median = sorted[count / 2];
        }
        k.history[(size_t) k.historyPos] = force;
        k.historyClock[(size_t) k.historyPos] = now;
        k.historyPos = (k.historyPos + 1) % KickDetector::historySize;
        ++k.historyCount;
        const float contrast = count >= 4 ? force / std::max (median, 1.0e-7f) : 1.0f;
        if (force > k.reference)
            k.reference = k.reference <= 0.0f ? force : k.reference + 0.5f * (force - k.reference);
        const float relLevel = k.kickLevel > 0.0f ? force / k.kickLevel : 1.0f;

        // Écart à la grille (en temps), retard du son déjà retiré
        double gridError = 1.0;
        if (k.startGrid)
        {
            double d = k.startPpq - k.offsetBeats;
            d -= std::floor (d + 0.5);
            gridError = std::abs (d);
        }
        const double beatSeconds = gridBpm > 30.0 ? 60.0 / gridBpm : 0.5;
        const bool onBeat = k.startGrid && gridError * beatSeconds < 0.035 && gridError < 0.15;
        // Bouton SENS : seuils x1,12 (0 %) à x0,88 (100 %), x1 au milieu (effet volontairement modéré)
        const float m = 1.12f - 0.24f * std::clamp (sensitivity, 0.0f, 1.0f);
        const bool audible = k.peakSub > 3.0e-3f && force > 0.08f * k.reference;
        bool accept;
        if (onBeat) // sur le temps : il suffit de sortir du lot ou d'avoir le niveau habituel
            accept = relLevel > 0.4f * m && (contrast > 1.5f * m || relLevel > 0.8f * m);
        else if (k.startGrid) // hors du temps (roulement, kick décalé) : il faut tout
            accept = relLevel > 0.8f * m && contrast > 2.0f * m;
        else // sans grille : un vrai kick, et un rythme (trois coups régulièrement espacés) ; au tout
             // début, quand le contraste n'a pas encore de sens, les coups les plus forts
            accept = relLevel > 0.6f * m && (contrast > 1.6f * m || (k.historyCount < 16 && force > 0.6f * k.reference)) && periodic (true);
        // Roulement de kicks (montée avant le drop) : des coups serrés, tous au niveau des kicks reconnus
        // et parmi les plus forts récents. Ils ne sortent pas du lot (ils SONT le lot) ni de la grille.
        if (! accept && k.learned >= 2 && relLevel > 0.9f * m && relLevel < 1.5f && force > 0.8f * k.reference && contrast > 0.9f
            && k.sinceKick < (long long) (0.6f * fs) && (! k.startGrid || (k.sinceKick < (long long) (0.16f * fs) && relLevel > 0.95f * m)))
            accept = true;
        accept = accept && audible;

        // Le morceau a changé de niveau (le DJ baisse la voie, morceau plus calme) : 3 coups de suite qui
        // sortent nettement du lot, sur le temps et de force égale, redeviennent le niveau du kick.
        bool reanchor = false;
        if (! accept && audible && contrast > 2.0f && (onBeat || ! k.startGrid))
        {
            const long long gap = now - k.streakClock;
            const bool next = gap > (long long) (0.25 * fs) && gap < (long long) (0.75 * fs)
                              && (onBeat || k.streakGap == 0 || std::llabs (gap - k.streakGap) < (long long) (0.025 * fs))
                              && force > 0.7f * k.streakForce && force < 1.4f * k.streakForce;
            k.streak = next ? k.streak + 1 : 1;
            k.streakGap = next ? gap : 0;
            k.streakClock = now;
            k.streakForce = force;
            if (k.streak >= 3)
            {
                reanchor = accept = true;
                k.kickLevel = force;
                k.streak = 0;
            }
        }
#ifdef PRISM_KICK_TRACE
        PRISM_KICK_TRACE (k, force, relLevel, contrast, onBeat, gridError, accept);
#endif
        ++k.candidates;
        if (! accept)
            return false;
        if (! reanchor)
            k.kickLevel = k.kickLevel <= 0.0f ? force : k.kickLevel + 0.25f * (force - k.kickLevel);
        ++k.learned;
        if (k.startGrid && relLevel > 0.6f)
        {
            double d = k.startPpq;
            d -= std::floor (d + 0.5);
            if (std::abs (d - k.offsetBeats) * beatSeconds < 0.06)
                k.offsetBeats += 0.1 * (d - k.offsetBeats);
        }
        // Un deuxième coup accepté moins de 90 ms après le précédent est le même kick : on ne recompte pas.
        const bool sameKick = k.sinceKick < (long long) k.refractory + k.window;
        k.holdoff = k.refractory / 6;
        k.sinceKick = 0;
        if (sameKick)
            return false;
        strength = std::clamp (relLevel, 0.0f, 1.0f);
        return true;
    }

    // Sans grille : ce coup tombe-t-il dans un rythme régulier avec les coups « kick » récents ?
    bool periodic (bool remember) noexcept
    {
        auto& k = kd;
        const long long now = k.clock - k.window;
        const long long tol = (long long) (0.025 * fs);
        bool found = false;
        for (int j = 0; j < (int) k.strongTimes.size() && ! found; ++j)
        {
            const long long tj = k.strongTimes[(size_t) j];
            if (tj <= 0)
                continue;
            for (int i = 0; i < (int) k.strongTimes.size(); ++i)
            {
                const long long ti = k.strongTimes[(size_t) i], interval = tj - ti;
                if (ti <= 0 || interval < (long long) (0.2 * fs) || interval > (long long) (1.1 * fs))
                    continue;
                const long long gap = now - tj;
                if (std::llabs (gap - interval) < tol || std::llabs (gap - 2 * interval) < tol)
                {
                    found = true;
                    break;
                }
            }
        }
        if (remember)
        {
            k.strongTimes[(size_t) k.strongPos] = now;
            k.strongPos = (k.strongPos + 1) % (int) k.strongTimes.size();
        }
        return found;
    }

    bool detect (Onset& o, float x, float fastA, float fastR, float slowC, float threshold, float ratio, int refractory) noexcept
    {
        o.fast += (x - o.fast) * (x > o.fast ? fastA : fastR);
        o.slow += (o.fast - o.slow) * slowC;
        o.peak = std::max (o.fast, o.peak * peakDecay);
        o.peak = std::max (o.peak, 1.0e-4f);
        if (o.holdoff > 0)
            --o.holdoff;
        // Ré-armement : l'enveloppe doit redescendre avant un nouveau coup, soit sous la moyenne,
        // soit nettement sous le sommet du coup précédent (indispensable pour les roulements rapides
        // où les coups se chevauchent)
        if (! o.armed)
        {
            o.hitLevel = std::max (o.hitLevel, o.fast);
            if (o.fast < o.slow * 1.05f || o.fast < o.hitLevel * 0.7f)
                o.armed = true;
        }
        if (o.armed && o.holdoff == 0 && o.fast > o.slow * ratio * (o.fast > o.hitLevel * 0.9f ? 0.85f : 1.0f) && o.fast > o.peak * threshold && o.fast > 1.0e-3f)
        {
            o.armed = false;
            o.hitLevel = o.fast;
            o.holdoff = refractory;
            o.strength = std::clamp (o.fast / o.peak, 0.0f, 1.0f);
            return true;
        }
        return false;
    }

    float fs = 48000.0f;
    ravie::dsp::Biquad lowA, lowB, hatA, hatB, punchHp, punchLp;
    KickDetector kd;
    double gridPpq = 0.0, gridBpm = 120.0;
    bool gridValid = false;
    float levelDecay = 0.99999f, referenceDecay = 0.99999f, subMaxDecay = 0.9997f;
    ravie::dsp::Biquad bandHp[numBands], bandLp[numBands];
    float bandEnv[numBands] {}, bandPeak[numBands] {};
    float levelEnv = 0.0f;
    float lowSlow = 0.0f, kickMusicLevel = 0.0f, lowMax = 0.0f;
    Onset hat;

    float hatFastA = 0.1f, hatFastR = 0.01f, hatSlow = 0.001f;
    float bandSmooth = 0.001f, peakDecay = 0.9999f;
    int refractoryHat = 2000;
};
} // namespace prism
