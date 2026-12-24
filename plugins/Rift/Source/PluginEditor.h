#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include "CloudDisplay.h"
#include "PluginProcessor.h"

/** Pad X/Y : pilote deux macros (texture des grains et chaos) d'un seul geste. Double-clic = centre. */
class XYPad : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    XYPad (juce::RangedAudioParameter& x, juce::RangedAudioParameter& y) : px (x), py (y)
    {
        setTooltip ("Gauche : grains fins et serres / droite : larges et espaces. Bas : calme / haut : chaos. Double-clic : centre.");
        startTimerHz (30);
    }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        px.beginChangeGesture();
        py.beginChangeGesture();
        moveTo (e.position);
    }
    void mouseDrag (const juce::MouseEvent& e) override { moveTo (e.position); }
    void mouseUp (const juce::MouseEvent&) override
    {
        px.endChangeGesture();
        py.endChangeGesture();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        px.setValueNotifyingHost (0.5f);
        py.setValueNotifyingHost (0.5f);
    }

private:
    void moveTo (juce::Point<float> p)
    {
        auto r = getLocalBounds().toFloat().reduced (6.0f);
        px.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (p.x - r.getX()) / r.getWidth()));
        py.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, 1.0f - (p.y - r.getY()) / r.getHeight()));
    }
    void timerCallback() override
    {
        if (std::abs (px.getValue() - lastX) > 1.0e-6f || std::abs (py.getValue() - lastY) > 1.0e-6f)
        {
            lastX = px.getValue();
            lastY = py.getValue();
            repaint();
        }
    }
    juce::RangedAudioParameter &px, &py;
    float lastX = -1.0f, lastY = -1.0f;
};

/** Tuile à glisser dans Ableton : les dernières mesures de Rift en WAV. Clic = enregistre et ouvre le dossier. */
class AudioDragTile : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit AudioDragTile (RiftAudioProcessor& p) : processor (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Rift garde en memoire ce qu'il vient de jouer. Glisse cette tuile sur une piste audio d'Ableton : les dernieres mesures "
                    "entieres y arrivent en WAV, coupees pile sur la mesure. Clic : enregistre le WAV et ouvre son dossier (Documents/RAVIE/Rift Audio).");
        startTimerHz (8);
    }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::String status() const;
    RiftAudioProcessor& processor;
    bool dragging = false;
    juce::String shown;
};

class RiftAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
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
    void timerCallback() override;
    void initialise();

    RiftAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel; // déclaré avant les composants : détruit après eux

    std::array<Knob, 10> grainKnobs;  // size density spray pitch spread reverse width shape | cloud feedback
    std::array<Knob, 2> glitchKnobs;  // stutter chaos
    std::array<Knob, 4> spaceKnobs;   // dfb dmix rsize rmix
    std::array<Knob, 3> masterKnobs;  // tone mix output
    std::array<Knob, 3> atmosKnobs;   // bloom haze drift

    juce::ComboBox rateBox, delayBox, scaleBox, freezeSyncBox;
    juce::Label rateLabel, delayLabel, scaleLabel, freezeSyncLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> scaleAttachment, freezeSyncAttachment;
    juce::ToggleButton keysButton { "KEYS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keysAttachment;
    Knob duckKnob, morphKnob;
    juce::ComboBox morphAutoBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> morphAutoAttachment;
    juce::TextButton snapAButton { "SNAP A" }, snapBButton { "SNAP B" };
    juce::ToggleButton morphButton { "MORPH" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> morphAttachment;
    XYPad pad;
    juce::Label playHint;
    AudioDragTile dragTile;
    juce::ComboBox captureBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> captureAttachment;
    juce::Rectangle<int> playPanel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rateAttachment, delayAttachment;

    juce::ToggleButton syncButton { "SYNC" }, freezeButton { "FREEZE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttachment, freezeAttachment;

    juce::TextButton diceButton { "DICE" }, initButton { "INIT" };
    ravie::ui::FactoryPresetPicker presetPicker;

    CloudDisplay cloud;

    juce::Rectangle<int> cloudPanel, grainPanel, atmosPanel, glitchPanel, spacePanel, masterPanel;
    float grainDividerX = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiftAudioProcessorEditor)
};
