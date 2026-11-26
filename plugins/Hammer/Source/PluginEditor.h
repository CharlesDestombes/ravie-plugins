#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/RavieLookAndFeel.h>
#include <ravie/ui/SegmentedChoice.h>

#include "HitPad.h"
#include "KickDisplay.h"
#include "PluginProcessor.h"

/** Tuile à glisser dans Ableton : rend le kick en WAV. Clic = ouvre le dossier. */
class KickDragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit KickDragTile (HammerAudioProcessor& p) : processor (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Glisse cette tuile sur une piste audio ou un Drum Rack d'Ableton : le kick y arrive en WAV. Clic : ouvre le dossier des kicks.");
    }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    HammerAudioProcessor& processor;
    bool dragging = false;
    juce::String lastFile;
};

class HammerAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HammerAudioProcessorEditor (HammerAudioProcessor&);
    ~HammerAudioProcessorEditor() override;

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
    void setupLabel (juce::Label&, const juce::String& text);

    // Presets
    void refreshPresetList();
    void presetChosen();
    void stepPreset (int delta);
    void savePreset();

    HammerAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel; // déclaré avant les composants : détruit après eux

    std::array<Knob, 5> pitchKnobs;  // tune start time curve drop
    std::array<Knob, 5> ampKnobs;    // wave attack hold tail shape
    std::array<Knob, 2> clickKnobs;  // level tone
    std::array<Knob, 8> distKnobs;   // drive focus bite freq | amount smash tone crush
    std::array<Knob, 3> outKnobs;    // sub velocity output
    std::array<Knob, 2> layerKnobs;  // level tune
    std::array<Knob, 4> rumbleKnobs; // amount size tone drive
    std::array<Knob, 5> bassKnobs;   // level tune decay punch | rumble duck
    juce::ComboBox bassBox;
    juce::Label bassLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> bassAttachment;
    juce::ToggleButton linkButton { "KEY LINK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkAttachment;
    juce::Rectangle<int> bassPanel;
    juce::TextButton layerLoadButton { "LOAD WAV" }, layerClearButton { "CLEAR" }, diceButton { "DICE" };
    juce::Label layerNameLabel;
    juce::ComboBox styleBox;
    KickDragTile dragTile;

    juce::ToggleButton keyTrackButton { "KEY" }, clipButton { "CLIP" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keyTrackAttachment, clipAttachment;
    ravie::ui::SegmentedChoice typeSelector;
    juce::Label typeLabel;

    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" };
    juce::ComboBox presetBox;
    juce::Array<juce::File> userPresets;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownPresetName;

    KickDisplay display;
    HitPad hitPad;

    juce::Rectangle<int> displayPanel, pitchPanel, ampPanel, clickPanel, distPanel, outPanel, layerPanel, rumblePanel, dicePanel, exportPanel;

    static constexpr int userIdOffset = 1000;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HammerAudioProcessorEditor)
};
