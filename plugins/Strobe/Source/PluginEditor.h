#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>

#include "PluginProcessor.h"

/** Éditeur des niveaux du gate : on dessine les barres à la souris (clic droit = on/off). */
class StepLevelEditor : public juce::Component, private juce::Timer
{
public:
    explicit StepLevelEditor (StrobeAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~StepLevelEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void paintAt (juce::Point<float>, bool toggle);
    juce::Rectangle<float> barsArea() const { return getLocalBounds().toFloat().withTrimmedTop (16.0f); }

    StrobeAudioProcessor& processor;
    int lastPlaying = -2, lastLength = -1, lastToggled = -1;
    uint32_t lastVersion = 0;
    bool lastStereo = false;
};

/** Éditeur de la courbe de pump : glisser les points, clic dans le vide = ajouter, double-clic = supprimer. */
class CurveEditor : public juce::Component, private juce::Timer
{
public:
    explicit CurveEditor (StrobeAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~CurveEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (8.0f, 8.0f); }
    juce::Point<float> toScreen (strobe::PumpCurve::Point p) const;
    strobe::PumpCurve::Point fromScreen (juce::Point<float> s) const;
    int hitPoint (juce::Point<float> s) const;

    StrobeAudioProcessor& processor;
    int dragging = -1;
};

class StrobeAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit StrobeAudioProcessorEditor (StrobeAudioProcessor&);
    ~StrobeAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    StrobeAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    std::array<ravie::ui::Knob, 5> gateKnobs; // length swing smooth duty depth
    std::array<ravie::ui::Knob, 3> pumpKnobs; // pdepth mix output
    ravie::ui::Choice rateChoice, pumpRateChoice;
    ravie::ui::Toggle stereoToggle;
    juce::OwnedArray<juce::TextButton> gatePresetButtons, curvePresetButtons;

    StepLevelEditor steps;
    CurveEditor curve;
    juce::Rectangle<int> gatePanel, pumpPanel, controlPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StrobeAudioProcessorEditor)
};
