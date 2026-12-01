#pragma once

// Prism Live, pour jouer : mode SCENE (gros boutons contrastés, look en cours / suivant),
// éditeur de SETLIST (enchaînement de looks préparé) et écran de VERIFICATION (au démarrage).

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

class PrismAudioProcessor;

namespace prism::lights
{
class DmxOutput;
}

namespace prism::live
{
struct LiveActions
{
    std::function<void()> openAudio, openLights, openSetlist, openDrops, leaveStage;
};

/** Mode SCENE : remplace l'interface du plugin dans la fenêtre principale. */
std::unique_ptr<juce::Component> createStagePanel (PrismAudioProcessor&, juce::AudioDeviceManager&, lights::DmxOutput&, LiveActions);

/** Fenêtre d'édition de la setlist. */
void showSetlistEditor (PrismAudioProcessor&);

/** Écran de vérification : entrée audio, tempo, DMX, MIDI, écrans, looks. */
void showCheckPage (PrismAudioProcessor&, juce::AudioDeviceManager&, lights::DmxOutput&, LiveActions,
                    bool showAtStartup, std::function<void (bool)> setShowAtStartup);

/** Texte de l'état d'une ligne de vérification (aussi utilisé par les tests). */
struct CheckLine
{
    juce::String name, value;
    int level = 0; // 0 = OK, 1 = à vérifier, 2 = problème
};
std::vector<CheckLine> runChecks (PrismAudioProcessor&, juce::AudioDeviceManager*, lights::DmxOutput*);
} // namespace prism::live
