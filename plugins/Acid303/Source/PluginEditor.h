#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include "PluginProcessor.h"
#include "StepGrid.h"

/** Tuile à glisser dans Ableton : écrit les patterns en clip MIDI. Clic = ouvre le dossier. */
class AcidMidiTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit AcidMidiTile (Acid303AudioProcessor& p) : processor (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Glisse sur une piste MIDI d'Ableton : le pattern (et la chaine) en clip, accents et slides compris. Clic : ouvre le dossier.");
    }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    Acid303AudioProcessor& processor;
    bool dragging = false;
};

class Acid303AudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Acid303AudioProcessorEditor (Acid303AudioProcessor&);
    ~Acid303AudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob (Knob&, const juce::String& paramId, const juce::String& name);

    Acid303AudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel; // déclaré avant les composants : détruit après eux

    void timerCallback() override;

    std::array<Knob, 12> synthKnobs;
    Knob sweepKnob;
    juce::ComboBox distTypeBox, sweepRateBox, sweepShapeBox;
    juce::Label distTypeLabel, sweepRateLabel, sweepShapeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> distTypeAttachment, sweepRateAttachment, sweepShapeAttachment;
    std::unique_ptr<ravie::ui::FactoryPresetPicker> presetPicker;
    std::array<Knob, 3> seqKnobs;
    Knob evolveKnob;
    juce::ToggleButton midiOutButton { "MIDI OUT" }, bankLenButton { "BANK LEN" }, linkButton { "KEY LINK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiOutAttachment, bankLenAttachment, linkAttachment;
    int lenShownBank = -1, lastLenParam = -1;
    Knob chainKnob, delayFbKnob, delayMixKnob;
    std::array<juce::TextButton, acid::numBanks> bankButtons;
    juce::ComboBox delayTimeBox, scaleBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayTimeAttachment;
    juce::Label delayTimeLabel, scaleLabel;
    juce::TextButton laneNotes { "NOTES" }, laneAccents { "ACC" }, laneSlides { "SLIDE" }, laneRhythm { "RHYTHM" };
    AcidMidiTile midiTile;
    juce::Rectangle<int> bankPanel, delayPanel;
    int shownBank = -1, shownSelected = -1;

    juce::ToggleButton seqButton { "SEQ" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> seqAttachment;
    juce::ComboBox rateBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rateAttachment;
    juce::Label rateLabel;

    juce::TextButton randomButton { "RANDOM" }, mutateButton { "MUTATE" }, clearButton { "CLEAR" };
    acid::PatternGenerator generator;

    StepGrid grid;

    juce::Rectangle<int> synthPanel, seqPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Acid303AudioProcessorEditor)
};
