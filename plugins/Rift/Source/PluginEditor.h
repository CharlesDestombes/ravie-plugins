#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include "CloudDisplay.h"
#include "PluginProcessor.h"

class RiftAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit RiftAudioProcessorEditor (RiftAudioProcessor&);
    ~RiftAudioProcessorEditor() override;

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
    void setupLabel (juce::Label&, const juce::String& text);
    void rollDice();
    void initialise();

    RiftAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel; // déclaré avant les composants : détruit après eux

    std::array<Knob, 10> grainKnobs;  // size density spray pitch spread reverse width shape | cloud feedback
    std::array<Knob, 2> glitchKnobs;  // stutter chaos
    std::array<Knob, 4> spaceKnobs;   // dfb dmix rsize rmix
    std::array<Knob, 3> masterKnobs;  // tone mix output

    juce::ComboBox rateBox, delayBox;
    juce::Label rateLabel, delayLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rateAttachment, delayAttachment;

    juce::ToggleButton syncButton { "SYNC" }, freezeButton { "FREEZE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttachment, freezeAttachment;

    juce::TextButton diceButton { "DICE" }, initButton { "INIT" };

    CloudDisplay cloud;

    juce::Rectangle<int> cloudPanel, grainPanel, glitchPanel, spacePanel, masterPanel;
    float grainDividerX = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiftAudioProcessorEditor)
};
