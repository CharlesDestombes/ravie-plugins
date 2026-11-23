#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "TriggerPattern.h"

#include <functional>

/**
    Rangée de 16 pas : clic = rien → TRIG → ACCENT → rien.
    Glisser recopie l'état du premier pas cliqué sur les pas survolés.
*/
class TriggerRow : public juce::Component, private juce::Timer
{
public:
    TriggerRow (acidfilter::TriggerPattern&, std::atomic<int>& playingStep, std::function<int()> getLength);
    ~TriggerRow() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    int stepAt (float x) const;
    juce::Rectangle<float> cellArea (int step) const;

    acidfilter::TriggerPattern& pattern;
    std::atomic<int>& playingStep;
    std::function<int()> getLength;

    acidfilter::StepState paintState = acidfilter::StepState::off;
    int lastStep = -1, lastPlaying = -2, lastLength = -1;
    uint32_t lastVersion = 0;

    static constexpr float labelWidth = 52.0f;
    static constexpr float headerHeight = 16.0f;
};
