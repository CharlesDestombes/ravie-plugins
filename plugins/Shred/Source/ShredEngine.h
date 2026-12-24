#pragma once

#include <ravie/dsp/Random.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace shred
{
constexpr int maxSteps = 16;
constexpr int maxOnsets = 64;
constexpr int numBanks = 4; // patterns A..D
enum StepMode : int { stepOff = 0, stepChop = 1, stepRoll = 2, stepStop = 3 };
constexpr int numStepModes = 4;
/** GESTE (clavier / bouton, pas dans les patterns) : roulement qui accélère + hauteur qui monte + passe-haut qui
    s'ouvre (UP), ou l'inverse qui ralentit en se refermant (DOWN), façon Stutter Edit. */
constexpr int gestureUp = 4, gestureDown = 5;

/** Pattern de 16 pas (OFF / CHOP / ROLL), lisible sans verrou côté audio. */
class Pattern
{
public:
    Pattern() { loadDefault(); }
    int get (int i) const noexcept { return steps[(size_t) i].load (std::memory_order_relaxed); }
    void set (int i, int s) noexcept
    {
        steps[(size_t) i].store ((uint8_t) s, std::memory_order_relaxed);
        version.fetch_add (1, std::memory_order_relaxed);
    }
    uint32_t getVersion() const noexcept { return version.load (std::memory_order_relaxed); }
    void clear() noexcept { for (int i = 0; i < maxSteps; ++i) set (i, stepOff); }
    void loadDefault() noexcept
    {
        const char* line = "....C...C.R.CRRS"; // C = chop, R = roll, S = tape stop
        for (int i = 0; i < maxSteps; ++i)
            set (i, line[i] == 'C' ? stepChop : (line[i] == 'R' ? stepRoll : (line[i] == 'S' ? stepStop : stepOff)));
    }
    void randomise (ravie::dsp::FastRandom& rng) noexcept
    {
        for (int i = 0; i < maxSteps; ++i)
        {
            const float r = rng.next01();
            set (i, r < 0.45f ? stepOff : (r < 0.72f ? stepChop : (r < 0.94f ? stepRoll : stepStop)));
        }
    }

private:
    std::array<std::atomic<uint8_t>, maxSteps> steps {};
    std::atomic<uint32_t> version { 0 };
};

struct EventSettings
{
    int mode = stepChop;
    double stepSamples = 12000.0;   // durée du pas
    double burstSamples = 3000.0;   // espacement des répétitions (ROLL)
    float gate = 0.8f;              // part de chaque répétition réellement jouée
    float rampSt = 0.0f;            // hauteur de la dernière répétition (demi-tons)
    float pitchSt = 0.0f;           // transposition de toute la tranche (jeu au clavier en mode PITCH)
    float decay = 0.2f;             // perte de volume à chaque répétition
    bool reverse = false;
    bool lock = false;              // réutilise la même tranche
};

/**
    Enregistre la voix en continu, repère les transitoires (débuts de syllabes),
    et rejoue une tranche (du dernier transitoire au suivant) en CHOP ou en ROLL.
*/
class Engine
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        size = (int) (sampleRate * 8.0);
        for (auto& ch : data)
            ch.assign ((size_t) size, 0.0f);
        total = 0;
        numOnsets = 0;
        nextOnset = 0;
        fast = slow = 0.0f;
        holdoff = 0;
        eventActive = false;
        lockedValid = false;
        fastA = coef (0.001); fastR = coef (0.015);
        slowA = coef (0.060); slowR = coef (0.250);
    }

    void setSensitivity (float sens) noexcept { ratio = 1.15f + (1.0f - sens) * 2.35f; }

    /** Enregistre un échantillon et cherche un transitoire. */
    void push (float l, float r) noexcept
    {
        const int w = (int) (total % size);
        data[0][(size_t) w] = l;
        data[1][(size_t) w] = r;

        const float a = std::abs (0.5f * (l + r));
        fast += (a - fast) * (a > fast ? fastA : fastR);
        slow += (a - slow) * (a > slow ? slowA : slowR);

        if (holdoff > 0)
            --holdoff;
        else if (fast > slow * ratio && fast > 0.003f)
        {
            // Le détecteur réagit avec quelques ms de retard : on recule un peu le repère
            addOnset (total - (int64_t) (0.004 * fs));
            holdoff = (int) (0.06 * fs);
        }
        ++total;
    }

    void forgetLock() noexcept { lockedValid = false; }

    /** Démarre un événement CHOP ou ROLL au moment présent. */
    void startEvent (const EventSettings& s) noexcept
    {
        settings = s;
        int64_t start = 0, len = 0;
        if (s.lock && lockedValid)
        {
            start = lockedStart;
            len = lockedLen;
        }
        else
        {
            chooseSlice (start, len, (int64_t) s.stepSamples);
            lockedStart = start;
            lockedLen = len;
            lockedValid = true;
        }

        sliceStart = start;
        sliceLen = len;
        if (s.mode == stepStop) // tape stop : on relit le son en direct en ralentissant jusqu'à l'arrêt
        {
            stopPos = (double) (total - 4); // juste derrière la tête d'écriture
            sliceStart = total - 4;
            sliceLen = 0;
        }
        eventLen = (int64_t) s.stepSamples;
        spacing = s.mode == stepRoll ? std::max<int64_t> (64, (int64_t) s.burstSamples) : eventLen;
        if (s.mode == gestureUp || s.mode == gestureDown)
        {
            gStart = 0;
            gSpacing = std::max<int64_t> (64, (int64_t) s.burstSamples);
            gFilter = { 0.0f, 0.0f };
        }
        numRepeats = (int) std::max<int64_t> (1, (eventLen + spacing - 1) / spacing);
        t = 0;
        eventActive = true;
    }

    bool isEventActive() const noexcept { return eventActive; }

    /** Termine l'événement en cours avec un court fondu (relâchement d'une note MIDI). */
    void releaseEvent() noexcept
    {
        if (eventActive)
            eventLen = std::min (eventLen, t + (int64_t) (0.004 * fs));
    }

    /** Échantillon de l'événement en cours (0 entre les répétitions). */
    void renderEvent (float& l, float& r) noexcept
    {
        l = r = 0.0f;
        if (! eventActive)
            return;
        if (settings.mode == stepStop)
        {
            const double u = (double) t / (double) eventLen;
            const double rate = std::pow (1.0 - u, 1.6); // ralenti façon platine qu'on coupe
            const float fade = (float) std::min ({ 1.0, (double) t / (0.002 * fs), (double) (eventLen - t) / (0.004 * fs) });
            l = read (0, stopPos) * fade;
            r = read (1, stopPos) * fade;
            stopPos += rate;
            if (++t >= eventLen)
                eventActive = false;
            return;
        }

        if (settings.mode == gestureUp || settings.mode == gestureDown)
        {
            renderGesture (l, r);
            return;
        }

        const int k = (int) (t / spacing);
        const int64_t local = t - (int64_t) k * spacing;
        const double rate = std::exp2 ((settings.pitchSt + (numRepeats > 1 ? settings.rampSt * (double) k / (double) (numRepeats - 1) : 0.0)) / 12.0);
        const int64_t playLen = std::min<int64_t> ((int64_t) ((double) spacing * settings.gate), (int64_t) ((double) sliceLen / rate));

        if (local < playLen)
        {
            const double offset = (double) local * rate;
            const double pos = settings.reverse ? (double) (sliceStart + sliceLen - 1) - offset : (double) sliceStart + offset;
            const float fade = (float) std::min ({ 1.0, (double) local / (0.002 * fs), (double) (playLen - local) / (0.003 * fs) });
            const float gain = std::pow (1.0f - settings.decay, (float) k) * fade;
            l = read (0, pos) * gain;
            r = read (1, pos) * gain;
        }

        if (++t >= eventLen)
            eventActive = false;
    }

    // --- Pour l'affichage ---
    int64_t getTotal() const noexcept { return total; }
    int getSize() const noexcept { return size; }
    int64_t getSliceStart() const noexcept { return sliceStart; }
    int64_t getSliceLen() const noexcept { return sliceLen; }
    void copyOnsets (std::array<std::atomic<int64_t>, maxOnsets>& out) const noexcept
    {
        for (int i = 0; i < maxOnsets; ++i)
            out[(size_t) i].store (i < numOnsets ? onsets[(size_t) i] : -1, std::memory_order_relaxed);
    }
    float peakAt (int64_t absoluteIndex) const noexcept
    {
        if (absoluteIndex < 0 || absoluteIndex < total - size || absoluteIndex >= total)
            return 0.0f;
        const auto i = (size_t) (absoluteIndex % size);
        return std::max (std::abs (data[0][i]), std::abs (data[1][i]));
    }

private:
    float coef (double seconds) const { return (float) (1.0 - std::exp (-1.0 / (seconds * fs))); }

    void renderGesture (float& l, float& r) noexcept
    {
        const bool up = settings.mode == gestureUp;
        const double u = (double) t / (double) std::max<int64_t> (1, eventLen);
        // Nouvelle répétition : l'espacement se resserre (UP, de 1/8 à 1/64) ou s'élargit (DOWN)
        if (t >= gStart + gSpacing)
        {
            gStart = t;
            gSpacing = std::max<int64_t> (48, (int64_t) (settings.burstSamples * (up ? std::exp2 (-3.0 * u) : std::exp2 (2.0 * u))));
        }
        const int64_t local = t - gStart;
        const double rate = std::exp2 ((settings.pitchSt + (up ? 1.0 : -1.0) * settings.rampSt * u) / 12.0);
        const int64_t playLen = std::min<int64_t> ((int64_t) ((double) gSpacing * settings.gate), (int64_t) ((double) sliceLen / rate));
        float sl = 0.0f, sr = 0.0f;
        if (local < playLen)
        {
            const double offset = (double) local * rate;
            const double pos = (double) sliceStart + offset;
            const float fade = (float) std::min ({ 1.0, (double) local / (0.0015 * fs), (double) (playLen - local) / (0.002 * fs),
                                                   (double) (eventLen - t) / (0.004 * fs) });
            sl = read (0, pos) * fade;
            sr = read (1, pos) * fade;
        }
        // UP : passe-haut de 20 Hz à 2 kHz. DOWN : passe-bas de 18 kHz à 300 Hz.
        const float hz = up ? (float) (20.0 * std::pow (100.0, u)) : (float) (18000.0 * std::pow (300.0 / 18000.0, u));
        const float a = 1.0f - (float) std::exp (-6.283185307 * std::min<double> (hz, 0.45 * fs) / fs);
        gFilter[0] += a * (sl - gFilter[0]);
        gFilter[1] += a * (sr - gFilter[1]);
        l = up ? sl - gFilter[0] : gFilter[0];
        r = up ? sr - gFilter[1] : gFilter[1];
        if (++t >= eventLen)
            eventActive = false;
    }

    void addOnset (int64_t pos) noexcept
    {
        onsets[(size_t) nextOnset] = pos;
        nextOnset = (nextOnset + 1) % maxOnsets;
        numOnsets = std::min (numOnsets + 1, maxOnsets);
    }

    /** Tranche = du dernier transitoire (assez ancien) jusqu'au suivant, ou à défaut le dernier pas. */
    void chooseSlice (int64_t& start, int64_t& len, int64_t fallback) const noexcept
    {
        const int64_t now = total;
        const int64_t minAge = (int64_t) (0.03 * fs), lookback = (int64_t) (2.5 * fs);
        int64_t best = -1;
        for (int i = 0; i < numOnsets; ++i)
        {
            const int64_t o = onsets[(size_t) i];
            if (o <= now - minAge && o >= now - lookback && o > best)
                best = o;
        }

        if (best < 0)
        {
            start = std::max<int64_t> (0, now - fallback);
            len = now - start;
            return;
        }

        int64_t end = now;
        for (int i = 0; i < numOnsets; ++i)
        {
            const int64_t o = onsets[(size_t) i];
            if (o > best + minAge && o < end)
                end = o;
        }
        start = best;
        len = std::clamp<int64_t> (end - best, minAge, (int64_t) (1.5 * fs));
    }

    float read (int ch, double pos) const noexcept
    {
        if (pos < (double) (total - size + 2) || pos >= (double) (total - 1))
            return 0.0f;
        const auto i0 = (int64_t) pos;
        const float frac = (float) (pos - (double) i0);
        const auto& d = data[(size_t) ch];
        const float y1 = d[(size_t) (i0 % size)];
        if (frac == 0.0f) // tranche non transposée : l'échantillon enregistré, tel quel
            return y1;
        // Hermite 4 points : les tranches transposées gardent leurs aigus
        const float y2 = d[(size_t) ((i0 + 1) % size)];
        const float y0 = i0 > total - size ? d[(size_t) ((i0 - 1) % size)] : y1;
        const float y3 = i0 + 2 < total ? d[(size_t) ((i0 + 2) % size)] : y2;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * frac + c2) * frac + c1) * frac + y1;
    }

    double fs = 44100.0, stopPos = 0.0;
    std::array<std::vector<float>, 2> data;
    int size = 1;
    int64_t total = 0;

    // Détection de transitoires
    float fast = 0, slow = 0, ratio = 2.0f;
    float fastA = 0, fastR = 0, slowA = 0, slowR = 0;
    int holdoff = 0;
    std::array<int64_t, maxOnsets> onsets {};
    int numOnsets = 0, nextOnset = 0;

    // Événement
    EventSettings settings;
    bool eventActive = false, lockedValid = false;
    int64_t sliceStart = 0, sliceLen = 0, eventLen = 0, spacing = 1, t = 0;
    int64_t lockedStart = 0, lockedLen = 0;
    int numRepeats = 1;
    int64_t gStart = 0, gSpacing = 1;
    std::array<float, 2> gFilter {};
};
} // namespace shred
