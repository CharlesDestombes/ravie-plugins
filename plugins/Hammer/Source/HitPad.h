#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include <functional>

/** Gros pad "HIT" : déclenche un kick pour l'écouter sans clavier ni clip. */
class HitPad : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onHit;

    void paint (juce::Graphics& g) override
    {
        using namespace ravie::ui;
        using namespace ravie::ui::colours;
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        g.setColour (panelLight.interpolatedWith (accent, flash));
        g.fillRect (r);

        // Bandes de signalisation en haut et en bas
        drawHazardStripes (g, r.withHeight (8.0f), accent.withAlpha (0.6f + 0.4f * flash), 10.0f);
        drawHazardStripes (g, r.withTop (r.getBottom() - 8.0f), accent.withAlpha (0.6f + 0.4f * flash), 10.0f);

        g.setColour (over ? accentBright : outlineStrong);
        g.drawRect (r, over ? 2.0f : 1.0f);

        g.setColour (highlight);
        g.setFont (monoFont (34.0f, true));
        g.drawText ("HIT", r.withTrimmedBottom (18.0f), juce::Justification::centred);
        g.setColour (flash > 0.2f ? highlight : textDim);
        g.setFont (monoFont (10.0f));
        g.drawText ("CLICK TO PLAY", r.withTrimmedTop (r.getHeight() * 0.5f + 16.0f).withHeight (14.0f), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        if (onHit)
            onHit();
        flash = 1.0f;
        startTimerHz (60);
        repaint();
    }

    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }

private:
    void timerCallback() override
    {
        flash *= 0.85f;
        if (flash < 0.01f)
        {
            flash = 0.0f;
            stopTimer();
        }
        repaint();
    }

    float flash = 0.0f;
    bool over = false;
};
