#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include "PluginProcessor.h"
#include "ResponseDisplay.h"
#include "TriggerRow.h"

class AcidFilterAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AcidFilterAudioProcessorEditor (AcidFilterAudioProcessor&);
    ~AcidFilterAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& name);
    void setupCombo (juce::ComboBox&, juce::Label&, const juce::StringArray& items, const juce::String& name);

    AcidFilterAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel; // déclaré avant les composants : détruit après eux

    std::array<Knob, 8> mainKnobs; // cutoff reso drive | envmod decay accent | mix output
    Knob lengthKnob, sensKnob, lfoAmtKnob, spreadKnob, keyTrackKnob;
    std::array<juce::TextButton, AcidFilterAudioProcessor::numBanks> bankButtons;
    juce::Label bankLabel;
    int shownBank = -1, shownSelected = -1;
    juce::ComboBox modeBox, lfoRateBox;
    juce::Label modeLabel, lfoRateLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment, lfoRateAttachment;
    juce::Rectangle<int> modPanel;

    juce::ComboBox sourceBox, rateBox;
    juce::Label sourceLabel, rateLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttachment, rateAttachment;

    juce::TextButton randomButton { "RANDOM" }, defaultButton { "RESET" }, clearButton { "CLEAR" };
    std::unique_ptr<ravie::ui::FactoryPresetPicker> presetPicker;

    ResponseDisplay display;
    TriggerRow triggerRow;

    juce::Rectangle<int> displayPanel, controlPanel, triggerPanel;
    std::array<float, 2> dividerX {};
    juce::Label sourceHint;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidFilterAudioProcessorEditor)
};
