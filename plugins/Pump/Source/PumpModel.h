#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace pump
{
constexpr int curveTableSize = 512;

//==============================================================================
/**
    Courbe de ducking dessinée à la main : points (x = position dans la durée RATE, y = volume,
    1 = pas de baisse), interpolation cosinus. Côté audio, on lit une table précalculée sans verrou.
*/
class DuckCurve
{
public:
    struct Point
    {
        float x, y;
    };

    DuckCurve() { loadPreset (0); }

    static juce::StringArray presetNames() { return { "CLASSIC", "HARD", "SMOOTH", "LATE", "BOUNCE", "SAW", "GATE" }; }

    void loadPreset (int index)
    {
        switch (index)
        {
            case 0: points = { { 0.0f, 0.0f }, { 0.06f, 0.1f }, { 0.4f, 0.85f }, { 1.0f, 1.0f } }; break;  // sidechain de kick classique
            case 1: points = { { 0.0f, 0.0f }, { 0.2f, 0.0f }, { 0.26f, 1.0f }, { 1.0f, 1.0f } }; break;   // coupure franche
            case 2: points = { { 0.0f, 0.15f }, { 0.5f, 0.75f }, { 1.0f, 1.0f } }; break;                   // respiration douce
            case 3: points = { { 0.0f, 0.0f }, { 0.35f, 0.15f }, { 0.75f, 1.0f }, { 1.0f, 1.0f } }; break;  // remonte tard (gros pump)
            case 4: points = { { 0.0f, 0.0f }, { 0.3f, 1.0f }, { 0.5f, 0.35f }, { 0.75f, 1.0f }, { 1.0f, 1.0f } }; break;
            case 5: points = { { 0.0f, 0.0f }, { 1.0f, 1.0f } }; break;
            default: points = { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 0.52f, 1.0f }, { 1.0f, 1.0f } }; break; // moitié coupée
        }
        rebuild();
    }

    const std::vector<Point>& getPoints() const { return points; }

    void movePoint (int index, Point p)
    {
        if (index < 0 || index >= (int) points.size())
            return;
        p.y = juce::jlimit (0.0f, 1.0f, p.y);
        if (index == 0)
            p.x = 0.0f;
        else if (index == (int) points.size() - 1)
            p.x = 1.0f;
        else
            p.x = juce::jlimit (points[(size_t) index - 1].x + 0.01f, points[(size_t) index + 1].x - 0.01f, p.x);
        points[(size_t) index] = p;
        rebuild();
    }

    int addPoint (Point p)
    {
        if (points.size() >= 16)
            return -1;
        p.x = juce::jlimit (0.01f, 0.99f, p.x);
        p.y = juce::jlimit (0.0f, 1.0f, p.y);
        auto it = std::upper_bound (points.begin(), points.end(), p.x, [] (float x, const Point& q) { return x < q.x; });
        const int index = (int) (it - points.begin());
        points.insert (it, p);
        rebuild();
        return index;
    }

    void removePoint (int index)
    {
        if (index <= 0 || index >= (int) points.size() - 1)
            return;
        points.erase (points.begin() + index);
        rebuild();
    }

    float evaluate (float x) const
    {
        x = juce::jlimit (0.0f, 1.0f, x);
        for (size_t i = 1; i < points.size(); ++i)
            if (x <= points[i].x)
            {
                const auto& a = points[i - 1];
                const auto& b = points[i];
                const float t = b.x > a.x ? (x - a.x) / (b.x - a.x) : 1.0f;
                const float s = 0.5f - 0.5f * std::cos (t * juce::MathConstants<float>::pi);
                return a.y + (b.y - a.y) * s;
            }
        return points.back().y;
    }

    float lookup (double phase) const noexcept
    {
        const double p = juce::jlimit (0.0, 1.0, phase) * (curveTableSize - 1);
        const int i = juce::jlimit (0, curveTableSize - 2, (int) p);
        const float f = (float) (p - i);
        const float a = table[(size_t) i].load (std::memory_order_relaxed), b = table[(size_t) i + 1].load (std::memory_order_relaxed);
        return a + (b - a) * f;
    }

    uint32_t getVersion() const noexcept { return version.load(); }

    juce::String toString() const
    {
        juce::StringArray s;
        for (auto& p : points)
            s.add (juce::String (p.x, 4) + ":" + juce::String (p.y, 4));
        return s.joinIntoString (",");
    }

    void fromString (const juce::String& text)
    {
        juce::StringArray s;
        s.addTokens (text, ",", "");
        std::vector<Point> pts;
        for (auto& item : s)
            pts.push_back ({ juce::jlimit (0.0f, 1.0f, item.upToFirstOccurrenceOf (":", false, false).getFloatValue()),
                             juce::jlimit (0.0f, 1.0f, item.fromFirstOccurrenceOf (":", false, false).getFloatValue()) });
        if (pts.size() < 2 || pts.size() > 16)
            return;
        std::sort (pts.begin(), pts.end(), [] (const Point& a, const Point& b) { return a.x < b.x; });
        points = pts;
        points.front().x = 0.0f;
        points.back().x = 1.0f;
        rebuild();
    }

private:
    void rebuild()
    {
        for (int i = 0; i < curveTableSize; ++i)
            table[(size_t) i].store (evaluate ((float) i / (float) (curveTableSize - 1)), std::memory_order_relaxed);
        version.fetch_add (1);
    }

    std::vector<Point> points;
    std::array<std::atomic<float>, curveTableSize> table {};
    std::atomic<uint32_t> version { 0 };
};

//==============================================================================
/** Historique pour l'affichage défilant : crête d'entrée, de sortie et réduction de gain (dB) par tranche de ~5 ms. */
class History
{
public:
    static constexpr int size = 1024;

    void push (float inPeak, float outPeak, float grDb) noexcept
    {
        const int w = write.load (std::memory_order_relaxed);
        in[(size_t) w].store (inPeak, std::memory_order_relaxed);
        out[(size_t) w].store (outPeak, std::memory_order_relaxed);
        gr[(size_t) w].store (grDb, std::memory_order_relaxed);
        write.store ((w + 1) % size, std::memory_order_release);
    }

    int writeIndex() const noexcept { return write.load (std::memory_order_acquire); }
    float inAt (int i) const noexcept { return in[(size_t) wrap (i)].load (std::memory_order_relaxed); }
    float outAt (int i) const noexcept { return out[(size_t) wrap (i)].load (std::memory_order_relaxed); }
    float grAt (int i) const noexcept { return gr[(size_t) wrap (i)].load (std::memory_order_relaxed); }

private:
    static int wrap (int i) noexcept { return ((i % size) + size) % size; }
    std::array<std::atomic<float>, size> in {}, out {}, gr {};
    std::atomic<int> write { 0 };
};

//==============================================================================
/** Filtre de Linkwitz-Riley 24 dB/oct (deux Butterworth 2e ordre en série) : bas + haut = passe-tout. */
class LR4
{
public:
    void set (double fs, double hz) noexcept
    {
        const double w = std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, fs * 0.45, hz) / fs);
        const double k = std::sqrt (2.0), w2 = w * w, norm = 1.0 / (1.0 + k * w + w2);
        // passe-bas et passe-haut Butterworth 2e ordre (transformée bilinéaire)
        lb0 = (float) (w2 * norm);
        lb1 = 2.0f * lb0;
        hb0 = (float) norm;
        hb1 = -2.0f * hb0;
        a1 = (float) (2.0 * (w2 - 1.0) * norm);
        a2 = (float) ((1.0 - k * w + w2) * norm);
    }

    void reset() noexcept { std::fill (std::begin (s), std::end (s), 0.0f); }

    /** Sépare x en bas et haut. */
    void split (float x, float& low, float& high) noexcept
    {
        low = section (section (x, lb0, lb1, lb0, s[0], s[1]), lb0, lb1, lb0, s[2], s[3]);
        high = section (section (x, hb0, hb1, hb0, s[4], s[5]), hb0, hb1, hb0, s[6], s[7]);
    }

    /** Passe-tout de même phase que bas + haut (pour aligner une bande qui ne passe pas par ce filtre). */
    float allpass (float x) noexcept
    {
        const float low = section (section (x, lb0, lb1, lb0, s[8], s[9]), lb0, lb1, lb0, s[10], s[11]);
        const float high = section (section (x, hb0, hb1, hb0, s[12], s[13]), hb0, hb1, hb0, s[14], s[15]);
        return low + high;
    }

private:
    float section (float x, float b0, float b1, float b2, float& z1, float& z2) const noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    float lb0 = 0, lb1 = 0, hb0 = 1, hb1 = 0, a1 = 0, a2 = 0;
    float s[16] {};
};
} // namespace pump
