#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>

#include "PluginProcessor.h"

/** Look & feel RΛVIE + barres de valeur compactes pour le tableau des pistes. */
class EuclideLookAndFeel : public ravie::ui::RavieLookAndFeel
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                           float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

/**
    Les 8 motifs en anneaux concentriques (piste 1 à l'extérieur), tête de lecture et coups qui s'allument.
    Clic sur un pas = ajoute / retire le coup (glisser = en peindre plusieurs) ;
    clic au centre = Play / Pause ; clic droit au centre = retour au début.
*/
class RingView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit RingView (EuclideAudioProcessor& p);
    ~RingView() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct Geometry
    {
        juce::Point<float> centre;
        float outer, inner, button;
        float radius (int t) const noexcept { return outer - (outer - inner) * (float) t / (float) (euclide::numTracks - 1); }
    };
    struct StepRef
    {
        int track = -1, pos = -1;
        bool operator== (const StepRef& o) const noexcept { return track == o.track && pos == o.pos; }
    };
    Geometry geometry() const noexcept;
    StepRef stepAt (juce::Point<float>, int onlyTrack = -1) const noexcept;
    bool overButton (juce::Point<float>) const noexcept;
    void timerCallback() override;
    EuclideAudioProcessor& processor;
    StepRef hover, lastPainted;
    int paintTrack = -1;
    bool paintValue = false, hoverButton = false;
    std::array<uint32_t, euclide::numTracks> seenHits {};
    std::array<double, euclide::numTracks> flashUntil {};
};

/**
    Le motif d'une piste à plat, pas par pas.
    Clic = ajoute / retire un coup à la main ; clic droit = menu (sample, effacer les retouches) ;
    glisser un fichier audio dessus = sample de la piste.
*/
class StripView : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    StripView (EuclideAudioProcessor& p, int t);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void showMenu (int pos);
    EuclideAudioProcessor& processor;
    int track;
    bool dragOver = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

/** Tuile à glisser dans Ableton : clip MIDI de 4 mesures du motif. Clic = ouvre le dossier. */
class MidiDragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MidiDragTile (EuclideAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    EuclideAudioProcessor& processor;
    bool dragging = false;
    juce::String lastFile;
};

struct ValueBar
{
    juce::Slider slider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    void attach (juce::Component& parent, juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, bool bipolar,
                 const juce::String& tip);
};

class EuclideAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EuclideAudioProcessorEditor (EuclideAudioProcessor&);
    ~EuclideAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row
    {
        juce::TextButton number;
        juce::ToggleButton on;
        juce::ComboBox sound, rate;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> soundAttachment, rateAttachment;
        std::unique_ptr<StripView> strip;
        std::array<ValueBar, 11> bars; // steps hits rot acc | chance tune decay drive level pan note
        uint32_t seenHits = 0;
        double flashUntil = 0.0;
    };

    void timerCallback() override;
    void refreshKitBox();

    EuclideAudioProcessor& processor;
    EuclideLookAndFeel lookAndFeel;
    std::array<Row, euclide::numTracks> rows;
    RingView ring;
    MidiDragTile dragTile;

    juce::ComboBox kitBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" };
    std::array<juce::TextButton, 3> diceButtons;
    juce::Label kitLabel, diceLabel;
    ravie::ui::Knob swingKnob, humanKnob, driveKnob, outputKnob;
    ravie::ui::Toggle soundToggle;
    ravie::ui::Choice fillChoice, fillLenChoice;
    ravie::ui::Toggle multiOutToggle;
    juce::TextButton playButton;
    ValueBar tempoBar;
    juce::Rectangle<int> fillPanel, outsPanel, transportPanel, tempoLabelArea, hintArea;
    int shownTransport = -1;

    juce::Rectangle<int> ringPanel, tablePanel, kitPanel, groovePanel, masterPanel, midiPanel;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> headers;
    juce::String shownName;
    int shownIndex = -2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EuclideAudioProcessorEditor)
};
