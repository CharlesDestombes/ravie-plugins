#pragma once
// Boucles synthétiques réalistes pour tester la détection du kick et du tempo de Prism (sans JUCE).
// Chaque scénario donne le son (mono, 48 kHz), les instants exacts des kicks et la grille des temps.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bench
{
constexpr double sr = 48000.0;
constexpr double twoPi = 6.283185307179586;

struct Rng
{
    uint32_t s = 12345u;
    float next() noexcept // -1..1
    {
        s = s * 1664525u + 1013904223u;
        return (float) ((s >> 8) * (1.0 / 8388608.0) - 1.0);
    }
};

struct Track
{
    std::string name, description;
    std::vector<float> audio;
    std::vector<double> kicks;        // instants des vrais kicks (s)
    std::vector<double> beats;        // instants des temps (s)
    std::vector<std::pair<double, double>> tempoSegments; // (début s, BPM)
    std::vector<std::pair<double, double>> noKickZones;   // breaks : (début, fin) s, où tout kick détecté est faux
    bool noBeat = false, knownLimit = false, phaseAmbiguous = false;
    double minBpm = 90.0;             // plage de repli réglée dans l'appli
    double measureFrom = 0.0;         // morceau réel : le tempo se mesure à partir du 1er kick
    double tempoAt (double t) const
    {
        double b = tempoSegments.front().second;
        for (auto& s : tempoSegments)
            if (t >= s.first)
                b = s.second;
        return b;
    }
};

// ---------------------------------------------------------------------------- instruments
struct Mixer
{
    std::vector<float> buf;
    explicit Mixer (double seconds) : buf ((size_t) (seconds * sr), 0.0f) {}
    void add (double start, double len, const std::function<float (double)>& f, float gain)
    {
        const long long a = (long long) std::llround (start * sr);
        const long long b = std::min<long long> ((long long) buf.size(), a + (long long) (len * sr));
        for (long long i = std::max<long long> (0, a); i < b; ++i)
            buf[(size_t) i] += gain * f ((i - a) / sr);
    }
};

// Kick de techno : sinus dont la hauteur tombe de ~170 Hz à ~48 Hz, petit clic au début
inline std::function<float (double)> kick (double tune = 48.0, double decay = 0.22, double click = 0.25, uint32_t seed = 1, double sweep = 120.0, double attack = 0.0008)
{
    auto rng = std::make_shared<Rng>();
    rng->s = seed;
    return [=] (double t) {
        const double ph = twoPi * (tune * t + sweep * 0.028 * (1.0 - std::exp (-t / 0.028)));
        const double env = std::min (1.0, t / attack) * std::exp (-t / decay) * (t < 0.42 ? 1.0 : std::max (0.0, 1.0 - (t - 0.42) / 0.03));
        const float n = rng->next();
        return (float) (std::sin (ph) * env + click * n * std::exp (-t / 0.0025));
    };
}

// Note de basse : dent de scie douce (6 harmoniques), attaque courte
inline std::function<float (double)> bassNote (double hz, double attack, double decay, double len, int harmonics = 6, double resoHz = 0.0)
{
    return [=] (double t) {
        double s = 0.0;
        for (int k = 1; k <= harmonics; ++k)
        {
            // résonance de filtre (basse acide) : les harmoniques près de resoHz, de plus en plus bas
            const double f = hz * k, rf = resoHz * std::exp (-t / 0.08);
            const double reso = resoHz > 0.0 ? 1.0 + 6.0 * std::exp (-std::pow ((f - rf) / 40.0, 2.0)) : 1.0;
            s += reso * std::sin (twoPi * f * t) / (k * (1.0 + 0.4 * k));
        }
        const double env = std::min (1.0, t / attack) * std::exp (-t / decay) * std::min (1.0, std::max (0.0, (len - t) / 0.004));
        return (float) (s * env * 1.3);
    };
}

inline std::function<float (double)> noiseHit (double decay, double hpHz, uint32_t seed)
{
    auto st = std::make_shared<std::pair<Rng, double>>();
    st->first.s = seed;
    const double a = std::exp (-twoPi * hpHz / sr);
    return [=] (double t) {
        const float n = st->first.next();
        // passe-haut simple : bruit moins sa version lissée
        st->second = a * st->second + (1.0 - a) * n;
        return (float) ((n - st->second) * std::exp (-t / decay));
    };
}

// Clap : bruit filtré en médium, 3 petites répétitions
inline std::function<float (double)> clap (uint32_t seed)
{
    auto n = noiseHit (0.05, 900.0, seed);
    return [=] (double t) {
        const double rep = (t < 0.01 ? 1.0 : (t < 0.02 ? 0.8 : 1.0));
        return (float) (n (t) * rep * (1.0 - 0.6 * std::exp (-t / 0.004)));
    };
}

// Enveloppe de sidechain : coupe au kick, revient en ~release secondes
inline double sidechain (const std::vector<double>& kicks, double t, double depth, double release)
{
    double since = 1.0e9;
    for (auto it = std::upper_bound (kicks.begin(), kicks.end(), t); it != kicks.begin();)
    {
        --it;
        since = t - *it;
        break;
    }
    if (since > 2.0)
        return 1.0;
    const double x = std::min (1.0, since / release);
    return 1.0 - depth * (1.0 - x * x * (3.0 - 2.0 * x));
}

// Réverbe simple (4 peignes en parallèle) : la queue remplit les trous entre les coups, comme un vrai mix
inline void reverb (std::vector<float>& a, double wet)
{
    if (wet <= 0.0)
        return;
    const int delays[4] = { 1557, 1617, 1491, 1422 };
    std::vector<float> out (a.size(), 0.0f);
    for (int d : delays)
    {
        std::vector<float> buf ((size_t) d * 2, 0.0f);
        float lp = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
        {
            const size_t idx = i % (size_t) (d * 2);
            const float y = i >= (size_t) (d * 2) ? buf[idx] : 0.0f;
            lp += 0.5f * (y - lp);
            buf[idx] = a[i] + 0.82f * lp;
            out[i] += y * 0.25f;
        }
    }
    for (size_t i = 0; i < a.size(); ++i)
        a[i] += (float) wet * out[i];
}

inline void master (std::vector<float>& a, double gainDb, double drive = 1.6)
{
    float peak = 1.0e-9f;
    for (float v : a)
        peak = std::max (peak, std::abs (v));
    const float pre = (float) drive / peak; // saturation, comme un master de club (drive fort = très compressé)
    const float post = (float) std::pow (10.0, gainDb / 20.0) * 0.95f / std::tanh ((float) drive);
    for (float& v : a)
        v = std::tanh (v * pre) * post;
}
} // namespace bench
