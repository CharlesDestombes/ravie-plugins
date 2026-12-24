#include "PluginEditor.h"
#include <ravie/ui/Tooltips.h>

namespace
{
constexpr int editorWidth = 1100;
constexpr int editorHeight = 736;
} // namespace

AcidFilterAudioProcessorEditor::AcidFilterAudioProcessorEditor (AcidFilterAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      display ([&p] {
          const float k = p.displayK.load (std::memory_order_relaxed);
          const float hz = p.displayCutoff.load (std::memory_order_relaxed);
          const float reso = juce::jlimit (0.0f, 1.0f, p.apvts.getRawParameterValue ("reso")->load());
          return ResponseDisplay::State { hz, k,
                                          AcidFilterAudioProcessor::makeupGain (k),
                                          p.apvts.getRawParameterValue ("cutoff")->load(),
                                          p.displayEnv.load (std::memory_order_relaxed),
                                          (int) p.apvts.getRawParameterValue ("mode")->load(),
                                          hz / AcidFilterAudioProcessor::cutoffCompensation (k),
                                          AcidFilterAudioProcessor::svfQ (reso),
                                          AcidFilterAudioProcessor::svfBandGain (reso) };
      }),
      triggerRow ([&p]() -> acidfilter::TriggerPattern& { return p.currentPattern(); }, p.playingStep, [&p] { return p.getPatternLength(); })
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> params[] = {
        { "cutoff", "CUTOFF" }, { "reso", "RESO" },     { "drive", "DRIVE" },  { "envmod", "ENV MOD" },
        { "decay", "DECAY" },   { "accent", "ACCENT" }, { "mix", "MIX" },      { "output", "OUTPUT" },
    };
    for (size_t i = 0; i < mainKnobs.size(); ++i)
        setupKnob (mainKnobs[i], params[i].first, params[i].second);
    setupKnob (lengthKnob, "length", "LENGTH");
    setupKnob (sensKnob, "sens", "SENS");

    setupCombo (sourceBox, sourceLabel, AcidFilterAudioProcessor::sourceChoices, "SOURCE");
    sourceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "source", sourceBox);
    setupCombo (rateBox, rateLabel, AcidFilterAudioProcessor::rateChoices, "RATE");
    rateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "rate", rateBox);

    setupCombo (modeBox, modeLabel, AcidFilterAudioProcessor::modeChoices, "MODE");
    modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "mode", modeBox);
    modeBox.setTooltip ("LP = passe-bas acid classique, HP = passe-haut, BP = passe-bande (plus fin, plus nasal)");
    setupCombo (lfoRateBox, lfoRateLabel, AcidFilterAudioProcessor::lfoRateChoices, "LFO RATE");
    lfoRateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "lforate", lfoRateBox);
    lfoRateBox.setTooltip ("Vitesse du LFO, calee sur le tempo d'Ableton");
    setupKnob (lfoAmtKnob, "lfoamt", "LFO AMT");
    lfoAmtKnob.slider.setTooltip ("Balayage automatique du filtre par le LFO (en octaves)");
    setupKnob (spreadKnob, "spread", "SPREAD");
    spreadKnob.slider.setTooltip ("Decale le filtre de gauche vers le bas et celui de droite vers le haut : son plus large");

    randomButton.onClick = [this] { processor.currentPattern().randomise(); };
    defaultButton.onClick = [this] { processor.currentPattern().loadDefault(); };
    clearButton.onClick = [this] { processor.currentPattern().clear(); };

    setupKnob (keyTrackKnob, "keytrk", "KEY TRACK");
    keyTrackKnob.slider.setTooltip ("Le cutoff suit les notes MIDI envoyees au plugin (C3 = cutoff tel quel, +1 octave = +1 octave a 100 %) : le filtre joue la melodie");
    bankLabel.setText ("PATTERN BANK", juce::dontSendNotification);
    bankLabel.setFont (ravie::ui::monoFont (11.0f, true));
    bankLabel.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    addAndMakeVisible (bankLabel);
    for (int b = 0; b < AcidFilterAudioProcessor::numBanks; ++b)
    {
        auto& btn = bankButtons[(size_t) b];
        btn.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + b)));
        btn.setTooltip ("Motif " + btn.getButtonText() + " (change au debut du prochain cycle). En MIDI : notes C-1 a G-1. Maj+clic : copie le motif affiche ici.");
        btn.onClick = [this, b]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown())
            {
                auto& src = processor.currentPattern();
                for (int i = 0; i < acidfilter::maxSteps; ++i)
                    processor.banks[(size_t) b].set (i, src.get (i));
            }
            auto* prm = processor.apvts.getParameter ("bank");
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (b + 1)));
        };
        addAndMakeVisible (btn);
    }
    for (auto* b : { &randomButton, &defaultButton, &clearButton })
        addAndMakeVisible (b);

    sourceHint.setFont (ravie::ui::monoFont (10.0f));
    sourceHint.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    sourceHint.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (sourceHint);

    presetPicker = std::make_unique<ravie::ui::FactoryPresetPicker> (AcidFilterAudioProcessor::factoryPresets(),
                                                                       [this] (int i) { processor.loadFactoryPreset (i); },
                                                                       [this] { return processor.presetIndex.load(); });
    addAndMakeVisible (*presetPicker);
    addAndMakeVisible (display);
    addAndMakeVisible (triggerRow);

    setSize (editorWidth, editorHeight);
    timerCallback();
    startTimerHz (10);
}

AcidFilterAudioProcessorEditor::~AcidFilterAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AcidFilterAudioProcessorEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxTextColourId, ravie::ui::colours::text);
    k.slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);
    k.slider.setTooltip (ravie::ui::tooltipFor (processor.getName(), paramId));
    if (auto* param = processor.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (ravie::ui::monoFont (11.0f, true));
    k.label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    addAndMakeVisible (k.label);
}

void AcidFilterAudioProcessorEditor::setupCombo (juce::ComboBox& box, juce::Label& label, const juce::StringArray& items,
                                                 const juce::String& name)
{
    box.addItemList (items, 1);
    addAndMakeVisible (box);
    label.setText (name, juce::dontSendNotification);
    label.setFont (ravie::ui::monoFont (11.0f, true));
    label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

void AcidFilterAudioProcessorEditor::timerCallback()
{
    const int playingB = processor.playingBank.load();
    const int selectedB = juce::jlimit (1, AcidFilterAudioProcessor::numBanks, (int) processor.apvts.getRawParameterValue ("bank")->load()) - 1;
    if (playingB != shownBank || selectedB != shownSelected)
    {
        shownBank = playingB;
        shownSelected = selectedB;
        using namespace ravie::ui::colours;
        for (int b = 0; b < AcidFilterAudioProcessor::numBanks; ++b)
            bankButtons[(size_t) b].setColour (juce::TextButton::buttonColourId, b == playingB ? accent : (b == selectedB ? accentDim : panelLight));
    }

    // Active / grise les contrôles selon la source de déclenchement
    const int source = processor.getSource();
    const bool seq = source == AcidFilterAudioProcessor::sourceSeq;
    const bool input = source == AcidFilterAudioProcessor::sourceInput || source == AcidFilterAudioProcessor::sourceSidechain;

    auto setActive = [] (juce::Component& c, bool on)
    {
        if (c.isEnabled() != on)
        {
            c.setEnabled (on);
            c.setAlpha (on ? 1.0f : 0.35f);
            c.repaint();
        }
    };

    setActive (triggerRow, seq);
    setActive (rateBox, seq);
    setActive (rateLabel, seq);
    setActive (lengthKnob.slider, seq);
    setActive (lengthKnob.label, seq);
    setActive (sensKnob.slider, input);
    setActive (sensKnob.label, input);
    for (auto* b : { &randomButton, &defaultButton, &clearButton })
        setActive (*b, seq);

    const char* hints[] = { "SYNC TEMPO HOTE / CLIC : TRIG > ACCENT > OFF",
                            "ENVOIE UN CLIP MIDI SUR CE PLUGIN / VELOCITE >= 110 = ACCENT",
                            "SUIT LE NIVEAU DU SIGNAL D'ENTREE / REGLER SENS",
                            "SUIT LA PISTE CHOISIE DANS LE MENU SIDECHAIN D'ABLETON / REGLER SENS" };
    sourceHint.setText (hints[juce::jlimit (0, 3, source)], juce::dontSendNotification);
}

void AcidFilterAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;
    g.fillAll (background);

    drawPluginHeader (g, getWidth(), "ACIDFILTER", "DIODE LADDER // ACCENT ENVELOPE");

    drawPanel (g, displayPanel.toFloat(), "RESPONSE");
    drawPanel (g, controlPanel.toFloat(), "FILTER  /  ENVELOPE  /  OUTPUT");
    drawPanel (g, triggerPanel.toFloat(), "TRIGGER");
    drawPanel (g, modPanel.toFloat(), "MODE  /  LFO  /  STEREO  /  KEY  /  BANK");

    for (float x : dividerX)
        drawGroupDivider (g, x, (float) controlPanel.getY() + 26.0f, (float) controlPanel.getBottom() - 12.0f);

    drawSerialPlate (g, getLocalBounds(), "RVE-AF01 / V" + juce::String (JucePlugin_VersionString));
}

void AcidFilterAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (40);
    auto buttons = header.removeFromRight (330).reduced (0, 5);
    for (auto* b : { &randomButton, &defaultButton, &clearButton })
        b->setBounds (buttons.removeFromLeft (110).reduced (3, 0));
    header.removeFromRight (10);
    presetPicker->setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    // Affichage de la courbe
    displayPanel = area.removeFromTop (196);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (14));
    area.removeFromTop (10);

    // Potards, en 3 groupes : FILTER (3) | ENVELOPE (3) | OUTPUT (2)
    controlPanel = area.removeFromTop (146);
    {
        auto r = controlPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        const int w = r.getWidth() / 8;
        for (size_t i = 0; i < mainKnobs.size(); ++i)
        {
            auto cell = r.removeFromLeft (w);
            mainKnobs[i].label.setBounds (cell.removeFromTop (16));
            mainKnobs[i].slider.setBounds (cell.reduced (6, 0));
            if (i == 2 || i == 5)
                dividerX[i == 2 ? 0 : 1] = (float) r.getX();
        }
    }
    area.removeFromTop (10);

    // Mode, LFO, stéréo
    modPanel = area.removeFromTop (116);
    {
        auto r = modPanel.reduced (22, 0).withTrimmedTop (30).withTrimmedBottom (8);
        auto placeCombo = [&] (juce::Label& l, juce::ComboBox& b)
        {
            auto col = r.removeFromLeft (130);
            l.setBounds (col.removeFromTop (16));
            b.setBounds (col.removeFromTop (28));
            r.removeFromLeft (24);
        };
        placeCombo (modeLabel, modeBox);
        placeCombo (lfoRateLabel, lfoRateBox);
        for (auto* k : { &lfoAmtKnob, &spreadKnob, &keyTrackKnob })
        {
            auto cell = r.removeFromLeft (96).withTrimmedTop (-14);
            k->label.setBounds (cell.removeFromTop (16));
            k->slider.setBounds (cell.reduced (10, 0));
        }
        r.removeFromLeft (8);
        bankLabel.setBounds (r.removeFromTop (16));
        auto bankCells = r.removeFromTop (32);
        const int bw = juce::jmin (34, bankCells.getWidth() / AcidFilterAudioProcessor::numBanks);
        for (auto& b : bankButtons)
            b.setBounds (bankCells.removeFromLeft (bw).reduced (2, 0));
    }
    area.removeFromTop (10);

    // Déclenchement
    triggerPanel = area;
    auto t = triggerPanel.reduced (22, 10).withTrimmedTop (16);
    sourceHint.setBounds (t.removeFromBottom (16).withTrimmedLeft (348));

    auto combos = t.removeFromLeft (130);
    sourceLabel.setBounds (combos.removeFromTop (16));
    sourceBox.setBounds (combos.removeFromTop (26));
    combos.removeFromTop (6);
    rateLabel.setBounds (combos.removeFromTop (16));
    rateBox.setBounds (combos.removeFromTop (26));

    t.removeFromLeft (10);
    for (auto* k : { &lengthKnob, &sensKnob })
    {
        auto cell = t.removeFromLeft (100);
        k->label.setBounds (cell.removeFromTop (16));
        k->slider.setBounds (cell.reduced (10, 0));
    }

    t.removeFromLeft (8);
    triggerRow.setBounds (t.withTrimmedTop (8).withTrimmedBottom (6));
}
