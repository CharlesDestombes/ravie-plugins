#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/SegmentedChoice.h>

#include "PluginProcessor.h"
#include "Visuals.h"

/** Voyants KICK / HATS et énergie des 5 bandes (ce que PRISM entend). */
class MeterView : public juce::Component, private juce::Timer
{
public:
    explicit MeterView (PrismAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~MeterView() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    PrismAudioProcessor& processor;
    uint32_t seenKicks = 0, seenHats = 0;
    float kickLed = 0.0f, hatLed = 0.0f;
};

/** Fenêtre sans bordure qui couvre tout un écran (vidéoprojecteur, 2e écran). Échap ou double-clic = fermer. */
class StageWindow : public juce::Component
{
public:
    StageWindow (PrismAudioProcessor& p, juce::Rectangle<int> screenArea, std::function<void()> onClose);
    ~StageWindow() override;
    void resized() override { view.setBounds (getLocalBounds()); }
    bool keyPressed (const juce::KeyPress&) override;

    prism::VisualView view;

private:
    std::function<void()> closeCallback;
};

class PrismAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PrismAudioProcessorEditor (PrismAudioProcessor&);
    ~PrismAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    prism::VisualView& getView() { return view; }

private:
    void timerCallback() override;
    void openStage();
    void closeStage();
    void refreshScreens();

    PrismAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;
    prism::VisualView view;
    MeterView meters;
    ravie::ui::SegmentedChoice sceneSelector;
    ravie::ui::Choice autoChoice, paletteChoice;
    ravie::ui::Knob sensKnob, speedKnob, trailsKnob, intensityKnob;
    ravie::ui::Toggle safeToggle;
    juce::ComboBox screenBox;
    juce::Label screenLabel, nowLabel;
    juce::TextButton stageButton { "PLEIN ECRAN" };
    std::unique_ptr<StageWindow> stage;

    juce::Rectangle<int> viewPanel, scenePanel, reactPanel, stagePanel, meterPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismAudioProcessorEditor)
};
