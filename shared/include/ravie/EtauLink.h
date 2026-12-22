#pragma once

#include <cstdint>

/*
    LIEN ÉTAU > LARYNX : chaque Étau ouvert dans Ableton annonce de combien il baisse les 2-4 kHz, et
    Larynx en fait un voyant.

    Chaque plugin est une DLL à part : ils passent par une petite mémoire partagée nommée. Seules les
    minuteries de l'interface y touchent, jamais le fil audio.
    Compilé seulement dans Étau et Larynx (shared/src/EtauLink.cpp), pas dans les autres plugins.
*/
namespace ravie::etaulink
{
constexpr int maxPublishers = 32;
constexpr uint32_t staleAfterMs = 5000; // un Étau dont Ableton a planté est oublié au bout de 5 s

/** Une place dans la mémoire partagée, tenue par un Étau. Rendue par le destructeur. */
class Publisher
{
public:
    Publisher() noexcept;
    ~Publisher();
    Publisher (const Publisher&) = delete;
    Publisher& operator= (const Publisher&) = delete;

    /** À appeler régulièrement (10 fois par seconde) : dit que cet Étau est là, et de combien il baisse (dB, >= 0). */
    void publish (float cutDb) noexcept;

private:
    uint32_t id = 0;
    int slot = -1;
};

struct Status
{
    bool available = false; // la mémoire partagée marche sur ce PC
    int publishers = 0;     // nombre d'Étau vivants
    float cutDb = 0.0f;     // la plus forte baisse parmi eux
};

Status current() noexcept;
} // namespace ravie::etaulink
