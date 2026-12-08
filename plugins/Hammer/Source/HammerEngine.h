#pragma once

#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Biquad.h>
#include <ravie/dsp/Random.h>

#include <cmath>

namespace hammer
{
enum class DistType { tube = 0, hard = 1, fold = 2, rect = 3, rave = 4, digi = 5 };

/** Tous les réglages d'un kick. */
struct KickParams
{
    // Pitch
    float tuneSt = 0.0f;        // décalage par rapport à la note jouée
    bool keyTrack = true;       // la hauteur suit la note MIDI (sinon fixée sur C1 = 65 Hz)
    float pitchStartSt = 36.0f; // hauteur de départ au-dessus de la note
    float pitchTimeMs = 35.0f;  // durée du balayage
    float pitchCurve = 0.3f;    // 0 = exponentiel, 1 = "zoom" (chute raide + longue traîne)
    float tailDropSt = 2.0f;    // chute de hauteur supplémentaire sur toute la queue

    // Amplitude
    float attackMs = 0.5f;
    float holdMs = 60.0f;
    float tailMs = 300.0f;
    float tailShape = 0.5f;     // 0 = gros sustain, 1 = punch
    float wave = 0.2f;          // 0 = sinus pur, 1 = sinus saturé (presque carré)
    float velSens = 0.3f;

    // Click
    float click = 0.4f;
    float clickTone = 4000.0f;

    // Distorsion
    float drive = 0.6f;         // étage 1 (tanh)
    float focusHz = 120.0f;     // coupe-bas avant l'étage 2 : la distorsion travaille les médiums
    float bite = 0.6f;          // boost de médiums entre les deux étages
    float biteFreq = 1000.0f;
    DistType type = DistType::hard;
    float amount = 0.5f;        // étage 2
    float smash = 0.5f;         // étage 3 (saturation finale)
    float toneHz = 9000.0f;     // passe-bas après distorsion
    float crush = 0.0f;         // bits + sous-échantillonnage

    // Sortie
    float sub = 0.4f;           // couche sub propre ajoutée après la distorsion
    float outputDb = 0.0f;
    bool clip = true;

    // Couche de transitoire (sample importé joué à chaque coup)
    float transientLevel = 0.0f;
    float transientTuneSt = 0.0f;

    // Rumble : réverbe distordue et filtrée, creusée par le kick
    float rumble = 0.0f;
    float rumbleSize = 0.7f;
    float rumbleToneHz = 160.0f;
    float rumbleDrive = 0.5f;
    float rumbleDuck = 1.0f;    // profondeur du creusement du rumble sous le kick (et sous la basse BASS)

    // Basse calée sur le kick (rolling / offbeat), jouée dans la même chaîne de distorsion
    float bassLevel = 0.7f;
    float bassTuneSt = 0.0f;
    float bassDecayMs = 120.0f;
    float bassPunch = 0.4f;

    float bendSt = 0.0f;        // pitch bend MIDI (demi-tons), appliqué aux coups en cours

    float totalLengthMs() const noexcept { return attackMs + holdMs + tailMs; }

    /** Hauteur (en demi-tons au-dessus de la note de base) à l'instant t (secondes). */
    float pitchOffsetAt (float t) const noexcept
    {
        const float tau = pitchTimeMs * 0.001f;
        const float expo = std::exp (-t / tau);
        const float zoom = 1.0f / (1.0f + 4.0f * t / tau);
        const float e = expo + (zoom - expo) * pitchCurve;
        const float drop = tailDropSt * std::min (1.0f, t / (totalLengthMs() * 0.001f));
        return pitchStartSt * e - drop;
    }

    /** Enveloppe d'amplitude à l'instant t (secondes), 0 après la fin. */
    float ampAt (float t) const noexcept
    {
        const float a = attackMs * 0.001f, h = holdMs * 0.001f, tl = tailMs * 0.001f;
        if (t < a)
            return t / a;
        if (t < a + h)
            return 1.0f;
        const float x = (t - a - h) / tl;
        if (x >= 1.0f)
            return 0.0f;
        const float k = std::exp (std::log (0.35f) + tailShape * (std::log (5.0f) - std::log (0.35f)));
        return std::pow (1.0f - x, k);
    }
};

//==============================================================================
/** Une frappe de kick (corps + click), calculée au taux suréchantillonné. */
class KickVoice
{
public:
    struct Output
    {
        float drive = 0.0f; // corps (éventuellement saturé) + click → part dans la distorsion
        float sub = 0.0f;   // sinus propre à la même hauteur → ajouté après la distorsion
        float env = 0.0f;   // enveloppe d'amplitude AVANT distorsion (0..1) : sert à creuser le rumble
        float gain = 0.0f;  // vélocité (et BASS LEVEL) : appliquée APRÈS la distorsion, sinon elle l'efface
    };

    void prepare (double sampleRate) noexcept
    {
        fs = (float) sampleRate;
        dt = 1.0f / fs;
        active = false;
    }

    void trigger (float hz, float gain) noexcept
    {
        baseHz = hz;
        velocityGain = gain;
        t = 0.0f;
        phase = 0.0;
        fadeOut = 1.0f;
        releasing = false;
        clickLp = clickHp = 0.0f;
        active = true;
    }

    /** Fondu de sortie très court (quand un nouveau kick coupe celui-ci). */
    void choke() noexcept { releasing = true; }

    bool isActive() const noexcept { return active; }

    Output render (const KickParams& p, ravie::dsp::FastRandom& rng) noexcept
    {
        if (! active)
            return {};

        // Hauteur
        const float st = p.pitchOffsetAt (t) + p.bendSt;
        const float hz = std::min (baseHz * std::exp2 (st / 12.0f), fs * 0.45f);
        phase += hz * dt;
        phase -= std::floor (phase);
        const float sine = std::sin (6.2831853f * (float) phase);
        float body = sine;
        if (p.wave > 0.001f)
        {
            const float k = 1.0f + p.wave * 6.0f;
            body = std::tanh (body * k) / std::tanh (k);
        }

        // Amplitude
        const float amp = p.ampAt (t);

        // Click : bruit filtré très court
        float clk = 0.0f;
        if (t < 0.012f && p.click > 0.0f)
        {
            const float n = rng.nextBipolar();
            const float aLp = 1.0f - std::exp (-6.2831853f * std::min (p.clickTone * 1.5f, fs * 0.45f) * dt);
            const float aHp = 1.0f - std::exp (-6.2831853f * p.clickTone * 0.35f * dt);
            clickLp += (n - clickLp) * aLp;
            clickHp += (clickLp - clickHp) * aHp;
            clk = (clickLp - clickHp) * std::exp (-t / 0.0018f) * p.click * 2.5f;
        }

        if (releasing)
        {
            fadeOut -= dt / 0.004f;
            if (fadeOut <= 0.0f)
                active = false;
        }

        t += dt;
        if (t * 1000.0f > p.totalLengthMs())
            active = false;

        // La couche distordue part à pleine force (la vélocité est appliquée après la distorsion,
        // qui sinon remettait tout à niveau) ; le sub propre, lui, la reçoit directement.
        const float f = std::max (0.0f, fadeOut);
        return { (body * amp + clk) * f, sine * amp * velocityGain * f, amp * f, velocityGain };
    }

private:
    float fs = 192000.0f, dt = 1.0f / 192000.0f;
    float t = 0.0f, baseHz = 55.0f, velocityGain = 1.0f, fadeOut = 1.0f;
    double phase = 0.0;
    float clickLp = 0.0f, clickHp = 0.0f;
    bool active = false, releasing = false;
};

//==============================================================================
/**
    Moteur complet : 2 voix (pour couper proprement un kick par le suivant),
    chaîne de distorsion suréchantillonnée x4 :
        DRIVE (tanh) > FOCUS (coupe-bas) > BITE (boost médiums) > TYPE/AMOUNT > SMASH > TONE
    + couche SUB propre ajoutée après, puis crush, anti-DC, volume et clipper.
    Utilisé à la fois par le plugin et par l'affichage de la forme d'onde.
*/
class HammerEngine
{
public:
    void prepare (double sampleRate, int maxBlockSize)
    {
        fs = sampleRate;
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
            1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        oversampler->initProcessing ((size_t) juce::jmax (1, maxBlockSize));
        osRate = fs * 4.0;
        eqGlide = 1.0f - std::exp (-32.0f / (0.015f * (float) osRate));
        for (auto& v : voices)
            v.prepare (osRate);
        bassVoice.prepare (osRate);
        bassEnvBuf.assign ((size_t) juce::jmax (1, maxBlockSize) + 1, 0.0f);
        kickEnvBuf.assign ((size_t) juce::jmax (1, maxBlockSize) + 1, 0.0f);
        bassEnvRelease = 1.0f - std::exp (-1.0f / (0.08f * (float) osRate));
        reset();
        dcR = 1.0f - (float) (6.2831853 * 12.0 / fs);
        reverb.setSampleRate (fs);
        rumbleHp.setHighpass (fs, 32.0, 0.7071);
        envRelease = 1.0f - std::exp (-1.0f / (0.03f * (float) fs));
        postGainCoef = 1.0f - std::exp (-1.0f / (0.002f * (float) osRate));
    }

    /** Nouveau sample de transitoire (thread message). sampleRate = fréquence du fichier. */
    void setTransientSample (std::vector<float> data, double sampleRate)
    {
        const juce::SpinLock::ScopedLockType sl (transientLock);
        transient = std::move (data);
        transientRate = sampleRate;
        transientPos = 1.0e12;
    }
    bool hasTransientSample() const
    {
        const juce::SpinLock::ScopedLockType sl (transientLock);
        return ! transient.empty();
    }

    void reset()
    {
        if (oversampler != nullptr)
            oversampler->reset();
        biteEq.reset();
        for (auto* f : { &focusHp1, &focusHp2, &subLp1, &subLp2 })
            f->reset();
        toneLp.reset();
        dcX = dcY = 0.0f;
        holdCounter = 0;
        heldSample = 0.0f;
        coefsValid = false;
        reverb.reset();
        rumbleLp1.reset();
        rumbleLp2.reset();
        rumbleHp.reset();
        kickEnv = 0.0f;
        bassEnvOs = 0.0f;
        postGain = postGainTarget = 1.0f;
        transientPos = 1.0e12;
    }

    float getLatencySamples() const { return oversampler != nullptr ? oversampler->getLatencyInSamples() : 0.0f; }

    void setParams (const KickParams& p) noexcept
    {
        const bool eqChanged = ! coefsValid;
        params = p;

        // La basse : un coup court, sans grand balayage de hauteur ni click, dans la même chaîne
        bassParams = p;
        bassParams.pitchStartSt = p.bassPunch * 24.0f;
        bassParams.pitchTimeMs = 10.0f;
        bassParams.pitchCurve = 0.0f;
        bassParams.tailDropSt = 0.0f;
        bassParams.attackMs = 0.6f;
        bassParams.holdMs = 0.0f;
        bassParams.tailMs = p.bassDecayMs;
        bassParams.tailShape = 0.55f;
        bassParams.click = p.click * 0.25f;
        if (eqChanged && ! coefsValid)
        {
            // premier réglage (ou après reset) : on part directement des bonnes valeurs
            eqNow = { p.bite, p.biteFreq, p.toneHz, p.focusHz };
            updateEqCoefs();
            coefsValid = true;
        }
        if (std::abs (p.rumbleToneHz - lastRumbleTone) > 0.01f)
        {
            lastRumbleTone = p.rumbleToneHz;
            rumbleLp1.setLowpass (fs, p.rumbleToneHz, 0.7071);
            rumbleLp2.setLowpass (fs, p.rumbleToneHz, 0.7071);
        }
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.55f + 0.44f * p.rumbleSize;
        rp.damping = 0.25f;
        rp.wetLevel = 1.0f;
        rp.dryLevel = 0.0f;
        rp.width = 0.0f;
        reverb.setParameters (rp);
    }

    void trigger (int midiNote, float velocity01) noexcept
    {
        const int note = params.keyTrack ? midiNote : 36;
        const float hz = 440.0f * std::exp2 (((float) note + params.tuneSt - 69.0f) / 12.0f);
        const float gain = 1.0f - params.velSens + params.velSens * velocity01;

        // L'ancienne voix est coupée en douceur (4 ms), la nouvelle démarre
        voices[(size_t) current].choke();
        current = 1 - current;
        voices[(size_t) current].trigger (hz, gain);
        transientPos = 0.0;
        transientGain = gain;
    }

    /** Coup de basse (BASS) : coupe la queue du kick en cours, comme une vraie basse rolling. */
    void triggerBass (int midiNote, float velocity01) noexcept
    {
        const int note = params.keyTrack ? midiNote : 36;
        const float hz = 440.0f * std::exp2 (((float) note + params.tuneSt + params.bassTuneSt - 69.0f) / 12.0f);
        const float gain = (1.0f - params.velSens + params.velSens * velocity01) * params.bassLevel;
        voices[0].choke();
        voices[1].choke();
        bassVoice.trigger (hz, gain);
    }

    /** BITE / TONE / FOCUS glissent vers leur réglage (≈ 15 ms) au lieu de sauter :
        un biquad dont les coefficients changent d'un coup peut sortir un pic de +20 dB. */
    struct EqState { float bite, biteFreq, toneHz, focusHz; };

    void glideEq() noexcept
    {
        auto logGlide = [this] (float& now, float target)
        {
            const float lt = std::log (std::max (1.0f, target)), ln = std::log (std::max (1.0f, now));
            const float d = lt - ln;
            if (std::abs (d) < 1.0e-4f) { now = target; return false; }
            now = std::exp (ln + d * eqGlide);
            return true;
        };
        bool changed = logGlide (eqNow.biteFreq, params.biteFreq);
        changed = logGlide (eqNow.toneHz, params.toneHz) || changed;
        // FOCUS : sous 25 Hz = coupé (le filtre de séparation reste à 160 Hz pour le sub)
        const float focusTarget = params.focusHz > 25.0f ? params.focusHz : 160.0f;
        changed = logGlide (eqNow.focusHz, focusTarget) || changed;
        const float db = params.bite - eqNow.bite;
        if (std::abs (db) > 1.0e-4f) { eqNow.bite += db * eqGlide; changed = true; }
        else eqNow.bite = params.bite;
        if (changed)
            updateEqCoefs();
    }

    void updateEqCoefs() noexcept
    {
        biteEq.setPeak (osRate, eqNow.biteFreq, 0.9, eqNow.bite * 18.0);
        toneLp.setLowpass (osRate, eqNow.toneHz, 0.707);
        // FOCUS = filtre de séparation Linkwitz-Riley 4e ordre (2 Butterworth en cascade) :
        // la couche distordue passe par le passe-haut, le sub par le passe-bas.
        // Les deux sorties sont en phase à toutes les fréquences → aucune annulation.
        const double split = eqNow.focusHz > 25.0f ? eqNow.focusHz : 160.0;
        focusHp1.setHighpass (osRate, split, 0.7071);
        focusHp2.setHighpass (osRate, split, 0.7071);
        subLp1.setLowpass (osRate, split, 0.7071);
        subLp2.setLowpass (osRate, split, 0.7071);
    }

    bool isSounding() const noexcept { return voices[0].isActive() || voices[1].isActive() || bassVoice.isActive(); }

    /** Rend numSamples échantillons mono dans out (écrase son contenu). */
    void process (float* out, int numSamples) noexcept
    {
        std::fill (out, out + numSamples, 0.0f);
        juce::dsp::AudioBlock<float> block (&out, 1, (size_t) numSamples);
        auto os = oversampler->processSamplesUp (block);
        float* x = os.getChannelPointer (0);
        const int n = (int) os.getNumSamples();

        const float drive1 = juce::Decibels::decibelsToGain (params.drive * 36.0f);
        const float drive2 = 1.0f + params.amount * params.amount * 29.0f;
        const bool useFocus = params.focusHz > 25.0f;
        const float smashGain = 1.0f + params.smash * params.smash * 24.0f;
        const float smashNorm = 1.0f / std::tanh (smashGain);
        // Quand le sub monte, la couche distordue laisse un peu de place (sinon le clipper écrase le sub)
        const float subLevel = params.sub * 1.2f;
        const float distLevel = 1.0f - 0.25f * params.sub;
        const bool bassOn = bassVoice.isActive();

        for (int i = 0; i < n; ++i)
        {
            if ((i & 31) == 0)
                glideEq();
            auto a = voices[0].render (params, rng);
            const auto b = voices[1].render (params, rng);
            // Volume après distorsion : moyenne des vélocités des voix, pondérée par leur enveloppe
            float wSum = a.env + b.env, gSum = a.env * a.gain + b.env * b.gain;
            if (bassOn)
            {
                const auto c = bassVoice.render (bassParams, rng);
                a.drive += c.drive;
                a.sub += c.sub;
                wSum += c.env;
                gSum += c.env * c.gain;
                const float e = std::abs (c.sub);
                bassEnvOs = e > bassEnvOs ? e : bassEnvOs + (e - bassEnvOs) * bassEnvRelease;
            }
            else
                bassEnvOs *= 1.0f - bassEnvRelease;
            if ((i & 3) == 3 && (size_t) (i >> 2) < bassEnvBuf.size())
            {
                bassEnvBuf[(size_t) (i >> 2)] = bassEnvOs;
                kickEnvBuf[(size_t) (i >> 2)] = std::max (a.env, b.env);
            }

            if (wSum > 1.0e-4f)
                postGainTarget = gSum / wSum;
            postGain += (postGainTarget - postGain) * postGainCoef;

            float s = std::tanh ((a.drive + b.drive) * drive1);   // étage 1
            if (useFocus)
                s = focusHp2.process (focusHp1.process (s));    // FOCUS : retire le sub avant l'étage 2
            s = biteEq.process (s);                             // BITE : boost de médiums
            s = shape (s * drive2);                             // étage 2 (TUBE / HARD / FOLD / RECT)
            if (params.smash > 0.001f)
                s = std::tanh (s * smashGain) * smashNorm;      // étage 3 : SMASH
            s = toneLp.process (s);                             // TONE

            // SUB : sinus propre rajouté après la distorsion, filtré par la moitié basse
            // du filtre de séparation (même phase que la couche distordue)
            float sub = subLp1.process (a.sub + b.sub);
            if (useFocus)
                sub = subLp2.process (sub);
            x[i] = s * distLevel * postGain + sub * subLevel;
        }

        oversampler->processSamplesDown (block);

        // Couche de transitoire (au taux de l'hôte, avant le crush)
        if (params.transientLevel > 0.001f)
        {
            const juce::SpinLock::ScopedTryLockType sl (transientLock);
            if (sl.isLocked() && ! transient.empty())
            {
                const double step = transientRate / fs * std::exp2 (params.transientTuneSt / 12.0);
                const auto len = (double) transient.size();
                const float g = params.transientLevel * transientGain;
                for (int i = 0; i < numSamples && transientPos < len - 1.0; ++i)
                {
                    const auto idx = (size_t) transientPos;
                    const float frac = (float) (transientPos - (double) idx);
                    out[i] += (transient[idx] + (transient[idx + 1] - transient[idx]) * frac) * g;
                    transientPos += step;
                }
            }
        }

        // Crush, anti-DC, rumble, volume, clipper (au taux de l'hôte)
        const int holdLen = 1 + (int) std::round (params.crush * params.crush * 15.0f);
        const float levels = std::exp2 (16.0f - params.crush * 12.0f);
        const float gain = juce::Decibels::decibelsToGain (params.outputDb);
        const bool useRumble = params.rumble > 0.001f;
        const float rumbleDrive = 1.0f + params.rumbleDrive * params.rumbleDrive * 30.0f;
        const float rumbleNorm = 1.0f / std::tanh (rumbleDrive * 0.5f);

        for (int i = 0; i < numSamples; ++i)
        {
            float s = out[i];
            if (params.crush > 0.001f)
            {
                if (--holdCounter <= 0)
                {
                    heldSample = std::round (s * levels) / levels;
                    holdCounter = holdLen;
                }
                s = heldSample;
            }

            const float y = s - dcX + dcR * dcY;
            dcX = s;
            dcY = y;

            s = y;
            if (useRumble)
            {
                // le kick part dans la réverbe, la queue est saturée, filtrée, puis creusée à chaque coup
                float wet = y;
                reverb.processMono (&wet, 1);
                wet = std::tanh (wet * rumbleDrive) * rumbleNorm * 0.5f;
                wet = rumbleHp.process (rumbleLp2.process (rumbleLp1.process (wet)));
                // Creusé par l'enveloppe du kick AVANT distorsion : la saturation garde la queue
                // du kick presque à fond, le niveau de sortie creusait donc le rumble en permanence.
                const float a = (size_t) i < kickEnvBuf.size() ? kickEnvBuf[(size_t) i] : 0.0f;
                kickEnv = a > kickEnv ? a : kickEnv + (a - kickEnv) * envRelease;
                // RMB DUCK = profondeur du creusement, sous le kick comme sous la basse BASS
                float duck = 1.0f - params.rumbleDuck * juce::jmin (1.0f, kickEnv * 2.0f);
                if ((size_t) i < bassEnvBuf.size())
                    duck *= 1.0f - params.rumbleDuck * juce::jmin (1.0f, bassEnvBuf[(size_t) i] * 3.0f);
                s += wet * params.rumble * 2.0f * duck;
            }
            s *= gain;
            if (params.clip)
                s = juce::jlimit (-0.966f, 0.966f, s); // -0.3 dBFS
            out[i] = s;
        }
    }

private:
    float shape (float x) const noexcept
    {
        switch (params.type)
        {
            case DistType::tube:
            {
                const float bias = 0.35f * params.amount;
                return (std::tanh (x + bias) - std::tanh (bias)) / (1.0f + bias);
            }
            case DistType::hard:
                return juce::jlimit (-1.0f, 1.0f, x);
            case DistType::fold:
                return std::sin (x * 1.5707963f);
            case DistType::rect:
            {
                const float y = std::tanh (x);
                return y > 0.0f ? y : y * 0.25f;
            }
            case DistType::rave: // asymétrique : harmoniques paires, grain de vieille boîte à rythmes poussée
                return std::tanh (1.3f * x + 0.35f * x * std::abs (x)) * 0.9f;
            case DistType::digi: // repli sinusoïdal serré : son métallique, industriel
                return 0.65f * std::sin (x * 4.0f) + 0.35f * juce::jlimit (-1.0f, 1.0f, x);
        }
        return x;
    }

    std::array<KickVoice, 2> voices;
    KickVoice bassVoice;
    int current = 0;
    KickParams params, bassParams;
    std::vector<float> bassEnvBuf, kickEnvBuf;
    float bassEnvOs = 0.0f, bassEnvRelease = 0.001f;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    ravie::dsp::Biquad biteEq, focusHp1, focusHp2, toneLp, subLp1, subLp2;
    ravie::dsp::FastRandom rng { 0xBADA55u };
    double fs = 44100.0, osRate = 176400.0;
    float dcX = 0.0f, dcY = 0.0f, dcR = 0.999f;
    int holdCounter = 0;
    float heldSample = 0.0f;
    bool coefsValid = false;
    EqState eqNow { 0.0f, 1000.0f, 9000.0f, 160.0f };
    float eqGlide = 0.1f; // par pas de 32 échantillons suréchantillonnés

    juce::Reverb reverb;
    ravie::dsp::Biquad rumbleLp1, rumbleLp2, rumbleHp;
    float lastRumbleTone = -1.0f, kickEnv = 0.0f, envRelease = 0.001f;
    float postGain = 1.0f, postGainTarget = 1.0f, postGainCoef = 0.01f;

    mutable juce::SpinLock transientLock;
    std::vector<float> transient;
    double transientRate = 44100.0, transientPos = 1.0e12;
    float transientGain = 1.0f;
};
} // namespace hammer
