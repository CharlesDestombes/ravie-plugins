#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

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

/** Tuile à glisser dans Ableton : génère un clip MIDI de la grille. Clic = ouvre le dossier. */
class MidiDragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MidiDragTile (AnthemAudioProcessor& p) : processor (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Glisse cette tuile sur une piste MIDI d'Ableton : tu obtiens un clip avec les accords et l'arpege tels qu'ils sont joues. Clic : ouvre le dossier des clips.");
    }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    AnthemAudioProcessor& processor;
    bool dragging = false;
    juce::String lastFile;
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
    ravie::ui::Knob octaveKnob, liftKnob, strumKnob, humanKnob, arpOctKnob, arpGateKnob, swingKnob;
    std::array<ravie::ui::Knob, 4> synthKnobs; // level tone shape detune
    ravie::ui::Toggle voiceLeadToggle, spreadToggle, bassToggle, midiKeyToggle;
    ravie::ui::Knob fenvKnob, fdecayKnob, pumpKnob;
    ravie::ui::Choice layerChoice;
    ravie::ui::Toggle captureToggle, keySendToggle;
    ravie::ui::Choice sawsChoice, detuneTypeChoice, gateChoice, delayTimeChoice;
    ravie::ui::Knob resoKnob, subKnob, widthKnob, gateDepthKnob, delayFbKnob, delayMixKnob, revSizeKnob, revMixKnob;
    ravie::ui::FactoryPresetPicker presetPicker;

    ProgressionView progression;
    KeyboardView keyboard;
    MidiDragTile dragTile;
    juce::Rectangle<int> progPanel, keysPanel, chordPanel, arpPanel, synthPanel, morePanel, fxPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnthemAudioProcessorEditor)
};
