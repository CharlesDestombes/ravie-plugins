#include "KickDisplay.h"
#include "PluginProcessor.h"

#include <ravie/ui/RavieLookAndFeel.h>

namespace
{
constexpr float minHz = 20.0f, maxHz = 8000.0f;
}

KickDisplay::KickDisplay (HammerAudioProcessor& p) : processor (p)
{
    engine.prepare (renderRate, 512);
    renderKick (processor.readParams());
    lastTriggerCount = processor.triggerCount.load();
    startTimerHz (30);
}

uint64_t KickDisplay::hashParams (const hammer::KickParams& p)
{
    const float values[] = { p.tuneSt, p.keyTrack ? 1.0f : 0.0f, p.pitchStartSt, p.pitchTimeMs, p.pitchCurve, p.tailDropSt,
                             p.attackMs, p.holdMs, p.tailMs, p.tailShape, p.wave, p.click, p.clickTone, p.drive, p.bite,
                             p.biteFreq, (float) p.type, p.amount, p.toneHz, p.crush, p.outputDb, p.clip ? 1.0f : 0.0f,
                             p.focusHz, p.smash, p.sub };
    uint64_t h = 1469598103934665603ull;
    for (float v : values)
    {
        uint32_t bits;
        std::memcpy (&bits, &v, sizeof (bits));
        h = (h ^ bits) * 1099511628211ull;
    }
    return h;
}

void KickDisplay::renderKick (const hammer::KickParams& p)
{
    shown = p;
    lastHash = hashParams (p);

    const int total = (int) (renderRate * juce::jmin (3.0f, p.totalLengthMs() * 0.001f + 0.03f));
    samples.assign ((size_t) total, 0.0f);

    engine.reset();
    engine.setParams (p);
    engine.trigger (36, 1.0f);

    // Compense la latence du suréchantillonnage pour aligner la forme d'onde sur t = 0
    const int latency = (int) std::round (engine.getLatencySamples());
    std::vector<float> scratch (512);
    int written = -latency;
    while (written < total)
    {
        engine.process (scratch.data(), 512);
        for (int i = 0; i < 512; ++i, ++written)
            if (written >= 0 && written < total)
                samples[(size_t) written] = scratch[(size_t) i];
    }

    float peak = 0.0f;
    for (float s : samples)
        peak = juce::jmax (peak, std::abs (s));
    peakDb = juce::Decibels::gainToDecibels (peak, -100.0f);
}

void KickDisplay::timerCallback()
{
    const auto p = processor.readParams();
    if (hashParams (p) != lastHash)
        renderKick (p);

    const int count = processor.triggerCount.load (std::memory_order_relaxed);
    if (count != lastTriggerCount)
    {
        lastTriggerCount = count;
        triggerTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
    }
    repaint();
}

void KickDisplay::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;

    auto area = getLocalBounds().toFloat();
    auto info = area.removeFromTop (18.0f);
    auto timeAxis = area.removeFromBottom (14.0f);
    auto r = area.withTrimmedLeft (4.0f).withTrimmedRight (40.0f);

    g.setColour (background);
    g.fillRect (r);

    const float lengthSec = (float) samples.size() / (float) renderRate;
    auto xForTime = [&] (float t) { return r.getX() + r.getWidth() * t / lengthSec; };

    // --- Zones attaque / maintien / queue ---
    const float a = shown.attackMs * 0.001f, h = shown.holdMs * 0.001f;
    g.setColour (panelLight.withAlpha (0.6f));
    g.fillRect (juce::Rectangle<float> (xForTime (0.0f), r.getY(), xForTime (a + h) - xForTime (0.0f), r.getHeight()));
    const float dash[] = { 3.0f, 3.0f };
    g.setColour (outlineStrong);
    for (float t : { a + h, a + h + shown.tailMs * 0.001f })
        g.drawDashedLine ({ xForTime (t), r.getY(), xForTime (t), r.getBottom() }, dash, 2, 1.0f);

    // --- Forme d'onde (min / max par pixel) ---
    const int width = (int) r.getWidth();
    const float cy = r.getCentreY();
    const float halfH = r.getHeight() * 0.46f;
    juce::Path wave;
    for (int px = 0; px < width && ! samples.empty(); ++px)
    {
        const size_t i0 = (size_t) ((double) px / width * (double) samples.size());
        const size_t i1 = juce::jmax (i0 + 1, (size_t) ((double) (px + 1) / width * (double) samples.size()));
        float lo = 1.0f, hi = -1.0f;
        for (size_t i = i0; i < juce::jmin (i1, samples.size()); ++i)
        {
            lo = juce::jmin (lo, samples[i]);
            hi = juce::jmax (hi, samples[i]);
        }
        // Remplissage depuis l'axe central (forme d'onde "pleine")
        hi = juce::jlimit (0.0f, 1.0f, juce::jmax (hi, 0.0f));
        lo = juce::jlimit (-1.0f, 0.0f, juce::jmin (lo, 0.0f));
        wave.addRectangle (r.getX() + (float) px, cy - hi * halfH, 1.0f, juce::jmax (1.0f, (hi - lo) * halfH));
    }
    g.setGradientFill (juce::ColourGradient (accentBright, 0.0f, r.getY(), accent.withAlpha (0.7f), 0.0f, cy, true));
    g.fillPath (wave);
    g.setColour (outline);
    g.drawHorizontalLine ((int) cy, r.getX(), r.getRight());

    // --- Courbe de pitch (échelle log à droite) ---
    const float baseHz = 440.0f * std::exp2 ((36.0f + shown.tuneSt - 69.0f) / 12.0f);
    auto yForHz = [&] (float hz)
    {
        const float n = std::log (juce::jlimit (minHz, maxHz, hz) / minHz) / std::log (maxHz / minHz);
        return r.getBottom() - n * r.getHeight();
    };
    juce::Path pitch;
    for (int px = 0; px <= width; px += 2)
    {
        const float t = (float) px / (float) width * lengthSec;
        const float hz = baseHz * std::exp2 (shown.pitchOffsetAt (t) / 12.0f);
        const float x = r.getX() + (float) px, y = yForHz (hz);
        if (px == 0)
            pitch.startNewSubPath (x, y);
        else
            pitch.lineTo (x, y);
    }
    g.setColour (highlight.withAlpha (0.25f));
    g.strokePath (pitch, juce::PathStrokeType (4.0f));
    g.setColour (highlight);
    g.strokePath (pitch, juce::PathStrokeType (1.5f));

    g.setFont (monoFont (9.0f));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f })
    {
        const float y = yForHz (hz);
        g.setColour (outline);
        g.drawHorizontalLine ((int) y, r.getRight() - 6.0f, r.getRight());
        g.setColour (textDim);
        g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "K" : juce::String ((int) hz),
                    juce::Rectangle<float> (r.getRight() + 4.0f, y - 6.0f, 34.0f, 12.0f), juce::Justification::centredLeft);
    }

    // --- Tête de lecture après une frappe ---
    const double since = juce::Time::getMillisecondCounterHiRes() * 0.001 - triggerTime;
    if (since >= 0.0 && since < lengthSec)
    {
        const float x = xForTime ((float) since);
        g.setColour (highlight.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float> (r.getX(), r.getY(), x - r.getX(), r.getHeight()));
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (x - 1.0f, r.getY(), 2.0f, r.getHeight()));
    }

    g.setColour (outlineStrong);
    g.drawRect (r, 1.0f);

    // --- Échelle de temps ---
    g.setColour (textDim);
    const float step = lengthSec > 1.2f ? 0.25f : (lengthSec > 0.5f ? 0.1f : 0.05f);
    for (float t = 0.0f; t <= lengthSec; t += step)
        g.drawText (juce::String (juce::roundToInt (t * 1000.0f)), juce::Rectangle<float> (xForTime (t) - 20.0f, timeAxis.getY() + 1.0f, 40.0f, 12.0f),
                    juce::Justification::centred);

    // --- Infos ---
    const float endHz = baseHz * std::exp2 (-shown.tailDropSt / 12.0f);
    const float startHz = baseHz * std::exp2 (shown.pitchStartSt / 12.0f);
    g.setFont (monoFont (10.0f, true));
    g.setColour (text);
    g.drawText ("LEN " + juce::String (juce::roundToInt (shown.totalLengthMs())) + " MS   PITCH "
                    + juce::String (juce::roundToInt (startHz)) + " > " + juce::String (juce::roundToInt (baseHz)) + " > "
                    + juce::String (juce::roundToInt (endHz)) + " HZ   PEAK " + juce::String (peakDb, 1) + " DB",
                info.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    g.setColour (textDim);
    g.drawText ("C1 / KEYTRACK " + juce::String (shown.keyTrack ? "ON" : "OFF"), info.withTrimmedRight (40.0f), juce::Justification::centredRight);
}
