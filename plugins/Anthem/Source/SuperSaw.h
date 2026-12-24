#pragma once

#include <ravie/dsp/Declick.h>
#include <ravie/dsp/PolyBlepOscillator.h>
#include <ravie/dsp/SupersawSpread.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace anthem
{
/**
    Petit synthé supersaw polyphonique (pour écouter ANTHEM sans autre instrument) :
    7 dents de scie désaccordées et étalées en stéréo par voix, enveloppe pluck ↔ pad,
    passe-bas 2 pôles suivi par l'enveloppe, enveloppe de filtre dédiée (le « pluck » qui
    claque), couches d'octave, pitch bend et brillance (molette / aftertouch).
    Ajouts : nombre de scies (3 à 9), résonance (filtre SVF quand RESO > 0), sous-oscillateur
    une octave sous la note. Réglages à zéro / 7 scies = exactement le son d'origine.
*/
class SuperSaw
{
public:
    static constexpr int numVoices = 24;
    static constexpr int sawsPerVoice = 9; // maximum ; 7 par défaut

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        for (auto& v : voices)
            v.active = false;
        stolen.prepare (sampleRate);
    }

    /** tone : 0..1 (brillance), shape : 0 = pluck, 1 = pad. */
    void setParams (float tone, float shape) noexcept
    {
        cutoffBase = 300.0f * std::pow (60.0f, tone);   // 300 Hz .. 18 kHz
        attack = 0.002f + shape * 0.12f;
        decay = 0.18f + shape * 1.5f;
        sustain = shape * 0.75f;
        release = 0.08f + shape * 0.6f;
    }

    /** amount : 0..1, écart entre les 7 scies (0 = quasi unisson, 1 = très large). */
    void setDetune (float amount) noexcept { detuneStep = 0.02f + amount * 0.2f; }

    /** Répartition des scies : régulière (d'origine) ou irrégulière façon JP-8000. Prise en compte aux notes suivantes. */
    void setSpread (ravie::dsp::SawSpread s) noexcept { spread = s; }

    /** Enveloppe de filtre : amount 0..1 (jusqu'à +5 octaves au début de la note), decay en secondes. */
    void setFilterEnv (float amount, float decaySeconds) noexcept
    {
        fenvAmount = amount * 5.0f;
        fenvCoef = std::exp (-1.0f / (std::max (0.005f, decaySeconds) * fs));
    }

    /** Brillance supplémentaire (molette, aftertouch) : 0..1 = jusqu'à +2 octaves de filtre. */
    void setBrightness (float amount) noexcept { brightness = std::exp2 (2.0f * std::clamp (amount, 0.0f, 1.0f)); }

    /** Nombre de scies par voix (3, 5, 7 ou 9) : pris en compte aux notes suivantes. */
    void setSawCount (int count) noexcept { sawCount = std::clamp (count, 1, sawsPerVoice); }

    /** Résonance du filtre 0..1 (0 = passe-bas d'origine, sans résonance). */
    void setResonance (float amount) noexcept { resonance = std::clamp (amount, 0.0f, 1.0f); }

    /** Niveau du sous-oscillateur (sinus une octave sous la note), 0..1. */
    void setSubLevel (float amount) noexcept { subLevel = std::clamp (amount, 0.0f, 1.0f); }

    /** Pitch bend en demi-tons : appliqué tout de suite aux voix qui jouent. */
    void setBend (float semitones) noexcept
    {
        const float ratio = std::exp2 (semitones / 12.0f);
        if (std::abs (ratio - bendRatio) < 1.0e-6f)
            return;
        bendRatio = ratio;
        for (auto& v : voices)
            if (v.active)
                for (int s = 0; s < v.saws; ++s)
                    v.osc[(size_t) s].setPhaseIncrement (v.baseInc[(size_t) s] * bendRatio);
    }

    /** Note simple : la hauteur jouée est la note elle-même. */
    void noteOn (int note, float velocity) noexcept { noteOn (note, note, velocity); }

    /** key = note qui déclenche (pour noteOff), pitch = hauteur réellement jouée (couches d'octave). */
    void noteOn (int key, int note, float velocity) noexcept
    {
        Voice* v = nullptr;
        for (auto& candidate : voices)
            if (! candidate.active) { v = &candidate; break; }
        if (v == nullptr) // vol de voix : la plus ancienne
        {
            v = &voices[0];
            for (auto& candidate : voices)
                if (candidate.age > v->age) v = &candidate;
            stolen.add (v->outL, v->outR);
        }

        v->active = true;
        v->note = key;
        v->fenv = 1.0f;
        v->velocity = velocity;
        v->stage = 0;
        v->env = 0.0f;
        v->age = 0;
        v->lpL = v->lpL2 = v->lpR = v->lpR2 = 0.0f;
        v->svL1 = v->svL2 = v->svR1 = v->svR2 = 0.0f;
        v->saws = sawCount;
        v->subPhase = 0.0f;
        const float hz = 440.0f * std::exp2 ((float) (note - 69) / 12.0f);
        v->subInc = hz * 0.5f / fs;
        for (int s = 0; s < v->saws; ++s)
        {
            const float detune = spread == ravie::dsp::SawSpread::jp // demi-tons
                                     ? ravie::dsp::jpSawPosition (s, v->saws) * (float) (v->saws / 2) * detuneStep
                                     : (float) (s - v->saws / 2) * detuneStep;
            v->osc[(size_t) s].reset ((float) ((note * 7 + s * 13) % 97) / 97.0f); // phases différentes
            v->baseInc[(size_t) s] = hz * std::exp2 (detune / 12.0f) / fs;
            v->osc[(size_t) s].setPhaseIncrement (v->baseInc[(size_t) s] * bendRatio);
            v->pan[(size_t) s] = v->saws > 1 ? (float) s / (float) (v->saws - 1) : 0.5f;
        }
        // Même volume perçu quel que soit le nombre de scies (1 exactement pour 7)
        v->sawGain = v->saws == 7 ? 1.0f : std::sqrt (7.0f / (float) v->saws);
    }

    void noteOff (int note) noexcept
    {
        for (auto& v : voices)
            if (v.active && v.note == note && v.stage < 3)
                v.stage = 3;
    }

    void allNotesOff() noexcept
    {
        for (auto& v : voices)
            if (v.active)
                v.stage = 3;
    }

    void render (float& outL, float& outR) noexcept
    {
        float l = 0.0f, r = 0.0f;
        const float dt = 1.0f / fs;
        for (auto& v : voices)
        {
            if (! v.active)
                continue;
            ++v.age;

            // Enveloppe ADSR
            switch (v.stage)
            {
                case 0: v.env += dt / attack; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 1; } break;
                case 1: v.env += (sustain - v.env) * (dt / decay * 4.0f); break;
                case 3: v.env -= v.env * (dt / release * 4.0f); if (v.env < 1.0e-4f) v.active = false; break;
                default: break;
            }

            float sl = 0.0f, sr = 0.0f;
            for (int s = 0; s < v.saws; ++s)
            {
                const float x = v.osc[(size_t) s].process().saw;
                sl += x * (1.0f - v.pan[(size_t) s]);
                sr += x * v.pan[(size_t) s];
            }
            if (v.saws != 7)
            {
                sl *= v.sawGain;
                sr *= v.sawGain;
            }

            float cutoff = cutoffBase * brightness * (0.35f + 0.65f * v.env);
            if (fenvAmount > 0.0f)
            {
                cutoff *= std::exp2 (fenvAmount * v.fenv);
                v.fenv *= fenvCoef;
            }
            cutoff = std::min (cutoff, fs * 0.45f);
            float fl, fr;
            if (resonance <= 0.0f)
            {
                const float a = 1.0f - std::exp (-6.2831853f * cutoff / fs);
                v.lpL += (sl - v.lpL) * a; v.lpL2 += (v.lpL - v.lpL2) * a;
                v.lpR += (sr - v.lpR) * a; v.lpR2 += (v.lpR - v.lpR2) * a;
                fl = v.lpL2;
                fr = v.lpR2;
            }
            else
            {
                // SVF (Simper) passe-bas 12 dB : Q de 0,5 à ~10, légère saturation pour garder la crête sage
                const float gc = std::tan (3.14159265f * std::min (cutoff, fs * 0.42f) / fs);
                const float k = 2.0f - 1.9f * resonance;
                const float a1 = 1.0f / (1.0f + gc * (gc + k)), a2 = gc * a1, a3 = gc * a2;
                auto svf = [&] (float x, float& ic1, float& ic2)
                {
                    const float v3 = x - ic2;
                    const float v1 = a1 * ic1 + a2 * v3;
                    const float v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = 2.0f * v1 - ic1;
                    ic2 = 2.0f * v2 - ic2;
                    return v2;
                };
                const float drive = 0.25f / (1.0f + resonance * 1.5f); // la somme des scies peut dépasser 3
                fl = std::tanh (svf (sl, v.svL1, v.svL2) * drive) / drive;
                fr = std::tanh (svf (sr, v.svR1, v.svR2) * drive) / drive;
            }

            const float g = v.env * v.velocity * 0.17f;
            v.outL = fl * g;
            v.outR = fr * g;
            if (subLevel > 0.0f)
            {
                const float sub = std::sin (6.2831853f * v.subPhase) * subLevel * 2.2f * g;
                v.subPhase += v.subInc * bendRatio;
                v.subPhase -= std::floor (v.subPhase);
                v.outL += sub;
                v.outR += sub;
            }
            l += v.outL;
            r += v.outR;
        }
        stolen.process (l, r);
        outL = l;
        outR = r;
    }

private:
    struct Voice
    {
        bool active = false;
        int note = 0, stage = 0, age = 0, saws = 7;
        float velocity = 1.0f, env = 0.0f, fenv = 0.0f;
        std::array<float, sawsPerVoice> baseInc {};
        float lpL = 0, lpL2 = 0, lpR = 0, lpR2 = 0;
        float svL1 = 0, svL2 = 0, svR1 = 0, svR2 = 0;
        float subPhase = 0.0f, subInc = 0.0f, sawGain = 1.0f;
        float outL = 0.0f, outR = 0.0f; // dernière sortie (fondu si la voix est volée)
        std::array<ravie::dsp::PolyBlepOscillator, sawsPerVoice> osc;
        std::array<float, sawsPerVoice> pan {};
    };

    std::array<Voice, numVoices> voices;
    ravie::dsp::DeclickTail stolen;
    float fs = 44100.0f, cutoffBase = 4000.0f, detuneStep = 0.11f;
    float attack = 0.005f, decay = 0.3f, sustain = 0.2f, release = 0.2f;
    float fenvAmount = 0.0f, fenvCoef = 0.999f, brightness = 1.0f, bendRatio = 1.0f;
    float resonance = 0.0f, subLevel = 0.0f;
    int sawCount = 7;
    ravie::dsp::SawSpread spread = ravie::dsp::SawSpread::classic;
};
} // namespace anthem
