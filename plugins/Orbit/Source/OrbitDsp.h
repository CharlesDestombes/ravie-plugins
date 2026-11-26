#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

/*
    Briques de son d'ORBIT : ligne de retard interpolée, transpositeur granulaire (pour les échos qui
    montent ou descendent et le shimmer), réverbe à réseau de retards bouclés (FDN 8 lignes), phaser.
*/
namespace orbit
{
constexpr float twoPi = 6.28318530718f;

/** Ligne de retard circulaire (taille puissance de 2), lecture fractionnaire linéaire. */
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
    int maxDelay() const noexcept { return mask - 2; }

private:
    std::vector<float> buffer;
    int mask = 0, write = 0;
};

/**
    Transpositeur granulaire : deux têtes de lecture qui glissent dans une courte mémoire, en fondu
    sin² croisé (somme constante). ratio 2 = une octave au-dessus.
*/
class PitchShifter
{
public:
    void prepare (double fs)
    {
        window = (float) (0.06 * fs);
        line.prepare ((int) window + 8);
        phase = 0.0f;
    }
    void clear() { line.clear(); }
    void setRatio (float r) noexcept { ratio = r; }
    float process (float x) noexcept
    {
        line.push (x);
        if (ratio == 1.0f)
            return x;
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        float out = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            float p = phase + 0.5f * (float) k;
            p -= std::floor (p);
            const float w = std::sin (3.14159265f * p);
            out += line.read (1.0f + p * window) * w * w;
        }
        return out;
    }

private:
    DelayLine line;
    float window = 2880.0f, phase = 0.0f, ratio = 1.0f;
};

/** Filtre à un pôle (passe-bas), et passe-haut par différence. */
struct OnePole
{
    float z = 0.0f, a = 0.5f;
    void setHz (float hz, float fs) noexcept { a = 1.0f - std::exp (-twoPi * std::min (hz, fs * 0.45f) / fs); }
    float lp (float x) noexcept { z += a * (x - z); return z; }
    float hp (float x) noexcept { return x - lp (x); }
};

/**
    Réverbe FDN : 8 lignes de longueurs premières entre elles, mélangées par une matrice de Hadamard
    (énergie conservée), amorties par un passe-bas dans la boucle. Les longueurs sont modulées
    doucement (chorus dans la queue = son « vivant », pas de résonance métallique). Diffusion
    d'entrée par 4 passe-tout en série.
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
            lengths[(size_t) i] = baseMs[i] * 0.001f * scale * fs;
            const float g = std::pow (10.0f, -3.0f * lengths[(size_t) i] / (std::max (0.1f, decaySeconds) * fs));
            gains[(size_t) i] = freezeOn ? 1.0f : g;
            damping[(size_t) i].setHz (freezeOn ? fs * 0.45f : 18000.0f * std::pow (0.05f, damp), fs);
        }
        modDepth = mod * 0.0025f * fs;
        frozen = freezeOn;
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

        std::array<float, numLines> out {};
        for (int i = 0; i < numLines; ++i)
        {
            auto& ph = lfoPhase[(size_t) i];
            ph += (0.13f + 0.071f * (float) i) / fs;
            ph -= std::floor (ph);
            const float delay = lengths[(size_t) i] + modDepth * (1.0f + std::sin (twoPi * ph));
            out[(size_t) i] = damping[(size_t) i].lp (lines[(size_t) i].read (delay)) * gains[(size_t) i];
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
        const float inGain = frozen ? 0.0f : 1.0f;
        for (int i = 0; i < numLines; ++i)
            lines[(size_t) i].push (h[(size_t) i] * norm + (i % 2 == 0 ? diffL : diffR) * inGain);

        outL = (out[0] - out[2] + out[4] - out[6] + out[1] * 0.5f - out[5] * 0.5f) * 0.6f;
        outR = (out[1] - out[3] + out[5] - out[7] + out[2] * 0.5f - out[6] * 0.5f) * 0.6f;
    }

private:
    static constexpr float baseMs[numLines] = { 31.7f, 37.9f, 41.3f, 47.1f, 53.9f, 59.3f, 67.1f, 73.7f };
    static constexpr float diffMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
    float fs = 48000.0f, modDepth = 0.0f;
    bool frozen = false;
    std::array<DelayLine, numLines> lines;
    std::array<DelayLine, 8> diffusers;
    std::array<OnePole, numLines> damping {};
    std::array<float, numLines> lengths {}, gains {}, lfoPhase {};
};

/** Phaser 6 étages, fréquence balayée de 150 Hz à 5 kHz (échelle exponentielle). */
class Phaser
{
public:
    void reset() { z = {}; fb = 0.0f; }
    /** lfo 0..1 (position du balayage), depth 0..1. */
    float process (float x, float lfo, float depth, float fs) noexcept
    {
        const float hz = 150.0f * std::pow (33.0f, lfo);
        const float t = std::tan (3.14159265f * std::min (hz, fs * 0.45f) / fs);
        const float a = (t - 1.0f) / (t + 1.0f);
        float y = x + fb * 0.5f * depth;
        for (auto& s : z)
        {
            const float out = a * y + s;
            s = y - a * out;
            y = out;
        }
        fb = y;
        return x + (y - x) * 0.5f * depth;
    }

private:
    std::array<float, 6> z {};
    float fb = 0.0f;
};
} // namespace orbit
