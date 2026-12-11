#pragma once

// Prism Live : mode Launchpad. Un Novation Launchpad S (ou Launchpad / Launchpad Mini de première et
// deuxième génération, même protocole) devient la console de Prism, sans rien apprendre :
//
//   rangée 1  : LOOKS 1 à 8 (banque A), aux couleurs de chaque look ; le look actif brille fort
//   rangée 2  : LOOKS 9 à 16 (banque B)
//   rangée 3  : LOOK OFF, LOOK PRECEDENT, LOOK SUIVANT, -, -, -, SETLIST PRECEDENT, SETLIST SUIVANT
//   rangée 4  : scènes TUNNEL, PARTICLES, KALEIDO, SCOPE, TERRAIN, LASERS, GLITCH, IMAGE
//   rangée 5  : scènes RETRO, TEXT, FRACTAL, BOUNCE, RUBANS, FAISCEAUX, AUTO
//   rangée 6  : les 7 palettes, puis TEXT OVER
//   rangée 7  : les 6 transitions (CUT ... FLASH), CALQUE, puis FLASH SAFE (témoin seulement)
//   rangée 8  : BLACKOUT, STROBE (tenu), FUMEE (tenue), DROP, TAP, TEMPS 1
//   boutons ronds du haut : les 4 temps de la mesure, puis DROP PRET (appui = drop)
//   boutons ronds de droite : INTENSITY, comme un fader (en haut 100 %, en bas 12 %)
//
// Une scène, une palette ou une transition choisie pendant un look reprend la main à partir du look
// (comme le clavier). Le Launchpad n'a que du rouge, du vert et leurs mélanges (ambre, jaune, orange) :
// les couleurs des looks sont rapprochées de la plus proche.

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include <array>
#include <atomic>
#include <memory>

class PrismAudioProcessor;

namespace prism::live
{
class LaunchpadS : private juce::Timer, private juce::MidiInputCallback, private juce::AsyncUpdater
{
public:
    LaunchpadS (PrismAudioProcessor&, juce::AudioDeviceManager*);
    ~LaunchpadS() override;

    /** Mode Launchpad allumé (sauvegardé par l'appli). Éteint : le Launchpad redevient un contrôleur MIDI ordinaire. */
    void setEnabled (bool on);
    bool isEnabled() const noexcept { return enabled.load(); }
    bool isConnected() const noexcept { return connected.load(); }
    juce::String getDeviceName() const;

    /** L'appli en cours (pour la page MIDI). */
    static LaunchpadS*& instance();

    // --- Logique (indépendante du matériel, testée par PrismRender) ---
    static constexpr int gridButtons = 64, numButtons = 80; // 64 pads (rangée 0 en haut), 8 ronds en haut (64..71), 8 à droite (72..79)
    /** Couleur Launchpad S : vélocité = 16 x vert + rouge + 12 (vert, rouge de 0 à 3). */
    static constexpr uint8_t colour (int red, int green) noexcept { return (uint8_t) (16 * green + red + 12); }
    static constexpr uint8_t off = 12; // colour (0, 0)
    /** Bouton (0..79) d'un message du Launchpad ; -1 si ce n'en est pas un. down : appui (sinon relâchement). */
    static int buttonFromMidi (const juce::MidiMessage& m, bool& down) noexcept;
    /** Message qui allume un bouton. */
    static juce::MidiMessage ledMessage (int button, uint8_t velocity);
    /** Appui / relâchement d'un bouton. */
    void press (int button, bool down);
    /** Couleur voulue de chaque bouton, d'après l'état de Prism. */
    std::array<uint8_t, numButtons> computeLeds() const;
    /** Couleur Launchpad la plus proche d'une couleur (bright : pleine, sinon faible). */
    static uint8_t nearestColour (juce::Colour c, bool bright) noexcept;
    /** Le nom d'un appareil MIDI est-il un Launchpad de ce protocole (S, Mini, premier) ? */
    static bool isLaunchpadName (const juce::String& name);
    /** INTENSITY donnée par le bouton rond de droite r (0 en haut). */
    static float intensityForRow (int r) noexcept { return 1.0f - (float) r * (0.88f / 7.0f); }
    // Boutons particuliers (index 0..79)
    static constexpr int top = 64, right = 72;
    static constexpr int pad (int row, int col) noexcept { return row * 8 + col; }

private:
    void timerCallback() override;
    void handleAsyncUpdate() override { playPresses(); } // appui joué tout de suite, sans attendre le minuteur
    void playPresses();
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void connect();
    void disconnect();
    void sendLeds (bool all);

    PrismAudioProcessor& processor;
    juce::AudioDeviceManager* deviceManager;
    std::atomic<bool> enabled { true }, connected { false };
    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    juce::String inputId, deviceName;
    mutable juce::CriticalSection nameLock;
    juce::AbstractFifo fifo { 128 }; // appuis reçus (fil MIDI) -> joués sur le fil des messages
    std::array<int, 128> queue {};
    std::array<uint8_t, numButtons> sent {};
    bool sentValid = false;
    int ticks = 0;
};
} // namespace prism::live
