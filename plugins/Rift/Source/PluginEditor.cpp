#include "PluginEditor.h"
#include <ravie/ui/Tooltips.h>

#include <random>

namespace
{
constexpr int editorWidth = 1080;
constexpr int editorHeight = 752;
} // namespace

RiftAudioProcessorEditor::RiftAudioProcessorEditor (RiftAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      pad (*p.apvts.getParameter ("macrox"), *p.apvts.getParameter ("macroy")),
      dragTile (p),
      presetPicker (RiftAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      cloud (p)
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> grainParams[] = {
        { "size", "SIZE" },     { "density", "DENSITY" }, { "spray", "SPRAY" }, { "pitch", "PITCH" },
        { "spread", "SPREAD" }, { "reverse", "REVERSE" }, { "width", "WIDTH" }, { "shape", "SHAPE" },
        { "cloud", "CLOUD" },   { "feedback", "FEEDBACK" },
    };
    for (size_t i = 0; i < grainKnobs.size(); ++i)
        setupKnob (grainKnobs[i], grainParams[i].first, grainParams[i].second);

    setupKnob (glitchKnobs[0], "stutter", "STUTTER");
    setupKnob (glitchKnobs[1], "chaos", "CHAOS");

    setupKnob (spaceKnobs[0], "dfb", "D.FEEDBK");
    setupKnob (spaceKnobs[1], "dmix", "D.LEVEL");
    setupKnob (spaceKnobs[2], "rsize", "R.SIZE");
    setupKnob (spaceKnobs[3], "rmix", "R.LEVEL");

    setupKnob (masterKnobs[0], "tone", "TONE");
    setupKnob (masterKnobs[1], "mix", "MIX");
    setupKnob (masterKnobs[2], "output", "OUTPUT");

    setupKnob (atmosKnobs[0], "bloom", "BLOOM");
    setupKnob (atmosKnobs[1], "haze", "HAZE");
    setupKnob (atmosKnobs[2], "drift", "DRIFT");
    addAndMakeVisible (presetPicker);

    rateBox.addItemList (RiftAudioProcessor::rateChoices, 1);
    delayBox.addItemList (RiftAudioProcessor::delayChoices, 1);
    addAndMakeVisible (rateBox);
    addAndMakeVisible (delayBox);
    rateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "rate", rateBox);
    delayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "dtime", delayBox);
    setupLabel (rateLabel, "RATE");
    setupLabel (delayLabel, "DELAY");

    // Jeu : clavier, gamme, freeze calé, ducking, pad X/Y
    scaleBox.addItemList (RiftAudioProcessor::scaleChoices, 1);
    freezeSyncBox.addItemList ({ "FREE", "BEAT", "BAR" }, 1);
    addAndMakeVisible (scaleBox);
    addAndMakeVisible (freezeSyncBox);
    scaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "scale", scaleBox);
    freezeSyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "fsync", freezeSyncBox);
    setupLabel (scaleLabel, "SCALE");
    setupLabel (freezeSyncLabel, "FREEZE SYNC");
    scaleBox.setTooltip ("Ramene la hauteur des grains (et des intervalles de SPREAD) sur une gamme : le shimmer reste dans la tonalite");
    freezeSyncBox.setTooltip ("BEAT / BAR : FREEZE (bouton ou pedale de sustain) ne bascule que sur le prochain temps / la prochaine mesure");
    keysButton.setClickingTogglesState (true);
    keysButton.setTooltip ("Les grains ne jouent que pendant les notes MIDI, a leur hauteur (C3 = hauteur d'origine). Plusieurs notes = accord.");
    addAndMakeVisible (keysButton);
    keysAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "keys", keysButton);
    setupKnob (duckKnob, "duck", "DUCK");
    duckKnob.slider.setTooltip ("L'effet s'efface quand le son sec joue et remonte dans les silences : plus de clarte");
    setupLabel (playHint, "MIDI : NOTES = HAUTEUR DES GRAINS (KEYS) / PEDALE DE SUSTAIN = FREEZE");
    playHint.setFont (ravie::ui::monoFont (10.0f));
    addAndMakeVisible (pad);

    // Capture : les dernières mesures, à glisser dans Ableton
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter ("capbars")))
        captureBox.addItemList (c->choices, 1);
    captureBox.setTooltip ("Nombre de mesures que donne la tuile DRAG AUDIO");
    captureAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "capbars", captureBox);
    addAndMakeVisible (captureBox);
    addAndMakeVisible (dragTile);

    // Snapshots A / B + MORPH
    setupKnob (morphKnob, "morph", "MORPH");
    morphKnob.slider.setTooltip ("Glisse de A a B : tous les reglages de son (grain, glitch, espace, mix) suivent. A automatiser.");
    snapAButton.setTooltip ("Memorise les reglages actuels dans A");
    snapBButton.setTooltip ("Memorise les reglages actuels dans B");
    snapAButton.onClick = [this] { processor.storeSnapshot (0); timerCallback(); };
    snapBButton.onClick = [this] { processor.storeSnapshot (1); timerCallback(); };
    morphButton.setClickingTogglesState (true);
    morphButton.setTooltip ("Actif (avec A et B memorises) : le potard MORPH remplace les potards de son");
    for (juce::Component* c : { (juce::Component*) &snapAButton, (juce::Component*) &snapBButton, (juce::Component*) &morphButton })
        addAndMakeVisible (c);
    morphAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "morphon", morphButton);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter ("mauto")))
        morphAutoBox.addItemList (c->choices, 1);
    morphAutoBox.setTooltip ("MORPH tout seul pendant la lecture, cale sur les mesures : A>B monte de A a B sur 4, 8 ou 16 mesures "
                             "(une montee de break), A<>B fait l'aller-retour. OFF = le potard MORPH.");
    addAndMakeVisible (morphAutoBox);
    morphAutoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "mauto", morphAutoBox);

    for (auto* b : { &syncButton, &freezeButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "sync", syncButton);
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "freeze", freezeButton);

    diceButton.onClick = [this] { rollDice(); };
    initButton.onClick = [this] { initialise(); };
    addAndMakeVisible (diceButton);
    addAndMakeVisible (initButton);

    addAndMakeVisible (cloud);

    setSize (editorWidth, editorHeight);
    timerCallback();
    startTimerHz (4);
}

RiftAudioProcessorEditor::~RiftAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void RiftAudioProcessorEditor::timerCallback()
{
    // Un snapshot mémorisé s'allume
    snapAButton.setToggleState (processor.hasSnapshot (0), juce::dontSendNotification);
    snapBButton.setToggleState (processor.hasSnapshot (1), juce::dontSendNotification);
    // MORPH AUTO : le libellé du potard montre où en est le glissement
    const float shown = processor.morphShown.load();
    const bool autoOn = processor.apvts.getRawParameterValue ("mauto")->load() > 0.5f;
    const juce::String label = autoOn && shown >= 0.0f ? "AUTO " + juce::String (juce::roundToInt (shown * 100.0f)) + "%" : juce::String ("MORPH");
    if (morphKnob.label.getText() != label)
        morphKnob.label.setText (label, juce::dontSendNotification);
}

void RiftAudioProcessorEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name)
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

    setupLabel (k.label, name);
    k.label.setJustificationType (juce::Justification::centred);
}

void RiftAudioProcessorEditor::setupLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (ravie::ui::monoFont (11.0f, true));
    label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

void RiftAudioProcessorEditor::rollDice()
{
    // Tire au sort les réglages de texture (pas le mix, le volume ni le freeze),
    // dans des plages choisies pour rester musicales.
    struct Range { const char* id; float lo, hi; };
    static constexpr Range ranges[] = {
        { "size", 0.15f, 0.85f },  { "density", 0.2f, 0.8f }, { "spray", 0.0f, 0.9f },   { "spread", 0.0f, 0.8f },
        { "reverse", 0.0f, 0.8f }, { "width", 0.4f, 1.0f },   { "shape", 0.0f, 1.0f },   { "stutter", 0.0f, 0.55f },
        { "chaos", 0.1f, 0.8f },   { "dfb", 0.15f, 0.8f },    { "dmix", 0.1f, 0.6f },    { "rsize", 0.4f, 1.0f },
        { "rmix", 0.2f, 0.8f },    { "tone", 0.3f, 0.7f },    { "feedback", 0.0f, 0.5f }, { "rate", 0.0f, 1.0f },
        { "dtime", 0.0f, 1.0f },   { "bloom", 0.0f, 0.7f },   { "haze", 0.0f, 0.6f },    { "drift", 0.0f, 0.7f },
    };

    std::mt19937 rng (std::random_device {}());
    std::uniform_real_distribution<float> uni (0.0f, 1.0f);
    for (const auto& r : ranges)
    {
        if (auto* param = processor.apvts.getParameter (r.id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (r.lo + (r.hi - r.lo) * uni (rng));
            param->endChangeGesture();
        }
    }

    // Pitch : surtout des intervalles consonants
    static constexpr float pitches[] = { 0.0f, 0.0f, 0.0f, 12.0f, -12.0f, 7.0f, -5.0f, 5.0f };
    if (auto* pitch = processor.apvts.getParameter ("pitch"))
    {
        pitch->beginChangeGesture();
        pitch->setValueNotifyingHost (pitch->convertTo0to1 (pitches[rng() % 8]));
        pitch->endChangeGesture();
    }
}

void RiftAudioProcessorEditor::initialise()
{
    for (auto* param : processor.getParameters())
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }
}

void RiftAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    g.fillAll (colours::background);

    drawPluginHeader (g, getWidth(), "RIFT", "GRANULAR // GLITCH // SPACE");

    drawPanel (g, cloudPanel.toFloat(), "CLOUD");
    drawPanel (g, grainPanel.toFloat(), "GRAIN");
    drawPanel (g, atmosPanel.toFloat(), "ATMOSPHERE");
    drawPanel (g, glitchPanel.toFloat(), "GLITCH");
    drawPanel (g, spacePanel.toFloat(), "SPACE");
    drawPanel (g, masterPanel.toFloat(), "MASTER");
    drawPanel (g, playPanel.toFloat(), "PLAY");
    drawGroupDivider (g, grainDividerX, (float) grainPanel.getY() + 26.0f, (float) grainPanel.getBottom() - 12.0f);

    drawSerialPlate (g, getLocalBounds(), "RVE-RF01 / V" + juce::String (JucePlugin_VersionString));
}

void RiftAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (40);
    auto buttons = header.removeFromRight (370).reduced (0, 5);
    freezeButton.setBounds (buttons.removeFromRight (140).reduced (3, 0));
    initButton.setBounds (buttons.removeFromRight (110).reduced (3, 0));
    diceButton.setBounds (buttons.removeFromRight (110).reduced (3, 0));
    presetPicker.setBounds (header.removeFromRight (290).reduced (6, 7));
    area.removeFromTop (16);

    // Nuage
    cloudPanel = area.removeFromTop (220);
    {
        auto r = cloudPanel.reduced (22, 10).withTrimmedTop (14);
        pad.setBounds (r.removeFromRight (r.getHeight()));
        r.removeFromRight (14);
        cloud.setBounds (r);
    }
    area.removeFromTop (10);

    // Grains : 8 potards de grain | 2 potards de nuage, puis ATMOSPHERE (3 potards)
    grainPanel = area.removeFromTop (146);
    atmosPanel = grainPanel.removeFromRight (44 + 3 * 74);
    grainPanel.removeFromRight (10);
    {
        auto r = atmosPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        for (auto& k : atmosKnobs)
        {
            auto cell = r.removeFromLeft (74);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (4, 0));
        }
    }
    {
        auto r = grainPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        const int w = r.getWidth() / (int) grainKnobs.size();
        for (size_t i = 0; i < grainKnobs.size(); ++i)
        {
            if (i == 8)
                grainDividerX = (float) r.getX();
            auto cell = r.removeFromLeft (w);
            grainKnobs[i].label.setBounds (cell.removeFromTop (16));
            grainKnobs[i].slider.setBounds (cell.reduced (6, 0));
        }
    }
    area.removeFromTop (10);

    // Rangée JEU
    playPanel = area.removeFromTop (116);
    {
        auto r = playPanel.reduced (22, 0).withTrimmedTop (30).withTrimmedBottom (8);
        playHint.setBounds (r.removeFromBottom (14).withTrimmedLeft (560));
        keysButton.setBounds (r.removeFromLeft (110).withTrimmedTop (14).withHeight (30));
        r.removeFromLeft (24);
        for (auto [l, b] : { std::pair<juce::Label*, juce::ComboBox*> { &scaleLabel, &scaleBox }, { &freezeSyncLabel, &freezeSyncBox } })
        {
            auto col = r.removeFromLeft (140);
            l->setBounds (col.removeFromTop (16));
            b->setBounds (col.removeFromTop (28));
            r.removeFromLeft (24);
        }
        auto cell = r.removeFromLeft (90).withTrimmedTop (-18);
        duckKnob.label.setBounds (cell.removeFromTop (16));
        duckKnob.slider.setBounds (cell.reduced (4, 0));

        r.removeFromLeft (14);
        cell = r.removeFromLeft (124).withTrimmedTop (-16).withTrimmedBottom (3);
        captureBox.setBounds (cell.removeFromBottom (22));
        cell.removeFromBottom (4);
        dragTile.setBounds (cell);

        // Snapshots, à droite
        auto snap = playPanel.reduced (22, 0).withTrimmedTop (30).withTrimmedBottom (22);
        auto knobCell = snap.removeFromRight (90).withTrimmedTop (-18);
        morphKnob.label.setBounds (knobCell.removeFromTop (16));
        morphKnob.slider.setBounds (knobCell.reduced (4, 0));
        snap.removeFromRight (10);
        auto col = snap.removeFromRight (200);
        auto top = col.removeFromTop (28);
        snapAButton.setBounds (top.removeFromLeft (98));
        snapBButton.setBounds (top.removeFromRight (98));
        col.removeFromTop (8);
        auto bottom = col.removeFromTop (28);
        morphButton.setBounds (bottom.removeFromLeft (98));
        morphAutoBox.setBounds (bottom.removeFromRight (98));
    }
    area.removeFromTop (10);

    // Rangée du bas : GLITCH | SPACE | MASTER
    auto bottom = area;
    constexpr int knobW = 78;

    auto layoutKnobs = [] (juce::Rectangle<int> r, auto& knobs)
    {
        for (auto& k : knobs)
        {
            auto cell = r.removeFromLeft (knobW);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (4, 0));
        }
    };

    glitchPanel = bottom.removeFromLeft (44 + 104 + 2 * knobW);
    {
        auto r = glitchPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        auto col = r.removeFromLeft (96);
        rateLabel.setBounds (col.removeFromTop (16));
        rateBox.setBounds (col.removeFromTop (26));
        col.removeFromTop (10);
        syncButton.setBounds (col.removeFromTop (28));
        r.removeFromLeft (6);
        layoutKnobs (r, glitchKnobs);
    }
    bottom.removeFromLeft (10);

    spacePanel = bottom.removeFromLeft (44 + 104 + 4 * knobW);
    {
        auto r = spacePanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        auto col = r.removeFromLeft (96);
        delayLabel.setBounds (col.removeFromTop (16));
        delayBox.setBounds (col.removeFromTop (26));
        r.removeFromLeft (6);
        layoutKnobs (r, spaceKnobs);
    }
    bottom.removeFromLeft (10);

    masterPanel = bottom;
    {
        auto r = masterPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        r = r.withSizeKeepingCentre (3 * knobW, r.getHeight());
        layoutKnobs (r, masterKnobs);
    }
}

//==============================================================================
juce::String AudioDragTile::status() const
{
    const int bars = processor.recorder.available (processor.captureBars());
    if (bars > 0)
        return juce::String (bars) + (bars > 1 ? " MESURES PRETES" : " MESURE PRETE");
    return processor.recorder.hasAudio() ? "PRET" : "LANCE LA LECTURE";
}

void AudioDragTile::timerCallback()
{
    if (const auto now = status(); now != shown)
    {
        shown = now;
        repaint();
    }
}

void AudioDragTile::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    auto r = getLocalBounds().toFloat();
    const bool ready = processor.recorder.hasAudio();
    g.setColour (ready && isMouseOverOrDragging() ? colours::accent : (ready ? colours::accentDim : colours::background));
    g.fillRect (r);
    g.setColour (ready ? colours::accentBright : colours::outlineStrong);
    g.drawRect (r, 1.0f);
    g.setColour (ready ? colours::highlight : colours::textDim);
    g.setFont (monoFont (12.0f, true));
    g.drawText ("DRAG AUDIO", r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centredBottom);
    g.setFont (monoFont (9.0f, true));
    g.drawText (status(), r.withTrimmedTop (r.getHeight() * 0.6f), juce::Justification::centredTop);
}

void AudioDragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;
    dragging = true;
    const auto file = processor.exportCapture();
    if (! file.existsAsFile())
    {
        dragging = false;
        return;
    }
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                               [safe = juce::Component::SafePointer<AudioDragTile> (this)]
                                                               { if (safe != nullptr) safe->dragging = false; });
}

void AudioDragTile::mouseUp (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() >= 6)
    {
        dragging = false;
        return;
    }
    const auto file = processor.exportCapture();
    if (file.existsAsFile())
        file.revealToUser();
}

//==============================================================================
void XYPad::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    auto r = getLocalBounds().toFloat();
    g.setColour (colours::background);
    g.fillRect (r);
    g.setColour (colours::outline);
    for (int i = 1; i < 4; ++i)
    {
        g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
        g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
    }
    g.setColour (colours::outlineStrong);
    g.drawRect (r, 1.0f);
    g.setFont (monoFont (9.0f, true));
    g.setColour (colours::textDim);
    auto in = r.reduced (5.0f);
    g.drawText ("CHAOS", in, juce::Justification::centredTop);
    g.drawText ("CALME", in, juce::Justification::centredBottom);
    g.drawText ("FIN", in, juce::Justification::centredLeft);
    g.drawText ("LARGE", in, juce::Justification::centredRight);

    auto pr = r.reduced (6.0f);
    const float x = pr.getX() + px.getValue() * pr.getWidth();
    const float y = pr.getBottom() - py.getValue() * pr.getHeight();
    g.setColour (colours::accent.withAlpha (0.25f));
    g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
    g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
    g.setColour (colours::accent.withAlpha (0.35f));
    g.fillEllipse (x - 14.0f, y - 14.0f, 28.0f, 28.0f);
    g.setColour (colours::accentBright);
    g.fillEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
}
