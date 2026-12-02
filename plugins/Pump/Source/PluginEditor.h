#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

#include "PluginProcessor.h"

/** Affichage défilant (entrée, sortie, réduction de gain), courbe de transfert et mètres. */
class PumpDisplay : public juce::Component, private juce::Timer
{
public:
    explicit PumpDisplay (PumpAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~PumpDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    void paintHistory (juce::Graphics&, juce::Rectangle<float>);
    void paintTransfer (juce::Graphics&, juce::Rectangle<float>);
    void paintMeters (juce::Graphics&, juce::Rectangle<float>);
    PumpAudioProcessor& processor;
};

/** Éditeur de la courbe de ducking : glisser les points, clic dans le vide = ajouter, double-clic = supprimer. */
class DuckCurveEditor : public juce::Component, private juce::Timer
{
public:
    explicit DuckCurveEditor (PumpAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~DuckCurveEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (8.0f, 8.0f); }
    juce::Point<float> toScreen (pump::DuckCurve::Point p) const;
    pump::DuckCurve::Point fromScreen (juce::Point<float> s) const;
    int hitPoint (juce::Point<float> s) const;
    void edited() { processor.curvePreset.store (-1); }

    PumpAudioProcessor& processor;
    int dragging = -1;
};

class PumpAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PumpAudioProcessorEditor (PumpAudioProcessor&);
    ~PumpAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    PumpAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::Choice sourceChoice, detectChoice, trigChoice, rateChoice;
    ravie::ui::Toggle listenToggle, mbandToggle;
    std::array<ravie::ui::Knob, 7> compKnobs;  // thresh ratio attack release knee lookahead makeup
    std::array<ravie::ui::Knob, 2> detKnobs;   // hpf lpf
    std::array<ravie::ui::Knob, 2> duckKnobs;  // depth sens
    std::array<ravie::ui::Knob, 5> bandKnobs;  // xlow xhigh alow amid ahigh
    std::array<ravie::ui::Knob, 2> outKnobs;   // mix output
    juce::ComboBox curveBox;
    juce::Label curveLabel;
    ravie::ui::FactoryPresetPicker presetPicker;

    PumpDisplay display;
    DuckCurveEditor curveEditor;
    juce::Rectangle<int> displayPanel, compPanel, detPanel, outPanel, duckPanel, bandPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PumpAudioProcessorEditor)
};
