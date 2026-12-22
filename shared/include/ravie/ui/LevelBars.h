#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <ravie/dsp/LevelMeter.h>

#include "RavieLookAndFeel.h"

#include <vector>

namespace ravie::ui
{
/** Barres de niveau verticales (-60 à +6 dB) avec leur valeur, pour le bord droit d'ETAU et LARYNX. */
class LevelBars : public juce::Component, private juce::Timer
{
public:
    struct Bar
    {
        juce::String name;
        const ravie::dsp::PeakMeter* meter;
        juce::Colour colour;
    };

    explicit LevelBars (std::vector<Bar> list) : bars (std::move (list)) { startTimerHz (30); }
    ~LevelBars() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        using namespace colours;
        auto area = getLocalBounds().toFloat();
        const float w = area.getWidth() / (float) bars.size();
        for (auto& b : bars)
        {
            auto cell = area.removeFromLeft (w).reduced (3.0f, 0.0f);
            const float level = juce::Decibels::gainToDecibels (b.meter->get(), -100.0f);
            g.setFont (monoFont (9.0f, true));
            g.setColour (level > 0.0f ? accentBright : textDim);
            g.drawText (level < -60.0f ? juce::String ("-") : juce::String (level, 1), cell.removeFromTop (13.0f), juce::Justification::centred);
            g.setColour (textDim);
            g.drawText (b.name, cell.removeFromBottom (14.0f), juce::Justification::centred);
            g.setColour (background);
            g.fillRect (cell);
            auto yOf = [&cell] (float d) { return cell.getBottom() - cell.getHeight() * juce::jlimit (0.0f, 1.0f, (d + 60.0f) / 66.0f); };
            g.setColour (b.colour);
            g.fillRect (cell.withTop (yOf (level)));
            g.setColour (outlineStrong);
            g.fillRect (cell.getX(), yOf (0.0f), cell.getWidth(), 1.0f);
            g.setColour (outline);
            g.drawRect (cell, 1.0f);
        }
    }

private:
    void timerCallback() override { repaint(); }
    std::vector<Bar> bars;
};
} // namespace ravie::ui
