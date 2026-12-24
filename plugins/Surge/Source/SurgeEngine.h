#pragma once

#include <ravie/dsp/PolyBlepOscillator.h>
#include <ravie/dsp/Random.h>
#include <ravie/dsp/SupersawSpread.h>

#include <algorithm>
#include <array>
#include <cmath>

/*
    Moteur de SURGE : un « riser » qui monte du début à la fin de sa durée (progression p de 0 à 1),
    en 4 couches : souffle filtré qui s'ouvre, supersaw qui monte en hauteur, roulement de caisse claire
    qui accélère (noires → croches → doubles → triples-croches) et, à l'arrivée, un IMPACT (grave + crash).
    Le moteur ne connaît pas le temps : le processeur lui donne p et le nombre de temps écoulés.
*/
namespace surge
{
constexpr float twoPi = 6.28318530718f;

struct Settings
{
    float curve = 0.5f;
    float noiseLevel = 0.7f, noiseFrom = 300.0f, noiseTo = 14000.0f, noiseReso = 0.4f;
    float toneLevel = 0.5f, toneRange = 24.0f, detune = 0.5f;
    bool jpDetune = false; // écarts irréguliers façon JP-8000 (ravie/dsp/SupersawSpread.h)
    float rollLevel = 0.4f, accel = 0.3f, width = 0.8f;
    float impactLevel = 0.6f, impactDecay = 1.5f;

    // Roulement : RAMP (accélère tout seul) ou GRID (16 pas répartis sur la montée)
    bool rollGrid = false;
    std::array<int, 16> rollSteps {}; // 0 = rien, n = 2^(n-1) coups dans le pas (1, 2, 4, 8, 16)
    double riseBeats = 16.0;          // durée de la montée en temps (pour la grille)
    float rollPitch = 0.0f;           // demi-tons
    float rollDecay = 0.05f;          // secondes
    float rollBuild = 1.0f;           // 1 = le roulement suit le volume de la montée, 0 = fort dès le début

    // Descente après l'impact (downlifter) : souffle qui se referme + grave qui plonge
    float fallLevel = 0.0f;
    float fallSeconds = 2.0f;
};

/** Progression façonnée : CURVE 0 = linéaire, 1 = départ lent et fin qui s'emballe. */
inline float shapeProgress (float p, float curve) noexcept
{
    const float k = curve * 6.0f;
    p = std::clamp (p, 0.0f, 1.0f);
    return k < 1.0e-3f ? p : (std::exp (k * p) - 1.0f) / (std::exp (k) - 1.0f);
}

/** Division du roulement (en temps) selon la progression. */
inline double rollDivision (float p) noexcept { return p < 0.5f ? 1.0 : (p < 0.75f ? 0.5 : (p < 0.875f ? 0.25 : 0.125)); }

constexpr int numRollSteps = 16;

/** Nombre de coups d'un pas de la grille (état 0..5 -> 0, 1, 2, 4, 8, 16). */
inline int hitsForState (int state) noexcept { return state <= 0 ? 0 : 1 << (std::min (state, 5) - 1); }

/** Grille par défaut = la rampe classique sur 4 mesures (8 noires, 4 croches, 2 doubles, 2 triples). */
inline std::array<int, numRollSteps> defaultRollGrid() noexcept { return { 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 4, 4 }; }

/**
    Numéro du coup de roulement en cours, à `beats` temps du début d'une montée de `riseBeats` temps
    (-1 = pas de coup ici). Un nouveau numéro = un nouveau coup.
*/
inline long long rollHitIndex (const Settings& s, float p, double beats) noexcept
{
    if (! s.rollGrid)
    {
        const double div = rollDivision (p);
        return (long long) std::floor (beats / div + 1.0e-6);
    }
    const double stepLen = std::max (1.0e-3, s.riseBeats / numRollSteps);
    const int step = std::clamp ((int) std::floor (beats / stepLen + 1.0e-6), 0, numRollSteps - 1);
    const int hits = hitsForState (s.rollSteps[(size_t) step]);
    if (hits == 0)
        return -1;
    const double inStep = std::max (0.0, beats - step * stepLen);
    const int hit = std::clamp ((int) std::floor (inStep / (stepLen / hits) + 1.0e-6), 0, hits - 1);
    return (long long) step * 32 + hit;
}

/** Filtre d'état variable (Simper) : passe-bas et passe-haut. */
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f, g = 0.1f, k = 1.4f, a1 = 0.5f, a2 = 0.1f;
    void set (float hz, float reso, float fs) noexcept
    {
        g = std::tan (3.14159265f * std::clamp (hz, 20.0f, fs * 0.45f) / fs);
        k = 2.0f - 1.85f * std::clamp (reso, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
    }
    void process (float x, float& lp, float& hp) noexcept
    {
        const float v1 = a1 * ic1 + a2 * (x - ic2);
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        hp = x - k * v1 - v2;
    }
    void reset() noexcept { ic1 = ic2 = 0.0f; }
};

class Engine
{
public:
    static constexpr int numSaws = 5;

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        reset();
    }

    void reset()
    {
        for (auto* f : { &noiseL, &noiseR, &toneL, &toneR, &snareHp, &crashL, &crashR })
            f->reset();
        rising = false;
        fade = 0.0f;
        snareEnv = 0.0f;
        impactAge = -1.0f;
        lastRollIndex = -1;
        lastBeats = 0.0;
        tremPhase = 0.0;
        fallAge = -1.0f;
        fallL.reset();
        fallR.reset();
    }

    void setSettings (const Settings& s) noexcept { settings = s; }

    /** Démarre une montée (base = note MIDI de la supersaw au départ). */
    void startRise (int baseNote) noexcept
    {
        base = baseNote;
        if (! rising)
            for (int i = 0; i < numSaws; ++i)
                saws[(size_t) i].reset (rng.next01());
        rising = true;
        lastRollIndex = -1;
        lastBeats = 0.0;
        tremPhase = 0.0;
    }

    /** Arrête la montée (fondu de 30 ms), avec ou sans impact. */
    void stopRise (bool impact) noexcept
    {
        rising = false;
        if (impact)
            triggerImpact();
    }

    void triggerImpact() noexcept
    {
        impactAge = 0.0f;
        boomPhase = 0.0f;
        crashL.reset();
        crashR.reset();
        if (settings.fallLevel > 0.0f)
        {
            fallAge = 0.0f;
            fallPhase = 0.0f;
            fallL.reset();
            fallR.reset();
        }
    }

    bool isRising() const noexcept { return rising; }
    float getLevel() const noexcept { return fade; }

    /** p = progression 0..1, beats = temps écoulés depuis le début de la montée. */
    void render (float p, double beats, float& outL, float& outR) noexcept
    {
        float l = 0.0f, r = 0.0f;
        fade += ((rising ? 1.0f : 0.0f) - fade) * (rising ? 0.02f : 0.0015f) * (48000.0f / fs);
        if (fade > 1.0e-4f)
            renderRise (p, beats, l, r);
        if (impactAge >= 0.0f)
            renderImpact (l, r);
        if (fallAge >= 0.0f)
            renderFall (l, r);
        outL += l * 0.6f; // marge : le limiteur de sécurité ne sert qu'en cas extrême
        outR += r * 0.6f;
    }

private:
    void renderRise (float p, double beats, float& l, float& r) noexcept
    {
        const auto& s = settings;
        const float sp = shapeProgress (p, s.curve);
        const float volume = (0.06f + 0.94f * sp) * fade;
        const float width = s.width * (0.2f + 0.8f * sp);

        // Coefficients des filtres mis à jour toutes les 16 valeurs
        if (--coefCountdown <= 0)
        {
            coefCountdown = 16;
            const float cutoff = s.noiseFrom * std::pow (std::max (1.0f, s.noiseTo) / std::max (1.0f, s.noiseFrom), sp);
            noiseL.set (cutoff, s.noiseReso, fs);
            noiseR.set (cutoff, s.noiseReso, fs);
            toneL.set (std::min (fs * 0.45f, cutoff * 1.5f + 400.0f), 0.1f, fs);
            toneR.set (std::min (fs * 0.45f, cutoff * 1.5f + 400.0f), 0.1f, fs);
            snareHp.set (900.0f, 0.0f, fs);
            snareHz = 190.0f * std::exp2 (s.rollPitch / 12.0f);
            snareDecayCoef = std::exp (-1.0f / (std::max (0.005f, s.rollDecay) * fs));
            const float semis = s.toneRange * sp;
            for (int i = 0; i < numSaws; ++i)
            {
                const float place = s.jpDetune ? ravie::dsp::jpSawPosition (i, numSaws) : ((float) i - 2.0f) * 0.5f;
                const float cents = s.detune * 28.0f * place;
                const float hz = 440.0f * std::exp2 (((float) base - 69.0f + semis + cents * 0.01f) / 12.0f);
                saws[(size_t) i].setPhaseIncrement (std::min (0.45f, hz / fs));
            }
        }

        // 1. Souffle : deux bruits blancs (largeur stéréo qui grandit), passe-bas résonant qui s'ouvre
        float lp, hp;
        const float n1 = rng.nextBipolar(), n2 = rng.nextBipolar();
        noiseL.process (n1, lp, hp);
        float nl = lp;
        noiseR.process (n1 + (n2 - n1) * width, lp, hp);
        float nr = lp;
        l += nl * s.noiseLevel * 0.5f;
        r += nr * s.noiseLevel * 0.5f;

        // 2. Supersaw qui monte : 5 dents de scie désaccordées, réparties en stéréo
        float sl = 0.0f, sr = 0.0f;
        for (int i = 0; i < numSaws; ++i)
        {
            const float v = saws[(size_t) i].process().saw;
            const float pan = width * ((float) i - 2.0f) * 0.5f;
            sl += v * (1.0f - pan) * 0.5f;
            sr += v * (1.0f + pan) * 0.5f;
        }
        toneL.process (sl, lp, hp);
        sl = lp;
        toneR.process (sr, lp, hp);
        sr = lp;
        l += sl * s.toneLevel * 0.35f;
        r += sr * s.toneLevel * 0.35f;

        // 3. Tremolo qui accélère (de la noire à la triple-croche) sur souffle + supersaw
        const double dBeats = std::max (0.0, beats - lastBeats);
        lastBeats = beats;
        tremPhase += dBeats * std::exp2 (3.0f * sp);
        const float trem = 1.0f - s.accel * (0.5f - 0.5f * std::cos (twoPi * (float) (tremPhase - std::floor (tremPhase))));
        l *= trem;
        r *= trem;

        l *= volume;
        r *= volume;

        // 4. Roulement de caisse claire : RAMP = un coup à chaque division, qui se resserre ;
        //    GRID = les coups dessinés dans les 16 pas. ROLL BUILD règle s'il grandit avec la montée.
        const auto index = rollHitIndex (s, p, beats);
        if (rising && index != lastRollIndex)
        {
            lastRollIndex = index;
            if (index >= 0)
            {
                snareEnv = 1.0f;
                snarePhase = 0.0f;
            }
        }
        if (snareEnv > 1.0e-4f && s.rollLevel > 0.0f)
        {
            float shp, slp;
            snareHp.process (rng.nextBipolar(), slp, shp);
            snarePhase += snareHz * std::exp2 (sp) / fs;
            snarePhase -= std::floor (snarePhase);
            const float body = std::sin (twoPi * snarePhase) * snareEnv * snareEnv;
            const float built = (0.35f + 0.65f * sp) * (0.06f + 0.94f * sp);
            const float gain = fade * (s.rollBuild * built + (1.0f - s.rollBuild) * 0.8f);
            const float hit = (shp * 0.8f + body * 0.6f) * snareEnv * s.rollLevel * gain;
            l += hit;
            r += hit;
            snareEnv *= snareDecayCoef;
        }
    }

    void renderImpact (float& l, float& r) noexcept
    {
        const auto& s = settings;
        const float t = impactAge / fs;
        impactAge += 1.0f;
        if (t > s.impactDecay * 5.0f)
        {
            impactAge = -1.0f;
            return;
        }
        // Grave qui tombe de 110 à 38 Hz + crash (bruit qui s'assombrit)
        boomPhase += (38.0f + 72.0f * std::exp (-t * 9.0f)) / fs;
        boomPhase -= std::floor (boomPhase);
        const float boom = std::sin (twoPi * boomPhase) * std::exp (-t / (s.impactDecay * 0.45f)) * std::min (1.0f, t / 0.001f);
        const float crashCut = 2000.0f + 10000.0f * std::exp (-t * 2.0f);
        crashL.set (crashCut, 0.0f, fs);
        crashR.set (crashCut, 0.0f, fs);
        float lp, hp;
        crashL.process (rng.nextBipolar(), lp, hp);
        const float cl = lp;
        crashR.process (rng.nextBipolar(), lp, hp);
        const float cr = lp;
        const float crashEnv = std::exp (-t / (s.impactDecay * 0.3f)) * 0.5f;
        l += (boom * 0.8f + cl * crashEnv) * s.impactLevel;
        r += (boom * 0.8f + cr * crashEnv) * s.impactLevel;
    }

    /** Downlifter : le souffle se referme de END HZ à START HZ, un grave plonge de 400 à 40 Hz. Son propre
        générateur de bruit, pour ne rien changer au reste du son quand il est éteint. */
    void renderFall (float& l, float& r) noexcept
    {
        const auto& s = settings;
        const float len = std::max (0.05f, s.fallSeconds);
        const float u = fallAge / (len * fs);
        fallAge += 1.0f;
        if (u >= 1.0f)
        {
            fallAge = -1.0f;
            return;
        }
        if (--fallCountdown <= 0)
        {
            fallCountdown = 16;
            const float cutoff = s.noiseTo * std::pow (std::max (1.0f, s.noiseFrom) / std::max (1.0f, s.noiseTo), std::sqrt (u));
            fallL.set (cutoff, s.noiseReso * 0.8f, fs);
            fallR.set (cutoff, s.noiseReso * 0.8f, fs);
        }
        const float env = (1.0f - u) * (1.0f - u) * std::min (1.0f, fallAge / (0.004f * fs));
        float lp, hp;
        fallL.process (fallRng.nextBipolar(), lp, hp);
        const float nl = lp;
        fallR.process (fallRng.nextBipolar(), lp, hp);
        const float nr = lp;
        fallPhase += 400.0f * std::exp2 (-3.32f * u) / fs;
        fallPhase -= std::floor (fallPhase);
        const float sub = std::sin (twoPi * fallPhase) * 0.5f;
        l += (nl * 0.5f + sub) * env * s.fallLevel;
        r += (nr * 0.5f + sub) * env * s.fallLevel;
    }

    Settings settings;
    float fs = 48000.0f;
    ravie::dsp::FastRandom rng { 0x5E7Eu };
    std::array<ravie::dsp::PolyBlepOscillator, numSaws> saws;
    Svf noiseL, noiseR, toneL, toneR, snareHp, crashL, crashR, fallL, fallR;
    ravie::dsp::FastRandom fallRng { 0xFA11u };
    float fallAge = -1.0f, fallPhase = 0.0f;
    int fallCountdown = 0;
    int base = 57, coefCountdown = 0;
    bool rising = false;
    float snareHz = 190.0f, snareDecayCoef = 0.9996f;
    float fade = 0.0f, snareEnv = 0.0f, snarePhase = 0.0f, impactAge = -1.0f, boomPhase = 0.0f;
    long long lastRollIndex = -1;
    double lastBeats = 0.0, tremPhase = 0.0;
};
} // namespace surge
