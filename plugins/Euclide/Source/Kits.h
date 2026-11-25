#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/Random.h>

#include "DrumKit.h"

#include <array>
#include <vector>

/*
    Rythmes euclidiens : répartir HITS coups le plus régulièrement possible sur STEPS pas.
    3 sur 8 = le tresillo (x..x..x.), 5 sur 8 = le cinquillo, 4 sur 16 = le 4x4...
    ROT décale le motif, ACC accentue une partie des coups (eux-mêmes répartis de façon euclidienne).
*/
namespace euclide
{
constexpr int numTracks = 8;
constexpr int maxSteps = 32;

/** Pas i (0..steps-1) joué ? */
inline bool euclidHit (int steps, int hits, int rotation, int i) noexcept
{
    if (steps <= 0)
        return false;
    hits = juce::jlimit (0, steps, hits);
    if (hits == 0)
        return false;
    const int j = (((i - rotation) % steps) + steps) % steps;
    return (j * hits) % steps < hits;
}

/** Numéro du coup (0..hits-1) au pas i, ou -1 si le pas est vide. */
inline int hitIndex (int steps, int hits, int rotation, int i) noexcept
{
    if (! euclidHit (steps, hits, rotation, i))
        return -1;
    int count = 0;
    const int j = (((i - rotation) % steps) + steps) % steps;
    for (int k = 0; k < j; ++k)
        count += euclidHit (steps, hits, 0, k) ? 1 : 0;
    return count;
}

/** Le pas i est-il accentué (ACC coups accentués répartis parmi les HITS) ? */
inline bool isAccent (int steps, int hits, int rotation, int accents, int i) noexcept
{
    const int h = hitIndex (steps, hits, rotation, i);
    return h >= 0 && accents > 0 && euclidHit (juce::jmin (hits, steps), accents, 0, h);
}

inline const juce::StringArray& rateNames()
{
    static const juce::StringArray names { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" };
    return names;
}
inline double stepsPerQuarter (int rateIndex) noexcept
{
    static constexpr double spq[] = { 1.0, 2.0, 4.0, 8.0, 3.0, 6.0 };
    return spq[juce::jlimit (0, 5, rateIndex)];
}

inline juce::String trackParam (int track, const char* name) { return "t" + juce::String (track + 1) + "_" + name; }

/** Note MIDI par défaut de chaque son (General MIDI, compatible Drum Rack). */
inline int defaultNote (int sound) noexcept
{
    static constexpr int notes[numSounds] = { 36, 36, 35, 38, 39, 42, 46, 51, 37, 45, 60, 67, 70, 49, 56, 76, 82 };
    return notes[juce::jlimit (0, numSounds - 1, sound)];
}

struct TrackDef
{
    int sound = 0, steps = 16, hits = 4, rot = 0, acc = 0, rate = 2;
    float chance = 1.0f, tune = 0.0f, decay = 1.0f, drive = 0.0f, levelDb = -8.0f, pan = 0.0f;
    int note = -1; // -1 = note par défaut du son
    bool on = true;
};

inline TrackDef T (int sound, int steps, int hits, int rot, int acc = 0, int rate = 2, float chance = 1.0f, float tune = 0.0f,
                   float decay = 1.0f, float drive = 0.0f, float levelDb = -8.0f, float pan = 0.0f, int note = -1)
{
    return { sound, steps, hits, rot, acc, rate, chance, tune, decay, drive, levelDb, pan, note, true };
}

enum Style
{
    anyStyle = -1,
    hardcore = 0,
    gabber,
    tekno,
    numStyles
};

inline const juce::StringArray& styleNames()
{
    static const juce::StringArray names { "HARDCORE", "GABBER", "TEKNO" };
    return names;
}

struct Kit
{
    const char* name;
    int style;
    std::array<TrackDef, numTracks> tracks;
};

// rate : 0 1/4, 1 1/8, 2 1/16, 3 1/32, 4 1/8T, 5 1/16T
inline const std::vector<Kit>& kits()
{
    static const std::vector<Kit> list {
        { "GABBER 4X4", gabber,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, 0, 1.2f, 0, -4),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 1.0f, 0, -14, -0.2f),
            T (clap, 16, 2, 4, 0, 2, 1.0f, 0, 1.0f, 0.2f, -9),
            T (closedHat, 16, 16, 0, 4, 2, 0.9f, 0, 1.0f, 0, -17, 0.25f),
            T (snare, 32, 3, 13, 0, 2, 1.0f, 2, 0.8f, 0.3f, -11, 0.1f),
            T (metal, 16, 3, 3, 1, 2, 1.0f, -3, 0.8f, 0.3f, -17, -0.35f),
            T (zap, 32, 1, 30, 0, 2, 1.0f, 0, 1.0f, 0, -15, 0.3f),
            T (noiseHit, 32, 1, 0, 0, 1, 1.0f, 0, 2.0f, 0, -16) } },
        { "ROTTERDAM", gabber,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, -1, 1.4f, 0, -4),
            T (clap, 16, 2, 4, 0, 2, 1.0f, 0, 1.1f, 0.4f, -9),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 0.8f, 0.3f, -14, 0.2f),
            T (ride, 16, 8, 1, 2, 2, 1.0f, 0, 0.7f, 0, -19, -0.3f),
            T (rim, 16, 3, 5, 0, 2, 1.0f, 0, 1.0f, 0.3f, -14, 0.4f),
            T (tom, 16, 5, 2, 0, 2, 0.5f, -4, 1.0f, 0.2f, -12, -0.3f),
            T (snare, 16, 1, 15, 0, 2, 0.5f, 0, 1.0f, 0.4f, -11),
            T (noiseHit, 32, 1, 0, 0, 1, 1.0f, 0, 2.0f, 0, -16) } },
        { "TERROR", gabber,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, 2, 0.8f, 0.2f, -4),
            T (gabberKick, 16, 7, 1, 0, 2, 0.45f, 2, 0.5f, 0.2f, -8, 0.0f, 35),
            T (snare, 16, 2, 4, 0, 2, 1.0f, 1, 0.8f, 0.6f, -10),
            T (closedHat, 32, 32, 0, 8, 3, 0.7f, 0, 0.8f, 0.5f, -19, 0.3f),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 0.7f, 0.3f, -15, -0.3f),
            T (metal, 16, 5, 1, 2, 2, 1.0f, 0, 0.6f, 0.6f, -17, 0.35f),
            T (zap, 16, 2, 7, 0, 2, 1.0f, 3, 0.8f, 0, -14, -0.4f),
            T (noiseHit, 16, 1, 0, 0, 0, 1.0f, 0, 2.5f, 0.3f, -16) } },
        { "FRENCHCORE", gabber,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, 0, 1.3f, 0, -4),
            T (clap, 16, 2, 4, 0, 2, 1.0f, 0, 1.0f, 0.2f, -9),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 1.0f, 0, -14, 0.2f),
            T (closedHat, 16, 16, 0, 4, 2, 0.8f, 0, 1.0f, 0, -18, -0.25f),
            T (snare, 32, 5, 27, 0, 3, 0.35f, 2, 0.6f, 0.3f, -12),
            T (ride, 16, 4, 2, 0, 2, 1.0f, 0, 0.8f, 0, -20, 0.35f),
            T (metal, 32, 3, 5, 0, 2, 1.0f, -5, 0.9f, 0.3f, -18, -0.35f),
            T (noiseHit, 32, 1, 0, 0, 1, 1.0f, 0, 2.0f, 0, -16) } },
        { "INDUSTRIAL", gabber,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, -2, 1.1f, 0.5f, -4),
            T (metal, 16, 5, 0, 2, 2, 1.0f, -7, 0.8f, 0.5f, -15, 0.3f),
            T (noiseHit, 16, 3, 2, 0, 2, 1.0f, 0, 0.3f, 0.5f, -15, -0.3f),
            T (rim, 16, 7, 3, 0, 2, 0.9f, -3, 1.0f, 0.7f, -16, 0.4f),
            T (clap, 16, 2, 4, 0, 2, 1.0f, -2, 1.0f, 0.6f, -10),
            T (closedHat, 16, 16, 0, 4, 2, 1.0f, 0, 0.7f, 0.6f, -19, -0.4f),
            T (zap, 16, 1, 14, 0, 2, 1.0f, -5, 1.4f, 0.3f, -15),
            T (snare, 32, 3, 21, 0, 2, 1.0f, -3, 0.8f, 0.5f, -12) } },
        { "HARDCORE 93", hardcore,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, -3, 1.0f, 0, -5),
            T (snare, 16, 2, 4, 0, 2, 1.0f, 0, 1.0f, 0.2f, -9),
            T (clap, 16, 2, 4, 0, 2, 1.0f, 0, 1.0f, 0, -12),
            T (closedHat, 16, 8, 1, 0, 2, 1.0f, 0, 1.0f, 0, -15, 0.2f),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 1.0f, 0, -14, -0.2f),
            T (ride, 16, 16, 0, 4, 2, 1.0f, 0, 0.8f, 0, -21, 0.3f),
            T (tom, 16, 3, 2, 0, 2, 0.6f, 3, 1.0f, 0, -12, -0.3f),
            T (rim, 16, 5, 0, 0, 2, 0.8f, 0, 1.0f, 0, -15, 0.4f) } },
        { "HAPPY HARDCORE", hardcore,
          { T (gabberKick, 16, 4, 0, 0, 2, 1.0f, 0, 0.9f, 0, -5),
            T (clap, 16, 2, 4, 0, 2, 1.0f, 2, 1.0f, 0, -9),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 1.0f, 0, -14, 0.2f),
            T (closedHat, 16, 16, 0, 4, 2, 0.85f, 0, 0.9f, 0, -18, -0.2f),
            T (snare, 32, 3, 29, 0, 2, 1.0f, 3, 0.8f, 0, -11),
            T (ride, 16, 4, 2, 0, 2, 1.0f, 0, 0.8f, 0, -21, 0.35f),
            T (shaker, 16, 16, 0, 4, 2, 0.6f, 0, 1.0f, 0, -21, -0.35f),
            T (zap, 32, 1, 30, 0, 2, 1.0f, 5, 1.0f, 0, -15) } },
        { "FREETEKNO", tekno,
          { T (teknoKick, 16, 4, 0, 0, 2, 1.0f, 0, 1.0f, 0.2f, -4),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 1.0f, 0, -13, 0.2f),
            T (closedHat, 16, 12, 0, 3, 2, 1.0f, 0, 1.0f, 0, -17, -0.2f),
            T (clap, 16, 2, 4, 0, 2, 1.0f, 0, 1.0f, 0.2f, -10),
            T (metal, 16, 5, 1, 0, 2, 1.0f, -5, 0.8f, 0.2f, -17, 0.35f),
            T (blip, 13, 5, 0, 0, 2, 1.0f, 0, 1.0f, 0, -17, -0.35f),
            T (cowbell, 16, 3, 2, 0, 2, 1.0f, -2, 1.0f, 0, -17, 0.4f),
            T (shaker, 16, 16, 0, 4, 2, 0.7f, 0, 1.0f, 0, -20, -0.4f) } },
        { "HARDTEK", tekno,
          { T (teknoKick, 16, 4, 0, 0, 2, 1.0f, 1, 1.1f, 0.3f, -4),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 1.0f, 0, -13, -0.2f),
            T (ride, 16, 8, 1, 0, 2, 1.0f, 0, 0.6f, 0, -19, 0.3f),
            T (snare, 16, 2, 4, 0, 2, 1.0f, 0, 1.0f, 0.3f, -10),
            T (percFm, 12, 5, 0, 2, 2, 1.0f, 0, 1.0f, 0, -14, 0.35f),
            T (metal, 16, 3, 6, 0, 2, 1.0f, -3, 0.7f, 0.3f, -17, -0.35f),
            T (zap, 32, 2, 14, 0, 2, 1.0f, 0, 1.0f, 0, -15),
            T (closedHat, 16, 11, 1, 3, 2, 1.0f, 0, 0.8f, 0, -19, 0.2f) } },
        { "TRIBE", tekno,
          { T (deepKick, 16, 4, 0, 0, 2, 1.0f, 0, 0.9f, 0.2f, -4),
            T (tom, 16, 5, 0, 2, 2, 1.0f, -3, 1.0f, 0, -11, -0.3f),
            T (tom, 16, 3, 2, 0, 2, 1.0f, 5, 0.8f, 0, -12, 0.3f, 47),
            T (percFm, 16, 7, 1, 3, 2, 1.0f, 0, 1.0f, 0, -15, 0.4f),
            T (rim, 16, 9, 0, 0, 2, 0.8f, 0, 1.0f, 0, -17, -0.4f),
            T (shaker, 16, 16, 0, 4, 2, 1.0f, 0, 1.0f, 0, -19, 0.2f),
            T (openHat, 16, 4, 2, 0, 2, 1.0f, 0, 0.8f, 0, -15, -0.2f),
            T (cowbell, 12, 5, 0, 0, 2, 1.0f, -5, 0.9f, 0, -18) } },
        { "POLYRHYTHM LAB", anyStyle,
          { T (deepKick, 16, 4, 0, 0, 2, 1.0f, 0, 0.9f, 0, -5),
            T (percFm, 8, 3, 0, 0, 2, 1.0f, 0, 1.0f, 0, -13, -0.3f),
            T (tom, 12, 5, 1, 0, 2, 1.0f, 2, 1.0f, 0, -12, 0.3f),
            T (rim, 7, 3, 0, 0, 2, 1.0f, 0, 1.0f, 0, -15, -0.4f),
            T (cowbell, 9, 4, 0, 0, 2, 1.0f, 0, 1.0f, 0, -17, 0.4f),
            T (blip, 13, 5, 0, 0, 2, 1.0f, 7, 1.0f, 0, -17),
            T (shaker, 16, 11, 0, 3, 2, 1.0f, 0, 1.0f, 0, -19, 0.2f),
            T (ride, 10, 3, 0, 0, 2, 1.0f, 0, 0.8f, 0, -20, -0.2f) } },
    };
    return list;
}

inline void setParam (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

inline void applyTrack (juce::AudioProcessorValueTreeState& apvts, int t, const TrackDef& d)
{
    setParam (apvts, trackParam (t, "on"), d.on ? 1.0f : 0.0f);
    setParam (apvts, trackParam (t, "sound"), (float) d.sound);
    setParam (apvts, trackParam (t, "steps"), (float) d.steps);
    setParam (apvts, trackParam (t, "hits"), (float) d.hits);
    setParam (apvts, trackParam (t, "rot"), (float) d.rot);
    setParam (apvts, trackParam (t, "acc"), (float) d.acc);
    setParam (apvts, trackParam (t, "rate"), (float) d.rate);
    setParam (apvts, trackParam (t, "chance"), d.chance);
    setParam (apvts, trackParam (t, "tune"), d.tune);
    setParam (apvts, trackParam (t, "decay"), d.decay);
    setParam (apvts, trackParam (t, "drive"), d.drive);
    setParam (apvts, trackParam (t, "level"), d.levelDb);
    setParam (apvts, trackParam (t, "pan"), d.pan);
    setParam (apvts, trackParam (t, "note"), (float) (d.note >= 0 ? d.note : defaultNote (d.sound)));
}

inline void applyKit (juce::AudioProcessorValueTreeState& apvts, int index)
{
    const auto& list = kits();
    if (index < 0 || index >= (int) list.size())
        return;
    for (int t = 0; t < numTracks; ++t)
        applyTrack (apvts, t, list[(size_t) index].tracks[(size_t) t]);
}

/**
    DICE : part d'un kit du style au hasard, garde le kick et le contretemps (pistes 1-2) et
    retire les autres : nouveaux sons de la palette du style, nouveaux nombres de coups,
    rotations, accents, hauteurs. Le groove reste dans le style, les détails changent à chaque fois.
*/
inline juce::String randomizeStyle (juce::AudioProcessorValueTreeState& apvts, int style, ravie::dsp::FastRandom& rng)
{
    const auto& list = kits();
    std::vector<int> candidates;
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].style == style)
            candidates.push_back (i);
    if (candidates.empty())
        return {};
    const int base = candidates[(size_t) (rng.nextInt() % candidates.size())];
    auto tracks = list[(size_t) base].tracks;

    static const std::vector<int> palettes[numStyles] = {
        { snare, clap, closedHat, openHat, ride, tom, rim, shaker, zap },              // hardcore
        { snare, clap, closedHat, openHat, metal, zap, noiseHit, rim, tom },          // gabber
        { closedHat, openHat, ride, metal, blip, percFm, cowbell, shaker, tom, zap }, // tekno
    };
    const auto& palette = palettes[juce::jlimit (0, numStyles - 1, style)];
    static constexpr int stepChoices[] = { 16, 16, 16, 32, 12, 8 };

    for (int t = 2; t < numTracks; ++t)
    {
        auto& d = tracks[(size_t) t];
        if (rng.chance (0.5f))
        {
            d.sound = palette[(size_t) (rng.nextInt() % palette.size())];
            d.note = -1;
        }
        if (rng.chance (0.35f))
            d.steps = stepChoices[rng.nextInt() % 6];
        const int maxHits = juce::jmax (1, (int) (d.steps * (d.sound == closedHat || d.sound == shaker ? 1.0f : 0.6f)));
        d.hits = 1 + (int) (rng.nextInt() % (uint32_t) maxHits);
        d.rot = (int) (rng.nextInt() % (uint32_t) d.steps);
        d.acc = rng.chance (0.4f) ? 1 + (int) (rng.nextInt() % (uint32_t) juce::jmax (1, d.hits / 2)) : 0;
        d.chance = rng.chance (0.3f) ? 0.5f + rng.next01() * 0.4f : 1.0f;
        d.tune = (float) ((int) (rng.nextInt() % 11) - 5);
        d.decay = 0.6f + rng.next01() * 0.8f;
        if (style == gabber)
            d.drive = juce::jmax (d.drive, rng.next01() * 0.6f);
    }
    for (int t = 0; t < numTracks; ++t)
        applyTrack (apvts, t, tracks[(size_t) t]);
    return juce::String ("DICE ") + styleNames()[style] + " (" + list[(size_t) base].name + ")";
}
} // namespace euclide
