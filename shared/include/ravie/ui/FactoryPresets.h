#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "RavieLookAndFeel.h"

#include <functional>
#include <utility>
#include <vector>

/*
    Réglages d'usine simples (Grind, Stab, Orbit, Surge) : une liste de valeurs en unités réelles
    (dB, Hz, 0..1, index de menu). Tout paramètre absent revient à sa valeur par défaut, sauf le
    volume de sortie qui reste celui de l'utilisateur.
*/
namespace ravie::ui
{
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline void applyFactoryPreset (juce::AudioProcessorValueTreeState& apvts, const FactoryPreset& preset)
{
    for (auto* p : apvts.processor.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (param == nullptr || param->getParameterID() == "output")
            continue;
        float normalised = param->getDefaultValue();
        for (const auto& [id, v] : preset.values)
            if (param->getParameterID() == id)
                normalised = param->convertTo0to1 (v);
        param->beginChangeGesture();
        param->setValueNotifyingHost (normalised);
        param->endChangeGesture();
    }
}

/** Menu des réglages d'usine + boutons précédent / suivant. */
class FactoryPresetPicker : public juce::Component, private juce::Timer
{
public:
    /** onPick charge le réglage choisi ; currentIndex (facultatif) dit lequel est chargé (-1 = aucun). */
    FactoryPresetPicker (const std::vector<FactoryPreset>& list, std::function<void (int)> onPick, std::function<int()> currentIndex = {})
        : presets (list), pick (std::move (onPick)), getCurrent (std::move (currentIndex))
    {
        for (int i = 0; i < (int) presets.size(); ++i)
            box.addItem (presets[(size_t) i].name, i + 1);
        box.setTextWhenNothingSelected ("USINE...");
        box.setTooltip ("Reglages d'usine : un point de depart par style");
        box.onChange = [this]
        {
            const int id = box.getSelectedId();
            if (id > 0 && id - 1 != current)
                choose (id - 1);
        };
        prev.setTooltip ("Reglage d'usine precedent");
        next.setTooltip ("Reglage d'usine suivant");
        prev.onClick = [this] { choose ((juce::jmax (0, current) - 1 + (int) presets.size()) % (int) presets.size()); };
        next.onClick = [this] { choose ((current + 1) % (int) presets.size()); };
        for (auto* c : std::initializer_list<juce::Component*> { &box, &prev, &next })
            addAndMakeVisible (c);
        if (getCurrent)
        {
            timerCallback();
            startTimerHz (4);
        }
    }

    ~FactoryPresetPicker() override { stopTimer(); }

    void resized() override
    {
        auto r = getLocalBounds();
        prev.setBounds (r.removeFromLeft (26));
        next.setBounds (r.removeFromRight (26));
        box.setBounds (r.reduced (3, 0));
    }

private:
    void timerCallback() override
    {
        const int idx = getCurrent();
        if (idx != current)
        {
            current = idx;
            box.setSelectedId (idx + 1, juce::dontSendNotification);
        }
    }

    void choose (int index)
    {
        current = index;
        box.setSelectedId (index + 1, juce::dontSendNotification);
        if (pick)
            pick (index);
    }

    const std::vector<FactoryPreset>& presets;
    std::function<void (int)> pick;
    std::function<int()> getCurrent;
    juce::ComboBox box;
    juce::TextButton prev { "<" }, next { ">" };
    int current = -1;
};
} // namespace ravie::ui
