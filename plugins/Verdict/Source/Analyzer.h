#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include "Spectral.h"

#include <array>
#include <atomic>
#include <vector>

namespace verdict
{
constexpr int spectrogramColumns = 720; // 1 colonne par trame affichee (~43 ms a 48 kHz) : environ 30 s
constexpr int spectrogramRows = numDisplayBins / 2;

/** Ce que l'interface lit de l'analyse (copie protégée par un verrou). */
struct Snapshot
{
    std::array<float, numDisplayBins> fastDb {};    // spectre "temps réel" (lissé), en dB
    std::array<float, numBands> bandFastDb {};      // énergie par bande, temps réel
    TonalProfile average;                            // moyenne à long terme (normalisée par la loudness)
    float correlation = 1.0f, correlationMin = 1.0f;
    float dcOffset = 0.0f;                           // décalage continu (max des 2 canaux)
    float sibilanceDb = 0.0f;                        // pics 5-9 kHz au-dessus de la normale
    float rumbleDb = -100.0f;                        // énergie < 25 Hz par rapport aux basses
    float clippedSamples = 0.0f;
    int frames = 0;
    long long displayFrames = 0;                     // compteur de trames affichees (pour un defilement fluide)
};

/**
    Thread d'analyse : reçoit l'audio du mix par une FIFO (écrite par le thread audio),
    calcule FFT, moyennes, spectrogramme, corrélation, DC, sifflantes...
*/
class Analyzer : public juce::Thread
{
public:
    Analyzer() : juce::Thread ("VERDICT analyzer"), fifo (fifoSize)
    {
        for (auto& b : fifoData)
            b.assign ((size_t) fifoSize, 0.0f);
        pending[0].reserve (fftSize * 2);
        pending[1].reserve (fftSize * 2);
    }

    ~Analyzer() override { stopThread (2000); }

    void prepare (double sampleRate, std::atomic<float>* integratedLufs)
    {
        lufsSource = integratedLufs;
        requestedRate.store (sampleRate);   // appliqué par le thread d'analyse lui-même
        resetRequested = true;
        if (! isThreadRunning())
            startThread (juce::Thread::Priority::low);
    }

    /** Thread audio : sans verrou ni allocation. */
    void push (const float* l, const float* r, int n, bool playing) noexcept
    {
        hostPlaying.store (playing, std::memory_order_relaxed);
        const auto scope = fifo.write (n);
        for (int k = 0; k < 2; ++k)
        {
            const int size = k == 0 ? scope.blockSize1 : scope.blockSize2;
            const int start = k == 0 ? scope.startIndex1 : scope.startIndex2;
            const int offset = k == 0 ? 0 : scope.blockSize1;
            for (int i = 0; i < size; ++i)
            {
                fifoData[0][(size_t) (start + i)] = l[offset + i];
                fifoData[1][(size_t) (start + i)] = r[offset + i];
            }
        }
    }

    void requestReset() noexcept { resetRequested = true; }

    Snapshot getSnapshot() const
    {
        const juce::ScopedLock sl (lock);
        return snapshot;
    }

    /** Copie le spectrogramme (colonnes les plus anciennes d'abord). Valeurs 0..255.
        Renvoie le nombre total de colonnes écrites depuis le début (pour faire défiler l'image en douceur). */
    long long copySpectrogram (std::vector<uint8_t>& out) const
    {
        const juce::ScopedLock sl (lock);
        out.resize ((size_t) spectrogramColumns * spectrogramRows);
        for (int c = 0; c < spectrogramColumns; ++c)
        {
            const int src = (spectroWrite + c) % spectrogramColumns;
            std::copy_n (spectro.begin() + (long) src * spectrogramRows, spectrogramRows, out.begin() + (long) c * spectrogramRows);
        }
        return snapshot.displayFrames;
    }

    /** Durée entre deux trames affichées, en secondes. */
    double getDisplayPeriod() const noexcept { return (double) displayHop / requestedRate.load(); }

private:
    static constexpr int fifoSize = 1 << 17;
    static constexpr int displayHop = fftSize / 4;
    unsigned frameCounter = 0;

    void run() override
    {
        std::vector<float> tmpL (8192), tmpR (8192);
        while (! threadShouldExit())
        {
            wait (15);
            int available = fifo.getNumReady();
            while (available > 0 && ! threadShouldExit())
            {
                const int n = std::min (available, 8192);
                const auto scope = fifo.read (n);
                for (int k = 0; k < 2; ++k)
                {
                    const int size = k == 0 ? scope.blockSize1 : scope.blockSize2;
                    const int start = k == 0 ? scope.startIndex1 : scope.startIndex2;
                    const int offset = k == 0 ? 0 : scope.blockSize1;
                    std::copy_n (fifoData[0].begin() + start, size, tmpL.begin() + offset);
                    std::copy_n (fifoData[1].begin() + start, size, tmpR.begin() + offset);
                }
                consume (tmpL.data(), tmpR.data(), n);
                available -= n;
            }
        }
    }

    void consume (const float* l, const float* r, int n)
    {
        if (resetRequested.exchange (false))
        {
            const juce::ScopedLock sl (lock);
            if (std::abs (requestedRate.load() - fs) > 0.5)
            {
                fs = requestedRate.load();
                acc.prepare (fs);
            }
            acc.reset();
            const auto shown = snapshot.displayFrames;
            snapshot = {};
            snapshot.fastDb.fill (-120.0f);
            snapshot.displayFrames = shown;
            corrMin = 1.0f;
            dcL = dcR = 0.0;
            sibilanceHistory.clear();
            clipped = 0;
        }

        for (int i = 0; i < n; ++i)
        {
            pending[0].push_back (l[i]);
            pending[1].push_back (r[i]);
            dcL += (l[i] - dcL) * 1.0e-5;
            dcR += (r[i] - dcR) * 1.0e-5;
            if (std::abs (l[i]) >= 0.9999f || std::abs (r[i]) >= 0.9999f)
                ++clipped;
        }

        // L'affichage avance d'un quart de trame (4x plus de mises à jour qu'avant pour l'image),
        // mais la moyenne à long terme n'accumule qu'une trame sur deux : exactement les mêmes trames
        // (recouvrement de 50 %) qu'auparavant, donc les mêmes profils et les mêmes conseils.
        while ((int) pending[0].size() >= fftSize)
        {
            processFrame (pending[0].data(), pending[1].data(), displayHop, (frameCounter++ % 2) == 0);
            for (auto& p : pending)
                p.erase (p.begin(), p.begin() + displayHop);
        }
    }

    void processFrame (const float* l, const float* r, int hop, bool averageFrame)
    {
        // Corrélation de phase sur le dernier "hop"
        double lr = 0, ll = 0, rr = 0, peak = 0;
        for (int i = fftSize - hop; i < fftSize; ++i)
        {
            lr += (double) l[i] * r[i];
            ll += (double) l[i] * l[i];
            rr += (double) r[i] * r[i];
            peak = std::max (peak, (double) std::abs (l[i]));
        }
        const bool audible = peak > 0.001;
        const float corr = ll > 1e-9 && rr > 1e-9 ? (float) (lr / std::sqrt (ll * rr)) : 1.0f;

        // On n'accumule la moyenne que pendant la lecture et quand il y a du son
        const bool accumulate = averageFrame && audible && hostPlaying.load (std::memory_order_relaxed);
        acc.addFrame (l, r, accumulate);
        const auto& power = acc.getLastPower();
        const double binHz = acc.binHz();

        auto bandPower = [&] (float lo, float hi)
        {
            double s = 0.0;
            for (int b = std::max (1, (int) (lo / binHz)); b <= std::min (fftSize / 2, (int) (hi / binHz)); ++b)
                s += power[(size_t) b];
            return s;
        };

        // Sifflantes : rapport 5-9 kHz / 1-4 kHz trame par trame
        if (audible && averageFrame)
        {
            sibilanceHistory.push_back (SpectrumAccumulator::toDb (bandPower (5000, 9000)) - SpectrumAccumulator::toDb (bandPower (1000, 4000)));
            if (sibilanceHistory.size() > 400)
                sibilanceHistory.erase (sibilanceHistory.begin());
        }

        const juce::ScopedLock sl (lock);
        // Spectre rapide (lissage exponentiel en puissance)
        for (int i = 0; i < numDisplayBins; ++i)
        {
            const float hz = displayBinHz (i);
            const double p = bandPower (hz / 1.03f, hz * 1.03f) / std::max (1.0, 0.06 * hz / binHz);
            const float db = SpectrumAccumulator::toDb (p);
            auto& f = snapshot.fastDb[(size_t) i];
            f = db > f ? db : f + (db - f) * 0.134f; // même temps de retombée qu'avec 0.25 à 2x moins de trames
        }
        for (int b = 0; b < numBands; ++b)
        {
            const float db = SpectrumAccumulator::toDb (bandPower (bands()[(size_t) b].lo, bands()[(size_t) b].hi));
            auto& f = snapshot.bandFastDb[(size_t) b];
            f = f + (db - f) * 0.163f;
        }

        // Spectrogramme
        for (int row = 0; row < spectrogramRows; ++row)
        {
            const float db = snapshot.fastDb[(size_t) row * 2];
            spectro[(size_t) (spectroWrite * spectrogramRows + row)] = (uint8_t) juce::jlimit (0, 255, (int) ((db + 105.0f) * 2.6f));
        }
        spectroWrite = (spectroWrite + 1) % spectrogramColumns;
        ++snapshot.displayFrames;

        if (audible)
        {
            snapshot.correlation += (corr - snapshot.correlation) * 0.163f;
            corrMin = std::min (corrMin, snapshot.correlation);
        }
        snapshot.correlationMin = corrMin;
        snapshot.dcOffset = (float) std::max (std::abs (dcL), std::abs (dcR));
        snapshot.clippedSamples = (float) clipped;
        snapshot.frames = acc.getFrames();

        if (acc.getFrames() > 0)
        {
            const float lufs = lufsSource != nullptr ? lufsSource->load() : -14.0f;
            snapshot.average = acc.makeProfile (lufs > -100.0f ? lufs : -14.0f);
            snapshot.rumbleDb = SpectrumAccumulator::toDb (acc.averagePower (5, 25, 0)) - SpectrumAccumulator::toDb (acc.averagePower (30, 120, 0));
        }

        if (sibilanceHistory.size() > 50)
        {
            auto sorted = sibilanceHistory;
            std::sort (sorted.begin(), sorted.end());
            snapshot.sibilanceDb = sorted[sorted.size() * 97 / 100] - sorted[sorted.size() / 2];
        }
    }

    double fs = 48000.0;
    juce::AbstractFifo fifo;
    std::array<std::vector<float>, 2> fifoData;
    std::array<std::vector<float>, 2> pending;
    std::atomic<bool> hostPlaying { false }, resetRequested { true };
    std::atomic<float>* lufsSource = nullptr;
    std::atomic<double> requestedRate { 48000.0 };

    juce::CriticalSection lock;
    SpectrumAccumulator acc;
    Snapshot snapshot;
    std::vector<uint8_t> spectro = std::vector<uint8_t> ((size_t) spectrogramColumns * spectrogramRows, 0);
    int spectroWrite = 0;
    float corrMin = 1.0f;
    double dcL = 0.0, dcR = 0.0;
    long long clipped = 0;
    std::vector<float> sibilanceHistory;
};
} // namespace verdict
