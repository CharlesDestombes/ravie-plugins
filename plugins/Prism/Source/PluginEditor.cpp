#include "PluginEditor.h"

using namespace ravie::ui;

namespace
{
constexpr int kw = 70;
const char* sceneNames[] = { "TUNNEL", "PARTICLES", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH", "IMAGE", "RETRO", "TEXT" };
} // namespace

const char* prismShortcutHelp = "1-0 SCENES  A AUTO  P PALETTE  <- -> SPEED  HAUT/BAS INTENSITY  MAJ+HAUT/BAS TRAILS  "
                                "MAJ+<- -> SENS  T TEXTE  O CALQUE  F PLEIN ECRAN";

bool handlePrismShortcut (PrismAudioProcessor& p, const juce::KeyPress& key, juce::String& feedback)
{
    auto& s = p.apvts;
    auto describe = [&] (juce::RangedAudioParameter* prm)
    { feedback = prm->getName (32).toUpperCase() + "  " + prm->getCurrentValueAsText().toUpperCase(); };
    auto setNorm = [&] (const char* id, float norm)
    {
        auto* prm = s.getParameter (id);
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, norm));
        prm->endChangeGesture();
        describe (prm);
        return true;
    };
    auto setIndex = [&] (const char* id, int index) { return setNorm (id, s.getParameter (id)->convertTo0to1 ((float) index)); };
    auto nudge = [&] (const char* id, float delta) { return setNorm (id, s.getParameter (id)->getValue() + delta); };
    auto toggle = [&] (const char* id) { return setNorm (id, s.getParameter (id)->getValue() > 0.5f ? 0.0f : 1.0f); };

    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isAltDown())
        return false; // on laisse Ableton gérer ses propres raccourcis
    const int code = key.getKeyCode();
    const auto ch = juce::CharacterFunctions::toUpperCase (key.getTextCharacter());

    // Scènes : rangée de chiffres (QWERTY, ou AZERTY sans Maj : & é " ' ( - è _ ç à) (le pavé numérique donne aussi des chiffres)
    static const juce::juce_wchar azerty[] = { '&', 0xe9, '"', '\'', '(', '-', 0xe8, '_', 0xe7, 0xe0 };
    int sceneKey = -1;
    if (ch >= '1' && ch <= '9')
        sceneKey = (int) (ch - '1');
    else if (ch == '0')
        sceneKey = 9;
    for (int i = 0; i < 10 && sceneKey < 0; ++i)
        if (key.getTextCharacter() == azerty[i])
            sceneKey = i;
    if (sceneKey >= 0)
    {
        p.midiScene.store (-1); // le clavier reprend la main sur les notes MIDI
        return setIndex ("scene", sceneKey);
    }

    const bool shift = mods.isShiftDown();
    if (code == juce::KeyPress::rightKey) return nudge (shift ? "sens" : "speed", 0.05f);
    if (code == juce::KeyPress::leftKey) return nudge (shift ? "sens" : "speed", -0.05f);
    if (code == juce::KeyPress::upKey) return nudge (shift ? "trails" : "intensity", 0.05f);
    if (code == juce::KeyPress::downKey) return nudge (shift ? "trails" : "intensity", -0.05f);
    switch (ch)
    {
        case 'A': p.midiScene.store (-1); return setIndex ("scene", PrismAudioProcessor::autoScene);
        case 'P':
        {
            const int current = juce::roundToInt (s.getRawParameterValue ("palette")->load());
            const int n = PrismAudioProcessor::numPalettes;
            return setIndex ("palette", (current + (shift ? n - 1 : 1)) % n);
        }
        case 'T': return toggle ("textover");
        case 'O': return toggle ("overlay");
        default: break;
    }
    return false;
}

//==============================================================================
void PrismLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                                         float maxSliderPos, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearBar)
    {
        RavieLookAndFeel::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }
    using namespace colours;
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (0.5f);
    g.setColour (panelLight);
    g.fillRect (r);
    const float to = juce::jlimit (r.getX(), r.getRight(), sliderPos);
    g.setColour (slider.isEnabled() ? accentDim.brighter (0.25f) : outline);
    g.fillRect (juce::Rectangle<float> (r.getX(), r.getY() + 1.0f, to - r.getX(), r.getHeight() - 2.0f));
    g.setColour (slider.isEnabled() ? accent : outlineStrong);
    g.fillRect (juce::Rectangle<float> (to - 1.0f, r.getY() + 1.0f, 2.0f, r.getHeight() - 2.0f));
    g.setColour (slider.isMouseOverOrDragging() ? accent : outlineStrong);
    g.drawRect (r, 1.0f);
}

juce::Label* PrismLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = RavieLookAndFeel::createSliderTextBox (s);
    if (s.getSliderStyle() == juce::Slider::LinearBar)
    {
        l->setFont (monoFont (11.0f, true));
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, colours::text);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    }
    return l;
}

//==============================================================================
void ImageStrip::timerCallback()
{
    const int v = processor.imageVersion.load();
    const int shown = shownIndex();
    if (v != seenVersion || shown != lastShown)
    {
        seenVersion = v;
        lastShown = shown;
        images = processor.getImages();
        repaint();
    }
    else if (processor.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading)
        repaint();
}

juce::Rectangle<float> ImageStrip::cellBounds (int index) const
{
    const float h = (float) getHeight(), w = h * 1.5f;
    return { (float) index * (w + 6.0f), 0.0f, w, h };
}

void ImageStrip::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto status = processor.folderStatus.load();
    if (images.empty())
    {
        g.setColour (outline);
        const float dash[] = { 4.0f, 4.0f };
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.drawDashedLine ({ r.getX(), r.getY(), r.getRight(), r.getY() }, dash, 2);
        g.drawDashedLine ({ r.getX(), r.getBottom(), r.getRight(), r.getBottom() }, dash, 2);
        g.setColour (textDim);
        g.setFont (monoFont (11.0f, true));
        juce::String text = "GLISSE UN DOSSIER D'IMAGES ICI (OU DOSSIER...)  //  PNG, JPG";
        if (status == PrismAudioProcessor::FolderStatus::loading)
            text = "CHARGEMENT DES IMAGES...";
        else if (status == PrismAudioProcessor::FolderStatus::missing)
            text = "DOSSIER INTROUVABLE SUR CET ORDI : PRISM AFFICHE LE LOGO";
        else if (status == PrismAudioProcessor::FolderStatus::empty)
            text = "AUCUNE IMAGE PNG / JPG DANS CE DOSSIER";
        g.drawText (text, getLocalBounds(), juce::Justification::centred);
        return;
    }
    const int shown = shownIndex();
    int drawn = 0;
    for (int i = 0; i < (int) images.size(); ++i)
    {
        auto cell = cellBounds (i);
        if (cell.getRight() > (float) getWidth() - 50.0f && i < (int) images.size() - 1)
            break;
        g.setColour (background);
        g.fillRect (cell);
        const auto& th = images[(size_t) i]->thumbnail;
        g.drawImage (th, cell.reduced (2.0f), juce::RectanglePlacement::centred);
        g.setColour (i == shown ? accentBright : outlineStrong);
        g.drawRect (cell, i == shown ? 2.0f : 1.0f);
        g.setColour (highlight.withAlpha (0.8f));
        g.setFont (monoFont (9.0f, true));
        g.drawText (juce::String (i + 1), cell.reduced (4.0f, 2.0f), juce::Justification::bottomLeft);
        ++drawn;
    }
    if (drawn < (int) images.size())
    {
        g.setColour (textDim);
        g.setFont (monoFont (12.0f, true));
        g.drawText ("+" + juce::String ((int) images.size() - drawn), getLocalBounds().removeFromRight (46), juce::Justification::centred);
    }
}

void ImageStrip::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) images.size(); ++i)
        if (cellBounds (i).contains (e.position))
        {
            processor.jumpToImage.store (i);
            return;
        }
}

//==============================================================================
void MeterView::timerCallback()
{
    const auto k = processor.features.kickCount.load(), h = processor.features.hatCount.load();
    if (k != seenKicks)
    {
        seenKicks = k;
        kickLed = 1.0f;
    }
    if (h != seenHats)
    {
        seenHats = h;
        hatLed = 1.0f;
    }
    kickLed *= 0.75f;
    hatLed *= 0.7f;
    repaint();
}

void MeterView::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    auto leds = r.removeFromLeft (52.0f);
    auto drawLed = [&] (juce::Rectangle<float> area, const juce::String& name, float v)
    {
        auto led = area.removeFromTop (area.getHeight() * 0.6f).withSizeKeepingCentre (26.0f, 26.0f);
        if (v > 0.05f)
        {
            g.setColour (accent.withAlpha (0.3f * v));
            g.fillRect (led.expanded (5.0f));
        }
        g.setColour (v > 0.05f ? accentBright.interpolatedWith (highlight, v * 0.5f) : outline);
        g.fillRect (led);
        g.setColour (background);
        g.drawRect (led, 1.0f);
        g.setColour (textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText (name, area, juce::Justification::centredTop);
    };
    drawLed (leds.removeFromTop (leds.getHeight() * 0.5f), "KICK", kickLed);
    drawLed (leds, "HATS", hatLed);

    r.removeFromLeft (10.0f);
    static const char* names[] = { "SUB", "LOW", "MID", "HI", "AIR" };
    const float bw = r.getWidth() / (float) prism::numBands;
    for (int b = 0; b < prism::numBands; ++b)
    {
        auto col = juce::Rectangle<float> (r.getX() + (float) b * bw, r.getY(), bw, r.getHeight()).reduced (5.0f, 0.0f);
        auto label = col.removeFromBottom (16.0f);
        g.setColour (panelLight);
        g.fillRect (col);
        const float v = juce::jlimit (0.0f, 1.0f, processor.features.bands[b].load());
        g.setColour (accent);
        g.fillRect (col.withTop (col.getBottom() - col.getHeight() * v));
        g.setColour (outlineStrong);
        g.drawRect (col, 1.0f);
        g.setColour (textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText (names[b], label, juce::Justification::centred);
    }
}

//==============================================================================
StageWindow::StageWindow (PrismAudioProcessor& p, juce::Rectangle<int> screenArea, std::function<void()> onClose)
    : view (p), processor (p), closeCallback (std::move (onClose))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    addAndMakeVisible (view);
    view.onDoubleClick = [this] { if (closeCallback) closeCallback(); };
    setBounds (screenArea);
    addToDesktop (0);
    setAlwaysOnTop (true);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

StageWindow::~StageWindow() { removeFromDesktop(); }

bool StageWindow::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && closeCallback)
    {
        closeCallback();
        return true;
    }
    if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'F' && closeCallback)
    {
        closeCallback();
        return true;
    }
    juce::String feedback;
    return handlePrismShortcut (processor, key, feedback);
}

//==============================================================================
PrismAudioProcessorEditor::PrismAudioProcessorEditor (PrismAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), view (p), meters (p),
      sceneSelector (*p.apvts.getParameter ("scene"), 4),
      strip (p, [this] { return (stage != nullptr ? stage->view : view).shownImage.load(); })
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    addAndMakeVisible (view);
    addAndMakeVisible (meters);
    addAndMakeVisible (sceneSelector);
    view.onDoubleClick = [this] { openStage(); };
    view.onClick = [this] { grabKeyboardFocus(); }; // clic sur la vue : les raccourcis clavier marchent
    setWantsKeyboardFocus (true);

    autoChoice.attach (*this, s, "autobars", "AUTO EVERY");
    autoChoice.box.setTooltip ("En AUTO : changer de scene toutes les 4 a 32 mesures, ou a chaque drop (le kick revient apres un break). "
                               "Notes MIDI : C a G = une scene, G# = retour au reglage.");
    paletteChoice.attach (*this, s, "palette", "PALETTE");
    sensKnob.attach (*this, s, "sens", "SENS");
    speedKnob.attach (*this, s, "speed", "SPEED");
    trailsKnob.attach (*this, s, "trails", "TRAILS");
    intensityKnob.attach (*this, s, "intensity", "INTENSITY");
    safeToggle.attach (*this, s, "safe", "FLASH SAFE");
    sensKnob.slider.setTooltip ("Sensibilite de la detection : plus haut = des coups plus faibles font reagir les visuels");
    speedKnob.slider.setTooltip ("Vitesse generale des animations");
    trailsKnob.slider.setTooltip ("Remanence : les images precedentes laissent une trainee");
    intensityKnob.slider.setTooltip ("Luminosite generale");
    safeToggle.button.setTooltip ("Allume (conseille) : au plus 3 flashs de lumiere par seconde. Des flashs plus rapides "
                                  "peuvent declencher des crises chez les personnes epileptiques photosensibles.");

    styleLabel (screenLabel, "SCREEN", juce::Justification::centredLeft);
    addAndMakeVisible (screenLabel);
    addAndMakeVisible (screenBox);
    screenBox.setTooltip ("Ecran ou s'affiche le plein ecran (un videoprojecteur branche apparait ici)");
    stageButton.setTooltip ("Affiche les visuels en plein ecran sur l'ecran choisi. Echap ou double-clic pour revenir. "
                            "Double-clic sur la vue = raccourci.");
    stageButton.onClick = [this] { stage != nullptr ? closeStage() : openStage(); };
    addAndMakeVisible (stageButton);
    nowLabel.setFont (monoFont (11.0f, true));
    nowLabel.setColour (juce::Label::textColourId, colours::accentBright);
    nowLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (nowLabel);
    refreshScreens();

    // Images
    addAndMakeVisible (strip);
    for (auto* b : { &folderButton, &reloadButton, &clearButton })
        addAndMakeVisible (b);
    folderButton.setTooltip ("Choisir le dossier d'images. Le projet garde seulement son chemin : les images restent dans ton dossier.");
    reloadButton.setTooltip ("Relire le dossier (apres y avoir ajoute ou retire des images)");
    clearButton.setTooltip ("Ne plus utiliser de dossier d'images");
    folderButton.onClick = [this] { chooseFolder(); };
    reloadButton.onClick = [this] { processor.reloadImages(); };
    clearButton.onClick = [this] { processor.setImageFolder ({}); };
    folderLabel.setFont (monoFont (10.0f, true));
    folderLabel.setColour (juce::Label::textColourId, colours::textDim);
    folderLabel.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (folderLabel);
    strip.setTooltip ("Clic sur une image = l'afficher tout de suite. L'ordre suit le nom des fichiers (01-..., 02-...).");

    fxChoice.attach (*this, s, "imgfx", "IMAGE FX");
    changeChoice.attach (*this, s, "imgchange", "CHANGE");
    fitChoice.attach (*this, s, "imgfit", "FIT");
    fxChoice.box.setTooltip ("Effet sur l'image. MIX : un effet different a chaque changement d'image");
    changeChoice.box.setTooltip ("Quand passer a l'image suivante : toutes les 4, 8 ou 16 mesures, ou quand le kick revient apres un break (ON DROP)");
    fitChoice.box.setTooltip ("COVER : l'image remplit tout l'ecran (bords coupes). FIT : l'image entiere, avec des bandes noires");
    overlayToggle.attach (*this, s, "overlay", "OVERLAY");
    overlayToggle.button.setTooltip ("Calque : l'image en cours (ou le logo RAVIE s'il n'y a pas d'images) par-dessus les autres scenes");
    for (auto* sl : { &overlaySize, &overlayOpacity })
    {
        sl->setSliderSnapsToMousePosition (false);
        sl->setMouseDragSensitivity (180);
        sl->setTextBoxIsEditable (false);
        sl->setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        addAndMakeVisible (sl);
    }
    sizeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "ovsize", overlaySize);
    opacityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "ovopacity", overlayOpacity);
    overlaySize.textFromValueFunction = [] (double v) { return "SIZE " + juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    overlayOpacity.textFromValueFunction = [] (double v) { return "OPACITY " + juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    overlaySize.updateText();
    overlayOpacity.updateText();
    overlaySize.setTooltip ("Taille du calque");
    overlayOpacity.setTooltip ("Opacite du calque");

    // Texte libre
    textBox.setMultiLine (false);
    textBox.setReturnKeyStartsNewLine (false);
    textBox.setInputRestrictions (PrismAudioProcessor::maxTextLength);
    textBox.setFont (monoFont (15.0f, true));
    textBox.setJustification (juce::Justification::centredLeft);
    textBox.setTextToShowWhenEmpty ("TON TEXTE (NOM DU DJ, DE LA SOIREE...)", colours::textDim);
    textBox.setColour (juce::TextEditor::backgroundColourId, colours::panelLight);
    textBox.setColour (juce::TextEditor::textColourId, colours::highlight);
    textBox.setColour (juce::TextEditor::outlineColourId, colours::outlineStrong);
    textBox.setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
    textBox.setText (processor.getText(), juce::dontSendNotification);
    textBox.onTextChange = [this] { processor.setText (textBox.getText()); };
    textBox.onReturnKey = [this] { grabKeyboardFocus(); };
    textBox.onEscapeKey = [this] { grabKeyboardFocus(); };
    textBox.setTooltip ("Texte affiche avec les effets du logo RAVIE : scene TEXT (seul) ou TEXT OVER (par-dessus les autres scenes). "
                        "Entree pour valider et revenir aux raccourcis clavier.");
    addAndMakeVisible (textBox);
    textOverToggle.attach (*this, s, "textover", "TEXT OVER");
    textOverToggle.button.setTooltip ("Affiche le texte par-dessus toutes les scenes (raccourci : T)");
    keysLabel.setText (prismShortcutHelp, juce::dontSendNotification);
    keysLabel.setFont (monoFont (10.5f, true));
    keysLabel.setColour (juce::Label::textColourId, colours::textDim);
    keysLabel.setJustificationType (juce::Justification::centredLeft);
    keysLabel.setMinimumHorizontalScale (1.0f);
    keysLabel.setTooltip ("Clique sur la vue pour activer le clavier. En plein ecran, les memes touches marchent ; Echap ou F pour sortir. "
                          "Clavier AZERTY : les chiffres marchent avec ou sans Maj.");
    addAndMakeVisible (keysLabel);

    startTimerHz (8);
    setSize (1280, 922);
}

PrismAudioProcessorEditor::~PrismAudioProcessorEditor()
{
    stopTimer();
    stage.reset();
    setLookAndFeel (nullptr);
}

void PrismAudioProcessorEditor::refreshScreens()
{
    const auto& displays = juce::Desktop::getInstance().getDisplays().displays;
    const int previous = screenBox.getSelectedId();
    screenBox.clear (juce::dontSendNotification);
    for (int i = 0; i < displays.size(); ++i)
    {
        const auto area = displays.getReference (i).logicalBounds.toNearestInt();
        screenBox.addItem (juce::String (i + 1) + " : " + juce::String (area.getWidth()) + "x" + juce::String (area.getHeight())
                               + (displays.getReference (i).isMain ? " PRINC." : ""),
                           i + 1);
    }
    // Par défaut : le dernier écran (souvent le vidéoprojecteur / l'écran externe)
    screenBox.setSelectedId (previous > 0 && previous <= displays.size() ? previous : juce::jmax (1, displays.size()),
                             juce::dontSendNotification);
}

void PrismAudioProcessorEditor::chooseFolder()
{
    const auto current = processor.getImageFolder();
    const auto start = current.isNotEmpty() && juce::File (current).isDirectory() ? juce::File (current)
                                                                                     : juce::File::getSpecialLocation (juce::File::userPicturesDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Dossier d'images pour PRISM", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<PrismAudioProcessorEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;
                              const auto f = fc.getResult();
                              if (f.isDirectory())
                                  safe->processor.setImageFolder (f.getFullPathName());
                          });
}

bool PrismAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        const juce::File f (path);
        if (f.isDirectory() || PrismAudioProcessor::isImageFile (f))
            return true;
    }
    return false;
}

void PrismAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    repaint();
    // Un dossier -> ce dossier ; des images -> le dossier qui les contient
    for (const auto& path : files)
    {
        const juce::File f (path);
        if (f.isDirectory())
        {
            processor.setImageFolder (f.getFullPathName());
            return;
        }
    }
    for (const auto& path : files)
        if (PrismAudioProcessor::isImageFile (juce::File (path)))
        {
            processor.setImageFolder (juce::File (path).getParentDirectory().getFullPathName());
            return;
        }
}

void PrismAudioProcessorEditor::openStage()
{
    if (stage != nullptr)
        return;
    const auto& displays = juce::Desktop::getInstance().getDisplays().displays;
    if (displays.isEmpty())
        return;
    const int index = juce::jlimit (0, displays.size() - 1, screenBox.getSelectedId() - 1);
    view.setPaused (true);
    stage = std::make_unique<StageWindow> (processor, displays.getReference (index).logicalBounds.toNearestInt(),
                                           [safe = juce::Component::SafePointer<PrismAudioProcessorEditor> (this)]
                                           {
                                               // fermeture différée : on ne détruit pas la fenêtre pendant son propre événement
                                               juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeStage(); });
                                           });
    stageButton.setButtonText ("FERMER");
}

void PrismAudioProcessorEditor::closeStage()
{
    stage.reset();
    view.setPaused (false);
    stageButton.setButtonText ("PLEIN ECRAN");
}

bool PrismAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'F' && ! key.getModifiers().isCommandDown())
    {
        stage != nullptr ? closeStage() : openStage();
        return true;
    }
    juce::String feedback;
    if (! handlePrismShortcut (processor, key, feedback))
        return false;
    showFeedback (feedback);
    return true;
}

void PrismAudioProcessorEditor::showFeedback (const juce::String& text)
{
    feedbackText = text;
    feedbackUntil = juce::Time::getMillisecondCounterHiRes() + 1500.0;
    nowLabel.setText (text, juce::dontSendNotification);
}

void PrismAudioProcessorEditor::timerCallback()
{
    // Première ouverture : le clavier va au plugin (si rien d'autre ne l'a pris)
    if (! focusTaken && isShowing())
    {
        focusTaken = true;
        if (juce::Component::getCurrentlyFocusedComponent() == nullptr)
            grabKeyboardFocus();
    }

    const bool autoMode = (int) processor.apvts.getRawParameterValue ("scene")->load() == PrismAudioProcessor::autoScene;
    autoChoice.box.setEnabled (autoMode);
    autoChoice.box.setAlpha (autoMode ? 1.0f : 0.4f);
    const int shown = juce::jlimit (0, prism::numScenes - 1, (stage != nullptr ? stage->view : view).shownScene.load());
    const bool midiMode = processor.midiScene.load() >= 0;
    if (juce::Time::getMillisecondCounterHiRes() > feedbackUntil)
        nowLabel.setText ((midiMode ? "MIDI > " : (autoMode ? "AUTO > " : "")) + juce::String (sceneNames[shown]), juce::dontSendNotification);
    if (! textBox.hasKeyboardFocus (false) && textBox.getText() != processor.getText())
        textBox.setText (processor.getText(), juce::dontSendNotification); // session rechargée
    if (screenBox.getNumItems() != juce::Desktop::getInstance().getDisplays().displays.size())
        refreshScreens();

    const auto folder = processor.getImageFolder();
    const int count = (int) processor.getImages().size();
    const auto text = folder.isEmpty() ? juce::String ("AUCUN DOSSIER")
                                       : juce::File (folder).getFileName().toUpperCase() + "  (" + juce::String (count) + " IMAGE" + (count > 1 ? "S" : "") + ")";
    if (folderLabel.getText() != text)
    {
        folderLabel.setText (text, juce::dontSendNotification);
        folderLabel.setTooltip (folder);
    }
    reloadButton.setEnabled (folder.isNotEmpty());
    clearButton.setEnabled (folder.isNotEmpty());
    const bool overlayOn = processor.apvts.getRawParameterValue ("overlay")->load() > 0.5f;
    overlaySize.setEnabled (overlayOn);
    overlayOpacity.setEnabled (overlayOn);
}

void PrismAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "PRISM", "AUDIO-REACTIVE VISUALS // 10 SCENES + IMAGES + TEXT");
    drawPanel (g, viewPanel.toFloat(), "VISUAL");
    drawPanel (g, scenePanel.toFloat(), "SCENE");
    drawPanel (g, reactPanel.toFloat(), "REACT");
    drawPanel (g, stagePanel.toFloat(), "STAGE");
    drawPanel (g, meterPanel.toFloat(), "LISTEN");
    drawPanel (g, imagesPanel.toFloat(), "IMAGES");
    drawPanel (g, imageFxPanel.toFloat(), "IMAGE FX / OVERLAY");
    drawPanel (g, textPanel.toFloat(), "TEXT");
    drawPanel (g, keysPanel.toFloat(), "KEYS");
    drawSerialPlate (g, getLocalBounds(), "RVE-PR01 / V" + juce::String (JucePlugin_VersionString));
}

void PrismAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover)
        return;
    g.setColour (colours::accent.withAlpha (0.25f));
    g.fillRect (getLocalBounds());
    g.setColour (colours::accentBright);
    g.drawRect (getLocalBounds().reduced (6), 3);
    g.setColour (colours::highlight);
    g.setFont (monoFont (22.0f, true));
    g.drawText ("LACHE ICI : CE DOSSIER DEVIENT LA SOURCE D'IMAGES", getLocalBounds(), juce::Justification::centred);
}

void PrismAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (56);
    viewPanel = area.removeFromTop (450);
    {
        auto r = viewPanel.reduced (12, 8).withTrimmedTop (18);
        nowLabel.setBounds (viewPanel.getRight() - 230, viewPanel.getY() + 4, 210, 18);
        view.setBounds (r);
    }
    area.removeFromTop (10);

    auto imagesRow = area.removeFromTop (120);
    imagesPanel = imagesRow.removeFromLeft (700);
    {
        auto r = imagesPanel.reduced (22, 8).withTrimmedTop (18);
        auto line = r.removeFromTop (26);
        folderButton.setBounds (line.removeFromLeft (110));
        line.removeFromLeft (6);
        reloadButton.setBounds (line.removeFromLeft (100));
        line.removeFromLeft (6);
        clearButton.setBounds (line.removeFromLeft (90));
        line.removeFromLeft (12);
        folderLabel.setBounds (line);
        r.removeFromTop (6);
        strip.setBounds (r);
    }
    imagesRow.removeFromLeft (10);
    imageFxPanel = imagesRow;
    {
        auto r = imageFxPanel.reduced (22, 8).withTrimmedTop (16);
        auto top = r.removeFromTop (44);
        const int cw = (top.getWidth() - 24) / 3;
        fxChoice.setBounds (top.removeFromLeft (cw));
        top.removeFromLeft (12);
        changeChoice.setBounds (top.removeFromLeft (cw));
        top.removeFromLeft (12);
        fitChoice.setBounds (top.removeFromLeft (cw));
        r.removeFromTop (6);
        auto line = r.removeFromTop (26);
        overlayToggle.button.setBounds (line.removeFromLeft (130));
        line.removeFromLeft (10);
        const int bw = (line.getWidth() - 10) / 2;
        overlaySize.setBounds (line.removeFromLeft (bw));
        line.removeFromLeft (10);
        overlayOpacity.setBounds (line);
    }
    area.removeFromTop (10);

    auto textRow = area.removeFromTop (64);
    textPanel = textRow.removeFromLeft (700);
    {
        auto r = textPanel.reduced (22, 8).withTrimmedTop (18);
        textOverToggle.button.setBounds (r.removeFromRight (130));
        r.removeFromRight (12);
        textBox.setBounds (r);
    }
    textRow.removeFromLeft (10);
    keysPanel = textRow;
    keysLabel.setBounds (keysPanel.reduced (18, 6).withTrimmedTop (16));
    keysLabel.setJustificationType (juce::Justification::centredLeft);
    area.removeFromTop (10);

    scenePanel = area.removeFromLeft (410);
    {
        auto r = scenePanel.reduced (22, 8).withTrimmedTop (18);
        sceneSelector.setBounds (r.removeFromTop (72));
        r.removeFromTop (6);
        autoChoice.setBounds (r.removeFromLeft (170));
        r.removeFromLeft (16);
        paletteChoice.setBounds (r.removeFromLeft (170));
    }
    area.removeFromLeft (10);
    reactPanel = area.removeFromLeft (44 + 4 * kw);
    {
        auto r = panelInner (reactPanel);
        for (auto* k : { &sensKnob, &speedKnob, &trailsKnob, &intensityKnob })
            k->setBounds (r.removeFromLeft (kw));
    }
    area.removeFromLeft (10);
    stagePanel = area.removeFromLeft (230);
    {
        auto r = stagePanel.reduced (22, 8).withTrimmedTop (18);
        safeToggle.button.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        screenLabel.setBounds (r.removeFromTop (16));
        screenBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        stageButton.setBounds (r.removeFromTop (28));
    }
    area.removeFromLeft (10);
    meterPanel = area;
    meters.setBounds (meterPanel.reduced (18, 8).withTrimmedTop (20));
}
