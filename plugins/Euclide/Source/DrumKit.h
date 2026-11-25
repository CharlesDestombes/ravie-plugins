#pragma once

#include <juce_core/juce_core.h>
#include <ravie/dsp/Biquad.h>
#include <ravie/dsp/Random.h>

#include <algorithm>
#include <array>
#include <cmath>

/*
    Boîte à rythmes de synthèse d'EUCLIDE : 17 sons pensés pour le hardcore, le gabber et la tekno.
    Une piste = deux emplacements de voix qui se relaient : un nouveau coup ne coupe pas net
    le précédent, il le fait disparaître en 3 ms (pas de clic, même en rafale).
    Rendu à la fréquence suréchantillonnée ×2 (cymbales et kicks saturés plus propres).
*/
namespace euclide
{
constexpr float twoPi = 6.28318530718f;

enum Sound
{
    gabberKick = 0,
    teknoKick,
    deepKick,
    snare,
    clap,
    closedHat,
    openHat,
    ride,
    rim,
    tom,
    percFm,
    metal,
    zap,
    noiseHit,
    cowbell,
    blip,
    shaker,
    numSounds
};

inline const juce::StringArray& soundNames()
{
    static const juce::StringArray names { "GABBER KICK", "TEKNO KICK", "DEEP KICK", "SNARE",   "CLAP", "CLOSED HAT",
                                           "OPEN HAT",    "RIDE",       "RIM",       "TOM",     "PERC FM", "METAL",
                                           "ZAP",         "NOISE",      "COWBELL",   "BLIP",    "SHAKER" };
    return names;
}

struct VoiceSettings
{
    int sound = 0;
    float tune = 0.0f;   // demi-tons
    float decay = 1.0f;  // multiplicateur de la durée
    float drive = 0.0f;  // 0..1
};

/** Un coup de batterie synthétisé. */
class DrumVoice
{
public:
    void prepare (float sampleRate) noexcept { fs = sampleRate; }

    bool isActive() const noexcept { return active; }

    void trigger (const VoiceSettings& s, float velocity, uint32_t seed) noexcept
    {
        set = s;
        vel = velocity;
        active = true;
        fading = false;
        fade = 1.0f;
        t = 0.0f;
        phase = phase2 = 0.0f;
        for (auto& p : metalPhases)
            p = 0.0f;
        rng = ravie::dsp::FastRandom (seed | 1u);
        bp1.reset();
        hp.reset();
        pitchRatio = std::exp2 (s.tune / 12.0f);
        const float d = std::max (0.05f, s.decay);
        driveGain = 1.0f + s.drive * s.drive * 24.0f;

        switch (s.sound)
        {
            case gabberKick: length = 0.32f * d; driveGain *= 9.0f; break;
            case teknoKick: length = 0.26f * d; driveGain *= 2.2f; break;
            case deepKick: length = 0.75f * d; driveGain *= 1.4f; break;
            case snare: length = 0.2f * d; setupBand (1800.0f, 0.7f, 2.0f); break;
            case clap: length = 0.18f * d; setupBand (1150.0f, 1.6f, 1.0f); break;
            case closedHat: length = 0.05f * d; setupBand (9500.0f, 1.0f, 7000.0f); break;
            case openHat: length = 0.38f * d; setupBand (9500.0f, 1.0f, 7000.0f); break;
            case ride: length = 0.95f * d; setupBand (6500.0f, 0.9f, 4500.0f); break;
            case rim: length = 0.035f * d; setupBand (2200.0f, 2.5f, 400.0f); break;
            case tom: length = 0.32f * d; break;
            case percFm: length = 0.16f * d; break;
            case metal: length = 0.45f * d; driveGain *= 1.8f; break;
            case zap: length = 0.09f * d; break;
            case noiseHit: length = 0.45f * d; setupBand (5000.0f, 0.5f, 1500.0f); break;
            case cowbell: length = 0.25f * d; setupBand (2600.0f, 3.0f, 300.0f); break;
            case blip: length = 0.03f * d; break;
            case shaker: length = 0.07f * d; setupBand (7500.0f, 1.2f, 3500.0f); break;
            default: length = 0.2f; break;
        }
        length = std::max (0.004f, length);
    }

    /** Fondu rapide : la voix laisse la place au coup suivant. */
    void fadeOut() noexcept
    {
        if (active)
            fading = true;
    }

    float process() noexcept
    {
        if (! active)
            return 0.0f;
        const float dt = 1.0f / fs;
        float y = 0.0f;
        const float k = pitchRatio;

        switch (set.sound)
        {
            case gabberKick:
            {
                // Sinus dont la hauteur chute très vite (300 Hz -> 55 Hz), saturé fort : le « boom » gabber
                const float f = 55.0f * k * (1.0f + 4.5f * std::exp (-t / 0.012f));
                y = osc (phase, f) * ampHoldDecay (0.07f);
                y = std::tanh (y * driveGain) * 0.75f * postDecay (0.07f);
                break;
            }
            case teknoKick:
            {
                const float f = 52.0f * k * (1.0f + 3.0f * std::exp (-t / 0.018f));
                y = osc (phase, f) * ampHoldDecay (0.03f) + click (0.003f) * 0.4f;
                y = std::tanh (y * driveGain) * 0.8f * postDecay (0.03f);
                break;
            }
            case deepKick:
            {
                const float f = 44.0f * k * (1.0f + 2.2f * std::exp (-t / 0.03f));
                y = osc (phase, f) * ampHoldDecay (0.05f);
                y = std::tanh (y * driveGain) * 0.9f * postDecay (0.05f);
                break;
            }
            case snare:
            {
                const float body = (osc (phase, 185.0f * k) * 0.6f + osc (phase2, 330.0f * k) * 0.4f) * std::exp (-t / (0.045f * set.decay));
                const float n = hp.process (rng.nextBipolar()) * expDecay();
                y = (body * 0.7f + n * 0.75f);
                break;
            }
            case clap:
            {
                // Trois claquements rapprochés puis une queue
                float env = 0.0f;
                for (int b = 0; b < 3; ++b)
                {
                    const float tb = t - (float) b * 0.0105f;
                    if (tb >= 0.0f)
                        env = std::max (env, std::exp (-tb / 0.0035f));
                }
                env = std::max (env, t > 0.021f ? std::exp (-(t - 0.021f) / (length * 0.35f)) * 0.8f : 0.0f);
                y = bp1.process (rng.nextBipolar()) * env * 2.4f;
                break;
            }
            case closedHat:
            case openHat:
            case ride:
            {
                // Six carrés aux rapports inharmoniques de la 808, filtrés : le métal des cymbales
                static constexpr float ratios[6] = { 1.0f, 1.4471f, 1.6170f, 1.9265f, 2.5028f, 2.6637f };
                const float base = (set.sound == ride ? 480.0f : 330.0f) * k;
                float m = 0.0f;
                for (int i = 0; i < 6; ++i)
                {
                    metalPhases[(size_t) i] += base * ratios[i] * dt;
                    metalPhases[(size_t) i] -= std::floor (metalPhases[(size_t) i]);
                    m += metalPhases[(size_t) i] < 0.5f ? 1.0f : -1.0f;
                }
                m = hp.process (bp1.process (m * 0.25f));
                const float attack = std::min (1.0f, t / 0.0008f);
                y = m * expDecay() * attack * 2.2f;
                if (set.sound == ride)
                    y += osc (phase, 3050.0f * k) * std::exp (-t / (0.35f * set.decay)) * 0.12f;
                break;
            }
            case rim:
            {
                y = (osc (phase, 1700.0f * k) * 0.7f + osc (phase2, 480.0f * k) * 0.5f) * expDecay();
                y += bp1.process (rng.nextBipolar()) * std::exp (-t / 0.004f) * 0.8f;
                break;
            }
            case tom:
            {
                const float f = 120.0f * k * (1.0f + 0.6f * std::exp (-t / 0.04f));
                y = osc (phase, f) * ampHoldDecay (0.01f);
                break;
            }
            case percFm:
            {
                // FM : porteuse 220 Hz, modulateur x1.41 dont l'indice retombe vite (percussion boisée / tribale)
                const float fc = 220.0f * k;
                const float idx = 3.5f * std::exp (-t / 0.02f);
                phase2 += fc * 1.41f * dt;
                phase2 -= std::floor (phase2);
                phase += fc * dt;
                phase -= std::floor (phase);
                y = std::sin (twoPi * phase + idx * std::sin (twoPi * phase2)) * expDecay();
                break;
            }
            case metal:
            {
                // Choc industriel : FM inharmonique (x2.76), indice élevé, saturé
                const float fc = 310.0f * k;
                const float idx = 2.0f + 6.0f * std::exp (-t / 0.06f);
                phase2 += fc * 2.76f * dt;
                phase2 -= std::floor (phase2);
                phase += fc * dt;
                phase -= std::floor (phase);
                y = std::sin (twoPi * phase + idx * std::sin (twoPi * phase2)) * expDecay();
                y = std::tanh (y * driveGain) * 0.8f * postDecay (0.0f);
                break;
            }
            case zap:
            {
                // Laser : chute de 3 kHz à 80 Hz
                const float f = (80.0f + 2900.0f * std::exp (-t / (0.018f * set.decay))) * k;
                y = osc (phase, f) * expDecay();
                break;
            }
            case noiseHit:
            {
                y = hp.process (bp1.process (rng.nextBipolar())) * expDecay() * 1.6f;
                break;
            }
            case cowbell:
            {
                const float a = squareOsc (phase, 540.0f * k), b = squareOsc (phase2, 800.0f * k);
                y = bp1.process ((a + b) * 0.5f) * expDecay() * 1.8f;
                break;
            }
            case blip:
            {
                y = squareOsc (phase, 880.0f * k) * expDecay() * 0.5f;
                break;
            }
            case shaker:
            {
                const float attack = std::min (1.0f, t / 0.008f);
                y = hp.process (bp1.process (rng.nextBipolar())) * expDecay() * attack * 1.8f;
                break;
            }
            default: break;
        }

        // Saturation par piste (les kicks ont la leur, intégrée)
        if (set.drive > 0.001f && set.sound != gabberKick && set.sound != teknoKick && set.sound != deepKick && set.sound != metal)
            y = std::tanh (y * driveGain) / std::sqrt (driveGain) * 1.3f;

        // Fondu de fin : la voix s'éteint sans clic
        y *= std::clamp ((length * 1.6f - t) / (length * 0.3f), 0.0f, 1.0f);

        t += dt;
        if (fading)
        {
            fade -= dt / 0.003f;
            if (fade <= 0.0f)
                active = false;
        }
        if (t > length * 1.6f + 0.01f)
            active = false;
        return y * vel * std::max (0.0f, fade);
    }

private:
    /** Passe-bande RBJ (gain unité au centre). */
    struct BandPass
    {
        float b0 = 1, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() noexcept { z1 = z2 = 0.0f; }
        void set (float fsHz, float centre, float q) noexcept
        {
            const float w = twoPi * std::min (centre, fsHz * 0.45f) / fsHz;
            const float alpha = std::sin (w) / (2.0f * q), a0 = 1.0f + alpha;
            b0 = alpha / a0;
            b2 = -alpha / a0;
            a1 = -2.0f * std::cos (w) / a0;
            a2 = (1.0f - alpha) / a0;
        }
        float process (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = -a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    void setupBand (float centre, float q, float hpHz) noexcept
    {
        bp1.set (fs, centre * pitchRatio, q);
        const float hpFreq = set.sound == snare ? 1500.0f * pitchRatio : hpHz * pitchRatio;
        hp.setHighpass (fs, std::min (hpFreq, fs * 0.45f), 0.707);
    }

    float osc (float& ph, float hz) noexcept
    {
        ph += hz / fs;
        ph -= std::floor (ph);
        return std::sin (twoPi * ph);
    }

    float squareOsc (float& ph, float hz) noexcept
    {
        ph += hz / fs;
        ph -= std::floor (ph);
        return ph < 0.5f ? 1.0f : -1.0f;
    }

    float expDecay() const noexcept { return std::exp (-t / (length * 0.3f)); }

    /** Tenue courte puis décroissance (corps des kicks). */
    float ampHoldDecay (float hold) const noexcept
    {
        const float attack = std::min (1.0f, t / 0.0006f);
        if (t < hold)
            return attack;
        return attack * std::exp (-(t - hold) / (length * 0.35f));
    }

    /** Décroissance appliquée APRÈS la saturation : sans elle, une queue très saturée resterait au maximum. */
    float postDecay (float hold) const noexcept { return t < hold ? 1.0f : std::exp (-(t - hold) / (length * 0.55f)); }

    float click (float len) noexcept { return t < len ? rng.nextBipolar() * (1.0f - t / len) : 0.0f; }

    float fs = 96000.0f, t = 0.0f, length = 0.2f, vel = 1.0f, fade = 1.0f;
    float phase = 0.0f, phase2 = 0.0f, pitchRatio = 1.0f, driveGain = 1.0f;
    bool active = false, fading = false;
    std::array<float, 6> metalPhases {};
    VoiceSettings set;
    ravie::dsp::FastRandom rng;
    BandPass bp1;
    ravie::dsp::Biquad hp;
};
} // namespace euclide
