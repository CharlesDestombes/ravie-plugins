#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace verdict
{
/**
    Filtre de pondération K (ITU-R BS.1770-4) : pré-filtre en plateau aigu + passe-haut RLB.
    Coefficients calculés pour n'importe quelle fréquence d'échantillonnage (méthode libebur128).
*/
class KWeighting
{
public:
    void prepare (double fs)
    {
        // Plateau aigu (~+4 dB au-dessus de 1,5 kHz)
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (3.141592653589793 * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            sb = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0 };
            sa = { 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        // Passe-haut RLB (~38 Hz)
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (3.141592653589793 * f0 / fs);
            const double d = 1.0 + K / Q + K * K;
            ha = { 2.0 * (K * K - 1.0) / d, (1.0 - K / Q + K * K) / d };
        }
        reset();
    }

    void reset() { for (auto& s : state) s = {}; }

    double process (int ch, double x) noexcept
    {
        auto& s = state[(size_t) ch];
        // Biquad 1 (forme directe I)
        const double y1 = sb[0] * x + sb[1] * s.x1 + sb[2] * s.x2 - sa[0] * s.y1 - sa[1] * s.y2;
        s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y1;
        // Biquad 2 : passe-haut (numérateur 1, -2, 1)
        const double y2 = y1 - 2.0 * s.u1 + s.u2 - ha[0] * s.v1 - ha[1] * s.v2;
        s.u2 = s.u1; s.u1 = y1; s.v2 = s.v1; s.v1 = y2;
        return y2;
    }

private:
    struct State { double x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0; };
    std::array<double, 3> sb {};
    std::array<double, 2> sa {}, ha {};
    std::array<State, 2> state {};
};

inline double energyToLufs (double e) { return e > 1.0e-12 ? -0.691 + 10.0 * std::log10 (e) : -120.0; }
inline double lufsToEnergy (double l) { return std::pow (10.0, (l + 0.691) / 10.0); }

/**
    Mesure de loudness EBU R128 : momentané (400 ms), court terme (3 s), intégré (gating absolu
    -70 LUFS + relatif -10 LU, par histogramme), plage de loudness LRA (gating -20 LU, percentiles 10-95).
    Fonctionne en temps réel (thread audio) comme hors-ligne (analyse d'une référence).
*/
class LoudnessMeter
{
public:
    void prepare (double fs)
    {
        kw.prepare (fs);
        blockLen = std::max (1, (int) std::lround (fs * 0.1));
        reset();
    }

    void reset()
    {
        kw.reset();
        acc = 0.0;
        count = 0;
        blocks.fill (0.0);
        numBlocks = 0;
        writeBlock = 0;
        intHist.fill (0);
        intEnergy.fill (0.0);
        lraHist.fill (0);
        momentary = shortTerm = integrated = -120.0;
        maxMomentary = maxShortTerm = -120.0;
        lra = 0.0;
    }

    /** Un échantillon stéréo. Renvoie true quand un nouveau bloc de 100 ms vient d'être calculé. */
    bool process (float l, float r) noexcept
    {
        const double kl = kw.process (0, l), kr = kw.process (1, r);
        acc += kl * kl + kr * kr;
        if (++count < blockLen)
            return false;
        pushBlock (acc / blockLen);
        acc = 0.0;
        count = 0;
        return true;
    }

    double getMomentary() const noexcept { return momentary; }
    double getShortTerm() const noexcept { return shortTerm; }
    double getIntegrated() const noexcept { return integrated; }
    double getLRA() const noexcept { return lra; }
    double getMaxMomentary() const noexcept { return maxMomentary; }
    double getMaxShortTerm() const noexcept { return maxShortTerm; }

private:
    static constexpr int histBins = 1000;         // -70 .. +30 LUFS par pas de 0,1
    static int binFor (double lufs) { return std::clamp ((int) ((lufs + 70.0) * 10.0), 0, histBins - 1); }
    static double lufsForBin (int b) { return -70.0 + (b + 0.5) * 0.1; }

    void pushBlock (double energy) noexcept
    {
        blocks[(size_t) writeBlock] = energy;
        writeBlock = (writeBlock + 1) % 30;
        numBlocks = std::min (numBlocks + 1, 30);

        auto meanOfLast = [this] (int n)
        {
            n = std::min (n, numBlocks);
            double s = 0.0;
            for (int i = 1; i <= n; ++i)
                s += blocks[(size_t) ((writeBlock - i + 30) % 30)];
            return n > 0 ? s / n : 0.0;
        };

        const double mEnergy = meanOfLast (4);
        momentary = numBlocks >= 4 ? energyToLufs (mEnergy) : -120.0;
        shortTerm = numBlocks >= 30 ? energyToLufs (meanOfLast (30)) : -120.0;
        maxMomentary = std::max (maxMomentary, momentary);
        maxShortTerm = std::max (maxShortTerm, shortTerm);

        // Blocs de gating de 400 ms (pas de 100 ms = 75 % de recouvrement)
        if (numBlocks >= 4 && momentary > -70.0)
        {
            const int b = binFor (momentary);
            ++intHist[(size_t) b];
            intEnergy[(size_t) b] += mEnergy;
        }
        if (shortTerm > -70.0)
            ++lraHist[(size_t) binFor (shortTerm)];

        computeIntegrated();
        computeLRA();
    }

    void computeIntegrated() noexcept
    {
        double sum = 0.0;
        long long n = 0;
        for (int b = 0; b < histBins; ++b)
        {
            sum += intEnergy[(size_t) b];
            n += intHist[(size_t) b];
        }
        if (n == 0)
        {
            integrated = -120.0;
            return;
        }
        const double gate = energyToLufs (sum / (double) n) - 10.0;
        double s2 = 0.0;
        long long n2 = 0;
        for (int b = binFor (gate); b < histBins; ++b)
        {
            if (lufsForBin (b) < gate)
                continue;
            s2 += intEnergy[(size_t) b];
            n2 += intHist[(size_t) b];
        }
        integrated = n2 > 0 ? energyToLufs (s2 / (double) n2) : -120.0;
    }

    void computeLRA() noexcept
    {
        double sum = 0.0;
        long long n = 0;
        for (int b = 0; b < histBins; ++b)
        {
            sum += lufsToEnergy (lufsForBin (b)) * (double) lraHist[(size_t) b];
            n += lraHist[(size_t) b];
        }
        if (n < 10)
        {
            lra = 0.0;
            return;
        }
        const double gate = energyToLufs (sum / (double) n) - 20.0;
        long long total = 0;
        for (int b = binFor (gate); b < histBins; ++b)
            total += lraHist[(size_t) b];
        if (total == 0)
            return;
        auto percentile = [&] (double p)
        {
            const long long target = (long long) std::ceil (p * (double) total);
            long long acc2 = 0;
            for (int b = binFor (gate); b < histBins; ++b)
            {
                acc2 += lraHist[(size_t) b];
                if (acc2 >= target)
                    return lufsForBin (b);
            }
            return lufsForBin (histBins - 1);
        };
        lra = percentile (0.95) - percentile (0.10);
    }

    KWeighting kw;
    double acc = 0.0;
    int count = 0, blockLen = 4800;
    std::array<double, 30> blocks {};
    int numBlocks = 0, writeBlock = 0;
    std::array<long long, histBins> intHist {}, lraHist {};
    std::array<double, histBins> intEnergy {};
    double momentary = -120, shortTerm = -120, integrated = -120, lra = 0, maxMomentary = -120, maxShortTerm = -120;
};
} // namespace verdict
