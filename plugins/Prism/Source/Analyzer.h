#pragma once

#include <ravie/dsp/Biquad.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

/*
    Analyse du son pour PRISM (thread audio, aucune allocation) :
    - KICK : bande grave (< 120 Hz), enveloppe rapide comparée à une enveloppe lente.
      Un coup = l'enveloppe rapide dépasse nettement la lente, au-dessus d'un seuil relatif
      au niveau récent (contrôle automatique de gain : marche quel que soit le volume).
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
        for (auto* f : { &lowA, &lowB, &hatA, &hatB })
            f->reset();
        kick = Onset {};
        hat = Onset {};
        // Échauffement : le contrôle de gain a besoin d'un quart de seconde pour connaître le niveau
        kick.holdoff = hat.holdoff = (int) (0.25 * sampleRate);
        levelEnv = 0.0f;
        auto coef = [this] (float ms) { return 1.0f - std::exp (-1.0f / (ms * 0.001f * fs)); };
        kickFastA = coef (1.0f);
        kickFastR = coef (35.0f);
        kickSlow = coef (180.0f);
        hatFastA = coef (0.5f);
        hatFastR = coef (12.0f);
        hatSlow = coef (90.0f);
        bandSmooth = coef (45.0f);
        peakDecay = std::exp (-1.0f / (3.0f * fs));
        refractoryKick = (int) (0.11f * fs);
        refractoryHat = (int) (0.045f * fs);
    }

    /** sensitivity 0..1 : plus haut = détecte des coups plus faibles. */
    void process (const float* left, const float* right, int n, float sensitivity, Features& out) noexcept
    {
        const float kickThreshold = 0.42f - sensitivity * 0.3f;
        const float hatThreshold = 0.5f - sensitivity * 0.3f;
        float kickMax = 0.0f, hatMax = 0.0f;
        uint32_t kicks = 0, hats = 0;

        for (int i = 0; i < n; ++i)
        {
            const float x = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];

            const float lo = std::abs (lowB.process (lowA.process (x)));
            if (detect (kick, lo, kickFastA, kickFastR, kickSlow, kickThreshold, 1.45f, refractoryKick))
            {
                ++kicks;
                kickMax = std::max (kickMax, kick.strength);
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
    ravie::dsp::Biquad lowA, lowB, hatA, hatB;
    ravie::dsp::Biquad bandHp[numBands], bandLp[numBands];
    float bandEnv[numBands] {}, bandPeak[numBands] {};
    float levelEnv = 0.0f;
    Onset kick, hat;
    float kickFastA = 0.1f, kickFastR = 0.01f, kickSlow = 0.001f;
    float hatFastA = 0.1f, hatFastR = 0.01f, hatSlow = 0.001f;
    float bandSmooth = 0.001f, peakDecay = 0.9999f;
    int refractoryKick = 4800, refractoryHat = 2000;
};
} // namespace prism
