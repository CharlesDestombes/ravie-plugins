#include "PluginEditor.h"

namespace
{
constexpr int editorWidth = 1000;
constexpr int editorHeight = 700;
} // namespace

Acid303AudioProcessorEditor::Acid303AudioProcessorEditor (Acid303AudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      grid (p.pattern, p.playingStep, [&p] { return p.getPatternLength(); })
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> synthParams[] = {
        { "tune", "TUNE" },     { "wave", "WAVE" },     { "cutoff", "CUTOFF" }, { "reso", "RESO" },
        { "envmod", "ENV MOD" }, { "decay", "DECAY" },   { "accent", "ACCENT" }, { "slide", "SLIDE" },
        { "drive", "DRIVE" },   { "volume", "VOLUME" },
    };
    for (size_t i = 0; i < synthKnobs.size(); ++i)
        setupKnob (synthKnobs[i], synthParams[i].first, synthParams[i].second);

    setupKnob (seqKnobs[0], "length", "LENGTH");
    setupKnob (seqKnobs[1], "swing", "SWING");
    setupKnob (seqKnobs[2], "transpose", "TRANSPOSE");

    addAndMakeVisible (seqButton);
    seqButton.setClickingTogglesState (true);
    seqAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "seq", seqButton);

    rateBox.addItemList (Acid303AudioProcessor::rateChoices, 1);
    addAndMakeVisible (rateBox);
    rateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "rate", rateBox);
    rateLabel.setText ("RATE", juce::dontSendNotification);
    rateLabel.setJustificationType (juce::Justification::centred);
    rateLabel.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    rateLabel.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    addAndMakeVisible (rateLabel);

    randomButton.onClick = [this] { generator.randomise (processor.pattern); };
    mutateButton.onClick = [this] { generator.mutate (processor.pattern, processor.getPatternLength()); };
    clearButton.onClick = [this] { processor.pattern.clear(); };
    for (auto* b : { &randomButton, &mutateButton, &clearButton })
        addAndMakeVisible (b);

    addAndMakeVisible (grid);

    setSize (editorWidth, editorHeight);
}

Acid303AudioProcessorEditor::~Acid303AudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void Acid303AudioProcessorEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxTextColourId, ravie::ui::colours::text);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);

    // Le double-clic doit revenir à la valeur par défaut "réelle" (pas normalisée)
    if (auto* param = processor.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    k.label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    addAndMakeVisible (k.label);
}

void Acid303AudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui::colours;
    g.fillAll (background);

    // En-tête
    g.setColour (accent);
    g.setFont (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)));
    g.drawText (ravie::ui::brandName(), 24, 10, 140, 40, juce::Justification::centredLeft);
    g.setColour (text);
    g.setFont (juce::Font (juce::FontOptions (22.0f)));
    g.drawText ("ACID303", 150, 14, 200, 34, juce::Justification::centredLeft);

    // Panneaux
    for (auto [area, title] : { std::pair { synthPanel, "SYNTH" }, std::pair { seqPanel, "SEQUENCER" } })
    {
        g.setColour (panel);
        g.fillRoundedRectangle (area.toFloat(), 8.0f);
        g.setColour (textDim.withAlpha (0.6f));
        g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        g.drawText (title, area.reduced (12, 6).removeFromTop (14), juce::Justification::topLeft);
    }
}

void Acid303AudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    // En-tête : boutons du séquenceur à droite
    auto header = area.removeFromTop (44);
    auto buttons = header.removeFromRight (330).reduced (0, 6);
    for (auto* b : { &randomButton, &mutateButton, &clearButton })
        b->setBounds (buttons.removeFromLeft (104).reduced (3, 0));

    area.removeFromTop (8);

    // Panneau synthé
    synthPanel = area.removeFromTop (150);
    {
        auto r = synthPanel.reduced (10, 0).withTrimmedTop (22).withTrimmedBottom (6);
        const int w = r.getWidth() / (int) synthKnobs.size();
        for (auto& k : synthKnobs)
        {
            auto cell = r.removeFromLeft (w);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (4, 0));
        }
    }

    area.removeFromTop (10);

    // Panneau séquenceur
    seqPanel = area;
    auto seq = seqPanel.reduced (12).withTrimmedTop (14);

    auto controls = seq.removeFromTop (104);
    {
        auto left = controls.removeFromLeft (140);
        seqButton.setBounds (left.removeFromTop (34).reduced (4, 2));
        left.removeFromTop (8);
        rateLabel.setBounds (left.removeFromTop (16));
        rateBox.setBounds (left.removeFromTop (28).reduced (4, 0));

        for (auto& k : seqKnobs)
        {
            auto cell = controls.removeFromLeft (100);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (8, 0));
        }
    }

    seq.removeFromTop (8);
    grid.setBounds (seq);
}
