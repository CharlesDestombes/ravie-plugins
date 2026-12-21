// EngineTest : tests du moteur commun d'ETAU et LARYNX, sans plugin ni interface.
// Courbe de compression, limite de réduction, temps d'attaque et de retour, somme plate des trois bandes,
// coupures déplacées sans clic, volume égal et Différence. (L'A/B est celui du bandeau commun : il est testé
// avec le vrai bandeau dans EtauRender et LarynxRender.)

#include <ravie/dsp/CompareStage.h>
#include <ravie/dsp/Compressor.h>
#include <ravie/dsp/Svf.h>
#include <ravie/dsp/ThreeBandSplitter.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace ravie::dsp;

namespace
{
int failures = 0;
void check (bool ok, const std::string& what)
{
    failures += ok ? 0 : 1;
    std::printf ("%s  %s\n", what.c_str(), ok ? "OK" : "ECHEC");
}
std::string f (double v, int d = 2)
{
    char b[64];
    std::snprintf (b, sizeof (b), "%.*f", d, v);
    return b;
}
constexpr double twoPi = 6.283185307179586;

/** Amplitude (dB) d'une fréquence dans un signal. */
double tone (const std::vector<float>& x, double fs, double hz, size_t start)
{
    double s = 0, c = 0;
    // nombre entier de périodes
    const size_t len = (size_t) (std::floor ((double) (x.size() - start) * hz / fs) * fs / hz);
    for (size_t i = 0; i < len; ++i)
    {
        s += x[start + i] * std::sin (twoPi * hz * (double) i / fs);
        c += x[start + i] * std::cos (twoPi * hz * (double) i / fs);
    }
    return 20.0 * std::log10 (2.0 * std::sqrt (s * s + c * c) / (double) len + 1e-12);
}
} // namespace

int main()
{
    // 1. Courbe statique
    {
        const float r = Compressor::staticReduction (-6.0f, -20.0f, 4.0f, 24.0f), none = Compressor::staticReduction (-25.0f, -20.0f, 4.0f, 24.0f),
                    one = Compressor::staticReduction (0.0f, -60.0f, 1.0f, 24.0f), knee = Compressor::staticReduction (-20.0f, -20.0f, 4.0f, 24.0f, 12.0f);
        check (std::abs (r - 10.5f) < 1e-4f && none == 0.0f && one == 0.0f && std::abs (knee - 1.125f) < 1e-4f,
               "courbe : 14 dB au-dessus en 4:1 = " + f (r) + " dB, sous le seuil " + f (none) + ", ratio 1 " + f (one) + ", knee au seuil " + f (knee, 3));
    }
    // 2. La réduction ne dépasse jamais la limite, même avec des niveaux et réglages au hasard
    {
        Compressor c;
        c.prepare (48000.0);
        unsigned seed = 1;
        auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; };
        float worst = 0.0f;
        const float limit = 7.0f;
        for (int k = 0; k < 400; ++k)
        {
            c.setTimes (0.1f + 100.0f * rnd() * rnd(), 10.0f + 990.0f * rnd());
            const float lvl = -60.0f + 72.0f * rnd(), thr = -60.0f * rnd(), ratio = 1.0f + 19.0f * rnd();
            for (int i = 0; i < 500; ++i)
                worst = std::max (worst, c.process (Compressor::staticReduction (lvl, thr, ratio, limit)));
        }
        check (worst <= limit + 1e-4f && worst > 6.0f, "reduction max 7 dB : jamais plus de " + f (worst, 4) + " dB");
    }
    // 3. Temps d'attaque et de retour (90 % du chemin), à toutes les fréquences d'échantillonnage
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Compressor c;
        c.prepare (fs);
        c.setTimes (10.0f, 150.0f);
        int up = 0, down = 0;
        while (c.process (10.0f) < 9.0f)
            ++up;
        for (int i = 0; i < (int) fs; ++i)
            c.process (10.0f);
        while (c.process (0.0f) > 1.0f)
            ++down;
        const double a = up * 1000.0 / fs, r = down * 1000.0 / fs;
        check (std::abs (a - 10.0) < 0.5 && std::abs (r - 150.0) < 8.0, "temps a " + f (fs, 0) + " Hz : attaque " + f (a) + " ms (10), retour " + f (r) + " ms (150)");
    }
    // 4. Trois bandes : somme plate à 0,1 dB près de 20 Hz à 20 kHz, coupures par défaut et extrêmes
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        double worst = 0.0;
        for (auto [lo, hi] : { std::pair { 200.0f, 4000.0f }, { 40.0f, 500.0f }, { 3000.0f, 16000.0f }, { 2000.0f, 4000.0f }, { 2830.0f, 4000.0f } })
            for (double hz = 20.0; hz <= 20000.0; hz *= 1.26)
            {
                ThreeBandSplitter s;
                s.prepare (fs);
                s.setFrequencies (lo, hi);
                std::vector<float> out ((size_t) (fs * 0.4));
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const auto b = s.process (0, 0.5f * (float) std::sin (twoPi * hz * (double) i / fs));
                    out[i] = b[0] + b[1] + b[2];
                }
                worst = std::max (worst, std::abs (tone (out, fs, hz, out.size() / 4) + 6.0206));
            }
        check (worst < 0.1, "somme des bandes a " + f (fs, 0) + " Hz : ecart max " + f (worst, 4) + " dB");
    }
    // 5. Poids théoriques des bandes = mesure
    {
        double worst = 0.0;
        for (double hz : { 100.0, 1500.0, 2000.0, 2828.0, 4000.0, 5000.0 }) // au-dessus, la bilinéaire resserre un peu le filtre
        {
            ThreeBandSplitter s;
            s.prepare (96000.0);
            s.setFrequencies (2000.0f, 4000.0f);
            std::vector<float> mid (48000);
            for (size_t i = 0; i < mid.size(); ++i)
                mid[i] = s.process (0, (float) std::sin (twoPi * hz * (double) i / 96000.0))[1];
            const double w = 20.0 * std::log10 (ThreeBandSplitter::weightsAt ((float) hz, 2000.0f, 4000.0f)[1]);
            worst = std::max (worst, std::abs (tone (mid, 96000.0, hz, 9600) - w));
        }
        check (worst < 0.3, "bande des mediums : mesure et theorie d'accord a " + f (worst, 3) + " dB");
    }
    // 6. Coupures balayées à toute vitesse : la somme reste sans clic (dérivée seconde comparable au signal fixe)
    {
        auto roughness = [] (bool move)
        {
            ThreeBandSplitter s;
            s.prepare (48000.0);
            float p1 = 0, p2 = 0, worst = 0;
            for (int i = 0; i < 48000; ++i)
            {
                const float t = move ? 0.5f - 0.5f * (float) std::cos (twoPi * 4.0 * i / 48000.0) : 0.3f;
                const float lo = 40.0f * std::pow (50.0f, t);
                s.setFrequencies (lo, lo * 2.0f);
                const auto b = s.process (0, 0.5f * (float) std::sin (twoPi * 110.0 * i / 48000.0));
                const float y = b[0] + b[1] + b[2];
                if (i > 4800)
                    worst = std::max (worst, std::abs (y - 2.0f * p1 + p2));
                p2 = p1;
                p1 = y;
            }
            return worst;
        };
        const float still = roughness (false), moving = roughness (true);
        // Balayer le passe-tout décale un peu la hauteur (x1,5 environ) ; un clic donnerait x10 et plus.
        check (moving < still * 2.5f, "coupures balayees 4 fois par seconde : rugosite x" + f (moving / still));
    }
    // 7. Volume égal : le son d'origine ressort au volume perçu du son traité, à 1 dB près
    {
        for (float g : { 0.25f, 1.0f, 3.0f })
        {
            CompareStage cs;
            cs.prepare (48000.0, false, false);
            KWeightingFilter ka, kb;
            ka.prepare (48000.0);
            kb.prepare (48000.0);
            double ea = 0, eb = 0;
            unsigned seed = 7;
            float lp = 0;
            for (int i = 0; i < 48000 * 6; ++i)
            {
                seed = seed * 1664525u + 1013904223u;
                const float n = (float) (int) seed / 2147483648.0f;
                lp += (n - lp) * 0.1f;
                const float env = 0.5f + 0.5f * (float) std::sin (twoPi * 1.7 * i / 48000.0);
                const float x = lp * env;
                const bool byp = i >= 48000 * 3;
                cs.setModes (byp, false, false);
                float l = x * g, r = x * g;
                const float wet = l;
                cs.process (x, x, x, x, 1.0f, l, r);
                const double a = ka.process (wet), b = kb.process (l);
                if (i > 48000 * 4)
                {
                    ea += a * a;
                    eb += b * b;
                }
            }
            const double d = 10.0 * std::log10 (eb / ea);
            check (std::abs (d) < 1.0, "bypass a volume egal, traitement a " + f (20 * std::log10 (g), 1) + " dB : ecart " + f (d) + " dB");
        }
    }
    // 8. Différence : silence si rien ne change, sinon exactement ce qui a été retiré
    {
        CompareStage cs;
        cs.prepare (48000.0, false, true);
        cs.setModes (false, true, false);
        float same = 0.0f, err = 0.0f;
        for (int i = 0; i < 4800; ++i)
        {
            const float x = 0.5f * (float) std::sin (twoPi * 440.0 * i / 48000.0);
            float l = x, r = 0.7f * x;
            cs.process (x, x, x, x, 1.0f, l, r);
            same = std::max (same, std::abs (l));
            err = std::max (err, std::abs (r - 0.3f * x));
        }
        check (same == 0.0f && err < 1e-6f, "difference : silence si rien ne change (" + f (same, 8) + "), sinon la part retiree (ecart " + f (err, 8) + ")");
    }
    // 9. Entrée et sortie de Différence / Bypass en fondu : pas de saut d'un échantillon à l'autre
    {
        CompareStage cs;
        cs.prepare (48000.0, false, false);
        float prev = 0.0f, worst = 0.0f;
        for (int i = 0; i < 48000; ++i)
        {
            const float x = 0.5f * (float) std::sin (twoPi * 60.0 * i / 48000.0);
            cs.setModes ((i / 6000) % 2 == 1, (i / 9000) % 2 == 1, false);
            float l = 0.4f * x, r = 0.4f * x;
            cs.process (x, x, x, x, 1.0f, l, r);
            worst = std::max (worst, std::abs (l - prev));
            prev = l;
        }
        check (worst < 0.01f, "bascule Difference / Bypass : saut max " + f (worst, 4) + " entre deux echantillons");
    }
    // 10. Crête affichée : même descente quelle que soit la taille des blocs
    {
        PeakMeter a, b;
        a.prepare (48000.0);
        b.prepare (48000.0);
        a.push (1.0f, 1);
        b.push (1.0f, 1);
        for (int i = 0; i < 48000 / 64; ++i)
            a.push (0.0f, 64);
        for (int i = 0; i < 48; ++i)
            b.push (0.0f, 1000);
        const float da = gainToDb (a.get()), dbb = gainToDb (b.get());
        check (std::abs (da + 26.0f) < 0.5f && std::abs (da - dbb) < 0.1f, "niveau affiche : " + f (da) + " / " + f (dbb) + " dB apres 1 s");
    }
    std::printf (failures == 0 ? "Tous les tests passent\n" : "%d ECHECS\n", failures);
    return failures;
}
