#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>

#include "PluginProcessor.h"

/** Les accords de la grille, l'accord en cours allumé. En CUSTOM : clic = degré suivant, clic droit = précédent. */
class ProgressionView : public juce::Component, private juce::Timer
{
public:
    explicit ProgressionView (AnthemAudioProcessor& p) : processor (p) { startTimerHz (20); }
    ~ProgressionView() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override { repaint(); }
    AnthemAudioProcessor& processor;
};

/** Clavier qui montre les notes jouées (accords, basse, arpège). */
class KeyboardView : public juce::Component, private juce::Timer
{
public:
    explicit KeyboardView (AnthemAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~KeyboardView() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    AnthemAudioProcessor& processor;
};

class AnthemAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit AnthemAudioProcessorEditor (AnthemAudioProcessor&);
    ~AnthemAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    AnthemAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::Choice keyChoice, scaleChoice, progChoice, lengthChoice, customLenChoice;
    ravie::ui::Choice typeChoice, rhythmChoice, arpModeChoice, arpRateChoice, outChoice;
    ravie::ui::Knob octaveKnob, arpOctKnob, arpGateKnob;
    std::array<ravie::ui::Knob, 3> synthKnobs; // level tone shape
    ravie::ui::Toggle voiceLeadToggle, spreadToggle, bassToggle, midiKeyToggle;

    ProgressionView progression;
    KeyboardView keyboard;
    juce::Rectangle<int> progPanel, keysPanel, chordPanel, arpPanel, synthPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnthemAudioProcessorEditor)
};
