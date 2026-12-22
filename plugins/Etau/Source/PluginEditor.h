#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/ui/LevelBars.h>
#include <ravie/ui/Spectrum.h>

#include "PluginProcessor.h"

/** Spectre en direct, coupures à déplacer à la souris et réduction de chaque bande. */
class EtauDisplay : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit EtauDisplay (EtauAudioProcessor& p);
    ~EtauDisplay() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { setHovered (-1); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    int crossoverAt (float x) const;
    void setHovered (int c);
    void setCrossover (int which, float hz);
    float crossoverHz (int which) const;
    juce::RangedAudioParameter* crossoverParam (int which) const { return processor.apvts.getParameter (which == 0 ? "x1" : "x2"); }

    EtauAudioProcessor& processor;
    ravie::ui::SpectrumAnalyser inSpectrum, outSpectrum;
    ravie::ui::FrequencyAxis axis;
    int hovered = -1, dragging = -1;
};

/** Choix du déclencheur d'une bande : une case par option, la case active est allumée. */
class TriggerSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Option
    {
        int value;
        juce::String text;
    };

    TriggerSelector (juce::RangedAudioParameter& param, std::vector<Option> list, int numColumns);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cell (int i) const;
    std::vector<Option> options;
    int columns, selected = 0;
    juce::ParameterAttachment attachment;
};

/** La courbe de la pompe : quatre points à déplacer, et la position du morceau en direct. */
class PumpEditor : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit PumpEditor (EtauAudioProcessor& p);
    ~PumpEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedTop (18.0f).reduced (7.0f); }
    juce::Point<float> toScreen (etau::PumpCurve::Point p) const;
    int pointAt (juce::Point<float> pos) const;
    juce::RangedAudioParameter* param (char axis, int k) const { return processor.apvts.getParameter ("pump" + juce::String::charToString ((juce::juce_wchar) axis) + juce::String (k + 1)); }

    EtauAudioProcessor& processor;
    int dragging = -1;
};

class EtauAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EtauAudioProcessorEditor (EtauAudioProcessor&);
    ~EtauAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct BandColumn
    {
        std::unique_ptr<TriggerSelector> trigger;
        std::array<ravie::ui::Knob, 6> knobs; // seuil ratio max / attaque retour gain
        ravie::ui::Choice sync, pumpRate; // à la même place : la vitesse remplace RETOUR SUR quand la bande est en POMPE
        std::unique_ptr<PumpEditor> pump;
        ravie::ui::Toggle solo, bypass;
        juce::Rectangle<int> panel;
    };

    EtauAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;
    ravie::ui::FactoryPresetPicker presetPicker;
    ravie::ui::Toggle bypassToggle, diffToggle, followToggle;
    juce::TextButton autoButton;
    EtauDisplay display;
    std::array<BandColumn, EtauAudioProcessor::numBands> columns;
    std::array<ravie::ui::Knob, 2> listenKnobs, outKnobs;
    ravie::ui::LevelBars meters;
    juce::Rectangle<int> displayPanel, rightPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EtauAudioProcessorEditor)
};
