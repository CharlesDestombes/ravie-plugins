#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/ui/LevelBars.h>
#include <ravie/ui/SegmentedChoice.h>
#include <ravie/ui/Spectrum.h>

#include "PluginProcessor.h"

/** Spectre en direct : la voix en gris, et en violet ce que Larynx retire ou ajoute. */
class LarynxDisplay : public juce::Component, private juce::Timer
{
public:
    explicit LarynxDisplay (LarynxAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~LarynxDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    LarynxAudioProcessor& processor;
    ravie::ui::SpectrumAnalyser inSpectrum, outSpectrum;
    ravie::ui::FrequencyAxis axis;
};

/** Petite barre horizontale : réduction en cours d'un module. */
class ReductionBar : public juce::Component, private juce::Timer
{
public:
    ReductionBar (const std::atomic<float>& reduction, float maximumDb) : value (reduction), maximum (maximumDb) { startTimerHz (30); }
    ~ReductionBar() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    const std::atomic<float>& value;
    float maximum;
};

/** « Instru dégagée à 2-4 kHz ? » : toujours visible, un clic affiche les réglages conseillés. Le voyant regarde Étau. */
class ReminderBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onClick;
    bool open = false;
    larynx::ClearanceLight::State light = larynx::ClearanceLight::unavailable;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onClick && contains (e.getPosition()))
            onClick();
    }
};

/** Les réglages conseillés pour dégager l'instru, affichés par-dessus le spectre. */
class AdvicePanel : public juce::Component
{
public:
    std::function<void()> onClose;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override
    {
        if (onClose)
            onClose();
    }
};

/** THROW : enfoncé = la voix part dans le delay. Clic droit = ses réglages. */
class ThrowButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ThrowButton (juce::RangedAudioParameter& param);
    std::function<void()> onSettings;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    bool held = false, on = false;
    juce::ParameterAttachment attachment;
};

/** Les trois réglages de THROW, ouverts par le clic droit. */
class ThrowPanel : public juce::Component
{
public:
    explicit ThrowPanel (juce::AudioProcessorValueTreeState&);
    std::function<void()> onClose;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override
    {
        if (onClose)
            onClose();
    }

private:
    ravie::ui::Choice time;
    std::array<ravie::ui::Knob, 2> knobs;
};

class LarynxAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LarynxAudioProcessorEditor (LarynxAudioProcessor&);
    ~LarynxAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showAdvice (bool shouldShow);
    void showThrowSettings (bool shouldShow);

private:
    void timerCallback() override;

    LarynxAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;
    ravie::ui::FactoryPresetPicker presetPicker;
    ravie::ui::Toggle bypassToggle, diffToggle;
    juce::TextButton calibrateButton;
    LarynxDisplay display;
    std::array<ravie::ui::Knob, 5> moduleKnobs; // clean deess level dirt air
    ravie::ui::SegmentedChoice grainChoice;
    ReductionBar essBar, levelBar;
    std::array<ravie::ui::Knob, 2> outKnobs;
    ravie::ui::LevelBars meters;
    ReminderBar reminder;
    AdvicePanel advice;
    ThrowButton throwButton;
    ThrowPanel throwPanel;
    juce::Rectangle<int> displayPanel, modulePanel, rightPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LarynxAudioProcessorEditor)
};
