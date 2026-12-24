#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "RavieLookAndFeel.h"
#include "Tooltips.h"

#include <atomic>
#include <functional>

namespace ravie::ui
{
/** Libellé monospace gris (titres de potards, de menus...). */
inline void styleLabel (juce::Label& label, const juce::String& text, juce::Justification just = juce::Justification::centred)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (monoFont (11.0f, true));
    label.setColour (juce::Label::textColourId, colours::textDim);
    label.setJustificationType (just);
}

/** Potard rotatif + libellé + attache au paramètre. */
struct Knob
{
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    void attach (juce::Component& parent, juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& name)
    {
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxTextColourId, colours::text);
        slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        parent.addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
        if (auto* param = apvts.getParameter (paramId))
            slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        styleLabel (label, name);
        parent.addAndMakeVisible (label);
        slider.setTooltip (tooltipFor (apvts.processor.getName(), paramId));
    }

    void setBounds (juce::Rectangle<int> cell)
    {
        cell.reduce (0, slack (cell) / 2); // cellule trop haute : nom et valeur restent collés au potard
        label.setBounds (cell.removeFromTop (16));
        slider.setBounds (cell.reduced (3, 0));
    }

    /** Hauteur en trop dans une cellule : au-delà du nom (16), du disque (la largeur) et de la valeur (18). */
    static int slack (juce::Rectangle<int> cell) { return juce::jmax (0, cell.getHeight() - (cell.getWidth() - 6) - 34); }

    void setActive (bool on)
    {
        for (juce::Component* c : { (juce::Component*) &slider, (juce::Component*) &label })
            if (c->isEnabled() != on)
            {
                c->setEnabled (on);
                c->setAlpha (on ? 1.0f : 0.35f);
            }
    }
};

/** Menu déroulant + libellé au-dessus, attaché à un paramètre "choice". */
struct Choice
{
    juce::ComboBox box;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;

    void attach (juce::Component& parent, juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& name)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
            box.addItemList (p->choices, 1);
        parent.addAndMakeVisible (box);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, paramId, box);
        styleLabel (label, name, juce::Justification::centredLeft);
        parent.addAndMakeVisible (label);
    }

    void setBounds (juce::Rectangle<int> r)
    {
        label.setBounds (r.removeFromTop (16));
        box.setBounds (r.removeFromTop (26));
    }
};

/** Interrupteur à voyant attaché à un paramètre booléen. */
struct Toggle
{
    juce::ToggleButton button;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    void attach (juce::Component& parent, juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& text)
    {
        button.setButtonText (text);
        button.setClickingTogglesState (true);
        parent.addAndMakeVisible (button);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, paramId, button);
    }
};

/** Place une rangée de potards de largeur fixe à partir de la gauche de r. */
template <typename KnobRange>
void layoutKnobs (juce::Rectangle<int> r, KnobRange& knobs, int knobWidth)
{
    for (auto& k : knobs)
        k.setBounds (r.removeFromLeft (knobWidth));
}

/** Zone intérieure standard d'un panneau (sous l'onglet de titre). */
inline juce::Rectangle<int> panelInner (juce::Rectangle<int> panel)
{
    return panel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
}

//==============================================================================
/**
    Rangée de pas générique : chaque pas a un état (0 = éteint, 1..n-1 = états allumés),
    clic = état suivant, glisser = recopie l'état choisi. Numéros de pas et tête de lecture.
*/
class StepStateRow : public juce::Component, private juce::Timer
{
public:
    struct Model
    {
        std::function<int (int)> getState;
        std::function<void (int, int)> setState;
        std::function<uint32_t()> getVersion;
        std::function<int()> getLength;
        std::atomic<int>* playingStep = nullptr;
        int numSteps = 16;
        juce::StringArray stateNames; // index 0 = éteint
        juce::String rowLabel;
    };

    explicit StepStateRow (Model m) : model (std::move (m)) { startTimerHz (30); }
    ~StepStateRow() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        using namespace colours;
        const int length = model.getLength();
        const int playing = model.playingStep != nullptr ? model.playingStep->load (std::memory_order_relaxed) : -1;
        const float dim = isEnabled() ? 1.0f : 0.35f;

        g.setFont (monoFont (10.0f, true));
        g.setColour (textDim.withMultipliedAlpha (dim));
        g.drawText (model.rowLabel, juce::Rectangle<float> (0.0f, headerH, labelW - 10.0f, (float) getHeight() - headerH),
                    juce::Justification::centredRight);

        for (int i = 0; i < model.numSteps; ++i)
        {
            const auto col = column (i);
            const bool active = i < length;
            const float alpha = (active ? 1.0f : 0.22f) * dim;

            auto num = juce::Rectangle<float> (col.getX(), 0.0f, col.getWidth(), headerH - 3.0f).reduced (1.0f, 0.0f);
            if (i == playing)
            {
                g.setColour (accent);
                g.fillRect (num);
            }
            g.setColour (i == playing ? highlight : (active ? (i % 4 == 0 ? text : textDim) : outline).withMultipliedAlpha (dim));
            g.drawText (juce::String (i + 1).paddedLeft ('0', 2), num, juce::Justification::centred);

            auto cell = col.withTrimmedTop (headerH).reduced (2.0f, 3.0f);
            const int state = model.getState (i);
            if (state == 0)
            {
                g.setColour (panelLight);
                g.fillRect (cell);
                g.setColour (outline);
                g.drawRect (cell, 1.0f);
            }
            else
            {
                const auto c = stateColour (state);
                g.setColour (c.withAlpha (alpha));
                g.fillRect (cell);
                g.setColour ((state == 2 ? background : highlight).withAlpha (alpha));
                g.setFont (monoFont (cell.getWidth() < 34.0f ? 8.0f : 10.0f, true));
                g.drawText (model.stateNames[state], cell, juce::Justification::centred);
            }

            if (i == playing)
            {
                g.setColour (highlight);
                g.drawRect (cell.expanded (1.5f), 1.0f);
            }
            if (i % 4 == 0 && i > 0)
            {
                g.setColour (outlineStrong);
                g.fillRect (juce::Rectangle<float> (col.getX() - 1.0f, headerH, 2.0f, col.getHeight() - headerH));
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = stepAt (e.position.x);
        if (i < 0 || e.position.y < headerH)
            return;
        paintState = (model.getState (i) + 1) % model.stateNames.size();
        model.setState (i, paintState);
        lastStep = i;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int i = stepAt (e.position.x);
        if (i < 0 || i == lastStep)
            return;
        lastStep = i;
        model.setState (i, paintState);
    }

private:
    static juce::Colour stateColour (int state)
    {
        switch (state)
        {
            case 1: return colours::accent;
            case 2: return colours::highlight;
            case 3: return colours::accentBright;
            default: return colours::accentDim.brighter (0.6f);
        }
    }

    juce::Rectangle<float> column (int i) const
    {
        const float w = ((float) getWidth() - labelW) / (float) model.numSteps;
        return { labelW + (float) i * w, 0.0f, w, (float) getHeight() };
    }

    int stepAt (float x) const
    {
        if (x < labelW)
            return -1;
        const float w = ((float) getWidth() - labelW) / (float) model.numSteps;
        return juce::jlimit (0, model.numSteps - 1, (int) ((x - labelW) / w));
    }

    void timerCallback() override
    {
        const int ps = model.playingStep != nullptr ? model.playingStep->load() : -1;
        const auto v = model.getVersion();
        const int len = model.getLength();
        if (ps != lastPlaying || v != lastVersion || len != lastLength)
        {
            lastPlaying = ps;
            lastVersion = v;
            lastLength = len;
            repaint();
        }
    }

    Model model;
    int paintState = 0, lastStep = -1, lastPlaying = -2, lastLength = -1;
    uint32_t lastVersion = 0;
    static constexpr float labelW = 52.0f, headerH = 16.0f;
};

//==============================================================================
/** Lit la position de lecture de l'hôte. */
struct HostPosition
{
    bool playing = false;
    double bpm = 120.0, ppq = 0.0, ppqBar = 0.0;

    static HostPosition read (juce::AudioPlayHead* playHead)
    {
        HostPosition h;
        if (playHead != nullptr)
            if (auto pos = playHead->getPosition())
            {
                h.playing = pos->getIsPlaying();
                if (auto b = pos->getBpm()) h.bpm = juce::jlimit (20.0, 400.0, *b);
                if (auto p = pos->getPpqPosition()) h.ppq = *p;
                if (auto pb = pos->getPpqPositionOfLastBarStart()) h.ppqBar = *pb;
            }
        return h;
    }
};
} // namespace ravie::ui
