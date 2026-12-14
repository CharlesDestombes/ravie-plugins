#pragma once

// Prism Live, pour jouer : mode SCENE (gros boutons contrastés, look en cours / suivant),
// éditeur de SETLIST (enchaînement de looks préparé) et écran de VERIFICATION (au démarrage).

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

class PrismAudioProcessor;

namespace prism::lights
{
class DmxOutput;
}

namespace prism::live
{
struct LiveActions
{
    std::function<void()> openAudio, openLights, openSetlist, leaveStage, openWizard;
};

/** Mode SCENE : remplace l'interface du plugin dans la fenêtre principale. */
std::unique_ptr<juce::Component> createStagePanel (PrismAudioProcessor&, juce::AudioDeviceManager&, lights::DmxOutput&, LiveActions);

/** Fenêtre d'édition de la setlist (et la même page, pour la fenêtre RÉGLAGES). */
void showSetlistEditor (PrismAudioProcessor&);
std::unique_ptr<juce::Component> createSetlistPage (PrismAudioProcessor&);

/** Écran de vérification : entrée audio, tempo, DMX, MIDI, écrans, looks. */
void showCheckPage (PrismAudioProcessor&, juce::AudioDeviceManager&, lights::DmxOutput&, LiveActions,
                    bool showAtStartup, std::function<void (bool)> setShowAtStartup);

class RemoteServer;
/** Fenêtre de la télécommande sur téléphone (activer, adresse à taper, code). */
void showRemotePage (PrismAudioProcessor&, RemoteServer&);
std::unique_ptr<juce::Component> createRemotePage (PrismAudioProcessor&, RemoteServer&);

/** QR code d'un texte (adresse de la télécommande) : modules noirs, ligne par ligne, size x size. */
std::vector<bool> makeQr (const juce::String& text, int& size);

/** Texte de l'état d'une ligne de vérification (aussi utilisé par les tests). */
struct CheckLine
{
    juce::String name, value;
    int level = 0; // 0 = OK, 1 = à vérifier, 2 = problème
};
std::vector<CheckLine> runChecks (PrismAudioProcessor&, juce::AudioDeviceManager*, lights::DmxOutput*);
} // namespace prism::live
