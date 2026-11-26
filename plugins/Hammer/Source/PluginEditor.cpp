#include "PluginEditor.h"
#include <ravie/ui/Tooltips.h>
#include "Presets.h"

namespace
{
constexpr int editorWidth = 1140;
constexpr int editorHeight = 948;
constexpr int knobW = 72;
} // namespace

HammerAudioProcessorEditor::HammerAudioProcessorEditor (HammerAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      dragTile (p),
      typeSelector (*p.apvts.getParameter ("dtype"), 2),
      display (p)
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> pitchParams[] = {
        { "tune", "TUNE" }, { "pstart", "START" }, { "ptime", "TIME" }, { "pcurve", "CURVE" }, { "tdrop", "DROP" } };
    for (size_t i = 0; i < pitchKnobs.size(); ++i)
        setupKnob (pitchKnobs[i], pitchParams[i].first, pitchParams[i].second);

    const std::pair<const char*, const char*> ampParams[] = {
        { "wave", "WAVE" }, { "attack", "ATTACK" }, { "hold", "HOLD" }, { "tail", "TAIL" }, { "tshape", "SHAPE" } };
    for (size_t i = 0; i < ampKnobs.size(); ++i)
        setupKnob (ampKnobs[i], ampParams[i].first, ampParams[i].second);

    setupKnob (clickKnobs[0], "click", "LEVEL");
    setupKnob (clickKnobs[1], "ctone", "TONE");

    const std::pair<const char*, const char*> distParams[] = {
        { "drive", "DRIVE" },   { "focus", "FOCUS" }, { "bite", "BITE" }, { "bfreq", "FREQ" },
        { "amount", "AMOUNT" }, { "smash", "SMASH" }, { "tone", "TONE" }, { "crush", "CRUSH" } };
    for (size_t i = 0; i < distKnobs.size(); ++i)
        setupKnob (distKnobs[i], distParams[i].first, distParams[i].second);

    setupKnob (outKnobs[0], "sub", "SUB");
    setupKnob (outKnobs[1], "velsens", "VELO");
    setupKnob (outKnobs[2], "output", "OUTPUT");

    // Basse calée sur le kick
    setupKnob (bassKnobs[0], "blevel", "LEVEL");
    setupKnob (bassKnobs[1], "btune", "TUNE");
    setupKnob (bassKnobs[2], "bdecay", "DECAY");
    setupKnob (bassKnobs[3], "bpunch", "PUNCH");
    setupKnob (bassKnobs[4], "rduck", "RMB DUCK");
    bassKnobs[0].slider.setTooltip ("Volume de la basse (elle passe dans la meme chaine de distorsion que le kick)");
    bassKnobs[1].slider.setTooltip ("Hauteur de la basse par rapport au kick (0 = meme note, ideal en rolling)");
    bassKnobs[2].slider.setTooltip ("Longueur de chaque coup de basse");
    bassKnobs[3].slider.setTooltip ("Petit balayage de hauteur au debut de chaque coup : plus d'attaque");
    bassKnobs[4].slider.setTooltip ("La basse creuse le RUMBLE : le grondement se retire quand la basse joue");
    setupLabel (bassLabel, "PATTERN");
    bassBox.addItemList (HammerAudioProcessor::bassChoices, 1);
    bassBox.setTooltip ("Basse jouee sur la grille du tempo, seulement dans les temps ou un kick a tape : OFFBEAT (contretemps), ROLLING (3 doubles apres le kick), GALLOP, TRIPLET");
    addAndMakeVisible (bassBox);
    bassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "bass", bassBox);
    linkButton.setClickingTogglesState (true);
    linkButton.setTooltip ("Suit la tonalite d'Anthem (KEY LINK) : le kick et la basse sont accordes sur la fondamentale, quelle que soit la note jouee");
    addAndMakeVisible (linkButton);
    linkAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "link", linkButton);

    for (auto* b : { &keyTrackButton, &clipButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    keyTrackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "keytrack", keyTrackButton);
    clipAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "clip", clipButton);

    addAndMakeVisible (typeSelector);
    setupLabel (typeLabel, "TYPE");

    // Barre de presets
    addAndMakeVisible (presetBox);
    presetBox.onChange = [this] { presetChosen(); };
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this] { savePreset(); };
    for (auto* b : { &prevButton, &nextButton, &saveButton })
        addAndMakeVisible (b);
    refreshPresetList();

    // Couche de transitoire
    setupKnob (layerKnobs[0], "tlevel", "LEVEL");
    setupKnob (layerKnobs[1], "ttune", "TUNE");
    layerKnobs[0].slider.setTooltip ("Volume du sample d'attaque importe (OFF = desactive)");
    layerKnobs[1].slider.setTooltip ("Transposition du sample d'attaque");
    layerLoadButton.setTooltip ("Charge un WAV ou AIFF (2 s max) joue a chaque coup par-dessus le kick : ton clic, ton attaque, un snare...");
    layerLoadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Sample d'attaque", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult() == juce::File())
                                      return;
                                  if (processor.loadLayerFile (fc.getResult()))
                                  {
                                      if (processor.apvts.getRawParameterValue ("tlevel")->load() < 0.01f)
                                          processor.apvts.getParameter ("tlevel")->setValueNotifyingHost (0.6f);
                                  }
                                  else
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Fichier refuse",
                                                                              "Fichier audio illisible ou trop gros (4 Mo max).");
                              });
    };
    layerClearButton.onClick = [this] { processor.clearLayer(); };
    setupLabel (layerNameLabel, "AUCUN SAMPLE");
    layerNameLabel.setJustificationType (juce::Justification::centred);

    // Rumble
    const std::pair<const char*, const char*> rumbleParams[] = { { "rumble", "AMOUNT" }, { "rsize", "SIZE" }, { "rtone", "TONE" }, { "rdrive", "DRIVE" } };
    for (size_t i = 0; i < rumbleKnobs.size(); ++i)
        setupKnob (rumbleKnobs[i], rumbleParams[i].first, rumbleParams[i].second);
    rumbleKnobs[0].slider.setTooltip ("Grondement : le kick part dans une reverbe saturee et filtree, qui se creuse a chaque coup");
    rumbleKnobs[1].slider.setTooltip ("Longueur de la reverbe du rumble");
    rumbleKnobs[2].slider.setTooltip ("Filtre du rumble : plus bas = plus sourd");
    rumbleKnobs[3].slider.setTooltip ("Saturation de la reverbe");

    // Dé par style
    styleBox.addItemList ({ "GABBER", "HARDSTYLE", "FRENCHCORE", "INDUSTRIAL" }, 1);
    styleBox.setSelectedItemIndex (0, juce::dontSendNotification);
    styleBox.setTooltip ("Style du tirage au hasard");
    diceButton.setTooltip ("Tire un kick au hasard dans le style choisi (garde la sortie, le key track et le sample importe)");
    diceButton.onClick = [this] { processor.randomizeStyle (styleBox.getSelectedItemIndex()); };

    for (auto* c : std::initializer_list<juce::Component*> { &layerLoadButton, &layerClearButton, &layerNameLabel, &styleBox, &diceButton, &dragTile })
        addAndMakeVisible (c);

    hitPad.onHit = [this] { processor.hitFromUI(); };
    addAndMakeVisible (display);
    addAndMakeVisible (hitPad);

    setSize (editorWidth, editorHeight);
    startTimerHz (5);
}

HammerAudioProcessorEditor::~HammerAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void HammerAudioProcessorEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name)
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

void HammerAudioProcessorEditor::setupLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (ravie::ui::monoFont (11.0f, true));
    label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

//==============================================================================
void HammerAudioProcessorEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    const auto& factory = hammer::factoryPresets();
    presetBox.addSectionHeading ("FACTORY");
    for (size_t i = 0; i < factory.size(); ++i)
        presetBox.addItem (factory[i].name, (int) i + 1);

    userPresets = hammer::listUserPresets();
    if (! userPresets.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("USER");
        for (int i = 0; i < userPresets.size(); ++i)
            presetBox.addItem (userPresets[i].getFileNameWithoutExtension().toUpperCase(), userIdOffset + i);
    }

    shownPresetName.clear();
    timerCallback();
}

void HammerAudioProcessorEditor::presetChosen()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0)
        return;

    if (id >= userIdOffset)
    {
        const auto file = userPresets[id - userIdOffset];
        if (hammer::loadUserPreset (processor.apvts, file))
            processor.setPresetName (file.getFileNameWithoutExtension().toUpperCase());
    }
    else
    {
        processor.loadFactoryPreset (id - 1);
    }
}

void HammerAudioProcessorEditor::stepPreset (int delta)
{
    juce::Array<int> ids;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        ids.add (presetBox.getItemId (i));
    if (ids.isEmpty())
        return;

    const int index = ids.indexOf (presetBox.getSelectedId());
    const int next = ((index < 0 ? 0 : index + delta) % ids.size() + ids.size()) % ids.size();
    presetBox.setSelectedId (ids[next], juce::sendNotificationSync);
}

void HammerAudioProcessorEditor::savePreset()
{
    const auto folder = hammer::userPresetFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Enregistrer le preset", folder.getChildFile ("MON KICK.hammer"), "*.hammer");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();
                              if (file == juce::File())
                                  return;
                              file = file.withFileExtension ("hammer");
                              if (hammer::saveUserPreset (processor.apvts, file))
                              {
                                  processor.setPresetName (file.getFileNameWithoutExtension().toUpperCase());
                                  refreshPresetList();
                              }
                          });
}

void HammerAudioProcessorEditor::timerCallback()
{
    const auto layer = processor.getLayerName();
    const auto layerText = layer.isEmpty() ? juce::String ("AUCUN SAMPLE") : layer.toUpperCase();
    if (layerNameLabel.getText() != layerText)
        layerNameLabel.setText (layerText, juce::dontSendNotification);

    // Affiche le nom du preset courant (il peut changer depuis l'hôte)
    const auto name = processor.getPresetName();
    if (name == shownPresetName)
        return;
    shownPresetName = name;

    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == name)
        {
            presetBox.setSelectedId (presetBox.getItemId (i), juce::dontSendNotification);
            return;
        }
    presetBox.setText (name, juce::dontSendNotification);
}

//==============================================================================
void HammerAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    g.fillAll (colours::background);

    drawPluginHeader (g, getWidth(), "HAMMER", "HARDCORE KICK FORGE");

    drawPanel (g, displayPanel.toFloat(), "KICK");
    drawPanel (g, pitchPanel.toFloat(), "PITCH ENVELOPE");
    drawPanel (g, ampPanel.toFloat(), "BODY / TAIL");
    drawPanel (g, clickPanel.toFloat(), "CLICK");
    drawPanel (g, distPanel.toFloat(), "DISTORTION CHAIN");
    drawPanel (g, outPanel.toFloat(), "OUTPUT STAGE");
    drawPanel (g, layerPanel.toFloat(), "TRANSIENT LAYER");
    drawPanel (g, rumblePanel.toFloat(), "RUMBLE");
    drawPanel (g, dicePanel.toFloat(), "DICE");
    drawPanel (g, exportPanel.toFloat(), "EXPORT");
    drawPanel (g, bassPanel.toFloat(), "BASS // KICK + BASS");

    // Flèches de la chaîne : DRIVE > FOCUS > BITE/FREQ > TYPE/AMOUNT > SMASH > TONE > CRUSH
    g.setColour (colours::accent);
    for (size_t i : { (size_t) 0, (size_t) 1, (size_t) 3, (size_t) 4, (size_t) 5, (size_t) 6 })
    {
        const auto b = distKnobs[i].label.getBounds().toFloat();
        const float x = b.getRight(), y = b.getCentreY();
        juce::Path arrow;
        arrow.addTriangle (x - 3.0f, y - 4.0f, x - 3.0f, y + 4.0f, x + 3.0f, y);
        g.fillPath (arrow);
    }

    drawSerialPlate (g, getLocalBounds(), "RVE-HM01 / V" + juce::String (JucePlugin_VersionString));
}

void HammerAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    // En-tête : barre de presets
    auto header = area.removeFromTop (40);
    auto bar = header.removeFromRight (500).reduced (0, 5);
    saveButton.setBounds (bar.removeFromRight (90).reduced (3, 0));
    nextButton.setBounds (bar.removeFromRight (36).reduced (3, 0));
    prevButton.setBounds (bar.removeFromLeft (36).reduced (3, 0));
    presetBox.setBounds (bar.reduced (3, 0));
    area.removeFromTop (16);

    // Écran + pad
    displayPanel = area.removeFromTop (214);
    {
        auto r = displayPanel.reduced (22, 10).withTrimmedTop (14);
        hitPad.setBounds (r.removeFromRight (r.getHeight()).reduced (0, 4));
        r.removeFromRight (14);
        display.setBounds (r);
    }
    area.removeFromTop (10);

    auto layoutKnobs = [] (juce::Rectangle<int> r, auto& knobs)
    {
        for (auto& k : knobs)
        {
            auto cell = r.removeFromLeft (knobW);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (3, 0));
        }
    };
    auto inner = [] (juce::Rectangle<int> panel) { return panel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6); };

    // Rangée 2 : PITCH | BODY/TAIL | CLICK
    auto row = area.removeFromTop (146);
    pitchPanel = row.removeFromLeft (44 + 5 * knobW + 96);
    {
        auto r = inner (pitchPanel);
        layoutKnobs (r.removeFromLeft (5 * knobW), pitchKnobs);
        r.removeFromLeft (10);
        keyTrackButton.setBounds (r.removeFromTop (44).withTrimmedTop (16).withHeight (28));
    }
    row.removeFromLeft (10);
    clickPanel = row.removeFromRight (44 + 2 * knobW);
    layoutKnobs (inner (clickPanel), clickKnobs);
    row.removeFromRight (10);
    ampPanel = row;
    layoutKnobs (inner (ampPanel).withSizeKeepingCentre (5 * knobW, inner (ampPanel).getHeight()), ampKnobs);
    area.removeFromTop (10);

    // Rangée 3 : DISTORTION CHAIN | OUTPUT STAGE
    row = area.removeFromTop (146);
    distPanel = row.removeFromLeft (44 + 8 * knobW + 124);
    {
        auto r = inner (distPanel);
        auto place = [&] (size_t i)
        {
            auto cell = r.removeFromLeft (knobW);
            distKnobs[i].label.setBounds (cell.removeFromTop (16));
            distKnobs[i].slider.setBounds (cell.reduced (3, 0));
        };
        for (size_t i = 0; i < 4; ++i) // DRIVE FOCUS BITE FREQ
            place (i);

        auto typeCol = r.removeFromLeft (124).reduced (6, 0);
        typeLabel.setBounds (typeCol.removeFromTop (16));
        typeSelector.setBounds (typeCol.removeFromTop (64));

        for (size_t i = 4; i < 8; ++i) // AMOUNT SMASH TONE CRUSH
            place (i);
    }
    row.removeFromLeft (10);

    outPanel = row;
    {
        auto r = inner (outPanel);
        layoutKnobs (r.removeFromLeft (3 * knobW), outKnobs);
        r.removeFromLeft (8);
        clipButton.setBounds (r.removeFromTop (44).withTrimmedTop (16).withHeight (28));
    }
    area.removeFromTop (10);

    // Rangée 4 : LAYER | RUMBLE | DICE | EXPORT
    row = area.removeFromTop (146);
    layerPanel = row.removeFromLeft (44 + 150 + 2 * knobW);
    {
        auto r = inner (layerPanel);
        auto col = r.removeFromLeft (150).withTrimmedTop (14).reduced (0, 4);
        layerLoadButton.setBounds (col.removeFromTop (30));
        col.removeFromTop (6);
        layerNameLabel.setBounds (col.removeFromTop (20));
        col.removeFromTop (6);
        layerClearButton.setBounds (col.removeFromTop (26).reduced (30, 0));
        layoutKnobs (r, layerKnobs);
    }
    row.removeFromLeft (10);
    rumblePanel = row.removeFromLeft (44 + 4 * knobW);
    layoutKnobs (inner (rumblePanel), rumbleKnobs);
    row.removeFromLeft (10);
    dicePanel = row.removeFromLeft (44 + 170);
    {
        auto col = inner (dicePanel).withTrimmedTop (14).reduced (0, 4);
        styleBox.setBounds (col.removeFromTop (30));
        col.removeFromTop (10);
        diceButton.setBounds (col.removeFromTop (44));
    }
    row.removeFromLeft (10);
    exportPanel = row;
    dragTile.setBounds (inner (exportPanel).withTrimmedTop (10).reduced (0, 4));
    area.removeFromTop (10);

    // Rangée 4 : basse
    bassPanel = area.removeFromTop (146);
    {
        auto r = inner (bassPanel);
        auto col = r.removeFromLeft (150).reduced (0, 4);
        bassLabel.setBounds (col.removeFromTop (16));
        bassBox.setBounds (col.removeFromTop (30));
        r.removeFromLeft (12);
        layoutKnobs (r.removeFromLeft (5 * knobW), bassKnobs);
        r.removeFromLeft (16);
        linkButton.setBounds (r.removeFromLeft (130).withSizeKeepingCentre (130, 28));
    }
}

//==============================================================================
void KickDragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (isMouseOverOrDragging() ? ravie::ui::colours::accent : ravie::ui::colours::accentDim);
    g.fillRect (r);
    g.setColour (ravie::ui::colours::accentBright);
    g.drawRect (r, 1.0f);
    g.setColour (ravie::ui::colours::highlight);
    g.setFont (ravie::ui::monoFont (14.0f, true));
    g.drawText ("DRAG WAV", r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centredBottom);
    g.setFont (ravie::ui::monoFont (9.0f, true));
    g.drawText (lastFile.isEmpty() ? "VERS ABLETON" : lastFile, r.withTrimmedTop (r.getHeight() * 0.58f).reduced (8, 0),
                juce::Justification::centredTop, true);
}

void KickDragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;
    dragging = true;
    const auto file = processor.renderKickToFile();
    if (! file.existsAsFile())
    {
        dragging = false;
        return;
    }
    lastFile = file.getFileNameWithoutExtension().toUpperCase();
    repaint();
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                               [safe = juce::Component::SafePointer<KickDragTile> (this)]
                                                               { if (safe != nullptr) safe->dragging = false; });
}

void KickDragTile::mouseUp (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() >= 6)
    {
        dragging = false;
        return;
    }
    const auto file = processor.renderKickToFile();
    if (file.existsAsFile())
    {
        lastFile = file.getFileNameWithoutExtension().toUpperCase();
        repaint();
        file.revealToUser();
    }
}
