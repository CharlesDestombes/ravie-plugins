#include "LaserEditors.h"
#include "LaserFigures.h"

#include <BinaryData.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include <algorithm>

namespace prism::lights
{
using namespace ravie::ui;

juce::Image laserMotifThumbnail (int motif)
{
    static const juce::Image sheet = juce::ImageCache::getFromMemory (PrismFonts::lasermotifs_jpg, PrismFonts::lasermotifs_jpgSize);
    if (! sheet.isValid())
        return {};
    const int w = sheet.getWidth() / 16, h = sheet.getHeight() / 8;
    motif = juce::jlimit (0, 127, motif);
    return sheet.getClippedImage ({ (motif % 16) * w, (motif / 16) * h, w, h });
}

namespace
{
const juce::Colour warn { 0xffffc23b };

void styleButton (juce::Button& b)
{
    b.setColour (juce::TextButton::buttonColourId, colours::panelLight);
    b.setColour (juce::TextButton::buttonOnColourId, colours::accent);
    b.setColour (juce::TextButton::textColourOffId, colours::text);
    b.setColour (juce::TextButton::textColourOnId, colours::highlight);
    b.setWantsKeyboardFocus (false);
}

void styleLabel (juce::Label& l, float size = 11.0f, juce::Colour c = colours::textDim)
{
    l.setFont (monoFont (size, true));
    l.setColour (juce::Label::textColourId, c);
    l.setMinimumHorizontalScale (0.6f);
}

void styleSlider (juce::Slider& s)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setColour (juce::Slider::trackColourId, colours::accentDim);
    s.setColour (juce::Slider::textBoxTextColourId, colours::highlight);
    s.setColour (juce::Slider::textBoxOutlineColourId, colours::outlineStrong);
    s.setWantsKeyboardFocus (false);
}

void styleEditor (juce::TextEditor& e)
{
    e.setFont (monoFont (13.0f, true));
    e.setColour (juce::TextEditor::backgroundColourId, colours::background);
    e.setColour (juce::TextEditor::textColourId, colours::highlight);
    e.setColour (juce::TextEditor::outlineColourId, colours::outlineStrong);
    e.setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
    e.setInputRestrictions (40);
}

juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

/** Nom libre : « BASE », sinon « BASE 2 », « BASE 3 »... */
template <typename List>
juce::String uniqueName (const List& list, juce::String base)
{
    base = base.trim().substring (0, 34);
    if (base.isEmpty())
        base = "SANS NOM";
    auto taken = [&] (const juce::String& n)
    {
        for (const auto& x : list)
            if (x.name.equalsIgnoreCase (n))
                return true;
        return false;
    };
    if (! taken (base))
        return base;
    for (int k = 2; k < 1000; ++k)
        if (! taken (base + " " + juce::String (k)))
            return base + " " + juce::String (k);
    return base;
}

/** Looks qui jouent une figure / choré : « GÉNÉRAL, LOOK 3 » (vide : aucun). */
juce::String usedBy (const Rig& rig, int ref)
{
    juce::StringArray where;
    if (rig.laser.figure == ref)
        where.add ("GÉNÉRAL"_fr);
    for (int i = 0; i < Rig::numLooks; ++i)
        if (rig.lookLaser[(size_t) i].own && rig.lookLaser[(size_t) i].figure == ref)
            where.add ("LOOK " + juce::String (i + 1));
    return where.joinIntoString (", ");
}

//==============================================================================
/** Les 128 motifs du laser en vignettes (une ligne par famille). Clic : ce motif. */
class MotifGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onPick;

    void setSelected (int m)
    {
        selected = m;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
        const auto area = gridArea();
        const float ch = area.getHeight() / 8.0f;
        g.setFont (monoFont (juce::jmin (11.0f, ch * 0.45f), true));
        for (int f = 0; f < 8; ++f)
        {
            g.setColour (colours::textDim);
            g.drawText ("F" + juce::String (f + 1), juce::Rectangle<float> (0.0f, area.getY() + (float) f * ch, area.getX() - 2.0f, ch),
                        juce::Justification::centred);
        }
        for (int m = 0; m < 128; ++m)
        {
            const auto cell = cellBounds (m);
            if (const auto img = laserMotifThumbnail (m); img.isValid())
                g.drawImage (img, cell.reduced (1.0f), juce::RectanglePlacement::centred);
            if (m == hover && m != selected)
            {
                g.setColour (colours::outlineStrong);
                g.drawRect (cell, 1.0f);
            }
        }
        if (selected >= 0)
        {
            g.setColour (colours::accentBright);
            g.drawRect (cellBounds (selected), 2.0f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int m = cellAt (e.position);
        if (m != hover)
        {
            hover = m;
            setTooltip (m >= 0 ? "MOTIF " + juce::String (m + 1) + "  (F" + juce::String (m / 16 + 1) + " M" + juce::String (m % 16 + 1)
                                     + ")  -  CLIC : CE MOTIF"
                               : juce::String());
            repaint();
        }
    }
    void mouseExit (const juce::MouseEvent&) override
    {
        hover = -1;
        repaint();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (const int m = cellAt (e.position); m >= 0 && onPick)
            onPick (m);
    }

private:
    juce::Rectangle<float> gridArea() const { return getLocalBounds().toFloat().withTrimmedLeft (24.0f); }
    juce::Rectangle<float> cellBounds (int m) const
    {
        const auto a = gridArea();
        const float cw = a.getWidth() / 16.0f, ch = a.getHeight() / 8.0f;
        return { a.getX() + (float) (m % 16) * cw, a.getY() + (float) (m / 16) * ch, cw, ch };
    }
    int cellAt (juce::Point<float> p) const
    {
        const auto a = gridArea();
        if (! a.contains (p))
            return -1;
        const int c = (int) ((p.x - a.getX()) / (a.getWidth() / 16.0f)), r = (int) ((p.y - a.getY()) / (a.getHeight() / 8.0f));
        return c >= 0 && c < 16 && r >= 0 && r < 8 ? r * 16 + c : -1;
    }

    int selected = 0, hover = -1;
};

//==============================================================================
/** Une ligne de geste : FIXE / EN MOUVEMENT / SUR LA MUSIQUE, réglage, vitesse ou déclencheur, force. */
class GestureRow : public juce::Component
{
public:
    std::function<void (const Gesture&)> onChange;

    explicit GestureRow (int k) : kind (k)
    {
        styleLabel (name, 11.0f, colours::text);
        name.setText (utf8 (gestureName (kind)), juce::dontSendNotification);
        addAndMakeVisible (name);
        modeBox.addItem ("FIXE", 1);
        modeBox.addItem ("EN MOUVEMENT", 2);
        modeBox.addItem ("SUR LA MUSIQUE", 3);
        modeBox.setTooltip ("FIXE : toujours pareil. EN MOUVEMENT : bouge tout seul, calé sur le tempo (lent -> rapide). "
                            "SUR LA MUSIQUE : réagit au kick, aux basses, aux charleys ou au 1er temps de la mesure."_fr);
        modeBox.onChange = [this] { gesture.mode = modeBox.getSelectedId() - 1; changed(); };
        addAndMakeVisible (modeBox);

        styleSlider (value);
        value.setRange (gestureMin (kind), gestureMax (kind), kind == gestureSize ? 5.0 : kind == gestureRotate ? 1.0 / 32.0 : 0.01);
        value.textFromValueFunction = [this] (double v) { return valueText (v); };
        value.setDoubleClickReturnValue (true, gestureDefault (kind));
        value.onValueChange = [this] { gesture.value = (float) value.getValue(); changed(); };
        value.setTooltip (valueTooltip());
        addAndMakeVisible (value);
        for (int c = 0; c < numFigureColours; ++c)
            colourBox.addItem (utf8 (figureColourName (c)), c + 1);
        colourBox.setTooltip ("THÈME DU LOOK : les couleurs du thème choisi sur la ligne LASER (une au calme, deux qui alternent, "
                              "multicolore au début du drop). MULTICOLORE : arc-en-ciel animé du laser. CONTOUR : la couleur court "
                              "le long du dessin."_fr);
        colourBox.onChange = [this] { gesture.value = (float) (colourBox.getSelectedId() - 1); changed(); };
        addChildComponent (colourBox);

        styleSlider (speed);
        speed.setRange (0.0, 4.0, 1.0);
        speed.textFromValueFunction = [this] (double v) { return speedText ((int) v); };
        speed.onValueChange = [this] { gesture.speed = (int) speed.getValue(); changed(); };
        speed.setTooltip ("EN MOUVEMENT : de lent à rapide. Calé sur le tempo (le mouvement tombe juste sur les temps)."_fr);
        addChildComponent (speed);
        for (int t = 0; t < Gesture::numTriggers; ++t)
            triggerBox.addItem ("SUR " + utf8 (triggerName (t)), t + 1);
        triggerBox.setTooltip ("Ce qui fait réagir le geste : KICK, BASSES (les grosses notes graves), CHARLEYS, ou le 1er temps de chaque "
                               "mesure."_fr);
        triggerBox.onChange = [this] { gesture.trigger = triggerBox.getSelectedId() - 1; changed(); };
        addChildComponent (triggerBox);
        forceBox.addItem ("PETIT CRAN", 1);
        forceBox.addItem ("GROS COUP", 2);
        forceBox.setTooltip ("PETIT CRAN : réaction discrète. GROS COUP : réaction franche (saut, grand pas de rotation...)."_fr);
        forceBox.onChange = [this] { gesture.strong = forceBox.getSelectedId() == 2; changed(); };
        addChildComponent (forceBox);
        styleButton (reverseButton);
        reverseButton.setClickingTogglesState (true);
        reverseButton.setTooltip ("Tourne dans l'autre sens"_fr);
        reverseButton.onClick = [this] { gesture.reverse = reverseButton.getToggleState(); changed(); };
        addChildComponent (reverseButton);
        styleLabel (hint, 10.0f);
        addAndMakeVisible (hint);
    }

    void setGesture (const Gesture& g, bool safety)
    {
        gesture = g;
        underSafety = safety;
        modeBox.setSelectedId (g.mode + 1, juce::dontSendNotification);
        value.setValue (g.value, juce::dontSendNotification);
        value.updateText();
        colourBox.setSelectedId (juce::roundToInt (g.value) + 1, juce::dontSendNotification);
        speed.setValue (g.speed, juce::dontSendNotification);
        speed.updateText();
        triggerBox.setSelectedId (g.trigger + 1, juce::dontSendNotification);
        forceBox.setSelectedId (g.strong ? 2 : 1, juce::dontSendNotification);
        reverseButton.setToggleState (g.reverse, juce::dontSendNotification);
        updateVisibility();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (0, 2);
        name.setBounds (r.removeFromLeft (118));
        modeBox.setBounds (r.removeFromLeft (150));
        r.removeFromLeft (6);
        auto v = r.removeFromLeft (190);
        value.setBounds (v);
        colourBox.setBounds (v);
        r.removeFromLeft (6);
        auto m = r.removeFromLeft (224);
        speed.setBounds (m);
        triggerBox.setBounds (m.removeFromLeft (122));
        m.removeFromLeft (4);
        forceBox.setBounds (m);
        r.removeFromLeft (6);
        reverseButton.setBounds (r.removeFromLeft (70));
        r.removeFromLeft (8);
        hint.setBounds (r);
    }

private:
    void changed()
    {
        updateVisibility();
        if (onChange)
            onChange (gesture);
    }

    void updateVisibility()
    {
        const bool moving = gesture.mode == Gesture::movingMode, music = gesture.mode == Gesture::musicMode;
        const bool colour = kind == gestureColour;
        value.setVisible (! colour);
        colourBox.setVisible (colour && ! moving && ! music);
        speed.setVisible (moving);
        triggerBox.setVisible (music);
        forceBox.setVisible (music && ! colour);
        reverseButton.setVisible (kind == gestureRotate && (moving || music));
        value.setEnabled (! (kind == gestureTiltLR || kind == gestureTiltUD || kind == gestureDraw) || ! moving);
        hint.setText (hintText(), juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, kind == gestureTiltUD && underSafety ? warn : colours::textDim);
    }

    juce::String valueText (double v) const
    {
        switch (kind)
        {
            case gestureSize: return juce::String (juce::roundToInt (v)) + " %";
            case gestureRotate: return "ANGLE " + juce::String (juce::roundToInt (v * 360.0)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));
            case gestureTiltLR:
            case gestureTiltUD: return v <= 0.001 ? juce::String ("À PLAT"_fr) : "PENCHÉ "_fr + juce::String (juce::roundToInt (v * 127.0));
            case gestureX: return v < 0.45 ? "À GAUCHE "_fr + juce::String (juce::roundToInt ((0.5 - v) * 200.0)) + " %"
                                  : v > 0.55 ? "À DROITE "_fr + juce::String (juce::roundToInt ((v - 0.5) * 200.0)) + " %"
                                             : juce::String ("AU CENTRE");
            case gestureY: return v < 0.45 ? "PLUS BAS "_fr + juce::String (juce::roundToInt ((0.5 - v) * 200.0)) + " %"
                                  : v > 0.55 ? "PLUS HAUT "_fr + juce::String (juce::roundToInt ((v - 0.5) * 200.0)) + " %"
                                             : juce::String ("AU CENTRE");
            case gestureDraw: return v <= 0.001 ? juce::String ("MOTIF COMPLET") : "SE CONSTRUIT " + juce::String (juce::roundToInt (v * 100.0)) + " %";
            case gestureDots: return v <= 0.001 ? juce::String ("TRAITS") : "POINTS " + juce::String (juce::roundToInt (v * 100.0)) + " %";
            default: return juce::String (v, 2);
        }
    }

    juce::String speedText (int s) const
    {
        // Rotation, taille, position, pointillés, couleur : calés sur le tempo ; bascules 3D et dessin : vitesse du laser
        if (kind == gestureTiltLR || kind == gestureTiltUD || kind == gestureDraw)
        {
            static const char* t[] = { "TRÈS LENT", "LENT", "MOYEN", "RAPIDE", "TRÈS RAPIDE" };
            return "VITESSE : "_fr + utf8 (t[juce::jlimit (0, 4, s)]);
        }
        const int beats = (int) gesturePeriod (s);
        const juce::String unit = kind == gestureRotate ? "1 TOUR / " : kind == gestureColour ? "CHANGE / " : "1 ALLER-RETOUR / ";
        return unit + (beats >= 4 ? juce::String (beats / 4) + (beats >= 8 ? " MESURES" : " MESURE") : juce::String (beats) + (beats > 1 ? " TEMPS" : " TEMPS"));
    }

    juce::String valueTooltip() const
    {
        switch (kind)
        {
            case gestureSize: return "Taille du motif (100 % = la taille égalisée de tous les motifs ; la TAILLE % de la ligne LASER s'y ajoute). "
                                     "EN MOUVEMENT : il respire (grandit et rétrécit)."_fr;
            case gestureRotate: return "Angle de départ. EN MOUVEMENT : tourne à plat, un tour calé sur le tempo. SUR LA MUSIQUE : un cran "
                                       "à chaque coup (petit = 1/16 de tour, gros = 1/4)."_fr;
            case gestureTiltLR: return "Le motif pivote en 3D vers la gauche / la droite. EN MOUVEMENT : rotation 3D du laser."_fr;
            case gestureTiltUD: return "Le motif pivote en 3D vers le haut / le bas. Coupé automatiquement quand la SÉCURITÉ Y du laser "
                                       "est réglée (il passerait à hauteur des yeux)."_fr;
            case gestureX: return "Position gauche / droite. EN MOUVEMENT : va-et-vient. SUR LA MUSIQUE : saute d'un côté à l'autre."_fr;
            case gestureY: return "Position haut / bas, toujours bornée par la SÉCURITÉ Y du laser (Y MIN / Y MAX)."_fr;
            case gestureDraw: return "0 : motif complet. Plus haut : le motif se construit trait par trait. EN MOUVEMENT : il se dessine "
                                     "puis s'efface. SUR LA MUSIQUE : complet au coup, puis se reconstruit."_fr;
            case gestureDots: return "0 : traits lisses. Plus haut : scintillement puis nuage de points. EN MOUVEMENT : alterne traits / "
                                     "points. SUR LA MUSIQUE : scintille au coup."_fr;
            default: return {};
        }
    }

    juce::String hintText() const
    {
        const bool moving = gesture.mode == Gesture::movingMode, music = gesture.mode == Gesture::musicMode;
        if (kind == gestureTiltUD && underSafety)
            return "COUPÉ (SÉCURITÉ Y)"_fr;
        if (kind == gestureY)
            return "BORNÉ PAR LA SÉCURITÉ Y"_fr;
        if (kind == gestureColour && moving)
            return "COULEURS DU THÈME"_fr;
        if (kind == gestureSize && moving)
            return "RESPIRE";
        if (music)
            return juce::String ("RÉAGIT AU "_fr) + utf8 (triggerName (gesture.trigger));
        return {};
    }

    const int kind;
    Gesture gesture;
    bool underSafety = false;
    juce::Label name, hint;
    juce::ComboBox modeBox, colourBox, triggerBox, forceBox;
    juce::Slider value { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, speed { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::TextButton reverseButton { "AUTRE SENS" };
};

//==============================================================================
/** Liste simple (figures ou chorés perso) : nom + détail. */
class NameList : public juce::ListBoxModel
{
public:
    std::function<int()> count;
    std::function<juce::String (int)> nameOf, detailOf;
    std::function<void (int)> picked;

    int getNumRows() override { return count ? count() : 0; }
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected) override
    {
        if (isSelected)
            g.fillAll (colours::accentDim);
        g.setFont (monoFont (11.0f, true));
        g.setColour (colours::text);
        g.drawText (nameOf ? nameOf (row) : juce::String(), 8, 0, width - 16, height / 2 + 4, juce::Justification::bottomLeft, true);
        g.setFont (monoFont (9.0f, false));
        g.setColour (colours::textDim);
        g.drawText (detailOf ? detailOf (row) : juce::String(), 8, height / 2 + 2, width - 16, height / 2 - 2, juce::Justification::topLeft, true);
    }
    void selectedRowsChanged (int row) override
    {
        if (picked)
            picked (row);
    }
};

//==============================================================================
/** Onglet FIGURES : mes figures, le motif (vignettes), les gestes. */
class FiguresTab : public juce::Component
{
public:
    std::function<void()> previewChanged;

    explicit FiguresTab (LaserEditorHost& h) : host (h)
    {
        styleLabel (listLabel, 12.0f, colours::text);
        listLabel.setText ("MES FIGURES", juce::dontSendNotification);
        addAndMakeVisible (listLabel);
        model.count = [this] { return (int) host.laserRig().laserFigures.size(); };
        model.nameOf = [this] (int r) { return r < model.count() ? host.laserRig().laserFigures[(size_t) r].name : juce::String(); };
        model.detailOf = [this] (int r)
        {
            if (r >= model.count())
                return juce::String();
            const auto& f = host.laserRig().laserFigures[(size_t) r];
            const auto used = usedBy (host.laserRig(), LaserLook::customFigureBase + f.id);
            return "MOTIF " + juce::String (f.motif + 1) + (used.isNotEmpty() ? "  -  " + used : juce::String());
        };
        model.picked = [this] (int r)
        {
            if (r >= 0 && r < model.count())
                select (host.laserRig().laserFigures[(size_t) r].id);
        };
        list.setModel (&model);
        list.setRowHeight (34);
        list.setColour (juce::ListBox::backgroundColourId, colours::background);
        list.setColour (juce::ListBox::outlineColourId, colours::outline);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);

        for (auto* b : { &newButton, &duplicateButton, &deleteButton, &exportButton, &importButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        newButton.setTooltip ("Nouvelle figure : un motif, rien ne bouge. Choisis le motif dans les vignettes, puis les gestes."_fr);
        duplicateButton.setTooltip ("Copie de la figure choisie, pour en faire une variante"_fr);
        deleteButton.setTooltip ("Supprime la figure (les looks qui la jouaient passent à la CHORÉ ÉQUILIBRÉE, les chorés la perdent)"_fr);
        exportButton.setTooltip ("Enregistre la figure dans un fichier .prismfig (pour la garder ou la donner)"_fr);
        importButton.setTooltip ("Ajoute les figures d'un fichier .prismfig"_fr);
        newButton.onClick = [this] { addFigure (nullptr); };
        duplicateButton.onClick = [this]
        {
            if (const auto* f = current())
            {
                const auto copy = *f;
                addFigure (&copy);
            }
        };
        deleteButton.onClick = [this] { deleteFigure(); };
        exportButton.onClick = [this] { exportFigure(); };
        importButton.onClick = [this] { importFigures(); };

        styleLabel (nameLabel);
        nameLabel.setText ("NOM", juce::dontSendNotification);
        addAndMakeVisible (nameLabel);
        styleEditor (nameBox);
        nameBox.setTooltip ("Nom de la figure (ex. HEXAGONE QUI COGNE) : c'est lui qu'on retrouve dans la ligne LASER et les chorés"_fr);
        nameBox.onTextChange = [this]
        {
            if (auto* f = editable())
            {
                f->name = nameBox.getText().trim().isEmpty() ? juce::String ("SANS NOM") : nameBox.getText().trim().toUpperCase();
                list.repaintRow (list.getSelectedRow());
                host.laserRigChanged();
            }
        };
        addAndMakeVisible (nameBox);
        styleLabel (motifLabel, 11.0f, colours::text);
        addAndMakeVisible (motifLabel);
        styleLabel (gridHelp, 10.0f);
        gridHelp.setText ("1. LE MOTIF : CLIC SUR UNE VIGNETTE (AFFICHÉ TOUT DE SUITE SUR LE LASER AVEC L'APERÇU)"_fr, juce::dontSendNotification);
        addAndMakeVisible (gridHelp);
        grid.onPick = [this] (int m)
        {
            if (auto* f = editable())
            {
                f->motif = m;
                grid.setSelected (m);
                refreshMotifLabel();
                list.repaintRow (list.getSelectedRow());
                changed();
            }
        };
        addAndMakeVisible (grid);
        styleLabel (gestureHelp, 10.0f);
        gestureHelp.setText ("2. LE MOUVEMENT : CHAQUE GESTE FIXE, EN MOUVEMENT (CALÉ SUR LE TEMPO) OU SUR LA MUSIQUE"_fr, juce::dontSendNotification);
        addAndMakeVisible (gestureHelp);
        for (int k = 0; k < numGestures; ++k)
        {
            auto* row = rows.add (new GestureRow (k));
            row->onChange = [this, k] (const Gesture& g)
            {
                if (auto* f = editable())
                {
                    f->gestures[(size_t) k] = g;
                    changed();
                }
            };
            addAndMakeVisible (row);
        }
        styleLabel (emptyLabel, 13.0f, colours::text);
        emptyLabel.setJustificationType (juce::Justification::centred);
        emptyLabel.setText ("PAS ENCORE DE FIGURE : CLIQUE SUR NOUVELLE"_fr, juce::dontSendNotification);
        addChildComponent (emptyLabel);
        refreshList();
    }

    /** Figure éditée (copie pour l'aperçu), nullptr si aucune. */
    const CustomFigure* current() const { return host.laserRig().findFigure (selectedId); }

    void select (int id)
    {
        selectedId = id;
        const auto& figs = host.laserRig().laserFigures;
        for (int i = 0; i < (int) figs.size(); ++i)
            if (figs[(size_t) i].id == id && list.getSelectedRow() != i)
                list.selectRow (i, false, true);
        refreshEditor();
        if (previewChanged)
            previewChanged();
    }

    void refreshList()
    {
        list.updateContent();
        list.repaint();
        if (current() == nullptr)
            selectedId = host.laserRig().laserFigures.empty() ? 0 : host.laserRig().laserFigures.front().id;
        select (selectedId);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto left = r.removeFromLeft (230);
        listLabel.setBounds (left.removeFromTop (22));
        auto b2 = left.removeFromBottom (28);
        left.removeFromBottom (4);
        auto b1 = left.removeFromBottom (28);
        left.removeFromBottom (6);
        list.setBounds (left);
        const int w3 = (b1.getWidth() - 8) / 3;
        newButton.setBounds (b1.removeFromLeft (w3));
        b1.removeFromLeft (4);
        duplicateButton.setBounds (b1.removeFromLeft (w3));
        b1.removeFromLeft (4);
        deleteButton.setBounds (b1);
        exportButton.setBounds (b2.removeFromLeft ((b2.getWidth() - 4) / 2));
        b2.removeFromLeft (4);
        importButton.setBounds (b2);

        r.removeFromLeft (12);
        emptyLabel.setBounds (r);
        auto top = r.removeFromTop (28);
        nameLabel.setBounds (top.removeFromLeft (40));
        nameBox.setBounds (top.removeFromLeft (300));
        top.removeFromLeft (12);
        motifLabel.setBounds (top);
        r.removeFromTop (4);
        gridHelp.setBounds (r.removeFromTop (16));
        // Les gestes gardent leur hauteur ; les vignettes prennent le reste (proportions de la vidéo, 1,875)
        const int rowH = 27;
        const int gesturesH = 16 + rowH * numGestures;
        const int gridH = juce::jlimit (120, (int) ((float) (r.getWidth() - 24) / 16.0f / 1.875f * 8.0f), r.getHeight() - gesturesH - 8);
        grid.setBounds (r.removeFromTop (gridH).withWidth (juce::jmin (r.getWidth(), 24 + juce::roundToInt ((float) gridH / 8.0f * 1.875f * 16.0f))));
        r.removeFromTop (6);
        gestureHelp.setBounds (r.removeFromTop (16));
        for (auto* row : rows)
            row->setBounds (r.removeFromTop (rowH));
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

private:
    CustomFigure* editable()
    {
        for (auto& f : host.laserRig().laserFigures)
            if (f.id == selectedId)
                return &f;
        return nullptr;
    }

    bool anySafety() const
    {
        const auto& rig = host.laserRig();
        for (const auto& fx : rig.fixtures)
            if (const auto* p = rig.findProfile (fx.profile); p != nullptr && p->kind == Kind::laser && (fx.tiltMin > 0.001f || fx.tiltMax < 0.999f))
                return true;
        return false;
    }

    void refreshEditor()
    {
        const auto* f = current();
        const bool has = f != nullptr;
        for (juce::Component* c : { (juce::Component*) &nameLabel, (juce::Component*) &nameBox, (juce::Component*) &motifLabel,
                                    (juce::Component*) &gridHelp, (juce::Component*) &grid, (juce::Component*) &gestureHelp })
            c->setVisible (has);
        for (auto* row : rows)
            row->setVisible (has);
        emptyLabel.setVisible (! has);
        duplicateButton.setEnabled (has);
        deleteButton.setEnabled (has);
        exportButton.setEnabled (has);
        if (! has)
            return;
        nameBox.setText (f->name, juce::dontSendNotification);
        grid.setSelected (f->motif);
        refreshMotifLabel();
        const bool safety = anySafety();
        for (int k = 0; k < numGestures; ++k)
            rows[k]->setGesture (f->gestures[(size_t) k], safety);
    }

    void refreshMotifLabel()
    {
        if (const auto* f = current())
        {
            const juce::String fam = juce::String (f->motif / 16 + 1), mot = juce::String (f->motif % 16 + 1);
            motifLabel.setText ("MOTIF " + juce::String (f->motif + 1) + "  (FAMILLE " + fam + ", MOTIF " + mot + " : CANAL 2 = "
                                    + juce::String (f->motif / 16 * 32 + 16) + ", CANAL 3 = " + juce::String (f->motif % 16 * 16 + 8) + ")",
                                juce::dontSendNotification);
        }
    }

    void changed()
    {
        host.laserRigChanged();
        if (previewChanged)
            previewChanged();
    }

    void addFigure (const CustomFigure* from)
    {
        auto& rig = host.laserRig();
        if ((int) rig.laserFigures.size() >= 200)
            return;
        CustomFigure f = from != nullptr ? *from : CustomFigure();
        f.id = rig.newFigureId();
        f.name = uniqueName (rig.laserFigures, from != nullptr ? from->name : juce::String ("MA FIGURE"));
        rig.laserFigures.push_back (f);
        host.laserRigChanged();
        list.updateContent();
        select (f.id);
        nameBox.grabKeyboardFocus();
        nameBox.selectAll();
    }

    void deleteFigure()
    {
        const auto* f = current();
        if (f == nullptr)
            return;
        const int id = f->id;
        const auto used = usedBy (host.laserRig(), LaserLook::customFigureBase + id);
        const auto text = "Supprimer la figure « "_fr + f->name + " » ?"_fr
                          + (used.isNotEmpty() ? "\nElle est jouée par : "_fr + used + " (ils passeront à la CHORÉ ÉQUILIBRÉE)."_fr : juce::String());
        auto safe = juce::Component::SafePointer<FiguresTab> (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Supprimer la figure", text, "SUPPRIMER", "ANNULER", this,
                                            juce::ModalCallbackFunction::create ([safe, id] (int result)
                                            {
                                                if (safe == nullptr || result == 0)
                                                    return;
                                                safe->host.laserRig().forgetFigure (id);
                                                safe->host.laserRigChanged();
                                                safe->selectedId = 0;
                                                safe->refreshList();
                                            }));
    }

    void exportFigure()
    {
        const auto* f = current();
        if (f == nullptr)
            return;
        const auto fig = *f;
        chooser = std::make_unique<juce::FileChooser> ("Enregistrer la figure",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                           .getChildFile (juce::File::createLegalFileName (fig.name) + ".prismfig"),
                                                       "*.prismfig");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [fig] (const juce::FileChooser& fc)
                              {
                                  auto file = fc.getResult();
                                  if (file == juce::File())
                                      return;
                                  if (! file.hasFileExtension ("prismfig"))
                                      file = file.withFileExtension ("prismfig");
                                  juce::ValueTree t ("PRISMFIGURES");
                                  t.appendChild (figureToTree (fig), nullptr);
                                  if (auto xml = t.createXml())
                                      xml->writeTo (file);
                              });
    }

    void importFigures()
    {
        auto safe = juce::Component::SafePointer<FiguresTab> (this);
        chooser = std::make_unique<juce::FileChooser> ("Ajouter des figures", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                       "*.prismfig");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || fc.getResult() == juce::File())
                                      return;
                                  safe->importFrom (fc.getResult());
                              });
    }

    void importFrom (const juce::File& file)
    {
        auto& rig = host.laserRig();
        int lastId = 0, count = 0;
        if (auto xml = juce::XmlDocument::parse (file))
        {
            const auto t = juce::ValueTree::fromXml (*xml);
            for (const auto& child : t)
            {
                CustomFigure f;
                if ((int) rig.laserFigures.size() < 200 && figureFromTree (child, f))
                {
                    f.id = rig.newFigureId();
                    f.name = uniqueName (rig.laserFigures, f.name);
                    rig.laserFigures.push_back (f);
                    lastId = f.id;
                    ++count;
                }
            }
        }
        if (count == 0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Ajouter des figures",
                                                    "Aucune figure dans ce fichier."_fr, "OK", this);
            return;
        }
        host.laserRigChanged();
        list.updateContent();
        select (lastId);
    }

    LaserEditorHost& host;
    int selectedId = 0;
    NameList model;
    juce::ListBox list;
    juce::Label listLabel, nameLabel, motifLabel, gridHelp, gestureHelp, emptyLabel;
    juce::TextButton newButton { "NOUVELLE" }, duplicateButton { "DUPLIQUER" }, deleteButton { "SUPPRIMER" }, exportButton { "EXPORTER..." },
        importButton { "IMPORTER..." };
    juce::TextEditor nameBox;
    MotifGrid grid;
    juce::OwnedArray<GestureRow> rows;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
/** Une case de la choré : les figures cochées, la cadence, la couleur, la réaction au kick, ESSAYER. */
class ChoreColumn : public juce::Component, private juce::ListBoxModel
{
public:
    std::function<void (const ChoreMoment&)> onChange;
    std::function<void()> onTry;

    ChoreColumn (LaserEditorHost& h, int c) : host (h), choreCase (c)
    {
        styleLabel (title, 13.0f, colours::highlight);
        title.setText (utf8 (choreCaseName (c)), juce::dontSendNotification);
        title.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (title);
        static const char* descriptions[] = { "ÇA JOUE DOUCEMENT (AMBIANCE CALME)", "ÇA JOUE, LE KICK TAPE", "BREAK AVEC ROULEMENTS : LE DROP ARRIVE",
                                              "LES 8 MESURES APRÈS LE DROP", "PLUS DE KICK, RIEN NE MONTE" };
        styleLabel (description, 9.0f);
        description.setText (utf8 (descriptions[c]), juce::dontSendNotification);
        description.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (description);
        list.setModel (this);
        list.setRowHeight (20);
        list.setColour (juce::ListBox::backgroundColourId, colours::background);
        list.setColour (juce::ListBox::outlineColourId, colours::outline);
        list.setOutlineThickness (1);
        list.setTooltip ("Clic : cocher / décocher. Prism change de figure parmi celles qui sont cochées. Aucune cochée : laser éteint "
                         "dans ce moment."_fr);
        addAndMakeVisible (list);
        static const int everyBeats[] = { 1, 2, 4, 8, 16, 32 };
        static const char* everyNames[] = { "1 TEMPS", "2 TEMPS", "1 MESURE", "2 MESURES", "4 MESURES", "8 MESURES" };
        for (int i = 0; i < 6; ++i)
            everyBox.addItem ("CHANGE : "_fr + everyNames[i], everyBeats[i]);
        everyBox.setTooltip ("Une nouvelle figure toutes les ... (calé sur le tempo)"_fr);
        everyBox.onChange = [this] { moment.every = everyBox.getSelectedId(); changed(); };
        addAndMakeVisible (everyBox);
        for (int i = 0; i < ChoreMoment::numColourChoices; ++i)
            colourBox.addItem (utf8 (choreColourName (i)), i + 1);
        colourBox.setTooltip ("COULEUR DES FIGURES : chaque figure garde la sienne (thème du look). Sinon, la même pour toutes. "
                              "CHANGE À CHAQUE TEMPS / MESURE : les couleurs du thème défilent. Une couleur fixe sur la ligne LASER "
                              "passe avant."_fr);
        colourBox.onChange = [this] { moment.colour = colourBox.getSelectedId() - 1; changed(); };
        addAndMakeVisible (colourBox);
        for (int i = 0; i < ChoreMoment::numKicks; ++i)
            kickBox.addItem (utf8 (choreKickName (i)), i + 1);
        kickBox.setTooltip ("Réaction au kick, en plus des gestes des figures. FIGURE SUIVANTE : une figure par kick (rapide !)."_fr);
        kickBox.onChange = [this] { moment.kick = kickBox.getSelectedId() - 1; changed(); };
        addAndMakeVisible (kickBox);
        styleButton (speedUpButton);
        speedUpButton.setClickingTogglesState (true);
        speedUpButton.setTooltip ("De plus en plus vite : cadence / 2 après 4 mesures de montée, / 4 après 6"_fr);
        speedUpButton.onClick = [this] { moment.speedUp = speedUpButton.getToggleState(); changed(); };
        if (c == caseRise)
            addAndMakeVisible (speedUpButton);
        styleButton (tryButton);
        tryButton.setTooltip ("Joue ce moment sur le laser (aperçu), même sans musique"_fr);
        tryButton.onClick = [this]
        {
            if (onTry)
                onTry();
        };
        addAndMakeVisible (tryButton);
    }

    void setMoment (const ChoreMoment& m)
    {
        moment = m;
        rebuildEntries();
        everyBox.setSelectedId (m.every, juce::dontSendNotification);
        if (everyBox.getSelectedId() == 0)
            everyBox.setSelectedId (8, juce::dontSendNotification);
        colourBox.setSelectedId (m.colour + 1, juce::dontSendNotification);
        kickBox.setSelectedId (m.kick + 1, juce::dontSendNotification);
        speedUpButton.setToggleState (m.speedUp, juce::dontSendNotification);
        list.updateContent();
        list.repaint();
    }

    void setTrying (bool on) { tryButton.setToggleState (on, juce::dontSendNotification); }

    void resized() override
    {
        auto r = getLocalBounds();
        title.setBounds (r.removeFromTop (20));
        description.setBounds (r.removeFromTop (24));
        tryButton.setBounds (r.removeFromBottom (26));
        r.removeFromBottom (6);
        // ACCÉLÈRE (MONTÉE seulement) : la place est gardée partout, les listes restent alignées
        speedUpButton.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (3);
        kickBox.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (3);
        colourBox.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (3);
        everyBox.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (6);
        list.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        if (tryButton.getToggleState())
        {
            g.setColour (colours::accent.withAlpha (0.5f));
            g.drawRect (getLocalBounds(), 2);
        }
    }

private:
    // Lignes : titres (ref = 0) et figures (ref = LaserLook::figure)
    struct Entry
    {
        int ref = 0;
        juce::String text;
    };

    void rebuildEntries()
    {
        entries.clear();
        const auto& rig = host.laserRig();
        if (! rig.laserFigures.empty())
        {
            entries.push_back ({ 0, "MES FIGURES" });
            for (const auto& f : rig.laserFigures)
                entries.push_back ({ LaserLook::customFigureBase + f.id, f.name });
        }
        // Figures intégrées : celles du moment d'abord
        static const int natural[] = { momentCalm, momentGroove, momentRise, momentDrop, momentCalm };
        static const char* sections[] = { "CALMES", "GROOVE", "MONTÉE", "DROP", "RIGOLOS" };
        int order[numMoments] = { natural[choreCase] };
        for (int m = 0, n = 1; m < numMoments; ++m)
            if (m != natural[choreCase])
                order[n++] = m;
        for (int m : order)
        {
            entries.push_back ({ 0, "PRISM : "_fr + utf8 (sections[m]) });
            for (int k = 0; k < numLaserFigures; ++k)
                if (laserFigures[k].moment == m)
                    entries.push_back ({ k + 1, utf8 (laserFigures[k].name) + (laserFigures[k].unsafeY ? " (!)" : "") });
        }
        // Une figure cochée qui a disparu reste visible (on peut la décocher)
        for (int ref : moment.figures)
            if (std::none_of (entries.begin(), entries.end(), [ref] (const Entry& e) { return e.ref == ref; }))
                entries.push_back ({ ref, "? (SUPPRIMÉE)"_fr });
    }

    bool checked (int ref) const { return std::find (moment.figures.begin(), moment.figures.end(), ref) != moment.figures.end(); }

    int getNumRows() override { return (int) entries.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
    {
        if (row < 0 || row >= (int) entries.size())
            return;
        const auto& e = entries[(size_t) row];
        if (e.ref == 0)
        {
            g.setColour (colours::panelLight);
            g.fillRect (0, 0, width, height);
            g.setFont (monoFont (9.5f, true));
            g.setColour (colours::accentBright);
            g.drawText (e.text, 6, 0, width - 8, height, juce::Justification::centredLeft, true);
            return;
        }
        const bool on = checked (e.ref);
        const auto box = juce::Rectangle<float> (5.0f, (float) height * 0.5f - 6.0f, 12.0f, 12.0f);
        g.setColour (on ? colours::accent : colours::outlineStrong);
        if (on)
            g.fillRoundedRectangle (box, 2.0f);
        else
            g.drawRoundedRectangle (box, 2.0f, 1.2f);
        if (on)
        {
            g.setColour (colours::highlight);
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 2.5f, box.getCentreY());
            tick.lineTo (box.getX() + 5.0f, box.getBottom() - 3.0f);
            tick.lineTo (box.getRight() - 2.5f, box.getY() + 3.0f);
            g.strokePath (tick, juce::PathStrokeType (1.6f));
        }
        g.setFont (monoFont (10.0f, on));
        g.setColour (on ? colours::highlight : colours::text.withAlpha (0.75f));
        g.drawText (e.text, 22, 0, width - 24, height, juce::Justification::centredLeft, true);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (row < 0 || row >= (int) entries.size() || entries[(size_t) row].ref == 0)
            return;
        const int ref = entries[(size_t) row].ref;
        if (checked (ref))
            moment.figures.erase (std::remove (moment.figures.begin(), moment.figures.end(), ref), moment.figures.end());
        else if (moment.figures.size() < 64)
            moment.figures.push_back (ref);
        list.repaintRow (row);
        changed();
    }

    void changed()
    {
        if (onChange)
            onChange (moment);
    }

    LaserEditorHost& host;
    const int choreCase;
    ChoreMoment moment;
    std::vector<Entry> entries;
    juce::Label title, description;
    juce::ListBox list;
    juce::ComboBox everyBox, colourBox, kickBox;
    juce::TextButton speedUpButton { "ACCÉLÈRE"_fr }, tryButton { "ESSAYER" };
};

/** Choré de départ : comme la CHORÉ ÉQUILIBRÉE (figures de Prism du moment, cadence, grossit sur le kick au groove et au drop). */
CustomChore starterChore()
{
    CustomChore c;
    static const int natural[] = { momentCalm, momentGroove, momentRise, momentDrop, momentCalm };
    static const int every[] = { 16, 8, 4, 2, 16 };
    for (int k = 0; k < numChoreCases; ++k)
    {
        auto& m = c.moments[(size_t) k];
        for (int f = 0; f < numLaserFigures; ++f)
            if (laserFigures[f].moment == natural[k] && ! laserFigures[f].unsafeY
                && (laserFigures[f].chores == 0 || (laserFigures[f].chores & choreBitBalanced) != 0))
                m.figures.push_back (f + 1);
        m.every = every[k];
        m.speedUp = k == caseRise;
        m.kick = k == caseGroove || k == caseDrop ? ChoreMoment::kickGrow : ChoreMoment::kickNone;
    }
    return c;
}

//==============================================================================
/** Onglet CHORÉS : mes chorés, et pour chacune les 5 moments de la musique. */
class ChoresTab : public juce::Component
{
public:
    std::function<void()> previewChanged;
    int tryCase = caseGroove;

    explicit ChoresTab (LaserEditorHost& h) : host (h)
    {
        styleLabel (listLabel, 12.0f, colours::text);
        listLabel.setText ("MES CHORÉS"_fr, juce::dontSendNotification);
        addAndMakeVisible (listLabel);
        model.count = [this] { return (int) host.laserRig().laserChores.size(); };
        model.nameOf = [this] (int r) { return r < model.count() ? host.laserRig().laserChores[(size_t) r].name : juce::String(); };
        model.detailOf = [this] (int r)
        {
            if (r >= model.count())
                return juce::String();
            const auto used = usedBy (host.laserRig(), -(LaserLook::customChoreBase + host.laserRig().laserChores[(size_t) r].id));
            return used.isNotEmpty() ? "JOUÉE : "_fr + used : juce::String ("PAS ENCORE UTILISÉE"_fr);
        };
        model.picked = [this] (int r)
        {
            if (r >= 0 && r < model.count())
                select (host.laserRig().laserChores[(size_t) r].id);
        };
        list.setModel (&model);
        list.setRowHeight (34);
        list.setColour (juce::ListBox::backgroundColourId, colours::background);
        list.setColour (juce::ListBox::outlineColourId, colours::outline);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);
        for (auto* b : { &newButton, &duplicateButton, &deleteButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        newButton.setTooltip ("Nouvelle choré, préremplie comme la CHORÉ ÉQUILIBRÉE : coche / décoche ensuite les figures de chaque moment"_fr);
        duplicateButton.setTooltip ("Copie de la choré choisie, pour en faire une variante"_fr);
        deleteButton.setTooltip ("Supprime la choré (les looks qui la jouaient passent à la CHORÉ ÉQUILIBRÉE)"_fr);
        newButton.onClick = [this] { addChore (nullptr); };
        duplicateButton.onClick = [this]
        {
            if (const auto* c = current())
            {
                const auto copy = *c;
                addChore (&copy);
            }
        };
        deleteButton.onClick = [this] { deleteChore(); };
        styleLabel (nameLabel);
        nameLabel.setText ("NOM", juce::dontSendNotification);
        addAndMakeVisible (nameLabel);
        styleEditor (nameBox);
        nameBox.onTextChange = [this]
        {
            if (auto* c = editable())
            {
                c->name = nameBox.getText().trim().isEmpty() ? juce::String ("SANS NOM") : nameBox.getText().trim().toUpperCase();
                list.repaintRow (list.getSelectedRow());
                host.laserRigChanged();
            }
        };
        addAndMakeVisible (nameBox);
        styleLabel (help, 10.0f);
        help.setText ("POUR CHAQUE MOMENT : LES FIGURES À JOUER, LEUR CADENCE, LA COULEUR, LA RÉACTION AU KICK. ON LA CHOISIT ENSUITE "
                      "DANS LA LIGNE LASER (MES CHORÉS), OU AVEC UTILISER."_fr,
                      juce::dontSendNotification);
        addAndMakeVisible (help);
        for (int k = 0; k < numChoreCases; ++k)
        {
            auto* col = columns.add (new ChoreColumn (host, k));
            col->onChange = [this, k] (const ChoreMoment& m)
            {
                if (auto* c = editable())
                {
                    c->moments[(size_t) k] = m;
                    host.laserRigChanged();
                    setTry (k);
                }
            };
            col->onTry = [this, k] { setTry (k); };
            addAndMakeVisible (col);
        }
        styleLabel (emptyLabel, 13.0f, colours::text);
        emptyLabel.setJustificationType (juce::Justification::centred);
        emptyLabel.setText ("PAS ENCORE DE CHORÉ : CLIQUE SUR NOUVELLE"_fr, juce::dontSendNotification);
        addChildComponent (emptyLabel);
        refreshList();
    }

    const CustomChore* current() const { return host.laserRig().findChore (selectedId); }

    void select (int id)
    {
        selectedId = id;
        const auto& chores = host.laserRig().laserChores;
        for (int i = 0; i < (int) chores.size(); ++i)
            if (chores[(size_t) i].id == id && list.getSelectedRow() != i)
                list.selectRow (i, false, true);
        refreshEditor();
        if (previewChanged)
            previewChanged();
    }

    void refreshList()
    {
        list.updateContent();
        list.repaint();
        if (current() == nullptr)
            selectedId = host.laserRig().laserChores.empty() ? 0 : host.laserRig().laserChores.front().id;
        select (selectedId);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto left = r.removeFromLeft (230);
        listLabel.setBounds (left.removeFromTop (22));
        auto b1 = left.removeFromBottom (28);
        left.removeFromBottom (6);
        list.setBounds (left);
        const int w3 = (b1.getWidth() - 8) / 3;
        newButton.setBounds (b1.removeFromLeft (w3));
        b1.removeFromLeft (4);
        duplicateButton.setBounds (b1.removeFromLeft (w3));
        b1.removeFromLeft (4);
        deleteButton.setBounds (b1);

        r.removeFromLeft (12);
        emptyLabel.setBounds (r);
        auto top = r.removeFromTop (28);
        nameLabel.setBounds (top.removeFromLeft (40));
        nameBox.setBounds (top.removeFromLeft (300));
        r.removeFromTop (2);
        help.setBounds (r.removeFromTop (28));
        r.removeFromTop (4);
        const int gap = 8, w = (r.getWidth() - gap * (numChoreCases - 1)) / numChoreCases;
        for (auto* col : columns)
        {
            col->setBounds (r.removeFromLeft (w));
            r.removeFromLeft (gap);
        }
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

private:
    CustomChore* editable()
    {
        for (auto& c : host.laserRig().laserChores)
            if (c.id == selectedId)
                return &c;
        return nullptr;
    }

    void setTry (int k)
    {
        tryCase = k;
        for (int i = 0; i < columns.size(); ++i)
        {
            columns[i]->setTrying (i == k);
            columns[i]->repaint();
        }
        if (previewChanged)
            previewChanged();
    }

    void refreshEditor()
    {
        const auto* c = current();
        const bool has = c != nullptr;
        for (juce::Component* x : { (juce::Component*) &nameLabel, (juce::Component*) &nameBox, (juce::Component*) &help })
            x->setVisible (has);
        for (auto* col : columns)
            col->setVisible (has);
        emptyLabel.setVisible (! has);
        duplicateButton.setEnabled (has);
        deleteButton.setEnabled (has);
        if (! has)
            return;
        nameBox.setText (c->name, juce::dontSendNotification);
        for (int k = 0; k < numChoreCases; ++k)
        {
            columns[k]->setMoment (c->moments[(size_t) k]);
            columns[k]->setTrying (k == tryCase);
        }
    }

    void addChore (const CustomChore* from)
    {
        auto& rig = host.laserRig();
        if ((int) rig.laserChores.size() >= 100)
            return;
        CustomChore c = from != nullptr ? *from : starterChore();
        c.id = rig.newChoreId();
        c.name = uniqueName (rig.laserChores, from != nullptr ? from->name : juce::String ("MA CHORÉ"_fr));
        rig.laserChores.push_back (c);
        host.laserRigChanged();
        list.updateContent();
        select (c.id);
        nameBox.grabKeyboardFocus();
        nameBox.selectAll();
    }

    void deleteChore()
    {
        const auto* c = current();
        if (c == nullptr)
            return;
        const int id = c->id;
        const auto used = usedBy (host.laserRig(), -(LaserLook::customChoreBase + id));
        const auto text = "Supprimer la choré « "_fr + c->name + " » ?"_fr
                          + (used.isNotEmpty() ? "\nElle est jouée par : "_fr + used + " (ils passeront à la CHORÉ ÉQUILIBRÉE)."_fr : juce::String());
        auto safe = juce::Component::SafePointer<ChoresTab> (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Supprimer la choré"_fr, text, "SUPPRIMER", "ANNULER", this,
                                            juce::ModalCallbackFunction::create ([safe, id] (int result)
                                            {
                                                if (safe == nullptr || result == 0)
                                                    return;
                                                safe->host.laserRig().forgetChore (id);
                                                safe->host.laserRigChanged();
                                                safe->selectedId = 0;
                                                safe->refreshList();
                                            }));
    }

    LaserEditorHost& host;
    int selectedId = 0;
    NameList model;
    juce::ListBox list;
    juce::Label listLabel, nameLabel, help, emptyLabel;
    juce::TextButton newButton { "NOUVELLE" }, duplicateButton { "DUPLIQUER" }, deleteButton { "SUPPRIMER" };
    juce::TextEditor nameBox;
    juce::OwnedArray<ChoreColumn> columns;
};

//==============================================================================
/** Contenu de la fenêtre : onglets FIGURES / CHORÉS, aperçu sur le laser, TESTER SUR UN DROP, UTILISER. */
class LaserEditorContent : public juce::Component, private juce::Timer
{
public:
    LaserEditorContent (LaserEditorHost& h, DmxOutput& o) : host (h), output (o), figures (h), chores (h)
    {
        for (auto* b : { &figuresButton, &choresButton, &previewButton, &dropButton, &useButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        figuresButton.setRadioGroupId (1);
        choresButton.setRadioGroupId (1);
        figuresButton.setClickingTogglesState (true);
        choresButton.setClickingTogglesState (true);
        figuresButton.onClick = [this] { showTab (LaserEditorWindow::figuresTab); };
        choresButton.onClick = [this] { showTab (LaserEditorWindow::choresTab); };
        previewButton.setClickingTogglesState (true);
        previewButton.setToggleState (true, juce::dontSendNotification);
        previewButton.setTooltip ("Le vrai laser joue la figure (ou le moment de la choré) en boucle, sur le tempo en cours. Sans musique, "
                                  "Prism joue un kick par temps pour montrer les réactions. Se coupe en fermant la fenêtre. BLACKOUT et "
                                  "pad LASER COUPÉ gagnent toujours ; la SÉCURITÉ Y aussi."_fr);
        previewButton.onClick = [this] { sendPreview(); };
        dropButton.setTooltip ("4 temps de montée (charleys qui s'accélèrent), puis le drop pendant 8 mesures : couleurs du début du drop, "
                               "kicks, et la case DROP de la choré"_fr);
        dropButton.onClick = [this]
        {
            ++dropTest;
            previewButton.setToggleState (true, juce::dontSendNotification);
            sendPreview();
        };
        useButton.onClick = [this]
        {
            if (const int ref = shownRef(); ref != 0)
            {
                host.useLaser (ref);
                figures.repaint();
                chores.repaint();
                refreshUse();
            }
        };
        styleLabel (status, 10.0f);
        addAndMakeVisible (status);
        figures.previewChanged = [this] { sendPreview(); refreshUse(); };
        chores.previewChanged = [this] { sendPreview(); refreshUse(); };
        addChildComponent (figures);
        addChildComponent (chores);
        seenVersion = host.laserRigVersion();
        showTab (LaserEditorWindow::figuresTab);
        setSize (1180, 620);
        startTimerHz (4);
    }

    ~LaserEditorContent() override { output.stopLaserPreview(); }

    void showTab (int tab, int id = 0)
    {
        tabShown = tab;
        figuresButton.setToggleState (tab == LaserEditorWindow::figuresTab, juce::dontSendNotification);
        choresButton.setToggleState (tab == LaserEditorWindow::choresTab, juce::dontSendNotification);
        figures.setVisible (tab == LaserEditorWindow::figuresTab);
        chores.setVisible (tab == LaserEditorWindow::choresTab);
        if (id > 0)
        {
            if (tab == LaserEditorWindow::figuresTab)
                figures.select (id);
            else
                chores.select (id);
        }
        sendPreview();
        refreshUse();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (38).reduced (8, 5);
        figuresButton.setBounds (top.removeFromLeft (120));
        top.removeFromLeft (4);
        choresButton.setBounds (top.removeFromLeft (120));
        top.removeFromLeft (16);
        useButton.setBounds (top.removeFromRight (200));
        top.removeFromRight (8);
        dropButton.setBounds (top.removeFromRight (170));
        top.removeFromRight (8);
        previewButton.setBounds (top.removeFromRight (190));
        top.removeFromRight (8);
        status.setBounds (top);
        figures.setBounds (r);
        chores.setBounds (r);
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::background); }

private:
    /** Référence (LaserLook::figure) de ce qui est montré : figure perso ou choré perso, 0 = rien. */
    int shownRef() const
    {
        if (tabShown == LaserEditorWindow::figuresTab)
            return figures.current() != nullptr ? LaserLook::customFigureBase + figures.current()->id : 0;
        return chores.current() != nullptr ? -(LaserLook::customChoreBase + chores.current()->id) : 0;
    }

    void refreshUse()
    {
        const int ref = shownRef();
        const auto target = host.laserUseTarget();
        const auto& rig = host.laserRig();
        const int look = target.startsWith ("LOOK") ? target.fromFirstOccurrenceOf (" ", false, false).getIntValue() : 0;
        const bool inUse = ref != 0 && rig.laserFor (look).figure == ref && (look == 0 || rig.lookLaser[(size_t) look - 1].own);
        useButton.setButtonText ((inUse ? "JOUÉE : "_fr : juce::String ("UTILISER : ")) + target);
        useButton.setEnabled (ref != 0 && ! inUse);
        useButton.setTooltip ("La ligne LASER de la page Lumières (le réglage choisi sur la ligne LYRES : général ou un look) joue cette "
                              "figure / choré"_fr);
    }

    void sendPreview()
    {
        Engine::LaserPreview p;
        if (previewButton.getToggleState())
        {
            if (tabShown == LaserEditorWindow::figuresTab && figures.current() != nullptr)
            {
                p.kind = Engine::LaserPreview::figureKind;
                p.figure = *figures.current();
            }
            else if (tabShown == LaserEditorWindow::choresTab && chores.current() != nullptr)
            {
                p.kind = Engine::LaserPreview::choreKind;
                p.chore = *chores.current();
                p.choreCase = chores.tryCase;
            }
        }
        p.dropTest = dropTest;
        dropButton.setEnabled (p.kind != Engine::LaserPreview::none);
        if (p.kind == Engine::LaserPreview::none)
            output.stopLaserPreview();
        else
            output.setLaserPreview (p);
        bool laser = false;
        for (const auto& fx : host.laserRig().fixtures)
            if (const auto* pr = host.laserRig().findProfile (fx.profile); pr != nullptr && pr->kind == Kind::laser)
                laser = true;
        status.setText (! laser ? juce::String ("AUCUN LASER DANS LES APPAREILS : L'APERÇU SE VOIT DANS LE SIMULATEUR SEULEMENT"_fr)
                        : p.kind == Engine::LaserPreview::none
                            ? (previewButton.getToggleState() ? juce::String ("APERÇU : CRÉE OU CHOISIS-EN UNE À GAUCHE"_fr)
                                                              : juce::String ("APERÇU COUPÉ : LE LASER SUIT LES LOOKS"_fr))
                        : p.kind == Engine::LaserPreview::figureKind ? juce::String ("LE LASER JOUE CETTE FIGURE (APERÇU)"_fr)
                                                                     : "LE LASER JOUE : "_fr + utf8 (choreCaseName (chores.tryCase)) + " (APERÇU)"_fr,
                        juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, p.kind != Engine::LaserPreview::none && laser ? warn : colours::textDim);
    }

    void timerCallback() override
    {
        // Réglage relu ailleurs (session rechargée) : les listes et l'aperçu suivent
        if (const int v = host.laserRigVersion(); v != seenVersion)
        {
            seenVersion = v;
            figures.refreshList();
            chores.refreshList();
        }
        refreshUse();
    }

    LaserEditorHost& host;
    DmxOutput& output;
    FiguresTab figures;
    ChoresTab chores;
    int tabShown = 0, dropTest = 0, seenVersion = 0;
    juce::TextButton figuresButton { "FIGURES" }, choresButton { "CHORÉS"_fr }, previewButton { "APERÇU SUR LE LASER"_fr },
        dropButton { "TESTER SUR UN DROP" }, useButton { "UTILISER" };
    juce::Label status;
};
} // namespace

//==============================================================================
LaserEditorWindow::LaserEditorWindow (LaserEditorHost& host, DmxOutput& output, std::function<void()> closed)
    : juce::DocumentWindow ("PRISM LIVE - Laser : figures et chorés"_fr, colours::panel, juce::DocumentWindow::allButtons),
      onClose (std::move (closed))
{
    setUsingNativeTitleBar (true);
    setContentOwned (new LaserEditorContent (host, output), true);
    setResizable (true, false);
    setResizeLimits (960, 560, 10000, 10000);
    // Portable 1536 × 864 à 125 % : la fenêtre tient dans l'écran
    auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                    ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt().reduced (10)
                    : juce::Rectangle<int> (0, 0, 1180, 620);
    centreWithSize (juce::jmin (getWidth(), area.getWidth()), juce::jmin (getHeight(), area.getHeight()));
}

LaserEditorWindow::~LaserEditorWindow() = default;

void LaserEditorWindow::showTab (int tab, int id)
{
    if (auto* c = dynamic_cast<LaserEditorContent*> (getContentComponent()))
        c->showTab (tab, id);
}

void LaserEditorWindow::closeButtonPressed()
{
    if (onClose)
        onClose();
}
} // namespace prism::lights
