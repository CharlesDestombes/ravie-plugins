#pragma once

// Télécommande de Prism Live sur téléphone : un petit serveur web local (même wifi), une page
// avec de gros boutons (LOOKS, setlist, BLACKOUT, STROBE, DROP, TAP). Protégé par un code à
// 4 chiffres dans l'adresse. Rien ne sort du réseau local.

#include <juce_core/juce_core.h>

#include <atomic>

class PrismAudioProcessor;

namespace prism::live
{
class RemoteServer : private juce::Thread
{
public:
    explicit RemoteServer (PrismAudioProcessor& p);
    ~RemoteServer() override;

    /** Démarre l'écoute sur ce port (false si le port est pris). */
    bool start (int port);
    void stop();
    bool isRunning() const noexcept { return running.load(); }
    int getPort() const noexcept { return listenPort; }

    /** Adresses à taper sur le téléphone (une par carte réseau), avec le code. */
    juce::StringArray urls() const;

    /** Réponse à une requête « GET chemin » (aussi utilisée par les tests). */
    juce::String handle (const juce::String& pathAndQuery, juce::String& contentType, int& status);

    std::atomic<int> requests { 0 };

private:
    void run() override;

    PrismAudioProcessor& processor;
    std::unique_ptr<juce::StreamingSocket> listener;
    std::atomic<bool> running { false };
    int listenPort = 0;
};
} // namespace prism::live
