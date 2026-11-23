#pragma once

#include <cmath>
#include <cstdint>

namespace ravie::dsp
{
/** Générateur pseudo-aléatoire très rapide (xorshift32), utilisable dans le thread audio. */
class FastRandom
{
public:
    explicit FastRandom (uint32_t seed = 0x9E3779B9u) : state (seed ? seed : 1u) {}

    uint32_t nextInt() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    /** [0, 1) */
    float next01() noexcept { return (float) (nextInt() >> 8) * (1.0f / 16777216.0f); }

    /** [-1, 1) */
    float nextBipolar() noexcept { return next01() * 2.0f - 1.0f; }

    bool chance (float p) noexcept { return next01() < p; }

private:
    uint32_t state;
};

/** Valeur aléatoire qui dérive doucement (sample & hold lissé), pour les modulations "vivantes". */
class SmoothRandom
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = (float) sampleRate;
        setRate (0.5f);
    }

    void setRate (float hz) noexcept
    {
        rate = hz > 0.01f ? hz : 0.01f;
        slew = 1.0f - std::exp (-6.2831853f * rate * 0.7f / fs);
    }

    float next (FastRandom& rng) noexcept
    {
        if (--counter <= 0)
        {
            target = rng.nextBipolar();
            counter = (int) (fs / rate * (0.6f + 0.8f * rng.next01()));
        }
        value += (target - value) * slew;
        return value;
    }

private:
    float fs = 44100.0f, rate = 0.5f, slew = 0.001f;
    float value = 0.0f, target = 0.0f;
    int counter = 0;
};
} // namespace ravie::dsp
