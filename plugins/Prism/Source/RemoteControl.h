#pragma once

#include <map>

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

    /** Réponse à une requête « GET chemin » (aussi utilisée par les tests). client : adresse du
        téléphone, pour bloquer celui qui essaie les codes au hasard. */
    juce::String handle (const juce::String& pathAndQuery, juce::String& contentType, int& status,
                         const juce::String& client = {});

    std::atomic<int> requests { 0 };

private:
    void run() override;
    void serve (juce::StreamingSocket& client); // une requête : lue, traitée, réponse envoyée

    PrismAudioProcessor& processor;
    std::unique_ptr<juce::StreamingSocket> listener;
    std::atomic<bool> running { false };
    int listenPort = 0;

    // Codes faux par adresse : après 5 essais ratés, l'adresse est bloquée 1 min (puis 2, 4...).
    // Sinon, sur le wifi d'un club, n'importe qui trouverait les 4 chiffres en quelques minutes.
    struct Strikes
    {
        int failures = 0, lockouts = 0;
        double blockedUntil = 0.0;
    };
    std::map<juce::String, Strikes> strikes; // sous handleLock
    juce::CriticalSection handleLock;         // une requête traitée à la fois (elles sont très courtes)
    // Plusieurs téléphones (ou connexions ouvertes d'avance par le navigateur, qui n'envoient rien)
    // attendent chacun de leur côté : un FLASH tenu n'est plus retardé par une connexion muette.
    juce::ThreadPool clients { juce::ThreadPoolOptions{}.withThreadName ("Prism remote client").withNumberOfThreads (4) };
};
} // namespace prism::live
