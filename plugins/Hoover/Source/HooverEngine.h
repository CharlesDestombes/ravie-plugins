#pragma once

#include <ravie/dsp/Biquad.h>
#include <ravie/dsp/Declick.h>
#include <ravie/dsp/LadderFilter.h>
#include <ravie/dsp/Random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

/*
    Moteur de HOOVER : synthé de leads hardcore / gabber / tekno.

    Par voix :  UNISON (1 à 7 oscillateurs)  ── forme SAW ↔ HOOVER (scie à largeur
                 d'impulsion) ↔ PULSE, + SYNC (oscillateur esclave), + FM (modulateur sinus)
                + SUB (carré 1 ou 2 octaves sous la note) + NOISE
                ── filtre (LP24 ladder, LP12, BP, HP) ── enveloppe d'amplitude
    Hauteur :   glide, enveloppe de pitch (le « whoop »), FALL (plongeon au relâchement),
                LFO (vibrato / sirène), pitch bend.
    Commun :    LFO (calable sur le tempo), MOD ENV (filtre, sync, FM).

    Tout le rendu des voix et la distorsion tournent suréchantillonnés ×2 (voir le processeur).
*/
namespace hoover
{
constexpr float twoPi = 6.28318530718f;

struct Params
{
    int voiceMode = 0;             // 0 POLY, 1 MONO, 2 LEGATO
    float glideMs = 0.0f, bendRange = 12.0f;

    float shape = 0.5f, pw = 0.3f, pwm = 0.4f;
    int unison = 5;
    float detune = 0.4f, width = 0.8f;
    float sub = 0.3f;
    int subOct = 1;                // 1 = -1 octave, 2 = -2 octaves
    float fm = 0.0f, ratio = 2.0f, sync = 0.0f, noise = 0.0f;

    float pStart = 0.0f, pTimeMs = 120.0f, fall = 0.0f;

    int lfoWave = 0;               // SINE, TRI, SAW DN, SQUARE, S&H
    float lfoHz = 5.0f, lfoPitch = 0.0f, lfoCut = 0.0f, lfoPw = 0.0f, lfoSync = 0.0f, lfoFadeMs = 0.0f;

    int fType = 0;                 // LP24, LP12, BP, HP
    float cutoff = 8000.0f, reso = 0.2f, keytrack = 0.3f, envAmt = 0.3f, syncEnv = 0.0f, fmEnv = 0.0f;
    float mA = 0.002f, mD = 0.3f, mS = 0.3f, mR = 0.3f;
    float aA = 0.003f, aD = 0.5f, aS = 0.9f, aR = 0.25f;
    float velSens = 0.4f;

    // Matrice de modulation supplémentaire
    float lfoFm = 0.0f, pwEnv = 0.0f;   // LFO > FM, ENV > largeur d'impulsion
    int lfo2Wave = 0, lfo2Dest = 1;     // SINE TRI SQUARE S&H ; PITCH CUTOFF WIDTH SYNC FM
    float lfo2Hz = 2.0f, lfo2Amt = 0.0f;
    int wheelDest = 0, pressDest = 1;   // VIBRATO CUTOFF SYNC FM

    // Ajouts « plus de possibilités » (valeurs par défaut = son d'origine)
    float osc2Level = 0.0f;             // 0 = OSC 2 coupé
    int osc2Wave = 0;                   // SAW, HOOVER, PULSE, SQUARE
    float osc2Semis = -12.0f;           // octave + demi-tons + désaccord fin, en demi-tons
    int chord = 0;                      // index dans chordTable()
    float filterDrive = 0.0f, velCut = 0.0f, pitchEnv = 0.0f; // saturation du filtre, vélocité > filtre, ENV > pitch (demi-tons)
    bool lfoKeyTrig = false;            // LFO relancé à chaque nouvelle note
};

/** Accords joués par une seule touche (intervalles en demi-tons, la fondamentale d'abord). */
struct Chord
{
    int count;
    int notes[4];
};
inline const Chord& chordTable (int index) noexcept
{
    static const Chord table[] = {
        { 1, { 0 } },               // OFF
        { 2, { 0, 12 } },           // OCT
        { 2, { 0, -12 } },          // -OCT
        { 2, { 0, 7 } },            // 5TH
        { 3, { 0, 7, 12 } },        // 5TH+OCT
        { 3, { 0, 3, 7 } },         // MIN
        { 3, { 0, 4, 7 } },         // MAJ
        { 4, { 0, 3, 7, 10 } },     // MIN7
        { 3, { 0, 5, 7 } },         // SUS4
        { 4, { 0, 3, 7, 12 } },     // MIN+OCT (stab rave)
    };
    constexpr int n = (int) (sizeof (table) / sizeof (table[0]));
    return table[index < 0 || index >= n ? 0 : index];
}

/** ADSR : attaque linéaire, décroissance et relâchement exponentiels. */
struct Adsr
{
    int stage = 4; // 0 A, 1 D, 2 S, 3 R, 4 off
    float value = 0.0f;
    float releaseStart = 0.0f;

    void start (bool fromZero) noexcept
    {
        if (fromZero)
            value = 0.0f;
        stage = 0;
    }
    void release() noexcept
    {
        if (stage < 3)
        {
            stage = 3;
            releaseStart = value;
        }
    }
    bool isOff() const noexcept { return stage == 4; }

    float process (float dt, float a, float d, float s, float r) noexcept
    {
        switch (stage)
        {
            case 0:
                value += dt / std::max (a, 0.0005f);
                if (value >= 1.0f) { value = 1.0f; stage = 1; }
                break;
            case 1:
                value += (s - value) * std::min (1.0f, dt * 5.0f / std::max (d, 0.001f));
                if (std::abs (value - s) < 1.0e-4f) { value = s; stage = 2; }
                break;
            case 2: value = s; break;
            case 3:
                value -= value * std::min (1.0f, dt * 5.0f / std::max (r, 0.001f));
                if (value < 1.0e-4f) { value = 0.0f; stage = 4; }
                break;
            default: break;
        }
        return value;
    }
};

/** Filtre à variables d'état (TPT) avec une légère saturation d'entrée : LP12 / BP / HP. */
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float g = 0.1f, k = 1.4f;

    void set (float cutoff, float fs, float reso) noexcept
    {
        g = std::tan (3.14159265f * std::min (cutoff, fs * 0.45f) / fs);
        k = 2.0f - 1.96f * reso;
    }
    void reset() noexcept { ic1 = ic2 = 0.0f; }

    float process (float x, int mode) noexcept
    {
        x = std::tanh (x * 0.8f) * 1.25f;
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + g * a1 * v3;
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        switch (mode)
        {
            case 2: return v1 * k;                  // BP (gain unité au centre)
            case 3: return x - k * v1 - v2;         // HP
            case 4: return x - k * v1;              // NOTCH (trou à la coupure)
            default: return v2;                     // LP12
        }
    }
};

/** Correction PolyBLEP d'une discontinuité de -2 (dent de scie montante). */
inline float blep (float t, float dt) noexcept
{
    if (dt <= 0.0f)
        return 0.0f;
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

inline float wrap01 (float p) noexcept { return p - std::floor (p); }

class Engine
{
public:
    static constexpr int maxVoices = 8;
    static constexpr int maxUnison = 7;
    static constexpr int maxOsc1 = 14;    // oscillateurs principaux par voix (accord x unison)
    static constexpr int maxOsc2 = 3;     // couche OSC 2 (unison limité à 3)
    static constexpr int maxSlots = maxOsc1 + maxOsc2;
    static constexpr int controlInterval = 16; // échantillons (suréchantillonnés) entre deux calculs de hauteur / filtre

    void prepare (double oversampledRate)
    {
        fs = (float) oversampledRate;
        for (auto& v : voices)
        {
            v = Voice {};
            v.ladderL.prepare (oversampledRate);
            v.ladderR.prepare (oversampledRate);
        }
        stolen.prepare (oversampledRate);
        heldNotes.clear();
        heldNotes.reserve (128);
        lastNote = 60.0f;
        lfoPhase = 0.0f;
        lfoHeld = 0.0f;
        bend = 0.0f;
        modWheel = 0.0f;
        pressure = 0.0f;
        trill = 0.0f;
        lfo2Phase = lfo2Out = 0.0f;
        counter = 0;
    }

    void setParams (const Params& p) noexcept { params = p; }

    /** Recale la phase du LFO (LFO calé sur le tempo de l'hôte). */
    void setLfoPhase (float phase) noexcept { lfoPhase = wrap01 (phase); }

    void pitchBend (float normalised) noexcept { bend = normalised; } // -1..1
    void modulationWheel (float v) noexcept { modWheel = v; }         // 0..1
    void channelPressure (float v) noexcept { pressure = v; }         // 0..1 (aftertouch)
    /** Décalage de hauteur commun (mode TRILL / alarme), en demi-tons. */
    void setTrill (float semis) noexcept { trill = semis; }
    void setLfo2Phase (float phase) noexcept { lfo2Phase = wrap01 (phase); }

    void noteOn (int note, float velocity) noexcept
    {
        const float vel = 1.0f - params.velSens + params.velSens * velocity;
        if (params.lfoKeyTrig && (params.voiceMode == 0 || heldNotes.empty() || params.voiceMode == 1))
        {
            lfoPhase = 0.0f;
            lfoOut = params.lfoWave == 1 ? -1.0f : (params.lfoWave == 2 || params.lfoWave == 3 ? 1.0f : 0.0f);
        }
        removeHeld (note);
        heldNotes.push_back (note);

        if (params.voiceMode == 0)
        {
            Voice& v = allocate (note);
            const float from = params.glideMs > 0.5f ? lastNote : (float) note;
            startVoice (v, note, vel, from, true);
            v.velRaw = velocity;
        }
        else
        {
            Voice& v = voices[0];
            for (size_t i = 1; i < voices.size(); ++i)
                voices[i].amp.release();
            const bool sounding = v.active && v.gate;
            const bool retrigger = params.voiceMode == 1 || ! sounding;
            if (! v.active)
                startVoice (v, note, vel, params.glideMs > 0.5f ? lastNote : (float) note, true);
            else
            {
                v.note = note;
                v.velocity = vel;
                v.velRaw = velocity;
                v.gate = true;
                v.releaseTime = 0.0f;
                if (retrigger)
                {
                    v.amp.start (false);
                    v.mod.start (false);
                    v.pitchEnvTime = 0.0f;
                    v.lfoAge = 0.0f;
                }
                if (params.glideMs <= 0.5f)
                    v.pitch = (float) note;
            }
        }
        lastNote = (float) note;
    }

    void noteOff (int note) noexcept
    {
        removeHeld (note);
        if (params.voiceMode == 0)
        {
            for (auto& v : voices)
                if (v.active && v.gate && v.note == note)
                    releaseVoice (v);
            return;
        }

        Voice& v = voices[0];
        if (! v.active || v.note != note)
            return;
        if (! heldNotes.empty()) // priorité à la dernière note encore tenue
        {
            const int back = heldNotes.back();
            v.note = back;
            if (params.voiceMode == 1)
            {
                v.amp.start (false);
                v.mod.start (false);
                v.pitchEnvTime = 0.0f;
            }
            if (params.glideMs <= 0.5f)
                v.pitch = (float) back;
            lastNote = (float) back;
        }
        else
            releaseVoice (v);
    }

    void allNotesOff() noexcept
    {
        heldNotes.clear();
        for (auto& v : voices)
            if (v.active)
                releaseVoice (v);
    }

    void killAll() noexcept
    {
        heldNotes.clear();
        for (auto& v : voices)
            v.active = false;
    }

    int activeVoiceCount() const noexcept
    {
        int c = 0;
        for (auto& v : voices)
            c += v.active ? 1 : 0;
        return c;
    }

    /** Rend un échantillon stéréo (à la fréquence suréchantillonnée). */
    void render (float& outL, float& outR) noexcept
    {
        const float dt = 1.0f / fs;
        if (--counter <= 0)
        {
            counter = controlInterval;
            updateLfo ((float) controlInterval * dt);
            for (auto& v : voices)
                if (v.active)
                    updateControl (v, (float) controlInterval * dt);
        }

        float l = 0.0f, r = 0.0f;
        const auto& p = params;
        for (auto& v : voices)
        {
            if (! v.active)
                continue;
            ++v.age;

            const float ampEnv = v.amp.process (dt, p.aA, p.aD, p.aS, p.aR);
            v.modValue = v.mod.process (dt, p.mA, p.mD, p.mS, p.mR);
            if (v.amp.isOff())
            {
                v.active = false;
                continue;
            }

            float sl = 0.0f, sr = 0.0f;
            const int uni = v.nOsc1;
            for (int u = 0; u < uni; ++u)
            {
                auto& o = v.osc[(size_t) u];
                const float inc = o.inc;
                float x;
                if (v.syncRatio > 1.001f)
                {
                    // Oscillateur esclave remis à zéro à chaque cycle du maître : le cri « sync »
                    o.master += inc;
                    o.phase += inc * v.syncRatio;
                    if (o.master >= 1.0f)
                    {
                        o.master -= 1.0f;
                        o.phase = o.master * v.syncRatio;
                    }
                    o.phase = wrap01 (o.phase);
                }
                else
                {
                    o.phase += inc;
                    if (o.phase >= 1.0f)
                        o.phase -= 1.0f;
                }

                float ph = o.phase;
                const float effInc = inc * std::max (1.0f, v.syncRatio);
                if (v.fmIndex > 0.0005f)
                {
                    o.mod += inc * p.ratio;
                    if (o.mod >= 1.0f)
                        o.mod -= 1.0f;
                    ph = wrap01 (ph + v.fmIndex * 0.35f * std::sin (twoPi * o.mod));
                }
                x = shapeMix (ph, effInc, v.pwNow, p.shape);
                sl += x * o.gainL;
                sr += x * o.gainR;
            }
            sl *= v.uniNorm;
            sr *= v.uniNorm;

            // OSC 2 : couche simple (sans sync ni FM) décalée en hauteur, sous ou sur l'oscillateur principal
            if (v.nOsc2 > 0)
            {
                float l2 = 0.0f, r2 = 0.0f;
                for (int u = maxOsc1; u < maxOsc1 + v.nOsc2; ++u)
                {
                    auto& o = v.osc[(size_t) u];
                    o.phase += o.inc;
                    if (o.phase >= 1.0f)
                        o.phase -= 1.0f;
                    const float x = shapeMix (o.phase, o.inc, v.pw2, v.shape2);
                    l2 += x * o.gainL;
                    r2 += x * o.gainR;
                }
                sl = (sl + l2 * v.osc2Norm) * v.layerNorm;
                sr = (sr + r2 * v.osc2Norm) * v.layerNorm;
            }

            // Sub (carré) + bruit
            if (p.sub > 0.001f)
            {
                v.subPhase += v.subInc;
                if (v.subPhase >= 1.0f)
                    v.subPhase -= 1.0f;
                float sq = v.subPhase < 0.5f ? 1.0f : -1.0f;
                sq += blep (v.subPhase, v.subInc);
                sq -= blep (wrap01 (v.subPhase + 0.5f), v.subInc);
                sl += sq * p.sub * 0.7f;
                sr += sq * p.sub * 0.7f;
            }
            if (p.noise > 0.001f)
            {
                const float nz = rng.nextBipolar() * p.noise * 0.6f;
                sl += nz;
                sr += nz;
            }

            // Saturation avant le filtre (DRIVE du filtre) : la résonance crie plus, le bas grossit
            if (p.filterDrive > 0.001f)
            {
                const float g = 1.0f + p.filterDrive * 7.0f;
                const float comp = 1.0f / (1.0f + p.filterDrive * 0.6f);
                sl = std::tanh (sl * g) * comp;
                sr = std::tanh (sr * g) * comp;
            }

            // Filtre
            float fl, fr;
            if (p.fType == 0)
            {
                fl = v.ladderL.process (sl * 0.7f);
                fr = v.ladderR.process (sr * 0.7f);
            }
            else if (p.fType == 5) // BP24 : deux passe-bandes en série, plus étroit et plus « nasal »
            {
                fl = v.svf2L.process (v.svfL.process (sl, 2), 2);
                fr = v.svf2R.process (v.svfR.process (sr, 2), 2);
            }
            else
            {
                fl = v.svfL.process (sl, p.fType);
                fr = v.svfR.process (sr, p.fType);
            }

            // Voix volée : la nouvelle note entre en 3 ms pendant que l'ancienne s'éteint (`stolen`)
            float steal = 1.0f;
            if (v.stealFade > 0)
            {
                --v.stealFade;
                steal = 1.0f - (float) v.stealFade / (float) stealSamples();
            }
            const float g = ampEnv * v.velocity * 0.6f * steal;
            v.outL = fl * g;
            v.outR = fr * g;
            l += v.outL;
            r += v.outR;
        }
        stolen.process (l, r);
        outL = l;
        outR = r;
    }

    float lfoValue() const noexcept { return lfoOut; }
    float bendSemitones() const noexcept { return bend * params.bendRange; }

private:
    struct Osc
    {
        float phase = 0.0f, master = 0.0f, mod = 0.0f, inc = 0.0f;
        float detune = 0.0f, gainL = 0.7f, gainR = 0.7f;
    };

    struct Voice
    {
        bool active = false, gate = false;
        int note = 60, unison = 1, stealFade = 0;
        long long age = 0;
        float velocity = 1.0f, pitch = 60.0f;
        float pitchEnvTime = 0.0f, releaseTime = 0.0f, lfoAge = 0.0f;
        float modValue = 0.0f, syncRatio = 1.0f, fmIndex = 0.0f, pwNow = 0.3f, uniNorm = 1.0f;
        float velRaw = 1.0f, pw2 = 0.3f, shape2 = 0.0f, osc2Norm = 0.0f, layerNorm = 1.0f;
        int nOsc1 = 1, nOsc2 = 0;
        float subPhase = 0.0f, subInc = 0.0f;
        float cutoffSmoothed = -1.0f;
        float outL = 0.0f, outR = 0.0f; // dernière sortie
        Adsr amp, mod;
        std::array<Osc, maxSlots> osc;
        ravie::dsp::LadderFilter ladderL, ladderR;
        Svf svfL, svfR, svf2L, svf2R;
    };

    int stealSamples() const noexcept { return (int) (fs * 0.003f); }

    void removeHeld (int note) noexcept
    {
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
    }

    Voice& allocate (int note) noexcept
    {
        for (auto& v : voices)
            if (v.active && v.note == note) // même note rejouée : on réutilise la voix
                return v;
        for (auto& v : voices)
            if (! v.active)
                return v;
        Voice* best = &voices[0];
        for (auto& v : voices) // vol : de préférence une voix relâchée, sinon la plus ancienne
        {
            const bool vRel = ! v.gate, bRel = ! best->gate;
            if ((vRel && ! bRel) || (vRel == bRel && v.age > best->age))
                best = &v;
        }
        best->stealFade = stealSamples();
        stolen.add (best->outL, best->outR);
        return *best;
    }

    void startVoice (Voice& v, int note, float vel, float fromPitch, bool resetPhases) noexcept
    {
        const bool wasActive = v.active;
        v.active = true;
        v.gate = true;
        v.note = note;
        v.velocity = vel;
        v.pitch = fromPitch;
        v.age = 0;
        v.pitchEnvTime = 0.0f;
        v.releaseTime = 0.0f;
        v.lfoAge = 0.0f;
        v.amp.start (! wasActive);
        v.mod.start (! wasActive);
        v.cutoffSmoothed = -1.0f;
        if (resetPhases)
        {
            for (int u = 0; u < maxUnison; ++u)
            {
                auto& o = v.osc[(size_t) u];
                o.phase = rng.next01();
                o.master = o.phase;
                o.mod = 0.0f;
            }
            // Oscillateurs ajoutés (accords, OSC 2) : générateur à part, le hasard du son d'origine ne bouge pas
            for (int u = maxUnison; u < maxSlots; ++u)
            {
                auto& o = v.osc[(size_t) u];
                o.phase = slotRng.next01();
                o.master = o.phase;
                o.mod = 0.0f;
            }
            v.subPhase = 0.0f;
        }
        if (! wasActive)
        {
            v.ladderL.reset();
            v.ladderR.reset();
            v.svfL.reset();
            v.svfR.reset();
            v.svf2L.reset();
            v.svf2R.reset();
        }
        counter = 0; // calcul de contrôle immédiat
    }

    void releaseVoice (Voice& v) noexcept
    {
        v.gate = false;
        v.amp.release();
        v.mod.release();
    }

    void updateLfo (float dt) noexcept
    {
        const float prev = lfoPhase;
        lfoPhase = wrap01 (lfoPhase + params.lfoHz * dt);
        if (lfoPhase < prev - 0.5f) // nouveau cycle : nouvelle valeur pour le S&H
            lfoHeld = rng.nextBipolar();
        const float ph = lfoPhase;
        switch (params.lfoWave)
        {
            case 1: lfoOut = 1.0f - 4.0f * std::abs (ph - 0.5f); break;            // triangle
            case 2: lfoOut = 1.0f - 2.0f * ph; break;                              // scie descendante
            case 3: lfoOut = ph < 0.5f ? 1.0f : -1.0f; break;                     // carré
            case 4: lfoOut += (lfoHeld - lfoOut) * 0.35f; break;                  // S&H (à peine lissé)
            default: lfoOut = std::sin (twoPi * ph); break;
        }

        // LFO 2 : libre ou calé, une destination au choix
        const float prev2 = lfo2Phase;
        lfo2Phase = wrap01 (lfo2Phase + params.lfo2Hz * dt);
        if (lfo2Phase < prev2 - 0.5f && params.lfo2Wave == 3)
            lfo2Held = lfo2Rng.nextBipolar(); // générateur à part : le hasard du reste du son ne change pas
        switch (params.lfo2Wave)
        {
            case 1: lfo2Out = 1.0f - 4.0f * std::abs (lfo2Phase - 0.5f); break;
            case 2: lfo2Out = lfo2Phase < 0.5f ? 1.0f : -1.0f; break;
            case 3: lfo2Out += (lfo2Held - lfo2Out) * 0.35f; break;
            default: lfo2Out = std::sin (twoPi * lfo2Phase); break;
        }
    }

    /** Somme des modulations « performance » vers une destination (0 PITCH/VIBRATO, 1 CUTOFF, 2 WIDTH, 3 SYNC, 4 FM). */
    float perfMod (int dest) const noexcept
    {
        // molette / aftertouch : 0 VIBRATO, 1 CUTOFF, 2 SYNC, 3 FM -> mêmes codes que LFO 2 (WIDTH sauté)
        auto map = [] (int d) { return d == 0 ? 0 : (d == 1 ? 1 : d + 1); };
        float v = 0.0f;
        if (map (params.wheelDest) == dest && dest != 0)
            v += modWheel;
        if (map (params.pressDest) == dest && dest != 0)
            v += pressure;
        return v;
    }

    void updateControl (Voice& v, float dt) noexcept
    {
        const auto& p = params;

        // Glide (exponentiel) vers la note
        if (p.glideMs > 0.5f)
            v.pitch += ((float) v.note - v.pitch) * std::min (1.0f, dt * 3.0f / (p.glideMs * 0.001f));
        else
            v.pitch = (float) v.note;

        // Enveloppe de pitch (whoop d'attaque) et plongeon au relâchement
        v.pitchEnvTime += dt;
        float semis = v.pitch;
        if (std::abs (p.pStart) > 0.01f)
            semis += p.pStart * std::exp (-5.0f * v.pitchEnvTime / std::max (0.005f, p.pTimeMs * 0.001f));
        if (! v.gate)
        {
            v.releaseTime += dt;
            if (p.fall > 0.01f)
                semis -= p.fall * std::pow (std::min (1.0f, v.releaseTime / std::max (0.02f, p.aR)), 0.7f);
        }

        // LFO (avec fondu d'entrée) + molette de modulation = vibrato
        v.lfoAge += dt;
        const float fade = p.lfoFadeMs < 1.0f ? 1.0f : std::min (1.0f, v.lfoAge / (p.lfoFadeMs * 0.001f));
        const float lfo = lfoOut * fade;
        const float vibratoDepth = (p.wheelDest == 0 ? modWheel : 0.0f) + (p.pressDest == 0 ? pressure : 0.0f);
        const float l2 = lfo2Out * p.lfo2Amt;
        semis += lfo * (p.lfoPitch + vibratoDepth * 1.0f) + bend * p.bendRange + trill;
        if (std::abs (p.pitchEnv) > 0.01f) // ENV > PITCH : l'enveloppe de modulation tire la hauteur
            semis += p.pitchEnv * v.modValue;
        if (p.lfo2Dest == 0)
            semis += l2 * 12.0f;

        const float hz = 440.0f * std::exp2 ((semis - 69.0f) / 12.0f);

        // Unison : écarts inégaux (façon supersaw), répartition stéréo.
        // Avec un accord, chaque note de l'accord a sa propre pile d'unison (14 oscillateurs au plus par voix).
        const int uniParam = std::clamp (p.unison, 1, maxUnison);
        const Chord& chord = chordTable (p.chord);
        const int uni = std::min (uniParam, maxOsc1 / chord.count);
        if (uni != v.unison || v.nOsc1 != uni * chord.count)
        {
            v.unison = uni;
            v.nOsc1 = uni * chord.count;
            v.uniNorm = 1.0f / std::sqrt ((float) uni) * (chord.count > 1 ? 1.4f / std::sqrt ((float) chord.count) : 1.0f);
        }
        static constexpr float spread[maxUnison] = { 0.0f, -1.0f, 1.0f, -0.62f, 0.62f, -0.27f, 0.29f };
        static constexpr float panPos[maxUnison] = { 0.0f, -1.0f, 1.0f, -0.66f, 0.66f, -0.33f, 0.33f };
        const float detuneSemis = p.detune * p.detune * 0.9f; // 0..0.9 demi-ton de chaque côté
        for (int c = 0; c < chord.count; ++c)
        {
            const float chordRatio = c == 0 ? 1.0f : std::exp2 ((float) chord.notes[c] / 12.0f);
            for (int u = 0; u < uni; ++u)
            {
                auto& o = v.osc[(size_t) (c * uni + u)];
                const float d = uni == 1 ? 0.0f : spread[u] * detuneSemis;
                o.inc = std::min (0.45f, hz * chordRatio * std::exp2 (d / 12.0f) / fs);
                float pan = uni == 1 ? 0.0f : panPos[u] * p.width;
                if (chord.count > 1 && uni == 1) // accord sans unison : les notes s'ouvrent dans le champ stéréo
                    pan = (c % 2 == 0 ? -0.4f : 0.4f) * p.width * (c == 0 ? 0.0f : 1.0f);
                o.gainL = std::sqrt (0.5f * (1.0f - pan));
                o.gainR = std::sqrt (0.5f * (1.0f + pan));
            }
        }

        // OSC 2 : jusqu'à 3 oscillateurs, désaccordés comme l'unison, panoramique inversé pour élargir
        if (p.osc2Level > 0.001f)
        {
            const int uni2 = std::min (uniParam, maxOsc2);
            static constexpr float spread2[maxOsc2] = { 0.0f, 0.8f, -0.8f };
            const float hz2 = hz * std::exp2 (p.osc2Semis / 12.0f);
            for (int u = 0; u < uni2; ++u)
            {
                auto& o = v.osc[(size_t) (maxOsc1 + u)];
                const float d = uni2 == 1 ? 0.0f : spread2[u] * detuneSemis;
                o.inc = std::min (0.45f, hz2 * std::exp2 (d / 12.0f) / fs);
                const float pan = uni2 == 1 ? 0.0f : -spread2[u] * p.width;
                o.gainL = std::sqrt (0.5f * (1.0f - pan));
                o.gainR = std::sqrt (0.5f * (1.0f + pan));
            }
            v.nOsc2 = uni2;
            v.osc2Norm = p.osc2Level / std::sqrt ((float) uni2);
            v.layerNorm = 1.0f / std::sqrt (1.0f + p.osc2Level * p.osc2Level * 0.6f);
            static constexpr float shapes[] = { 0.0f, 0.5f, 1.0f, 1.0f };
            v.shape2 = shapes[std::clamp (p.osc2Wave, 0, 3)];
        }
        else
            v.nOsc2 = 0;
        v.subInc = hz / (p.subOct >= 2 ? 4.0f : 2.0f) / fs;

        // Modulations : largeur d'impulsion, sync, FM, filtre
        const float m = v.modValue;
        v.pwNow = std::clamp (p.pw + p.pwm * 0.22f * lfoOut + p.lfoPw * 0.25f * lfo + p.pwEnv * 0.4f * m
                                  + (p.lfo2Dest == 2 ? l2 * 0.25f : 0.0f), 0.04f, 0.96f);
        v.pw2 = p.osc2Wave == 3 ? 0.5f : v.pwNow; // SQUARE : carré fixe, sinon suit la largeur de l'OSC 1
        v.syncRatio = 1.0f + 7.0f * std::clamp (p.sync + p.syncEnv * m + p.lfoSync * 0.5f * lfo
                                                    + (p.lfo2Dest == 3 ? l2 * 0.5f : 0.0f) + perfMod (3) * 0.6f, 0.0f, 1.0f);
        v.fmIndex = std::clamp (p.fm + p.fmEnv * m + p.lfoFm * 0.5f * lfo + (p.lfo2Dest == 4 ? l2 * 0.5f : 0.0f) + perfMod (4) * 0.6f,
                                0.0f, 1.0f) * 4.0f;

        const float octaves = p.envAmt * m * 6.0f + p.keytrack * ((float) v.note - 60.0f) / 12.0f + p.lfoCut * lfo * 3.0f
                            + (p.lfo2Dest == 1 ? l2 * 3.0f : 0.0f) + perfMod (1) * 3.0f
                            + p.velCut * (v.velRaw - 1.0f) * 4.0f; // VEL > CUT : jouer doucement assombrit
        float cutoff = std::clamp (p.cutoff * std::exp2 (octaves), 25.0f, 20000.0f);
        if (v.cutoffSmoothed < 0.0f)
            v.cutoffSmoothed = cutoff;
        v.cutoffSmoothed += (cutoff - v.cutoffSmoothed) * 0.35f;
        cutoff = std::min (v.cutoffSmoothed, fs * 0.42f);
        if (p.fType == 0)
        {
            v.ladderL.setCutoff (cutoff);
            v.ladderR.setCutoff (cutoff);
            v.ladderL.setResonance (p.reso * 3.9f);
            v.ladderR.setResonance (p.reso * 3.9f);
        }
        else
        {
            v.svfL.set (cutoff, fs, p.reso);
            v.svfR.set (cutoff, fs, p.reso);
            if (p.fType == 5)
            {
                v.svf2L.set (cutoff, fs, p.reso);
                v.svf2R.set (cutoff, fs, p.reso);
            }
        }
    }

public:
    /** SAW (0) ── HOOVER (0.5 : scie + impulsion, la « scie à largeur d'impulsion » des Juno) ── PULSE (1). */
    static float shapeMix (float ph, float dt, float pw, float shape) noexcept
    {
        const float saw = 2.0f * ph - 1.0f - blep (ph, dt);
        const float p2 = wrap01 (ph + pw);
        const float saw2 = 2.0f * p2 - 1.0f - blep (p2, dt);
        const float pulse = saw - saw2;         // impulsion de largeur pw, moyenne nulle
        const float hooverWave = 0.5f * (saw + pulse);
        if (shape < 0.5f)
            return saw + (hooverWave - saw) * (shape * 2.0f);
        return hooverWave + (pulse - hooverWave) * ((shape - 0.5f) * 2.0f);
    }

private:
    Params params;
    std::array<Voice, maxVoices> voices;
    ravie::dsp::DeclickTail stolen;
    std::vector<int> heldNotes;
    ravie::dsp::FastRandom rng { 0x400BEEu };
    float fs = 96000.0f, lastNote = 60.0f;
    float lfoPhase = 0.0f, lfoOut = 0.0f, lfoHeld = 0.0f, bend = 0.0f, modWheel = 0.0f;
    float lfo2Phase = 0.0f, lfo2Out = 0.0f, lfo2Held = 0.0f, pressure = 0.0f, trill = 0.0f;
    ravie::dsp::FastRandom lfo2Rng { 0x2F02u };
    ravie::dsp::FastRandom slotRng { 0x5107u };
    int counter = 0;
};

//==============================================================================
/** Distorsions (à la fréquence suréchantillonnée) : SOFT, HARD, FOLD, RECT, CRUSH. */
class Distortion
{
public:
    void prepare (double rate) noexcept
    {
        fs = (float) rate;
        holdL = holdR = 0.0f;
        holdCount = 0.0f;
        dcL.reset();
        dcR.reset();
        dcL.setHighpass (rate, 18.0, 0.707);
        dcR.setHighpass (rate, 18.0, 0.707);
    }

    void set (int type, float drive, float mix) noexcept
    {
        kind = type;
        amount = drive;
        wet = mix;
    }

    void process (float& l, float& r) noexcept
    {
        if (amount < 0.001f || wet < 0.001f)
            return;
        const float gain = 1.0f + amount * amount * 40.0f;
        const float comp = 1.0f / (1.0f + amount * 1.2f);
        float dl = l, dr = r;
        if (kind == 4) // CRUSH : réduction de fréquence et de bits
        {
            const float step = 1.0f + amount * 22.0f;
            holdCount += 1.0f;
            if (holdCount >= step)
            {
                holdCount -= step;
                holdL = l;
                holdR = r;
            }
            const float levels = std::exp2 (12.0f - amount * 9.0f);
            dl = std::round (std::tanh (holdL * (1.0f + amount * 4.0f)) * levels) / levels;
            dr = std::round (std::tanh (holdR * (1.0f + amount * 4.0f)) * levels) / levels;
        }
        else
        {
            dl = shapeSample (l * gain) * comp * 1.6f;
            dr = shapeSample (r * gain) * comp * 1.6f;
        }
        if (kind == 3)
        {
            dl = dcL.process (dl);
            dr = dcR.process (dr);
        }
        l += (dl - l) * wet;
        r += (dr - r) * wet;
    }

private:
    float shapeSample (float x) const noexcept
    {
        switch (kind)
        {
            case 1: return std::clamp (x, -1.0f, 1.0f) * 0.85f;                                  // HARD
            case 2: return std::sin (std::clamp (x, -40.0f, 40.0f) * 0.9f) * 0.8f;               // FOLD
            case 3: { const float t = std::tanh (x); return (std::abs (t) * 1.6f - 0.6f + t * 0.4f) * 0.7f; } // RECT
            default: return std::tanh (x) * 0.8f;                                                 // SOFT
        }
    }

    float fs = 96000.0f;
    int kind = 0;
    float amount = 0.0f, wet = 1.0f;
    float holdL = 0.0f, holdR = 0.0f, holdCount = 0.0f;
    ravie::dsp::Biquad dcL, dcR;
};

//==============================================================================
/** Chorus stéréo 2 lignes (l'ingrédient indispensable du hoover). */
class Chorus
{
public:
    void prepare (double rate)
    {
        fs = (float) rate;
        size = 1;
        while (size < (int) (rate * 0.05))
            size <<= 1;
        bufL.assign ((size_t) size, 0.0f);
        bufR.assign ((size_t) size, 0.0f);
        write = 0;
        phase = 0.0f;
    }

    void process (float& l, float& r, float amount) noexcept
    {
        bufL[(size_t) write] = l;
        bufR[(size_t) write] = r;
        if (amount > 0.001f)
        {
            phase = wrap01 (phase + 0.55f / fs);
            const float depth = 0.0015f + amount * 0.0045f;
            const float dA = (0.009f + depth * (0.5f + 0.5f * std::sin (twoPi * phase))) * fs;
            const float dB = (0.011f + depth * (0.5f + 0.5f * std::sin (twoPi * (phase + 0.5f)))) * fs;
            const float wl = read (bufR, dA) * 0.6f + read (bufL, dB) * 0.4f;
            const float wr = read (bufL, dB) * 0.6f + read (bufR, dA) * 0.4f;
            const float mix = std::min (1.0f, amount * 1.3f) * 0.5f;
            l = l * (1.0f - mix * 0.4f) + wl * mix;
            r = r * (1.0f - mix * 0.4f) + wr * mix;
        }
        write = (write + 1) & (size - 1);
    }

private:
    float read (const std::vector<float>& b, float delay) const noexcept
    {
        float pos = (float) write - delay;
        while (pos < 0.0f)
            pos += (float) size;
        const int i = (int) pos;
        const float f = pos - (float) i;
        const float a = b[(size_t) (i & (size - 1))], c = b[(size_t) ((i + 1) & (size - 1))];
        return a + (c - a) * f;
    }

    float fs = 48000.0f, phase = 0.0f;
    int size = 1, write = 0;
    std::vector<float> bufL, bufR;
};
} // namespace hoover
