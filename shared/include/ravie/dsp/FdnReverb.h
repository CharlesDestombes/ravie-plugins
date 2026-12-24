#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

/*
    Ligne de retard, filtre à un pôle et grande réverbe à réseau de retards bouclés (FDN 8 lignes),
    communs à ORBIT (REVERB) et RIFT (BLOOM).
*/
namespace ravie::dsp
{
/** Ligne de retard circulaire (taille puissance de 2), lecture fractionnaire linéaire ou de Hermite. */
class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4)
            size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        write = 0;
    }
    void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void push (float x) noexcept
    {
        buffer[(size_t) write] = x;
        write = (write + 1) & mask;
    }
    /** delay en échantillons (>= 1) : 1 = la valeur poussée juste avant. */
    float read (float delay) const noexcept
    {
        const float pos = (float) write - std::clamp (delay, 1.0f, (float) mask - 2.0f);
        const int i = (int) std::floor (pos);
        const float f = pos - (float) i;
        const float a = buffer[(size_t) (i & mask)], b = buffer[(size_t) ((i + 1) & mask)];
        return a + (b - a) * f;
    }
    /** Lecture de Hermite (4 points) : garde les aigus à chaque passage dans une boucle. delay >= 2. */
    float readHermite (float delay) const noexcept
    {
        const float pos = (float) write - std::clamp (delay, 2.0f, (float) mask - 3.0f);
        const int i = (int) std::floor (pos);
        const float f = pos - (float) i;
        const float y0 = buffer[(size_t) ((i - 1) & mask)], y1 = buffer[(size_t) (i & mask)];
        const float y2 = buffer[(size_t) ((i + 1) & mask)], y3 = buffer[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    int maxDelay() const noexcept { return mask - 2; }

private:
    std::vector<float> buffer;
    int mask = 0, write = 0;
};

/** Filtre à un pôle (passe-bas), et passe-haut par différence. */
struct OnePole
{
    float z = 0.0f, a = 0.5f;
    void setHz (float hz, float fs) noexcept { a = 1.0f - std::exp (-6.28318530718f * std::min (hz, fs * 0.45f) / fs); }
    float lp (float x) noexcept { z += a * (x - z); return z; }
    float hp (float x) noexcept { return x - lp (x); }
};

/**
    Fondu d'un FREEZE. `amount` (40 ms) coupe l'entrée et contourne les pertes de la boucle ;
    `still` (0,8 s) immobilise ensuite la lecture sans glissement de hauteur audible.
    À 0 tous les deux : exactement le traitement normal.
*/
struct FreezeFade
{
    float amount = 0.0f, still = 0.0f;

    void prepare (float sampleRate) noexcept
    {
        amountStep = 1.0f / (0.04f * sampleRate);
        stillStep = 1.0f / (0.8f * sampleRate);
    }
    void reset (bool on) noexcept { amount = linear = still = on ? 1.0f : 0.0f; }
    void process (bool on) noexcept
    {
        amount = std::clamp (amount + (on ? amountStep : -amountStep), 0.0f, 1.0f);
        linear = std::clamp (linear + (on ? stillStep : -stillStep), 0.0f, 1.0f);
        still = linear * linear * (3.0f - 2.0f * linear);
    }

private:
    float linear = 0.0f, amountStep = 0.001f, stillStep = 0.0001f;
};

/**
    Réverbe FDN : 8 lignes de longueurs premières entre elles, mélangées par une matrice de Hadamard
    (énergie conservée), amorties par un passe-bas dans la boucle. Les longueurs sont modulées
    doucement (chorus dans la queue = son « vivant », pas de résonance métallique). Diffusion
    d'entrée par 4 passe-tout en série.

    FREEZE : la boucle devient sans perte (gain 1, pas d'amortissement, longueurs entières et fixes),
    donc la queue tient indéfiniment sans s'assombrir ; seule l'écoute garde la modulation.
*/
class Fdn
{
public:
    static constexpr int numLines = 8;

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        for (int i = 0; i < numLines; ++i)
        {
            lines[(size_t) i].prepare ((int) (baseMs[i] * 0.001f * 2.2f * fs) + 64);
            damping[(size_t) i] = {};
            lfoPhase[(size_t) i] = (float) i / numLines;
        }
        for (int i = 0; i < 8; ++i)
            diffusers[(size_t) i].prepare ((int) (diffMs[i % 4] * 1.13f * 0.001f * fs) + 8);
        freeze.prepare (fs);
        lengthSlew = 1.0 - std::exp (-1.0 / (0.15 * sampleRate));
        firstSet = true;
        clear();
    }

    void clear()
    {
        for (auto& l : lines)
            l.clear();
        for (auto& d : diffusers)
            d.clear();
        for (auto& d : damping)
            d.z = 0.0f;
    }

    /** size 0..1, decaySeconds (RT60), damp 0..1, mod 0..1, freeze. */
    void set (float size, float decaySeconds, float damp, float mod, bool freezeOn) noexcept
    {
        const float scale = 0.35f + 1.65f * size;
        for (int i = 0; i < numLines; ++i)
        {
            const float length = baseMs[i] * 0.001f * scale * fs;
            targets[(size_t) i] = freezeOn ? std::round (length) : length;
            gains[(size_t) i] = std::pow (10.0f, -3.0f * length / (std::max (0.1f, decaySeconds) * fs));
            damping[(size_t) i].setHz (18000.0f * std::pow (0.05f, damp), fs);
            if (firstSet)
                lengths[(size_t) i] = targets[(size_t) i];
        }
        modDepth = mod * 0.0025f * fs;
        frozen = freezeOn;
        if (firstSet)
            freeze.reset (freezeOn);
        firstSet = false;
    }

    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        // Diffusion d'entrée (passe-tout de Schroeder) : étale les attaques avant la queue
        float x[2] = { inL, inR };
        for (int c = 0; c < 2; ++c)
            for (int d = 0; d < 4; ++d)
            {
                auto& line = diffusers[(size_t) (d + 4 * c)];
                const float delayed = line.read (diffMs[d] * (c == 0 ? 1.0f : 1.13f) * 0.001f * fs);
                const float v = x[c] + 0.6f * delayed;
                line.push (v);
                x[c] = delayed - 0.6f * v;
            }
        const float diffL = x[0], diffR = x[1];

        freeze.process (frozen);
        const bool freezing = freeze.amount > 0.0f || freeze.still > 0.0f;

        std::array<float, numLines> out {}, heard {};
        for (int i = 0; i < numLines; ++i)
        {
            auto& ph = lfoPhase[(size_t) i];
            ph += (0.13f + 0.071f * (float) i) / fs;
            ph -= std::floor (ph);
            // SIZE glisse vers sa nouvelle valeur : un saut de longueur ferait un clic dans la queue
            auto& length = lengths[(size_t) i];
            if (length != targets[(size_t) i])
            {
                length += (targets[(size_t) i] - length) * lengthSlew;
                if (std::abs (targets[(size_t) i] - length) < 0.01)
                    length = targets[(size_t) i];
            }
            const float wobble = modDepth * (1.0f + std::sin (6.28318530718f * ph));
            const auto& line = lines[(size_t) i];
            const float gain = gains[(size_t) i];
            if (! freezing)
            {
                out[(size_t) i] = damping[(size_t) i].lp (line.read ((float) length + wobble)) * gain;
                heard[(size_t) i] = out[(size_t) i];
            }
            else
            {
                const float raw = line.read ((float) length + wobble * (1.0f - freeze.still));
                const float normal = damping[(size_t) i].lp (raw) * gain;
                out[(size_t) i] = normal + (raw - normal) * freeze.amount;
                heard[(size_t) i] = normal + (line.read ((float) length + wobble) - normal) * freeze.amount;
            }
        }
        // Hadamard 8 (transformée de Walsh rapide), normalisée
        auto h = out;
        for (int len = 1; len < numLines; len <<= 1)
            for (int i = 0; i < numLines; i += len << 1)
                for (int j = i; j < i + len; ++j)
                {
                    const float a = h[(size_t) j], b = h[(size_t) (j + len)];
                    h[(size_t) j] = a + b;
                    h[(size_t) (j + len)] = a - b;
                }
        const float norm = 0.35355339f; // 1 / sqrt(8)
        const float inGain = 1.0f - freeze.amount;
        for (int i = 0; i < numLines; ++i)
            lines[(size_t) i].push (h[(size_t) i] * norm + (i % 2 == 0 ? diffL : diffR) * inGain);

        outL = (heard[0] - heard[2] + heard[4] - heard[6] + heard[1] * 0.5f - heard[5] * 0.5f) * 0.6f;
        outR = (heard[1] - heard[3] + heard[5] - heard[7] + heard[2] * 0.5f - heard[6] * 0.5f) * 0.6f;
    }

private:
    static constexpr float baseMs[numLines] = { 31.7f, 37.9f, 41.3f, 47.1f, 53.9f, 59.3f, 67.1f, 73.7f };
    static constexpr float diffMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
    float fs = 48000.0f, modDepth = 0.0f;
    double lengthSlew = 0.001;
    bool frozen = false, firstSet = true;
    FreezeFade freeze;
    std::array<DelayLine, numLines> lines;
    std::array<DelayLine, 8> diffusers;
    std::array<OnePole, numLines> damping {};
    std::array<double, numLines> lengths {}, targets {};
    std::array<float, numLines> gains {}, lfoPhase {};
};
} // namespace ravie::dsp
