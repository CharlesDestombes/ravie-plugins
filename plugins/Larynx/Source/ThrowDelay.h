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
    THROW : tant que le bouton est enfoncé, la voix entre dans un delay sale. Relâché, plus rien n'entre
    et les répétitions finissent seules.

    Voix > 300 Hz-4 kHz > saturation (Grain choisi, à 4x) > ligne à retard <-> filtre et Répétitions.
    La saturation est à l'entrée, pas dans la boucle : les répétitions s'éteignent toujours. Au repos, rien
    ne tourne et rien n'est ajouté au son.
*/
class ThrowDelay
{
public:
    static constexpr double beats[] = { 0.5, 1.0, 1.5 }; // 1/8, 1/4, 1/4 pointé
    static constexpr double slowestBpm = 20.0;

    struct Settings
    {
        bool held = false;
        int time = 1;
        float feedback = 0.45f, levelDb = -6.0f;
        int grain = warm;
        double bpm = 120.0;
    };

    void prepare (double newSampleRate, int maximumBlock)
    {
        sampleRate = newSampleRate;
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false, true);
        oversampler->initProcessing ((size_t) maximumBlock);
        shortcut = (int) std::lround (oversampler->getLatencyInSamples());
        send.setSize (2, maximumBlock);
        size = (int) std::ceil (beats[2] * 60.0 / slowestBpm * sampleRate) + 8;
        for (auto& l : line)
            l.assign ((size_t) size, 0.0f);
        fadeStep = (float) (1.0 / (0.03 * sampleRate));
        for (auto* v : { &gate, &feedback, &level })
            v->reset (sampleRate, 0.008);
        for (auto& f : filters)
        {
            f.inLow.set (sampleRate, 300.0, 0.7071);
            f.inHigh.set (sampleRate, 4000.0, 0.7071);
            f.loopLow.set (sampleRate, 300.0, 0.7071);
            f.loopHigh.set (sampleRate, 4000.0, 0.7071);
        }
        reset();
    }

    void reset() noexcept
    {
        gate.setCurrentAndTargetValue (0.0f);
        active = false;
    }

    /** Ajoute les répétitions à io (deux canaux, n <= taille maximale). */
    void process (float* const* io, int n, const Settings& s) noexcept
    {
        const int wanted = juce::jlimit (shortcut + 1, size - 2, (int) std::lround (beats[juce::jlimit (0, 2, s.time)] * 60.0 / s.bpm * sampleRate)) - shortcut;
        if (! active)
        {
            if (! s.held)
                return;
            begin (wanted, s);
        }
        gate.setTargetValue (s.held ? 1.0f : 0.0f);
        feedback.setTargetValue (s.feedback);
        level.setTargetValue (ravie::dsp::dbToGain (s.levelDb));
        if (s.grain != nextGrain && grainFade >= 1.0f)
        {
            grain = nextGrain;
            nextGrain = s.grain;
            grainFade = 0.0f;
        }

        for (int i = 0; i < n; ++i)
        {
            const float g = gate.getNextValue();
            for (size_t c = 0; c < 2; ++c)
            {
                auto& f = filters[c];
                send.setSample ((int) c, i, drive * f.inHigh.process (f.inLow.process (io[c][i] * g).high).low);
            }
        }
        juce::dsp::AudioBlock<float> blk (send.getArrayOfWritePointers(), 2, (size_t) n);
        auto up = oversampler->processSamplesUp (blk);
        const int un = (int) up.getNumSamples();
        const float step = (float) (1.0 / (0.02 * 4.0 * sampleRate)), from = grainFade;
        for (size_t c = 0; c < 2; ++c)
        {
            float* x = up.getChannelPointer (c);
            for (int k = 0; k < un; ++k)
            {
                const float w = juce::jmin (1.0f, from + step * (float) k);
                float y = compensation (nextGrain) * saturate (nextGrain, x[k]);
                if (w < 1.0f)
                    y = compensation (grain) * saturate (grain, x[k]) * (1.0f - w) + y * w;
                x[k] = y;
            }
        }
        grainFade = juce::jmin (1.0f, from + step * (float) un);
        oversampler->processSamplesDown (blk);

        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if (wanted != delay && fade >= 1.0f) // nouveau temps ou nouveau tempo : fondu entre deux lectures, sans effet de bande
            {
                oldDelay = delay;
                delay = wanted;
                fade = 0.0f;
            }
            const float fb = feedback.getNextValue(), out = level.getNextValue();
            for (size_t c = 0; c < 2; ++c)
            {
                auto& f = filters[c];
                float echo = read (c, delay);
                if (fade < 1.0f)
                    echo = read (c, oldDelay) * (1.0f - fade) + echo * fade;
                const float again = f.loopHigh.process (f.loopLow.process (echo).high).low;
                line[c][(size_t) writePos] = send.getSample ((int) c, i) + fb * again;
                peak = juce::jmax (peak, std::abs (line[c][(size_t) writePos]));
                io[c][i] += out * echo;
            }
            fade = juce::jmin (1.0f, fade + fadeStep);
            writePos = writePos + 1 < size ? writePos + 1 : 0;
            written = juce::jmin (written + 1, size);
        }
        // Tout ce qui reste dans la ligne est inaudible : retour au repos
        quiet = s.held || peak > 1.0e-5f ? 0 : quiet + n;
        if (quiet > juce::jmax (delay, oldDelay) + 4800)
            active = false;
    }

    bool isActive() const noexcept { return active; }

private:
    struct Filters
    {
        ravie::dsp::Svf inLow, inHigh, loopLow, loopHigh;
    };
    static constexpr float drive = 6.0f; // +15 dB : nettement sale sur une voix calibrée

    static float compensation (int g) noexcept
    {
        static const std::array<float, numGrains> table = []
        {
            std::array<float, numGrains> t {};
            for (int k = 0; k < numGrains; ++k)
                t[(size_t) k] = 0.1f / GrainLoudness::get().outputRms (k, 0.1f * drive);
            return t;
        }();
        return table[(size_t) g];
    }

    void begin (int wanted, const Settings& s) noexcept
    {
        active = true;
        written = quiet = 0; // l'ancien contenu de la ligne est ignoré, pas besoin de l'effacer sur le fil audio
        delay = oldDelay = wanted;
        fade = grainFade = 1.0f;
        grain = nextGrain = s.grain;
        feedback.setCurrentAndTargetValue (s.feedback);
        level.setCurrentAndTargetValue (ravie::dsp::dbToGain (s.levelDb));
        for (auto& f : filters)
            for (auto* x : { &f.inLow, &f.inHigh, &f.loopLow, &f.loopHigh })
                x->reset();
        oversampler->reset();
    }

    float read (size_t c, int d) const noexcept
    {
        if (d > written)
            return 0.0f;
        const int p = writePos - d;
        return line[c][(size_t) (p < 0 ? p + size : p)];
    }

    double sampleRate = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::AudioBuffer<float> send;
    std::array<std::vector<float>, 2> line;
    std::array<Filters, 2> filters;
    juce::SmoothedValue<float> gate, feedback, level;
    int size = 8, writePos = 0, written = 0, delay = 1, oldDelay = 1, shortcut = 0, quiet = 0;
    int grain = warm, nextGrain = warm;
    float fade = 1.0f, fadeStep = 0.001f, grainFade = 1.0f;
    bool active = false;
};
} // namespace larynx
