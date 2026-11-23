#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "Loudness.h"

#include <array>
#include <cmath>
#include <vector>

namespace verdict
{
constexpr int numThirds = 31;   // tiers d'octave 20 Hz .. 20 kHz
constexpr int numBands = 6;     // sub, basses, bas-médiums, médiums, hauts-médiums, aigus
constexpr int numDisplayBins = 240;
constexpr int fftOrder = 13;    // 8192 points
constexpr int fftSize = 1 << fftOrder;

inline const std::array<float, numThirds>& thirdCentres()
{
    static const std::array<float, numThirds> c { 20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630,
                                                  800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
    return c;
}

struct BandDef { const char* name; const char* shortName; float lo, hi; };
inline const std::array<BandDef, numBands>& bands()
{
    static const std::array<BandDef, numBands> b { { { "SUB", "SUB", 20, 60 },
                                                     { "BASSES", "BASS", 60, 150 },
                                                     { "BAS-MEDIUMS", "LO-MID", 150, 500 },
                                                     { "MEDIUMS", "MID", 500, 2000 },
                                                     { "HAUTS-MEDIUMS", "HI-MID", 2000, 5000 },
                                                     { "AIGUS", "HIGH", 5000, 20000 } } };
    return b;
}

/** Fréquence (Hz) de la case d'affichage i (échelle log 20 Hz .. 20 kHz). */
inline float displayBinHz (int i) { return 20.0f * std::pow (1000.0f, (float) i / (float) (numDisplayBins - 1)); }

/**
    Empreinte spectrale "tonale" d'un morceau : énergie par tiers d'octave, normalisée par
    sa loudness intégrée (on compare des équilibres, pas des volumes), + largeur stéréo par bande.
*/
struct TonalProfile
{
    bool valid = false;
    std::array<float, numThirds> thirdsDb {};      // dB relatifs à la loudness intégrée
    std::array<float, numThirds> thirdsStd {};     // écart-type (profils multi-références)
    std::array<float, numBands> bandsDb {};        // idem par grande bande
    std::array<float, numBands> sideRatioDb {};    // énergie side / mid par bande (dB)
    std::array<float, numDisplayBins> curveDb {};  // courbe fine pour l'affichage
    float lufs = -120.0f, truePeak = -120.0f, lra = 0.0f;
    int numSources = 1;
};

/**
    Accumulateur spectral : FFT 8192 points (fenêtre de Hann, recouvrement 50 %),
    moyenne à long terme de la puissance mid / side, par tiers d'octave et par bande.
*/
class SpectrumAccumulator
{
public:
    explicit SpectrumAccumulator (double sampleRate = 48000.0) { prepare (sampleRate); }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        window.resize (fftSize);
        for (int i = 0; i < fftSize; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (fftSize - 1));
        mid.assign ((size_t) fftSize * 2, 0.0f);
        side.assign ((size_t) fftSize * 2, 0.0f);
        reset();
    }

    void reset()
    {
        sumMid.assign (fftSize / 2 + 1, 0.0);
        sumSide.assign (fftSize / 2 + 1, 0.0);
        frames = 0;
    }

    /** Analyse une trame de fftSize échantillons stéréo. Renvoie la puissance (mid+side) par bin dans lastPower. */
    void addFrame (const float* l, const float* r, bool accumulate)
    {
        for (int i = 0; i < fftSize; ++i)
        {
            mid[(size_t) i] = 0.5f * (l[i] + r[i]) * window[(size_t) i];
            side[(size_t) i] = 0.5f * (l[i] - r[i]) * window[(size_t) i];
        }
        std::fill (mid.begin() + fftSize, mid.end(), 0.0f);
        std::fill (side.begin() + fftSize, side.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (mid.data(), true);
        fft.performFrequencyOnlyForwardTransform (side.data(), true);

        lastPower.resize (fftSize / 2 + 1);
        lastMidPower.resize (fftSize / 2 + 1);
        // Normalisation : une sinusoïde à 0 dBFS donne une amplitude de 1 (somme de la fenêtre de Hann = N/2)
        constexpr double norm = 4.0 / fftSize;
        for (int b = 0; b <= fftSize / 2; ++b)
        {
            const double m = mid[(size_t) b] * norm, sd = side[(size_t) b] * norm;
            const double pm = m * m, ps = sd * sd;
            lastPower[(size_t) b] = (float) (pm + ps);
            lastMidPower[(size_t) b] = (float) pm;
            if (accumulate)
            {
                sumMid[(size_t) b] += pm;
                sumSide[(size_t) b] += ps;
            }
        }
        if (accumulate)
            ++frames;
    }

    int getFrames() const { return frames; }

    /** Puissance moyenne (linéaire) entre deux fréquences : mid, side ou total. */
    double averagePower (float lo, float hi, int which) const // 0 total, 1 mid, 2 side
    {
        if (frames == 0)
            return 0.0;
        const int b0 = std::max (1, (int) std::floor (lo / binHz())), b1 = std::min (fftSize / 2, (int) std::ceil (hi / binHz()));
        double s = 0.0;
        for (int b = b0; b <= b1; ++b)
            s += which == 1 ? sumMid[(size_t) b] : (which == 2 ? sumSide[(size_t) b] : sumMid[(size_t) b] + sumSide[(size_t) b]);
        return s / frames;
    }

    /** Construit le profil tonal (normalisé par la loudness donnée). */
    TonalProfile makeProfile (double lufs) const
    {
        TonalProfile p;
        if (frames == 0)
            return p;
        p.valid = true;
        p.lufs = (float) lufs;
        const auto& c = thirdCentres();
        for (int i = 0; i < numThirds; ++i)
            p.thirdsDb[(size_t) i] = toDb (averagePower (c[(size_t) i] / 1.1225f, c[(size_t) i] * 1.1225f, 0)) - (float) lufs;
        for (int i = 0; i < numBands; ++i)
        {
            const auto& b = bands()[(size_t) i];
            p.bandsDb[(size_t) i] = toDb (averagePower (b.lo, b.hi, 0)) - (float) lufs;
            p.sideRatioDb[(size_t) i] = toDb (averagePower (b.lo, b.hi, 2)) - toDb (averagePower (b.lo, b.hi, 1));
        }
        for (int i = 0; i < numDisplayBins; ++i)
        {
            const float hz = displayBinHz (i);
            p.curveDb[(size_t) i] = toDb (averagePower (hz / 1.03f, hz * 1.03f, 0) / std::max (1.0, 0.06 * hz / binHz())) - (float) lufs;
        }
        return p;
    }

    double binHz() const { return fs / fftSize; }
    const std::vector<float>& getLastPower() const { return lastPower; }
    const std::vector<float>& getLastMidPower() const { return lastMidPower; }

    static float toDb (double p) { return (float) (10.0 * std::log10 (p + 1.0e-20)); }

private:
    double fs = 48000.0;
    juce::dsp::FFT fft { fftOrder };
    std::vector<float> window, mid, side, lastPower, lastMidPower;
    std::vector<double> sumMid, sumSide;
    int frames = 0;
};

/** Analyse complète d'un buffer stéréo (référence) entre deux positions. */
inline TonalProfile analyseBuffer (const juce::AudioBuffer<float>& buffer, double fs, int start, int end)
{
    start = std::max (0, start);
    end = std::min (buffer.getNumSamples(), end);
    if (end - start < fftSize)
        return {};

    const float* l = buffer.getReadPointer (0);
    const float* r = buffer.getReadPointer (buffer.getNumChannels() > 1 ? 1 : 0);

    LoudnessMeter meter;
    meter.prepare (fs);
    float tp = 0.0f;
    for (int i = start; i < end; ++i)
    {
        meter.process (l[i], r[i]);
        tp = std::max ({ tp, std::abs (l[i]), std::abs (r[i]) });
    }

    SpectrumAccumulator acc (fs);
    for (int pos = start; pos + fftSize <= end; pos += fftSize / 2)
    {
        // On ignore les passages quasi silencieux
        float peak = 0.0f;
        for (int i = pos; i < pos + fftSize; i += 64)
            peak = std::max (peak, std::abs (l[i]));
        acc.addFrame (l + pos, r + pos, peak > 0.001f);
    }

    auto p = acc.makeProfile (meter.getIntegrated());
    p.truePeak = juce::Decibels::gainToDecibels (tp, -120.0f); // crête échantillon (approximation pour la référence)
    p.lra = (float) meter.getLRA();
    return p;
}

/** Moyenne de plusieurs profils (profil de genre). */
inline TonalProfile averageProfiles (const std::vector<TonalProfile>& list)
{
    TonalProfile out;
    std::vector<const TonalProfile*> valid;
    for (auto& p : list)
        if (p.valid)
            valid.push_back (&p);
    if (valid.empty())
        return out;

    const auto n = (float) valid.size();
    out.valid = true;
    out.numSources = (int) valid.size();
    out.lufs = out.truePeak = out.lra = 0.0f;
    for (auto* p : valid)
    {
        for (int i = 0; i < numThirds; ++i) out.thirdsDb[(size_t) i] += p->thirdsDb[(size_t) i] / n;
        for (int i = 0; i < numBands; ++i)
        {
            out.bandsDb[(size_t) i] += p->bandsDb[(size_t) i] / n;
            out.sideRatioDb[(size_t) i] += p->sideRatioDb[(size_t) i] / n;
        }
        for (int i = 0; i < numDisplayBins; ++i) out.curveDb[(size_t) i] += p->curveDb[(size_t) i] / n;
        out.lufs += p->lufs / n;
        out.truePeak += p->truePeak / n;
        out.lra += p->lra / n;
    }
    for (int i = 0; i < numThirds; ++i)
    {
        float var = 0.0f;
        for (auto* p : valid)
            var += std::pow (p->thirdsDb[(size_t) i] - out.thirdsDb[(size_t) i], 2.0f) / n;
        out.thirdsStd[(size_t) i] = std::sqrt (var);
    }
    return out;
}
} // namespace verdict
