#include "PluginEditor.h"
#include "MacWindow.h"
#include "VideoExport.h"

using namespace ravie::ui;

namespace
{
constexpr int kw = 70;
const char* sceneNames[] = { "TUNNEL", "PARTICLES", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH", "IMAGE", "RETRO", "TEXT", "FRACTAL", "BOUNCE",
                             "RUBANS", "FAISCEAUX", "AUTO" };

juce::String formatTime (double seconds)
{
    const int s = juce::jmax (0, (int) seconds);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}
} // namespace

const char* prismShortcutHelp = "1-0 SCENES  Z FRACTAL  X BOUNCE  R RUBANS  V FAISCEAUX  A AUTO  P PALETTE  <-> SPEED (MAJ SENS)  HAUT/BAS INTENS. (MAJ TRAILS)  "
                                "T TEXTE  O CALQUE  F ECRAN  M MAP";

bool prismKeyLocked (const PrismAudioProcessor& p, const juce::KeyPress& key)
{
    if (! p.isLive() || ! p.keysLocked.load())
        return false;
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false; // Ctrl+L (déverrouiller), raccourcis du système
    const int code = key.getKeyCode();
    if (code == juce::KeyPress::spaceKey || code == juce::KeyPress::returnKey
        || (code >= juce::KeyPress::F1Key && code <= juce::KeyPress::F12Key))
        return false;
    return juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) != 'B';
}

juce::String prismKeyLockedMessage()
{
   #if JUCE_MAC
    return "CLAVIER VERROUILLE (CMD+L POUR LIBERER)";
   #else
    return "CLAVIER VERROUILLE (CTRL+L POUR LIBERER)";
   #endif
}

bool handlePrismShortcut (PrismAudioProcessor& p, const juce::KeyPress& key, juce::String& feedback)
{
    if (prismKeyLocked (p, key))
    {
        feedback = prismKeyLockedMessage();
        return true;
    }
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
    // Un look est actif et la touche change un réglage du look : on reprend la main à partir du look
    auto takeControl = [&] (const char* id)
    {
        if (PrismAudioProcessor::lookIndex (id) >= 0 && p.activeLook() > 0)
            p.leaveLook();
    };
    auto setIndex = [&] (const char* id, int index) { takeControl (id); return setNorm (id, s.getParameter (id)->convertTo0to1 ((float) index)); };
    auto nudge = [&] (const char* id, float delta) { takeControl (id); return setNorm (id, s.getParameter (id)->getValue() + delta); };
    auto toggle = [&] (const char* id) { takeControl (id); return setNorm (id, s.getParameter (id)->getValue() > 0.5f ? 0.0f : 1.0f); };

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

    // Appli autonome : barre d'espace = TAP (tempo), Entrée = TEMPS 1 (recaler la mesure)
    if (p.isLive() && code == juce::KeyPress::spaceKey)
    {
        p.tap();
        feedback = "TAP";
        return true;
    }
    // Appli : H = une bouffée de FUMEE (5 s)
    if (p.isLive() && juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'H')
    {
        p.fogPuff (5.0);
        feedback = "FUMEE : 5 S";
        return true;
    }
    if (p.isLive() && juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'B')
    {
        const bool on = ! p.lightsBlackout.load();
        p.lightsBlackout.store (on);
        feedback = on ? "LUMIERES : BLACKOUT" : "LUMIERES : ON";
        return true;
    }
    // Setlist : N = étape suivante, MAJ+N = précédente
    if (p.isLive() && juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'N' && p.setlistLength.load() > 0)
    {
        p.setlistStep (mods.isShiftDown() ? -1 : 1);
        const int pos = p.setlistPos.load();
        feedback = "SETLIST " + juce::String (pos + 1) + "/" + juce::String (p.setlistLength.load()) + "  LOOK "
                   + juce::String (p.setlist[(size_t) juce::jmax (0, pos)].load());
        return true;
    }
    if (p.isLive() && code == juce::KeyPress::returnKey)
    {
        p.liveDownbeat.store (true);
        feedback = "TEMPS 1";
        return true;
    }

    const bool shift = mods.isShiftDown();
    if (code == juce::KeyPress::rightKey) return nudge (shift ? "sens" : "speed", 0.05f);
    if (code == juce::KeyPress::leftKey) return nudge (shift ? "sens" : "speed", -0.05f);
    if (code == juce::KeyPress::upKey) return nudge (shift ? "trails" : "intensity", 0.05f);
    if (code == juce::KeyPress::downKey) return nudge (shift ? "trails" : "intensity", -0.05f);
    switch (ch)
    {
        case 'A': p.midiScene.store (-1); return setIndex ("scene", PrismAudioProcessor::autoScene);
        case 'Z': p.midiScene.store (-1); return setIndex ("scene", PrismAudioProcessor::fractalScene);
        case 'X': p.midiScene.store (-1); return setIndex ("scene", PrismAudioProcessor::bounceScene);
        case 'R': p.midiScene.store (-1); return setIndex ("scene", PrismAudioProcessor::ribbonsScene);
        case 'V': p.midiScene.store (-1); return setIndex ("scene", PrismAudioProcessor::beamsScene);
        case 'P':
        {
            takeControl ("palette");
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
        juce::String text = "GLISSE UN DOSSIER D'IMAGES OU DE CLIPS ICI (OU DOSSIER...)  //  PNG, JPG, MP4, MOV";
        if (status == PrismAudioProcessor::FolderStatus::loading)
            text = "CHARGEMENT DES IMAGES ET CLIPS...";
        else if (status == PrismAudioProcessor::FolderStatus::missing)
            text = "DOSSIER INTROUVABLE SUR CET ORDI : PRISM AFFICHE LE LOGO";
        else if (status == PrismAudioProcessor::FolderStatus::empty)
            text = "AUCUNE IMAGE (PNG, JPG) NI CLIP (MP4, MOV) DANS CE DOSSIER";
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
        if (const auto& clip = images[(size_t) i]->clip)
        {
            // Clip : triangle de lecture et durée
            auto badge = cell.reduced (5.0f).removeFromTop (12.0f).removeFromLeft (11.0f);
            juce::Path play;
            play.addTriangle (badge.getX(), badge.getY(), badge.getX(), badge.getBottom(), badge.getRight(), badge.getCentreY());
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.strokePath (play, juce::PathStrokeType (2.0f));
            g.setColour (accentBright);
            g.fillPath (play);
            g.setColour (highlight.withAlpha (0.8f));
            g.drawText (juce::String (clip->duration(), 1) + " S", cell.reduced (4.0f, 2.0f), juce::Justification::bottomRight);
        }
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
            processor.showImageNow (i);
            return;
        }
}

//==============================================================================
juce::Rectangle<float> LookStrip::cellBounds (int cell) const
{
    constexpr int n = PrismAudioProcessor::looksPerBank;
    const float gap = 6.0f, w = ((float) getWidth() - gap * (n - 1)) / n;
    return { (float) (cell - 1) * (w + gap), 0.0f, w, (float) getHeight() };
}

int LookStrip::slotAt (juce::Point<float> p) const
{
    for (int c = 1; c <= PrismAudioProcessor::looksPerBank; ++c)
        if (cellBounds (c).contains (p))
            return shownBank * PrismAudioProcessor::looksPerBank + c;
    return 0;
}

void LookStrip::mouseMove (const juce::MouseEvent& e)
{
    const int slot = slotAt (e.position);
    processor.hoverLook.store (processor.hasLook (slot) ? slot : 0);
}

void LookStrip::mouseExit (const juce::MouseEvent&) { processor.hoverLook.store (0); }

void LookStrip::timerCallback()
{
    // La banque affichée suit le look actif quand il change (pad MIDI, setlist, drop...)
    if (const int active = processor.activeLook(); active != seenActive)
    {
        seenActive = active;
        if (active > 0)
            shownBank = (active - 1) / PrismAudioProcessor::looksPerBank;
    }
    // On ne redessine que si quelque chose a changé (look actif, emplacements remplis, leur contenu)
    juce::String sig (processor.activeLook());
    sig << "/" << shownBank << "/";
    for (int slot = 1; slot <= PrismAudioProcessor::numLooks; ++slot)
    {
        sig << (processor.hasLook (slot) ? "|" : "-");
        if (processor.hasLook (slot))
            for (int i = 0; i < PrismAudioProcessor::numLookParams; ++i)
                sig << juce::String (processor.lookValue (slot, i), 3) << ",";
    }
    if (sig != lastSignature)
    {
        lastSignature = sig;
        repaint();
    }
}

void LookStrip::paint (juce::Graphics& g)
{
    using namespace colours;
    const int active = processor.activeLook();
    const int sceneIdx = PrismAudioProcessor::lookIndex ("scene"), paletteIdx = PrismAudioProcessor::lookIndex ("palette"),
              hueIdx = PrismAudioProcessor::lookIndex ("hue");
    for (int c = 1; c <= PrismAudioProcessor::looksPerBank; ++c)
    {
        const int slot = shownBank * PrismAudioProcessor::looksPerBank + c;
        auto cell = cellBounds (c);
        const bool used = processor.hasLook (slot), on = slot == active;
        g.setColour (on ? accentDim : panelLight);
        g.fillRect (cell);
        if (used)
        {
            // Bandeau des couleurs du look (palette + teinte), nom de la scène
            const int pal = juce::roundToInt (processor.lookValue (slot, paletteIdx));
            const auto colours3 = prism::palette (pal, 0.0f);
            const float hueShift = processor.lookValue (slot, hueIdx);
            auto band = cell.reduced (4.0f).removeFromBottom (7.0f);
            const float bw = band.getWidth() / 3.0f;
            int k = 0;
            for (auto c : { colours3.c1, colours3.c2, colours3.c3 })
            {
                g.setColour (hueShift > 0.001f ? c.withRotatedHue (hueShift) : c);
                g.fillRect (band.withX (band.getX() + bw * (float) k++).withWidth (bw));
            }
            const int scene = juce::jlimit (0, PrismAudioProcessor::autoScene, juce::roundToInt (processor.lookValue (slot, sceneIdx)));
            g.setColour (on ? highlight : text);
            g.setFont (monoFont (10.0f, true));
            g.drawFittedText (sceneNames[scene], cell.reduced (4.0f, 0.0f).withTrimmedTop (20.0f).withTrimmedBottom (12.0f).toNearestInt(),
                              juce::Justification::centred, 1, 0.7f);
        }
        else
        {
            g.setColour (textDim);
            g.setFont (monoFont (10.0f, true));
            g.drawText ("VIDE", cell.withTrimmedTop (16.0f), juce::Justification::centred);
        }
        g.setColour (on ? accentBright : (used ? highlight : textDim));
        g.setFont (monoFont (13.0f, true));
        g.drawText (juce::String (slot), cell.reduced (6.0f, 3.0f), juce::Justification::topLeft);
        g.setColour (on ? accentBright : outlineStrong);
        g.drawRect (cell, on ? 2.0f : 1.0f);
    }
}

void LookStrip::mouseUp (const juce::MouseEvent& e)
{
    const int slot = slotAt (e.position);
    if (slot == 0)
        return;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("LOOK " + juce::String (slot));
        menu.addItem (1, processor.hasLook (slot) ? "Remplacer par ce qu'on voit maintenant" : "Memoriser ce qu'on voit maintenant");
        menu.addItem (2, "Reprendre la main (les reglages prennent les valeurs du look)", processor.activeLook() == slot);
        menu.addItem (3, "Effacer", processor.hasLook (slot));
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                            [safe = juce::Component::SafePointer<LookStrip> (this), slot] (int choice)
                            {
                                if (safe == nullptr)
                                    return;
                                auto& p = safe->processor;
                                if (choice == 1)
                                    p.storeLook (slot);
                                else if (choice == 2)
                                    p.leaveLook();
                                else if (choice == 3)
                                    p.clearLook (slot);
                                safe->timerCallback();
                            });
        return;
    }
    if (! processor.hasLook (slot))
        processor.storeLook (slot); // emplacement vide : on y range ce qu'on voit
    processor.selectLook (processor.activeLook() == slot ? 0 : slot);
    timerCallback();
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
void useSoftwareRenderer (juce::Component& window)
{
   #if JUCE_WINDOWS
    // JUCE 8 dessine les fenêtres avec Direct2D. Les vues OpenGL sont des fenêtres natives posées
    // par-dessus : avec Direct2D, l'interface clignote ou devient noire au survol, surtout quand le
    // plein écran tourne. Le rendu logiciel (GDI, celui de JUCE 7) n'a pas ce conflit.
    if (auto* peer = window.getPeer())
    {
        const int engine = peer->getAvailableRenderingEngines().indexOf ("Software Renderer");
        if (engine >= 0 && peer->getCurrentRenderingEngine() != engine)
            peer->setCurrentRenderingEngine (engine);
    }
   #else
    juce::ignoreUnused (window);
   #endif
}

StageWindow::StageWindow (PrismAudioProcessor& p, juce::Rectangle<int> screenArea, std::function<void()> onClose)
    : view (p), processor (p), closeCallback (std::move (onClose))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    addAndMakeVisible (view);
    view.onDoubleClick = [this] { if (closeCallback) closeCallback(); };
    view.mappingOutput = true;
    setBounds (screenArea);
    addToDesktop (0);
    if (processor.isLive())
        useSoftwareRenderer (*this); // Prism Live (Windows) : voir useSoftwareRenderer
    setAlwaysOnTop (true);
   #if JUCE_MAC
    if (auto* peer = getPeer())
        prism::raiseAboveMenuBar (peer->getNativeHandle());
    setBounds (screenArea); // macOS a pu la décaler sous la barre des menus
   #endif
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

void StageWindow::paint (juce::Graphics& g)
{
    // Sous la vue OpenGL : noir. Sinon, si la vue ne couvre pas l'écran au pixel près (mise à l'échelle
    // de Windows 125 %, 150 %...), le bord montrait une image jamais dessinée (bande de couleur).
    g.fillAll (juce::Colours::black);
}

StageWindow::~StageWindow()
{
    processor.mapEditing.store (false);
    removeFromDesktop();
}

bool StageWindow::keyPressed (const juce::KeyPress& key)
{
    // Verrou : Échap, F et M ne ferment ni ne dérèglent le plein écran par accident
    if (prismKeyLocked (processor, key))
        return true;
    // Mapping : M règle les coins (souris, flèches), Échap ou M termine le réglage
    if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'M' && ! key.getModifiers().isCommandDown())
    {
        processor.mapEditing.store (! processor.mapEditing.load());
        return true;
    }
    if (processor.mapEditing.load())
    {
        if (key == juce::KeyPress::escapeKey)
        {
            processor.mapEditing.store (false);
            return true;
        }
        if (view.mappingKey (key))
            return true;
    }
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
      strip (p, [this] { return (stage != nullptr ? stage->view : view).shownImage.load(); }),
      looks (p)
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
                               "Notes MIDI : C a G = une scene, G# = retour au reglage, A = RETRO, A# = TEXT, B = FRACTAL (BOUNCE : touche X ou un LOOK).");
    paletteChoice.attach (*this, s, "palette", "PALETTE");
    sensKnob.attach (*this, s, "sens", "SENS");
    speedKnob.attach (*this, s, "speed", "SPEED");
    trailsKnob.attach (*this, s, "trails", "TRAILS");
    intensityKnob.attach (*this, s, "intensity", "INTENSITY");
    hueKnob.attach (*this, s, "hue", "HUE");
    bandsKnob.attach (*this, s, "bands", "BANDS");
    bandsKnob.slider.setTooltip ("Reaction par bandes : les basses deforment l'image, les mediums font tourner les couleurs, "
                                 "les aigus font scintiller (0 % = aucune)");
    hueKnob.slider.setTooltip ("Fait tourner toutes les couleurs de la palette (0 % = couleurs d'origine)");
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
    nowLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (nowLabel);
    refreshScreens();

    // Images
    addAndMakeVisible (strip);
    for (auto* b : { &folderButton, &reloadButton, &clearButton })
        addAndMakeVisible (b);
    folderButton.setTooltip ("Choisir le dossier d'images et de clips video (MP4, MOV : 30 s au plus par clip). "
                             "Le projet garde seulement son chemin : les fichiers restent dans ton dossier.");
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
    cameraToggle.attach (*this, s, "camera", "CAMERA");
    cameraToggle.button.setTooltip ("Flux video en direct (webcam, carte d'acquisition HDMI / USB) a la place des images du dossier : "
                                    "scene IMAGE et calque, avec tous les effets. CUT fige l'image entre deux coupes (stop-motion au rythme).");
    addAndMakeVisible (cameraBox);
    cameraBox.setTooltip ("Camera utilisee (la liste se met a jour quand on l'ouvre)");
    cameraBox.onChange = [this]
    {
        const int i = cameraBox.getSelectedItemIndex();
        if (i >= 0 && i < shownCameraNames.size())
            processor.setCameraName (shownCameraNames[i]);
    };
    cameraBox.onOpen = [this] { refreshCameraBox (true); };
    refreshCameraBox (true);

    fxChoice.attach (*this, s, "imgfx", "IMAGE FX");
    changeChoice.attach (*this, s, "imgchange", "CHANGE");
    fitChoice.attach (*this, s, "imgfit", "FIT");
    imageChoice.attach (*this, s, "image", "SHOW");
    imageChoice.box.setTooltip ("Quelle image : AUTO suit CHANGE (et les clics sur les vignettes), 1 a 64 impose une image. "
                                "A automatiser dans Ableton pour choisir l'image a chaque moment du morceau.");
    fxChoice.box.setTooltip ("Effet sur l'image. MIX : un effet different a chaque changement d'image. "
                             "MOSAIC : l'image repetee en grille de petites vignettes (reglages sur la ligne MOSAIC)");
    styleLabel (mosaicLabel, "MOSAIC", juce::Justification::centredLeft);
    addAndMakeVisible (mosaicLabel);
    mosGridChoice.attach (*this, s, "mosgrid", "GRID");
    mosMoveChoice.attach (*this, s, "mosmove", "MOVE");
    mosMirrorToggle.attach (*this, s, "mosmirror", "MIRROR");
    mosGridChoice.box.setTooltip ("MOSAIC : nombre de vignettes. BEAT : 2x2, 4x4, 8x8, 4x4... en rythme sur les kicks "
                                  "(SPEED : toutes les 4 kicks, toutes les 2 ou a chaque kick), retour a 2x2 au drop");
    mosMoveChoice.box.setTooltip ("MOSAIC : STILL immobile, SCROLL les lignes defilent en sens oppose, "
                                  "SPIN les vignettes tournent d'un quart de tour a chaque mesure, WAVE une vague de zoom a chaque temps");
    mosMirrorToggle.button.setTooltip ("MOSAIC : les vignettes voisines se refletent comme dans un kaleidoscope");
    // CLIPS : les vidéos du dossier (MP4, MOV) passent par les mêmes effets que les images
    styleLabel (clipsLabel, "CLIPS", juce::Justification::centredLeft);
    addAndMakeVisible (clipsLabel);
    clipSpeedChoice.attach (*this, s, "clipspeed", "SPEED");
    clipCutChoice.attach (*this, s, "clipcut", "CUT");
    clipSpeedChoice.box.setTooltip ("Vitesse des clips video. TEMPO : vitesse normale qui pompe sur chaque kick, ralenti au break, "
                                    "accelere avec la montee. 1X, 1/2X, 2X : vitesse fixe. BOUNCE : une mesure en avant, une en arriere");
    clipCutChoice.box.setTooltip ("Coupes dans le clip au rythme : saut a un autre moment du clip sur chaque KICK, chaque temps (BEAT), "
                                  "chaque mesure (BAR) ou toutes les 4 mesures. Au drop, le clip repart du debut en negatif pendant un temps.");
    tintBar.setTooltip ("Teinte : les images et les clips repeints aux couleurs de la palette (les memes que les lumieres)");
    // COULEUR : filtres des images et clips (aussi sur le calque, jamais sur le logo)
    styleLabel (colourLabel, "COULEUR", juce::Justification::centredLeft);
    addAndMakeVisible (colourLabel);
    colourFxChoice.attach (*this, s, "cfx", "FX");
    colourFxChoice.label.setVisible (false);
    colourFxChoice.box.setTooltip ("Filtre des images et clips. N&B : noir et blanc. SEPIA : vieux film. NEGATIF : couleurs inversees. "
                                   "DUOTONE : ombres et clairs aux deux couleurs de la palette");
    satBar.setTooltip ("Saturation des images et clips (0 % = gris, 100 % = normal, 200 % = couleurs poussees)");
    contrastBar.setTooltip ("Contraste des images et clips (100 % = normal)");
    styleLabel (blurLabel, "FLOU", juce::Justification::centredLeft);
    addAndMakeVisible (blurLabel);
    blurModeChoice.attach (*this, s, "blurmode", "BLUR");
    blurModeChoice.label.setVisible (false);
    blurModeChoice.box.setTooltip ("Flou des images et clips. MOTION : trainee de mouvement, plus longue quand la musique pousse. "
                                   "KICK : flou radial qui aspire vers le centre sur chaque kick. BASS : flou doux qui respire avec les basses");
    blurBar.setTooltip ("Force du flou (0 % = net)");
    blendChoice.attach (*this, s, "ovblend", "BLEND");
    blendChoice.label.setVisible (false);
    blendChoice.box.setTooltip ("Melange du calque avec la scene. BOX : dans un cadre au centre (SIZE). SCREEN : plein ecran, "
                                "ajoute a la scene. MASK : la scene n'apparait qu'a travers les parties claires de l'image ou du clip");
    changeChoice.box.setTooltip ("Quand passer a l'image suivante : toutes les 4, 8 ou 16 mesures, ou quand le kick revient apres un break (ON DROP)");
    fitChoice.box.setTooltip ("COVER : l'image remplit tout l'ecran (bords coupes). FIT : l'image entiere, avec des bandes noires");
    overlayToggle.attach (*this, s, "overlay", "OVERLAY");
    overlayToggle.button.setTooltip ("Calque : l'image en cours (ou le logo RAVIE s'il n'y a pas d'images) par-dessus les autres scenes");
    for (auto* sl : { &overlaySize, &overlayOpacity, &tintBar, &satBar, &contrastBar, &blurBar })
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
    tintAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "tint", tintBar);
    tintBar.textFromValueFunction = [] (double v) { return "TINT " + juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    overlaySize.updateText();
    overlayOpacity.updateText();
    tintBar.updateText();
    satAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "csat", satBar);
    contrastAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "ccontrast", contrastBar);
    satBar.textFromValueFunction = [] (double v) { return "SAT " + juce::String (juce::roundToInt (v * 200.0)) + " %"; };
    contrastBar.textFromValueFunction = [] (double v) { return "CONTRAST " + juce::String (juce::roundToInt (40.0 + v * 120.0)) + " %"; };
    satBar.updateText();
    contrastBar.updateText();
    blurAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "blur", blurBar);
    blurBar.textFromValueFunction = [] (double v) { return "BLUR " + juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    blurBar.updateText();
    fadeBar.setSliderSnapsToMousePosition (false);
    fadeBar.setMouseDragSensitivity (180);
    fadeBar.setTextBoxIsEditable (false);
    fadeBar.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    addAndMakeVisible (fadeBar);
    fadeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "fade", fadeBar);
    fadeBar.textFromValueFunction = [] (double v) { return "FADE " + juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    fadeBar.updateText();
    fadeBar.setTooltip ("Fondu au noir de toute l'image (100 % = normal, 0 % = noir). A automatiser pour le debut et la fin d'une video.");
    overlaySize.setTooltip ("Taille du calque");
    overlayOpacity.setTooltip ("Opacite du calque");

    // Texte libre
    textBox.setMultiLine (false);
    textBox.setReturnKeyStartsNewLine (false);
    textBox.setInputRestrictions (PrismAudioProcessor::maxTextLines * (PrismAudioProcessor::maxTextLength + 1));
    textBox.setFont (monoFont (15.0f, true));
    textBox.setJustification (juce::Justification::centredLeft);
    textBox.setTextToShowWhenEmpty ("TON TEXTE ; UN AUTRE ; ... (NOM DU DJ, DE LA SOIREE...)", colours::textDim);
    textBox.setColour (juce::TextEditor::backgroundColourId, colours::panelLight);
    textBox.setColour (juce::TextEditor::textColourId, colours::highlight);
    textBox.setColour (juce::TextEditor::outlineColourId, colours::outlineStrong);
    textBox.setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
    textBox.setText (processor.getText(), juce::dontSendNotification);
    textBox.onTextChange = [this] { processor.setText (textBox.getText()); };
    textBox.onReturnKey = [this] { grabKeyboardFocus(); };
    textBox.onEscapeKey = [this] { grabKeyboardFocus(); };
    textBox.setTooltip ("Texte affiche avec les effets du logo RAVIE : scene TEXT (seul) ou TEXT OVER (par-dessus les autres scenes). "
                        "Jusqu'a 8 textes separes par ; (point-virgule) : LIGNE choisit lequel s'affiche. "
                        "Entree pour valider et revenir aux raccourcis clavier.");
    addAndMakeVisible (textBox);
    textOverToggle.attach (*this, s, "textover", "TEXT OVER");
    textOverToggle.button.setTooltip ("Affiche le texte par-dessus toutes les scenes (raccourci : T)");
    for (int i = 1; i <= PrismAudioProcessor::maxTextLines; ++i)
        lineBox.addItem ("LIGNE " + juce::String (i), i);
    lineAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, "textline", lineBox);
    lineBox.setTooltip ("Quel texte afficher (textes separes par ; ). A automatiser dans Ableton pour changer de texte en cours de morceau.");
    addAndMakeVisible (lineBox);
    bounceChoice.attach (*this, s, "bouncesrc", "BOUNCE");
    bounceChoice.box.setTooltip ("Scene BOUNCE (touche X) : ce qui rebondit sur les bords de l'ecran. LOGO : le logo RAVIE ; "
                                 "TEXT : le texte en cours (LIGNE) ; IMAGE : l'image, le clip ou la camera en cours (TINT la teinte). "
                                 "Nouvelle couleur a chaque rebond, bonus quand il touche un coin, vise un coin au drop.");

    // Looks
    addAndMakeVisible (looks);
    looks.setTooltip ("16 looks en 2 banques (A : 1 a 8, B : 9 a 16) : une mise en scene complete (scene, palette, teinte, vitesse, trainees, "
                      "image, calque, texte, transition). Clic = rappeler (sur un emplacement vide : memoriser ce qu'on voit). "
                      "Clic droit = memoriser, reprendre la main, effacer. Les parametres LOOK et LOOK BANK s'automatisent dans Ableton. "
                      "INTENSITY, FADE et SENS restent libres par-dessus.");
    for (int b = 0; b < 2; ++b)
    {
        auto& button = b == 0 ? bankA : bankB;
        button.setClickingTogglesState (false);
        button.setTooltip (b == 0 ? "Banque A : looks 1 a 8" : "Banque B : looks 9 a 16");
        button.setColour (juce::TextButton::buttonOnColourId, colours::accent);
        button.onClick = [this, b] { looks.showBank (b); };
        addAndMakeVisible (button);
    }
    transitionChoice.attach (*this, s, "transition", "TRANSITION");
    transitionChoice.box.setTooltip ("Passage d'un look ou d'une scene a l'autre. CUT : coupe nette. FADE BEAT / FADE BAR : fondu sur un temps / "
                                     "une mesure, cale sur le tempo. WIPE : volet. IRIS : la nouvelle image s'ouvre depuis le centre. "
                                     "FLASH : eclair blanc (adouci avec FLASH SAFE). Au drop, toujours une coupe nette. Memorise dans chaque look.");
    if (processor.isLive())
    {
        // Aperçu du look suivant : on le voit avant de l'envoyer au projecteur
        preview = std::make_unique<prism::VisualView> (processor, true);
        addAndMakeVisible (*preview);
        previewLabel.setTooltip ("Apercu : le look suivant de la setlist (sinon le look suivant), ou le look survole dans LOOKS. "
                             "Rien n'est envoye au projecteur.");
        previewLabel.setFont (monoFont (10.0f, true));
        previewLabel.setColour (juce::Label::textColourId, colours::textDim);
        previewLabel.setJustificationType (juce::Justification::centredLeft);
        previewLabel.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (previewLabel);
    }
    lookOffButton.setTooltip ("Plus de look : les reglages manuels reprennent la main");
    lookEditButton.setTooltip ("Reprendre la main : les reglages prennent les valeurs du look actif, puis le look s'eteint "
                               "(pour le retoucher, puis le memoriser a nouveau par clic droit)");
    lookOffButton.onClick = [this] { processor.selectLook (0); };
    lookEditButton.onClick = [this] { processor.leaveLook(); };
    addAndMakeVisible (lookOffButton);
    addAndMakeVisible (lookEditButton);
    lookHelp.setText ("CLIC : RAPPELER (VIDE : MEMORISER)  //  CLIC DROIT : MEMORISER, EFFACER  //  A / B : BANQUE  //  AUTOMATION : LOOK + BANK", juce::dontSendNotification);
    lookHelp.setFont (monoFont (10.0f, true));
    lookHelp.setColour (juce::Label::textColourId, colours::textDim);
    lookHelp.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (lookHelp);

    // Vidéo
    recButton.setTooltip ("Prise pour la video : arme, puis lance la lecture dans Ableton (ou Fichier > Exporter audio/video, "
                          "plus rapide et sans aucun accroc). La prise s'arrete avec la lecture. Mets PRISM sur le Master : "
                          "la video prend le son que PRISM recoit.");
    recButton.onClick = [this] { toggleRecording(); };
    addAndMakeVisible (recButton);
    exportButton.setTooltip ("Calcule la video de la prise image par image (aucune image sautee, calage exact sur le son). "
                             "Les looks, textes et images sont ceux du moment de l'export : tu peux les corriger apres la prise.");
    exportButton.onClick = [this] { chooseVideoFile(); };
    addAndMakeVisible (exportButton);
    videoStatus.setFont (monoFont (11.0f, true));
    videoStatus.setColour (juce::Label::textColourId, colours::text);
    videoStatus.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (videoStatus);
    for (int i = 0; i < (int) prism::video::videoFormats.size(); ++i)
        formatBox.addItem (prism::video::videoFormats[(size_t) i].name, i + 1);
    for (int i = 0; i < (int) prism::video::videoFrameRates.size(); ++i)
        fpsBox.addItem (juce::String (prism::video::videoFrameRates[(size_t) i]) + " IMG/S", i + 1);
    formatBox.setSelectedId ((int) s.state.getProperty ("videoFormat", 0) + 1, juce::dontSendNotification);
    fpsBox.setSelectedId ((int) s.state.getProperty ("videoFps", 0) + 1, juce::dontSendNotification);
    formatBox.onChange = [this] { processor.apvts.state.setProperty ("videoFormat", formatBox.getSelectedId() - 1, nullptr); };
    fpsBox.onChange = [this] { processor.apvts.state.setProperty ("videoFps", fpsBox.getSelectedId() - 1, nullptr); };
    formatBox.setTooltip ("Taille de la video. 9:16 pour Instagram Reels, TikTok, YouTube Shorts. Les visuels s'adaptent au format.");
    fpsBox.setTooltip ("Images par seconde : 60 = plus fluide, 30 = fichier plus leger et export plus rapide");
    addAndMakeVisible (formatBox);
    addAndMakeVisible (fpsBox);
    keysLabel.setText (juce::String (prismShortcutHelp) + (processor.isLive() ? "  ESPACE TAP  ENTREE TEMPS 1  B BLACKOUT  N SETLIST  F2 MODE SCENE" : ""), juce::dontSendNotification);
    keysLabel.setFont (monoFont (10.5f, true));
    keysLabel.setColour (juce::Label::textColourId, colours::textDim);
    keysLabel.setJustificationType (juce::Justification::centredLeft);
    keysLabel.setMinimumHorizontalScale (processor.isLive() ? 0.7f : 1.0f); // l'appli a 2 raccourcis de plus
    keysLabel.setTooltip ("Clique sur la vue pour activer le clavier. En plein ecran, les memes touches marchent ; Echap ou F pour sortir. "
                          "Clavier AZERTY : les chiffres marchent avec ou sans Maj.");
    addAndMakeVisible (keysLabel);

    startTimerHz (8);
    setSize (1280, 1078);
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

void PrismAudioProcessorEditor::toggleRecording()
{
    using State = prism::video::TakeRecorder::State;
    auto& rec = processor.recorder;
    const auto st = rec.getState();
    if (st == State::armed || st == State::recording)
        rec.stop();
    else if (st != State::finishing)
    {
        if (rec.hasTake())
        {
            // Une prise existe déjà : on demande avant de l'écraser
            auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "PRISM",
                                                                         "Remplacer la prise actuelle (" + formatTime (rec.getSeconds()) + ") par une nouvelle ?",
                                                                         "Nouvelle prise", "Annuler", this);
            juce::AlertWindow::showAsync (options, [safe = juce::Component::SafePointer<PrismAudioProcessorEditor> (this)] (int result)
                                          {
                                              if (safe != nullptr && result == 1)
                                                  safe->processor.recorder.arm (safe->processor.getParameterIds());
                                          });
            return;
        }
        rec.arm (processor.getParameterIds());
    }
    updateVideoPanel();
}

void PrismAudioProcessorEditor::refreshCameraBox (bool rescan)
{
    const auto names = processor.getCameraNames (rescan);
    if (names != shownCameraNames || cameraBox.getNumItems() == 0)
    {
        shownCameraNames = names;
        cameraBox.clear (juce::dontSendNotification);
        for (int i = 0; i < names.size(); ++i)
            cameraBox.addItem (names[i], i + 1);
        if (names.isEmpty())
            cameraBox.setTextWhenNothingSelected (processor.cameraAllowed() ? "AUCUNE CAMERA" : "PRISM LIVE");
    }
    const int index = names.indexOf (processor.getCameraName());
    const int wanted = names.isEmpty() ? 0 : juce::jmax (0, index) + 1;
    if (cameraBox.getSelectedId() != wanted)
        cameraBox.setSelectedId (wanted, juce::dontSendNotification);
}

void PrismAudioProcessorEditor::chooseVideoFile()
{
    if (! processor.recorder.hasTake())
        return;
    auto dir = juce::File::getSpecialLocation (juce::File::userMoviesDirectory);
    if (! dir.isDirectory())
        dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    const auto name = "PRISM " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M") + ".mp4";
    videoChooser = std::make_unique<juce::FileChooser> ("Enregistrer la video", dir.getChildFile (name), "*.mp4");
    videoChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                               [safe = juce::Component::SafePointer<PrismAudioProcessorEditor> (this)] (const juce::FileChooser& fc)
                               {
                                   if (safe == nullptr || fc.getResult() == juce::File())
                                       return;
                                   const int fmt = juce::jlimit (0, (int) prism::video::videoFormats.size() - 1, safe->formatBox.getSelectedId() - 1);
                                   const int rate = juce::jlimit (0, (int) prism::video::videoFrameRates.size() - 1, safe->fpsBox.getSelectedId() - 1);
                                   prism::video::ExportJob::Settings settings;
                                   settings.output = fc.getResult().withFileExtension ("mp4");
                                   settings.width = prism::video::videoFormats[(size_t) fmt].width;
                                   settings.height = prism::video::videoFormats[(size_t) fmt].height;
                                   settings.fps = prism::video::videoFrameRates[(size_t) rate];
                                   prism::video::openExportWindow (safe->processor, settings);
                               });
}

void PrismAudioProcessorEditor::updateVideoPanel()
{
    using State = prism::video::TakeRecorder::State;
    auto& rec = processor.recorder;
    const auto st = rec.getState();
    juce::String text, button = "REC";
    auto colour = colours::text;
    switch (st)
    {
        case State::idle: text = "ARME REC, PUIS LANCE LA LECTURE (OU EXPORTER AUDIO)"; colour = colours::textDim; break;
        case State::armed: text = "PRET : LA PRISE DEMARRE AVEC LA LECTURE"; button = "ANNULER"; colour = colours::accentBright; break;
        case State::recording: text = "PRISE EN COURS  " + formatTime (rec.getSeconds()) + "  (S'ARRETE AVEC LA LECTURE)"; button = "STOP"; colour = juce::Colour (0xffff4060); break;
        case State::finishing: text = "ENREGISTREMENT DE LA PRISE..."; break;
        case State::ready: text = "PRISE PRETE : " + formatTime (rec.getSeconds()) + "  ->  EXPORTER"; colour = colours::accentBright; break;
        case State::failed: text = "ERREUR : " + rec.getError().toUpperCase(); colour = juce::Colour (0xffff4060); break;
    }
    if (videoStatus.getText() != text)
        videoStatus.setText (text, juce::dontSendNotification);
    videoStatus.setColour (juce::Label::textColourId, colour);
    recButton.setButtonText (button);
    recButton.setColour (juce::TextButton::buttonColourId, st == State::recording ? juce::Colour (0xff801020) : colours::panelLight);
    recButton.setEnabled (st != State::finishing);
    exportButton.setEnabled (st == State::ready);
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
    // Le plus petit rectangle entier qui contient tout l'écran (pas d'arrondi vers l'intérieur : à 125 % ou
    // 175 %, l'écran fait un nombre de points non entier et il manquait la dernière ligne de pixels)
    stage = std::make_unique<StageWindow> (processor, displays.getReference (index).logicalBounds.getSmallestIntegerContainer(),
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
    if (prismKeyLocked (processor, key))
    {
        showFeedback (prismKeyLockedMessage());
        return true;
    }
    if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'F' && ! key.getModifiers().isCommandDown())
    {
        stage != nullptr ? closeStage() : openStage();
        return true;
    }
    // Mapping du plein écran, réglable aussi depuis cette fenêtre (souris sur l'écran du projecteur)
    if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'M' && ! key.getModifiers().isCommandDown())
    {
        if (stage == nullptr)
        {
            showFeedback ("MAPPING : OUVRE LE PLEIN ECRAN (F)");
            return true;
        }
        const bool on = ! processor.mapEditing.load();
        processor.mapEditing.store (on);
        showFeedback (on ? "MAPPING : DEPLACE LES 4 COINS (SOURIS, FLECHES, TAB, R = REMISE A ZERO, M = FINI)" : "MAPPING : FINI");
        return true;
    }
    if (stage != nullptr && processor.mapEditing.load())
    {
        if (key == juce::KeyPress::escapeKey)
        {
            processor.mapEditing.store (false);
            showFeedback ("MAPPING : FINI");
            return true;
        }
        if (stage->view.mappingKey (key))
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

    // Look actif : les réglages qu'il couvre sont grisés (ils reprennent la main avec OFF ou EDITER)
    const int look = processor.activeLook();
    const bool manual = look == 0;
    auto dim = [] (juce::Component& c, bool enabled)
    {
        c.setEnabled (enabled);
        c.setAlpha (enabled ? 1.0f : 0.4f);
    };
    const bool autoMode = (int) processor.value ("scene") == PrismAudioProcessor::autoScene;
    dim (autoChoice.box, manual && autoMode);
    for (auto* c : std::initializer_list<juce::Component*> { &sceneSelector, &paletteChoice.box, &hueKnob.slider, &speedKnob.slider, &trailsKnob.slider, &bandsKnob.slider,
                                                             &fxChoice.box, &changeChoice.box, &fitChoice.box, &imageChoice.box, &overlayToggle.button,
                                                             &mosGridChoice.box, &mosMoveChoice.box, &mosMirrorToggle.button,
                                                             &clipSpeedChoice.box, &clipCutChoice.box, &tintBar, &blendChoice.box, &cameraToggle.button,
                                                             &colourFxChoice.box, &satBar, &contrastBar, &blurModeChoice.box, &blurBar,
                                                             &textOverToggle.button, &lineBox, &bounceChoice.box, &transitionChoice.box })
        dim (*c, manual);
    bankA.setToggleState (looks.shownBank == 0, juce::dontSendNotification);
    bankB.setToggleState (looks.shownBank == 1, juce::dontSendNotification);
    if (preview != nullptr)
    {
        const int hover = processor.hoverLook.load(), next = preview->previewShown.load();
        const bool fromSetlist = processor.setlistLength.load() > 0 && processor.setlistPos.load() + 1 < processor.setlistLength.load();
        const juce::String text = hover > 0 ? "APERCU : LOOK " + juce::String (hover)
                                  : next > 0 ? "ENSUITE : LOOK " + juce::String (next) + (fromSetlist ? " (SETLIST)" : "")
                                             : juce::String ("ENSUITE : AUCUN LOOK");
        if (previewLabel.getText() != text)
            previewLabel.setText (text, juce::dontSendNotification);
        previewLabel.setColour (juce::Label::textColourId, hover > 0 ? colours::accentBright : colours::textDim);
    }
    lookOffButton.setEnabled (! manual);
    lookEditButton.setEnabled (! manual);
    const int shown = juce::jlimit (0, prism::numScenes - 1, (stage != nullptr ? stage->view : view).shownScene.load());
    const bool midiMode = processor.midiScene.load() >= 0;
    // Prism Live : images par seconde réellement affichées (plein écran s'il est ouvert), mesurées sur 1 s
    if (processor.isLive())
    {
        const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const int frames = (stage != nullptr ? stage->view : view).framesRendered.load();
        if (stage.get() != fpsStage || t - fpsTime > 3.0)
        {
            fpsStage = stage.get();
            fpsFrames = frames;
            fpsTime = t;
            fpsShown = -1;
        }
        else if (t - fpsTime >= 1.0)
        {
            fpsShown = juce::roundToInt ((frames - fpsFrames) / (t - fpsTime));
            fpsFrames = frames;
            fpsTime = t;
        }
    }
    if (juce::Time::getMillisecondCounterHiRes() > feedbackUntil)
        nowLabel.setText ((look > 0 ? "LOOK " + juce::String (look) + " > " : juce::String())
                              + (midiMode ? "MIDI > " : (autoMode ? "AUTO > " : "")) + juce::String (sceneNames[shown])
                              + (fpsShown >= 0 ? "  " + juce::String (fpsShown) + " I/S" : juce::String()),
                          juce::dontSendNotification);
    updateVideoPanel();
    if (! textBox.hasKeyboardFocus (false) && textBox.getText() != processor.getText())
        textBox.setText (processor.getText(), juce::dontSendNotification); // session rechargée
    if (screenBox.getNumItems() != juce::Desktop::getInstance().getDisplays().displays.size())
        refreshScreens();

    const auto folder = processor.getImageFolder();
    const int count = (int) processor.getImages().size();
    int clips = 0;
    for (const auto& img : processor.getImages())
        clips += img->clip != nullptr ? 1 : 0;
    juce::String counts;
    if (count - clips > 0 || clips == 0)
        counts << (count - clips) << " IMAGE" << (count - clips > 1 ? "S" : "");
    if (clips > 0)
        counts << (counts.isEmpty() ? "" : ", ") << clips << " CLIP" << (clips > 1 ? "S" : "");
    if (processor.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading && count > 0)
        counts << ", LECTURE " << juce::jmin (processor.loadingIndex.load() + 1, processor.loadingCount.load()) << "/" << processor.loadingCount.load()
               << " " << processor.loadingPercent.load() << " %";
    auto text = folder.isEmpty() ? juce::String ("AUCUN DOSSIER") : juce::File (folder).getFileName().toUpperCase() + "  (" + counts + ")";
    if (processor.value ("camera") > 0.5f)
    {
        // Caméra allumée : son état à la place du dossier
        const int st = processor.cameraStatus.load();
        if (st == PrismAudioProcessor::cameraReceiving)
            text = "CAM " + juce::String (juce::roundToInt (processor.cameraFps.load())) + " IMG/S";
        else if (st == PrismAudioProcessor::cameraWaiting)
            text = "CAM : PAS DE SIGNAL";
        else
            text = processor.getCameraMessage();
    }
    if (++cameraBoxTicks % 24 == 0) // toutes les 3 s : la liste connue du processeur (relue quand on cherche une caméra)
        refreshCameraBox (false);
    if (folderLabel.getText() != text)
    {
        folderLabel.setText (text, juce::dontSendNotification);
        folderLabel.setTooltip (folder);
    }
    reloadButton.setEnabled (folder.isNotEmpty());
    clearButton.setEnabled (folder.isNotEmpty());
    const bool overlayOn = processor.value ("overlay") > 0.5f;
    dim (overlaySize, manual && overlayOn && (int) processor.value ("ovblend") == 0);
    dim (overlayOpacity, manual && overlayOn);
    dim (blendChoice.box, manual && overlayOn);
    overlaySize.setAlpha (1.0f); // la barre se grise toute seule
    overlayOpacity.setAlpha (1.0f);
    tintBar.setAlpha (1.0f);
    satBar.setAlpha (1.0f);
    contrastBar.setAlpha (1.0f);
    blurBar.setAlpha (1.0f);
}

void PrismAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "PRISM", "AUDIO-REACTIVE VISUALS // SCENES + LOOKS + VIDEO");
    drawPanel (g, viewPanel.toFloat(), "VISUAL");
    drawPanel (g, scenePanel.toFloat(), "SCENE");
    drawPanel (g, reactPanel.toFloat(), "REACT");
    drawPanel (g, stagePanel.toFloat(), "STAGE");
    drawPanel (g, meterPanel.toFloat(), "LISTEN");
    drawPanel (g, imagesPanel.toFloat(), "IMAGES / CLIPS");
    drawPanel (g, imageFxPanel.toFloat(), "IMAGE FX / OVERLAY");
    drawPanel (g, textPanel.toFloat(), "TEXT");
    drawPanel (g, keysPanel.toFloat(), "KEYS");
    drawPanel (g, looksPanel.toFloat(), "LOOKS");
    drawPanel (g, videoPanel.toFloat(), "VIDEO");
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
    viewPanel = area.removeFromTop (352); // aperçu réduit pour les lignes COULEUR et FLOU (fenêtre inchangée)
    {
        auto r = viewPanel.reduced (12, 8).withTrimmedTop (18);
        const int nowW = processor.isLive() ? 290 : 210; // Prism Live : + images par seconde
        nowLabel.setBounds (viewPanel.getRight() - 20 - nowW, viewPanel.getY() + 4, nowW, 18);
        if (preview != nullptr)
        {
            // Aperçu du look suivant à droite (16:9), son nom dessous
            auto side = r.removeFromRight (juce::jmin (320, r.getHeight() * 16 / 9));
            r.removeFromRight (8);
            previewLabel.setBounds (side.removeFromBottom (18));
            side.removeFromBottom (2);
            preview->setBounds (side.withSizeKeepingCentre (side.getWidth(), juce::jmin (side.getHeight(), side.getWidth() * 9 / 16)).withY (side.getY()));
        }
        view.setBounds (r);
    }
    area.removeFromTop (10);

    auto imagesRow = area.removeFromTop (254);
    imagesPanel = imagesRow.removeFromLeft (700);
    {
        auto r = imagesPanel.reduced (22, 8).withTrimmedTop (18);
        auto line = r.removeFromTop (26);
        folderButton.setBounds (line.removeFromLeft (100));
        line.removeFromLeft (6);
        reloadButton.setBounds (line.removeFromLeft (96));
        line.removeFromLeft (6);
        clearButton.setBounds (line.removeFromLeft (80));
        line.removeFromLeft (10);
        cameraBox.setBounds (line.removeFromRight (150));
        line.removeFromRight (6);
        cameraToggle.button.setBounds (line.removeFromRight (100));
        line.removeFromRight (10);
        folderLabel.setBounds (line);
        r.removeFromTop (6);
        strip.setBounds (r);
    }
    imagesRow.removeFromLeft (10);
    imageFxPanel = imagesRow;
    {
        auto r = imageFxPanel.reduced (22, 8).withTrimmedTop (16);
        auto top = r.removeFromTop (44);
        const int cw = (top.getWidth() - 36) / 4;
        fxChoice.setBounds (top.removeFromLeft (cw));
        top.removeFromLeft (12);
        changeChoice.setBounds (top.removeFromLeft (cw));
        top.removeFromLeft (12);
        fitChoice.setBounds (top.removeFromLeft (cw));
        top.removeFromLeft (12);
        imageChoice.setBounds (top);
        r.removeFromTop (6);
        auto line = r.removeFromTop (26);
        overlayToggle.button.setBounds (line.removeFromLeft (122));
        line.removeFromLeft (6);
        blendChoice.box.setBounds (line.removeFromLeft (88));
        line.removeFromLeft (10);
        const int bw = (line.getWidth() - 10) / 2;
        overlaySize.setBounds (line.removeFromLeft (bw));
        line.removeFromLeft (10);
        overlayOpacity.setBounds (line);
        r.removeFromTop (6);
        line = r.removeFromTop (26);
        auto labelled = [&line] (ravie::ui::Choice& c, int labelWidth, int boxWidth)
        {
            c.label.setBounds (line.removeFromLeft (labelWidth));
            c.box.setBounds (line.removeFromLeft (boxWidth));
            line.removeFromLeft (14);
        };
        mosaicLabel.setBounds (line.removeFromLeft (64));
        labelled (mosGridChoice, 38, 92);
        labelled (mosMoveChoice, 42, 104);
        mosMirrorToggle.button.setBounds (line.removeFromLeft (110));
        r.removeFromTop (8);
        line = r.removeFromTop (26);
        clipsLabel.setBounds (line.removeFromLeft (64));
        labelled (clipSpeedChoice, 46, 96);
        labelled (clipCutChoice, 30, 96);
        tintBar.setBounds (line);
        r.removeFromTop (8);
        line = r.removeFromTop (26);
        colourLabel.setBounds (line.removeFromLeft (64));
        colourFxChoice.box.setBounds (line.removeFromLeft (110));
        line.removeFromLeft (14);
        const int cbw = (line.getWidth() - 10) / 2;
        satBar.setBounds (line.removeFromLeft (cbw));
        line.removeFromLeft (10);
        contrastBar.setBounds (line);
        r.removeFromTop (8);
        line = r.removeFromTop (26);
        blurLabel.setBounds (line.removeFromLeft (64));
        blurModeChoice.box.setBounds (line.removeFromLeft (110));
        line.removeFromLeft (14);
        blurBar.setBounds (line);
    }
    area.removeFromTop (10);

    auto textRow = area.removeFromTop (64);
    textPanel = textRow.removeFromLeft (700);
    {
        auto r = textPanel.reduced (22, 8).withTrimmedTop (18);
        textOverToggle.button.setBounds (r.removeFromRight (120));
        r.removeFromRight (8);
        lineBox.setBounds (r.removeFromRight (96));
        r.removeFromRight (8);
        bounceChoice.box.setBounds (r.removeFromRight (84));
        bounceChoice.label.setBounds (r.removeFromRight (56));
        r.removeFromRight (6);
        textBox.setBounds (r);
    }
    textRow.removeFromLeft (10);
    keysPanel = textRow;
    keysLabel.setBounds (keysPanel.reduced (18, 6).withTrimmedTop (16));
    keysLabel.setJustificationType (juce::Justification::centredLeft);
    area.removeFromTop (10);

    auto lookRow = area.removeFromTop (110);
    looksPanel = lookRow.removeFromLeft (700);
    {
        auto r = looksPanel.reduced (22, 8).withTrimmedTop (18);
        lookHelp.setBounds (r.removeFromBottom (16));
        r.removeFromBottom (4);
        auto buttons = r.removeFromRight (84);
        lookOffButton.setBounds (buttons.removeFromTop (buttons.getHeight() / 2 - 2));
        buttons.removeFromTop (4);
        lookEditButton.setBounds (buttons);
        r.removeFromRight (10);
        auto banks = r.removeFromLeft (30);
        bankA.setBounds (banks.removeFromTop (banks.getHeight() / 2 - 2));
        banks.removeFromTop (4);
        bankB.setBounds (banks);
        r.removeFromLeft (6);
        looks.setBounds (r);
    }
    lookRow.removeFromLeft (10);
    videoPanel = lookRow;
    {
        auto r = videoPanel.reduced (22, 8).withTrimmedTop (18);
        auto line = r.removeFromTop (28);
        recButton.setBounds (line.removeFromLeft (90));
        line.removeFromLeft (10);
        videoStatus.setBounds (line);
        r.removeFromTop (12);
        line = r.removeFromTop (28);
        exportButton.setBounds (line.removeFromRight (150));
        line.removeFromRight (10);
        fpsBox.setBounds (line.removeFromRight (100));
        line.removeFromRight (10);
        formatBox.setBounds (line);
    }
    area.removeFromTop (10);

    scenePanel = area.removeFromLeft (410);
    {
        auto r = scenePanel.reduced (22, 8).withTrimmedTop (18);
        sceneSelector.setBounds (r.removeFromTop (72));
        r.removeFromTop (6);
        const int cw = (r.getWidth() - 24) / 3;
        autoChoice.setBounds (r.removeFromLeft (cw));
        r.removeFromLeft (12);
        paletteChoice.setBounds (r.removeFromLeft (cw));
        r.removeFromLeft (12);
        transitionChoice.setBounds (r);
    }
    area.removeFromLeft (10);
    constexpr int rkw = 62; // 6 potards dans REACT
    reactPanel = area.removeFromLeft (44 + 6 * rkw);
    {
        auto r = panelInner (reactPanel);
        for (auto* k : { &sensKnob, &speedKnob, &trailsKnob, &intensityKnob, &hueKnob, &bandsKnob })
            k->setBounds (r.removeFromLeft (rkw));
    }
    area.removeFromLeft (10);
    stagePanel = area.removeFromLeft (212);
    {
        auto r = stagePanel.reduced (22, 8).withTrimmedTop (18);
        safeToggle.button.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        screenLabel.setBounds (r.removeFromTop (16));
        screenBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        stageButton.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        fadeBar.setBounds (r.removeFromTop (20));
    }
    area.removeFromLeft (10);
    meterPanel = area;
    meters.setBounds (meterPanel.reduced (18, 8).withTrimmedTop (20));
}
