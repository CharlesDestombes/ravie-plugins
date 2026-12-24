#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <ravie/dsp/Random.h>

#include "Slices.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

/*
    Sons intégrés de STAB, fabriqués par synthèse au chargement du plugin (aucun sample copié) :
    orgue house, accord rave, piano, cuivres, orch hit, accord dub et trois voix (« HEY », « OH », « YEAH »).
    Tous sont joués à la hauteur do (C3 = note 60 par défaut).
*/
namespace stab
{
struct Sample
{
    juce::AudioBuffer<float> data; // 2 canaux
    double sampleRate = 48000.0;
    juce::String name;
    std::vector<Hit> hits; // coups détectés au chargement (SLICE HITS)
    int length() const noexcept { return data.getNumSamples(); }
};
using SamplePtr = std::shared_ptr<const Sample>;

enum SourceId
{
    organ = 0,
    raveChord,
    piano,
    brass,
    orchHit,
    dubChord,
    voxHey,
    voxOh,
    voxYeah,
    user,
    numSources
};

inline const juce::StringArray& sourceNames()
{
    static const juce::StringArray names { "ORGAN", "RAVE CHORD", "PIANO", "BRASS", "ORCH HIT", "DUB CHORD", "VOX HEY", "VOX OH", "VOX YEAH", "USER WAV" };
    return names;
}

namespace detail
{
constexpr double fs = 48000.0;
constexpr double twoPi = 6.283185307179586;
inline double midiHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

/** Dent de scie à bande limitée (polyBLEP). */
struct Saw
{
    double phase = 0.0, inc = 0.0;
    float next()
    {
        phase += inc;
        if (phase >= 1.0)
            phase -= 1.0;
        float v = (float) (2.0 * phase - 1.0);
        auto blep = [] (double t, double dt) -> double
        {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
            return 0.0;
        };
        v -= (float) blep (phase, inc);
        return v;
    }
};

/** Filtre d'état variable (Chamberlin, version stable de Simper) en passe-bas / passe-bande. */
struct Svf
{
    double ic1 = 0.0, ic2 = 0.0, g = 0.1, k = 1.0;
    void set (double hz, double q)
    {
        g = std::tan (3.141592653589793 * std::min (hz, fs * 0.45) / fs);
        k = 1.0 / q;
    }
    void process (double x, double& lp, double& bp)
    {
        const double a1 = 1.0 / (1.0 + g * (g + k));
        const double v1 = a1 * (ic1 + g * (x - ic2));
        const double v2 = ic2 + g * v1;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        lp = v2;
        bp = v1;
    }
};

inline std::shared_ptr<Sample> make (const juce::String& name, double seconds)
{
    auto s = std::make_shared<Sample>();
    s->name = name;
    s->sampleRate = fs;
    s->data.setSize (2, (int) (seconds * fs));
    s->data.clear();
    return s;
}

inline void normalise (Sample& s, float target = 0.89f)
{
    const float peak = s.data.getMagnitude (0, s.data.getNumSamples());
    if (peak > 1.0e-6f)
        s.data.applyGain (target / peak);
}

/** Pile de dents de scie désaccordées (accords) passée dans un passe-bas à enveloppe. */
inline std::shared_ptr<Sample> sawChord (const juce::String& name, std::vector<int> notes, double seconds, double cutStart, double cutEnd,
                                         double cutDecay, double ampDecay, double detuneCents, int seed)
{
    auto s = make (name, seconds);
    ravie::dsp::FastRandom rng ((uint32_t) seed);
    struct Osc { Saw saw; float pan; };
    std::vector<Osc> oscs;
    for (int n : notes)
        for (int d = 0; d < 3; ++d)
        {
            Osc o;
            const double cents = (d - 1) * detuneCents;
            o.saw.inc = midiHz (n) * std::pow (2.0, cents / 1200.0) / fs;
            o.saw.phase = rng.next01();
            o.pan = d == 0 ? -0.6f : (d == 2 ? 0.6f : 0.0f);
            oscs.push_back (o);
        }
    Svf fl, fr;
    const float norm = 1.0f / std::sqrt ((float) oscs.size());
    for (int i = 0; i < s->length(); ++i)
    {
        const double t = i / fs;
        const double cut = cutEnd + (cutStart - cutEnd) * std::exp (-t / cutDecay);
        fl.set (cut, 0.9);
        fr.set (cut, 0.9);
        float l = 0.0f, r = 0.0f;
        for (auto& o : oscs)
        {
            const float v = o.saw.next() * norm;
            l += v * (1.0f - o.pan) * 0.5f;
            r += v * (1.0f + o.pan) * 0.5f;
        }
        double lp, bp, lp2, bp2;
        fl.process (l, lp, bp);
        fr.process (r, lp2, bp2);
        const double env = std::min (1.0, t / 0.002) * std::exp (-t / ampDecay) * std::min (1.0, (seconds - t) / 0.02);
        s->data.setSample (0, i, (float) (lp * env));
        s->data.setSample (1, i, (float) (lp2 * env));
    }
    normalise (*s);
    return s;
}

/** Voix synthétique : impulsions glottales filtrées par 3 formants qui glissent d'une voyelle à l'autre. */
inline std::shared_ptr<Sample> vox (const juce::String& name, double seconds, double pitchStart, double pitchEnd,
                                    std::array<double, 3> fA, std::array<double, 3> fB, double glideStart, double glideTime, int seed)
{
    auto s = make (name, seconds);
    ravie::dsp::FastRandom rng ((uint32_t) seed);
    std::array<Svf, 3> formants;
    const double gains[] = { 1.0, 0.6, 0.35 };
    const double bw[] = { 80.0, 110.0, 160.0 };
    double phase = 0.0;
    for (int i = 0; i < s->length(); ++i)
    {
        const double t = i / fs;
        const double u = std::clamp ((t - glideStart) / glideTime, 0.0, 1.0);
        const double sm = u * u * (3.0 - 2.0 * u);
        const double pitch = (pitchStart + (pitchEnd - pitchStart) * std::min (1.0, t / seconds)) * (1.0 + 0.006 * std::sin (twoPi * 5.5 * t));
        phase += pitch / fs;
        // Source : dent de scie adoucie (glotte) + souffle
        const double glottal = std::pow (1.0 - (phase - std::floor (phase)), 3.0) - 0.25;
        const double breath = 0.08 * rng.nextBipolar();
        // Attaque « h » : du souffle seul pendant les 25 premières ms
        const double hMix = std::clamp (t / 0.025, 0.0, 1.0);
        const double src = glottal * hMix + breath * (1.5 - hMix);
        double out = 0.0;
        for (int f = 0; f < 3; ++f)
        {
            const double hz = fA[(size_t) f] + (fB[(size_t) f] - fA[(size_t) f]) * sm;
            formants[(size_t) f].set (hz, hz / bw[f]);
            double lp, bp;
            formants[(size_t) f].process (src, lp, bp);
            out += bp * gains[f];
        }
        const double env = std::min (1.0, t / 0.01) * std::min (1.0, (seconds - t) / 0.12);
        const float v = (float) (out * env);
        s->data.setSample (0, i, v);
        s->data.setSample (1, i, v);
    }
    normalise (*s);
    return s;
}
} // namespace detail

/** Fabrique le son intégré demandé (à la hauteur C3). */
inline SamplePtr makeBuiltIn (int id)
{
    using namespace detail;
    switch (id)
    {
        case organ:
        {
            // Orgue house façon M1 : partiels 1, 2, 3, 4, 6, 8 avec clic d'attaque et déclin rapide
            auto s = make ("ORGAN", 1.2);
            const double f0 = midiHz (60);
            const double partials[][2] = { { 1, 1.0 }, { 2, 0.75 }, { 3, 0.45 }, { 4, 0.5 }, { 6, 0.25 }, { 8, 0.3 }, { 10, 0.08 } };
            ravie::dsp::FastRandom rng (11);
            for (int i = 0; i < s->length(); ++i)
            {
                const double t = i / fs;
                double v = 0.0;
                for (auto& p : partials)
                    v += p[1] * std::sin (twoPi * f0 * p[0] * t * (1.0 + 0.0007 * p[0])) * std::exp (-t * (1.5 + p[0] * 0.9));
                const double click = 0.3 * rng.nextBipolar() * std::exp (-t * 400.0);
                const double env = std::min (1.0, t / 0.001) * std::min (1.0, (1.2 - t) / 0.05);
                const float o = (float) ((v + click) * env);
                s->data.setSample (0, i, o);
                s->data.setSample (1, i, o);
            }
            normalise (*s);
            return s;
        }
        case raveChord: return sawChord ("RAVE CHORD", { 48, 60, 63, 67, 70 }, 1.2, 9000.0, 700.0, 0.12, 0.45, 14.0, 21);
        case piano:
        {
            // Piano « house 92 » en FM : porteuse + modulateur dont l'indice retombe vite, deux cordes légèrement fausses
            auto s = make ("PIANO", 1.6);
            for (int i = 0; i < s->length(); ++i)
            {
                const double t = i / fs;
                double l = 0.0, r = 0.0;
                for (int note : { 60, 64, 67, 72 })
                {
                    const double f = midiHz (note);
                    const double index = 2.2 * std::exp (-t * 5.0) + 0.3;
                    const double m = std::sin (twoPi * f * 1.0 * t);
                    const double a = std::sin (twoPi * f * t + index * m) * std::exp (-t * 2.2);
                    const double b = std::sin (twoPi * f * 1.0013 * t + index * m) * std::exp (-t * 2.6);
                    l += a * 0.6 + b * 0.4;
                    r += a * 0.4 + b * 0.6;
                }
                const double env = std::min (1.0, t / 0.002) * std::min (1.0, (1.6 - t) / 0.05);
                s->data.setSample (0, i, (float) (l * env));
                s->data.setSample (1, i, (float) (r * env));
            }
            normalise (*s);
            return s;
        }
        case brass: return sawChord ("BRASS", { 48, 55, 60, 64 }, 0.9, 1200.0, 5000.0, 0.05, 0.5, 6.0, 31);
        case orchHit:
        {
            // Orch hit : accord large de dents de scie + bruit de timbale + grave, le tout très court
            auto s = sawChord ("ORCH HIT", { 36, 48, 55, 60, 64, 67, 72 }, 1.0, 12000.0, 1500.0, 0.08, 0.22, 10.0, 41);
            ravie::dsp::FastRandom rng (43);
            Svf body;
            body.set (180.0, 2.0);
            for (int i = 0; i < s->length(); ++i)
            {
                const double t = i / fs;
                double lp, bp;
                body.process (rng.nextBipolar(), lp, bp);
                const double boom = 0.9 * std::sin (twoPi * 65.4 * t) * std::exp (-t * 9.0) + 0.6 * bp * std::exp (-t * 14.0);
                for (int c = 0; c < 2; ++c)
                    s->data.addSample (c, i, (float) boom);
            }
            normalise (*s);
            return s;
        }
        case dubChord: return sawChord ("DUB CHORD", { 48, 55, 58, 62, 65 }, 1.0, 2400.0, 400.0, 0.2, 0.35, 8.0, 51);
        case voxHey: return vox ("VOX HEY", 0.55, 230.0, 205.0, { 550.0, 1770.0, 2490.0 }, { 400.0, 2100.0, 2700.0 }, 0.18, 0.2, 61);
        case voxOh: return vox ("VOX OH", 0.7, 200.0, 185.0, { 570.0, 840.0, 2410.0 }, { 450.0, 750.0, 2400.0 }, 0.25, 0.3, 71);
        case voxYeah: return vox ("VOX YEAH", 0.75, 215.0, 175.0, { 290.0, 2250.0, 2900.0 }, { 730.0, 1150.0, 2450.0 }, 0.08, 0.25, 81);
        default: return {};
    }
}
} // namespace stab
