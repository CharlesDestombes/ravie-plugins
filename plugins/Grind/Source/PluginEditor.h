#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>

#include "PluginProcessor.h"

/** Courbe de chaque bande (entrée → sortie) + niveaux avant / après distorsion. */
class GrindDisplay : public juce::Component, private juce::Timer
{
public:
    explicit GrindDisplay (GrindAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~GrindDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override
    {
        for (int b = 0; b < GrindAudioProcessor::numBands; ++b)
        {
            shownIn[(size_t) b] = juce::jmax (processor.bandIn[(size_t) b].load(), shownIn[(size_t) b] * 0.85f);
            shownOut[(size_t) b] = juce::jmax (processor.bandOut[(size_t) b].load(), shownOut[(size_t) b] * 0.85f);
        }
        repaint();
    }

    GrindAudioProcessor& processor;
    std::array<float, GrindAudioProcessor::numBands> shownIn {}, shownOut {};
};

class GrindAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit GrindAudioProcessorEditor (GrindAudioProcessor&);
    ~GrindAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    GrindAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    struct BandControls
    {
        ravie::ui::Toggle on;
        ravie::ui::Choice type;
        std::array<ravie::ui::Knob, 2> knobs; // drive level
    };
    std::array<BandControls, GrindAudioProcessor::numBands> bands;
    std::array<ravie::ui::Knob, 5> globalKnobs; // lowx highx tone mix output
    ravie::ui::Choice listenChoice;
    ravie::ui::Toggle autoGainToggle, monoBassToggle;
    ravie::ui::Choice modSrcChoice, modRateChoice, modBandChoice;
    ravie::ui::Knob modDepthKnob;
    ravie::ui::FactoryPresetPicker presetPicker;

    GrindDisplay display;
    juce::Rectangle<int> displayPanel, globalPanel, modPanel;
    std::array<juce::Rectangle<int>, GrindAudioProcessor::numBands> bandPanels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrindAudioProcessorEditor)
};
