#pragma once

#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Compressor.h>
#include <ravie/dsp/Svf.h>

#include "Grain.h"

#include <array>
#include <memory>
#include <vector>

namespace larynx
{
/**
    La chaîne voix : Calibrage > Clean > De-ess > Level > Dirt > Air > De-ess > Calibrage inverse.

    Chaque module est construit comme « son + (gain - 1) x zone filtrée » ou comme un fondu vers son
    traitement : à 0 %, il rend exactement ce qu'il reçoit. Seuls Clean et Dirt changent la phase.
*/
class VoiceChain
{
public:
    struct Settings
    {
        float clean = 0.4f, deess = 0.3f, level = 0.4f, dirt = 0.1f, air = 0.25f; // 0..1
        int grain = warm;
        float trimDb = 0.0f;
    };

    void prepare (double newSampleRate, int maximumBlock, const Settings& s)
    {
        sampleRate = newSampleRate;
        maxBlock = juce::jmax (16, maximumBlock);
        // FIR à phase linéaire : le son sec se recale par un simple retard, sans creux dans les aigus
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false, true);
        oversampler->initProcessing ((size_t) maxBlock);
        latency = (int) std::lround (oversampler->getLatencyInSamples());
        shaped.setSize (2, maxBlock);
        for (auto& d : cleanDelay)
            d.assign ((size_t) latency + 1, 0.0f);
        clean.reset (sampleRate, 0.03);
        cutMix.reset (sampleRate, 0.03);
        makeups.assign ((size_t) maxBlock, 1.0f);
        for (auto* v : { &deess, &essOut, &level, &dirt, &dirtOut, &air })
            v->reset (sampleRate, 0.03);
        trim.reset (sampleRate, 0.3);
        trimOut.reset (sampleRate, 0.3);
        for (auto& g : grainWeight)
            g.reset (sampleRate, 0.02);

        for (auto* e : { &essBand1, &essFull1, &essBand2, &essFull2 })
            e->prepare (sampleRate, 0.0005, 0.015);
        for (auto* c : { &mudComp, &essComp1, &essComp2, &peakComp, &smoothComp })
            c->prepare (sampleRate);
        mudComp.setTimes (15.0f, 180.0f);
        essComp1.setTimes (1.5f, 50.0f);
        essComp2.setTimes (1.5f, 50.0f);
        peakComp.setTimes (3.0f, 90.0f);
        smoothComp.setTimes (30.0f, 400.0f);
        dcCoef = ravie::dsp::smoothingCoef (1.0 / (2.0 * 3.14159265 * 8.0), sampleRate);
        gainCoef = 1.0f - ravie::dsp::smoothingCoef (0.005, sampleRate);
        levelCoef = 1.0f - ravie::dsp::smoothingCoef (1.5, sampleRate);
        gateCoef = 1.0f - ravie::dsp::smoothingCoef (0.03, sampleRate);
        setTargets (s);
        clean.setCurrentAndTargetValue (s.clean);
        cutMix.setCurrentAndTargetValue (fadeIn (s.clean));
        deess.setCurrentAndTargetValue (s.deess);
        essOut.setCurrentAndTargetValue (s.deess);
        level.setCurrentAndTargetValue (s.level);
        dirt.setCurrentAndTargetValue (s.dirt);
        dirtOut.setCurrentAndTargetValue (fadeIn (s.dirt));
        air.setCurrentAndTargetValue (s.air);
        trim.setCurrentAndTargetValue (s.trimDb);
        trimOut.setCurrentAndTargetValue (s.trimDb);
        lastTrimDb = s.trimDb;
        inGain = ravie::dsp::dbToGain (s.trimDb);
        for (int g = 0; g < numGrains; ++g)
            grainWeight[(size_t) g].setCurrentAndTargetValue (g == s.grain ? 1.0f : 0.0f);
        for (int c = 0; c < 2; ++c)
        {
            auto& f = filters[(size_t) c];
            f.mud.set (sampleRate, 300.0, 1.0);
            f.ess1.set (sampleRate, essHz, essQ);
            f.ess2.set (sampleRate, essHz, essQ);
            f.emphasis.set (sampleRate, 2500.0, 0.8);
            f.presence.set (sampleRate, 3000.0, 0.7);
            f.shelf.set (sampleRate, 10000.0);
        }
        reset();
    }

    void reset()
    {
        for (auto& f : filters)
        {
            for (auto* s : { &f.hp1, &f.hp2, &f.mud, &f.ess1, &f.ess2, &f.emphasis, &f.presence })
                s->reset();
            f.shelf.reset();
            f.dcX = f.dcY = 0.0f;
        }
        for (auto* e : { &essBand1, &essFull1, &essBand2, &essFull2 })
            e->reset();
        for (auto* c : { &mudComp, &essComp1, &essComp2, &peakComp, &smoothComp })
            c->reset();
        for (auto& d : cleanDelay)
            std::fill (d.begin(), d.end(), 0.0f);
        delayPos = 0;
        if (oversampler != nullptr)
            oversampler->reset();
        voiceEnergy = emphasisEnergy = nominalRms * nominalRms;
        heardSamples = 0.05 * sampleRate;
        gate = 0.0f;
        driveGain = ravie::dsp::dbToGain (maxDriveDb * dirt.getCurrentValue());
        control = 0;
        updateControls (clean.getCurrentValue());
        makeup = makeupTarget;
    }

    int getLatency() const noexcept { return latency; }

    void setTargets (const Settings& s) noexcept
    {
        clean.setTargetValue (s.clean);
        cutMix.setTargetValue (fadeIn (s.clean));
        deess.setTargetValue (s.deess);
        essOut.setTargetValue (s.deess);
        level.setTargetValue (s.level);
        dirt.setTargetValue (s.dirt);
        dirtOut.setTargetValue (fadeIn (s.dirt));
        air.setTargetValue (s.air);
        trim.setTargetValue (s.trimDb);
        trimOut.setTargetValue (s.trimDb);
        for (int g = 0; g < numGrains; ++g)
            grainWeight[(size_t) g].setTargetValue (g == s.grain ? 1.0f : 0.0f);
    }

    /** Traite n <= maxBlock échantillons sur place (toujours deux canaux). */
    void process (float* const* io, int n) noexcept
    {
        jassert (n <= maxBlock);
        essReduction = levelReduction = 0.0f;
        std::array<float, 2> x;
        const float w0[3] = { grainWeight[0].getCurrentValue(), grainWeight[1].getCurrentValue(), grainWeight[2].getCurrentValue() };

        for (int i = 0; i < n; ++i)
        {
            const float trimDb = trim.getNextValue();
            if (trimDb != lastTrimDb)
            {
                // Le volume moyen déjà mesuré suit le nouveau niveau d'entrée : la compensation de Dirt reste juste
                const double moved = juce::Decibels::decibelsToGain ((double) (trimDb - lastTrimDb) * 2.0, -300.0);
                voiceEnergy *= moved;
                emphasisEnergy *= moved;
                lastTrimDb = trimDb;
                inGain = ravie::dsp::dbToGain (trimDb);
            }
            const float cleanNow = clean.getNextValue(), essNow = deess.getNextValue(), levelNow = level.getNextValue(), dirtNow = dirt.getNextValue();
            const float weights[3] = { grainWeight[0].getNextValue(), grainWeight[1].getNextValue(), grainWeight[2].getNextValue() };
            driveGain += (ravie::dsp::dbToGain (maxDriveDb * dirtNow) - driveGain) * gainCoef;
            if (control == 0)
                updateControls (cleanNow);
            control = (control + 1) % controlStep;
            makeup += (makeupTarget - makeup) * gainCoef;
            makeups[(size_t) i] = makeup;
            for (int c = 0; c < 2; ++c)
                x[(size_t) c] = io[c][i] * inGain;

            // --- Clean : coupe-bas 24 dB/oct (fondu sur les premiers 2 % du bouton), puis creux dynamique autour de 300 Hz
            const float hpMix = cutMix.getNextValue();
            std::array<float, 2> zone;
            for (size_t c = 0; c < 2; ++c)
            {
                auto& f = filters[c];
                const float cut = f.hp2.process (f.hp1.process (x[c]).high).high;
                x[c] += (cut - x[c]) * hpMix;
                zone[c] = f.mud.process (x[c]).band;
            }
            const float mud = mudComp.process (ravie::dsp::Compressor::staticReduction (peakDb (zone), -28.0f, 3.0f, 6.0f * cleanNow, 6.0f));
            dip (x, zone, mud);

            // --- De-ess, premier passage
            const float ess1 = deEss (x, essBand1, essFull1, essComp1, &Filters::ess1, essNow, -10.0f);

            // --- Level : 4:1 rapide pour les pics, puis 2:1 lent pour lisser
            const float in = peakDb (x);
            const float r1 = peakComp.process (ravie::dsp::Compressor::staticReduction (in, -10.0f - 6.0f * levelNow, 4.0f, 6.0f * levelNow, 6.0f));
            const float r2 = smoothComp.process (ravie::dsp::Compressor::staticReduction (in - r1, -16.0f - 10.0f * levelNow, 2.0f, 6.0f * levelNow, 6.0f));
            const float reduction = r1 + r2;
            if (reduction > 0.0f)
            {
                const float g = ravie::dsp::dbToGain (-reduction);
                x[0] *= g;
                x[1] *= g;
            }
            levelReduction = juce::jmax (levelReduction, reduction);
            essReduction = juce::jmax (essReduction, ess1);

            // --- Dirt, avant suréchantillonnage : accentuation du haut-médium pour CRUNCH, drive
            float e = 0.0f, eShaped = 0.0f;
            for (size_t c = 0; c < 2; ++c)
            {
                const float hot = x[c] + weights[crunch] * 1.2f * filters[c].emphasis.process (x[c]).band;
                shaped.setSample ((int) c, i, hot * driveGain);
                e += x[c] * x[c];
                eShaped += hot * hot;
                io[c][i] = x[c];
            }
            trackVoiceLevel (0.5f * e, 0.5f * eShaped);
        }

        // --- Dirt, à 4x
        juce::dsp::AudioBlock<float> blk (shaped.getArrayOfWritePointers(), 2, (size_t) n);
        auto up = oversampler->processSamplesUp (blk);
        const int un = (int) up.getNumSamples();
        const float w1[3] = { grainWeight[0].getCurrentValue(), grainWeight[1].getCurrentValue(), grainWeight[2].getCurrentValue() };
        for (size_t c = 0; c < 2; ++c)
        {
            float* s = up.getChannelPointer (c);
            for (int k = 0; k < un; ++k)
            {
                const float t = (float) k / (float) un;
                float y = 0.0f;
                for (int g = 0; g < numGrains; ++g)
                    if (w0[g] > 0.0f || w1[g] > 0.0f)
                        y += (w0[g] + (w1[g] - w0[g]) * t) * saturate (g, s[k]);
                s[k] = y;
            }
        }
        oversampler->processSamplesDown (blk);

        for (int i = 0; i < n; ++i)
        {
            const float dirtMix = dirtOut.getNextValue(), airNow = air.getNextValue(), essNow = essOut.getNextValue();
            const float bell = ravie::dsp::dbToGain (4.0f * airNow) - 1.0f, shelf = ravie::dsp::dbToGain (6.0f * airNow) - 1.0f;
            const int readPos = (delayPos + 1) % (latency + 1);
            for (size_t c = 0; c < 2; ++c)
            {
                auto& f = filters[c];
                cleanDelay[c][(size_t) delayPos] = io[c][i];
                const float straight = cleanDelay[c][(size_t) readPos];
                const float sat = shaped.getSample ((int) c, i) * makeups[(size_t) i];
                f.dcY = sat - f.dcX + dcCoef * f.dcY;
                f.dcX = sat;
                float y = dirtMix > 0.0f ? straight + (f.dcY - straight) * dirtMix : straight;
                // --- Air : cloche large à 3 kHz, plateau à 10 kHz
                y += bell * f.presence.process (y).band;
                y += shelf * f.shelf.process (y);
                x[c] = y;
            }
            delayPos = readPos;
            // --- De-ess, second passage : rattrape ce que Dirt et Air ont réveillé
            const float ess2 = deEss (x, essBand2, essFull2, essComp2, &Filters::ess2, essNow, -9.0f);
            essReduction = juce::jmax (essReduction, ess2 + essComp1.currentReduction());
            const float trimNow = trimOut.getNextValue(), outGain = trimNow == 0.0f ? 1.0f : ravie::dsp::dbToGain (-trimNow);
            io[0][i] = x[0] * outGain;
            io[1][i] = x[1] * outGain;
        }
    }

    // Réductions les plus fortes du dernier bloc (dB, >= 0), pour l'affichage
    float essReduction = 0.0f, levelReduction = 0.0f;

private:
    struct Filters
    {
        ravie::dsp::Svf hp1, hp2, mud, ess1, ess2, emphasis, presence;
        ravie::dsp::OnePoleHighpass shelf;
        float dcX = 0.0f, dcY = 0.0f;
    };

    static constexpr int controlStep = 16;
    static constexpr float maxDriveDb = 30.0f;
    static constexpr double essHz = 6700.0, essQ = 1.4; // 5 à 9 kHz
    static constexpr double nominalRms = 0.1;            // -20 dB : une voix calibrée

    /** Part du traitement mélangée au son : entière dès 2 %, nulle à 0. */
    static float fadeIn (float amount) noexcept { return juce::jmin (1.0f, amount * 50.0f); }

    static float peakDb (const std::array<float, 2>& x) noexcept { return ravie::dsp::gainToDb (juce::jmax (std::abs (x[0]), std::abs (x[1]))); }

    /** Baisse une zone de fréquences de `reduction` dB en son centre. */
    static void dip (std::array<float, 2>& x, const std::array<float, 2>& zone, float reduction) noexcept
    {
        if (reduction <= 0.0f)
            return;
        const float g = ravie::dsp::dbToGain (-reduction) - 1.0f;
        x[0] += g * zone[0];
        x[1] += g * zone[1];
    }

    /**
        Un « s » se reconnaît à ce que presque tout le son est entre 5 et 9 kHz : on compare la zone au son
        entier, pas à un seuil fixe. Le réglage marche donc aussi sur une voix faible.
    */
    float deEss (std::array<float, 2>& x, ravie::dsp::EnvelopeFollower& bandEnv, ravie::dsp::EnvelopeFollower& fullEnv,
                 ravie::dsp::Compressor& comp, ravie::dsp::Svf Filters::*filter, float amount, float threshold) noexcept
    {
        const std::array<float, 2> zone { (filters[0].*filter).process (x[0]).band, (filters[1].*filter).process (x[1]).band };
        const float band = ravie::dsp::gainToDb (bandEnv.process (juce::jmax (std::abs (zone[0]), std::abs (zone[1]))));
        const float full = ravie::dsp::gainToDb (fullEnv.process (juce::jmax (std::abs (x[0]), std::abs (x[1]))));
        const float reduction = comp.process (ravie::dsp::Compressor::staticReduction (band - juce::jmax (full, -55.0f), threshold, 10.0f, 5.0f * amount));
        dip (x, zone, reduction);
        return reduction;
    }

    void updateControls (float cleanNow) noexcept
    {
        const double cut = 20.0 * std::pow (10.0, (double) cleanNow); // 20 à 200 Hz
        for (auto& f : filters)
        {
            f.hp1.set (sampleRate, cut, 0.5411961); // les deux moitiés d'un Butterworth 24 dB/oct
            f.hp2.set (sampleRate, cut, 1.3065630);
        }
        const float driven = (float) std::sqrt (emphasisEnergy) * driveGain;
        float out = 0.0f;
        for (int g = 0; g < numGrains; ++g)
            out += grainWeight[(size_t) g].getCurrentValue() * GrainLoudness::get().outputRms (g, driven);
        makeupTarget = (float) std::sqrt (voiceEnergy) / juce::jmax (1.0e-5f, out);
    }

    /** Volume moyen de la voix (silences exclus) avant saturation, pour la compensation de Dirt. */
    void trackVoiceLevel (float energy, float shapedEnergy) noexcept
    {
        gate += (energy - gate) * gateCoef;
        if (gate < 1.0e-6f) // -60 dB
            return;
        heardSamples += 1.0;
        const double k = juce::jmax ((double) levelCoef, 1.0 / heardSamples); // vite au début, puis sur ~1,5 s
        voiceEnergy += (energy - voiceEnergy) * k;
        emphasisEnergy += (shapedEnergy - emphasisEnergy) * k;
    }

    double sampleRate = 44100.0;
    int maxBlock = 512, latency = 0, delayPos = 0, control = 0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::AudioBuffer<float> shaped;
    std::array<std::vector<float>, 2> cleanDelay;
    std::vector<float> makeups;
    std::array<Filters, 2> filters;
    juce::SmoothedValue<float> clean, cutMix, deess, essOut, level, dirt, dirtOut, air, trim, trimOut;
    std::array<juce::SmoothedValue<float>, numGrains> grainWeight;
    ravie::dsp::EnvelopeFollower essBand1, essFull1, essBand2, essFull2;
    ravie::dsp::Compressor mudComp, essComp1, essComp2, peakComp, smoothComp;
    float dcCoef = 0.999f, gainCoef = 0.01f, levelCoef = 0.0001f, gateCoef = 0.001f;
    float inGain = 1.0f, lastTrimDb = 0.0f, driveGain = 1.0f, makeup = 1.0f, makeupTarget = 1.0f, gate = 0.0f;
    double voiceEnergy = 0.01, emphasisEnergy = 0.01, heardSamples = 0.0;
};
} // namespace larynx
