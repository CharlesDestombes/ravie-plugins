#include "PluginEditor.h"

namespace
{
constexpr int editorWidth = 1000;
constexpr int editorHeight = 720;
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
    rateLabel.setFont (ravie::ui::monoFont (11.0f, true));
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
    k.slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);

    // Le double-clic doit revenir à la valeur par défaut "réelle" (pas normalisée)
    if (auto* param = processor.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (ravie::ui::monoFont (11.0f, true));
    k.label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    addAndMakeVisible (k.label);
}

void Acid303AudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;
    g.fillAll (background);

    // En-tête : logo, nom du modèle, plaque signalétique
    g.setColour (accent);
    g.setFont (monoFont (28.0f, true));
    g.drawText (brandName(), 20, 12, 120, 34, juce::Justification::centredLeft);

    g.setColour (outlineStrong);
    g.fillRect (134, 16, 1, 26);

    g.setColour (highlight);
    g.setFont (monoFont (20.0f, true));
    g.drawText ("ACID303", 148, 10, 160, 22, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (monoFont (10.0f));
    g.drawText ("MONO BASS LINE // SEQ-16", 148, 32, 240, 14, juce::Justification::centredLeft);

    // Bande de signalisation sous l'en-tête
    const auto band = juce::Rectangle<float> (16.0f, 56.0f, (float) getWidth() - 32.0f, 5.0f);
    g.setColour (panel);
    g.fillRect (band);
    drawHazardStripes (g, band, accent.withAlpha (0.55f));

    drawPanel (g, synthPanel.toFloat(), "VOICE");
    drawPanel (g, seqPanel.toFloat(), "SEQUENCER");

    // Numéro de série façon plaque constructeur
    g.setColour (outlineStrong);
    g.setFont (monoFont (9.0f));
    g.drawText ("RVE-A303 / V" + juce::String (JucePlugin_VersionString), getLocalBounds().reduced (18, 4),
                juce::Justification::bottomRight);
}

void Acid303AudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    // En-tête : boutons du séquenceur à droite
    auto header = area.removeFromTop (40);
    auto buttons = header.removeFromRight (330).reduced (0, 5);
    for (auto* b : { &randomButton, &mutateButton, &clearButton })
        b->setBounds (buttons.removeFromLeft (110).reduced (3, 0));

    area.removeFromTop (16); // bande de signalisation

    // Panneau synthé
    synthPanel = area.removeFromTop (150);
    {
        auto r = synthPanel.reduced (22, 0).withTrimmedTop (24).withTrimmedBottom (4);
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
    auto seq = seqPanel.reduced (22, 14).withTrimmedTop (12);

    auto controls = seq.removeFromTop (104);
    {
        auto left = controls.removeFromLeft (140);
        seqButton.setBounds (left.removeFromTop (32).reduced (4, 0));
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
