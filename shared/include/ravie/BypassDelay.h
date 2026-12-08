#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace ravie
{
/**
    Bypass sans décalage : quand l'hôte contourne un plug-in qui annonce de la latence,
    le son sec doit sortir avec ce même retard, sinon il arrive en avance sur les autres
    pistes (compensation de latence d'Ableton). La ligne enregistre aussi l'entrée pendant
    le traitement normal, pour que le passage en bypass ne rejoue pas un vieux morceau.
*/
class BypassDelay
{
public:
    void prepare (int numChannels, int maxDelaySamples)
    {
        size = juce::jmax (1, maxDelaySamples) + 1;
        lines.assign ((size_t) juce::jmax (1, numChannels), std::vector<float> ((size_t) size, 0.0f));
        pos = 0;
    }

    /** Traitement normal : on mémorise l'entrée sans toucher au tampon. */
    void record (const juce::AudioBuffer<float>& buffer, int numInputChannels) noexcept
    {
        run (const_cast<juce::AudioBuffer<float>&> (buffer), numInputChannels, -1);
    }

    /** Bypass : sortie = entrée retardée de delaySamples. */
    void process (juce::AudioBuffer<float>& buffer, int numInputChannels, int delaySamples) noexcept
    {
        run (buffer, numInputChannels, juce::jlimit (0, size - 1, delaySamples));
    }

private:
    void run (juce::AudioBuffer<float>& buffer, int numInputChannels, int delay) noexcept
    {
        if (lines.empty())
            return;
        const int n = buffer.getNumSamples();
        const int chans = juce::jmin (numInputChannels, buffer.getNumChannels(), (int) lines.size());
        int p = pos;
        for (int ch = 0; ch < chans; ++ch)
        {
            auto& line = lines[(size_t) ch];
            float* d = buffer.getWritePointer (ch);
            p = pos;
            for (int i = 0; i < n; ++i)
            {
                line[(size_t) p] = d[i];
                if (delay >= 0)
                {
                    int r = p - delay;
                    if (r < 0)
                        r += size;
                    d[i] = line[(size_t) r];
                }
                if (++p == size)
                    p = 0;
            }
        }
        if (chans == 0)
            p = (pos + n) % size;
        pos = p;
    }

    std::vector<std::vector<float>> lines;
    int size = 1, pos = 0;
};
} // namespace ravie
