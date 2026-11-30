#pragma once

#include <ravie/dsp/Random.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace rift
{
constexpr int maxGrains = 64;
constexpr double captureSeconds = 6.0;

//==============================================================================
/** Mémoire circulaire stéréo qui enregistre le son en continu (sauf en FREEZE). */
class CaptureBuffer
{
public:
    void prepare (double sampleRate)
    {
        size = (int) (sampleRate * captureSeconds);
        for (auto& ch : data)
            ch.assign ((size_t) size, 0.0f);
        writePos = 0;
    }

    void write (float l, float r) noexcept
    {
        data[0][(size_t) writePos] = l;
        data[1][(size_t) writePos] = r;
        if (++writePos >= size)
            writePos = 0;
    }

    /** Lecture interpolée (Hermite) à une position absolue quelconque (repliée dans le buffer). */
    float read (int ch, double pos) const noexcept
    {
        double p = std::fmod (pos, (double) size);
        if (p < 0.0)
            p += size;
        const int i1 = (int) p;
        const float t = (float) (p - i1);
        const auto& d = data[(size_t) ch];
        const float y0 = d[(size_t) wrap (i1 - 1)], y1 = d[(size_t) i1];
        const float y2 = d[(size_t) wrap (i1 + 1)], y3 = d[(size_t) wrap (i1 + 2)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    int getWritePos() const noexcept { return writePos; }
    int getSize() const noexcept { return size; }

private:
    int wrap (int i) const noexcept { return i < 0 ? i + size : (i >= size ? i - size : i); }

    std::array<std::vector<float>, 2> data;
    int size = 1, writePos = 0;
};

//==============================================================================
struct GrainSettings
{
    float sizeMs = 150.0f;
    float density = 12.0f;     // grains par seconde (mode libre)
    float spray = 0.3f;        // 0..1 : jusqu'où les grains vont chercher dans le passé
    float pitch = 0.0f;        // demi-tons
    float spread = 0.25f;      // 0..1 : probabilité d'un intervalle aléatoire (octave, quinte...)
    float reverse = 0.3f;      // 0..1 : probabilité de grain à l'envers
    float width = 0.7f;        // 0..1 : dispersion stéréo
    float shape = 0.3f;        // 0 = grains doux (Hann), 1 = grains durs (glitch)
    float detuneCents = 0.0f;  // dérive (chaos)
    int scale = 0;             // 0 = libre, sinon hauteur ramenée sur la gamme (voir quantise)
    float panOffset = 0.0f;    // -1..1 : le nuage tourne lentement dans la stéréo (DRIFT)
};

/** Ramène une hauteur (demi-tons par rapport à la fondamentale) sur la note la plus proche de la gamme. */
inline float quantiseToScale (float st, int scale) noexcept
{
    static constexpr int masks[] = {
        0,
        0b101010110101, // majeur
        0b010110101101, // mineur naturel
        0b001010010101, // pentatonique majeure
        0b010010101001, // pentatonique mineure
        0b000010000001, // octaves + quintes
    };
    if (scale <= 0 || scale > 5)
        return st;
    const int mask = masks[scale];
    const int base = (int) std::lround (st);
    for (int d = 0; d <= 6; ++d)
        for (int sgn : { 1, -1 })
        {
            const int n = base + sgn * d;
            if ((mask >> (((n % 12) + 12) % 12)) & 1)
                return (float) n;
        }
    return (float) base;
}

/**
    Moteur granulaire : jusqu'à 64 grains simultanés lisant le buffer de capture,
    chacun avec sa position, sa hauteur, son sens de lecture et son panoramique.
*/
class GrainEngine
{
public:
    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        for (auto& g : grains)
            g.active = false;
        for (int i = 0; i < tableSize; ++i)
            riseTable[(size_t) i] = 0.5f - 0.5f * std::cos (3.14159265f * (float) i / (float) (tableSize - 1));
    }

    void spawn (const GrainSettings& s, const CaptureBuffer& buffer, ravie::dsp::FastRandom& rng) noexcept
    {
        Grain* g = nullptr;
        for (auto& candidate : grains)
            if (! candidate.active) { g = &candidate; break; }
        if (g == nullptr)
            return; // tous les grains sont occupés

        // Hauteur : base + intervalle aléatoire éventuel + dérive
        static constexpr float intervals[] = { 12.0f, -12.0f, 7.0f, 19.0f, -5.0f, 24.0f };
        float st = s.pitch;
        if (rng.chance (s.spread))
            st += intervals[rng.nextInt() % 6];
        st = quantiseToScale (st, s.scale) + s.detuneCents * 0.01f;
        const double ratio = std::pow (2.0, st / 12.0);
        const bool reverse = rng.chance (s.reverse);

        const int bufSize = buffer.getSize();
        const int length = std::clamp ((int) (s.sizeMs * 0.001f * fs), (int) (0.005f * fs), bufSize / 4);

        // Âge de départ (distance derrière la tête d'écriture) : le grain ne doit jamais
        // dépasser la tête d'écriture, ni lire des données sur le point d'être écrasées.
        //  - à l'endroit : la lecture avance de "ratio" par échantillon, l'écriture de 1
        //  - à l'envers : le grain part de (tête - âge + ratio*longueur) et recule
        const double minAge = (reverse ? ratio * length : std::max (0.0, ratio - 1.0) * length) + 64.0;
        const double maxAge = (double) bufSize - (1.0 + ratio) * length - 64.0;
        const double sprayAge = (double) s.spray * s.spray * 2.5 * fs * rng.next01();
        const double age = std::clamp (minAge + sprayAge, minAge, std::max (minAge, maxAge));

        g->active = true;
        g->reverse = reverse;
        g->length = length;
        g->age = 0;
        g->inc = reverse ? -ratio : ratio;
        g->pos = (double) buffer.getWritePos() - age + (reverse ? ratio * length : 0.0);
        g->pitch = st;

        float pan = rng.nextBipolar() * s.width;                    // -1..1
        if (s.panOffset != 0.0f)
            pan = pan * (1.0f - std::abs (s.panOffset)) + s.panOffset; // reste dans -1..1
        const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;      // 0..pi/2
        g->gainL = std::cos (angle);
        g->gainR = std::sin (angle);
    }

    /** Somme de tous les grains actifs pour un échantillon. Renvoie le nombre de grains joués. */
    int render (const CaptureBuffer& buffer, float shape, float& outL, float& outR) noexcept
    {
        int count = 0;
        const float a = 1.0f - 0.9f * shape;           // part de la fenêtre occupée par les fondus
        const float half = 0.5f * a;
        float l = 0.0f, r = 0.0f;

        for (auto& g : grains)
        {
            if (! g.active)
                continue;
            ++count;

            const float phase = (float) g.age / (float) g.length;
            float w = 1.0f;
            if (phase < half)
                w = riseTable[(size_t) (phase / half * (tableSize - 1))];
            else if (phase > 1.0f - half)
                w = riseTable[(size_t) ((1.0f - phase) / half * (tableSize - 1))];

            l += buffer.read (0, g.pos) * w * g.gainL;
            r += buffer.read (1, g.pos) * w * g.gainR;

            g.pos += g.inc;
            if (++g.age >= g.length)
                g.active = false;
        }

        outL = l;
        outR = r;
        return count;
    }

    int numActive() const noexcept
    {
        int n = 0;
        for (auto& g : grains)
            n += g.active ? 1 : 0;
        return n;
    }

    /** Publie l'état des grains (pour l'affichage) sous forme d'entiers atomiques. */
    void publish (std::array<std::atomic<uint64_t>, maxGrains>& out, const CaptureBuffer& buffer) const noexcept
    {
        const double size = buffer.getSize();
        const double write = buffer.getWritePos();
        for (size_t i = 0; i < grains.size(); ++i)
        {
            const auto& g = grains[i];
            uint64_t v = 0;
            if (g.active)
            {
                double age = write - g.pos;
                age = std::fmod (age, size);
                if (age < 0) age += size;
                const auto phase = (uint64_t) std::clamp ((double) g.age / g.length * 1023.0, 0.0, 1023.0);
                const auto ageN = (uint64_t) std::clamp (age / size * 65535.0, 0.0, 65535.0);
                const auto pitchN = (uint64_t) std::clamp ((int) std::lround (g.pitch) + 64, 0, 127);
                const auto lenN = (uint64_t) std::clamp ((double) g.length / size * 4.0 * 4095.0, 0.0, 4095.0);
                v = 1ull | (g.reverse ? 2ull : 0ull) | (phase << 2) | (ageN << 12) | (pitchN << 28) | (lenN << 35);
            }
            out[i].store (v, std::memory_order_relaxed);
        }
    }

    struct VisGrain
    {
        bool active, reverse;
        float phase, age, pitch, length; // age et length relatifs à la taille du buffer
    };

    static VisGrain unpack (uint64_t v) noexcept
    {
        return { (v & 1ull) != 0, (v & 2ull) != 0, (float) ((v >> 2) & 1023ull) / 1023.0f,
                 (float) ((v >> 12) & 65535ull) / 65535.0f, (float) ((v >> 28) & 127ull) - 64.0f,
                 (float) ((v >> 35) & 4095ull) / 4095.0f / 4.0f };
    }

private:
    struct Grain
    {
        bool active = false, reverse = false;
        double pos = 0.0, inc = 1.0;
        int length = 1, age = 0;
        float gainL = 1.0f, gainR = 1.0f, pitch = 0.0f;
    };

    static constexpr int tableSize = 1024;
    std::array<Grain, maxGrains> grains;
    std::array<float, tableSize> riseTable {};
    float fs = 44100.0f;
};

//==============================================================================
/**
    Stutter : rejoue en boucle la dernière tranche de son pendant une division de temps,
    découpée en 1, 2, 4 ou 8 répétitions, éventuellement à l'envers ou à vitesse x2 / x0.5.
*/
class Stutter
{
public:
    void start (int writePos, int divisionSamples, int repeats, bool rev, float tapeSpeed) noexcept
    {
        sliceLen = std::max (64, divisionSamples / repeats);
        total = divisionSamples;
        speed = tapeSpeed;
        reverse = rev;
        srcStart = (double) writePos - (double) sliceLen * speed - 4.0;
        elapsed = 0;
        fade = std::min (96, sliceLen / 4);
    }

    bool isActive() const noexcept { return elapsed < total; }

    void process (const CaptureBuffer& buffer, float& l, float& r) noexcept
    {
        const int t = elapsed % sliceLen;
        const double offset = (reverse ? (double) (sliceLen - 1 - t) : (double) t) * speed;
        const double pos = srcStart + offset;
        const float env = std::min ({ 1.0f, (float) t / (float) fade, (float) (sliceLen - 1 - t) / (float) fade });
        l = buffer.read (0, pos) * env;
        r = buffer.read (1, pos) * env;
        ++elapsed;
    }

private:
    int sliceLen = 1, total = 0, elapsed = 0, fade = 1;
    double srcStart = 0.0;
    float speed = 1.0f;
    bool reverse = false;
};
} // namespace rift
