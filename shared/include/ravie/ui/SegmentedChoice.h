#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "RavieLookAndFeel.h"

namespace ravie::ui
{
/**
    Sélecteur à boutons (grille de cases) relié à un paramètre "choice" :
    une case par option, la case active est allumée.
*/
class SegmentedChoice : public juce::Component
{
public:
    SegmentedChoice (juce::RangedAudioParameter& param, int columns)
        : numColumns (columns),
          options (param.getAllValueStrings()),
          attachment (param, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
    {
        attachment.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace colours;
        for (int i = 0; i < options.size(); ++i)
        {
            auto cell = cellBounds (i).reduced (2.0f);
            const bool on = i == selected;
            const bool over = i == hovered;
            g.setColour (on ? accent : panelLight);
            g.fillRect (cell);
            g.setColour (on ? accentBright : (over ? accent : outlineStrong));
            g.drawRect (cell, 1.0f);
            g.setColour (on ? highlight : textDim);
            g.setFont (monoFont (12.0f, true));
            g.drawText (options[i], cell, juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = indexAt (e.position);
        if (i >= 0)
            attachment.setValueAsCompleteGesture ((float) i);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHovered (indexAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (-1); }

private:
    int rows() const { return (options.size() + numColumns - 1) / numColumns; }

    juce::Rectangle<float> cellBounds (int i) const
    {
        const float w = (float) getWidth() / (float) numColumns;
        const float h = (float) getHeight() / (float) rows();
        return { (float) (i % numColumns) * w, (float) (i / numColumns) * h, w, h };
    }

    int indexAt (juce::Point<float> p) const
    {
        for (int i = 0; i < options.size(); ++i)
            if (cellBounds (i).contains (p))
                return i;
        return -1;
    }

    void setHovered (int i)
    {
        if (i != hovered)
        {
            hovered = i;
            repaint();
        }
    }

    int numColumns;
    juce::StringArray options;
    juce::ParameterAttachment attachment;
    int selected = 0, hovered = -1;
};
} // namespace ravie::ui
