#include "LightsWindow.h"
#include "LaserFigures.h"
#include "LaserEditors.h"

#include <ravie/ui/RavieLookAndFeel.h>

#include <algorithm>

namespace prism::lights
{
using namespace ravie::ui;

namespace
{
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
}

void styleSlider (juce::Slider& s)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setColour (juce::Slider::trackColourId, colours::accentDim);
    s.setColour (juce::Slider::textBoxTextColourId, colours::highlight);
    s.setColour (juce::Slider::textBoxOutlineColourId, colours::outlineStrong);
    s.setWantsKeyboardFocus (false);
}

juce::StringArray styleNames()
{
    juce::StringArray names;
    for (int i = 0; i < (int) Style::numStyles; ++i)
        names.add (styleName ((Style) i));
    return names;
}

//==============================================================================
/** Scène vue de face : les appareils sur un pont, leurs faisceaux, les lasers. */
class Visualizer : public juce::Component
{
public:
    void update (const DmxOutput::Snapshot& s, const Rig& r)
    {
        snap = s;
        names.clear();
        for (const auto& f : r.fixtures)
            names.add (f.name.isNotEmpty() ? f.name : f.profile);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff050507));
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
        const float trussY = area.getY() + 26.0f, floorY = area.getBottom() - 26.0f;
        g.setColour (colours::outlineStrong);
        g.fillRect (area.getX() + 12.0f, trussY - 3.0f, area.getWidth() - 24.0f, 4.0f);
        g.setColour (colours::outline);
        g.drawHorizontalLine ((int) floorY, area.getX() + 12.0f, area.getRight() - 12.0f);

        const int n = (int) snap.views.size();
        if (n == 0)
        {
            g.setColour (colours::textDim);
            g.setFont (monoFont (12.0f, true));
            g.drawText ("AJOUTE TES APPAREILS (À DROITE) : ILS APPARAISSENT ICI"_fr, area, juce::Justification::centred);
            return;
        }
        const float step = (area.getWidth() - 40.0f) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const auto& v = snap.views[(size_t) i];
            const float x = area.getX() + 20.0f + step * ((float) i + 0.5f);
            const juce::Point<float> head (x, trussY + 8.0f);
            const float level = juce::jlimit (0.0f, 1.0f, v.level);
            auto c = v.colour.withMultipliedBrightness (0.4f + 0.6f * level);
            if (v.strobing && std::fmod (juce::Time::getMillisecondCounterHiRes() / 1000.0, 0.1) < 0.05)
                c = juce::Colours::white;
            const float beamLen = floorY - head.y;

            if (v.kind == Kind::laser)
            {
                if (v.laserPattern >= 0)
                {
                    // Éventail de rayons : le motif choisit le nombre et l'ouverture, X/Y décalent, rotation fait tourner
                    const int rays = 3 + v.laserPattern % 6;
                    const float spread = 0.3f + 0.9f * v.laserSize;
                    const float centre = (v.laserX - 0.5f) * 1.2f + std::sin (v.laserRotate * juce::MathConstants<float>::twoPi) * 0.3f;
                    g.setColour (c.withAlpha (0.85f));
                    for (int k = 0; k < rays; ++k)
                    {
                        const float a = centre + spread * ((float) k / (float) juce::jmax (1, rays - 1) - 0.5f);
                        g.drawLine ({ head, head + juce::Point<float> (std::sin (a), std::cos (a)) * beamLen * (0.8f + 0.4f * v.laserY) }, 1.2f);
                    }
                }
                g.setColour (colours::panelLight);
                g.fillRect (juce::Rectangle<float> (16.0f, 10.0f).withCentre (head));
            }
            else if (v.kind == Kind::fog)
            {
                // Machine à fumée : nuage qui sort au sol quand elle fume
                const float f = juce::jlimit (0.0f, 1.0f, v.fog);
                const float t = (float) std::fmod (juce::Time::getMillisecondCounterHiRes() / 1000.0, 100.0);
                for (int k = 0; f > 0.0f && k < 7; ++k)
                {
                    const float drift = std::fmod (t * 0.35f + (float) k * 0.143f, 1.0f);
                    const float rx = x + (float) (k - 3) * step * 0.1f + std::sin (t + (float) k) * 6.0f;
                    const float ry = floorY - 10.0f - drift * (floorY - trussY) * 0.6f;
                    const float rad = 10.0f + 30.0f * drift;
                    g.setColour (juce::Colours::white.withAlpha (0.25f * f * (1.0f - drift)));
                    g.fillEllipse (juce::Rectangle<float> (rad * 2.0f, rad * 1.3f).withCentre ({ rx, ry }));
                }
                const juce::Point<float> box (x, floorY - 8.0f);
                g.setColour (colours::panelLight);
                g.fillRoundedRectangle (juce::Rectangle<float> (26.0f, 14.0f).withCentre (box), 2.0f);
                g.setColour (f > 0.0f ? juce::Colour (0xff3ce08a) : colours::outline);
                g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (box.translated (8.0f, 0.0f)));
                g.setColour (v.overlaps ? juce::Colour (0xffff3b5c) : colours::textDim);
                g.setFont (monoFont (9.5f, true));
                g.drawText (names[i].toUpperCase() + "  @" + juce::String (v.address),
                            juce::Rectangle<float> (step, 14.0f).withCentre ({ x, floorY + 12.0f }), juce::Justification::centred, true);
                continue;
            }
            else if (v.kind == Kind::movingHead)
            {
                // Faisceau orienté par pan / tilt (vue de face : pan = gauche/droite, tilt = longueur)
                const float angle = (v.pan - 0.5f) * 2.2f;
                const float reach = beamLen * (0.55f + 0.6f * v.tilt);
                const auto tip = head + juce::Point<float> (std::sin (angle), std::cos (angle)) * reach;
                const auto side = juce::Point<float> (std::cos (angle), -std::sin (angle)) * (10.0f + 0.08f * reach);
                juce::Path beam;
                beam.startNewSubPath (head.translated (-2.0f, 0.0f));
                beam.lineTo (tip + side);
                beam.lineTo (tip - side);
                beam.closeSubPath();
                g.setGradientFill (juce::ColourGradient (c.withAlpha (0.75f * level), head, c.withAlpha (0.05f * level), tip, false));
                g.fillPath (beam);
                g.setColour (c.withAlpha (0.6f * level));
                g.fillEllipse (juce::Rectangle<float> (side.getDistanceFromOrigin() * 2.0f, 8.0f).withCentre (tip));
                g.setColour (colours::panelLight);
                g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (head));
            }
            else
            {
                // PAR : cône vers le bas
                juce::Path cone;
                cone.startNewSubPath (head.translated (-5.0f, 0.0f));
                cone.lineTo (head.translated (5.0f, 0.0f));
                cone.lineTo ({ x + step * 0.45f, floorY });
                cone.lineTo ({ x - step * 0.45f, floorY });
                cone.closeSubPath();
                g.setGradientFill (juce::ColourGradient (c.withAlpha (0.6f * level), head, c.withAlpha (0.0f), { x, floorY }, false));
                g.fillPath (cone);
                g.setColour (colours::panelLight);
                g.fillRoundedRectangle (juce::Rectangle<float> (18.0f, 12.0f).withCentre (head), 2.0f);
            }
            // Lentille : couleur et niveau
            g.setColour (c.withAlpha (0.25f + 0.75f * level));
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (head.translated (0.0f, 4.0f)));

            g.setColour (v.overlaps ? juce::Colour (0xffff3b5c) : colours::textDim);
            g.setFont (monoFont (9.5f, true));
            g.drawText (names[i].toUpperCase() + "  @" + juce::String (v.address),
                        juce::Rectangle<float> (step, 14.0f).withCentre ({ x, floorY + 12.0f }), juce::Justification::centred, true);
        }
    }

private:
    DmxOutput::Snapshot snap;
    juce::StringArray names;
};

//==============================================================================
/** Les 512 canaux de l'univers (moniteur). */
class DmxMonitor : public juce::Component
{
public:
    static constexpr int cols = 32, rows = 16;

    DmxMonitor()
    {
        // Saisie d'une valeur à la main : clic sur une case, taper 0-255, Entrée (vide ou « - » : rendre à Prism)
        editor.setFont (monoFont (12.0f, true));
        editor.setJustification (juce::Justification::centred);
        editor.setInputRestrictions (3, "0123456789-");
        editor.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff050507));
        editor.setColour (juce::TextEditor::textColourId, colours::highlight);
        editor.setColour (juce::TextEditor::outlineColourId, colours::accent);
        editor.onReturnKey = [this] { commitEdit(); };
        editor.onEscapeKey = [this] { editor.setVisible (false); };
        editor.onFocusLost = [this] { editor.setVisible (false); };
        addChildComponent (editor);
    }

    void setOutput (DmxOutput* o) { output = o; }

    void update (const std::array<uint8_t, 512>& u, const std::vector<FixtureView>& views)
    {
        universe = u;
        owner.fill (-1);
        for (size_t i = 0; i < views.size(); ++i)
            for (int c = 0; c < views[i].numChannels; ++c)
                if (const int ch = views[i].address - 1 + c; ch >= 0 && ch < 512)
                    owner[(size_t) ch] = (int) i;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float cw = (float) getWidth() / cols, chh = (float) getHeight() / rows;
        g.setFont (monoFont (juce::jmin (9.0f, chh * 0.75f)));
        for (int i = 0; i < 512; ++i)
        {
            const auto cell = cellBounds (i);
            const auto v = universe[(size_t) i];
            g.setColour (owner[(size_t) i] < 0 ? colours::panel : (owner[(size_t) i] % 2 == 0 ? colours::accentDim : juce::Colour (0xff1d2a40)));
            g.fillRect (cell);
            if (v > 0)
            {
                g.setColour (colours::accent.withAlpha (0.25f + 0.75f * v / 255.0f));
                g.fillRect (cell.withTrimmedTop (cell.getHeight() * (1.0f - v / 255.0f)));
            }
            const bool held = output != nullptr && output->manualValue (i + 1) >= 0;
            if (held)
            {
                g.setColour (juce::Colour (0xffffc23b)); // tenu à la main
                g.drawRect (cell, 1.5f);
            }
            if (owner[(size_t) i] >= 0 || v > 0 || held)
            {
                g.setColour (held ? juce::Colour (0xffffc23b) : colours::text.withAlpha (0.8f));
                g.drawText (juce::String (v), cell, juce::Justification::centred, false);
            }
        }
        juce::ignoreUnused (cw, chh);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (output == nullptr)
            return;
        const int i = cellAt (e.position);
        if (i < 0)
            return;
        if (e.mods.isPopupMenu())
        {
            // Clic droit : rendre la case à Prism (ou toutes, s'il n'y a rien sur celle-là)
            if (output->manualValue (i + 1) >= 0)
                output->setManual (i + 1, -1);
            else
                output->releaseManual();
            repaint();
            return;
        }
        editing = i;
        editor.setBounds (cellBounds (i).toNearestInt().expanded (8, 4).constrainedWithin (getLocalBounds()));
        const int held = output->manualValue (i + 1);
        editor.setText (juce::String (held >= 0 ? held : (int) universe[(size_t) i]), juce::dontSendNotification);
        editor.setVisible (true);
        editor.grabKeyboardFocus();
        editor.selectAll();
    }

private:
    juce::Rectangle<float> cellBounds (int i) const
    {
        const float cw = (float) getWidth() / cols, chh = (float) getHeight() / rows;
        return { (float) (i % cols) * cw, (float) (i / cols) * chh, cw - 1.0f, chh - 1.0f };
    }

    int cellAt (juce::Point<float> p) const
    {
        const int c = (int) (p.x / ((float) getWidth() / cols)), r = (int) (p.y / ((float) getHeight() / rows));
        return c >= 0 && c < cols && r >= 0 && r < rows ? r * cols + c : -1;
    }

    void commitEdit()
    {
        const auto t = editor.getText().trim();
        if (output != nullptr && editing >= 0)
            output->setManual (editing + 1, t.isEmpty() || t.containsChar ('-') ? -1 : t.getIntValue());
        editor.setVisible (false);
        repaint();
    }

    DmxOutput* output = nullptr;
    juce::TextEditor editor;
    int editing = -1;
    std::array<uint8_t, 512> universe {};
    std::array<int, 512> owner {};
};

//==============================================================================
/** Éditeur de profil perso : un canal par ligne (« ROUGE », « FIXE 0 », « STROBE 10 »...). */
class ProfileEditor : public juce::Component
{
public:
    ProfileEditor (const Rig& rig, std::function<void (Rig)> onSave) : working (rig), save (std::move (onSave))
    {
        for (auto* b : { &newButton, &deleteButton, &saveButton, &importButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        importButton.setTooltip ("Importer un appareil au format QLC+ (.qxf). Sur open-fixture-library.org : cherche ton appareil, "
                                 "Download > QLC+ 4.12. Un profil par mode de l'appareil ; vérifie ensuite chaque canal avec le manuel."_fr);
        importButton.onClick = [this] { importProfiles(); };
        styleLabel (help, 11.0f);
        juce::StringArray roles;
        for (int r = 0; r < (int) Role::numRoles; ++r)
            roles.add (roleName ((Role) r));
        help.setText ("Un canal par ligne, dans l'ordre du manuel de l'appareil. Rôles : "_fr + roles.joinIntoString (", ")
                          + ". Un nombre après le rôle = sa valeur (FIXE 0 : canal toujours a 0 ; STROBE 10 : début de la plage "
                            "strobe ; LASER MODE 60 : valeur qui allume le laser en mode DMX ; ROUE COULEURS / GOBO : décalage). "
                            "Une PLAGE limite le canal à ce que dit le manuel : LASER X 0-127 (au-delà, mouvement automatique), "
                            "LASER TAILLE 0-63. Pour MOTIF, COULEUR, ROUE, GOBO, /N donne le nombre de positions dans la plage : "
                            "LASER MOTIF 0-255 /32, LASER COULEUR 0-255 /7."_fr,
                      juce::dontSendNotification);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
        for (int k = 0; k <= (int) Kind::fog; ++k)
            kindBox.addItem (kindName ((Kind) k), k + 1);
        addAndMakeVisible (kindBox);
        addAndMakeVisible (profileBox);
        nameBox.setFont (monoFont (13.0f, true));
        addAndMakeVisible (nameBox);
        channelsBox.setMultiLine (true);
        channelsBox.setReturnKeyStartsNewLine (true);
        channelsBox.setFont (monoFont (13.0f, true));
        addAndMakeVisible (channelsBox);
        styleLabel (errorLabel, 11.0f, juce::Colour (0xffff3b5c));
        addAndMakeVisible (errorLabel);

        profileBox.onChange = [this] { showProfile (profileBox.getText()); };
        newButton.onClick = [this] { newProfile(); };
        deleteButton.onClick = [this] { deleteProfile(); };
        saveButton.onClick = [this] { saveProfile(); };
        refreshList (working.customProfiles.empty() ? juce::String() : working.customProfiles.front().name);
        setSize (720, 600);
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (28);
        profileBox.setBounds (top.removeFromLeft (230));
        top.removeFromLeft (8);
        newButton.setBounds (top.removeFromLeft (160));
        top.removeFromLeft (8);
        deleteButton.setBounds (top.removeFromLeft (110));
        top.removeFromLeft (8);
        importButton.setBounds (top);
        r.removeFromTop (10);
        auto row = r.removeFromTop (28);
        nameBox.setBounds (row.removeFromLeft (360));
        row.removeFromLeft (8);
        kindBox.setBounds (row.removeFromLeft (140));
        r.removeFromTop (8);
        help.setBounds (r.removeFromTop (118));
        auto bottom = r.removeFromBottom (30);
        saveButton.setBounds (bottom.removeFromRight (140));
        errorLabel.setBounds (bottom);
        r.removeFromBottom (8);
        channelsBox.setBounds (r);
    }

private:
    void refreshList (const juce::String& select)
    {
        profileBox.clear (juce::dontSendNotification);
        int id = 1;
        for (const auto& p : working.customProfiles)
            profileBox.addItem (p.name, id++);
        if (working.customProfiles.empty())
        {
            profileBox.setTextWhenNothingSelected ("(aucun profil perso)");
            showProfile ({});
            return;
        }
        int index = 0;
        for (size_t i = 0; i < working.customProfiles.size(); ++i)
            if (working.customProfiles[i].name == select)
                index = (int) i;
        profileBox.setSelectedItemIndex (index, juce::dontSendNotification);
        showProfile (working.customProfiles[(size_t) index].name);
    }

    void showProfile (const juce::String& name)
    {
        editing = name;
        const Profile* p = nullptr;
        for (const auto& cp : working.customProfiles)
            if (cp.name == name)
                p = &cp;
        const bool enabled = p != nullptr;
        for (juce::Component* c : { (juce::Component*) &nameBox, (juce::Component*) &kindBox, (juce::Component*) &channelsBox,
                                    (juce::Component*) &saveButton, (juce::Component*) &deleteButton })
            c->setEnabled (enabled);
        if (p == nullptr)
        {
            nameBox.setText ({});
            channelsBox.setText ({});
            return;
        }
        nameBox.setText (p->name);
        kindBox.setSelectedId ((int) p->kind + 1, juce::dontSendNotification);
        juce::StringArray lines;
        for (const auto& c : p->channels)
            lines.add (channelText (c));
        channelsBox.setText (lines.joinIntoString ("\n"));
        showMessage ({});
    }

    void newProfile()
    {
        // Nouveau profil : copie d'un profil fourni (menu), à adapter au manuel de l'appareil
        juce::PopupMenu menu;
        const auto builtIns = builtInProfiles();
        for (size_t i = 0; i < builtIns.size(); ++i)
            menu.addItem ((int) i + 1, "Copie de " + builtIns[i].name);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (newButton), [this, builtIns] (int result)
        {
            if (result <= 0)
                return;
            auto p = builtIns[(size_t) result - 1];
            p.builtIn = false;
            juce::String name = p.name + " PERSO";
            for (int k = 2; working.findProfile (name) != nullptr; ++k)
                name = p.name + " PERSO " + juce::String (k);
            p.name = name;
            working.customProfiles.push_back (p);
            save (working);
            refreshList (name);
        });
    }

    void importProfiles()
    {
        chooser = std::make_unique<juce::FileChooser> ("Importer un appareil (QLC+ .qxf)", juce::File(), "*.qxf");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<ProfileEditor> (this)] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;
            safe->importFile (fc.getResult());
        });
    }

public:
    /** Importe un fichier QLC+ : un profil perso par mode (nom libre trouvé en ajoutant un numéro). */
    int importFile (const juce::File& file)
    {
        juce::String error;
        auto profiles = file.getSize() > 2 * 1024 * 1024 ? std::vector<Profile>() : importQxf (file.loadFileAsString(), error);
        if (profiles.empty())
        {
            showMessage (error.isNotEmpty() ? error : juce::String ("Fichier trop gros."));
            return 0;
        }
        juce::String first;
        for (auto& p : profiles)
        {
            const auto base = p.name;
            for (int k = 2; working.findProfile (p.name) != nullptr; ++k)
                p.name = base.substring (0, 36) + " " + juce::String (k);
            working.customProfiles.push_back (p);
            if (first.isEmpty())
                first = p.name;
        }
        save (working);
        refreshList (first);
        showMessage ("Importé : "_fr + juce::String ((int) profiles.size()) + " profil(s). Vérifie chaque canal avec le manuel.", true);
        return (int) profiles.size();
    }

private:
    void deleteProfile()
    {
        for (const auto& f : working.fixtures)
            if (f.profile == editing)
            {
                showMessage ("Un appareil utilise ce profil ("_fr + f.name + ") : change-le d'abord.");
                return;
            }
        auto& list = working.customProfiles;
        list.erase (std::remove_if (list.begin(), list.end(), [this] (const Profile& p) { return p.name == editing; }), list.end());
        save (working);
        refreshList ({});
    }

    void saveProfile()
    {
        Profile p;
        p.name = nameBox.getText().trim().toUpperCase().substring (0, 40);
        p.kind = (Kind) juce::jlimit (0, (int) Kind::fog, kindBox.getSelectedId() - 1);
        int lineNo = 0;
        for (auto line : juce::StringArray::fromLines (channelsBox.getText()))
        {
            ++lineNo;
            line = line.trim().toUpperCase();
            if (line.isEmpty())
                continue;
            // « ROLE », « ROLE 200 », « ROLE 0-127 », « ROLE 0-255 /32 »
            Channel c;
            if (! parseChannel (line, c))
            {
                showMessage ("Ligne " + juce::String (lineNo) + " : rôle inconnu « "_fr + line + " »");
                return;
            }
            p.channels.push_back (c);
        }
        if (p.name.isEmpty() || p.channels.empty() || p.channels.size() > 64)
        {
            showMessage ("Il faut un nom et entre 1 et 64 canaux.");
            return;
        }
        for (const auto& b : builtInProfiles())
            if (b.name == p.name)
            {
                showMessage ("Ce nom est celui d'un profil fourni : choisis-en un autre.");
                return;
            }
        for (auto& cp : working.customProfiles)
            if (cp.name == editing)
                cp = p;
        for (auto& f : working.fixtures)
            if (f.profile == editing)
                f.profile = p.name; // renommé : les appareils suivent
        save (working);
        refreshList (p.name);
        showMessage ("Enregistré ("_fr + juce::String ((int) p.channels.size()) + " canaux).", true);
    }

    /** Ligne de message sous l'éditeur : en vert quand c'est réussi, en rouge pour une erreur. */
    void showMessage (const juce::String& text, bool ok = false)
    {
        errorLabel.setColour (juce::Label::textColourId, ok ? juce::Colour (0xff3ce08a) : juce::Colour (0xffff3b5c));
        errorLabel.setText (text, juce::dontSendNotification);
    }

    Rig working;
    std::function<void (Rig)> save;
    juce::String editing;
    juce::ComboBox profileBox, kindBox;
    juce::TextEditor nameBox, channelsBox;
    juce::TextButton newButton { "NOUVEAU (COPIE)..." }, deleteButton { "SUPPRIMER" }, saveButton { "ENREGISTRER" }, importButton { "IMPORTER..." };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label help, errorLabel;
};

//==============================================================================
/** Accueil de la page LUMIÈRES tant qu'aucun appareil n'est ajouté : par où commencer, et des kits tout prêts. */
class LightsWelcome : public juce::Component
{
public:
    struct Kit
    {
        juce::String label;
        std::vector<juce::String> profiles; // noms des profils d'usine (Lights.cpp), dans l'ordre des adresses
    };

    explicit LightsWelcome (std::function<void (const Kit&)> addKit, std::function<void()> addOne)
    {
        title.setText ("AUCUN APPAREIL POUR L'INSTANT"_fr, juce::dontSendNotification);
        title.setFont (monoFont (16.0f, true));
        title.setColour (juce::Label::textColourId, colours::highlight);
        title.setJustificationType (juce::Justification::centred);
        body.setText ("1.  Branche le boîtier Enttec DMX USB Pro et choisis-le dans BOÎTIER (en haut).\n"
                      "2.  Ajoute tes appareils un par un (AJOUTER...), ou pars d'un kit ci-dessous.\n"
                      "3.  Règle chaque appareil sur l'ADRESSE DMX affichée dans la liste (d001, A001...).\n\n"
                      "Sans boîtier, le simulateur montre ce que feraient les lumières."_fr,
                      juce::dontSendNotification);
        body.setFont (monoFont (12.0f));
        body.setColour (juce::Label::textColourId, colours::text);
        body.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (title);
        addAndMakeVisible (body);
        kits = { { "4 PAR LED", { "PAR LED RGB 7 CH", "PAR LED RGB 7 CH", "PAR LED RGB 7 CH", "PAR LED RGB 7 CH" } },
                 { "4 PAR + 2 LYRES + STROBE", { "PAR LED RGBW 8 CH", "PAR LED RGBW 8 CH", "PAR LED RGBW 8 CH", "PAR LED RGBW 8 CH",
                                                 "LYRE SPOT 11 CH", "LYRE SPOT 11 CH", "STROBE 2 CH" } },
                 { "2 LYRES + LASER + HAZER", { "LYRE WASH RGBW 14 CH", "LYRE WASH RGBW 14 CH", "LASER DMX 7 CH", "HAZER 2 CH" } } };
        for (const auto& k : kits)
        {
            auto* b = buttons.add (new juce::TextButton ("KIT " + k.label));
            b->setTooltip ("Ajoute d'un coup : " + k.label + ". Les profils se changent ensuite appareil par appareil."_fr);
            b->onClick = [addKit, k] { addKit (k); };
            addAndMakeVisible (b);
        }
        oneButton.onClick = std::move (addOne);
        oneButton.setColour (juce::TextButton::buttonColourId, colours::accent);
        addAndMakeVisible (oneButton);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff050507));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.setColour (colours::textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText ("OU UN KIT TOUT PRÊT :"_fr, kitsLabelArea, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (30, 24);
        title.setBounds (r.removeFromTop (30));
        r.removeFromTop (14);
        auto content = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 640), r.getHeight());
        body.setBounds (content.removeFromTop (100));
        content.removeFromTop (8);
        oneButton.setBounds (content.removeFromTop (34).removeFromLeft (260));
        content.removeFromTop (18);
        kitsLabelArea = content.removeFromTop (18);
        content.removeFromTop (4);
        for (auto* b : buttons)
        {
            b->setBounds (content.removeFromTop (30).removeFromLeft (340));
            content.removeFromTop (6);
        }
    }

private:
    juce::Label title, body;
    std::vector<Kit> kits;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton oneButton { "AJOUTER UN APPAREIL..." };
    juce::Rectangle<int> kitsLabelArea;
};

//==============================================================================
/** Fenêtre CANAUX : un curseur par canal DMX, à partir de l'adresse d'un appareil. Bouger un curseur tient le canal
    à la main (MAIN), par-dessus ce que calcule Prism, pour découvrir ce que fait vraiment chaque canal d'un appareil
    (manuel faux ou incomplet : lasers...). Les canaux non tenus montrent en direct la valeur envoyée par Prism. */
class ChannelsPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int maxRows = 32;

    ChannelsPanel (DmxOutput& o, std::function<Rig()> getRig, int fixtureIndex) : output (o), rigOf (std::move (getRig))
    {
        styleLabel (fixtureLabel, 11.0f);
        fixtureLabel.setText ("APPAREIL", juce::dontSendNotification);
        addAndMakeVisible (fixtureLabel);
        addAndMakeVisible (fixtureBox);
        styleLabel (countLabel, 11.0f);
        countLabel.setText ("CANAUX", juce::dontSendNotification);
        addAndMakeVisible (countLabel);
        for (int n : { 4, 8, 12, 16, 20, 24, 32 })
            countBox.addItem (juce::String (n), n);
        addAndMakeVisible (countBox);
        for (auto* b : { &releaseButton, &copyButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        releaseButton.setTooltip ("Rendre tous les canaux à Prism"_fr);
        copyButton.setTooltip ("Copier les valeurs des canaux tenus (une ligne par canal), pour les noter ou les mettre dans un profil"_fr);
        // CATALOGUE : fait défiler tout seul les motifs (canal famille x canal motif), numéro en grand, pour les filmer
        styleLabel (catalogueLabel, 11.0f);
        catalogueLabel.setText ("CATALOGUE", juce::dontSendNotification);
        addAndMakeVisible (catalogueLabel);
        for (auto* sl : { &famChannel, &famCount, &motifChannel, &motifCount, &catSeconds })
        {
            styleSlider (*sl);
            addAndMakeVisible (*sl);
        }
        famChannel.setRange (1.0, 32.0, 1.0);
        famChannel.setValue (2.0, juce::dontSendNotification);
        famChannel.setTextValueSuffix (" = FAMILLE"_fr);
        famChannel.setTooltip ("Canal qui choisit la famille de motifs (KUB 1500 : canal 2)"_fr);
        famCount.setRange (1.0, 64.0, 1.0);
        famCount.setValue (8.0, juce::dontSendNotification);
        famCount.setTextValueSuffix (" FAMILLES");
        motifChannel.setRange (1.0, 32.0, 1.0);
        motifChannel.setValue (3.0, juce::dontSendNotification);
        motifChannel.setTextValueSuffix (" = MOTIF");
        motifChannel.setTooltip ("Canal qui choisit le motif dans la famille (KUB 1500 : canal 3)"_fr);
        motifCount.setRange (1.0, 64.0, 1.0);
        motifCount.setValue (16.0, juce::dontSendNotification);
        motifCount.setTextValueSuffix (" MOTIFS");
        catSeconds.setRange (1.0, 10.0, 0.5);
        catSeconds.setValue (3.0, juce::dontSendNotification);
        catSeconds.setTextValueSuffix (" S / MOTIF");
        for (auto* b : { &catalogueButton, &prevButton, &nextButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        catalogueButton.setClickingTogglesState (true);
        catalogueButton.setTooltip ("Fait défiler tous les motifs (familles x motifs), chacun quelques secondes, avec son numéro en grand : "
                                    "filme le laser et cet écran. Le canal LASER MODE est tenu sur sa valeur DMX, les autres canaux du profil à 0 "
                                    "(taille au milieu)."_fr);
        catalogueButton.onClick = [this]
        {
            if (catalogueButton.getToggleState())
                startCatalogue();
            else
                catalogueRunning = false;
        };
        prevButton.onClick = [this] { stepCatalogue (-1, true); };
        nextButton.onClick = [this] { stepCatalogue (1, true); };
        catalogueNumber.setFont (monoFont (34.0f, true));
        catalogueNumber.setColour (juce::Label::textColourId, colours::highlight);
        catalogueNumber.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (catalogueNumber);

        styleLabel (help, 11.0f);
        help.setText ("Bouge un curseur : le canal est tenu à la main (MAIN) et l'appareil réagit tout de suite, même pendant "
                      "un blackout. Note ce que fait chaque plage de valeurs, puis corrige le profil (PROFILS...). Les canaux "
                      "non tenus montrent ce que Prism envoie. Fermer la fenêtre rend tout à Prism."_fr,
                      juce::dontSendNotification);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);

        for (int i = 0; i < maxRows; ++i)
        {
            auto* row = rows.add (new Row());
            styleLabel (row->name, 11.0f, colours::text);
            row->hold.setButtonText ("MAIN");
            row->hold.setClickingTogglesState (true);
            styleButton (row->hold);
            styleSlider (row->value);
            row->value.setRange (0.0, 255.0, 1.0);
            row->value.onDragStart = [this, i] { holdRow (i, true); };
            row->value.onValueChange = [this, i]
            {
                if (! updating)
                    holdRow (i, true);
            };
            row->hold.onClick = [this, i] { holdRow (i, rows[i]->hold.getToggleState()); };
            for (juce::Component* c : { (juce::Component*) &row->name, (juce::Component*) &row->hold, (juce::Component*) &row->value })
                content.addAndMakeVisible (c);
        }
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        fixtureBox.onChange = [this] { rebuild (true); };
        countBox.onChange = [this] { rebuild (false); };
        releaseButton.onClick = [this] { releaseAll(); };
        copyButton.onClick = [this] { copyValues(); };
        refreshFixtures (fixtureIndex);
        setSize (640, 860);
        startTimerHz (15);
    }

    ~ChannelsPanel() override { releaseAll(); }

    /** La liste des appareils a changé (ajout, adresse...). */
    void refreshFixtures (int select)
    {
        const auto rig = rigOf();
        fixtureBox.clear (juce::dontSendNotification);
        for (size_t i = 0; i < rig.fixtures.size(); ++i)
            fixtureBox.addItem ("@" + juce::String (rig.fixtures[i].address).paddedLeft ('0', 3) + "  " + rig.fixtures[i].name + "  ("
                                    + rig.fixtures[i].profile + ")",
                                (int) i + 1);
        if (rig.fixtures.empty())
            return;
        fixtureBox.setSelectedId (juce::jlimit (0, (int) rig.fixtures.size() - 1, select) + 1, juce::dontSendNotification);
        rebuild (true);
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (28);
        fixtureLabel.setBounds (top.removeFromLeft (80));
        fixtureBox.setBounds (top.removeFromLeft (juce::jmax (160, top.getWidth() - 390)));
        top.removeFromLeft (8);
        countLabel.setBounds (top.removeFromLeft (60));
        countBox.setBounds (top.removeFromLeft (64));
        top.removeFromLeft (8);
        copyButton.setBounds (top.removeFromLeft (70));
        top.removeFromLeft (6);
        releaseButton.setBounds (top);
        r.removeFromTop (8);
        auto cat = r.removeFromTop (26);
        catalogueLabel.setBounds (cat.removeFromLeft (80));
        const int cw = (cat.getWidth() - 4 * 4) / 5;
        for (auto* sl : { &famChannel, &famCount, &motifChannel, &motifCount, &catSeconds })
        {
            sl->setBounds (cat.removeFromLeft (cw));
            cat.removeFromLeft (4);
        }
        r.removeFromTop (4);
        auto cat2 = r.removeFromTop (44);
        catalogueButton.setBounds (cat2.removeFromLeft (150).withSizeKeepingCentre (150, 30));
        cat2.removeFromLeft (6);
        prevButton.setBounds (cat2.removeFromLeft (40).withSizeKeepingCentre (40, 30));
        cat2.removeFromLeft (4);
        nextButton.setBounds (cat2.removeFromLeft (40).withSizeKeepingCentre (40, 30));
        cat2.removeFromLeft (8);
        catalogueNumber.setBounds (cat2);
        r.removeFromTop (8);
        help.setBounds (r.removeFromTop (48));
        r.removeFromTop (6);
        viewport.setBounds (r);
        const int w = r.getWidth() - viewport.getScrollBarThickness() - 2;
        constexpr int rowH = 26;
        content.setSize (w, shown * rowH);
        for (int i = 0; i < maxRows; ++i)
        {
            auto* row = rows[i];
            const bool vis = i < shown;
            for (juce::Component* c : { (juce::Component*) &row->name, (juce::Component*) &row->hold, (juce::Component*) &row->value })
                c->setVisible (vis);
            if (! vis)
                continue;
            juce::Rectangle<int> line (0, i * rowH, w, rowH - 3);
            row->name.setBounds (line.removeFromLeft (250));
            row->hold.setBounds (line.removeFromLeft (60));
            line.removeFromLeft (6);
            row->value.setBounds (line);
        }
    }

private:
    struct Row
    {
        juce::Label name;
        juce::TextButton hold;
        juce::Slider value;
        int channel = 0; // 1..512, 0 = hors univers
    };

    void rebuild (bool resetCount)
    {
        releaseAll();
        const auto rig = rigOf();
        const int index = fixtureBox.getSelectedId() - 1;
        if (index < 0 || index >= (int) rig.fixtures.size())
            return;
        const auto& fx = rig.fixtures[(size_t) index];
        const auto* profile = rig.findProfile (fx.profile);
        const int profileChannels = profile != nullptr ? (int) profile->channels.size() : 0;
        if (resetCount || countBox.getSelectedId() == 0)
        {
            // Quelques canaux de plus que le profil : pour voir si l'appareil en utilise davantage
            int n = 4;
            for (int c : { 4, 8, 12, 16, 20, 24, 32 })
                if (c >= profileChannels + 4 || c == 32)
                {
                    n = c;
                    break;
                }
            countBox.setSelectedId (n, juce::dontSendNotification);
        }
        shown = juce::jlimit (1, maxRows, countBox.getSelectedId());
        for (int i = 0; i < maxRows; ++i)
        {
            auto* row = rows[i];
            const int ch = fx.address + i;
            row->channel = ch <= 512 ? ch : 0;
            juce::String text = "CH " + juce::String (i + 1).paddedLeft (' ', 2) + "  @" + juce::String (ch).paddedLeft ('0', 3) + "  ";
            text << (i < profileChannels ? channelText (profile->channels[(size_t) i]) : juce::String ("(HORS PROFIL)"));
            row->name.setText (text, juce::dontSendNotification);
            row->name.setColour (juce::Label::textColourId, i < profileChannels ? colours::text : colours::textDim);
            row->hold.setToggleState (false, juce::dontSendNotification);
            row->value.setEnabled (row->channel > 0);
        }
        resized();
        timerCallback();
    }

    void holdRow (int i, bool hold)
    {
        auto* row = rows[i];
        if (row->channel <= 0)
            return;
        row->hold.setToggleState (hold, juce::dontSendNotification);
        output.setManual (row->channel, hold ? juce::roundToInt (row->value.getValue()) : -1);
    }

    void releaseAll()
    {
        catalogueRunning = false;
        catalogueButton.setToggleState (false, juce::dontSendNotification);
        output.releaseManual();
        for (auto* row : rows)
            row->hold.setToggleState (false, juce::dontSendNotification);
    }

    void copyValues()
    {
        juce::StringArray lines;
        for (int i = 0; i < shown; ++i)
            if (rows[i]->hold.getToggleState())
                lines.add ("CH " + juce::String (i + 1) + " = " + juce::String (juce::roundToInt (rows[i]->value.getValue())));
        juce::SystemClipboard::copyTextToClipboard (lines.joinIntoString ("\n"));
    }

    void startCatalogue()
    {
        catalogueIndex = -1;
        catalogueRunning = true;
        stepCatalogue (1, false);
    }

    /** Motif suivant / précédent du catalogue : tient le canal LASER MODE (valeur DMX), les canaux famille / motif au milieu
        de leur position, la taille au milieu, tout le reste du profil à 0. */
    void stepCatalogue (int delta, bool manualStep)
    {
        const auto rig = rigOf();
        const int index = fixtureBox.getSelectedId() - 1;
        if (index < 0 || index >= (int) rig.fixtures.size())
            return;
        const auto& fx = rig.fixtures[(size_t) index];
        const auto* profile = rig.findProfile (fx.profile);
        const int fams = juce::roundToInt (famCount.getValue()), motifs = juce::roundToInt (motifCount.getValue());
        const int total = fams * motifs;
        catalogueIndex = ((catalogueIndex + delta) % total + total) % total;
        if (manualStep)
        {
            // < et > : pas à pas, le défilement automatique s'arrête
            catalogueRunning = false;
            catalogueButton.setToggleState (false, juce::dontSendNotification);
        }
        const int fam = catalogueIndex / motifs, motif = catalogueIndex % motifs;
        const int famCh = juce::roundToInt (famChannel.getValue()), motifCh = juce::roundToInt (motifChannel.getValue());
        auto mid = [] (int n, int count) { return juce::jlimit (0, 255, (int) std::floor (((float) n + 0.5f) * 256.0f / (float) count)); };
        const int numProfile = profile != nullptr ? (int) profile->channels.size() : 0;
        for (int i = 0; i < std::max ({ numProfile, famCh, motifCh, shown }); ++i)
        {
            int v = 0;
            if (i + 1 == famCh)
                v = mid (fam, fams);
            else if (i + 1 == motifCh)
                v = mid (motif, motifs);
            else if (i < numProfile)
            {
                const auto& c = profile->channels[(size_t) i];
                if (c.role == Role::laserMode)
                    v = c.value;
                else if (c.role == Role::laserSize)
                    v = (c.lo + c.hi) / 2;
                else if (c.role == Role::dimmer)
                    v = 255;
            }
            output.setManual (fx.address + i, v);
            if (i < maxRows)
            {
                const juce::ScopedValueSetter<bool> svs (updating, true);
                rows[i]->hold.setToggleState (true, juce::dontSendNotification);
                rows[i]->value.setValue (v, juce::dontSendNotification);
            }
        }
        catalogueNumber.setText ("N° "_fr + juce::String (catalogueIndex + 1) + "   F" + juce::String (fam + 1) + " M"
                                     + juce::String (motif + 1).paddedLeft ('0', 2),
                                 juce::dontSendNotification);
        catalogueSince = juce::Time::getMillisecondCounterHiRes();
    }

    void timerCallback() override
    {
        if (catalogueRunning && juce::Time::getMillisecondCounterHiRes() - catalogueSince >= catSeconds.getValue() * 1000.0)
            stepCatalogue (1, false);
        // Canaux non tenus : la valeur que Prism envoie en ce moment
        const auto snap = output.snapshot();
        const juce::ScopedValueSetter<bool> svs (updating, true);
        for (int i = 0; i < shown; ++i)
        {
            auto* row = rows[i];
            if (row->channel > 0 && ! row->hold.getToggleState() && ! row->value.isMouseButtonDown())
                row->value.setValue (snap.universe[(size_t) row->channel - 1], juce::dontSendNotification);
        }
    }

    DmxOutput& output;
    std::function<Rig()> rigOf;
    juce::Label fixtureLabel, countLabel, help;
    juce::ComboBox fixtureBox, countBox;
    juce::TextButton releaseButton { "TOUT RELÂCHER"_fr }, copyButton { "COPIER" };
    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<Row> rows;
    juce::Label catalogueLabel, catalogueNumber;
    juce::Slider famChannel, famCount, motifChannel, motifCount, catSeconds;
    juce::TextButton catalogueButton { "CATALOGUE" }, prevButton { "<" }, nextButton { ">" };
    bool catalogueRunning = false;
    int catalogueIndex = -1;
    double catalogueSince = 0.0;
    int shown = 16;
    bool updating = false;
};

/** Fenêtre qui porte le panneau CANAUX (gardée par la page Lumières : fermée avec elle). */
class ChannelsWindow : public juce::DocumentWindow
{
public:
    ChannelsWindow (ChannelsPanel* panel, std::function<void()> closed)
        : juce::DocumentWindow ("PRISM LIVE - Canaux DMX", colours::panel, juce::DocumentWindow::closeButton), onClose (std::move (closed))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (panel, true);
        setResizable (true, false);
        centreWithSize (getWidth(), getHeight());
    }
    void closeButtonPressed() override { onClose(); }
    ChannelsPanel* panel() const { return dynamic_cast<ChannelsPanel*> (getContentComponent()); }

private:
    std::function<void()> onClose;
};

class LightsPage : public juce::Component, private juce::Timer, private juce::ListBoxModel, private LaserEditorHost
{
public:
    LightsPage (DmxOutput& o, PrismAudioProcessor& p) : output (o), processor (p)
    {
        rig = output.getRig();
        seenLightsVersion = processor.lightsVersion.load();

        for (auto* b : { &refreshButton, &blackoutButton, &lasersButton, &strobeButton, &strobeNowButton, &addButton, &removeButton, &testButton,
                         &invertButton, &profilesButton, &channelsButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        blackoutButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff3b5c));
        blackoutButton.setTooltip ("Tout éteindre tout de suite (touche B)"_fr);
        blackoutButton.onClick = [this] { processor.lightsBlackout.store (! processor.lightsBlackout.load()); };
        lasersButton.setClickingTogglesState (true);
        strobeButton.setClickingTogglesState (true);
        invertButton.setClickingTogglesState (true);
        testButton.setClickingTogglesState (true);
        lasersButton.setTooltip ("Lasers autorisés (jamais en ambiance CALME, ni pendant un blackout)"_fr);
        strobeButton.setTooltip ("Allumé : rafale de strobe automatique au début de chaque drop (drop cue). Avec FLASH SAFE (plugin), "
                                 "jamais plus de 3 éclairs par seconde et le canal strobe des appareils n'est pas utilisé : Prism fait "
                                 "clignoter les couleurs. Pour un strobe tout de suite : STROBE ! (tenu)."_fr);
        strobeNowButton.setTooltip ("Strobe tant que le bouton est enfoncé, sur tous les appareils (comme le pad STROBE). Sans canal strobe "
                                    "(PAR RGBW...), Prism fait clignoter les couleurs. FLASH SAFE : 3 éclairs par seconde au plus."_fr);
        strobeNowButton.onStateChange = [this] { processor.holdStrobe (strobeNowButton.isDown()); };
        addAndMakeVisible (strobeNowButton);
        testButton.setTooltip ("Test de l'appareil choisi : blanc plein qui clignote (lyre au centre, laser allume), même pendant un blackout"_fr);
        invertButton.setTooltip ("Lyre en miroir : mouvements inversés (montée à l'envers, ou pour faire des symétries)"_fr);
        lasersButton.onClick = [this] { rig.lasers = lasersButton.getToggleState(); commit(); };
        strobeButton.onClick = [this] { rig.strobe = strobeButton.getToggleState(); commit(); };
        refreshButton.onClick = [this] { refreshPorts(); };
        refreshButton.setTooltip ("Relister les ports (après avoir branché le boîtier)"_fr);
        portBox.onChange = [this]
        {
            rig.port = portBox.getSelectedId() <= 1 ? juce::String() : portBox.getText();
            commit();
        };
        portBox.setTooltip ("Le boîtier Enttec DMX USB Pro apparaît comme un port COM (pilote FTDI). SIMULATEUR : rien n'est envoyé."_fr);
        addAndMakeVisible (portBox);

        styleBox.addItemList (styleNames(), 1);
        styleBox.onChange = [this] { rig.style = (Style) (styleBox.getSelectedId() - 1); commit(); };
        styleBox.setTooltip ("AUTO : PULSE et CHASE en alternance toutes les 8 mesures, STROBE sur les drops, CALME sans kick. "
                             "GAUCHE-DROITE : les groupes GAUCHE et DROITE s'allument chacun leur tour, un temps sur deux."_fr);
        addAndMakeVisible (styleBox);
        // Ambiance par LOOK : 8 cases, pour la banque A (looks 1 à 8) ou B (9 à 16)
        for (int i = 0; i < 8; ++i)
        {
            auto* box = lookBoxes.add (new juce::ComboBox());
            box->addItem ("=", 1);
            box->addItemList (styleNames(), 2);
            box->onChange = [this, i, box] { rig.lookStyle[(size_t) (shownBank * 8 + i)] = box->getSelectedId() - 1; commit(); };
            addAndMakeVisible (box);
        }
        for (int b = 0; b < 2; ++b)
        {
            auto* button = bankButtons.add (new juce::TextButton (b == 0 ? "1-8" : "9-16"));
            styleButton (*button);
            button->setClickingTogglesState (false);
            button->setTooltip ("Ambiances des looks " + juce::String (b == 0 ? "1 a 8 (banque A)" : "9 a 16 (banque B)"));
            button->onClick = [this, b] { shownBank = b; refreshControls(); };
            addAndMakeVisible (button);
        }

        // Fumée : machine à fumée ou hazer (profil MACHINE A FUMEE / HAZER)
        for (int m = 0; m < (int) FogSettings::numModes; ++m)
            fogModeBox.addItem (fogModeName (m), m + 1);
        fogModeBox.setTooltip ("FUMÉE. AUTO : une bouffée régulière (les faisceaux restent visibles) et une grosse pendant le break, "
                               "pour que le drop tombe dans la fumée. À LA MAIN : seulement le bouton, le pad MIDI FUMÉE, le téléphone ou la touche H. "
                               "OFF : jamais (détecteurs de fumée de la salle !)"_fr);
        fogModeBox.onChange = [this] { rig.fog.mode = fogModeBox.getSelectedId() - 1; commit(); };
        addAndMakeVisible (fogModeBox);
        for (auto* sl : { &fogLevelSlider, &fogPuffSlider, &fogEverySlider })
        {
            styleSlider (*sl);
            addAndMakeVisible (*sl);
        }
        fogLevelSlider.setRange (5.0, 100.0, 1.0);
        fogLevelSlider.setTextValueSuffix (" % DÉBIT"_fr);
        fogLevelSlider.setTooltip ("Débit de la machine pendant une bouffée"_fr);
        fogLevelSlider.onValueChange = [this] { rig.fog.level = (float) fogLevelSlider.getValue() / 100.0f; commit(); };
        fogPuffSlider.setRange (1.0, 15.0, 0.5);
        fogPuffSlider.setTextValueSuffix (" S / BOUFFÉE"_fr);
        fogPuffSlider.setTooltip ("Durée d'une bouffée régulière (AUTO)"_fr);
        fogPuffSlider.onValueChange = [this] { rig.fog.puff = (float) fogPuffSlider.getValue(); commit(); };
        fogEverySlider.setRange (15.0, 300.0, 5.0);
        fogEverySlider.textFromValueFunction = [] (double v) { return "TOUTES LES " + juce::String (juce::roundToInt (v)) + " S"; };
        fogEverySlider.setTooltip ("Temps entre deux bouffées régulières (AUTO). Un hazer : souvent 30 à 60 s ; une machine à fumée : plus espacé."_fr);
        fogEverySlider.onValueChange = [this] { rig.fog.every = (float) fogEverySlider.getValue(); commit(); };
        fogDropButton.setClickingTogglesState (true);
        fogDropButton.setTooltip ("AUTO : grosse bouffée pendant le break (DROP PRÊT), arrêtée au drop"_fr);
        fogDropButton.onClick = [this] { rig.fog.beforeDrop = fogDropButton.getToggleState(); commit(); };
        fogNowButton.setTooltip ("Fumée tant que le bouton est enfoncé"_fr);
        fogNowButton.onStateChange = [this] { processor.fogHeld.store (fogNowButton.isDown()); };
        for (auto* b : { &fogDropButton, &fogNowButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        fogLabel.setText ("FUMÉE"_fr, juce::dontSendNotification);

        for (auto* s : { &masterSlider, &moveSlider, &flashMinSlider, &flashMaxSlider })
        {
            styleSlider (*s);
            s->setRange (0.0, 100.0, 1.0);
            s->setTextValueSuffix (" %");
            addAndMakeVisible (*s);
        }
        masterSlider.onValueChange = [this] { rig.master = (float) masterSlider.getValue() / 100.0f; commit(); };
        masterSlider.setTooltip ("Niveau général des lumières (FADE et INTENSITY du plugin s'appliquent aussi)"_fr);
        // PROFONDEUR des flashs : les PAR / lyres clignotent entre MIN et MAX (0 - 100 % = comme avant)
        flashMinSlider.setTextValueSuffix (" % MIN");
        flashMaxSlider.setTextValueSuffix (" % MAX");
        flashMinSlider.setTooltip ("FLASH MIN : niveau le plus bas pendant les flashs (PULSE, CHENILLARD, GAUCHE-DROITE, drop). "
                                   "Monte-le (ex. 40 %) pour que les PAR ne retombent jamais presque à zéro : moins fatigant à la longue."_fr);
        flashMaxSlider.setTooltip ("FLASH MAX : niveau le plus haut des flashs. Baisse-le (ex. 80 %) pour des coups moins violents. "
                                   "Le CALME, le STROBE, les lasers et la fumée ne sont pas concernés."_fr);
        flashMinSlider.onValueChange = [this]
        {
            rig.flashMin = (float) flashMinSlider.getValue() / 100.0f;
            if (rig.flashMax < rig.flashMin)
                flashMaxSlider.setValue (flashMinSlider.getValue()); // MAX suit
            commit();
        };
        flashMaxSlider.onValueChange = [this]
        {
            rig.flashMax = (float) flashMaxSlider.getValue() / 100.0f;
            if (rig.flashMin > rig.flashMax)
                flashMinSlider.setValue (flashMaxSlider.getValue()); // MIN suit
            commit();
        };
        flashLabel.setText ("FLASHS", juce::dontSendNotification);

        // Lyres : trajectoire générale ou par LOOK
        motionTarget.addItem ("GÉNÉRAL"_fr, 1);
        for (int i = 1; i <= Rig::numLooks; ++i)
            motionTarget.addItem ("LOOK " + juce::String (i), i + 1);
        motionTarget.setSelectedId (1, juce::dontSendNotification);
        motionTarget.setTooltip ("Réglage général, ou propre à un LOOK (suit le look actif) : trajectoire des lyres, LASER, et ce que fait "
                                 "chaque appareil (DANS LE LOOK). Un look reste sur = tant qu'on ne change rien."_fr);
        motionTarget.onChange = [this] { refreshMotion(); refreshLaser(); refreshFixtureEditor(); };
        moveBox.setTooltip ("Trajectoire des lyres. AUTO : selon l'ambiance (huit, 4 coins, cercle lent, centre au drop). "
                            "= : comme le réglage général."_fr);
        moveBox.onChange = [this]
        {
            const int id = moveBox.getSelectedId();
            if (id == 1) // = : le look suit le réglage général
                rig.lookMotion[(size_t) motionTarget.getSelectedId() - 2].own = false;
            else
                editMotion().move = (Move) (id - 2);
            commit();
            refreshMotion();
        };
        for (int i = 0; i < (int) std::size (cycleBeats); ++i)
            cycleBox.addItem (cycleNames[i], i + 1);
        cycleBox.setTooltip ("Durée d'un tour, calée sur le tempo"_fr);
        cycleBox.onChange = [this] { editMotion().beats = cycleBeats[(size_t) juce::jmax (0, cycleBox.getSelectedId() - 1)]; commit(); refreshMotion(); };
        moveSlider.setTooltip ("Amplitude des mouvements des lyres (le réglage général règle aussi les lasers)"_fr);
        moveSlider.onValueChange = [this]
        {
            if (motionTarget.getSelectedId() <= 1)
                rig.movement = (float) moveSlider.getValue() / 100.0f;
            else
                editMotion().size = (float) moveSlider.getValue() / 100.0f;
            commit();
            refreshMotion();
        };
        for (auto* sl : { &aimPanSlider, &aimTiltSlider })
        {
            styleSlider (*sl);
            sl->setRange (-50.0, 50.0, 1.0);
            addAndMakeVisible (*sl);
        }
        aimPanSlider.setTextValueSuffix (" PAN");
        aimTiltSlider.setTextValueSuffix (" TILT");
        aimPanSlider.setTooltip ("Ou visent les lyres : décalage gauche / droite autour de leur position de repos (double-clic : 0)"_fr);
        aimTiltSlider.setTooltip ("Ou visent les lyres : décalage haut / bas (vers le public, le plafond, la boule...) (double-clic : 0)"_fr);
        aimPanSlider.setDoubleClickReturnValue (true, 0.0);
        aimTiltSlider.setDoubleClickReturnValue (true, 0.0);
        aimPanSlider.onValueChange = [this] { editMotion().pan = (float) aimPanSlider.getValue() / 100.0f; commit(); refreshMotion(); };
        aimTiltSlider.onValueChange = [this] { editMotion().tilt = (float) aimTiltSlider.getValue() / 100.0f; commit(); refreshMotion(); };
        spreadButton.setClickingTogglesState (true);
        spreadButton.setTooltip ("Lyres décalées les unes des autres (vague) au lieu de bouger ensemble"_fr);
        spreadButton.onClick = [this] { editMotion().spread = spreadButton.getToggleState(); commit(); refreshMotion(); };
        styleButton (spreadButton);
        for (juce::Component* c : { (juce::Component*) &motionTarget, (juce::Component*) &moveBox, (juce::Component*) &cycleBox,
                                    (juce::Component*) &spreadButton })
            addAndMakeVisible (c);

        // Laser : UNE ligne. 1re liste = ce que fait le laser (CHORÉ, une FIGURE, un MOTIF, ÉTEINT, programmes du laser) ;
        // 2e = sa couleur (thème ou couleur fixe) ; 3e = selon le choix (RIGOLOS pour CHORÉ, FIGÉ pour un motif).
        // Général, ou propre au LOOK choisi sur la ligne LYRES.
        laserPatternBox.setTooltip ("Ce que fait le laser. CHORÉ : Prism choisit les figures selon la musique (calme, groove, montée, drop, "
                                    "rigolos). FIGURES : toujours celle-là (motif + mouvement + rotation). MOTIFS : un motif simple ; AUTO "
                                    "change toutes les 4 mesures (éteint en CALME). ÉTEINT : laser coupé dans ce look. AUTO / SON DU LASER : "
                                    "ses programmes intégrés. = GÉNÉRAL : comme le réglage général."_fr);
        laserPatternBox.onChange = [this]
        {
            const int id = laserPatternBox.getSelectedId();
            if (id == 1)
            {
                rig.lookLaser[(size_t) motionTarget.getSelectedId() - 2].own = false;
                commit();
                refreshLaser();
                return;
            }
            auto& l = editLaser();
            l.program = LaserLook::prismProgram;
            l.figure = LaserLook::figureNone;
            if (l.pattern == LaserLook::offPattern)
                l.pattern = LaserLook::autoPattern;
            if (id >= 20 && id < 20 + LaserLook::numChores)
                l.figure = -(id - 20) - 1; // CHORÉ ÉQUILIBRÉE, GROOVE, HYPNOSE, FOLIE
            else if (id >= myChoreIds && id < myChoreIds + (int) rig.laserChores.size())
                l.figure = -(LaserLook::customChoreBase + rig.laserChores[(size_t) (id - myChoreIds)].id); // MES CHORÉS
            else if (id >= myFigureIds && id < myFigureIds + (int) rig.laserFigures.size())
                l.figure = LaserLook::customFigureBase + rig.laserFigures[(size_t) (id - myFigureIds)].id; // MES FIGURES
            else if (id == 3)
                l.pattern = LaserLook::autoPattern;
            else if (id == 4)
                l.pattern = LaserLook::offPattern;
            else if (id == 5 || id == 6)
                l.program = id == 5 ? LaserLook::autoProgram : LaserLook::soundProgram;
            else if (id >= 1000)
                l.pattern = id - 1000;
            else if (id >= 100)
                l.figure = id - 100 + 1;
            commit();
            refreshLaser();
        };
        laserColourBox.setTooltip ("Couleur du laser. SUIT LES LUMIÈRES : la couleur des PAR et des lyres. THÈMES (figures et CHORÉ) : une "
                                   "couleur au calme, deux qui alternent en groove et en montée, multicolore au début du drop. COULEUR "
                                   "FIXE : toujours celle-là."_fr);
        laserColourBox.onChange = [this]
        {
            const int id = laserColourBox.getSelectedId();
            auto& l = editLaser();
            l.colour = id >= 100 ? id - 100 : 0;
            l.theme = id >= 10 && id < 100 ? id - 10 : 0;
            commit();
            refreshLaser();
        };
        laserStillButton.setClickingTogglesState (true);
        laserStillButton.setTooltip ("Motif figé : au centre, sans rotation ni balancement, taille fixe"_fr);
        laserStillButton.onClick = [this] { editLaser().still = laserStillButton.getToggleState(); commit(); refreshLaser(); };
        styleButton (laserStillButton);
        laserFunBox.addItem ("RIGOLOS : JAMAIS", 1);
        laserFunBox.addItem ("RIGOLOS : RARES", 2);
        laserFunBox.addItem ("RIGOLOS : SOUVENT", 3);
        laserFunBox.setTooltip ("CHORÉ : un cochon, un cœur, une autruche qui court... pendant 2 à 4 temps, au groove seulement (jamais au drop). "
                                "RARES : environ une fois toutes les 32 mesures ; SOUVENT : toutes les 8 mesures."_fr);
        laserFunBox.onChange = [this] { editLaser().fun = juce::jmax (0, laserFunBox.getSelectedId() - 1); commit(); refreshLaser(); };
        styleSlider (laserSizeSlider);
        laserSizeSlider.setRange (30.0, 200.0, 5.0);
        laserSizeSlider.setTextValueSuffix (" % TAILLE");
        laserSizeSlider.setTooltip ("Taille des figures et des chorés. Prism égalise les 128 motifs (un petit cercle est agrandi, une grande "
                                    "nappe réduite) ; ce réglage les agrandit ou les réduit tous."_fr);
        laserSizeSlider.onValueChange = [this] { editLaser().size = juce::roundToInt (laserSizeSlider.getValue()); commit(); };
        addAndMakeVisible (laserSizeSlider);
        // Éditeurs FIGURES / CHORÉS (fenêtre LASER) : figures et chorés perso, aperçu sur le vrai laser
        for (auto* b : { &figuresButton, &choresButton })
        {
            styleButton (*b);
            addAndMakeVisible (*b);
        }
        figuresButton.setTooltip ("Éditeur de figures : un des 128 motifs du laser + ses gestes (taille, rotation, bascules 3D, position, "
                                  "dessin, pointillés, couleur), fixes, en mouvement sur le tempo ou sur la musique. Aperçu sur le laser."_fr);
        choresButton.setTooltip ("Éditeur de chorés : pour chaque moment (CALME, GROOVE, MONTÉE, DROP, BREAK), les figures à jouer, leur "
                                 "cadence, la couleur, la réaction au kick. Aperçu sur le laser."_fr);
        figuresButton.onClick = [this] { openLaserEditor (LaserEditorWindow::figuresTab); };
        choresButton.onClick = [this] { openLaserEditor (LaserEditorWindow::choresTab); };
        for (juce::Component* c : { (juce::Component*) &laserPatternBox, (juce::Component*) &laserColourBox, (juce::Component*) &laserStillButton,
                                    (juce::Component*) &laserFunBox })
            addAndMakeVisible (c);

        for (auto* l : { &statusLabel, &portLabel, &styleLabel_, &looksLabel, &masterLabel, &moveLabel, &headsLabel, &aimLabel, &fixturesLabel, &nameLabel,
                         &profileLabel, &addressLabel, &panLabel, &tiltLabel, &monitorLabel, &styleNow, &fogLabel, &fogNow, &laserLabel, &laserHint,
                         &roleLabel, &targetLabel, &colourLabel, &groupLabel, &safetyLabel, &figureNow, &flashLabel })
        {
            styleLabel (*l);
            addAndMakeVisible (*l);
        }
        styleLabel (statusLabel, 12.0f, colours::text);
        styleLabel (laserHint, 10.0f);
        styleLabel (figureNow, 10.0f);
        laserHint.setMinimumHorizontalScale (0.7f);
        figureNow.setMinimumHorizontalScale (0.7f);
        portLabel.setText ("BOÎTIER"_fr, juce::dontSendNotification);
        styleLabel_.setText ("AMBIANCE", juce::dontSendNotification);
        looksLabel.setText ("PAR LOOK", juce::dontSendNotification);
        laserLabel.setText ("LASER", juce::dontSendNotification);
        laserHint.setText ({}, juce::dontSendNotification);
        roleLabel.setText ("DANS LE LOOK", juce::dontSendNotification);
        targetLabel.setText ("CIBLE", juce::dontSendNotification);
        colourLabel.setText ("SUR LA CIBLE", juce::dontSendNotification);
        groupLabel.setText ("GROUPE", juce::dontSendNotification);
        safetyLabel.setText ("SÉCURITÉ"_fr, juce::dontSendNotification);
        masterLabel.setText ("MASTER", juce::dontSendNotification);
        moveLabel.setText ("TAILLE", juce::dontSendNotification);
        headsLabel.setText ("LYRES", juce::dontSendNotification);
        aimLabel.setText ("VISÉE"_fr, juce::dontSendNotification);
        fixturesLabel.setText ("APPAREILS", juce::dontSendNotification);
        nameLabel.setText ("NOM", juce::dontSendNotification);
        profileLabel.setText ("PROFIL", juce::dontSendNotification);
        addressLabel.setText ("ADRESSE DMX", juce::dontSendNotification);
        panLabel.setText ("PAN REPOS", juce::dontSendNotification);
        tiltLabel.setText ("TILT REPOS", juce::dontSendNotification);
        monitorLabel.setText ("UNIVERS DMX (512 CANAUX)  -  CLIC : TAPER UNE VALEUR  -  CLIC DROIT : RENDRE À PRISM"_fr, juce::dontSendNotification);
        monitor.setOutput (&output);

        list.setModel (this);
        list.setRowHeight (24);
        list.setColour (juce::ListBox::backgroundColourId, colours::background);
        list.setColour (juce::ListBox::outlineColourId, colours::outline);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);
        addButton.onClick = [this] { addFixture(); };
        removeButton.onClick = [this] { removeFixture(); };
        testButton.onClick = [this] { setTest (testButton.getToggleState(), false); };
        profilesButton.onClick = [this] { openProfiles(); };
        channelsButton.onClick = [this] { openChannels(); };
        channelsButton.setTooltip ("Un curseur par canal de l'appareil choisi, pour découvrir à la main ce que fait chaque canal"_fr);
        profilesButton.setTooltip ("Créer un profil pour un appareil qui n'est pas dans la liste (d'après son manuel)"_fr);

        nameBox.setFont (monoFont (12.0f, true));
        nameBox.onTextChange = [this] { if (auto* f = selected()) { f->name = nameBox.getText().substring (0, 24); commit(); list.repaint(); } };
        addAndMakeVisible (nameBox);
        profileBox.onChange = [this] { if (auto* f = selected()) { f->profile = profileBox.getText(); commit(); list.repaint(); } };
        addAndMakeVisible (profileBox);
        for (auto* s : { &addressSlider, &panSlider, &tiltSlider })
        {
            styleSlider (*s);
            addAndMakeVisible (*s);
        }
        addressSlider.setRange (1.0, 512.0, 1.0);
        addressSlider.setTooltip ("Adresse DMX de l'appareil (le premier canal, réglée sur l'appareil : d001, A001...)"_fr);
        panSlider.setRange (0.0, 100.0, 1.0);
        tiltSlider.setRange (0.0, 100.0, 1.0);
        panSlider.setTextValueSuffix (" %");
        tiltSlider.setTextValueSuffix (" %");
        addressSlider.onValueChange = [this] { if (auto* f = selected()) { f->address = (int) addressSlider.getValue(); commit(); list.repaint(); } };
        panSlider.onValueChange = [this] { if (auto* f = selected()) { f->panCentre = (float) panSlider.getValue() / 100.0f; commit(); } };
        tiltSlider.onValueChange = [this] { if (auto* f = selected()) { f->tiltCentre = (float) tiltSlider.getValue() / 100.0f; commit(); } };
        invertButton.onClick = [this] { if (auto* f = selected()) { f->invert = invertButton.getToggleState(); commit(); } };
        // Dans le LOOK choisi (ligne LYRES) : rôle, cible, couleur et niveau sur la cible
        roleBox.addItem ("SUIT LE LOOK", 1);
        roleBox.addItem ("FIXE SUR LA CIBLE", 2);
        roleBox.addItem ("ÉTEINT"_fr, 3);
        roleBox.addItem ("TOUR DES CIBLES", 4);
        roleBox.setTooltip ("Ce que fait cet appareil dans le LOOK choisi sur la ligne LYRES. SUIT LE LOOK : ambiance et trajectoire "
                            "comme les autres. FIXE SUR LA CIBLE : une lyre vise la cible choisie à droite, dans sa COULEUR et à son NIVEAU, "
                            "sans bouger ni clignoter ; un laser reste allumé, figé. ÉTEINT : l'appareil ne s'allume pas dans ce look. "
                            "TOUR DES CIBLES : une cible réglée par mesure."_fr);
        roleBox.onChange = [this] { editPart ([this] (LookPart& lp) { lp.role = (uint8_t) juce::jmax (0, roleBox.getSelectedId() - 1); }); };
        for (int k = 0; k < numTargets; ++k)
            targetBox.addItem (targetName (k), k + 1);
        targetBox.setTooltip ("Cible : où vise la lyre dans ce look (et celle que règlent PAN / TILT / VISER en dessous). "
                              "Chaque lyre a sa propre position pour chaque cible."_fr);
        targetBox.onChange = [this]
        {
            editTarget = juce::jmax (0, targetBox.getSelectedId() - 1);
            editPart ([this] (LookPart& lp) { lp.target = (uint8_t) editTarget; });
            output.testTarget.store (editTarget);
            refreshFixtureEditor();
        };
        for (int c = 0; c < numAimColours; ++c)
            colourBox.addItem (aimColourName (c), c + 1);
        colourBox.setTooltip ("Couleur de l'appareil sur sa cible (PALETTE 1 à 3 : les couleurs de la palette des visuels)"_fr);
        colourBox.onChange = [this] { editPart ([this] (LookPart& lp) { lp.colour = (uint8_t) juce::jmax (0, colourBox.getSelectedId() - 1); }); };
        levelSlider.setRange (5.0, 100.0, 5.0);
        levelSlider.setTextValueSuffix (" % NIVEAU");
        levelSlider.setTooltip ("Niveau de l'appareil sur sa cible"_fr);
        levelSlider.onValueChange = [this] { editPart ([this] (LookPart& lp) { lp.level = (uint8_t) juce::roundToInt (levelSlider.getValue()); }); };
        for (auto* sl : { &targetPanSlider, &targetTiltSlider, &levelSlider, &tiltMinSlider, &tiltMaxSlider })
        {
            styleSlider (*sl);
            addAndMakeVisible (*sl);
        }
        for (auto* sl : { &targetPanSlider, &targetTiltSlider, &tiltMinSlider, &tiltMaxSlider })
            sl->setRange (0.0, 100.0, 0.5);
        targetPanSlider.setTextValueSuffix (" PAN");
        targetTiltSlider.setTextValueSuffix (" TILT");
        targetPanSlider.setTooltip ("Position gauche / droite de la cible pour cette lyre. Allume VISER pour la régler."_fr);
        targetTiltSlider.setTooltip ("Position haut / bas de la cible pour cette lyre. Allume VISER pour la régler."_fr);
        auto aimChanged = [this]
        {
            if (auto* f = selected())
            {
                f->aimPan[(size_t) editTarget] = (float) targetPanSlider.getValue() / 100.0f;
                f->aimTilt[(size_t) editTarget] = (float) targetTiltSlider.getValue() / 100.0f;
                f->aimsSet = (uint8_t) (f->aimsSet | (1 << editTarget));
                commit();
            }
        };
        targetPanSlider.onValueChange = aimChanged;
        targetTiltSlider.onValueChange = aimChanged;
        aimTestButton.setClickingTogglesState (true);
        aimTestButton.setTooltip ("Viser : la lyre choisie va sur la cible choisie en blanc fixe (même pendant un blackout), pour régler "
                                  "PAN et TILT jusqu'à ce que le faisceau tombe dessus"_fr);
        aimTestButton.onClick = [this] { setTest (aimTestButton.getToggleState(), true); };
        // Groupes
        for (int g = 0; g <= numGroups; ++g)
            groupBox.addItem (groupName (g), g + 1);
        groupBox.setTooltip ("Groupe de l'appareil : GAUCHE et DROITE servent à l'ambiance GAUCHE-DROITE et aux flashs à la main (pads, "
                             "Launchpad, téléphone) ; COPIER AU GROUPE recopie ce réglage du look aux autres appareils du groupe."_fr);
        groupBox.onChange = [this] { if (auto* f = selected()) { f->group = juce::jmax (0, groupBox.getSelectedId() - 1); commit(); list.repaint(); refreshFixtureEditor(); } };
        copyGroupButton.setTooltip ("Recopie DANS LE LOOK (rôle, cible, couleur, niveau) et la SÉCURITÉ de cet appareil aux autres appareils de "
                                    "son groupe (les positions des cibles restent propres à chaque lyre)"_fr);
        copyGroupButton.onClick = [this] { copyToGroup(); };
        // Réaction : pour ne pas fatiguer une zone (bar, canapés...) tout en gardant les couleurs de l'ambiance
        for (int k = 0; k < numReactions; ++k)
            reactionBox.addItem ("RÉACTION : "_fr + juce::String (juce::CharPointer_UTF8 (reactionName (k))), k + 1);
        reactionBox.setTooltip ("SUIT TOUT : flashs, strobes et mouvements de l'ambiance. SANS FLASHS : garde les couleurs et les "
                                "mouvements, mais une lumière stable (ni pulsation, ni chenillard, ni strobe, même au pad STROBE). "
                                "AMBIANCE SEULE : couleurs seulement, lumière stable, la lyre reste sur sa position de repos. "
                                "Pour moins fatiguer une zone (bar, canapés...). Le réglage DANS LE LOOK (cible, éteint) et les "
                                "flashs de groupe tenus à la main restent prioritaires."_fr);
        reactionBox.onChange = [this] { if (auto* f = selected()) { f->reaction = juce::jlimit (0, numReactions - 1, reactionBox.getSelectedId() - 1); commit(); list.repaint(); } };
        // Sécurité public
        tiltMinSlider.textFromValueFunction = [] (double v) { return "MIN " + juce::String (v, 1) + " %"; };
        tiltMaxSlider.textFromValueFunction = [] (double v) { return "MAX " + juce::String (v, 1) + " %"; };
        tiltMinSlider.updateText();
        tiltMaxSlider.updateText();
        tiltMinSlider.setTooltip ("SÉCURITÉ PUBLIC : le tilt (lyre) ou la position haut / bas (laser) ne descend jamais sous cette valeur. "
                                  "Règle-la pour qu'aucun faisceau n'arrive à hauteur des yeux de la piste (essaie avec TESTER et VISER)."_fr);
        tiltMaxSlider.setTooltip ("SÉCURITÉ PUBLIC : le tilt (lyre) ou la position haut / bas (laser) ne monte jamais au-dessus de cette valeur."_fr);
        auto limitsChanged = [this] (bool minMoved)
        {
            if (auto* f = selected())
            {
                float lo = (float) tiltMinSlider.getValue() / 100.0f, hi = (float) tiltMaxSlider.getValue() / 100.0f;
                if (lo > hi)
                    (minMoved ? hi : lo) = minMoved ? lo : hi;
                f->tiltMin = lo;
                f->tiltMax = hi;
                commit();
                refreshFixtureEditor();
            }
        };
        tiltMinSlider.onValueChange = [limitsChanged] { limitsChanged (true); };
        tiltMaxSlider.onValueChange = [limitsChanged] { limitsChanged (false); };
        for (auto* b : { &aimTestButton, &copyGroupButton })
            styleButton (*b);
        for (juce::Component* c : { (juce::Component*) &roleBox, (juce::Component*) &targetBox, (juce::Component*) &colourBox,
                                    (juce::Component*) &aimTestButton, (juce::Component*) &groupBox, (juce::Component*) &copyGroupButton,
                                    (juce::Component*) &reactionBox })
            addAndMakeVisible (c);

        addAndMakeVisible (visualizer);
        addChildComponent (welcome);
        addAndMakeVisible (monitor);
        refreshPorts();
        refreshControls();
        startTimerHz (30);
        setSize (1220, 846);
    }

    ~LightsPage() override
    {
        stopTimer();
        channelsWindow.reset(); // rend les canaux tenus à la main
        laserEditor.reset();    // arrête l'aperçu sur le laser
        output.testFixture.store (-1);
        output.testAim.store (false);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::background);
        g.setColour (colours::panel);
        g.fillRect (settingsArea);
        g.fillRect (fixturesArea);
        g.setColour (colours::outline);
        g.drawRect (settingsArea);
        g.drawRect (fixturesArea);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        // Haut : boîtier, état, blackout ; ambiance, master, mouvement, lasers, strobe ; ambiance par look
        settingsArea = r.removeFromTop (226);
        auto s = settingsArea.reduced (10, 8);
        auto row = s.removeFromTop (28);
        portLabel.setBounds (row.removeFromLeft (70));
        portBox.setBounds (row.removeFromLeft (220));
        row.removeFromLeft (6);
        refreshButton.setBounds (row.removeFromLeft (30));
        row.removeFromLeft (12);
        blackoutButton.setBounds (row.removeFromRight (150));
        row.removeFromRight (12);
        statusLabel.setBounds (row);
        s.removeFromTop (8);
        row = s.removeFromTop (28);
        styleLabel_.setBounds (row.removeFromLeft (70));
        styleBox.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (8);
        styleNow.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (8);
        masterLabel.setBounds (row.removeFromLeft (56));
        masterSlider.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (14);
        lasersButton.setBounds (row.removeFromLeft (90));
        row.removeFromLeft (6);
        strobeButton.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (6);
        strobeNowButton.setBounds (row.removeFromLeft (90));
        row.removeFromLeft (14);
        flashLabel.setBounds (row.removeFromLeft (56));
        flashMinSlider.setBounds (row.removeFromLeft (105));
        row.removeFromLeft (6);
        flashMaxSlider.setBounds (row.removeFromLeft (105));
        s.removeFromTop (8);
        row = s.removeFromTop (28);
        looksLabel.setBounds (row.removeFromLeft (70));
        for (auto* b : bankButtons)
        {
            b->setBounds (row.removeFromLeft (48));
            row.removeFromLeft (4);
        }
        row.removeFromLeft (6);
        const int w = juce::jmin (130, row.getWidth() / 8);
        for (auto* box : lookBoxes)
        {
            box->setBounds (row.removeFromLeft (w - 6));
            row.removeFromLeft (6);
        }
        s.removeFromTop (8);
        row = s.removeFromTop (28);
        fogLabel.setBounds (row.removeFromLeft (70));
        fogModeBox.setBounds (row.removeFromLeft (120));
        row.removeFromLeft (8);
        fogLevelSlider.setBounds (row.removeFromLeft (140));
        row.removeFromLeft (8);
        fogPuffSlider.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (8);
        fogEverySlider.setBounds (row.removeFromLeft (160));
        row.removeFromLeft (8);
        fogDropButton.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (8);
        fogNowButton.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (10);
        fogNow.setBounds (row);
        s.removeFromTop (8);
        row = s.removeFromTop (28);
        headsLabel.setBounds (row.removeFromLeft (70));
        motionTarget.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (6);
        moveBox.setBounds (row.removeFromLeft (120));
        row.removeFromLeft (6);
        cycleBox.setBounds (row.removeFromLeft (120));
        row.removeFromLeft (14);
        moveLabel.setBounds (row.removeFromLeft (50));
        moveSlider.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (14);
        aimLabel.setBounds (row.removeFromLeft (46));
        aimPanSlider.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (6);
        aimTiltSlider.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (14);
        spreadButton.setBounds (row.removeFromLeft (100));
        s.removeFromTop (8);
        row = s.removeFromTop (28);
        laserLabel.setBounds (row.removeFromLeft (70));
        laserPatternBox.setBounds (row.removeFromLeft (250));
        row.removeFromLeft (6);
        laserColourBox.setBounds (row.removeFromLeft (180));
        row.removeFromLeft (6);
        {
            auto third = row.removeFromLeft (150);
            laserFunBox.setBounds (third);
            laserStillButton.setBounds (third.removeFromLeft (80));
        }
        row.removeFromLeft (6);
        laserSizeSlider.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (6);
        figuresButton.setBounds (row.removeFromLeft (84));
        row.removeFromLeft (4);
        choresButton.setBounds (row.removeFromLeft (84));
        row.removeFromLeft (10);
        // Deux lignes : réglage montré (général / look), puis la figure en cours
        laserHint.setBounds (row.removeFromTop (row.getHeight() / 2));
        figureNow.setBounds (row);

        r.removeFromTop (10);
        // Droite : appareils
        fixturesArea = r.removeFromRight (380);
        auto f = fixturesArea.reduced (10, 8);
        auto head = f.removeFromTop (26);
        fixturesLabel.setBounds (head.removeFromLeft (90));
        profilesButton.setBounds (head.removeFromRight (110));
        f.removeFromTop (6);
        auto buttons = f.removeFromBottom (28);
        addButton.setBounds (buttons.removeFromLeft (90));
        buttons.removeFromLeft (5);
        removeButton.setBounds (buttons.removeFromLeft (80));
        buttons.removeFromLeft (5);
        channelsButton.setBounds (buttons.removeFromRight (95));
        buttons.removeFromRight (5);
        testButton.setBounds (buttons);
        f.removeFromBottom (8);
        auto edit = f.removeFromBottom (10 * 30);
        auto line = [&edit] { auto l = edit.removeFromTop (27); edit.removeFromTop (3); return l; };
        auto half = [] (juce::Rectangle<int>& l) { return l.removeFromLeft (l.getWidth() / 2 - 3); };
        auto l1 = line();
        nameLabel.setBounds (l1.removeFromLeft (100));
        nameBox.setBounds (l1);
        auto l2 = line();
        profileLabel.setBounds (l2.removeFromLeft (100));
        profileBox.setBounds (l2);
        auto l3 = line();
        addressLabel.setBounds (l3.removeFromLeft (100));
        addressSlider.setBounds (l3);
        auto l4 = line();
        panLabel.setBounds (l4.removeFromLeft (100));
        panSlider.setBounds (half (l4));
        l4.removeFromLeft (6);
        invertButton.setBounds (l4);
        auto l5 = line();
        tiltLabel.setBounds (l5.removeFromLeft (100));
        tiltSlider.setBounds (half (l5));
        l5.removeFromLeft (6);
        reactionBox.setBounds (l5);
        auto lg = line();
        groupLabel.setBounds (lg.removeFromLeft (100));
        groupBox.setBounds (half (lg));
        lg.removeFromLeft (6);
        copyGroupButton.setBounds (lg);
        auto l6 = line();
        roleLabel.setBounds (l6.removeFromLeft (100));
        roleBox.setBounds (half (l6));
        l6.removeFromLeft (6);
        targetBox.setBounds (l6);
        auto lc = line();
        colourLabel.setBounds (lc.removeFromLeft (100));
        colourBox.setBounds (half (lc));
        lc.removeFromLeft (6);
        levelSlider.setBounds (lc);
        auto l7 = line();
        targetLabel.setBounds (l7.removeFromLeft (100));
        aimTestButton.setBounds (l7.removeFromRight (64));
        l7.removeFromRight (6);
        targetPanSlider.setBounds (half (l7));
        l7.removeFromLeft (6);
        targetTiltSlider.setBounds (l7);
        auto ls = line();
        safetyLabel.setBounds (ls.removeFromLeft (100));
        tiltMinSlider.setBounds (half (ls));
        ls.removeFromLeft (6);
        tiltMaxSlider.setBounds (ls);
        f.removeFromBottom (8);
        list.setBounds (f);

        // Gauche : visualiseur et moniteur DMX
        r.removeFromRight (10);
        auto mon = r.removeFromBottom (200);
        monitorLabel.setBounds (mon.removeFromTop (18));
        monitor.setBounds (mon);
        r.removeFromBottom (8);
        visualizer.setBounds (r);
        welcome.setBounds (r);
    }

private:
    Fixture* selected()
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < (int) rig.fixtures.size() ? &rig.fixtures[(size_t) row] : nullptr;
    }

    void commit() { output.setRig (rig); }

    void refreshPorts()
    {
        portBox.clear (juce::dontSendNotification);
        portBox.addItem ("SIMULATEUR", 1);
        int id = 2, selectedId = 1;
        auto ports = SerialPort::list();
        if (rig.port.isNotEmpty() && std::find (ports.begin(), ports.end(), rig.port.toStdString()) == ports.end())
            ports.push_back (rig.port.toStdString()); // port choisi mais absent (boîtier débranché) : on le garde
        for (const auto& name : ports)
        {
            portBox.addItem (name, id);
            if (rig.port == juce::String (name))
                selectedId = id;
            ++id;
        }
        portBox.setSelectedId (selectedId, juce::dontSendNotification);
    }

    void refreshControls()
    {
        styleBox.setSelectedId ((int) rig.style + 1, juce::dontSendNotification);
        for (int i = 0; i < 8; ++i)
        {
            const int look = shownBank * 8 + i + 1;
            lookBoxes[i]->setSelectedId (rig.lookStyle[(size_t) look - 1] + 1, juce::dontSendNotification);
            lookBoxes[i]->setTooltip ("Ambiance des lumières quand le LOOK "_fr + juce::String (look) + " est actif (= : l'ambiance générale)"_fr);
        }
        for (int b = 0; b < bankButtons.size(); ++b)
            bankButtons[b]->setToggleState (b == shownBank, juce::dontSendNotification);
        fogModeBox.setSelectedId (rig.fog.mode + 1, juce::dontSendNotification);
        fogLevelSlider.setValue (rig.fog.level * 100.0, juce::dontSendNotification);
        fogPuffSlider.setValue (rig.fog.puff, juce::dontSendNotification);
        fogEverySlider.setValue (rig.fog.every, juce::dontSendNotification);
        fogDropButton.setToggleState (rig.fog.beforeDrop, juce::dontSendNotification);
        masterSlider.setValue (rig.master * 100.0, juce::dontSendNotification);
        flashMinSlider.setValue (rig.flashMin * 100.0, juce::dontSendNotification);
        flashMaxSlider.setValue (rig.flashMax * 100.0, juce::dontSendNotification);
        refreshMotion();
        refreshLaser();
        lasersButton.setToggleState (rig.lasers, juce::dontSendNotification);
        strobeButton.setToggleState (rig.strobe, juce::dontSendNotification);
        profileBox.clear (juce::dontSendNotification);
        int id = 1;
        for (const auto& p : rig.allProfiles())
            profileBox.addItem (p.name, id++);
        list.updateContent();
        refreshFixtureEditor();
    }

    static constexpr float cycleBeats[] = { 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
    static constexpr const char* cycleNames[] = { "1/2 MESURE", "1 MESURE", "2 MESURES", "4 MESURES", "8 MESURES" };

    /** Mouvement en cours de réglage ; un LOOK qui suivait le général en part (copie) dès qu'on le change. */
    Motion& editMotion()
    {
        const int target = motionTarget.getSelectedId() - 1;
        if (target <= 0)
            return rig.motion;
        auto& m = rig.lookMotion[(size_t) target - 1];
        if (! m.own)
        {
            m = rig.motion;
            m.size = rig.movement;
            m.own = true;
        }
        return m;
    }

    void refreshMotion()
    {
        const int target = motionTarget.getSelectedId() - 1;
        const bool look = target >= 1;
        const Motion& m = look ? rig.motionFor (target) : rig.motion;
        moveBox.clear (juce::dontSendNotification);
        if (look)
            moveBox.addItem ("= GÉNÉRAL"_fr, 1);
        for (int i = 0; i < (int) Move::numMoves; ++i)
            moveBox.addItem (moveName ((Move) i), i + 2);
        moveBox.setSelectedId (look && ! m.own ? 1 : (int) m.move + 2, juce::dontSendNotification);
        int cycle = 3;
        for (int i = 0; i < (int) std::size (cycleBeats); ++i)
            if (std::abs (cycleBeats[i] - m.beats) < 0.01f)
                cycle = i + 1;
        cycleBox.setSelectedId (cycle, juce::dontSendNotification);
        moveSlider.setValue ((m.own ? m.size : rig.movement) * 100.0, juce::dontSendNotification);
        aimPanSlider.setValue (m.pan * 100.0, juce::dontSendNotification);
        aimTiltSlider.setValue (m.tilt * 100.0, juce::dontSendNotification);
        spreadButton.setToggleState (m.spread, juce::dontSendNotification);
        const bool moving = m.move != Move::fixed;
        cycleBox.setEnabled (moving && m.move != Move::autoMove);
        moveSlider.setEnabled (moving);
        spreadButton.setEnabled (moving && m.move != Move::autoMove);
        // Un look qui suit le général est montré en retrait
        for (juce::Component* c : { (juce::Component*) &cycleBox, (juce::Component*) &moveSlider, (juce::Component*) &aimPanSlider,
                                    (juce::Component*) &aimTiltSlider, (juce::Component*) &spreadButton })
            c->setAlpha (look && ! m.own ? 0.55f : 1.0f);
    }

    /** Laser en cours de réglage ; un LOOK qui suivait le général en part (copie) dès qu'on le change. */
    LaserLook& editLaser()
    {
        const int target = motionTarget.getSelectedId() - 1;
        if (target <= 0)
            return rig.laser;
        auto& l = rig.lookLaser[(size_t) target - 1];
        if (! l.own)
        {
            l = rig.laser;
            l.own = true;
        }
        return l;
    }

    void refreshLaser()
    {
        const int target = motionTarget.getSelectedId() - 1;
        const bool look = target >= 1;
        const bool followsGeneral = look && ! rig.lookLaser[(size_t) target - 1].own;
        const LaserLook& l = look ? rig.laserFor (target) : rig.laser;

        // Ce que permettent les lasers du rig : nombre de motifs (FAMILLE × MOTIF si le profil a un canal LASER FAMILLE),
        // couleurs nommées (canal COULEUR à 7 positions : celles du KUB 1500 RGB)
        int numPatterns = 0, patSteps = 16;
        bool family = false, kubColours = false;
        for (const auto& fx : rig.fixtures)
            if (const auto* p = rig.findProfile (fx.profile); p != nullptr && p->kind == Kind::laser)
            {
                int pat = 0, fam = 1;
                for (const auto& c : p->channels)
                {
                    if (c.role == Role::laserPattern)
                        pat = c.numSteps (16);
                    else if (c.role == Role::laserFamily)
                        fam = c.numSteps (8);
                    else if (c.role == Role::laserColor && c.steps == 7)
                        kubColours = true;
                }
                if (pat * fam > numPatterns)
                {
                    numPatterns = pat * fam;
                    patSteps = juce::jmax (1, pat);
                    family = fam > 1;
                }
            }
        numPatterns = juce::jlimit (1, LaserLook::maxPatterns, numPatterns > 0 ? numPatterns : 16);

        // 1. Ce que fait le laser
        laserPatternBox.clear (juce::dontSendNotification);
        if (look)
            laserPatternBox.addItem ("= GÉNÉRAL"_fr, 1);
        laserPatternBox.addSectionHeading ("CHORÉS (SELON LA MUSIQUE)"_fr);
        static const char* choreHints[] = { "ÉQUILIBRÉE", "GROOVE (CHANGE PEU, TAPE FORT)", "HYPNOSE (LENTE, ONDULE)", "FOLIE (UN MOTIF PAR TEMPS)" };
        for (int k = 0; k < LaserLook::numChores; ++k)
            laserPatternBox.addItem ("CHORÉ "_fr + juce::String (juce::CharPointer_UTF8 (choreHints[k])), 20 + k);
        // Chorés et figures faites dans la fenêtre LASER (boutons CHORÉS... / FIGURES...)
        if (! rig.laserChores.empty())
        {
            laserPatternBox.addSectionHeading ("MES CHORÉS"_fr);
            for (int k = 0; k < (int) rig.laserChores.size() && k < 1000; ++k)
                laserPatternBox.addItem ("CHORÉ "_fr + rig.laserChores[(size_t) k].name, myChoreIds + k);
        }
        if (! rig.laserFigures.empty())
        {
            laserPatternBox.addSectionHeading ("MES FIGURES");
            for (int k = 0; k < (int) rig.laserFigures.size() && k < 1000; ++k)
                laserPatternBox.addItem (rig.laserFigures[(size_t) k].name, myFigureIds + k);
        }
        static const char* sections[] = { "FIGURES CALMES", "FIGURES GROOVE", "FIGURES MONTÉE", "FIGURES DROP", "RIGOLOS" };
        for (int m = 0; m < numMoments; ++m)
        {
            laserPatternBox.addSectionHeading (juce::String (juce::CharPointer_UTF8 (sections[m])));
            for (int k = 0; k < numLaserFigures; ++k)
                if (laserFigures[k].moment == m)
                    laserPatternBox.addItem (juce::String (juce::CharPointer_UTF8 (laserFigures[k].name)) + (laserFigures[k].unsafeY ? " (!)" : ""), 100 + k);
        }
        laserPatternBox.addSectionHeading ("MOTIFS");
        laserPatternBox.addItem ("MOTIF AUTO", 3);
        for (int i = 1; i <= juce::jmax (numPatterns, l.pattern); ++i)
            laserPatternBox.addItem ("MOTIF " + juce::String (i)
                                         + (family ? "  (F" + juce::String ((i - 1) / patSteps + 1) + " M" + juce::String ((i - 1) % patSteps + 1) + ")"
                                                   : juce::String()),
                                     1000 + i);
        laserPatternBox.addSectionHeading ("AUTRES");
        laserPatternBox.addItem ("ÉTEINT"_fr, 4);
        laserPatternBox.addItem ("AUTO DU LASER (SON PROGRAMME)", 5);
        laserPatternBox.addItem ("SON DU LASER (SON MICRO)", 6);
        const bool byPrism = l.program == LaserLook::prismProgram;
        auto myIndex = [&] (int fig) -> int
        {
            const int id = LaserLook::customId (fig);
            if (LaserLook::isCustomChore (fig))
            {
                for (int k = 0; k < (int) rig.laserChores.size(); ++k)
                    if (rig.laserChores[(size_t) k].id == id)
                        return myChoreIds + k;
            }
            else if (LaserLook::isCustomFigure (fig))
                for (int k = 0; k < (int) rig.laserFigures.size(); ++k)
                    if (rig.laserFigures[(size_t) k].id == id)
                        return myFigureIds + k;
            return 3; // disparue (session d'un autre ordinateur) : le moteur joue le MOTIF AUTO
        };
        const int what = followsGeneral ? 1
                         : l.program == LaserLook::autoProgram ? 5
                         : l.program == LaserLook::soundProgram ? 6
                         : l.pattern == LaserLook::offPattern ? 4
                         : LaserLook::choreIndex (l.figure) >= 0 ? 20 + LaserLook::choreIndex (l.figure)
                         : LaserLook::isCustomChore (l.figure) || LaserLook::isCustomFigure (l.figure) ? myIndex (l.figure)
                         : l.figure > 0 ? 100 + l.figure - 1
                         : l.pattern == LaserLook::autoPattern ? 3
                                                               : 1000 + l.pattern;
        laserPatternBox.setSelectedId (what, juce::dontSendNotification);

        // 2. Couleur : SUIT LES LUMIÈRES, thèmes (figures et CHORÉ), couleur fixe
        const bool figures = byPrism && l.pattern != LaserLook::offPattern && l.figure != LaserLook::figureNone;
        laserColourBox.clear (juce::dontSendNotification);
        laserColourBox.addItem ("SUIT LES LUMIÈRES"_fr, 10);
        if (figures)
        {
            laserColourBox.addSectionHeading ("THÈMES"_fr);
            for (int k = 1; k < numLaserThemes; ++k)
                laserColourBox.addItem ("THÈME "_fr + juce::String (juce::CharPointer_UTF8 (laserThemes[k].name)), 10 + k);
        }
        laserColourBox.addSectionHeading ("COULEUR FIXE");
        static const char* kubNames[] = { "BLANC", "ROUGE", "JAUNE", "VERT", "BLEU CLAIR", "BLEU FONCÉ", "ROSE" };
        const int numColours = kubColours ? 7 : LaserLook::numColours;
        for (int i = 1; i <= juce::jmax (numColours, l.colour); ++i)
            laserColourBox.addItem (kubColours && i <= 7 ? juce::String (juce::CharPointer_UTF8 (kubNames[i - 1])) : "COULEUR " + juce::String (i), 100 + i);
        laserColourBox.setSelectedId (l.colour > 0 ? 100 + l.colour : (figures && l.theme > 0 ? 10 + l.theme : 10), juce::dontSendNotification);

        // 3. Selon le choix : RIGOLOS (CHORÉ), FIGÉ (un motif)
        laserFunBox.setSelectedId (l.fun + 1, juce::dontSendNotification);
        laserStillButton.setToggleState (l.still, juce::dontSendNotification);
        const bool chore = byPrism && l.pattern != LaserLook::offPattern && (LaserLook::choreIndex (l.figure) >= 0 || LaserLook::isCustomChore (l.figure));
        const bool motif = byPrism && l.pattern != LaserLook::offPattern && l.figure == LaserLook::figureNone;
        laserFunBox.setVisible (chore);
        {
            // HYPNOSE : jamais de rigolos ; FOLIE : souvent (fixé par la choré)
            const int ci = LaserLook::choreIndex (l.figure);
            const int forced = ci >= 0 && ci < numLaserChores ? laserChores[ci].fun : -1;
            laserFunBox.setEnabled (forced < 0);
            if (forced >= 0)
                laserFunBox.setSelectedId (forced + 1, juce::dontSendNotification);
        }
        laserSizeSlider.setVisible (byPrism && l.pattern != LaserLook::offPattern && l.figure != LaserLook::figureNone);
        laserSizeSlider.setValue (l.size, juce::dontSendNotification);
        laserStillButton.setVisible (motif);
        laserColourBox.setVisible (byPrism && l.pattern != LaserLook::offPattern);
        for (juce::Component* c : { (juce::Component*) &laserColourBox, (juce::Component*) &laserStillButton, (juce::Component*) &laserFunBox,
                                    (juce::Component*) &laserSizeSlider })
            c->setAlpha (followsGeneral ? 0.55f : 1.0f);
        laserHint.setText (! byPrism ? juce::String ("LE LASER JOUE SEUL"_fr)
                                     : look ? "LOOK " + juce::String (target) + (followsGeneral ? " = GÉNÉRAL"_fr : juce::String())
                                            : juce::String ("GÉNÉRAL (UN LOOK : LIGNE LYRES)"_fr),
                           juce::dontSendNotification);
    }

    /** Change le réglage de l'appareil choisi dans le LOOK choisi sur la ligne LYRES. */
    template <typename Fn>
    void editPart (Fn&& change)
    {
        const int look = motionTarget.getSelectedId() - 1;
        if (auto* f = selected(); f != nullptr && look >= 1)
        {
            change (f->look[(size_t) look - 1]);
            commit();
        }
    }

    /** COPIER AU GROUPE : réglage du look (tous les looks) et sécurité vers les autres appareils du groupe. */
    void copyToGroup()
    {
        const auto* f = selected();
        if (f == nullptr || f->group == 0)
            return;
        const Fixture source = *f;
        for (auto& other : rig.fixtures)
            if (other.group == source.group)
            {
                other.look = source.look;
                other.tiltMin = source.tiltMin;
                other.tiltMax = source.tiltMax;
                other.reaction = source.reaction;
            }
        commit();
    }

    /** TESTER (blanc qui clignote, position de repos) ou VISER (blanc fixe sur la CIBLE) l'appareil choisi. */
    void setTest (bool on, bool aim)
    {
        (aim ? testButton : aimTestButton).setToggleState (false, juce::dontSendNotification);
        output.testAim.store (on && aim);
        output.testFixture.store (on ? list.getSelectedRow() : -1);
    }

    void refreshFixtureEditor()
    {
        auto* f = selected();
        for (juce::Component* c : { (juce::Component*) &nameBox, (juce::Component*) &profileBox, (juce::Component*) &addressSlider,
                                    (juce::Component*) &panSlider, (juce::Component*) &tiltSlider, (juce::Component*) &invertButton,
                                    (juce::Component*) &removeButton, (juce::Component*) &testButton, (juce::Component*) &roleBox,
                                    (juce::Component*) &targetBox, (juce::Component*) &colourBox, (juce::Component*) &levelSlider,
                                    (juce::Component*) &targetPanSlider, (juce::Component*) &targetTiltSlider, (juce::Component*) &aimTestButton,
                                    (juce::Component*) &groupBox, (juce::Component*) &copyGroupButton, (juce::Component*) &tiltMinSlider,
                                    (juce::Component*) &tiltMaxSlider, (juce::Component*) &reactionBox })
            c->setEnabled (f != nullptr);
        if (f == nullptr)
            return;
        const int look = motionTarget.getSelectedId() - 1;
        roleBox.setEnabled (look >= 1);
        colourBox.setEnabled (look >= 1);
        levelSlider.setEnabled (look >= 1);
        if (look >= 1)
        {
            const auto& lp = f->look[(size_t) look - 1];
            roleBox.setSelectedId (lp.role + 1, juce::dontSendNotification);
            editTarget = lp.target;
            colourBox.setSelectedId (lp.colour + 1, juce::dontSendNotification);
            levelSlider.setValue (lp.level, juce::dontSendNotification);
        }
        else
        {
            roleBox.setSelectedId (0, juce::dontSendNotification);
            roleBox.setTextWhenNothingSelected ("CHOISIS UN LOOK (LYRES)");
        }
        targetBox.setSelectedId (editTarget + 1, juce::dontSendNotification);
        output.testTarget.store (editTarget);
        roleLabel.setText (look >= 1 ? "DANS LOOK " + juce::String (look) : juce::String ("DANS LE LOOK"), juce::dontSendNotification);
        targetPanSlider.setValue (f->aimPan[(size_t) editTarget] * 100.0, juce::dontSendNotification);
        targetTiltSlider.setValue (f->aimTilt[(size_t) editTarget] * 100.0, juce::dontSendNotification);
        groupBox.setSelectedId (f->group + 1, juce::dontSendNotification);
        copyGroupButton.setEnabled (f->group > 0);
        tiltMinSlider.setValue (f->tiltMin * 100.0, juce::dontSendNotification);
        tiltMaxSlider.setValue (f->tiltMax * 100.0, juce::dontSendNotification);
        nameBox.setText (f->name, juce::dontSendNotification);
        int id = 1;
        for (const auto& p : rig.allProfiles())
        {
            if (p.name == f->profile)
                profileBox.setSelectedId (id, juce::dontSendNotification);
            ++id;
        }
        addressSlider.setValue (f->address, juce::dontSendNotification);
        panSlider.setValue (f->panCentre * 100.0, juce::dontSendNotification);
        tiltSlider.setValue (f->tiltCentre * 100.0, juce::dontSendNotification);
        invertButton.setToggleState (f->invert, juce::dontSendNotification);
        const auto* p = rig.findProfile (f->profile);
        const bool moving = p != nullptr && p->has (Role::pan);
        panSlider.setEnabled (moving);
        tiltSlider.setEnabled (moving);
        invertButton.setEnabled (moving);
        targetPanSlider.setEnabled (moving);
        targetTiltSlider.setEnabled (moving);
        aimTestButton.setEnabled (moving);
        targetBox.setEnabled (moving);
        const bool laser = p != nullptr && p->kind == Kind::laser;
        safetyLabel.setText (laser ? "SÉCURITÉ Y"_fr : juce::String ("SÉCURITÉ TILT"_fr), juce::dontSendNotification);
        tiltMinSlider.setEnabled (moving || laser);
        tiltMaxSlider.setEnabled (moving || laser);
        reactionBox.setSelectedId (f->reaction + 1, juce::dontSendNotification);
        reactionBox.setEnabled (p != nullptr && p->kind != Kind::laser && p->kind != Kind::fog);
    }

    void addFixture()
    {
        // Choix du profil, puis adresse libre juste après le dernier appareil
        juce::PopupMenu menu;
        const auto profiles = rig.allProfiles();
        for (size_t i = 0; i < profiles.size(); ++i)
            menu.addItem ((int) i + 1, profiles[i].name + "  (" + juce::String ((int) profiles[i].channels.size()) + " CH)");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addButton), [this, profiles] (int result)
        {
            if (result <= 0)
                return;
            appendFixture (profiles[(size_t) result - 1]);
            commit();
            list.updateContent();
            list.selectRow ((int) rig.fixtures.size() - 1);
        });
    }

    /** Ajoute un appareil de ce profil, à l'adresse libre juste après le dernier (sans valider). */
    void appendFixture (const Profile& p)
    {
        int next = 1;
        for (const auto& f : rig.fixtures)
            if (const auto* fp = rig.findProfile (f.profile))
                next = juce::jmax (next, f.address + (int) fp->channels.size());
        Fixture f;
        f.profile = p.name;
        f.address = juce::jlimit (1, 512, next);
        int sameKind = 1;
        for (const auto& other : rig.fixtures)
            if (const auto* op = rig.findProfile (other.profile); op != nullptr && op->kind == p.kind)
                ++sameKind;
        f.name = juce::String (p.kind == Kind::movingHead ? "LYRE " : p.kind == Kind::laser ? "LASER " : p.kind == Kind::fog ? "FUMÉE "_fr
                                 : p.kind == Kind::par ? "PAR " : p.name.upToFirstOccurrenceOf (" ", true, false))
                 + juce::String (sameKind);
        rig.fixtures.push_back (f);
    }

    void addKit (const LightsWelcome::Kit& kit)
    {
        for (const auto& name : kit.profiles)
            if (const auto* p = rig.findProfile (name))
                appendFixture (*p);
        commit();
        list.updateContent();
        list.selectRow (0);
        welcome.setVisible (rig.fixtures.empty());
    }

    void removeFixture()
    {
        const int row = list.getSelectedRow();
        if (row < 0 || row >= (int) rig.fixtures.size())
            return;
        rig.fixtures.erase (rig.fixtures.begin() + row);
        output.testFixture.store (-1);
        output.testAim.store (false);
        testButton.setToggleState (false, juce::dontSendNotification);
        aimTestButton.setToggleState (false, juce::dontSendNotification);
        commit();
        list.updateContent();
        list.selectRow (juce::jmin (row, (int) rig.fixtures.size() - 1));
        refreshFixtureEditor();
    }

    // LaserEditorHost : la fenêtre LASER (figures et chorés perso)
    Rig& laserRig() override { return rig; }
    void laserRigChanged() override
    {
        commit();
        refreshLaser();
    }
    int laserRigVersion() const override { return rigVersion; }
    juce::String laserUseTarget() const override
    {
        const int target = motionTarget.getSelectedId() - 1;
        return target >= 1 ? "LOOK " + juce::String (target) : juce::String ("GÉNÉRAL"_fr);
    }
    void useLaser (int figureRef) override
    {
        auto& l = editLaser();
        l.program = LaserLook::prismProgram;
        if (l.pattern == LaserLook::offPattern)
            l.pattern = LaserLook::autoPattern;
        l.figure = figureRef;
        commit();
        refreshLaser();
    }

    void openLaserEditor (int tab)
    {
        // Ce que joue déjà la ligne LASER est ouvert directement
        const auto& l = rig.laserFor (motionTarget.getSelectedId() - 1);
        const int id = (tab == LaserEditorWindow::figuresTab && LaserLook::isCustomFigure (l.figure))
                               || (tab == LaserEditorWindow::choresTab && LaserLook::isCustomChore (l.figure))
                           ? LaserLook::customId (l.figure)
                           : 0;
        if (laserEditor == nullptr)
        {
            auto safe = juce::Component::SafePointer<LightsPage> (this);
            laserEditor = std::make_unique<LaserEditorWindow> (static_cast<LaserEditorHost&> (*this), output, [safe]
            {
                juce::MessageManager::callAsync ([safe]
                {
                    if (safe != nullptr)
                        safe->laserEditor.reset();
                });
            });
            laserEditor->setVisible (true);
        }
        laserEditor->showTab (tab, id);
        laserEditor->toFront (true);
    }

    void openChannels()
    {
        const int row = juce::jmax (0, list.getSelectedRow());
        if (channelsWindow != nullptr)
        {
            if (auto* p = channelsWindow->panel())
                p->refreshFixtures (row);
            channelsWindow->toFront (true);
            return;
        }
        auto safe = juce::Component::SafePointer<LightsPage> (this);
        channelsWindow = std::make_unique<ChannelsWindow> (new ChannelsPanel (output, [this] { return rig; }, row), [safe]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe != nullptr)
                    safe->channelsWindow.reset();
            });
        });
        channelsWindow->setVisible (true);
    }

    void openProfiles()
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new ProfileEditor (rig, [safe = juce::Component::SafePointer<LightsPage> (this)] (Rig updated)
        {
            if (safe == nullptr)
                return;
            // Seuls les profils (et les appareils renommés avec eux) viennent de l'éditeur
            safe->rig.customProfiles = updated.customProfiles;
            for (size_t i = 0; i < safe->rig.fixtures.size() && i < updated.fixtures.size(); ++i)
                safe->rig.fixtures[i].profile = updated.fixtures[i].profile;
            safe->commit();
            safe->refreshControls();
        }));
        o.dialogTitle = "PRISM LIVE - Profils d'appareils";
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }

    // ListBoxModel
    int getNumRows() override { return (int) rig.fixtures.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected) override
    {
        if (row < 0 || row >= (int) rig.fixtures.size())
            return;
        const auto& f = rig.fixtures[(size_t) row];
        if (isSelected)
            g.fillAll (colours::accentDim);
        const auto* p = rig.findProfile (f.profile);
        const bool overlap = row < (int) lastViews.size() && lastViews[(size_t) row].overlaps;
        g.setFont (monoFont (11.0f, true));
        g.setColour (overlap ? juce::Colour (0xffff3b5c) : colours::highlight);
        g.drawText (juce::String (f.address).paddedLeft ('0', 3), 6, 0, 36, height, juce::Justification::centredLeft);
        g.setColour (colours::text);
        g.drawText (f.name, 46, 0, 110, height, juce::Justification::centredLeft, true);
        g.setColour (p != nullptr ? colours::textDim : juce::Colour (0xffff3b5c));
        const juce::String calm = f.reaction != reactAll ? juce::String (juce::CharPointer_UTF8 (reactionName (f.reaction))) + " - " : juce::String();
        g.drawText (calm + (p != nullptr ? f.profile : juce::String ("PROFIL INTROUVABLE")), 160, 0, width - 164, height,
                    juce::Justification::centredLeft, true);
    }
    void selectedRowsChanged (int row) override
    {
        refreshFixtureEditor();
        if (testButton.getToggleState() || aimTestButton.getToggleState())
            output.testFixture.store (row);
    }

    void timerCallback() override
    {
        // Le réglage des lyres suit le look actif
        if (const int look = processor.activeLook(); look != seenLook)
        {
            seenLook = look;
            if (look >= 1 && (look - 1) / 8 != shownBank)
            {
                shownBank = (look - 1) / 8;
                refreshControls();
            }
            if (look >= 1 && motionTarget.getSelectedId() != 1)
            {
                motionTarget.setSelectedId (look + 1, juce::dontSendNotification);
                refreshMotion();
                refreshLaser();
                refreshFixtureEditor();
            }
        }
        // Une session rechargée ailleurs (ouverture de l'appli) : on relit
        if (const int v = processor.lightsVersion.load(); v != seenLightsVersion)
        {
            seenLightsVersion = v;
            output.reloadFromProcessor();
            rig = output.getRig();
            ++rigVersion; // la fenêtre LASER relit ses listes
            refreshControls();
        }
        if (welcome.isVisible() != rig.fixtures.empty())
            welcome.setVisible (rig.fixtures.empty());
        const auto snap = output.snapshot();
        lastViews = snap.views;
        visualizer.update (snap, rig);
        monitor.update (snap.universe, snap.views);

        juce::String text = snap.message;
        auto colour = colours::textDim;
        if (snap.status == DmxOutput::Status::sending)
        {
            text << "  " << juce::String (juce::roundToInt (snap.fps)) << " TRAMES/S";
            colour = colours::accentBright;
        }
        else if (snap.status == DmxOutput::Status::error)
            colour = juce::Colour (0xffff3b5c);
        if (text != statusLabel.getText())
            statusLabel.setText (text, juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId, colour);
        const bool bo = processor.lightsBlackout.load();
        blackoutButton.setToggleState (bo, juce::dontSendNotification);
        blackoutButton.setButtonText (bo ? "BLACKOUT (B)" : "BLACKOUT (B)");
        const juce::String now = juce::String ("EN COURS : ") + styleName (snap.style);
        if (now != styleNow.getText())
            styleNow.setText (now, juce::dontSendNotification);
        {
            // CHORÉ / FIGURE du laser : moment de la musique et figure en cours
            static const char* moments[] = { "CALME", "GROOVE", "MONTÉE", "DROP", "RIGOLO" };
            juce::String fig;
            if (snap.laserFigure >= 0)
            {
                const auto* mine = LaserLook::isCustomFigure (snap.laserFigure) ? rig.findFigure (LaserLook::customId (snap.laserFigure)) : nullptr;
                fig << (snap.laserPreview ? "APERÇU : "_fr : juce::String ("EN COURS : "))
                    << (mine != nullptr ? mine->name
                        : snap.laserFigure < numLaserFigures ? juce::String (juce::CharPointer_UTF8 (laserFigures[snap.laserFigure].name))
                        : snap.laserFigure == numLaserFigures ? juce::String ("4-3-2-1")
                                                              : juce::String ("APERÇU"_fr))
                    << (snap.laserPreview ? juce::String()
                                          : "  (" + juce::String (juce::CharPointer_UTF8 (moments[juce::jlimit (0, 4, snap.laserMoment)])) + ")");
            }
            if (fig != figureNow.getText())
                figureNow.setText (fig, juce::dontSendNotification);
        }
        const juce::String fogText = snap.fog > 0.0f ? "FUME " + juce::String (juce::roundToInt (snap.fog * 100.0f)) + " %" : juce::String();
        if (fogText != fogNow.getText())
        {
            fogNow.setText (fogText, juce::dontSendNotification);
            fogNow.setColour (juce::Label::textColourId, juce::Colour (0xff3ce08a));
        }
    }

    DmxOutput& output;
    PrismAudioProcessor& processor;
    Rig rig;
    int seenLightsVersion = 0, seenLook = -1;
    std::vector<FixtureView> lastViews;

    juce::ComboBox portBox, styleBox, profileBox, motionTarget, moveBox, cycleBox, laserPatternBox, laserColourBox, roleBox,
        targetBox, colourBox, groupBox, reactionBox;
    juce::TextButton laserStillButton { "FIGÉ"_fr }, aimTestButton { "VISER" }, copyGroupButton { "COPIER AU GROUPE" };
    juce::Slider targetPanSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, targetTiltSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft },
        levelSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, tiltMinSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft },
        tiltMaxSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::Label laserLabel, laserHint, roleLabel, targetLabel, colourLabel, groupLabel, safetyLabel, figureNow;
    juce::ComboBox laserFunBox;
    juce::Slider laserSizeSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::Label flashLabel;
    juce::Slider flashMinSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, flashMaxSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    int editTarget = 0; // cible réglée par PAN / TILT / VISER
    juce::OwnedArray<juce::ComboBox> lookBoxes;
    juce::OwnedArray<juce::TextButton> bankButtons;
    int shownBank = 0;
    juce::ComboBox fogModeBox;
    juce::Slider fogLevelSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, fogPuffSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft },
        fogEverySlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::TextButton fogDropButton { "AVANT LE DROP" }, fogNowButton { "FUMÉE !"_fr };
    juce::Label fogLabel, fogNow;
    juce::TextButton refreshButton { "R" }, blackoutButton { "BLACKOUT (B)" }, lasersButton { "LASERS" }, strobeButton { "STROBE AU DROP" }, strobeNowButton { "STROBE !" },
        addButton { "AJOUTER..." }, removeButton { "RETIRER" }, testButton { "TESTER" }, invertButton { "MIROIR" },
        profilesButton { "PROFILS..." }, spreadButton { "DÉCALÉES"_fr }, channelsButton { "CANAUX..." };
    std::unique_ptr<ChannelsWindow> channelsWindow;
    juce::TextButton figuresButton { "FIGURES..." }, choresButton { "CHORÉS..."_fr };
    std::unique_ptr<LaserEditorWindow> laserEditor;
    int rigVersion = 0;
    static constexpr int myFigureIds = 3000, myChoreIds = 5000; // ligne LASER : MES FIGURES, MES CHORÉS
    juce::Slider masterSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, moveSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft },
        addressSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, panSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft },
        tiltSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, aimPanSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft },
        aimTiltSlider { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::Label statusLabel, portLabel, styleLabel_, looksLabel, masterLabel, moveLabel, headsLabel, aimLabel, fixturesLabel, nameLabel, profileLabel,
        addressLabel, panLabel, tiltLabel, monitorLabel, styleNow;
    juce::TextEditor nameBox;
    juce::ListBox list;
    Visualizer visualizer;
    LightsWelcome welcome { [this] (const LightsWelcome::Kit& k) { addKit (k); }, [this] { addFixture(); } };
    DmxMonitor monitor;
    juce::Rectangle<int> settingsArea, fixturesArea;
};
} // namespace

namespace
{
/** La page Lumières est dessinée pour 1220 x 846. Sur un portable (1536 x 864 à 125 % = 691 points de haut), la
    fenêtre est plus petite que ça : la page garde sa taille minimale et une barre de défilement apparaît, au lieu
    de couper la liste des appareils. Plus grande, la page s'étire comme avant. */
class ScrollingLightsPage : public juce::Component
{
public:
    ScrollingLightsPage (DmxOutput& output, PrismAudioProcessor& processor)
        : page (std::make_unique<LightsPage> (output, processor))
    {
        viewport.setViewedComponent (page.get(), false);
        viewport.setScrollBarsShown (true, true, false, false); // seulement quand il en faut
        viewport.setScrollBarThickness (12);
        addAndMakeVisible (viewport);
        setSize (page->getWidth(), page->getHeight());
    }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        // Deux passes : une barre verticale mange de la largeur (et inversement)
        for (int pass = 0; pass < 2; ++pass)
            page->setSize (juce::jmax (minWidth, viewport.getMaximumVisibleWidth()),
                           juce::jmax (minHeight, viewport.getMaximumVisibleHeight()));
    }

private:
    static constexpr int minWidth = 1100, minHeight = 846; // moins large : barre en bas
    std::unique_ptr<LightsPage> page;
    juce::Viewport viewport;
};
} // namespace

std::unique_ptr<juce::Component> createLightsPage (DmxOutput& output, PrismAudioProcessor& processor)
{
    return std::make_unique<ScrollingLightsPage> (output, processor);
}
} // namespace prism::lights
