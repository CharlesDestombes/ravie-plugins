#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

/*
    Fabrique de paramètres d'ETAU et LARYNX : même affichage que les autres plugins, et ce qu'on tape
    au clavier est relu dans les bonnes unités (« 2.5 kHz », « 2500 », « 40 % »...).
*/
namespace ravie::ui::param
{
using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
using Range = juce::NormalisableRange<float>;

inline juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
inline juce::String dbText (float v) { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; }
inline juce::String msText (float v) { return juce::String (v, v < 1.0f ? 2 : (v < 10.0f ? 1 : 0)) + " ms"; }
inline juce::String hzText (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }

inline float numberIn (const juce::String& t) { return t.replaceCharacter (',', '.').retainCharacters ("-+.0123456789").getFloatValue(); }

/** Plage logarithmique : une octave prend la même place partout. */
inline Range logRange (float lo, float hi)
{
    return { lo, hi, [] (float a, float b, float t) { return a * std::pow (b / a, t); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); } };
}

inline Range skewed (float lo, float hi, float centre)
{
    Range r { lo, hi };
    r.setSkewForCentre (centre);
    return r;
}

inline void add (Layout& layout, const juce::String& id, const juce::String& name, Range r, float def,
                 std::function<juce::String (float)> text, std::function<float (const juce::String&)> parse = numberIn)
{
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, r, def,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([text] (float v, int) { return text (v); })
            .withValueFromStringFunction ([parse] (const juce::String& t) { return parse (t); })));
}

inline void addPercent (Layout& l, const juce::String& id, const juce::String& name, float def)
{
    add (l, id, name, { 0.0f, 1.0f }, def, percentText, [] (const juce::String& t) { return numberIn (t) * 0.01f; });
}

inline void addDb (Layout& l, const juce::String& id, const juce::String& name, float lo, float hi, float def) { add (l, id, name, { lo, hi }, def, dbText); }
inline void addMs (Layout& l, const juce::String& id, const juce::String& name, float lo, float hi, float centre, float def) { add (l, id, name, skewed (lo, hi, centre), def, msText); }

inline void addHz (Layout& l, const juce::String& id, const juce::String& name, float lo, float hi, float def, std::function<juce::String (float)> text = hzText)
{
    add (l, id, name, logRange (lo, hi), def, std::move (text),
         [] (const juce::String& t) { return numberIn (t) * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });
}

inline void addBool (Layout& l, const juce::String& id, const juce::String& name, bool def)
{
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
}

inline void addChoice (Layout& l, const juce::String& id, const juce::String& name, const juce::StringArray& choices, int def)
{
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, choices, def));
}
} // namespace ravie::ui::param
