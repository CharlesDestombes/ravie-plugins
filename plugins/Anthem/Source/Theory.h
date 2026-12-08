#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace anthem
{
enum Scale { scaleMinor = 0, scaleMajor = 1, scaleHarmonic = 2 };
enum ChordType { chordTriad = 0, chordSeventh, chordAdd9, chordSus2, chordSus4, chordPower, chordNinth, chordSixth };

inline const juce::StringArray& keyNames()
{
    static const juce::StringArray names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names;
}

inline const int* scaleSteps (int scale)
{
    static const int minor[7] = { 0, 2, 3, 5, 7, 8, 10 };
    static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int harmonic[7] = { 0, 2, 3, 5, 7, 8, 11 }; // mineur harmonique : V majeur
    return scale == scaleMajor ? major : (scale == scaleHarmonic ? harmonic : minor);
}

/** Intervalle (depuis la tonique) de la k-ième note de la gamme à partir du degré (1..7). */
inline int scaleNote (int scale, int degree, int k)
{
    const int idx = degree - 1 + k;
    return scaleSteps (scale)[((idx % 7) + 7) % 7] + 12 * (int) std::floor (idx / 7.0);
}

//==============================================================================
struct Progression
{
    const char* name;
    int count;
    int degrees[8];
};

/** Grilles typiques (degrés de la gamme). Les noms sont ceux de la gamme mineure. */
inline const std::vector<Progression>& progressions()
{
    static const std::vector<Progression> list {
        { "i - VI - III - VII", 4, { 1, 6, 3, 7 } },          // LA grille eurodance (Am F C G)
        { "i - VII - VI - VII", 4, { 1, 7, 6, 7 } },
        { "i - VI - VII - i", 4, { 1, 6, 7, 1 } },
        { "i - iv - VII - III", 4, { 1, 4, 7, 3 } },
        { "VI - VII - i - i", 4, { 6, 7, 1, 1 } },
        { "i - v - VI - iv", 4, { 1, 5, 6, 4 } },
        { "i - III - VII - VI", 4, { 1, 3, 7, 6 } },
        { "i-VI-III-VII / i-VI-VII-VII", 8, { 1, 6, 3, 7, 1, 6, 7, 7 } },
        { "i - iv - i - V (harm.)", 4, { 1, 4, 1, 5 } },
        { "CUSTOM", 8, { 1, 6, 3, 7, 1, 6, 7, 7 } },
        // Ajoutées après CUSTOM : les projets existants gardent leur grille (le menu est enregistré par position)
        { "i - VII - VI - v", 4, { 1, 7, 6, 5 } },             // descente « andalouse » (version mineure naturelle)
        { "iv - VI - VII - i", 4, { 4, 6, 7, 1 } },
        { "VI - iv - i - v", 4, { 6, 4, 1, 5 } },
        { "i - VI - iv - VII", 4, { 1, 6, 4, 7 } },
        { "i-VII-VI-VII / i-VII-VI-v", 8, { 1, 7, 6, 7, 1, 7, 6, 5 } },
    };
    return list;
}

inline int customProgressionIndex() { return 9; }
inline int lastProgressionIndex() { return (int) progressions().size() - 1; }

/** Intervalles (depuis la tonique de la gamme) d'un accord construit sur un degré. */
inline std::vector<int> chordIntervals (int scale, int degree, int type)
{
    auto n = [&] (int k) { return scaleNote (scale, degree, k); };
    switch (type)
    {
        case chordSeventh: return { n (0), n (2), n (4), n (6) };
        case chordAdd9:    return { n (0), n (2), n (4), n (8) };
        case chordSus2:    return { n (0), n (1), n (4) };
        case chordSus4:    return { n (0), n (3), n (4) };
        case chordPower:   return { n (0), n (4), n (7) };
        case chordNinth:   return { n (0), n (2), n (4), n (6), n (8) };
        case chordSixth:   return { n (0), n (2), n (4), n (5) };
        default:           return { n (0), n (2), n (4) };
    }
}

/** Nom de l'accord, ex. "Am", "F", "Bdim", "Cmaj7", "Gsus4". */
inline juce::String chordName (int key, int scale, int degree, int type)
{
    const int root = (key + scaleNote (scale, degree, 0)) % 12;
    const int third = scaleNote (scale, degree, 2) - scaleNote (scale, degree, 0);
    const int fifth = scaleNote (scale, degree, 4) - scaleNote (scale, degree, 0);
    const int seventh = scaleNote (scale, degree, 6) - scaleNote (scale, degree, 0);
    juce::String q;
    const bool minor = third == 3, dim = minor && fifth == 6;

    switch (type)
    {
        case chordSus2: q = "sus2"; break;
        case chordSus4: q = "sus4"; break;
        case chordPower: q = "5"; break;
        case chordSeventh:
            q = dim ? "m7b5" : (minor ? (seventh == 11 ? "mMaj7" : "m7") : (seventh == 11 ? "maj7" : "7"));
            break;
        case chordAdd9: q = dim ? "dim(add9)" : (minor ? "m(add9)" : "add9"); break;
        case chordNinth:
            q = dim ? "m9b5" : (minor ? (seventh == 11 ? "mMaj9" : "m9") : (seventh == 11 ? "maj9" : "9"));
            break;
        case chordSixth: q = dim ? "dim6" : (minor ? "m6" : "6"); break;
        default: q = dim ? "dim" : (minor ? "m" : ""); break;
    }
    return keyNames()[root] + q;
}

/** Chiffrage romain du degré selon la qualité réelle de l'accord (minuscule = mineur, ° = diminué). */
inline juce::String romanNumeral (int scale, int degree)
{
    static const char* numerals[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    const int third = scaleNote (scale, degree, 2) - scaleNote (scale, degree, 0);
    const int fifth = scaleNote (scale, degree, 4) - scaleNote (scale, degree, 0);
    juce::String r (numerals[juce::jlimit (1, 7, degree) - 1]);
    if (third == 3)
        r = r.toLowerCase();
    if (third == 3 && fifth == 6)
        r << juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));
    return r;
}

//==============================================================================
/**
    Place l'accord sur le clavier.
    - voiceLead : choisit le renversement le plus proche de l'accord précédent (mouvement minimal) ;
    - spread : voicing ouvert (la 2e note monte d'une octave) ;
    Renvoie les notes MIDI triées.
*/
inline std::vector<int> voiceChord (int key, const std::vector<int>& intervals, int centreNote, bool voiceLead, bool spread,
                                    const std::vector<int>& previous)
{
    std::vector<int> base;
    for (int iv : intervals)
        base.push_back (key + iv);

    // Position fondamentale centrée autour de centreNote
    auto centred = [&] (std::vector<int> v)
    {
        std::sort (v.begin(), v.end());
        const double mean = (double) (v.front() + v.back()) / 2.0;
        const int shift = (int) std::round ((centreNote - mean) / 12.0) * 12;
        for (auto& n : v)
            n += shift;
        return v;
    };

    std::vector<int> best = centred (base);
    if (voiceLead && ! previous.empty())
    {
        // Essaie tous les renversements, à plusieurs octaves, et garde le plus proche du précédent
        double bestCost = 1e9;
        for (size_t inv = 0; inv < base.size(); ++inv)
        {
            std::vector<int> v = base;
            for (size_t k = 0; k < inv; ++k)
                v[k] += 12;
            v = centred (v);
            for (int oct = -1; oct <= 1; ++oct)
            {
                std::vector<int> w = v;
                for (auto& n : w)
                    n += oct * 12;
                std::sort (w.begin(), w.end());
                double cost = 0.0;
                for (size_t i = 0; i < w.size(); ++i)
                    cost += std::abs (w[i] - previous[std::min (i, previous.size() - 1)]);
                cost += std::abs ((w.front() + w.back()) / 2.0 - centreNote) * 0.25; // reste près du centre
                if (cost < bestCost)
                {
                    bestCost = cost;
                    best = w;
                }
            }
        }
    }

    if (spread && best.size() >= 3)
    {
        best[1] += 12;
        std::sort (best.begin(), best.end());
    }
    return best;
}

//==============================================================================
/** Rythmes d'accords sur 16 doubles-croches : début et durée (en doubles-croches). */
struct Hit
{
    int step, length;
};

inline const juce::StringArray& rhythmNames()
{
    static const juce::StringArray n { "SUSTAIN", "OFFBEAT", "8THS", "PUMP", "TRANCE 3-3-2", "STABS", "GALLOP", "SYNCOPE", "HALF" };
    return n;
}

/** Rythme n° rhythm (tables construites une fois : aucune allocation sur le fil audio). */
inline const std::vector<Hit>& rhythmHits (int rhythm)
{
    static const std::vector<Hit> table[] = {
        { { 0, 0 } },                                                                               // 0 = tenu tout l'accord
        { { 2, 2 }, { 6, 2 }, { 10, 2 }, { 14, 2 } },                                              // stabs sur les contretemps
        { { 0, 1 }, { 2, 1 }, { 4, 1 }, { 6, 1 }, { 8, 1 }, { 10, 1 }, { 12, 1 }, { 14, 1 } },
        { { 0, 3 }, { 4, 3 }, { 8, 3 }, { 12, 3 } },
        { { 0, 2 }, { 3, 2 }, { 6, 2 }, { 8, 2 }, { 11, 2 }, { 14, 2 } },                          // 3-3-2 trance
        { { 0, 1 }, { 3, 1 }, { 6, 1 }, { 10, 1 }, { 12, 1 } },
        { { 0, 1 }, { 2, 1 }, { 3, 1 }, { 4, 1 }, { 6, 1 }, { 7, 1 },                              // galop : croche + 2 doubles
          { 8, 1 }, { 10, 1 }, { 11, 1 }, { 12, 1 }, { 14, 1 }, { 15, 1 } },
        { { 0, 2 }, { 3, 1 }, { 6, 2 }, { 9, 1 }, { 11, 2 }, { 14, 1 } },                          // syncopé
        { { 0, 7 }, { 8, 7 } },                                                                    // blanches
    };
    return table[rhythm >= 1 && rhythm <= 8 ? rhythm : 0];
}
} // namespace anthem
