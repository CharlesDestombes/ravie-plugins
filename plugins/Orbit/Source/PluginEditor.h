#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

#include "PluginProcessor.h"

/** Échos sur 2 mesures (hauteur = volume de chaque répétition), courbe de la queue de réverbe, ducking. */
class OrbitDisplay : public juce::Component, private juce::Timer
{
public:
    explicit OrbitDisplay (OrbitAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~OrbitDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    OrbitAudioProcessor& processor;
};

class OrbitAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OrbitAudioProcessorEditor (OrbitAudioProcessor&);
    ~OrbitAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    OrbitAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::Choice timeChoice, shiftChoice, routingChoice, rateChoice, modeChoice, duckSrcChoice, freezeSyncChoice;
    ravie::ui::Toggle pongToggle, freezeToggle;
    std::array<ravie::ui::Knob, 7> delayKnobs;  // feed low high wow level ms offset
    std::array<ravie::ui::Knob, 8> verbKnobs;   // size decay damp shimmer predelay mod lowcut level
    std::array<ravie::ui::Knob, 2> psycheKnobs; // phaser duck
    std::array<ravie::ui::Knob, 3> outKnobs;    // width mix output
    ravie::ui::FactoryPresetPicker presetPicker;

    OrbitDisplay display;
    juce::Rectangle<int> displayPanel, delayPanel, psychePanel, outPanel, verbPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrbitAudioProcessorEditor)
};
