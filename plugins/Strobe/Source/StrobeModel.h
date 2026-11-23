#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace strobe
{
constexpr int maxSteps = 32;
constexpr int curveTableSize = 512;

//==============================================================================
/** Niveaux des 32 pas du gate (0..1), lisibles sans verrou par l'audio. */
class GatePattern
{
public:
    GatePattern() { loadPreset (0); }

    float get (int i) const noexcept { return levels[(size_t) i].load (std::memory_order_relaxed); }
    void set (int i, float v) noexcept
    {
        levels[(size_t) i].store (juce::jlimit (0.0f, 1.0f, v), std::memory_order_relaxed);
        version.fetch_add (1, std::memory_order_relaxed);
    }
    uint32_t getVersion() const noexcept { return version.load (std::memory_order_relaxed); }

    static juce::StringArray presetNames() { return { "TRANCE A", "TRANCE B", "16THS", "OFFBEAT", "RANDOM", "CLEAR" }; }

    void loadPreset (int index)
    {
        static const char* lines[] = {
            "x.xx.x.xx.xx.x.xx.xx.x.xx.xx.x.x", // TRANCE A : le classique
            "xx.x.xx.x.xxx.x.xx.x.xx.x.xxx.x.", // TRANCE B
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", // 16THS (avec accents)
            ".x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x", // OFFBEAT
        };
        if (index == 4)
        {
            juce::Random r;
            for (int i = 0; i < maxSteps; ++i)
                set (i, r.nextFloat() < 0.3f ? 0.0f : 0.4f + 0.6f * r.nextFloat());
            return;
        }
        for (int i = 0; i < maxSteps; ++i)
        {
            float v = 0.0f;
            if (index < 4 && lines[index][i] == 'x')
                v = (index == 2 && i % 4 != 0) ? 0.7f : 1.0f;
            set (i, v);
        }
    }

    juce::String toString() const
    {
        juce::StringArray s;
        for (int i = 0; i < maxSteps; ++i)
            s.add (juce::String (get (i), 3));
        return s.joinIntoString (",");
    }

    void fromString (const juce::String& text)
    {
        juce::StringArray s;
        s.addTokens (text, ",", "");
        for (int i = 0; i < juce::jmin (maxSteps, s.size()); ++i)
            set (i, s[i].getFloatValue());
    }

private:
    std::array<std::atomic<float>, maxSteps> levels {};
    std::atomic<uint32_t> version { 0 };
};

//==============================================================================
/**
    Courbe de pump dessinée à la main : points (x = position dans la période, y = volume),
    interpolation cosinus (douce, sans dépassement). Côté audio, on lit une table précalculée.
*/
class PumpCurve
{
public:
    struct Point
    {
        float x, y;
    };

    PumpCurve() { loadPreset (0); }

    static juce::StringArray presetNames() { return { "DUCK", "HARD", "BOUNCE", "SAW", "FLAT" }; }

    void loadPreset (int index)
    {
        switch (index)
        {
            case 0: points = { { 0.0f, 0.0f }, { 0.08f, 0.15f }, { 0.35f, 0.8f }, { 1.0f, 1.0f } }; break;  // sidechain classique
            case 1: points = { { 0.0f, 0.0f }, { 0.18f, 0.0f }, { 0.25f, 1.0f }, { 1.0f, 1.0f } }; break;  // coupure franche
            case 2: points = { { 0.0f, 0.0f }, { 0.3f, 1.0f }, { 0.5f, 0.35f }, { 0.75f, 1.0f }, { 1.0f, 1.0f } }; break;
            case 3: points = { { 0.0f, 0.0f }, { 1.0f, 1.0f } }; break;
            default: points = { { 0.0f, 1.0f }, { 1.0f, 1.0f } }; break;
        }
        rebuild();
    }

    const std::vector<Point>& getPoints() const { return points; }

    /** Déplace un point ; les extrémités restent en x = 0 et x = 1. */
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

    /** Ajoute un point et renvoie son index (ou -1 si la courbe est pleine). */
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

    /** Valeur interpolée (côté interface). */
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

    /** Valeur côté audio (table, interpolation linéaire). */
    float lookup (double phase) const noexcept
    {
        const double p = phase * (curveTableSize - 1);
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
            pts.push_back ({ item.upToFirstOccurrenceOf (":", false, false).getFloatValue(),
                             item.fromFirstOccurrenceOf (":", false, false).getFloatValue() });
        if (pts.size() >= 2)
        {
            points = pts;
            points.front().x = 0.0f;
            points.back().x = 1.0f;
            rebuild();
        }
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
} // namespace strobe
