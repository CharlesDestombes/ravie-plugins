#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Pattern.h"

#include <functional>

/**
    Grille de pas façon piano-roll :
    - 13 lignes de notes (clic = choisir la note, re-clic sur la même note = silence, glisser pour dessiner)
    - ligne OCT (clic : 0 → haut → bas), GATE, ACC (accent), SLIDE (clic ou glisser pour peindre).
*/
class StepGrid : public juce::Component, private juce::Timer
{
public:
    StepGrid (std::function<acid::Pattern&()> getPattern, std::atomic<int>& playingStep, std::function<int()> getLength);
    ~StepGrid() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    enum class Row { note, octave, gate, accent, slide, ratchet, chance, none };

    struct Hit
    {
        int step = -1;
        Row row = Row::none;
        int note = 0;
    };

    void timerCallback() override;
    Hit hitTest (juce::Point<float>) const;
    void applyDrag (const Hit&);

    juce::Rectangle<float> noteArea() const;
    juce::Rectangle<float> controlRowArea (int rowIndex) const;
    float columnWidth() const;

    std::function<acid::Pattern&()> getPattern;
    acid::Pattern& pat() const { return getPattern(); }
    const acid::Pattern* lastPattern = nullptr;
    int dragInt = 0;
    std::atomic<int>& playingStep;
    std::function<int()> getLength;

    int lastPlayingStep = -2;
    uint32_t lastVersion = 0;
    int lastLength = -1;

    Row dragRow = Row::none;
    bool dragValue = false;     // valeur peinte pour GATE/ACC/SLIDE
    bool dragErase = false;     // en mode notes : on efface (silence) au lieu de dessiner
    int lastDragStep = -1;

    static constexpr float labelWidth = 52.0f;
    static constexpr int numControlRows = 6;
    static constexpr int numNoteRows = 13;
    static constexpr float controlRowHeight = 22.0f;
    static constexpr float gap = 8.0f;
    static constexpr float headerHeight = 18.0f; // numéros de pas
};
