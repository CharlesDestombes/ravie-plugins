#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include "PluginProcessor.h"
#include "StepGrid.h"

class Acid303AudioProcessorEditor : public juce::AudioProcessorEditor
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

    std::array<Knob, 10> synthKnobs;
    std::array<Knob, 3> seqKnobs;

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
