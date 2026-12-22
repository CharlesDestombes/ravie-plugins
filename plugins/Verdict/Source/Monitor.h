#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <ravie/dsp/Biquad.h>

#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace verdict
{
struct SystemInfo
{
    const char* name;
    const char* simulates;
    const char* reveals;
    const char* focus; // la phrase "sur quoi te concentrer" affichee pour le systeme choisi
};

/** Les systèmes d'écoute simulés (index 0 = aucun). */
inline const std::array<SystemInfo, 9>& systems()
{
    static const std::array<SystemInfo, 9> s { {
        { "OFF", "Ecoute normale", "", "Ton mix tel quel. Choisis un systeme : chaque case te dit sur quoi te concentrer en l'ecoutant." },
        { "TELEPHONE", "Mono, plus rien sous ~300 Hz, resonances, petit ampli qui sature",
          "Ton kick et ta basse s'entendent-ils encore ? (leurs harmoniques)",
          "Concentre-toi sur le kick et la basse : s'ils disparaissent, ajoute-leur des harmoniques (saturation, distorsion) au-dessus de 300 Hz." },
        { "LAPTOP", "Grave leger, mediums en avant, stereo etroite", "L'equilibre des mediums",
          "Concentre-toi sur les mediums : lead, snare et voix doivent rester lisibles ; si tout se melange en une bouillie, creuse un element pour l'autre." },
        { "ECOUTEURS", "Grave gonfle, aigus adoucis", "Les basses qui debordent",
          "Concentre-toi sur le grave : s'il gonfle au point de masquer le kick, ta basse est trop forte vers 60-150 Hz." },
        { "VOITURE", "Grave amplifie par l'habitacle, creux vers 150 Hz", "Le sub qui sature ou qui bave",
          "Concentre-toi sur le sub : s'il bave ou fait trembler le reste, coupe sous 30 Hz et calme 40-60 Hz ; le kick doit garder son impact." },
        { "BLUETOOTH", "Mono, grave compresse, limiteur", "La saturation desagreable",
          "Concentre-toi sur la saturation : si le mix gresille ou pompe, il y a trop de sub ou de crete ; allege le grave avant le limiteur." },
        { "SONO CLUB", "Sub tres etendu, grave en mono, salle", "La translation du low-end : le vrai test hardcore",
          "Concentre-toi sur le duo kick / basse : ils doivent cogner ensemble sans se masquer, et rester solides en mono." },
        { "CUBE", "Mediums seuls (type Auratone), mono", "La voix et le lead",
          "Concentre-toi sur le lead et la voix : ils doivent rester devant et intelligibles avec seulement les mediums." },
        { "FAIBLE VOLUME", "Courbes de sensibilite de l'oreille a bas niveau", "Le mix tient-il a bas volume ?",
          "Concentre-toi sur l'equilibre : kick, lead et voix doivent encore s'entendre ; ce qui disparait est trop bas ou masque." },
    } };
    return s;
}

struct SoloBand { const char* name; float lo, hi; };
inline const std::array<SoloBand, 9>& soloBands()
{
    static const std::array<SoloBand, 9> b { { { "OFF", 0, 0 },
                                               { "SUB 20-60", 20, 60 },
                                               { "KICK/BASS 30-80", 30, 80 },
                                               { "BASS 60-150", 60, 150 },
                                               { "LOW-MID 150-500", 150, 500 },
                                               { "MID 500-2K", 500, 2000 },
                                               { "HI-MID 2-5K", 2000, 5000 },
                                               { "HIGH 5-10K", 5000, 10000 },
                                               { "AIR 10-20K", 10000, 20000 } } };
    return b;
}

/**
    Chaîne d'écoute : mono éventuel → simulation de système → solo de bande.
    Toujours appliquée à l'écoute seulement (le processeur la coupe pendant un export).
*/
class Monitor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        reverb.setSampleRate (sampleRate);
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.45f;
        rp.damping = 0.6f;
        // juce::Reverb multiplie le son direct par 2 et l'effet par 3 : 0.5 = son direct inchangé
        rp.wetLevel = 0.06f;
        rp.dryLevel = 0.5f;
        rp.width = 0.8f;
        reverb.setParameters (rp);
        // Capacité réservée d'avance : changer de système depuis le thread audio n'alloue pas
        for (auto& v : chain.filters) v.reserve (16);
        for (auto& v : solo) v.reserve (8);
        currentSystem = currentSolo = -1;
    }

    void configure (int system, int soloIndex)
    {
        if (system != currentSystem)
            setupSystem (system);
        if (soloIndex != currentSolo)
            setupSolo (soloIndex);
    }

    void process (float& l, float& r, bool mono) noexcept
    {
        if (mono)
            l = r = 0.5f * (l + r);

        if (currentSystem > 0)
            processSystem (l, r);

        if (currentSolo > 0)
            for (int ch = 0; ch < 2; ++ch)
            {
                float& x = ch == 0 ? l : r;
                for (auto& f : solo[(size_t) ch])
                    x = f.process (x);
            }
    }

private:
    struct Chain
    {
        std::array<std::vector<ravie::dsp::Biquad>, 2> filters;
        bool mono = false, monoLows = false, compress = false, room = false;
        float drive = 0.0f, gain = 1.0f, width = 1.0f;
    };

    void add (std::function<void (ravie::dsp::Biquad&)> setup)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            ravie::dsp::Biquad b;
            setup (b);
            chain.filters[(size_t) ch].push_back (b);
        }
    }

    void setupSystem (int system)
    {
        currentSystem = system;
        for (auto& v : chain.filters)
            v.clear();
        chain.mono = chain.monoLows = chain.compress = chain.room = false;
        chain.drive = 0.0f;
        chain.gain = chain.width = 1.0f;
        compEnv = 0.0f;
        lowL.reset();
        lowR.reset();
        auto hp = [this] (double f, double q) { add ([this, f, q] (auto& b) { b.setHighpass (fs, f, q); }); };
        auto lp = [this] (double f, double q) { add ([this, f, q] (auto& b) { b.setLowpass (fs, f, q); }); };
        auto pk = [this] (double f, double q, double g) { add ([this, f, q, g] (auto& b) { b.setPeak (fs, f, q, g); }); };

        // chain.gain laisse de la marge aux bosses des filtres et aux crêtes qu'ils créent : un mix
        // calé à 0 dBFS (kicks écrêtés compris) ressort sous 0 dBFS, seule la couleur change.
        switch (system)
        {
            case 1: // téléphone
                chain.mono = true;
                hp (320, 0.7); hp (320, 0.7); lp (8000, 0.7);
                pk (1500, 1.4, 6); pk (3500, 2.0, 4); pk (700, 3.0, 3);
                chain.drive = 2.5f; chain.gain = 0.5f;
                break;
            case 2: // laptop
                hp (170, 0.8); hp (170, 0.6); pk (900, 0.8, 3); pk (2500, 1.5, 2); lp (15000, 0.7);
                chain.width = 0.35f; chain.gain = 0.34f;
                break;
            case 3: // écouteurs grand public
                pk (70, 0.7, 7); pk (150, 0.9, 3); pk (3000, 1.2, 2); lp (9000, 0.6);
                chain.gain = 0.35f;
                break;
            case 4: // voiture
                pk (50, 0.8, 9); pk (150, 1.4, -4); pk (400, 1.0, 1.5); lp (10000, 0.6);
                chain.drive = 1.2f; chain.gain = 0.55f;
                break;
            case 5: // enceinte bluetooth
                chain.mono = true;
                hp (75, 0.9); hp (75, 0.7); pk (120, 0.9, 6); pk (2500, 1.2, 2); lp (13000, 0.7);
                chain.compress = true; chain.drive = 1.6f; chain.gain = 0.7f;
                break;
            case 6: // sono de club
                hp (24, 0.7); pk (45, 0.8, 6); pk (2500, 0.8, -1.5); pk (11000, 0.7, -3);
                chain.monoLows = true; chain.room = true; chain.gain = 0.41f;
                reverb.reset();
                lowL.setLowpass (fs, 120.0, 0.707); lowR.setLowpass (fs, 120.0, 0.707);
                break;
            case 7: // cube type Auratone
                chain.mono = true;
                hp (190, 0.7); hp (190, 0.7); lp (5500, 0.7); lp (6500, 0.7); pk (1000, 0.9, 3);
                chain.gain = 0.4f;
                break;
            case 8: // faible volume (sensibilité de l'oreille, ISO 226 simplifiée)
                pk (50, 0.6, -14); pk (120, 0.7, -7); pk (3500, 1.0, 3); pk (12000, 0.7, -4);
                chain.gain = 0.12f; // environ -18 dB
                break;
            default: break;
        }
    }

    void setupSolo (int index)
    {
        currentSolo = index;
        for (auto& v : solo)
            v.clear();
        if (index <= 0)
            return;
        const auto& b = soloBands()[(size_t) index];
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < 2; ++k) // Linkwitz-Riley 4e ordre de chaque côté
            {
                ravie::dsp::Biquad h, l;
                h.setHighpass (fs, b.lo, 0.7071);
                l.setLowpass (fs, b.hi, 0.7071);
                solo[(size_t) ch].push_back (h);
                solo[(size_t) ch].push_back (l);
            }
    }

    void processSystem (float& l, float& r) noexcept
    {
        if (chain.mono)
            l = r = 0.5f * (l + r);
        if (chain.width < 1.0f)
        {
            const float m = 0.5f * (l + r), s = 0.5f * (l - r) * chain.width;
            l = m + s;
            r = m - s;
        }
        if (chain.monoLows)
        {
            // Grave en mono (sous 120 Hz), comme sur la plupart des systèmes de club
            const float ll = lowL.process (l), lr = lowR.process (r);
            const float m = 0.5f * (ll + lr);
            l = l - ll + m;
            r = r - lr + m;
        }
        for (auto& f : chain.filters[0]) l = f.process (l);
        for (auto& f : chain.filters[1]) r = f.process (r);

        if (chain.compress)
        {
            const float peak = std::max (std::abs (l), std::abs (r));
            compEnv = peak > compEnv ? peak + (compEnv - peak) * 0.9f : compEnv * 0.9995f;
            const float threshold = 0.25f;
            if (compEnv > threshold)
            {
                const float g = std::pow (threshold / compEnv, 0.75f); // ratio 4:1
                l *= g;
                r *= g;
            }
        }
        if (chain.drive > 0.0f)
        {
            l = std::tanh (l * chain.drive) / chain.drive;
            r = std::tanh (r * chain.drive) / chain.drive;
        }
        if (chain.room)
            reverb.processStereo (&l, &r, 1);
        l *= chain.gain;
        r *= chain.gain;
    }

    double fs = 48000.0;
    Chain chain;
    std::array<std::vector<ravie::dsp::Biquad>, 2> solo;
    ravie::dsp::Biquad lowL, lowR;
    juce::Reverb reverb;
    float compEnv = 0.0f;
    int currentSystem = -1, currentSolo = -1;
};
} // namespace verdict
