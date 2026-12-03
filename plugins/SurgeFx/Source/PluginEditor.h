#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

#include "PluginProcessor.h"

/** Courbes de la montée (passe-haut, réverbe, trou avant le drop), position et drop. */
class BuildDisplay : public juce::Component, private juce::Timer
{
public:
    explicit BuildDisplay (SurgeFxAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~BuildDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override
    {
        const int c = processor.drops.load();
        if (c != lastDrops)
        {
            lastDrops = c;
            flash = 1.0f;
        }
        flash *= 0.9f;
        repaint();
    }

    SurgeFxAudioProcessor& processor;
    int lastDrops = 0;
    float flash = 0.0f;
};

class SurgeFxAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SurgeFxAudioProcessorEditor (SurgeFxAudioProcessor&);
    ~SurgeFxAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    SurgeFxAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;
    ravie::ui::FactoryPresetPicker presetPicker;
    BuildDisplay display;

    ravie::ui::Choice triggerChoice, lengthChoice, phraseChoice, everyChoice, gapChoice;
    ravie::ui::Toggle armedToggle;
    ravie::ui::Knob curveKnob, skipKnob;
    std::array<ravie::ui::Knob, 2> filterKnobs; // hpto hpreso
    std::array<ravie::ui::Knob, 2> washKnobs;   // wash size
    ravie::ui::Knob chopKnob;
    std::array<ravie::ui::Knob, 2> outKnobs;    // mix output

    juce::Rectangle<int> displayPanel, triggerPanel, dropsPanel, filterPanel, washPanel, motionPanel, outPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SurgeFxAudioProcessorEditor)
};
