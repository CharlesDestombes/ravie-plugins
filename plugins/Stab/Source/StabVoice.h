#pragma once

#include "Sources.h"

#include <algorithm>
#include <array>
#include <cmath>

/*
    Une voix de STAB : lecture du sample en REPITCH (vitesse = hauteur, comme un vieil échantillonneur)
    ou en STRETCH (grains superposés : hauteur et durée indépendantes, avec le grain métallique des
    time-stretch des années 90), enveloppe de volume, filtre passe-bas résonant à enveloppe.
*/
namespace stab
{
struct VoiceSettings
{
    bool stretch = false, reverse = false, oneShot = true;
    double speed = 1.0;        // STRETCH : vitesse de lecture (1 = durée d'origine)
    double grainSamples = 2000; // STRETCH : taille d'un grain (échantillons de sortie)
    double start = 0.0, end = 1.0; // zone jouée (fraction du sample)
    float attack = 0.001f, decay = 4.0f, sustain = 1.0f, release = 0.08f; // secondes / niveau
    bool sliced = false; // tranche d'un sample : jouée à sa hauteur d'origine, quelle que soit la touche
    float cutoff = 20000.0f, reso = 0.0f, fenv = 0.0f, fdecay = 0.3f;   // Hz, 0..1, -1..1 (octaves x 6), s
};

class Voice
{
public:
    bool isActive() const noexcept { return active; }
    int getNote() const noexcept { return note; }
    int getKey() const noexcept { return key; }
    bool isSliced() const noexcept { return settings.sliced; }
    bool isReleased() const noexcept { return released; }
    uint64_t getAge() const noexcept { return startedAt; }
    /** Dernière sortie (pour éteindre en douceur une voix volée). */
    float getLastLeft() const noexcept { return lastL; }
    float getLastRight() const noexcept { return lastR; }
    /** Position de lecture (fraction du sample), pour l'affichage. */
    /** Début de la zone jouée (fraction du sample), pour l'affichage. */
    double getStart() const noexcept { return settings.start; }
    double getPosition() const noexcept { return sample != nullptr && sample->length() > 0 ? timeline / sample->length() : 0.0; }

    void start (const SamplePtr& s, int playedKey, int voiceNote, float velocity, float panPos, const VoiceSettings& vs, double hostRate, uint64_t order)
    {
        sample = s;
        if (sample == nullptr || sample->length() < 4)
        {
            active = false;
            return;
        }
        settings = vs;
        fs = hostRate;
        key = playedKey;
        note = voiceNote;
        gain = velocity;
        startedAt = order;
        const int len = sample->length();
        first = std::clamp (vs.start, 0.0, 0.99) * len;
        last = std::clamp (vs.end, vs.start + (vs.sliced ? 0.0005 : 0.005), 1.0) * len - 1.0;
        dir = vs.reverse ? -1.0 : 1.0;
        timeline = vs.reverse ? last : first;
        rateRatio = sample->sampleRate / hostRate;
        const float p = std::clamp (panPos, -1.0f, 1.0f);
        panL = std::sqrt (0.5f * (1.0f - p));
        panR = std::sqrt (0.5f * (1.0f + p));
        env = 0.0f;
        stage = attackStage;
        released = false;
        finished = false;
        fenvValue = 1.0f;
        ic1 = ic2 = {};
        filterCounter = 0;
        grains = {};
        grainCountdown = 0;
        lastL = lastR = 0.0f;
        active = true;
    }

    void setPitch (double semitones) noexcept { pitchRatio = std::pow (2.0, semitones / 12.0); }

    void release() noexcept
    {
        if (! settings.oneShot)
            startRelease();
    }

    /** Coupe très vite (voix volée, ALL NOTES OFF). */
    void kill() noexcept
    {
        settings.release = 0.004f;
        startRelease();
    }

    void render (float& outL, float& outR) noexcept
    {
        if (! active)
            return;
        float l = 0.0f, r = 0.0f;
        if (settings.stretch)
            renderGrains (l, r);
        else
            renderDirect (l, r);

        if (finished && ! released)
            startRelease();
        // ONE SHOT : la note n'a pas de relâchement, RELEASE devient le fondu de fin du sample
        // (il commence RELEASE avant la fin de la zone jouée : utile avec LENGTH pour raccourcir un stab)
        if (settings.oneShot && ! released && ! finished && remainingSeconds() <= settings.release)
            startRelease();
        const float e = nextEnvelope();
        if (! active)
            return;
        filter (l, r);
        lastL = l * e * gain * panL * 1.41421356f;
        lastR = r * e * gain * panR * 1.41421356f;
        outL += lastL;
        outR += lastR;
    }

private:
    enum Stage { attackStage, decayStage, releaseStage };

    float read (int ch, double pos) const noexcept
    {
        const int i = (int) std::floor (pos);
        if (i < 1 || i + 2 >= sample->length())
            return 0.0f;
        const float t = (float) (pos - i);
        const float* d = sample->data.getReadPointer (ch);
        const float y0 = d[i - 1], y1 = d[i], y2 = d[i + 1], y3 = d[i + 2];
        // Interpolation de Hermite (4 points)
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    bool inside (double pos) const noexcept { return pos >= first && pos <= last; }

    /** Temps qu'il reste avant la fin de la zone jouée (secondes de sortie). */
    double remainingSeconds() const noexcept
    {
        const double left = dir > 0.0 ? last - timeline : timeline - first;
        const double step = (settings.stretch ? settings.speed : pitchRatio) * rateRatio;
        return step > 1.0e-9 ? std::max (0.0, left) / step / fs : 1.0e9;
    }

    void renderDirect (float& l, float& r) noexcept
    {
        if (finished)
            return;
        l = read (0, timeline);
        r = read (1, timeline);
        timeline += dir * pitchRatio * rateRatio;
        if (! inside (timeline))
            finished = true;
    }

    void renderGrains (float& l, float& r) noexcept
    {
        // Un nouveau grain toutes les demi-longueurs de grain, pris à la position courante :
        // deux grains en fenêtre de Hann à 50 % de recouvrement = volume constant.
        const double grainLen = std::max (64.0, settings.grainSamples);
        if (! finished && --grainCountdown <= 0)
        {
            grainCountdown = (int) (grainLen * 0.5);
            auto& g = grains[nextGrain];
            nextGrain = (nextGrain + 1) % grains.size();
            g.active = true;
            g.origin = timeline;
            g.age = 0.0;
            g.length = grainLen;
        }
        for (auto& g : grains)
        {
            if (! g.active)
                continue;
            const double pos = g.origin + dir * g.age * pitchRatio * rateRatio;
            const float w = (float) std::sin (3.141592653589793 * g.age / g.length);
            if (inside (pos))
            {
                l += read (0, pos) * w * w;
                r += read (1, pos) * w * w;
            }
            g.age += 1.0;
            if (g.age >= g.length)
                g.active = false;
        }
        if (! finished)
        {
            timeline += dir * settings.speed * rateRatio;
            if (! inside (timeline))
                finished = true;
        }
        else if (std::none_of (grains.begin(), grains.end(), [] (const Grain& g) { return g.active; }))
            startRelease();
    }

    void startRelease() noexcept
    {
        if (stage == releaseStage)
            return;
        stage = releaseStage;
        released = true;
        releaseCoef = std::exp (-1.0f / (std::max (0.002f, settings.release) * 0.25f * (float) fs));
    }

    float nextEnvelope() noexcept
    {
        switch (stage)
        {
            case attackStage:
                env += 1.0f / (std::max (0.0005f, settings.attack) * (float) fs);
                if (env >= 1.0f)
                {
                    env = 1.0f;
                    stage = decayStage;
                    decayCoef = std::exp (-1.0f / (std::max (0.005f, settings.decay) * 0.25f * (float) fs));
                }
                break;
            case decayStage:
                env = settings.sustain + (env - settings.sustain) * decayCoef;
                if (settings.sustain < 1.0e-4f && env < 1.0e-4f)
                    active = false;
                break;
            case releaseStage:
                env *= releaseCoef;
                if (env < 1.0e-4f)
                    active = false;
                break;
        }
        fenvValue *= fenvCoef;
        return env;
    }

    void filter (float& l, float& r) noexcept
    {
        if (filterCounter-- <= 0)
        {
            filterCounter = 16;
            fenvCoef = std::exp (-1.0f / (std::max (0.01f, settings.fdecay) * 0.25f * (float) fs));
            const float octaves = settings.fenv * 6.0f * fenvValue;
            cutoffNow = std::clamp (settings.cutoff * std::exp2 (octaves), 20.0f, (float) fs * 0.45f);
            bypass = cutoffNow >= 19000.0f && settings.reso < 0.01f;
            gCoef = std::tan (3.14159265f * cutoffNow / (float) fs);
            kCoef = 2.0f - 1.9f * settings.reso;
            a1 = 1.0f / (1.0f + gCoef * (gCoef + kCoef));
        }
        if (bypass)
            return;
        float* x[2] = { &l, &r };
        for (int c = 0; c < 2; ++c)
        {
            const float v1 = a1 * (ic1[(size_t) c] + gCoef * (*x[c] - ic2[(size_t) c]));
            const float v2 = ic2[(size_t) c] + gCoef * v1;
            ic1[(size_t) c] = 2.0f * v1 - ic1[(size_t) c];
            ic2[(size_t) c] = 2.0f * v2 - ic2[(size_t) c];
            *x[c] = v2;
        }
    }

    struct Grain
    {
        bool active = false;
        double origin = 0.0, age = 0.0, length = 1.0;
    };

    SamplePtr sample;
    VoiceSettings settings;
    double fs = 48000.0, timeline = 0.0, first = 0.0, last = 0.0, dir = 1.0, rateRatio = 1.0, pitchRatio = 1.0;
    std::array<Grain, 3> grains {};
    size_t nextGrain = 0;
    int grainCountdown = 0;
    bool active = false, released = false, finished = false;
    int note = 60, key = 60;
    float gain = 1.0f, panL = 0.7071f, panR = 0.7071f;
    uint64_t startedAt = 0;
    Stage stage = attackStage;
    float env = 0.0f, decayCoef = 0.999f, releaseCoef = 0.999f;
    float fenvValue = 1.0f, fenvCoef = 0.9999f;
    int filterCounter = 0;
    bool bypass = true;
    float cutoffNow = 20000.0f, gCoef = 0.5f, kCoef = 2.0f, a1 = 0.5f;
    std::array<float, 2> ic1 {}, ic2 {};
    float lastL = 0.0f, lastR = 0.0f;
};
} // namespace stab
