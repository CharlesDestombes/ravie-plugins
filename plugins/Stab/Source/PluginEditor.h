#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

#include "PluginProcessor.h"

/** Forme d'onde du son choisi, zone jouée (START / LENGTH) et têtes de lecture des voix. */
class SampleDisplay : public juce::Component, private juce::Timer
{
public:
    explicit SampleDisplay (StabAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~SampleDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void resized() override { shownSource = -2; }

private:
    void timerCallback() override;
    void rebuildPeaks();

    StabAudioProcessor& processor;
    std::vector<std::pair<float, float>> peaks; // min / max par pixel
    stab::SamplePtr shown;
    int shownSource = -2;
    uint32_t shownUserVersion = 0;
};

class StabAudioProcessorEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit StabAudioProcessorEditor (StabAudioProcessor&);
    ~StabAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

private:
    void timerCallback() override;
    void updateActive();

    StabAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::Choice sourceChoice, modeChoice, chordChoice, vintageChoice, keyChoice, scaleChoice, sliceChoice;
    ravie::ui::Toggle linkToggle, sliceCutToggle;
    juce::TextButton learnButton { "LEARN" };
    std::array<ravie::ui::Knob, 3> sourceKnobs; // root tune fine
    std::array<ravie::ui::Knob, 4> playKnobs;   // speed grain start length
    std::array<ravie::ui::Knob, 2> chordKnobs;  // spread vel
    std::array<ravie::ui::Knob, 4> ampKnobs;    // attack decay sustain release
    std::array<ravie::ui::Knob, 4> filterKnobs; // cutoff reso fenv fdecay
    ravie::ui::Knob outputKnob, sliceSensKnob;
    ravie::ui::Toggle reverseToggle, oneShotToggle;
    juce::TextButton loadButton { "LOAD WAV" }, clearButton { "CLEAR" };
    juce::Label userLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    ravie::ui::FactoryPresetPicker presetPicker;
    bool dragOver = false;

    SampleDisplay display;
    juce::Rectangle<int> displayPanel, sourcePanel, playPanel, outPanel, chordPanel, ampPanel, filterPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StabAudioProcessorEditor)
};
