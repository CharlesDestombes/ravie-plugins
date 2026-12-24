#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace ravie::dsp
{
/**
    Enregistre en continu la sortie d'un plugin dans une boucle de mémoire et retient l'emplacement des
    dernières barres de mesure de l'hôte : on peut ressortir à tout moment les 1 à 8 dernières mesures
    entières, coupées à l'échantillon près.
    push() vient du thread audio (ni verrou, ni allocation) ; available() et copy() de n'importe quel autre.
*/
class BarRecorder
{
public:
    static constexpr double seconds = 26.0; // 8 mesures à partir de 74 BPM
    static constexpr int numMarks = 32;

    struct Clip
    {
        std::vector<float> left, right;
        int bars = 0;           // 0 = pas de mesure entière (transport arrêté) : les dernières secondes jouées
        double sampleRate = 48000.0, bpm = 120.0;
        bool empty() const noexcept { return left.empty(); }
    };

    void prepare (double newSampleRate)
    {
        const int wanted = (int) (seconds * newSampleRate);
        if (wanted != size)
        {
            size = wanted;
            data = std::make_unique<std::atomic<float>[]> ((size_t) size * 2);
        }
        for (int i = 0; i < size * 2; ++i)
            data[(size_t) i].store (0.0f, std::memory_order_relaxed);
        sampleRate = newSampleRate;
        written.store (0);
        runStart.store (0);
        clearMarks();
        wasPlaying = false;
        quiet = 0;
    }

    /** ppq = position (noires) du premier échantillon ; barQuarters = longueur d'une mesure en noires. */
    void push (const float* l, const float* r, int n, bool playing, double ppq, double bpm, double barQuarters) noexcept
    {
        if (size <= 0 || n <= 0)
            return;
        const int64_t start = written.load (std::memory_order_relaxed);
        const double qps = bpm / 60.0 / sampleRate;
        if (playing)
        {
            // Démarrage ou saut hors mesure : les barres d'avant ne se raccordent plus.
            // Une boucle d'Ableton qui revient au début d'une mesure, elle, se raccorde.
            const double jump = (ppq - expectedPpq) / barQuarters;
            if (! wasPlaying || std::abs (barQuarters - lastBar) > 1.0e-9 || std::abs (jump - std::round (jump)) * barQuarters > 0.002)
            {
                clearMarks();
                runStart.store (start, std::memory_order_relaxed);
            }
            // Barres de mesure de ce bloc, fin comprise (arrêt pile sur la barre)
            for (double b = std::ceil (ppq / barQuarters - 1.0e-4) * barQuarters;; b += barQuarters)
            {
                const auto offset = (int64_t) std::llround ((b - ppq) / qps);
                if (offset > n)
                    break;
                mark (start + std::max<int64_t> (0, offset));
            }
            expectedPpq = ppq + n * qps;
            lastBar = barQuarters;
            lastBpm.store (bpm, std::memory_order_relaxed);
            quiet = 0;
        }
        else
        {
            // Transport arrêté : on n'enregistre pas le silence, pour garder ce qui vient d'être joué
            float peak = 0.0f;
            for (int i = 0; i < n; ++i)
                peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            quiet = peak > 1.0e-4f ? 0 : quiet + n;
            if (wasPlaying)
                lastBpm.store (bpm, std::memory_order_relaxed);
        }
        wasPlaying = playing;
        if (! playing && quiet > (int) (0.5 * sampleRate))
            return;

        int w = (int) (start % size);
        for (int i = 0; i < n; ++i)
        {
            data[(size_t) w * 2].store (l[i], std::memory_order_relaxed);
            data[(size_t) w * 2 + 1].store (r[i], std::memory_order_relaxed);
            if (++w == size)
                w = 0;
        }
        written.store (start + n, std::memory_order_release);
    }

    /** Nombre de mesures entières prêtes, jusqu'à maxBars. */
    int available (int maxBars) const noexcept
    {
        int64_t a = 0, b = 0;
        return findBars (maxBars, a, b);
    }

    bool hasAudio() const noexcept { return written.load() > (int64_t) (0.1 * sampleRate); }

    /** Les `bars` dernières mesures entières (moins s'il n'y en a pas autant), sinon les dernières secondes jouées. */
    Clip copy (int bars) const
    {
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            Clip clip;
            clip.sampleRate = sampleRate;
            clip.bpm = lastBpm.load();
            int64_t from = 0, to = 0;
            clip.bars = findBars (bars, from, to);
            if (clip.bars == 0)
            {
                to = written.load (std::memory_order_acquire);
                const auto wanted = (int64_t) (bars * 4 * 60.0 / clip.bpm * sampleRate);
                from = std::max ({ runStart.load(), to - std::min (wanted, (int64_t) size - margin()), (int64_t) 0 });
            }
            if (to - from < 64)
                return {};
            const auto length = (size_t) (to - from);
            clip.left.resize (length);
            clip.right.resize (length);
            for (size_t i = 0; i < length; ++i)
            {
                const auto p = (size_t) ((from + (int64_t) i) % size) * 2;
                clip.left[i] = data[p].load (std::memory_order_relaxed);
                clip.right[i] = data[p + 1].load (std::memory_order_relaxed);
            }
            std::atomic_thread_fence (std::memory_order_acquire);
            if (written.load() - from <= size - margin() / 2) // l'audio n'a pas repassé dessus pendant la copie
                return clip;
        }
        return {};
    }

private:
    int64_t margin() const noexcept { return (int64_t) (0.5 * sampleRate); }

    void clearMarks() noexcept { firstMark.store (totalMarks.load (std::memory_order_relaxed), std::memory_order_release); }

    void mark (int64_t position) noexcept
    {
        const int total = totalMarks.load (std::memory_order_relaxed);
        if (total > firstMark.load (std::memory_order_relaxed)
            && position - marks[(size_t) ((total - 1) % numMarks)].load (std::memory_order_relaxed) < (int64_t) (0.05 * sampleRate))
            return; // déjà notée à la fin du bloc précédent
        marks[(size_t) (total % numMarks)].store (position, std::memory_order_relaxed);
        totalMarks.store (total + 1, std::memory_order_release);
    }

    int findBars (int wanted, int64_t& from, int64_t& to) const noexcept
    {
        const int total = totalMarks.load (std::memory_order_acquire), first = firstMark.load (std::memory_order_acquire);
        const int64_t now = written.load (std::memory_order_acquire);
        int last = total - 1;
        if (last >= first && marks[(size_t) (last % numMarks)].load() > now)
            --last; // barre pile à la fin d'un bloc pas encore écrit
        int bars = std::min ({ wanted, last - first, numMarks - 2 });
        for (; bars > 0; --bars)
        {
            from = marks[(size_t) ((last - bars) % numMarks)].load();
            to = marks[(size_t) (last % numMarks)].load();
            if (now - from <= size - margin())
                return bars;
        }
        return 0;
    }

    std::unique_ptr<std::atomic<float>[]> data;
    int size = 0;
    double sampleRate = 48000.0;
    std::atomic<int64_t> written { 0 }, runStart { 0 };
    std::array<std::atomic<int64_t>, numMarks> marks {};
    std::atomic<int> totalMarks { 0 }, firstMark { 0 };
    std::atomic<double> lastBpm { 120.0 };
    // thread audio seulement
    bool wasPlaying = false;
    double expectedPpq = 0.0, lastBar = 4.0;
    int quiet = 0;
};
} // namespace ravie::dsp
