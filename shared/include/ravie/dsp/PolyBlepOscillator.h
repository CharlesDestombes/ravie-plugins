#pragma once

namespace ravie::dsp
{
/** Oscillateur dent de scie / carré anti-aliasé (PolyBLEP). */
class PolyBlepOscillator
{
public:
    struct Output
    {
        float saw;
        float square;
    };

    void reset (float startPhase = 0.0f) noexcept { phase = startPhase; }

    /** Incrément de phase = fréquence / fréquence d'échantillonnage. */
    void setPhaseIncrement (float increment) noexcept { dt = increment; }

    Output process() noexcept
    {
        Output o;
        o.saw = 2.0f * phase - 1.0f - blep (phase, dt);

        float shifted = phase + 0.5f;
        if (shifted >= 1.0f)
            shifted -= 1.0f;

        o.square = (phase < 0.5f ? 1.0f : -1.0f) + blep (phase, dt) - blep (shifted, dt);

        phase += dt;
        if (phase >= 1.0f)
            phase -= 1.0f;

        return o;
    }

private:
    static float blep (float t, float increment) noexcept
    {
        if (t < increment)
        {
            t /= increment;
            return t + t - t * t - 1.0f;
        }

        if (t > 1.0f - increment)
        {
            t = (t - 1.0f) / increment;
            return t * t + t + t + 1.0f;
        }

        return 0.0f;
    }

    float phase = 0.0f;
    float dt = 0.0f;
};
} // namespace ravie::dsp
