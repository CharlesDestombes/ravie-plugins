#pragma once

// Sortie DMX de Prism Live : un fil qui, 40 fois par seconde, lit ce que Prism entend,
// calcule l'univers avec le moteur de lumières et l'envoie au boîtier Enttec (ou au
// simulateur seulement si aucun port n'est choisi).

#include "Lights.h"
#include "PluginProcessor.h"
#include "SerialPort.h"

#include <juce_core/juce_core.h>

namespace prism::lights
{
class DmxOutput : private juce::Thread
{
public:
    static constexpr double framesPerSecond = 40.0;

    explicit DmxOutput (PrismAudioProcessor& p);
    ~DmxOutput() override;

    /** Nouveau réglage (appareils, profils, ambiance, port) : sauvegardé dans la session de Prism. */
    void setRig (const Rig& r);
    Rig getRig() const;

    std::atomic<int> testFixture { -1 };
    std::atomic<bool> testAim { false }; // l'appareil en test vise sa CIBLE
    std::atomic<int> testTarget { 0 };   // laquelle

    /** Fenêtre CANAUX : valeur imposée à la main sur un canal (0..255), -1 = calculée par Prism.
        Sert à découvrir ce que fait chaque canal d'un appareil dont le manuel est faux ou incomplet. */
    void setManual (int channel, int value);
    void releaseManual();
    bool hasManual() const noexcept { return manualCount.load() > 0; }
    int manualValue (int channel) const noexcept { return channel >= 1 && channel <= 512 ? manual[(size_t) channel - 1].load() : -1; }

    /** Aperçu des éditeurs FIGURES / CHORÉS sur les lasers (kind = none : fini). */
    void setLaserPreview (const Engine::LaserPreview& p);
    void stopLaserPreview();

    enum class Status { simulator, connecting, sending, error };
    struct Snapshot
    {
        std::array<uint8_t, 512> universe {};
        std::vector<FixtureView> views;
        Status status = Status::simulator;
        juce::String message;
        double fps = 0.0;
        Style style = Style::pulse;
        float fog = 0.0f; // débit de fumée envoyé
        int fogPuffs = 0;
        int laserMoment = -1, laserFigure = -1; // CHORÉ : moment de la musique et figure du laser (LaserFigures.h)
        bool laserPreview = false;              // aperçu de la fenêtre LASER en cours
    };
    /** Dernière trame (pour le visualiseur et le moniteur DMX). */
    Snapshot snapshot() const;

    /** Le processeur a rechargé une session : relire le réglage des lumières. */
    void reloadFromProcessor();

private:
    void run() override;
    Inputs readInputs() const;
    void publishBeams (const Rig&, const std::vector<FixtureView>&);

    PrismAudioProcessor& processor;
    mutable juce::CriticalSection rigLock, snapLock;
    Rig rig;
    Engine::LaserPreview laserPreview; // gardé par rigLock
    bool portChanged = true;
    int seenLightsVersion = 0; // fil DMX : un show rechargé (fichier .prismshow) est relu même sans la page Lumières
    Engine engine;
    SerialPort port;
    Snapshot snap;
    std::vector<uint8_t> frame;
    std::array<std::atomic<int>, 512> manual;
    std::atomic<int> manualCount { 0 };
};
} // namespace prism::lights
