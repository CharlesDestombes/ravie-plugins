#pragma once
#include "Synth.h"

namespace bench
{
struct Recipe
{
    std::string name, description;
    double seconds = 60.0;
    std::vector<std::pair<double, double>> tempo { { 0.0, 128.0 } }; // (début en temps... converti) : (s, BPM)
    std::vector<double> kickBeats { 0, 1, 2, 3 };                     // positions dans la mesure (temps)
    double kickGain = 1.0, kickTune = 48.0, kickDecay = 0.22, kickClick = 0.25, kickSweep = 120.0, kickAttack = 0.0008;
    // Basse en notes : positions en doubles-croches (0..15) et gain
    std::vector<int> bassSteps;
    double bassGain = 0.0, bassHz = 49.0, bassAttack = 0.003, bassDecay = 0.07, bassLen = 0.11;
    double bassScDepth = 0.9, bassScRelease = 0.09, bassReso = 0.0;
    int bassHarmonics = 6;
    std::vector<double> bassNotes { 1.0 };  // multiplicateurs de fréquence qui tournent (mélodie)
    // Sub continu pompé par le sidechain
    double subGain = 0.0, subHz = 46.0, subScDepth = 0.95, subScRelease = 0.16;
    // Rumble : traîne grave bruitée après chaque kick (techno)
    double rumbleGain = 0.0;
    std::vector<double> hatBeats, openHatBeats, clapBeats;
    double hatGain = 0.18, clapGain = 0.35;
    double snareBodyGain = 0.0; // corps de caisse claire / tom (180 Hz) sur les clap : beaucoup de punch, peu de grave
    std::vector<double> tomBeats; double tomGain = 0.0; // toms (110 -> 80 Hz) : grave ET punch
    double padGain = 0.0;
    std::vector<std::pair<int, int>> breakBars; // mesures [début, fin[ sans kick
    double gainDb = -1.0, noise = 0.0, hum = 0.0;
    double reverbWet = 0.0, drive = 1.6;  // mix dense : réverbe et master très compressé
    double midDrone = 0.0;                // nappe tenue grave-médium (110-220 Hz), en continu
    double fadeAt = -1.0, fadeDb = 0.0; // à partir de fadeAt s, le volume baisse de fadeDb en 2 s
    double minBpm = 90.0;
    bool noBeat = false; // ambiance sans rythme : aucun kick, aucun tempo ne doit être calé
    bool knownLimit = false; // cas extrême montré dans le tableau, mais pas exigé par --check
    bool phaseAmbiguous = false; // breakbeat : le temps peut se caler sur le contretemps
};

inline Track build (const Recipe& r)
{
    Track tr;
    tr.name = r.name;
    tr.description = r.description;
    tr.tempoSegments = r.tempo;
    tr.minBpm = r.minBpm;
    tr.noBeat = r.noBeat;
    tr.knownLimit = r.knownLimit;
    tr.phaseAmbiguous = r.phaseAmbiguous;
    // Grille des temps (le tempo change sur un temps)
    {
        double t = 0.0;
        while (t < r.seconds)
        {
            tr.beats.push_back (t);
            double bpm = r.tempo.front().second;
            for (auto& s : r.tempo)
                if (t + 1.0e-6 >= s.first)
                    bpm = s.second;
            t += 60.0 / bpm;
        }
    }
    auto beatTime = [&] (double beatIndex) -> double {
        const int i = (int) std::floor (beatIndex);
        if (i < 0 || i + 1 >= (int) tr.beats.size())
            return 1.0e9;
        const double f = beatIndex - i;
        return tr.beats[(size_t) i] + f * (tr.beats[(size_t) i + 1] - tr.beats[(size_t) i]);
    };
    auto inBreak = [&] (int bar) {
        for (auto& b : r.breakBars)
            if (bar >= b.first && bar < b.second)
                return true;
        return false;
    };
    const int bars = (int) tr.beats.size() / 4;
    for (int bar = 0; bar < bars; ++bar)
    {
        if (inBreak (bar))
        {
            tr.noKickZones.push_back ({ beatTime (bar * 4.0) + 0.05, beatTime (bar * 4.0 + 4.0) - 0.05 });
            continue;
        }
        for (double kb : r.kickBeats)
        {
            const double t = beatTime (bar * 4.0 + kb);
            if (t < r.seconds - 0.5)
                tr.kicks.push_back (t);
        }
    }
    // Zones de break contiguës : on les fusionne
    std::sort (tr.kicks.begin(), tr.kicks.end());

    Mixer m (r.seconds);
    uint32_t seed = 7;
    for (double t : tr.kicks)
    {
        m.add (t, 0.48, kick (r.kickTune, r.kickDecay, r.kickClick, ++seed, r.kickSweep, r.kickAttack), (float) r.kickGain);
        if (r.rumbleGain > 0.0)
        {
            // traîne : bruit grave filtré, décalé, qui gonfle après le kick
            auto n = std::make_shared<std::array<double, 3>>();
            auto rng = std::make_shared<Rng>();
            rng->s = ++seed;
            m.add (t + 0.02, 0.4, [n, rng] (double u) {
                const double a = 0.012;
                (*n)[0] += a * (rng->next() - (*n)[0]);
                (*n)[1] += a * ((*n)[0] - (*n)[1]);
                const double env = std::min (1.0, u / 0.08) * std::exp (-u / 0.15);
                return (float) ((*n)[1] * env * 9.0 + 0.4 * std::sin (twoPi * 44.0 * u) * env);
            }, (float) r.rumbleGain);
        }
    }
    int note = 0;
    for (int bar = 0; bar < bars; ++bar)
    {
        for (int step : r.bassSteps)
        {
            const double t = beatTime (bar * 4.0 + step * 0.25);
            if (t > r.seconds - 0.3 || r.bassGain <= 0.0)
                continue;
            const double hz = r.bassHz * r.bassNotes[(size_t) (note++ % (int) r.bassNotes.size())];
            auto f = bassNote (hz, r.bassAttack, r.bassDecay, r.bassLen, r.bassHarmonics, r.bassReso);
            const auto* kicks = &tr.kicks;
            const double depth = r.bassScDepth, rel = r.bassScRelease;
            m.add (t, r.bassLen, [f, t, kicks, depth, rel] (double u) { return f (u) * (float) sidechain (*kicks, t + u, depth, rel); }, (float) r.bassGain);
        }
        for (double hb : r.hatBeats)
            m.add (beatTime (bar * 4.0 + hb), 0.05, noiseHit (0.012, 7000.0, ++seed), (float) r.hatGain);
        for (double hb : r.openHatBeats)
            m.add (beatTime (bar * 4.0 + hb), 0.2, noiseHit (0.07, 6000.0, ++seed), (float) r.hatGain * 0.8f);
        for (double cb : r.clapBeats)
        {
            m.add (beatTime (bar * 4.0 + cb), 0.2, clap (++seed), (float) r.clapGain);
            if (r.snareBodyGain > 0.0)
                m.add (beatTime (bar * 4.0 + cb), 0.15, [] (double u) { return (float) (std::sin (twoPi * 185.0 * u) * std::exp (-u / 0.04)); }, (float) r.snareBodyGain);
        }
        for (double tb : r.tomBeats)
            m.add (beatTime (bar * 4.0 + tb), 0.3, [] (double u) {
                return (float) (std::sin (twoPi * (80.0 * u + 30.0 * 0.05 * (1.0 - std::exp (-u / 0.05)))) * std::min (1.0, u / 0.001) * std::exp (-u / 0.12)); }, (float) r.tomGain);
    }
    if (r.subGain > 0.0)
    {
        const auto* kicks = &tr.kicks;
        m.add (0.0, r.seconds, [&] (double t) {
            return (float) (std::sin (twoPi * r.subHz * t) * sidechain (*kicks, t, r.subScDepth, r.subScRelease));
        }, (float) r.subGain);
    }
    if (r.padGain > 0.0)
    {
        // accord tenu en médium (do mineur), qui ondule lentement
        m.add (0.0, r.seconds, [] (double t) {
            double s = 0.0;
            for (double hz : { 261.6, 311.1, 392.0, 523.3 })
                for (int k = 1; k <= 4; ++k)
                    s += std::sin (twoPi * hz * k * t * (1.0 + 0.002 * k)) / (k * 2.0);
            return (float) (s * (0.7 + 0.3 * std::sin (twoPi * 0.1 * t)));
        }, (float) r.padGain);
    }
    if (r.midDrone > 0.0)
    {
        const auto* kicks = &tr.kicks;
        m.add (0.0, r.seconds, [kicks] (double t) {
            double s = 0.0;
            for (double hz : { 110.0, 146.8, 164.8, 220.0 })
                for (int k = 1; k <= 3; ++k)
                    s += std::sin (twoPi * hz * k * t * (1.0 + 0.003 * k)) / (k * 1.5);
            return (float) (s * (0.75 + 0.25 * std::sin (twoPi * 0.23 * t)) * sidechain (*kicks, t, 0.4, 0.15));
        }, (float) r.midDrone);
    }
    reverb (m.buf, r.reverbWet);
    master (m.buf, r.gainDb, r.drive);
    if (r.fadeAt >= 0.0)
        for (size_t i = 0; i < m.buf.size(); ++i)
        {
            const double x = std::clamp ((i / sr - r.fadeAt) / 2.0, 0.0, 1.0);
            m.buf[i] *= (float) std::pow (10.0, x * r.fadeDb / 20.0);
        }
    Rng rng;
    for (size_t i = 0; i < m.buf.size(); ++i)
        m.buf[i] += (float) (r.noise * rng.next() + r.hum * std::sin (twoPi * 50.0 * i / sr));
    tr.audio = std::move (m.buf);
    return tr;
}

inline std::vector<Recipe> recipes()
{
    std::vector<Recipe> v;
    const std::vector<double> offHats { 0.5, 1.5, 2.5, 3.5 };
    {
        Recipe r;
        r.name = "techno128-basse-roulante";
        r.description = "Techno 128, basse roulante en doubles-croches entre les kicks (sidechain), hats, clap";
        r.bassSteps = { 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 };
        r.bassGain = 0.8;
        r.bassNotes = { 1.0, 1.0, 1.5, 1.0, 1.0, 1.19 };
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno132-basse-contretemps-forte";
        r.description = "Techno 132, grosse basse sur le contretemps aussi forte que le kick";
        r.tempo = { { 0.0, 132.0 } };
        r.bassSteps = { 2, 6, 10, 14 };
        r.bassGain = 1.25;
        r.bassAttack = 0.002;
        r.bassDecay = 0.12;
        r.bassLen = 0.2;
        r.bassScDepth = 0.3;
        r.hatBeats = { 0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75 };
        r.clapBeats = { 1, 3 };
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "house124-sub-pompe";
        r.description = "House 124, sub continu pompé par le sidechain, open hats, accords";
        r.tempo = { { 0.0, 124.0 } };
        r.subGain = 0.9;
        r.openHatBeats = offHats;
        r.clapBeats = { 1, 3 };
        r.padGain = 0.12;
        r.kickGain = 0.8;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "psytrance145-KBBB";
        r.description = "Psytrance 145, trois notes de basse par temps (K-B-B-B), basse forte";
        r.tempo = { { 0.0, 145.0 } };
        r.bassSteps = { 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 };
        r.bassGain = 1.3;
        r.bassAttack = 0.001;
        r.bassDecay = 0.05;
        r.bassLen = 0.095;
        r.bassScDepth = 0.2;
        r.bassHz = 55.0;
        r.kickDecay = 0.12;
        r.hatBeats = offHats;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno130-rumble";
        r.description = "Techno 130, kick + rumble grave (traîne qui gonfle après chaque kick)";
        r.tempo = { { 0.0, 130.0 } };
        r.rumbleGain = 0.9;
        r.hatBeats = offHats;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno128-break-drop";
        r.description = "Techno 128 : 12 mesures, break de 8 mesures sans kick (la basse continue), drop";
        r.seconds = 80.0;
        r.bassSteps = { 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 };
        r.bassGain = 0.9;
        r.bassScDepth = 0.6;
        r.hatBeats = offHats;
        r.padGain = 0.1;
        r.breakBars = { { 12, 20 } };
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "breakbeat136";
        r.description = "Breakbeat 136 : kicks irréguliers, caisse claire 2 et 4, basse";
        r.tempo = { { 0.0, 136.0 } };
        r.kickBeats = { 0.0, 1.5, 2.5 };
        r.phaseAmbiguous = true;
        r.clapBeats = { 1, 3 };
        r.clapGain = 0.6;
        r.hatBeats = { 0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5 };
        r.bassSteps = { 0, 3, 6, 10, 12 };
        r.bassGain = 0.6;
        r.bassDecay = 0.15;
        r.bassLen = 0.3;
        r.bassScDepth = 0.5;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "vinyle126.6-faible-bruit";
        r.description = "Techno 126,6 (vinyle pitché), niveau faible (-20 dB), souffle et ronflette 50 Hz";
        r.tempo = { { 0.0, 126.6 } };
        r.bassSteps = { 2, 6, 10, 14 };
        r.bassGain = 0.7;
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        r.gainDb = -20.0;
        r.noise = 0.004;
        r.hum = 0.006;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "enchainement128-131";
        r.description = "Enchaînement : 128 pendant 30 s puis 131 (morceau suivant)";
        r.tempo = { { 0.0, 128.0 }, { 30.0, 131.0 } };
        r.bassSteps = { 2, 6, 10, 14 };
        r.bassGain = 0.6;
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "hardtechno150-basse-sur-le-temps";
        r.description = "Hard techno 150, basse qui tape avec le kick et entre, kick distordu";
        r.tempo = { { 0.0, 150.0 } };
        r.bassSteps = { 0, 2, 4, 6, 8, 10, 12, 14 };
        r.bassGain = 1.0;
        r.bassScDepth = 0.0;
        r.bassDecay = 0.1;
        r.bassLen = 0.09;
        r.kickClick = 0.5;
        r.kickDecay = 0.15;
        r.hatBeats = offHats;
        r.minBpm = 90.0;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno133-kick-sourd-basse-acide";
        r.description = "Techno 133 : kick sourd (peu de chute de hauteur), basse acide très résonante en doubles-croches";
        r.tempo = { { 0.0, 133.0 } };
        r.kickSweep = 55.0;
        r.knownLimit = true; // la basse est plus forte que le kick dans le grave ET dans le punch
        r.kickClick = 0.1;
        r.bassSteps = { 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 };
        r.bassGain = 0.7;
        r.bassHarmonics = 12;
        r.bassReso = 220.0;
        r.bassAttack = 0.001;
        r.bassScDepth = 0.5;
        r.bassNotes = { 1.0, 2.0, 1.0, 1.5, 1.0, 1.19, 2.0, 1.0 };
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno127-volume-qui-baisse";
        r.description = "Techno 127 : le DJ baisse la voie de 14 dB à 30 s (le kick doit rester détecté)";
        r.tempo = { { 0.0, 127.0 } };
        r.bassSteps = { 2, 6, 10, 14 };
        r.bassGain = 0.8;
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        r.fadeAt = 30.0;
        r.fadeDb = -14.0;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "dubtechno120-kick-doux";
        r.description = "Dub techno 120 : kick doux (attaque 6 ms), sub continu, accords en écho";
        r.tempo = { { 0.0, 120.0 } };
        r.kickAttack = 0.006;
        r.kickSweep = 70.0;
        r.kickClick = 0.0;
        r.kickGain = 0.8;
        r.subGain = 0.5;
        r.subScDepth = 0.6;
        r.padGain = 0.18;
        r.hatBeats = offHats;
        r.hatGain = 0.1;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno126-caisse-claire-toms";
        r.description = "Techno 126 « vraie prod » : caisse claire avec du corps (185 Hz), toms, basse, voix filtrée (médium), niveau moyen";
        r.tempo = { { 0.0, 126.0 } };
        r.bassSteps = { 2, 6, 10, 14 };
        r.bassGain = 0.6;
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        r.snareBodyGain = 0.8;
        r.tomBeats = { 2.75, 3.25, 3.5 };
        r.tomGain = 0.7;
        r.padGain = 0.15;
        r.gainDb = -10.0;
        r.noise = 0.002;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "techno130-mix-dense-masterise";
        r.description = "Techno 130 mixée comme en vrai : sub roulant peu pompé, nappe grave-médium continue, réverbe, master très compressé, -14 dB";
        r.tempo = { { 0.0, 130.0 } };
        r.kickSweep = 80.0;
        r.kickClick = 0.15;
        r.kickGain = 1.2;
        r.bassSteps = { 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 };
        r.bassGain = 0.5;
        r.bassDecay = 0.12;
        r.bassScDepth = 0.35;
        r.subGain = 0.25;
        r.subScDepth = 0.3;
        r.midDrone = 0.25;
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        r.snareBodyGain = 0.4;
        r.reverbWet = 0.4;
        r.drive = 2.5;
        r.gainDb = -14.0;
        r.noise = 0.003;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "mix-ecrase-kick-noye";
        r.description = "Cas extrême : mix écrasé (saturation forte) où le kick n'est pas plus fort que la basse dans le grave";
        r.tempo = { { 0.0, 130.0 } };
        r.kickSweep = 80.0;
        r.bassSteps = { 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15 };
        r.bassGain = 0.7;
        r.bassDecay = 0.12;
        r.bassScDepth = 0.35;
        r.subGain = 0.35;
        r.subScDepth = 0.3;
        r.midDrone = 0.35;
        r.hatBeats = offHats;
        r.clapBeats = { 1, 3 };
        r.reverbWet = 0.5;
        r.drive = 4.0;
        r.gainDb = -14.0;
        r.knownLimit = true;
        v.push_back (r);
    }
    {
        Recipe r;
        r.name = "ambiance-sans-rythme";
        r.description = "Intro sans rythme : nappe, souffle et notes de basse lentes irrégulières";
        r.kickBeats = {};
        r.bassSteps = { 0, 7 };
        r.bassGain = 0.8;
        r.bassAttack = 0.03;
        r.bassDecay = 0.6;
        r.bassLen = 1.0;
        r.bassNotes = { 1.0, 1.33, 0.89 };
        r.tempo = { { 0.0, 77.0 } };
        r.padGain = 0.3;
        r.noise = 0.01;
        r.noBeat = true;
        v.push_back (r);
    }
    return v;
}
} // namespace bench
