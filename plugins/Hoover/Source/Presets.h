#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/Random.h>

#include <utility>
#include <vector>

/*
    Sons d'usine de HOOVER, rangés par style. Valeurs en unités réelles (demi-tons, ms, Hz, 0..1,
    index pour les menus). Les paramètres absents reprennent leur valeur par défaut.

    Index des menus :
      mode   0 POLY, 1 MONO, 2 LEGATO          suboct 0 = -1 oct, 1 = -2 oct
      ratio  0 0.5, 1 1, 2 1.5, 3 2, 4 3, 5 4, 6 5, 7 7
      lfowave 0 SINE, 1 TRI, 2 SAW DN, 3 SQUARE, 4 S&H
      lforate 0 FREE, 1 1/1, 2 1/2, 3 1/4, 4 1/8, 5 1/16, 6 1/4T, 7 1/8T, 8 1/16T
      ftype  0 LP24, 1 LP12, 2 BP, 3 HP, 4 NOTCH, 5 BP24
      dtype 0 SOFT, 1 HARD, 2 FOLD, 3 RECT, 4 CRUSH
      osc2wave 0 SAW, 1 HOOVER, 2 PULSE, 3 SQUARE      lfotrig 0 FREE, 1 KEY
      chord  0 OFF, 1 OCT, 2 -OCT, 3 5TH, 4 5TH+OCT, 5 MIN, 6 MAJ, 7 MIN7, 8 SUS4, 9 MIN+OCT
      dlytime 0 1/16, 1 1/8T, 2 1/8, 3 1/8D, 4 1/4, 5 1/4D, 6 1/2

    Les sons ajoutés après SPIRAL HOOVER utilisent OSC 2, CHORD, les nouveaux filtres et les effets.
    On les ajoute toujours à la fin de la liste : l'index des sons existants (sauvé dans les projets) ne bouge pas.
*/
namespace hoover
{
enum Style
{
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

struct FactoryPreset
{
    int style; // -1 = INIT
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets {
        { -1, "INIT", {} },

        // --- HARDCORE : rave 91-94, UK hardcore, happy --------------------------------------
        { hardcore, "MENTASM",
          { { "level", 0.0f }, { "mode", 2 }, { "glide", 60 }, { "shape", 0.5f }, { "pw", 0.35f }, { "pwm", 0.6f }, { "unison", 3 },
            { "detune", 0.35f }, { "sub", 0.5f }, { "pstart", -5 }, { "ptime", 180 }, { "fall", 12 }, { "lfohz", 0.8f },
            { "cutoff", 4500 }, { "reso", 0.15f }, { "envamt", 0.15f }, { "attack", 5 }, { "decay", 800 },
            { "sustain", 0.9f }, { "release", 400 }, { "drive", 0.15f }, { "chorus", 0.9f } } },
        { hardcore, "WHAT THE",
          { { "level", 6.5f }, { "mode", 2 }, { "glide", 120 }, { "shape", 0.55f }, { "pw", 0.3f }, { "pwm", 0.7f }, { "unison", 5 },
            { "detune", 0.5f }, { "sub", 0.4f }, { "pstart", -12 }, { "ptime", 250 }, { "fall", 24 }, { "lfohz", 1.2f },
            { "cutoff", 5000 }, { "reso", 0.1f }, { "envamt", 0.1f }, { "release", 600 }, { "chorus", 1.0f } } },
        { hardcore, "DOMINATOR",
          { { "level", -3.0f }, { "mode", 2 }, { "glide", 80 }, { "shape", 0.5f }, { "pw", 0.25f }, { "pwm", 0.8f }, { "unison", 7 },
            { "detune", 0.6f }, { "sub", 0.45f }, { "pstart", 12 }, { "ptime", 400 }, { "fall", 36 }, { "lfohz", 0.9f },
            { "cutoff", 3500 }, { "reso", 0.2f }, { "release", 900 }, { "drive", 0.3f }, { "chorus", 1.0f } } },
        { hardcore, "RAVE STAB",
          { { "level", 9.5f }, { "mode", 0 }, { "shape", 0.85f }, { "pw", 0.45f }, { "pwm", 0.2f }, { "unison", 3 }, { "detune", 0.25f },
            { "sub", 0.0f }, { "cutoff", 2500 }, { "reso", 0.3f }, { "envamt", 0.5f }, { "mdecay", 180 },
            { "msustain", 0.0f }, { "decay", 300 }, { "sustain", 0.0f }, { "release", 120 }, { "chorus", 0.4f } } },
        { hardcore, "HAPPY SAW",
          { { "level", 9.0f }, { "mode", 0 }, { "shape", 0.0f }, { "unison", 7 }, { "detune", 0.55f }, { "width", 1.0f }, { "sub", 0.15f },
            { "cutoff", 9000 }, { "reso", 0.1f }, { "envamt", 0.15f }, { "attack", 2 }, { "decay", 400 },
            { "sustain", 0.7f }, { "release", 200 }, { "lfopitch", 0.15f }, { "lfohz", 5.5f }, { "lfofade", 300 },
            { "chorus", 0.4f } } },
        { hardcore, "BELGIAN STAB",
          { { "level", -6.0f }, { "mode", 1 }, { "shape", 1.0f }, { "pw", 0.15f }, { "pwm", 0.5f }, { "unison", 2 }, { "detune", 0.2f },
            { "sub", 0.5f }, { "lfohz", 3.0f }, { "cutoff", 1800 }, { "reso", 0.55f }, { "envamt", 0.6f }, { "mdecay", 250 },
            { "msustain", 0.1f }, { "dtype", 1 }, { "drive", 0.4f }, { "chorus", 0.6f } } },
        { hardcore, "RAVE SIREN",
          { { "level", 7.5f }, { "mode", 1 }, { "shape", 0.5f }, { "pwm", 0.5f }, { "unison", 3 }, { "detune", 0.3f }, { "lfowave", 0 },
            { "lfohz", 0.5f }, { "lfopitch", 7 }, { "cutoff", 6000 }, { "release", 500 }, { "chorus", 0.8f } } },

        // --- GABBER : Rotterdam, terror, mainstream ---------------------------------------
        { gabber, "SCREECH",
          { { "level", -6.0f }, { "mode", 1 }, { "glide", 30 }, { "shape", 0.0f }, { "unison", 1 }, { "sub", 0.0f }, { "fm", 0.55f },
            { "ratio", 4 }, { "fmenv", 0.3f }, { "mdecay", 300 }, { "msustain", 0.2f }, { "ftype", 2 }, { "cutoff", 2500 },
            { "reso", 0.45f }, { "envamt", 0.2f }, { "dtype", 1 }, { "drive", 0.8f }, { "dtone", 9000 }, { "chorus", 0.0f } } },
        { gabber, "ALARM",
          { { "level", -7.0f }, { "mode", 1 }, { "shape", 0.0f }, { "unison", 2 }, { "detune", 0.1f }, { "sub", 0.0f }, { "sync", 0.35f },
            { "lfosyn", 0.3f }, { "lfowave", 3 }, { "lforate", 4 }, { "lfopitch", 5 }, { "cutoff", 9000 }, { "reso", 0.1f },
            { "dtype", 1 }, { "drive", 0.6f }, { "dtone", 10000 }, { "chorus", 0.1f } } },
        { gabber, "TERROR SCREAM",
          { { "level", 2.0f }, { "mode", 1 }, { "shape", 0.2f }, { "unison", 2 }, { "detune", 0.2f }, { "sub", 0.0f }, { "sync", 0.6f },
            { "syncenv", 0.4f }, { "fm", 0.3f }, { "ratio", 3 }, { "mdecay", 150 }, { "msustain", 0.0f }, { "pstart", 24 },
            { "ptime", 60 }, { "ftype", 1 }, { "cutoff", 6000 }, { "reso", 0.3f }, { "dtype", 3 }, { "drive", 0.9f },
            { "dtone", 11000 }, { "chorus", 0.0f } } },
        { gabber, "ROTTERDAM LEAD",
          { { "level", -6.0f }, { "mode", 2 }, { "glide", 25 }, { "shape", 0.1f }, { "unison", 5 }, { "detune", 0.35f }, { "sub", 0.2f },
            { "cutoff", 5000 }, { "reso", 0.2f }, { "envamt", 0.2f }, { "dtype", 1 }, { "drive", 0.75f }, { "dtone", 8000 },
            { "chorus", 0.2f } } },
        { gabber, "GABBER HOOVER",
          { { "level", -5.5f }, { "mode", 2 }, { "glide", 70 }, { "shape", 0.5f }, { "pw", 0.3f }, { "pwm", 0.7f }, { "unison", 5 },
            { "detune", 0.5f }, { "sub", 0.4f }, { "pstart", -7 }, { "ptime", 200 }, { "fall", 24 }, { "lfohz", 1.0f },
            { "cutoff", 4000 }, { "release", 500 }, { "dtype", 1 }, { "drive", 0.7f }, { "dtone", 7000 }, { "chorus", 0.9f } } },
        { gabber, "DISTO REESE",
          { { "level", -4.5f }, { "mode", 1 }, { "glide", 40 }, { "shape", 0.0f }, { "unison", 2 }, { "detune", 0.25f }, { "width", 0.3f },
            { "sub", 0.6f }, { "cutoff", 1200 }, { "reso", 0.3f }, { "envamt", 0.15f }, { "dtype", 2 }, { "drive", 0.6f },
            { "dtone", 6000 }, { "chorus", 0.15f } } },
        { gabber, "THUNDERDOME STAB",
          { { "level", 0.0f }, { "mode", 0 }, { "shape", 0.3f }, { "unison", 3 }, { "detune", 0.3f }, { "sub", 0.2f }, { "cutoff", 3000 },
            { "reso", 0.25f }, { "envamt", 0.5f }, { "mdecay", 120 }, { "msustain", 0.0f }, { "decay", 220 },
            { "sustain", 0.0f }, { "release", 90 }, { "dtype", 1 }, { "drive", 0.85f }, { "dtone", 9000 }, { "chorus", 0.3f } } },

        // --- TEKNO : freetekno, hardtek, tribe, acid tekno --------------------------------
        { tekno, "FREETEKNO SQUARE",
          { { "level", -7.5f }, { "mode", 1 }, { "glide", 40 }, { "shape", 1.0f }, { "pw", 0.5f }, { "pwm", 0.0f }, { "unison", 1 },
            { "sub", 0.2f }, { "cutoff", 2500 }, { "reso", 0.6f }, { "envamt", 0.45f }, { "mdecay", 220 },
            { "msustain", 0.1f }, { "dtype", 0 }, { "drive", 0.5f }, { "chorus", 0.0f } } },
        { tekno, "ACID TEKNO",
          { { "level", -7.0f }, { "mode", 2 }, { "glide", 60 }, { "shape", 0.0f }, { "unison", 1 }, { "sub", 0.0f }, { "cutoff", 700 },
            { "reso", 0.8f }, { "envamt", 0.7f }, { "mdecay", 180 }, { "msustain", 0.0f }, { "keytrack", 0.5f },
            { "dtype", 1 }, { "drive", 0.55f }, { "dtone", 9000 }, { "chorus", 0.0f } } },
        { tekno, "HARDTEK STAB",
          { { "level", 0.5f }, { "mode", 0 }, { "shape", 0.7f }, { "pw", 0.3f }, { "unison", 3 }, { "detune", 0.3f }, { "sub", 0.1f },
            { "cutoff", 2000 }, { "reso", 0.3f }, { "envamt", 0.6f }, { "mdecay", 100 }, { "msustain", 0.0f },
            { "decay", 180 }, { "sustain", 0.0f }, { "release", 80 }, { "dtype", 1 }, { "drive", 0.5f }, { "chorus", 0.25f } } },
        { tekno, "TRIBE LEAD",
          { { "level", -4.5f }, { "mode", 1 }, { "shape", 0.2f }, { "unison", 4 }, { "detune", 0.4f }, { "sub", 0.25f }, { "pstart", 7 },
            { "ptime", 90 }, { "lfowave", 0 }, { "lforate", 5 }, { "lfocut", 0.2f }, { "cutoff", 3500 }, { "reso", 0.35f },
            { "envamt", 0.2f }, { "dtype", 0 }, { "drive", 0.45f }, { "chorus", 0.3f } } },
        { tekno, "TEKNO SIREN",
          { { "level", -4.0f }, { "mode", 1 }, { "shape", 0.5f }, { "unison", 2 }, { "detune", 0.2f }, { "lfowave", 1 }, { "lfohz", 0.25f },
            { "lfopitch", 12 }, { "cutoff", 7000 }, { "release", 600 }, { "dtype", 0 }, { "drive", 0.3f }, { "chorus", 0.4f } } },
        { tekno, "MENTAL ZAP",
          { { "level", 1.5f }, { "mode", 0 }, { "shape", 1.0f }, { "pw", 0.25f }, { "unison", 1 }, { "sub", 0.0f }, { "pstart", 36 },
            { "ptime", 70 }, { "cutoff", 6000 }, { "decay", 150 }, { "sustain", 0.0f }, { "release", 60 }, { "dtype", 1 },
            { "drive", 0.4f }, { "chorus", 0.0f } } },
        { tekno, "TEKNO WOBBLE",
          { { "level", -5.0f }, { "mode", 1 }, { "glide", 30 }, { "shape", 0.0f }, { "unison", 3 }, { "detune", 0.3f }, { "sub", 0.5f },
            { "lfowave", 0 }, { "lforate", 4 }, { "lfocut", 0.6f }, { "cutoff", 600 }, { "reso", 0.5f }, { "envamt", 0.1f },
            { "dtype", 2 }, { "drive", 0.4f }, { "chorus", 0.1f } } },
        { tekno, "SPIRAL HOOVER",
          { { "level", -4.0f }, { "mode", 2 }, { "glide", 50 }, { "shape", 0.5f }, { "pw", 0.3f }, { "pwm", 0.6f }, { "unison", 5 },
            { "detune", 0.45f }, { "sub", 0.35f }, { "fall", 12 }, { "lfowave", 4 }, { "lforate", 5 }, { "lfocut", 0.3f },
            { "cutoff", 3800 }, { "reso", 0.3f }, { "dtype", 0 }, { "drive", 0.4f }, { "chorus", 0.8f } } },

        // --- Sons qui utilisent OSC 2, CHORD, NOTCH / BP24, ENV > PITCH, LFO KEY, delay et reverb ---
        { hardcore, "OCTAVE HOOVER",
          { { "level", -0.6f }, { "mode", 2 }, { "glide", 90 }, { "shape", 0.5f }, { "pw", 0.3f }, { "pwm", 0.65f }, { "unison", 5 },
            { "detune", 0.45f }, { "sub", 0.2f }, { "osc2lvl", 0.75f }, { "osc2wave", 1 }, { "osc2oct", -1 }, { "osc2fine", 8 },
            { "pstart", -7 }, { "ptime", 220 }, { "fall", 24 }, { "lfohz", 1.0f }, { "cutoff", 4200 }, { "reso", 0.15f },
            { "envamt", 0.15f }, { "release", 500 }, { "drive", 0.2f }, { "chorus", 0.9f },
            { "dlytime", 3 }, { "dlyfb", 0.35f }, { "dlymix", 0.22f }, { "revsize", 0.7f }, { "revmix", 0.3f } } },
        { hardcore, "RAVE CHORD STAB",
          { { "level", 6.0f }, { "mode", 0 }, { "shape", 0.8f }, { "pw", 0.4f }, { "pwm", 0.2f }, { "unison", 3 }, { "detune", 0.25f },
            { "sub", 0.0f }, { "chord", 9 }, { "cutoff", 2400 }, { "reso", 0.3f }, { "envamt", 0.5f }, { "mdecay", 200 },
            { "msustain", 0.0f }, { "velcut", 0.4f }, { "decay", 320 }, { "sustain", 0.0f }, { "release", 150 }, { "chorus", 0.5f },
            { "dlytime", 3 }, { "dlyfb", 0.4f }, { "dlymix", 0.3f }, { "revsize", 0.6f }, { "revmix", 0.35f } } },
        { hardcore, "FIFTH HOOVER",
          { { "level", 5.0f }, { "mode", 2 }, { "glide", 70 }, { "shape", 0.5f }, { "pw", 0.3f }, { "pwm", 0.7f }, { "unison", 5 },
            { "detune", 0.5f }, { "sub", 0.4f }, { "chord", 3 }, { "penv", -5 }, { "mattack", 2 }, { "mdecay", 250 },
            { "msustain", 0.0f }, { "fall", 12 }, { "cutoff", 4500 }, { "reso", 0.1f }, { "release", 450 }, { "chorus", 1.0f },
            { "revsize", 0.8f }, { "revmix", 0.25f } } },
        { gabber, "NOTCH SCREAM",
          { { "level", -6.6f }, { "mode", 1 }, { "glide", 25 }, { "shape", 0.0f }, { "unison", 2 }, { "detune", 0.15f }, { "sub", 0.0f },
            { "sync", 0.3f }, { "syncenv", 0.35f }, { "mdecay", 250 }, { "msustain", 0.1f }, { "penv", 12 }, { "ftype", 4 },
            { "cutoff", 1800 }, { "reso", 0.6f }, { "envamt", 0.4f }, { "fdrive", 0.5f }, { "dtype", 1 }, { "drive", 0.75f },
            { "dtone", 9000 }, { "chorus", 0.0f }, { "dlytime", 2 }, { "dlyfb", 0.25f }, { "dlymix", 0.15f } } },
        { gabber, "MINOR HOOVER STAB",
          { { "level", -2.0f }, { "mode", 0 }, { "shape", 0.5f }, { "pw", 0.3f }, { "pwm", 0.5f }, { "unison", 3 }, { "detune", 0.35f },
            { "sub", 0.2f }, { "chord", 5 }, { "cutoff", 3200 }, { "reso", 0.2f }, { "envamt", 0.45f }, { "mdecay", 150 },
            { "msustain", 0.0f }, { "decay", 260 }, { "sustain", 0.0f }, { "release", 100 }, { "dtype", 1 }, { "drive", 0.8f },
            { "dtone", 8500 }, { "chorus", 0.4f }, { "revsize", 0.5f }, { "revmix", 0.2f } } },
        { tekno, "BP24 ACID",
          { { "level", -1.7f }, { "mode", 2 }, { "glide", 55 }, { "shape", 0.0f }, { "unison", 1 }, { "sub", 0.15f }, { "ftype", 5 },
            { "cutoff", 900 }, { "reso", 0.55f }, { "envamt", 0.6f }, { "mdecay", 200 }, { "msustain", 0.0f }, { "keytrack", 0.5f },
            { "fdrive", 0.6f }, { "velcut", 0.6f }, { "dtype", 0 }, { "drive", 0.45f }, { "chorus", 0.0f },
            { "dlytime", 1 }, { "dlyfb", 0.45f }, { "dlymix", 0.25f } } },
        { tekno, "KEY WOBBLE",
          { { "level", -5.8f }, { "mode", 1 }, { "glide", 20 }, { "shape", 0.0f }, { "unison", 3 }, { "detune", 0.3f }, { "sub", 0.3f },
            { "osc2lvl", 0.6f }, { "osc2wave", 3 }, { "osc2oct", -1 }, { "lfowave", 1 }, { "lfohz", 6.0f }, { "lfotrig", 1 },
            { "lfocut", 0.55f }, { "cutoff", 700 }, { "reso", 0.45f }, { "envamt", 0.1f }, { "fdrive", 0.3f }, { "dtype", 2 },
            { "drive", 0.35f }, { "chorus", 0.1f }, { "dlytime", 0 }, { "dlyfb", 0.3f }, { "dlymix", 0.15f } } },
        { tekno, "DUB SIREN",
          { { "level", -5.8f }, { "mode", 1 }, { "shape", 0.5f }, { "unison", 2 }, { "detune", 0.2f }, { "osc2lvl", 0.5f }, { "osc2wave", 3 },
            { "osc2oct", 1 }, { "lfowave", 1 }, { "lfohz", 0.4f }, { "lfotrig", 1 }, { "lfopitch", 12 }, { "cutoff", 6000 },
            { "release", 600 }, { "dtype", 0 }, { "drive", 0.3f }, { "chorus", 0.4f },
            { "dlytime", 3 }, { "dlyfb", 0.65f }, { "dlymix", 0.45f }, { "revsize", 0.85f }, { "revmix", 0.4f } } },
    };
    return presets;
}

/** Applique un ensemble de valeurs ; tout paramètre non listé revient à sa valeur par défaut. */
inline void applyValues (juce::AudioProcessorValueTreeState& apvts, const std::vector<std::pair<juce::String, float>>& values)
{
    for (auto* p : apvts.processor.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (param == nullptr || param->getParameterID() == "output") // le volume de sortie reste celui de l'utilisateur
            continue;
        float normalised = param->getDefaultValue();
        for (const auto& [id, v] : values)
            if (id == param->getParameterID())
                normalised = param->convertTo0to1 (v);
        param->beginChangeGesture();
        param->setValueNotifyingHost (normalised);
        param->endChangeGesture();
    }
}

inline void applyFactoryPreset (juce::AudioProcessorValueTreeState& apvts, int index)
{
    const auto& presets = factoryPresets();
    if (index < 0 || index >= (int) presets.size())
        return;
    std::vector<std::pair<juce::String, float>> values;
    for (const auto& [id, v] : presets[(size_t) index].values)
        values.emplace_back (id, v);
    applyValues (apvts, values);
}

/**
    DICE : part d'un son d'usine du style au hasard, puis le fait muter (réglages continus décalés,
    parfois une autre distorsion ou une autre forme d'onde). Le résultat reste dans l'esprit du style.
*/
inline juce::String randomizeStyle (juce::AudioProcessorValueTreeState& apvts, int style, ravie::dsp::FastRandom& rng)
{
    const auto& presets = factoryPresets();
    std::vector<int> candidates;
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].style == style)
            candidates.push_back (i);
    if (candidates.empty())
        return {};
    const int base = candidates[(size_t) (rng.nextInt() % candidates.size())];

    std::vector<std::pair<juce::String, float>> values;
    for (const auto& [id, v] : presets[(size_t) base].values)
        values.emplace_back (id, v);

    auto valueOf = [&] (const juce::String& id) -> float
    {
        for (auto& [k, v] : values)
            if (k == id)
                return v;
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
            return p->convertFrom0to1 (p->getDefaultValue());
        return 0.0f;
    };
    auto setValue = [&] (const juce::String& id, float v)
    {
        for (auto& [k, old] : values)
            if (k == id) { old = v; return; }
        values.emplace_back (id, v);
    };

    // Réglages continus : écart de ±25 % de leur plage autour du son de départ
    for (const char* id : { "shape", "pw", "pwm", "detune", "sub", "cutoff", "reso", "envamt", "drive", "chorus", "mdecay", "lfohz" })
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        {
            const float n = juce::jlimit (0.0f, 1.0f, p->convertTo0to1 (valueOf (id)) + rng.nextBipolar() * 0.25f);
            setValue (id, p->convertFrom0to1 (n));
        }

    // Touches propres au style
    if (rng.chance (0.4f))
        setValue ("unison", (float) juce::jlimit (1, 7, (int) valueOf ("unison") + (int) (rng.nextInt() % 3) - 1));
    if (style == gabber)
    {
        if (rng.chance (0.35f)) setValue ("dtype", (float) (rng.nextInt() % 4));
        if (rng.chance (0.3f)) setValue ("sync", rng.next01() * 0.6f);
        setValue ("drive", juce::jmax (0.55f, valueOf ("drive")));
    }
    else if (style == tekno)
    {
        if (rng.chance (0.3f)) setValue ("lforate", (float) (3 + rng.nextInt() % 3));
        if (rng.chance (0.3f)) setValue ("pstart", (float) ((int) (rng.nextInt() % 3) * 12));
        setValue ("drive", juce::jlimit (0.2f, 0.8f, valueOf ("drive")));
    }
    else
    {
        if (rng.chance (0.4f)) setValue ("fall", (float) (12 * (int) (rng.nextInt() % 4)));
        setValue ("chorus", juce::jmax (0.5f, valueOf ("chorus")));
    }

    applyValues (apvts, values);
    return juce::String ("DICE ") + styleNames()[style] + " (" + presets[(size_t) base].name + ")";
}
} // namespace hoover
