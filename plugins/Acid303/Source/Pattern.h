#pragma once

#include <algorithm>
#include <array>
#include <iterator>
#include <atomic>
#include <cstdint>
#include <random>

namespace acid
{
constexpr int maxSteps = 16;

/** Un pas de séquenceur 303. */
struct Step
{
    int note = 0;       // 0..12 (do → do de l'octave au-dessus)
    int octave = 0;     // -1, 0, +1
    bool gate = false;  // false = silence
    bool accent = false;
    bool slide = false;

    uint32_t pack() const noexcept
    {
        return (uint32_t) (note & 0xF)
             | ((uint32_t) (octave + 1) & 0x3) << 4
             | (gate ? 1u << 6 : 0u)
             | (accent ? 1u << 7 : 0u)
             | (slide ? 1u << 8 : 0u);
    }

    static Step unpack (uint32_t v) noexcept
    {
        Step s;
        s.note = (int) (v & 0xF);
        if (s.note > 12)
            s.note = 12;
        s.octave = (int) ((v >> 4) & 0x3) - 1;
        if (s.octave > 1)
            s.octave = 1;
        s.gate = (v >> 6) & 1u;
        s.accent = (v >> 7) & 1u;
        s.slide = (v >> 8) & 1u;
        return s;
    }
};

/**
    Pattern de 16 pas, lisible sans verrou depuis le thread audio
    (chaque pas est un entier atomique) et modifiable depuis l'interface.
*/
class Pattern
{
public:
    Pattern() { loadDefault(); }

    Step get (int i) const noexcept { return Step::unpack (steps[(size_t) i].load (std::memory_order_relaxed)); }

    void set (int i, const Step& s) noexcept
    {
        steps[(size_t) i].store (s.pack(), std::memory_order_relaxed);
        version.fetch_add (1, std::memory_order_relaxed);
    }

    uint32_t getVersion() const noexcept { return version.load (std::memory_order_relaxed); }

    void clear() noexcept
    {
        for (int i = 0; i < maxSteps; ++i)
            set (i, Step {});
    }

    /** Une ligne acid de départ, pour que le plugin sonne dès qu'on appuie sur play. */
    void loadDefault() noexcept
    {
        //                   note oct  gate   acc    slide
        const Step line[maxSteps] = { { 0, 0, true, true, false },  { 0, 0, true, false, false },
                                      { 0, 1, true, false, true },  { 3, 0, true, false, false },
                                      { 0, 0, false, false, false }, { 0, 0, true, true, false },
                                      { 7, 0, true, false, true },  { 10, 0, true, false, false },
                                      { 0, 0, true, false, false }, { 0, 1, true, true, true },
                                      { 0, 0, true, false, false }, { 3, 0, true, false, false },
                                      { 5, 0, true, true, false },  { 0, 0, false, false, false },
                                      { 7, -1, true, false, true }, { 0, 0, true, false, false } };
        for (int i = 0; i < maxSteps; ++i)
            set (i, line[i]);
    }

private:
    std::array<std::atomic<uint32_t>, maxSteps> steps {};
    std::atomic<uint32_t> version { 0 };
};

/** Générateur de lignes acid : gamme mineure, fondamentale privilégiée, accents/slides aléatoires. */
class PatternGenerator
{
public:
    PatternGenerator() : rng (std::random_device {}()) {}

    void randomise (Pattern& p)
    {
        for (int i = 0; i < maxSteps; ++i)
            p.set (i, randomStep (i));
    }

    /** Modifie 2 à 4 pas au hasard : pratique pour faire évoluer une ligne en live. */
    void mutate (Pattern& p, int length)
    {
        std::uniform_int_distribution<int> count (2, 4);
        std::uniform_int_distribution<int> which (0, std::max (0, length - 1));
        std::uniform_int_distribution<int> what (0, 3);

        for (int n = count (rng); --n >= 0;)
        {
            const int i = which (rng);
            auto s = p.get (i);
            switch (what (rng))
            {
                case 0: s.note = randomNote(); s.gate = true; break;
                case 1: s.accent = ! s.accent; break;
                case 2: s.slide = ! s.slide; break;
                default: s.octave = randomOctave(); break;
            }
            p.set (i, s);
        }
    }

private:
    Step randomStep (int index)
    {
        Step s;
        // Les temps forts jouent presque toujours, les autres un peu moins.
        s.gate = chance (index % 4 == 0 ? 0.92 : 0.72);
        s.note = randomNote();
        s.octave = randomOctave();
        s.accent = chance (0.28);
        s.slide = chance (0.22);
        return s;
    }

    int randomNote()
    {
        // Mineur naturel, pondéré vers la fondamentale, la tierce, la quinte et la 7e mineure.
        static constexpr int notes[] = { 0, 2, 3, 5, 7, 8, 10, 12 };
        static constexpr double weights[] = { 6.0, 1.0, 2.5, 1.5, 2.5, 1.0, 2.0, 2.0 };
        std::discrete_distribution<int> d (std::begin (weights), std::end (weights));
        return notes[d (rng)];
    }

    int randomOctave()
    {
        const double r = std::uniform_real_distribution<double> (0.0, 1.0) (rng);
        return r < 0.15 ? -1 : (r > 0.82 ? 1 : 0);
    }

    bool chance (double p) { return std::bernoulli_distribution (p) (rng); }

    std::mt19937 rng;
};
} // namespace acid
