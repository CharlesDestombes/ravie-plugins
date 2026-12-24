#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/ui/SegmentedChoice.h>

#include "PluginProcessor.h"

/** Courbes de la montée (filtre du souffle, hauteur, volume), coups du roulement, position et impact. */
class RiseDisplay : public juce::Component, private juce::Timer
{
public:
    explicit RiseDisplay (SurgeAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~RiseDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override
    {
        const int c = processor.impacts.load();
        if (c != lastImpacts)
        {
            lastImpacts = c;
            flash = 1.0f;
        }
        flash *= 0.9f;
        repaint();
    }

    SurgeAudioProcessor& processor;
    int lastImpacts = 0;
    float flash = 0.0f;
};

class SurgeAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SurgeAudioProcessorEditor (SurgeAudioProcessor&);
    ~SurgeAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    SurgeAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::Choice triggerChoice, lengthChoice, phraseChoice, keyChoice;
    ravie::ui::Toggle linkToggle, armedToggle;
    ravie::ui::Choice everyChoice, fallLengthChoice, detuneTypeChoice;
    ravie::ui::Knob skipKnob, fallKnob;
    ravie::ui::Knob curveKnob, outputKnob;
    std::array<ravie::ui::Knob, 2> impactKnobs; // level decay
    std::array<ravie::ui::Knob, 4> noiseKnobs;  // level from to reso
    std::array<ravie::ui::Knob, 3> toneKnobs;   // level rise detune
    std::array<ravie::ui::Knob, 2> motionKnobs; // tremolo width
    std::array<ravie::ui::Knob, 4> rollKnobs;   // level pitch decay build
    ravie::ui::FactoryPresetPicker presetPicker;

    // Roulement : RAMP / GRID, grille de 16 pas, motifs tout faits
    std::unique_ptr<ravie::ui::SegmentedChoice> rollMode;
    std::unique_ptr<ravie::ui::StepStateRow> rollGrid;
    juce::ComboBox patternBox;
    juce::Label rollModeLabel;
    juce::Rectangle<int> rollPanel, rollHelpArea;
    juce::String rollHelp;

    RiseDisplay display;
    juce::Rectangle<int> displayPanel, triggerPanel, impactPanel, noisePanel, tonePanel, motionPanel, outPanel, dropsPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SurgeAudioProcessorEditor)
};
