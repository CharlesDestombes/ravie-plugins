#pragma once

#include <ravie/dsp/PolyBlepOscillator.h>

#include <array>
#include <cmath>

namespace anthem
{
/**
    Petit synthé supersaw polyphonique (pour écouter ANTHEM sans autre instrument) :
    7 dents de scie désaccordées et étalées en stéréo par voix, enveloppe pluck ↔ pad,
    passe-bas 2 pôles suivi par l'enveloppe.
*/
class SuperSaw
{
public:
    static constexpr int numVoices = 24;
    static constexpr int sawsPerVoice = 7;

    void prepare (double sampleRate)
    {
        fs = (float) sampleRate;
        for (auto& v : voices)
            v.active = false;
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

    void noteOn (int note, float velocity) noexcept
    {
        Voice* v = nullptr;
        for (auto& candidate : voices)
            if (! candidate.active) { v = &candidate; break; }
        if (v == nullptr) // vol de voix : la plus ancienne
        {
            v = &voices[0];
            for (auto& candidate : voices)
                if (candidate.age > v->age) v = &candidate;
        }

        v->active = true;
        v->note = note;
        v->velocity = velocity;
        v->stage = 0;
        v->env = 0.0f;
        v->age = 0;
        v->lpL = v->lpL2 = v->lpR = v->lpR2 = 0.0f;
        const float hz = 440.0f * std::exp2 ((float) (note - 69) / 12.0f);
        for (int s = 0; s < sawsPerVoice; ++s)
        {
            const float detune = (float) (s - sawsPerVoice / 2) * detuneStep;            // demi-tons
            v->osc[(size_t) s].reset ((float) ((note * 7 + s * 13) % 97) / 97.0f); // phases différentes
            v->osc[(size_t) s].setPhaseIncrement (hz * std::exp2 (detune / 12.0f) / fs);
            v->pan[(size_t) s] = (float) s / (float) (sawsPerVoice - 1);
        }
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
            for (int s = 0; s < sawsPerVoice; ++s)
            {
                const float x = v.osc[(size_t) s].process().saw;
                sl += x * (1.0f - v.pan[(size_t) s]);
                sr += x * v.pan[(size_t) s];
            }

            const float cutoff = std::min (cutoffBase * (0.35f + 0.65f * v.env), fs * 0.45f);
            const float a = 1.0f - std::exp (-6.2831853f * cutoff / fs);
            v.lpL += (sl - v.lpL) * a; v.lpL2 += (v.lpL - v.lpL2) * a;
            v.lpR += (sr - v.lpR) * a; v.lpR2 += (v.lpR - v.lpR2) * a;

            const float g = v.env * v.velocity * 0.17f;
            l += v.lpL2 * g;
            r += v.lpR2 * g;
        }
        outL = l;
        outR = r;
    }

private:
    struct Voice
    {
        bool active = false;
        int note = 0, stage = 0, age = 0;
        float velocity = 1.0f, env = 0.0f;
        float lpL = 0, lpL2 = 0, lpR = 0, lpR2 = 0;
        std::array<ravie::dsp::PolyBlepOscillator, sawsPerVoice> osc;
        std::array<float, sawsPerVoice> pan {};
    };

    std::array<Voice, numVoices> voices;
    float fs = 44100.0f, cutoffBase = 4000.0f, detuneStep = 0.11f;
    float attack = 0.005f, decay = 0.3f, sustain = 0.2f, release = 0.2f;
};
} // namespace anthem
