#pragma once

// Fenêtre LASER de la page Lumières de Prism Live : éditeur de FIGURES (un des 128 motifs du laser + des gestes :
// taille, rotation, bascules 3D, position, dessin, pointillés, couleur ; fixes, en mouvement calés sur le tempo ou sur
// la musique) et éditeur de CHORÉS (par moment de la musique : CALME, GROOVE, MONTÉE, DROP, BREAK). L'aperçu joue la
// figure ou la case de la choré sur le vrai laser, en boucle sur le tempo.

#include "DmxOutput.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace prism::lights
{
/** Ce que la fenêtre LASER demande à la page Lumières (qui garde le réglage et l'envoie au boîtier). */
struct LaserEditorHost
{
    virtual ~LaserEditorHost() = default;
    /** Le réglage en cours (les figures et chorés perso sont dedans). Ne pas garder de pointeur : il peut être remplacé. */
    virtual Rig& laserRig() = 0;
    /** Le réglage a été changé par la fenêtre : sauvegarder, envoyer, mettre à jour la ligne LASER. */
    virtual void laserRigChanged() = 0;
    /** Change quand le réglage est relu (session rechargée) : la fenêtre relit ses listes. */
    virtual int laserRigVersion() const = 0;
    /** Où UTILISER met la figure / choré : « GÉNÉRAL » ou « LOOK 3 » (le choix de la ligne LYRES). */
    virtual juce::String laserUseTarget() const = 0;
    /** UTILISER : la ligne LASER (générale ou du look) joue cette figure / choré (numéro comme LaserLook::figure). */
    virtual void useLaser (int figureRef) = 0;
};

class LaserEditorWindow : public juce::DocumentWindow
{
public:
    enum Tab { figuresTab = 0, choresTab };
    LaserEditorWindow (LaserEditorHost& host, DmxOutput& output, std::function<void()> closed);
    ~LaserEditorWindow() override;

    /** Montre un onglet ; id > 0 : choisit cette figure / choré. */
    void showTab (int tab, int id = 0);
    void closeButtonPressed() override;

private:
    std::function<void()> onClose;
};

/** Vignettes des 128 motifs du laser KUB 1500 RGB (16 × 8 cases), aussi pour la page Lumières. */
juce::Image laserMotifThumbnail (int motif);
} // namespace prism::lights
