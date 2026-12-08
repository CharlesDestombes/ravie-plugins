#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

namespace ravie
{
/**
    Lecture des paramètres sans allocation dans processBlock.

    apvts.getRawParameterValue ("id") fabrique une juce::String à chaque appel (allocation
    mémoire sur le fil audio). Ce cache retient le pointeur obtenu pour chaque littéral
    (clé = adresse du texte, toujours la même pour un même littéral) : seule la toute
    première lecture d'un identifiant cherche dans l'arbre.

    À n'utiliser que depuis UN fil (le fil audio).
*/
class ParamCache
{
public:
    explicit ParamCache (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

    std::atomic<float>* raw (const char* id) noexcept
    {
        for (int i = 0; i < count; ++i)
            if (keys[(size_t) i] == id)
                return values[(size_t) i];
        auto* v = apvts.getRawParameterValue (id);
        jassert (v != nullptr);
        if (count < (int) keys.size())
        {
            keys[(size_t) count] = id;
            values[(size_t) count] = v;
            ++count;
        }
        return v;
    }

    float operator() (const char* id) noexcept { return raw (id)->load (std::memory_order_relaxed); }

private:
    juce::AudioProcessorValueTreeState& apvts;
    std::array<const char*, 96> keys {};
    std::array<std::atomic<float>*, 96> values {};
    int count = 0;
};
} // namespace ravie
