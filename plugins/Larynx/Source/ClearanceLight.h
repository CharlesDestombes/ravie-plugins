#pragma once

#include <ravie/EtauLink.h>

#include <algorithm>
#include <array>

namespace larynx
{
/**
    Le voyant du rappel « Instru dégagée à 2-4 kHz ? ». Il juge les 10 dernières secondes de voix : les
    pauses ne comptent pas, sinon il s'éteindrait entre deux couplets. Appelé 10 fois par seconde.
*/
class ClearanceLight
{
public:
    enum State
    {
        unavailable, // mémoire partagée refusée : le rappel reste celui de la V1
        noEtau,      // gris
        notCleared,  // orange
        cleared      // vert
    };
    static constexpr int ticksPerSecond = 10, memoryTicks = 10 * ticksPerSecond;
    static constexpr float enoughDb = 1.0f;

    State update (const ravie::etaulink::Status& link, bool voicePresent) noexcept
    {
        if (! link.available || link.publishers == 0)
        {
            cuts = {};
            position = 0;
            return state = link.available ? noEtau : unavailable;
        }
        if (voicePresent)
        {
            cuts[(size_t) position] = link.cutDb;
            position = (position + 1) % memoryTicks;
        }
        return state = *std::max_element (cuts.begin(), cuts.end()) >= enoughDb ? cleared : notCleared;
    }

    State get() const noexcept { return state; }

private:
    std::array<float, (size_t) memoryTicks> cuts {};
    int position = 0;
    State state = noEtau;
};
} // namespace larynx
