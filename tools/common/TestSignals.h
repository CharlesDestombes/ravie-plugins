#pragma once

// Signaux de test d'EtauRender et LarynxRender : kick, instru chargée, voix de synthèse, et mesures communes.

#include "RenderCommon.h"

#include <ravie/dsp/LevelMeter.h>
#include <ravie/dsp/Random.h>
#include <ravie/dsp/Svf.h>

namespace rendertool
{
using Buffer = juce::AudioBuffer<float>;
constexpr double tau = 2.0 * juce::MathConstants<double>::pi;

inline Buffer silence (int len)
{
    Buffer b (2, len);
    b.clear();
    return b;
}

inline Buffer sum (const Buffer& a, const Buffer& b)
{
    Buffer r (a);
    for (int c = 0; c < r.getNumChannels(); ++c)
        r.addFrom (c, 0, b, c, 0, juce::jmin (a.getNumSamples(), b.getNumSamples()));
    return r;
}

/** Kick sur chaque temps. */
inline Buffer makeKicks (double sr, double bpm, int len, float amp = 0.9f)
{
    auto b = silence (len);
    const double beat = 60.0 / bpm * sr;
    for (int k = 0; k * beat < len; ++k)
    {
        double ph = 0.0;
        for (int i = 0; i < (int) (0.25 * sr) && (int) (k * beat) + i < len; ++i)
        {
            const double t = i / sr;
            ph += (50.0 + 150.0 * std::exp (-t * 30.0)) / sr;
            const float v = amp * (float) (std::tanh (2.0 * std::sin (tau * ph)) * std::exp (-t * 9.0) * std::min (1.0, t / 0.001));
            for (int c = 0; c < 2; ++c)
                b.setSample (c, (int) (k * beat) + i, v);
        }
    }
    return b;
}

/** Instru : basse, nappe d'accords en scie, ligne acid et charleys. Occupe tout le spectre. */
inline Buffer makeInstrumental (double sr, double bpm, int len)
{
    auto b = silence (len);
    const int bar = (int) (240.0 / bpm * sr), step = (int) (15.0 / bpm * sr);
    const double bass[] = { 55.0, 43.65, 65.41, 49.0 };
    const double chords[4][3] = { { 440.0, 523.26, 659.26 }, { 349.22, 440.0, 523.26 }, { 523.26, 659.26, 784.0 }, { 392.0, 493.88, 587.32 } };
    double bp = 0.0, ap = 0.0, pp[3][2] = {};
    ravie::dsp::FastRandom rng (3);
    ravie::dsp::Svf acid, hat[2], lp;
    lp.set (sr, 700.0, 0.7);
    for (auto& h : hat)
        h.set (sr, 8000.0, 0.7);
    for (int i = 0; i < len; ++i)
    {
        const int k = (i / bar) % 4, st = i / step;
        const double inStep = (i % step) / (double) step;
        bp += bass[k] / sr;
        ap += bass[k] * ((st * 7) % 5 == 0 ? 4.0 : 2.0) / sr;
        bp -= std::floor (bp);
        ap -= std::floor (ap);
        if (i % 16 == 0)
            acid.set (sr, 400.0 + 2600.0 * (0.5 - 0.5 * std::cos (tau * i / (2.0 * bar))) * std::exp (-inStep * 2.0) + 300.0, 7.0);
        const float a = 0.10f * acid.process ((float) (2.0 * ap - 1.0)).low * (float) std::exp (-inStep * 1.5);
        const float base = 0.30f * lp.process ((float) (2.0 * bp - 1.0)).low;
        const float env = (float) std::exp (-inStep * 10.0) * (st % 2 == 1 ? 1.0f : 0.35f);
        for (int c = 0; c < 2; ++c)
        {
            float v = base + a + 0.12f * env * hat[c].process (rng.nextBipolar()).high;
            for (int n = 0; n < 3; ++n)
            {
                pp[n][c] += chords[k][n] * (c == 0 ? 0.997 : 1.003) / sr;
                pp[n][c] -= std::floor (pp[n][c]);
                v += 0.05f * (float) (2.0 * pp[n][c] - 1.0);
            }
            b.setSample (c, i, v);
        }
    }
    return b;
}

/**
    Voix de synthèse : impulsions glottales dans trois formants, syllabes de force variable et « s » entre
    les mots. Phrases de `phrase` secondes, puis `pause` secondes de silence.
*/
inline Buffer makeVoice (double sr, int len, float amp = 0.35f, double phrase = 2.0, double pause = 1.0)
{
    auto b = silence (len);
    ravie::dsp::FastRandom rng (11);
    ravie::dsp::Svf f1, f2, f3, ess;
    ess.set (sr, 6800.0, 1.2);
    const double vowels[5][2] = { { 730, 1090 }, { 530, 1840 }, { 270, 2290 }, { 570, 840 }, { 300, 870 } };
    double ph = 0.0;
    float tilt = 0.0f;
    int lastSyl = -1;
    float strength = 1.0f;
    for (int i = 0; i < len; ++i)
    {
        const double t = i / sr, inPhrase = std::fmod (t, phrase + pause);
        const int syl = (int) (t / 0.22);
        const double u = std::fmod (t, 0.22) / 0.22;
        if (syl != lastSyl)
        {
            lastSyl = syl;
            strength = 0.45f + 0.55f * rng.next01();
            f1.set (sr, vowels[syl % 5][0], 6.0);
            f2.set (sr, vowels[syl % 5][1], 9.0);
            f3.set (sr, 2700.0, 9.0);
        }
        ph += (140.0 + 25.0 * std::sin (tau * 0.4 * t) + 4.0 * std::sin (tau * 5.0 * t)) / sr;
        ph -= std::floor (ph);
        const float saw = (float) (1.0 - 2.0 * ph);
        tilt += (saw - tilt) * 0.12f;
        const float voiced = 0.9f * f1.process (tilt).band + 0.7f * f2.process (saw).band * 0.6f + 0.5f * f3.process (saw).band * 0.5f + 0.25f * tilt;
        const float s = 0.8f * ess.process (rng.nextBipolar()).band;
        const float env = u < 0.72 ? (float) std::min ({ 1.0, u / 0.12, (0.72 - u) / 0.12 }) : 0.0f;
        const float sEnv = syl % 3 == 1 && u >= 0.72 ? (float) std::sin (juce::MathConstants<double>::pi * (u - 0.72) / 0.28) : 0.0f;
        const float gate = inPhrase < phrase ? (float) std::min ({ 1.0, inPhrase / 0.02, (phrase - inPhrase) / 0.02 }) : 0.0f;
        const float v = amp * gate * (voiced * env * strength + s * sEnv);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

/** Volume perçu (LUFS sans porte) d'un passage. */
inline float loudness (const Buffer& b, double sr, int start, int len)
{
    double e = 0.0;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        ravie::dsp::KWeightingFilter k;
        k.prepare (sr);
        for (int i = juce::jmax (0, start - (int) (0.2 * sr)); i < juce::jmin (b.getNumSamples(), start + len); ++i)
        {
            const double v = k.process (b.getSample (c, i));
            if (i >= start)
                e += v * v;
        }
    }
    return (float) (10.0 * std::log10 (e / juce::jmax (1, len) + 1.0e-15) - 0.691);
}

/** Plus grande cassure de pente d'un signal : un clic la fait bondir, un fondu non. */
inline float roughness (const Buffer& b, int start, int len, int ch = 0)
{
    float worst = 0.0f;
    const float* x = b.getReadPointer (ch);
    for (int i = juce::jmax (2, start); i < juce::jmin (b.getNumSamples(), start + len); ++i)
        worst = juce::jmax (worst, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
    return worst;
}

inline float maxDiff (const Buffer& a, const Buffer& b, int offset = 0)
{
    float d = 0.0f;
    for (int c = 0; c < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++c)
        for (int i = 0; i + offset < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i)
            d = juce::jmax (d, std::abs (a.getSample (c, i) - b.getSample (c, i + offset)));
    return d;
}

/** Cherche un bouton par son texte dans un éditeur (test du bandeau A/B). */
inline juce::Button* findButton (juce::Component& root, const juce::String& text)
{
    for (auto* child : root.getChildren())
    {
        if (auto* b = dynamic_cast<juce::Button*> (child))
            if (b->getButtonText() == text)
                return b;
        if (auto* found = findButton (*child, text))
            return found;
    }
    return nullptr;
}

/** Fait tourner la boucle de messages (clics, minuteries). */
inline void pump (int ms = 60) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
} // namespace rendertool
