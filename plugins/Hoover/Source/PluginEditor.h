#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <ravie/ui/Controls.h>

#include "PluginProcessor.h"

/** Oscilloscope de la sortie, nom du son en cours, voix actives et LFO. */
class ScopeView : public juce::Component, private juce::Timer
{
public:
    explicit ScopeView (HooverAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~ScopeView() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    HooverAudioProcessor& processor;
};

class HooverAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HooverAudioProcessorEditor (HooverAudioProcessor&);
    ~HooverAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPresetBox();

    HooverAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    std::array<ravie::ui::Knob, 10> oscKnobs;
    std::array<ravie::ui::Knob, 5> pitchKnobs;
    std::array<ravie::ui::Knob, 4> filterKnobs;
    std::array<ravie::ui::Knob, 6> modKnobs;
    std::array<ravie::ui::Knob, 6> lfoKnobs;
    std::array<ravie::ui::Knob, 6> ampKnobs;
    std::array<ravie::ui::Knob, 3> driveKnobs;
    std::array<ravie::ui::Knob, 2> outKnobs;
    ravie::ui::Choice modeChoice, subOctChoice, ratioChoice, lfoWaveChoice, lfoRateChoice, filterChoice, driveChoice;
    // Rangée MOD+ : LFO 2, matrice, contrôleurs, trill, KEY LINK
    ravie::ui::Choice lfo2WaveChoice, lfo2RateChoice, lfo2DestChoice, wheelChoice, pressChoice, trillChoice;
    std::array<ravie::ui::Knob, 5> moreKnobs; // lfo2hz lfo2amt lfofm pwenv trillst
    ravie::ui::Toggle linkToggle;
    juce::Rectangle<int> lfo2Panel, matrixPanel, perfPanel;
    // Rangée du bas : OSC 2, accords / modulations en plus, effets
    ravie::ui::Choice osc2WaveChoice, chordChoice, lfoTrigChoice, delayTimeChoice;
    std::array<ravie::ui::Knob, 4> osc2Knobs;  // osc2lvl osc2oct osc2semi osc2fine
    std::array<ravie::ui::Knob, 3> extraKnobs; // penv fdrive velcut
    std::array<ravie::ui::Knob, 4> fxKnobs;    // dlyfb dlymix revsize revmix
    juce::Rectangle<int> osc2Panel, extraPanel, fxPanel;

    juce::ComboBox presetBox;
    juce::Label presetLabel, diceLabel;
    juce::TextButton prevButton { "<" }, nextButton { ">" };
    std::array<juce::TextButton, 3> diceButtons;

    ScopeView scopeView;
    juce::MidiKeyboardComponent keyboard;

    juce::Rectangle<int> soundPanel, scopePanel, oscPanel, pitchPanel, filterPanel, modPanel, lfoPanel, ampPanel,
        drivePanel, outPanel, keysPanel;
    juce::String shownName;
    int shownIndex = -2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HooverAudioProcessorEditor)
};
