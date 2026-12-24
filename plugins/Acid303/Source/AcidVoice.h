#pragma once

#include <ravie/dsp/LadderFilter.h>
#include <ravie/dsp/PolyBlepOscillator.h>

#include <algorithm>
#include <cmath>

namespace acid
{
struct VoiceParams
{
    float tuneCents = 0.0f;   // -100..+100
    float wave = 0.0f;        // 0 = dent de scie, 1 = carré
    float cutoffHz = 500.0f;  // fréquence de coupure de base
    float resonance = 0.7f;   // 0..1
    float envMod = 0.6f;      // 0..1 (profondeur de l'enveloppe de filtre)
    float decayMs = 500.0f;   // décroissance de l'enveloppe de filtre
    float accent = 0.6f;      // 0..1
    float slideMs = 60.0f;    // temps de glissé
    float drive = 0.2f;       // 0..1 (saturation de sortie)
    float sub = 0.0f;         // 0..1 : carré une octave en dessous (mod Devil Fish)
    float filterFm = 0.0f;    // 0..1 : l'oscillateur module la coupure (mod Devil Fish)
    float bendSemis = 0.0f;   // pitch bend MIDI, en demi-tons
    int distType = 0;         // 0 SOFT (tanh d'origine), 1 OVERDRIVE, 2 FUZZ, 3 TUBE
};

/** Couleurs de la saturation de sortie. x a déjà reçu le gain de DRIVE. */
inline float acidDistort (int type, float x) noexcept
{
    switch (type)
    {
        case 1: // OVERDRIVE : asymétrique (harmoniques paires), façon pédale
            return x >= 0.0f ? std::tanh (1.25f * x) : 0.85f * std::tanh (0.95f * x);
        case 2: // FUZZ : écrêtage presque dur, le carré qui arrache
        {
            const float y = 2.0f * x;
            return y / std::pow (1.0f + std::pow (std::abs (y), 6.0f), 1.0f / 6.0f);
        }
        case 3: // TUBE : chaud, rond, compresse plus qu'il ne déchire
        {
            constexpr float bias = 0.35f;
            static const float offset = std::tanh (bias);
            return (std::tanh (0.8f * x + bias) - offset) * 1.15f;
        }
        default: // SOFT : la saturation d'origine
            return std::tanh (x);
    }
}

/**
    Voix monophonique façon TB-303 :
    oscillateur → filtre ladder saturé → VCA → saturation.
    - Enveloppe de filtre (MEG) exponentielle, decay réglable (forcé court sur les notes accentuées).
    - Accent : plus de volume + "sweep" de filtre qui s'accumule sur les accents consécutifs.
    - Slide : glissé de hauteur exponentiel sans redéclencher les enveloppes.
*/
class AcidVoice
{
public:
    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        filter.prepare (sampleRate);
        attackInc = 1.0f / (0.003f * fs);
        sustainCoef = std::exp (-1.0f / (2.5f * fs));
        releaseCoef = std::exp (-1.0f / (0.004f * fs));
        accentCoef = 1.0f - std::exp (-1.0f / (0.03f * fs));
        accentGainCoef = 1.0f - std::exp (-1.0f / (0.001f * fs));
        dcR = 1.0f - (6.2831853f * 15.0f / fs);
        cachedDecayMs = cachedSlideMs = -1.0f;
        reset();
    }

    void reset()
    {
        osc.reset();
        filter.reset();
        amp = meg = accentCv = 0.0f;
        dcX = dcY = 0.0f;
        stage = Stage::idle;
    }

    void setParams (const VoiceParams& p) noexcept { params = p; }

    /** legato = true : glisse depuis la note en cours sans redéclencher les enveloppes. */
    void noteOn (int midiNote, bool isAccent, bool legato) noexcept
    {
        targetPitch = (float) midiNote;
        accented = isAccent;

        if (! legato || stage == Stage::idle || stage == Stage::release)
        {
            pitch = targetPitch;
            stage = Stage::attack;
            meg = 1.0f;
        }
    }

    void noteOff() noexcept
    {
        if (stage != Stage::idle)
            stage = Stage::release;
    }

    bool isActive() const noexcept { return stage != Stage::idle; }

    float render() noexcept
    {
        updateCoefficients();

        // --- Hauteur + slide ---
        pitch += (targetPitch - pitch) * glideCoef;
        const float hz = 440.0f * std::exp2 ((pitch + params.bendSemis + params.tuneCents * 0.01f - 69.0f) / 12.0f);
        osc.setPhaseIncrement (hz / fs);
        const auto o = osc.process();
        float x = o.saw + (o.square - o.saw) * params.wave;
        if (params.sub > 0.001f)
        {
            subPhase += hz / fs * 0.5f;
            subPhase -= std::floor (subPhase);
            // carré adouci (moins d'aliasing qu'un carré brut)
            x += params.sub * 0.8f * std::tanh (6.0f * std::sin (6.2831853f * subPhase));
        }

        // --- Enveloppe d'amplitude ---
        switch (stage)
        {
            case Stage::attack:
                amp += attackInc;
                if (amp >= 1.0f) { amp = 1.0f; stage = Stage::sustain; }
                break;
            case Stage::sustain:
                amp *= sustainCoef;
                break;
            case Stage::release:
                amp *= releaseCoef;
                if (amp < 1.0e-4f) { amp = 0.0f; stage = Stage::idle; }
                break;
            case Stage::idle:
                break;
        }

        // --- Enveloppe de filtre + accent ---
        meg *= accented ? megCoefAccent : megCoef;
        const float accentTarget = (accented && stage != Stage::idle) ? params.accent * meg : 0.0f;
        accentCv += (accentTarget - accentCv) * accentCoef;

        // --- Filtre ---
        const float octaves = std::log2 (params.cutoffHz) + params.envMod * 4.0f * meg + accentCv * 3.0f
                            + params.filterFm * 2.5f * x;
        filter.setCutoff (std::clamp (std::exp2 (octaves), 20.0f, 0.42f * fs));
        filter.setResonance (3.9f * params.resonance);
        float y = filter.process (x);

        // --- VCA + saturation ---
        // Le volume d'accent glisse si le son est déjà là (slide vers ou depuis un accent) : d'un coup, il claquait
        const float accentGainTarget = accented ? 1.0f + params.accent : 1.0f;
        accentGainA = amp < 0.01f ? accentGainTarget : accentGainA + (accentGainTarget - accentGainA) * accentGainCoef;
        accentGain = amp < 0.01f ? accentGainTarget : accentGain + (accentGainA - accentGain) * accentGainCoef;
        y *= amp * accentGain;
        const float driveGain = 1.0f + params.drive * params.drive * 24.0f;
        y = acidDistort (params.distType, y * driveGain);

        // --- Anti-DC ---
        const float out = y - dcX + dcR * dcY;
        dcX = y;
        dcY = out;
        return out * 0.7f;
    }

private:
    float subPhase = 0.0f;
    enum class Stage { idle, attack, sustain, release };

    void updateCoefficients() noexcept
    {
        if (std::abs (params.decayMs - cachedDecayMs) > 0.001f)
        {
            cachedDecayMs = params.decayMs;
            megCoef = std::exp (-4.6f / (cachedDecayMs * 0.001f * fs));
            megCoefAccent = std::exp (-4.6f / (0.2f * fs)); // sur la 303, l'accent force un decay court
        }

        if (std::abs (params.slideMs - cachedSlideMs) > 0.001f)
        {
            cachedSlideMs = params.slideMs;
            glideCoef = 1.0f - std::exp (-1.0f / (cachedSlideMs * 0.001f * fs));
        }
    }

    ravie::dsp::PolyBlepOscillator osc;
    ravie::dsp::LadderFilter filter;
    VoiceParams params;

    float fs = 44100.0f;
    Stage stage = Stage::idle;
    float pitch = 36.0f, targetPitch = 36.0f;
    bool accented = false;

    float amp = 0.0f, meg = 0.0f, accentCv = 0.0f;
    float attackInc = 0.0f, sustainCoef = 0.0f, releaseCoef = 0.0f, accentCoef = 0.0f;
    float accentGainA = 1.0f, accentGain = 1.0f, accentGainCoef = 1.0f; // lissage à deux étages (~2 ms)
    float megCoef = 0.0f, megCoefAccent = 0.0f, glideCoef = 1.0f;
    float cachedDecayMs = -1.0f, cachedSlideMs = -1.0f;
    float dcX = 0.0f, dcY = 0.0f, dcR = 0.999f;
};
} // namespace acid
