#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <initializer_list>
#include <utility>
#include <vector>

namespace hammer
{
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values; // les paramètres absents prennent leur valeur par défaut
};

/** Presets d'usine. Valeurs en unités "réelles" (demi-tons, ms, Hz, 0..1...). dtype : 0 TUBE, 1 HARD, 2 FOLD, 3 RECT */
inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets {
        { "INIT", {} },
        { "ROTTERDAM 95", { { "pstart", 40 }, { "ptime", 30 }, { "pcurve", 0.2f }, { "tdrop", 3 }, { "hold", 50 },
                            { "tail", 350 }, { "tshape", 0.6f }, { "wave", 0.3f }, { "click", 0.3f }, { "drive", 0.85f },
                            { "focus", 120 }, { "bite", 0.9f }, { "bfreq", 1200 }, { "dtype", 1 }, { "amount", 0.8f },
                            { "smash", 0.6f }, { "tone", 7500 }, { "sub", 0.4f } } },
        { "TERROR", { { "pstart", 48 }, { "ptime", 18 }, { "pcurve", 0.1f }, { "tdrop", 2 }, { "hold", 30 }, { "tail", 220 },
                      { "tshape", 0.8f }, { "wave", 0.4f }, { "click", 0.6f }, { "ctone", 6000 }, { "drive", 0.95f },
                      { "focus", 120 }, { "bite", 1.0f }, { "bfreq", 1500 }, { "dtype", 1 }, { "amount", 0.95f },
                      { "smash", 0.9f }, { "tone", 10000 }, { "crush", 0.15f }, { "sub", 0.4f } } },
        { "EARLY RAVE", { { "pstart", 30 }, { "ptime", 50 }, { "pcurve", 0.4f }, { "tdrop", 1 }, { "hold", 80 },
                          { "tail", 500 }, { "tshape", 0.4f }, { "wave", 0.1f }, { "click", 0.2f }, { "drive", 0.7f },
                          { "focus", 80 }, { "bite", 0.5f }, { "bfreq", 600 }, { "dtype", 0 }, { "amount", 0.6f },
                          { "smash", 0.3f }, { "tone", 6500 }, { "sub", 0.45f } } },
        { "MILLENNIUM", { { "pstart", 42 }, { "ptime", 25 }, { "pcurve", 0.35f }, { "tdrop", 4 }, { "hold", 70 },
                          { "tail", 420 }, { "tshape", 0.55f }, { "wave", 0.35f }, { "click", 0.35f }, { "drive", 0.85f },
                          { "focus", 150 }, { "bite", 0.8f }, { "bfreq", 1000 }, { "dtype", 1 }, { "amount", 0.8f },
                          { "smash", 0.6f }, { "tone", 9000 }, { "sub", 0.45f } } },
        { "FRENCHCORE", { { "pstart", 44 }, { "ptime", 22 }, { "pcurve", 0.15f }, { "tdrop", 6 }, { "hold", 40 },
                          { "tail", 320 }, { "tshape", 0.5f }, { "wave", 0.5f }, { "click", 0.5f }, { "drive", 0.9f },
                          { "focus", 200 }, { "bite", 1.0f }, { "bfreq", 1500 }, { "dtype", 3 }, { "amount", 0.8f },
                          { "smash", 0.7f }, { "tone", 11000 }, { "crush", 0.05f }, { "sub", 0.45f } } },
        { "UPTEMPO", { { "pstart", 50 }, { "ptime", 14 }, { "pcurve", 0.05f }, { "tdrop", 2 }, { "hold", 25 },
                       { "tail", 160 }, { "tshape", 0.9f }, { "wave", 0.6f }, { "click", 0.7f }, { "drive", 1.0f },
                       { "focus", 120 }, { "bite", 1.0f }, { "bfreq", 900 }, { "dtype", 1 }, { "amount", 1.0f },
                       { "smash", 0.9f }, { "tone", 13000 }, { "crush", 0.2f }, { "sub", 0.4f } } },
        { "HARDSTYLE ZAAG", { { "pstart", 36 }, { "ptime", 60 }, { "pcurve", 0.7f }, { "tdrop", 12 }, { "hold", 120 },
                              { "tail", 700 }, { "tshape", 0.3f }, { "wave", 0.7f }, { "click", 0.4f }, { "drive", 0.8f },
                              { "focus", 120 }, { "bite", 0.8f }, { "bfreq", 450 }, { "dtype", 2 }, { "amount", 0.6f },
                              { "smash", 0.4f }, { "tone", 6500 }, { "sub", 0.55f } } },
        { "DOOMCORE", { { "tune", -5 }, { "pstart", 24 }, { "ptime", 90 }, { "pcurve", 0.6f }, { "tdrop", 5 }, { "hold", 150 },
                        { "tail", 1400 }, { "tshape", 0.25f }, { "wave", 0.2f }, { "click", 0.1f }, { "drive", 0.65f },
                        { "focus", 100 }, { "bite", 0.4f }, { "bfreq", 300 }, { "dtype", 0 }, { "amount", 0.6f },
                        { "smash", 0.3f }, { "tone", 3500 }, { "sub", 0.6f } } },
        { "INDUSTRIAL", { { "pstart", 60 }, { "ptime", 10 }, { "pcurve", 0.3f }, { "tdrop", 0 }, { "hold", 30 }, { "tail", 260 },
                          { "tshape", 0.7f }, { "wave", 0.8f }, { "click", 0.9f }, { "ctone", 9000 }, { "drive", 0.9f },
                          { "focus", 300 }, { "bite", 0.6f }, { "bfreq", 2500 }, { "dtype", 2 }, { "amount", 0.9f },
                          { "smash", 0.6f }, { "tone", 15000 }, { "crush", 0.45f }, { "sub", 0.35f } } },
        { "DISTORTED 909", { { "pstart", 28 }, { "ptime", 40 }, { "pcurve", 0.2f }, { "tdrop", 1 }, { "hold", 20 },
                             { "tail", 300 }, { "tshape", 0.7f }, { "wave", 0.0f }, { "click", 0.5f }, { "ctone", 3000 },
                             { "drive", 0.65f }, { "focus", 20 }, { "bite", 0.45f }, { "bfreq", 600 }, { "dtype", 0 },
                             { "amount", 0.5f }, { "smash", 0.0f }, { "tone", 10000 }, { "sub", 0.3f } } },
        { "MASTER OF NOISE", { { "pstart", 54 }, { "ptime", 20 }, { "pcurve", 0.45f }, { "tdrop", 8 }, { "hold", 45 },
                               { "tail", 380 }, { "tshape", 0.6f }, { "wave", 0.9f }, { "click", 0.8f }, { "ctone", 7000 },
                               { "drive", 1.0f }, { "focus", 200 }, { "bite", 1.0f }, { "bfreq", 1800 }, { "dtype", 3 },
                               { "amount", 1.0f }, { "smash", 1.0f }, { "tone", 14000 }, { "crush", 0.3f }, { "sub", 0.4f } } },
    };
    return presets;
}

/** Applique un ensemble de valeurs ; tout paramètre non listé revient à sa valeur par défaut. */
inline void applyValues (juce::AudioProcessorValueTreeState& apvts, const std::vector<std::pair<juce::String, float>>& values)
{
    for (auto* p : apvts.processor.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (param == nullptr)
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

//==============================================================================
// Presets utilisateur : un fichier XML par preset dans Documents/RAVIE/Hammer Presets

inline juce::File userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Hammer Presets");
}

inline juce::Array<juce::File> listUserPresets()
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.hammer");
    files.sort();
    return files;
}

inline bool saveUserPreset (juce::AudioProcessorValueTreeState& apvts, const juce::File& file)
{
    juce::XmlElement xml ("HAMMER_PRESET");
    for (auto* p : apvts.processor.getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", param->getParameterID());
            e->setAttribute ("value", (double) param->convertFrom0to1 (param->getValue()));
        }
    file.getParentDirectory().createDirectory();
    return xml.writeTo (file);
}

inline bool loadUserPreset (juce::AudioProcessorValueTreeState& apvts, const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("HAMMER_PRESET"))
        return false;
    std::vector<std::pair<juce::String, float>> values;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        values.emplace_back (e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("value"));
    applyValues (apvts, values);
    return true;
}
} // namespace hammer
