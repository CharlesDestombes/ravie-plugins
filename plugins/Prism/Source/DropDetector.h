#pragma once

// Drop cues de Prism Live : repère le break (plus de kick pendant au moins N temps, mais de la
// musique), puis le drop (le kick revient). Indépendant du reste : le processeur l'appelle à
// chaque bloc audio, les tests aussi.

#include <cstdint>

namespace prism
{
class DropDetector
{
public:
    enum class State { playing = 0, waiting, armed };

    /** Temps sans kick (avec de la musique) avant d'attendre un drop : 8 = 2 mesures. */
    double breakBeats = 8.0;

    /** Un bloc : position en temps, compteur de kicks de l'analyse, niveau du son.
        Renvoie true au bloc où tombe le drop. */
    bool process (double ppq, uint32_t kickCount, float level) noexcept
    {
        const bool newKick = kickCount != seenKicks;
        seenKicks = kickCount;
        if (! started)
        {
            started = true;
            lastKickPpq = ppq;
            return false;
        }
        if (ppq < lastKickPpq - 1.0)
            lastKickPpq = ppq; // horloge recalée en arrière

        if (newKick)
        {
            // Il faut de la musique juste avant le kick : après un silence (entre deux morceaux), pas de drop
            const bool drop = state == State::armed && heardMusic && ppq - lastMusicPpq <= recentMusicBeats;
            lastKickPpq = ppq;
            hadKick = true;
            state = State::playing;
            heardMusic = false;
            return drop;
        }
        if (! hadKick)
            return false;
        const double since = ppq - lastKickPpq;
        if (since > 1.5)
        {
            if (level > 2.0e-3f)
            {
                heardMusic = true;
                lastMusicPpq = ppq;
            }
            const bool musicNow = heardMusic && ppq - lastMusicPpq <= recentMusicBeats;
            state = since >= breakBeats && musicNow ? State::armed : State::waiting;
        }
        return false;
    }

    State state = State::playing;

private:
    static constexpr double recentMusicBeats = 2.0;
    uint32_t seenKicks = 0;
    double lastKickPpq = 0.0, lastMusicPpq = 0.0;
    bool started = false, hadKick = false, heardMusic = false;
};
} // namespace prism
