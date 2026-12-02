#include "PluginEditor.h"
#include <ravie/ui/Tooltips.h>

namespace
{
constexpr int editorWidth = 1160;
constexpr int editorHeight = 900;
} // namespace

Acid303AudioProcessorEditor::Acid303AudioProcessorEditor (Acid303AudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      midiTile (p),
      grid ([&p]() -> acid::Pattern& { return p.currentPattern(); }, p.playingStep, [&p] { return p.getPatternLength(); })
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> synthParams[] = {
        { "tune", "TUNE" },     { "wave", "WAVE" },     { "cutoff", "CUTOFF" }, { "reso", "RESO" },
        { "envmod", "ENV MOD" }, { "decay", "DECAY" },   { "accent", "ACCENT" }, { "slide", "SLIDE" },
        { "drive", "DRIVE" },   { "sub", "SUB" },       { "ffm", "FLT FM" },    { "volume", "VOLUME" },
    };
    for (size_t i = 0; i < synthKnobs.size(); ++i)
        setupKnob (synthKnobs[i], synthParams[i].first, synthParams[i].second);

    // Couleur de la saturation + balayage du cutoff calé
    setupKnob (sweepKnob, "sweep", "SWEEP");
    auto setupBox = [this] (juce::ComboBox& box, juce::Label& label, const juce::String& paramId, const juce::String& name,
                            std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att, const juce::String& tip)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (paramId)))
            box.addItemList (c->choices, 1);
        box.setTooltip (tip);
        addAndMakeVisible (box);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, paramId, box);
        label.setText (name, juce::dontSendNotification);
        label.setFont (ravie::ui::monoFont (11.0f, true));
        label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
        addAndMakeVisible (label);
    };
    setupBox (distTypeBox, distTypeLabel, "dtype", "DRIVE TYPE", distTypeAttachment,
              "Couleur de la saturation (DRIVE) : SOFT = celle d'origine, OVERDRIVE = pedale asymetrique, FUZZ = ecretage qui arrache, TUBE = chaud et rond");
    setupBox (sweepRateBox, sweepRateLabel, "swrate", "SWEEP LEN", sweepRateAttachment, "Duree du balayage du cutoff, calee sur les mesures d'Ableton");
    setupBox (sweepShapeBox, sweepShapeLabel, "swshape", "SHAPE", sweepShapeAttachment,
              "UP : le filtre s'ouvre sur toute la duree puis repart d'en bas.  DOWN : il se referme.  UP-DOWN : aller-retour");

    presetPicker = std::make_unique<ravie::ui::FactoryPresetPicker> (Acid303AudioProcessor::factoryPresets(),
                                                                       [this] (int i) { processor.loadFactoryPreset (i); },
                                                                       [this] { return processor.presetIndex.load(); });
    addAndMakeVisible (*presetPicker);

    setupKnob (seqKnobs[0], "length", "LENGTH");
    setupKnob (seqKnobs[1], "swing", "SWING");
    setupKnob (seqKnobs[2], "transpose", "TRANSPOSE");
    setupKnob (evolveKnob, "evolve", "EVOLVE");
    evolveKnob.slider.setTooltip ("A chaque debut de pattern, une chance de changer 1 pas (2 au-dela de 66 %) dans la gamme : la ligne evolue toute seule. Les temps forts restent joues.");
    for (auto* b : { &midiOutButton, &bankLenButton, &linkButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    midiOutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "midiout", midiOutButton);
    bankLenAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "banklen", bankLenButton);
    linkAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "link", linkButton);
    midiOutButton.setTooltip ("Envoie la ligne jouee en MIDI : sur une autre piste d'Ableton, choisis MIDI From = Acid303 pour la doubler avec un autre synthe (accents = velocite 127, slides = notes qui se chevauchent)");
    bankLenButton.setTooltip ("Chaque pattern A..H garde sa propre longueur (LENGTH regle celle du pattern affiche) : un pattern de 12 pas peut s'enchainer avec un de 16");
    linkButton.setTooltip ("Suit la tonalite et la gamme envoyees par Anthem (KEY LINK) : le pattern est transpose et RANDOM / EVOLVE restent dans la gamme");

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

    randomButton.onClick = [this] { generator.randomise (processor.currentPattern()); };
    mutateButton.onClick = [this] { generator.mutate (processor.currentPattern(), processor.getPatternLength()); };
    clearButton.onClick = [this] { processor.currentPattern().clear(); };

    // Banques A..H + chaîne
    for (int b = 0; b < acid::numBanks; ++b)
    {
        auto& btn = bankButtons[(size_t) b];
        btn.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + b)));
        btn.setTooltip ("Pattern " + btn.getButtonText() + " (change au debut du prochain cycle). En MIDI : notes C-1 a G-1. Maj+clic : copie le pattern affiche ici.");
        btn.onClick = [this, b]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown())
            {
                auto& src = processor.currentPattern();
                for (int i = 0; i < acid::maxSteps; ++i)
                    processor.banks[(size_t) b].set (i, src.get (i));
            }
            auto* prm = processor.apvts.getParameter ("bank");
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (b + 1)));
        };
        addAndMakeVisible (btn);
    }
    setupKnob (chainKnob, "chain", "CHAIN");
    chainKnob.slider.setTooltip ("Enchaine les patterns : 3 = joue A, B, C puis recommence (a partir de la banque choisie)");
    addAndMakeVisible (midiTile);

    // Delay
    setupKnob (delayFbKnob, "dfb", "FEEDBACK");
    setupKnob (delayMixKnob, "dmix", "MIX");
    delayTimeBox.addItemList ({ "1/16", "1/8", "3/16", "1/4" }, 1);
    addAndMakeVisible (delayTimeBox);
    delayTimeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "dtime", delayTimeBox);
    for (auto* l : { &delayTimeLabel, &scaleLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (ravie::ui::monoFont (11.0f, true));
        l->setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
        addAndMakeVisible (l);
    }
    delayTimeLabel.setText ("TIME", juce::dontSendNotification);
    scaleLabel.setText ("SCALE", juce::dontSendNotification);

    // Aléatoire par rangée, dans une gamme
    for (int i = 0; i < acid::PatternGenerator::numScales; ++i)
        scaleBox.addItem (acid::PatternGenerator::scaleNames()[i], i + 1);
    scaleBox.setSelectedItemIndex (0, juce::dontSendNotification);
    scaleBox.setSelectedItemIndex (processor.genScale.load(), juce::dontSendNotification);
    generator.setScale (processor.genScale.load());
    scaleBox.onChange = [this]
    {
        generator.setScale (scaleBox.getSelectedItemIndex());
        processor.genScale.store (scaleBox.getSelectedItemIndex());
    };
    scaleBox.setTooltip ("Gamme utilisee par RANDOM, MUTATE et NOTES");
    addAndMakeVisible (scaleBox);
    const std::pair<juce::TextButton*, const char*> lanes[] = {
        { &laneNotes, "Retire au sort seulement les notes (rythme, accents et slides gardes)" },
        { &laneAccents, "Retire au sort seulement les accents" },
        { &laneSlides, "Retire au sort seulement les slides" },
        { &laneRhythm, "Retire au sort seulement le rythme (quels pas jouent)" } };
    for (int i = 0; i < 4; ++i)
    {
        lanes[i].first->setTooltip (lanes[i].second);
        lanes[i].first->onClick = [this, i] { generator.randomiseLane (processor.currentPattern(), i); };
        addAndMakeVisible (lanes[i].first);
    }
    for (auto* b : { &randomButton, &mutateButton, &clearButton })
        addAndMakeVisible (b);

    addAndMakeVisible (grid);

    setSize (editorWidth, editorHeight);
    startTimerHz (15);
}

void Acid303AudioProcessorEditor::timerCallback()
{
    // KEY LINK : la gamme affichée suit celle d'Anthem
    const int linked = processor.linkedScale.load();
    if (linked >= 0 && scaleBox.getSelectedItemIndex() != linked)
    {
        scaleBox.setSelectedItemIndex (linked, juce::dontSendNotification);
        generator.setScale (linked);
    }

    // BANK LEN : le potard LENGTH montre et règle la longueur du pattern affiché
    if (processor.apvts.getRawParameterValue ("banklen")->load() > 0.5f)
    {
        auto* lenParam = processor.apvts.getParameter ("length");
        const int bank = processor.playingBank.load();
        const int value = (int) processor.apvts.getRawParameterValue ("length")->load();
        if (bank != lenShownBank)
        {
            lenShownBank = bank;
            lastLenParam = processor.currentPattern().getLength();
            if (lastLenParam != value)
                lenParam->setValueNotifyingHost (lenParam->convertTo0to1 ((float) lastLenParam));
        }
        else if (value != lastLenParam)
        {
            lastLenParam = value;
            processor.currentPattern().setLength (value);
        }
    }
    else
        lenShownBank = -1;

    const int playing = processor.playingBank.load();
    const int selected = juce::jlimit (1, acid::numBanks, (int) processor.apvts.getRawParameterValue ("bank")->load()) - 1;
    if (playing == shownBank && selected == shownSelected)
        return;
    shownBank = playing;
    shownSelected = selected;
    using namespace ravie::ui::colours;
    for (int b = 0; b < acid::numBanks; ++b)
        bankButtons[(size_t) b].setColour (juce::TextButton::buttonColourId, b == playing ? accent : (b == selected ? accentDim : panelLight));
    grid.repaint();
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
    k.slider.setTooltip (ravie::ui::tooltipFor (processor.getName(), paramId));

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

    drawPluginHeader (g, getWidth(), "ACID303", "MONO BASS LINE // SEQ-16");

    drawPanel (g, synthPanel.toFloat(), "VOICE");
    drawPanel (g, seqPanel.toFloat(), "SEQUENCER");
    drawPanel (g, bankPanel.toFloat(), "PATTERN BANK");
    drawPanel (g, delayPanel.toFloat(), "DELAY");

    drawSerialPlate (g, getLocalBounds(), "RVE-A303 / V" + juce::String (JucePlugin_VersionString));
}

void Acid303AudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    // En-tête : boutons du séquenceur à droite
    auto header = area.removeFromTop (40);
    auto buttons = header.removeFromRight (330).reduced (0, 5);
    for (auto* b : { &randomButton, &mutateButton, &clearButton })
        b->setBounds (buttons.removeFromLeft (110).reduced (3, 0));
    header.removeFromRight (10);
    presetPicker->setBounds (header.removeFromRight (300).reduced (0, 7));

    area.removeFromTop (16); // bande de signalisation

    // Panneau synthé
    synthPanel = area.removeFromTop (150);
    {
        auto r = synthPanel.reduced (22, 0).withTrimmedTop (24).withTrimmedBottom (4);
        // À droite : DRIVE TYPE / SWEEP
        auto color = r.removeFromRight (290);
        r.removeFromRight (10);
        {
            auto col = color.removeFromLeft (110);
            distTypeLabel.setBounds (col.removeFromTop (16));
            distTypeBox.setBounds (col.removeFromTop (28).reduced (4, 0));
            col.removeFromTop (8);
            sweepShapeLabel.setBounds (col.removeFromTop (16));
            sweepShapeBox.setBounds (col.removeFromTop (28).reduced (4, 0));
            auto cell = color.removeFromLeft (80);
            sweepKnob.label.setBounds (cell.removeFromTop (16));
            sweepKnob.slider.setBounds (cell.reduced (4, 0));
            col = color;
            sweepRateLabel.setBounds (col.removeFromTop (16));
            sweepRateBox.setBounds (col.removeFromTop (28).reduced (4, 0));
        }
        const int w = r.getWidth() / (int) synthKnobs.size();
        for (auto& k : synthKnobs)
        {
            auto cell = r.removeFromLeft (w);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (4, 0));
        }
    }

    area.removeFromTop (10);

    // Rangée : banques de patterns | delay
    auto bankRow = area.removeFromTop (112);
    delayPanel = bankRow.removeFromRight (44 + 110 + 2 * 90);
    {
        auto r = delayPanel.reduced (22, 0).withTrimmedTop (24).withTrimmedBottom (4);
        auto col = r.removeFromLeft (110);
        delayTimeLabel.setBounds (col.removeFromTop (16));
        delayTimeBox.setBounds (col.removeFromTop (30).reduced (4, 0));
        for (auto* k : { &delayFbKnob, &delayMixKnob })
        {
            auto cell = r.removeFromLeft (90);
            k->label.setBounds (cell.removeFromTop (16));
            k->slider.setBounds (cell.reduced (6, 0));
        }
    }
    bankRow.removeFromRight (10);
    bankPanel = bankRow;
    {
        auto r = bankPanel.reduced (22, 0).withTrimmedTop (30).withTrimmedBottom (10);
        midiTile.setBounds (r.removeFromRight (150).reduced (0, 4));
        r.removeFromRight (10);
        auto cell = r.removeFromRight (90);
        chainKnob.label.setBounds (cell.removeFromTop (16).translated (0, -6));
        chainKnob.slider.setBounds (cell.translated (0, -6).reduced (6, 0));
        r.removeFromRight (10);
        const int w = juce::jmin (44, r.getWidth() / acid::numBanks);
        auto bankCells = r.withSizeKeepingCentre (w * acid::numBanks, 44);
        for (auto& b : bankButtons)
            b.setBounds (bankCells.removeFromLeft (w).reduced (2, 0));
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

        for (auto* k : { &seqKnobs[0], &seqKnobs[1], &seqKnobs[2], &evolveKnob })
        {
            auto cell = controls.removeFromLeft (92);
            k->label.setBounds (cell.removeFromTop (16));
            k->slider.setBounds (cell.reduced (6, 0));
        }
        auto toggles = controls.removeFromLeft (110).reduced (4, 0);
        for (auto* b : { &midiOutButton, &bankLenButton, &linkButton })
            b->setBounds (toggles.removeFromTop (34).reduced (0, 3));

        // Aléatoire par rangée
        auto lane = controls.removeFromRight (300);
        auto scaleCol = lane.removeFromLeft (120);
        scaleLabel.setBounds (scaleCol.removeFromTop (16));
        scaleBox.setBounds (scaleCol.removeFromTop (30).reduced (4, 0));
        lane.removeFromLeft (8);
        auto top = lane.removeFromTop (lane.getHeight() / 2).reduced (0, 4);
        auto bottom = lane.reduced (0, 4);
        laneNotes.setBounds (top.removeFromLeft (top.getWidth() / 2).reduced (2, 0));
        laneAccents.setBounds (top.reduced (2, 0));
        laneSlides.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2).reduced (2, 0));
        laneRhythm.setBounds (bottom.reduced (2, 0));
    }

    seq.removeFromTop (8);
    grid.setBounds (seq);
}

//==============================================================================
void AcidMidiTile::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    auto r = getLocalBounds().toFloat();
    g.setColour (isMouseOverOrDragging() ? colours::accent : colours::accentDim);
    g.fillRect (r);
    g.setColour (colours::accentBright);
    g.drawRect (r, 1.0f);
    g.setColour (colours::highlight);
    g.setFont (monoFont (13.0f, true));
    g.drawText ("DRAG MIDI", r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centredBottom);
    g.setFont (monoFont (9.0f, true));
    g.drawText ("VERS ABLETON", r.withTrimmedTop (r.getHeight() * 0.58f), juce::Justification::centredTop);
}

void AcidMidiTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;
    dragging = true;
    const auto file = processor.exportMidiClip();
    if (! file.existsAsFile())
    {
        dragging = false;
        return;
    }
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                               [safe = juce::Component::SafePointer<AcidMidiTile> (this)]
                                                               { if (safe != nullptr) safe->dragging = false; });
}

void AcidMidiTile::mouseUp (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() >= 6)
    {
        dragging = false;
        return;
    }
    const auto file = processor.exportMidiClip();
    if (file.existsAsFile())
        file.revealToUser();
}
