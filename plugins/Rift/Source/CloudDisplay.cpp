#include "CloudDisplay.h"
#include "PluginProcessor.h"

#include <ravie/ui/RavieLookAndFeel.h>

namespace
{
constexpr float pitchRange = 30.0f; // demi-tons affichés de part et d'autre du centre
}

CloudDisplay::CloudDisplay (RiftAudioProcessor& p) : processor (p)
{
    startTimerHz (30);
}

void CloudDisplay::timerCallback()
{
    const int count = processor.visStutter.load (std::memory_order_relaxed);
    if (count != lastStutterCount)
    {
        lastStutterCount = count;
        stutterFlash = 1.0f;
    }
    stutterFlash *= 0.8f;

    // Fait vieillir les traces, puis ajoute la position actuelle de chaque grain
    for (auto& pt : particles)
        pt.life *= 0.93f;

    for (auto& packed : processor.visGrains)
    {
        const auto gr = rift::GrainEngine::unpack (packed.load (std::memory_order_relaxed));
        if (! gr.active)
            continue;
        auto& pt = particles[nextParticle];
        nextParticle = (nextParticle + 1) % particles.size();
        pt = { gr.age, gr.pitch, std::sin (juce::MathConstants<float>::pi * gr.phase), gr.reverse };
    }

    repaint();
}

void CloudDisplay::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;

    auto area = getLocalBounds().toFloat();
    auto labels = area.removeFromBottom (14.0f);
    auto r = area.withTrimmedLeft (30.0f);

    const bool frozen = processor.visFrozen.load (std::memory_order_relaxed);
    const int writePos = processor.visWritePos.load (std::memory_order_relaxed);
    const int size = juce::jmax (1, processor.visBufferSize.load (std::memory_order_relaxed));
    const float cy = r.getCentreY();

    g.setColour (background);
    g.fillRect (r);

    // --- Forme d'onde capturée (miroir autour du centre) ---
    const int width = (int) r.getWidth();
    const auto waveColour = frozen ? accent.withAlpha (0.45f) : outlineStrong.withAlpha (0.8f);
    g.setColour (waveColour);
    for (int px = 0; px < width; ++px)
    {
        const float age = 1.0f - (float) px / (float) width;
        long long idx = (long long) writePos - (long long) (age * (float) size);
        idx %= size;
        if (idx < 0)
            idx += size;
        const int bin = (int) (idx * RiftAudioProcessor::numPeakBins / size);
        const float peak = juce::jmin (1.0f, processor.peaks[(size_t) bin].load (std::memory_order_relaxed));
        const float h = peak * r.getHeight() * 0.42f;
        g.fillRect (r.getX() + (float) px, cy - h, 1.0f, juce::jmax (1.0f, 2.0f * h));
    }

    // --- Grille de hauteur ---
    g.setFont (monoFont (9.0f));
    for (int st : { -24, -12, 0, 12, 24 })
    {
        const float y = cy - (float) st / pitchRange * (r.getHeight() * 0.5f - 6.0f);
        g.setColour (st == 0 ? outline.brighter (0.2f) : outline);
        const float dash[] = { 2.0f, 4.0f };
        g.drawDashedLine ({ r.getX(), y, r.getRight(), y }, dash, 2, 1.0f);
        g.setColour (textDim);
        g.drawText ((st > 0 ? "+" : "") + juce::String (st), juce::Rectangle<float> (0.0f, y - 6.0f, 26.0f, 12.0f),
                    juce::Justification::centredRight);
    }

    // --- Traces des grains passés ---
    for (const auto& pt : particles)
    {
        if (pt.life < 0.02f)
            continue;
        const float x = r.getRight() - pt.age * r.getWidth();
        const float y = cy - juce::jlimit (-pitchRange, pitchRange, pt.pitch) / pitchRange * (r.getHeight() * 0.5f - 6.0f);
        g.setColour ((pt.reverse ? highlight : accent).withAlpha (0.55f * pt.life));
        g.fillRect (juce::Rectangle<float> (3.0f, 3.0f).withCentre ({ x, y }));
    }

    // --- Grains ---
    for (auto& packed : processor.visGrains)
    {
        const auto gr = rift::GrainEngine::unpack (packed.load (std::memory_order_relaxed));
        if (! gr.active)
            continue;

        const float x = r.getRight() - gr.age * r.getWidth();
        const float y = cy - juce::jlimit (-pitchRange, pitchRange, gr.pitch) / pitchRange * (r.getHeight() * 0.5f - 6.0f);
        const float env = std::sin (juce::MathConstants<float>::pi * gr.phase);
        const auto colour = gr.reverse ? highlight : accentBright;

        // Traînée : le chemin déjà lu par le grain
        const float trail = juce::jlimit (2.0f, 120.0f, gr.length * r.getWidth() * gr.phase);
        const float x0 = gr.reverse ? x + trail : x - trail;
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.0f), x0, y, colour.withAlpha (0.55f * env), x, y, false));
        g.fillRect (juce::Rectangle<float> (juce::jmin (x0, x), y - 1.0f, std::abs (x - x0), 2.0f));

        const float radius = 2.5f + 3.0f * env;
        g.setColour (colour.withAlpha (0.25f * env));
        g.fillEllipse (juce::Rectangle<float> (radius * 4.0f, radius * 4.0f).withCentre ({ x, y }));
        g.setColour (colour.withAlpha (0.4f + 0.6f * env));
        g.fillRect (juce::Rectangle<float> (radius * 1.4f, radius * 1.4f).withCentre ({ x, y }));
    }

    // --- Repère "maintenant" ---
    g.setColour (accent);
    g.fillRect (juce::Rectangle<float> (r.getRight() - 2.0f, r.getY(), 2.0f, r.getHeight()));

    // --- Échelle de temps ---
    g.setColour (textDim);
    for (int s = 0; s <= 6; ++s)
    {
        const float x = r.getRight() - (float) s / 6.0f * r.getWidth();
        if (s == 0)
            g.drawText ("NOW", juce::Rectangle<float> (x - 48.0f, labels.getY() + 1.0f, 48.0f, 12.0f), juce::Justification::centredRight);
        else
            g.drawText ("-" + juce::String (s) + "S", juce::Rectangle<float> (x - 24.0f, labels.getY() + 1.0f, 48.0f, 12.0f),
                        juce::Justification::centred);
    }

    // --- États ---
    if (frozen)
    {
        auto tag = juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 8.0f, 74.0f, 18.0f);
        g.setColour (accent);
        g.fillRect (tag);
        g.setColour (highlight);
        g.setFont (monoFont (11.0f, true));
        g.drawText ("FROZEN", tag, juce::Justification::centred);
    }

    g.setColour (outlineStrong.interpolatedWith (highlight, stutterFlash));
    g.drawRect (r, 1.0f + 2.0f * stutterFlash);
}
