#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>

#include "PluginProcessor.h"

/** Éditeur des niveaux du gate : on dessine les barres à la souris (clic droit = on/off). */
class StepLevelEditor : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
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
    static constexpr float labelW = 70.0f, rowH = 22.0f;
    juce::Rectangle<float> columns() const { return getLocalBounds().toFloat().withTrimmedLeft (labelW); }
    juce::Rectangle<float> barsArea() const { return columns().withTrimmedTop (16.0f).withTrimmedBottom (2.0f * rowH + 8.0f); }
    juce::Rectangle<float> ratchetRow() const { return columns().removeFromBottom (2.0f * rowH + 4.0f).removeFromTop (rowH); }
    juce::Rectangle<float> chanceRow() const { return columns().removeFromBottom (rowH); }
    int stepAt (float x) const;

    StrobeAudioProcessor& processor;
    int lastPlaying = -2, lastLength = -1, lastToggled = -1;
    uint32_t lastVersion = 0;
    bool lastStereo = false;
    int dragRow = 0, dragValue = 1;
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

class StrobeAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StrobeAudioProcessorEditor (StrobeAudioProcessor&);
    ~StrobeAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    StrobeAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    std::array<ravie::ui::Knob, 6> gateKnobs; // length swing smooth duty depth split
    std::array<ravie::ui::Knob, 3> pumpKnobs; // pdepth mix output
    ravie::ui::Choice rateChoice, pumpRateChoice, pumpSourceChoice;
    ravie::ui::Toggle stereoToggle;
    ravie::ui::Choice gateModeChoice;
    ravie::ui::Knob resoKnob;
    std::array<juce::TextButton, StrobeAudioProcessor::numBanks> bankButtons;
    int shownBank = -1, shownSelected = -1;
    void timerCallback() override;
    juce::OwnedArray<juce::TextButton> gatePresetButtons, curvePresetButtons;

    StepLevelEditor steps;
    CurveEditor curve;
    juce::Rectangle<int> gatePanel, pumpPanel, controlPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StrobeAudioProcessorEditor)
};
