#include "ResponseDisplay.h"

#include <ravie/ui/RavieLookAndFeel.h>

namespace
{
constexpr float minHz = 20.0f, maxHz = 20000.0f;
constexpr float meterWidth = 14.0f;
} // namespace

ResponseDisplay::ResponseDisplay (std::function<State()> fn) : getState (std::move (fn))
{
    fftData.resize ((size_t) fftSize * 2, 0.0f);
    magnitudesDb.resize ((size_t) fftSize / 2 + 1, minDb);
    filter.prepare (displaySampleRate);
    setOpaque (false);
    startTimerHz (30);
}

juce::Rectangle<float> ResponseDisplay::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (34.0f).withTrimmedRight (meterWidth + 14.0f).withTrimmedBottom (16.0f).reduced (0.0f, 4.0f);
}

float ResponseDisplay::xForFrequency (float hz) const
{
    const auto r = plotArea();
    return r.getX() + r.getWidth() * std::log (hz / minHz) / std::log (maxHz / minHz);
}

float ResponseDisplay::yForDecibels (float db) const
{
    const auto r = plotArea();
    return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, r.getBottom(), r.getY());
}

void ResponseDisplay::resized() { computeResponse (current); }

void ResponseDisplay::timerCallback()
{
    const auto s = getState();
    const bool changed = std::abs (s.cutoffHz - current.cutoffHz) > 0.5f || std::abs (s.k - current.k) > 0.001f
                      || std::abs (s.envelope - current.envelope) > 0.002f || std::abs (s.baseCutoff - current.baseCutoff) > 0.5f
                      || s.mode != current.mode || std::abs (s.svfQ - current.svfQ) > 0.001f || curve.isEmpty();
    current = s;
    if (changed)
    {
        computeResponse (s);
        repaint();
    }
}

void ResponseDisplay::computeResponse (const State& s)
{
    // Réponse impulsionnelle de la version linéaire du filtre
    filter.reset();
    filter.setCutoff (juce::jlimit (20.0f, displaySampleRate * 0.45f, s.cutoffHz));
    filter.setResonance (s.k);
    filter.setSaturation (0.0f);

    std::fill (fftData.begin(), fftData.end(), 0.0f);
    for (int n = 0; n < fftSize; ++n)
        fftData[(size_t) n] = filter.process (n == 0 ? 1.0f : 0.0f) * s.makeup;

    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);
    for (size_t b = 0; b < magnitudesDb.size(); ++b)
        magnitudesDb[b] = juce::Decibels::gainToDecibels (fftData[b], -100.0f);

    // Courbe (échantillonnée en log-fréquence)
    curve.clear();
    const auto r = plotArea();
    if (r.isEmpty())
        return;

    const int points = juce::jmax (2, (int) r.getWidth());
    for (int p = 0; p <= points; ++p)
    {
        const float hz = minHz * std::pow (maxHz / minHz, (float) p / (float) points);
        const float binF = hz / displaySampleRate * (float) fftSize;
        const int b0 = juce::jlimit (0, (int) magnitudesDb.size() - 2, (int) binF);
        const float frac = binF - (float) b0;
        float db = magnitudesDb[(size_t) b0] + (magnitudesDb[(size_t) b0 + 1] - magnitudesDb[(size_t) b0]) * frac;
        if (s.mode > 0)
        {
            // HP / BP : réponse exacte du filtre à variable d'état, w = f / fc
            const float w = hz / juce::jmax (1.0f, s.svfHz);
            const float re = 1.0f - w * w, im = w / s.svfQ;
            const float mag = (s.mode == 1 ? w * w : w * s.svfBandGain) / std::sqrt (re * re + im * im);
            db = juce::Decibels::gainToDecibels (mag, -100.0f);
        }
        const float x = r.getX() + r.getWidth() * (float) p / (float) points;
        const float y = yForDecibels (db);
        if (p == 0)
            curve.startNewSubPath (x, y);
        else
            curve.lineTo (x, y);
    }
}

void ResponseDisplay::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;

    const auto r = plotArea();

    // Fond "écran"
    g.setColour (background);
    g.fillRect (r);

    // Grille fréquences
    g.setFont (monoFont (9.0f));
    const float gridHz[] = { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
    for (int i = 0; i < 8; ++i)
    {
        const float hz = gridHz[i];
        const float x = xForFrequency (hz);
        const bool major = i == 1 || i == 4 || i == 7;
        g.setColour (major ? outline.brighter (0.15f) : outline);
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        g.setColour (textDim);
        g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "K" : juce::String ((int) hz),
                    juce::Rectangle<float> (x - 20.0f, r.getBottom() + 2.0f, 40.0f, 12.0f), juce::Justification::centred);
    }

    // Grille dB
    for (int step = -2; step <= 2; ++step)
    {
        const float db = 12.0f * (float) step;
        const float y = yForDecibels (db);
        g.setColour (step == 0 ? outlineStrong : outline);
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (textDim);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (0.0f, y - 6.0f, 30.0f, 12.0f),
                    juce::Justification::centredRight);
    }

    // Repère du potard CUTOFF
    {
        const float x = xForFrequency (juce::jlimit (minHz, maxHz, current.baseCutoff));
        const float dash[] = { 3.0f, 3.0f };
        g.setColour (textDim);
        g.drawDashedLine (juce::Line<float> (x, r.getY(), x, r.getBottom()), dash, 2, 1.0f);
    }

    // Courbe : remplissage + trait
    if (! curve.isEmpty())
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (r.toNearestInt());

        auto fill = curve;
        fill.lineTo (r.getRight(), r.getBottom());
        fill.lineTo (r.getX(), r.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.35f), 0.0f, r.getY(),
                                                 accent.withAlpha (0.02f), 0.0f, r.getBottom(), false));
        g.fillPath (fill);

        g.setColour (accent.withAlpha (0.35f));
        g.strokePath (curve, juce::PathStrokeType (5.0f));
        g.setColour (accentBright);
        g.strokePath (curve, juce::PathStrokeType (1.8f));
    }

    g.setColour (outlineStrong);
    g.drawRect (r, 1.0f);

    // Vu-mètre d'enveloppe (segments)
    auto meter = juce::Rectangle<float> (r.getRight() + 10.0f, r.getY(), meterWidth, r.getHeight());
    constexpr int segments = 16;
    const float segH = meter.getHeight() / (float) segments;
    const int lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, current.envelope) * segments);
    for (int sgm = 0; sgm < segments; ++sgm)
    {
        auto cell = juce::Rectangle<float> (meter.getX(), meter.getBottom() - (float) (sgm + 1) * segH, meter.getWidth(), segH).reduced (0.0f, 1.0f);
        g.setColour (sgm < lit ? (sgm >= segments - 3 ? highlight : accent) : panelLight);
        g.fillRect (cell);
    }
    g.setColour (textDim);
    g.drawText ("ENV", juce::Rectangle<float> (meter.getX() - 6.0f, r.getBottom() + 2.0f, meterWidth + 12.0f, 12.0f), juce::Justification::centred);
}
