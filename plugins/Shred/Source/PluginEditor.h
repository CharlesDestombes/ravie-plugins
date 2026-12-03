#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

#include "PluginProcessor.h"

/** Forme d'onde des 4 dernières secondes, transitoires détectés et tranche rejouée. */
class SliceDisplay : public juce::Component, private juce::Timer
{
public:
    explicit SliceDisplay (ShredAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~SliceDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override
    {
        const int c = processor.visEventCount.load();
        if (c != lastEvents)
        {
            lastEvents = c;
            flash = 1.0f;
        }
        flash *= 0.85f;
        repaint();
    }

    ShredAudioProcessor& processor;
    int lastEvents = 0;
    float flash = 0.0f;
};

class ShredAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ShredAudioProcessorEditor (ShredAudioProcessor&);
    ~ShredAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    ShredAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    std::array<ravie::ui::Knob, 4> sliceKnobs; // sens gate chance reverse
    std::array<ravie::ui::Knob, 2> rollKnobs;  // ramp decay
    std::array<ravie::ui::Knob, 2> outKnobs;   // mix output
    ravie::ui::Knob lengthKnob;
    ravie::ui::Choice rateChoice, burstChoice, chainChoice, keysChoice;
    std::array<juce::TextButton, shred::numBanks> bankButtons;
    int shownBank = -1;
    ravie::ui::Toggle lockToggle;
    juce::TextButton randomButton { "RANDOM" }, resetButton { "RESET" }, clearButton { "CLEAR" };
    // GESTE : maintenir le bouton = le geste joue, relâcher = il s'arrête
    juce::TextButton gestureUpButton { "GESTURE UP" }, gestureDownButton { "GESTURE DOWN" };
    bool gestureUpDown = false, gestureDownDown = false;
    ravie::ui::Choice gestureLenChoice;
    ravie::ui::Knob gesturePitchKnob;
    ravie::ui::FactoryPresetPicker presetPicker;

    SliceDisplay display;
    ravie::ui::StepStateRow stepRow;
    juce::Rectangle<int> displayPanel, slicePanel, rollPanel, outPanel, seqPanel, gesturePanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShredAudioProcessorEditor)
};
