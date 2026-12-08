#pragma once

#include <cmath>

namespace ravie::dsp
{
/**
    Gain lissé « descend vite, monte lentement ». Quand plusieurs réglages changent d'un coup
    (preset, automation qui saute), les baisses de volume passent avant les hausses de drive :
    pas de bosse de volume pendant la transition.
*/
class GainGlide
{
public:
    void reset (double sampleRate, float upSeconds = 0.03f, float downSeconds = 0.003f) noexcept
    {
        upCoef = 1.0f - std::exp (-1.0f / (upSeconds * (float) sampleRate));
        downCoef = 1.0f - std::exp (-1.0f / (downSeconds * (float) sampleRate));
    }
    void setCurrentAndTargetValue (float v) noexcept { current = target = v; }
    void setTargetValue (float v) noexcept { target = v; }
    float getCurrentValue() const noexcept { return current; }
    float getNextValue() noexcept
    {
        current += (target - current) * (target < current ? downCoef : upCoef);
        return current;
    }

private:
    float current = 1.0f, target = 1.0f, upCoef = 1.0f, downCoef = 1.0f;
};
} // namespace ravie::dsp
