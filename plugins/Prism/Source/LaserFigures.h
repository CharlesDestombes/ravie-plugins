#pragma once

// Figures du laser (motif + mouvement + rotation), thèmes de couleur et chorégraphie CHORÉ.
// Les valeurs brutes viennent du laser BoomToneDJ KUB 1500 RGB, mesuré canal par canal par Charles
// (ravie-docs/KUB-1500-RGB-fiche-DMX.md et KUB-1500-RGB-figures.md) : un laser à motifs combinés
// FAMILLE (8) × MOTIF (16), rotation 0-127 angle / 128-191 auto dans un sens / 192-255 dans l'autre,
// rotations 3D 128+ auto, X / Y 128+ défilement auto, taille 64+ zooms auto, dessin 128+ dessine / efface,
// points 127+ nuage de points, couleur 0-7 couleurs d'origine / 64-127 cycle / 128-191 arc-en-ciel.

#include <cstdint>

namespace prism::lights
{
/** Moment de la musique (CHORÉ) et catégorie d'une figure. */
enum LaserMoment { momentCalm = 0, momentGroove, momentRise, momentDrop, momentFun, numMoments };

/** Chorés (CHORÉ du laser) : bits pour LaserFigure::chores. */
constexpr int choreBitBalanced = 1, choreBitGroove = 2, choreBitHypno = 4, choreBitCrazy = 8, choreBitsAll = 15;
/** Réactions au son (LaserFigure::react, LaserChore::react). */
constexpr int reactKickSize = 1,   // le motif grossit sur le kick
              reactKickRot = 2,    // il tourne d'un cran (45°) à chaque kick
              reactBass3d = 4,     // il se penche en 3D avec les basses
              reactHatDots = 8,    // il scintille en nuage de points sur les charleys
              reactKickFrames = 16, // animation : une image par kick (au lieu d'un demi-temps)
              reactBeatFrames = 32; // animation : l'image = le temps de la mesure (1-2-3-4)
/** Mouvements calés sur le tempo (LaserFigure::move). */
constexpr int moveNone = 0, movePingPong = 1, moveWiper = 2, moveSweepY = 3;

namespace fig
{
    constexpr int prism = -1;     // Prism calcule la valeur (comme le motif classique)
    constexpr int rotAccel = -2;  // ROTATION : auto, de plus en plus vite pendant la montée
    constexpr int rotFlip = -3;   // ROTATION : auto, sens inversé toutes les 4 temps
    constexpr int ySheet = -2;    // Y : la nappe descend lentement (16 temps), bornée par la SÉCURITÉ PUBLIC
    constexpr int yBounce = -3;   // Y : saute en rythme (bornée aussi)
    /** Motif combiné : famille 1..8, motif 1..16 -> 0..127. */
    constexpr int m (int family, int motif) { return (family - 1) * 16 + (motif - 1); }
} // namespace fig

struct LaserFigure
{
    const char* name;
    int moment;            // LaserMoment
    int frames[10];        // motifs combinés ; plusieurs = animation (une image par demi-temps)
    int numFrames;
    int rot, h3d, v3d, x, y, size, draw, dots; // valeur brute, ou fig::prism / codes spéciaux
    bool unsafeY;          // le faisceau passe partout en hauteur (rotation 3D haut / bas) : pas avec une SÉCURITÉ PUBLIC
    int beats;             // RIGOLO : durée (temps)
    int chores = 0;        // chorés qui peuvent la choisir (choreBit...) ; 0 = toutes
    int react = 0;         // réactions propres à la figure (react...), en plus de celles de la choré
    int move = 0;          // mouvement calé sur le tempo (move...)
};

// clang-format off
inline constexpr LaserFigure laserFigures[] = {
    // --- Calme : lignes, nappes, vagues ---
    { "NAPPE QUI DESCEND",      momentCalm,   { fig::m (3, 15) }, 1, 0,   0,   0,   fig::prism, fig::ySheet, 63,  0,   0,   false, 0, choreBitBalanced | choreBitHypno | choreBitGroove, reactBass3d },
    { "NAPPE DOUBLE",           momentCalm,   { fig::m (4, 3) },  1, 0,   0,   0,   fig::prism, fig::prism,  200, 0,   0,   false, 0, choreBitBalanced | choreBitHypno, reactBass3d },
    { "RIDEAU",                 momentCalm,   { fig::m (3, 16) }, 1, 0,   0,   0,   140,        fig::prism,  63,  0,   0,   false, 0, choreBitBalanced | choreBitHypno | choreBitCrazy, 0 },
    { "VAGUE QUI PASSE",        momentCalm,   { fig::m (5, 1) },  1, 0,   0,   0,   140,        fig::prism,  50,  0,   0,   false, 0, choreBitBalanced | choreBitHypno | choreBitGroove, reactBass3d },
    { "SPIRALE HYPNOTIQUE",     momentCalm,   { fig::m (5, 6) },  1, 140, 0,   0,   fig::prism, fig::prism,  50,  0,   0,   false, 0, choreBitBalanced | choreBitHypno | choreBitCrazy, reactBass3d },
    { "POUSSIÈRE D'ÉTOILES",    momentCalm,   { fig::m (1, 1) },  1, 0,   0,   0,   fig::prism, fig::prism,  200, 0,   200, false, 0, choreBitsAll, reactHatDots },
    // --- Groove : formes simples ---
    { "ÉVENTAIL",               momentGroove, { fig::m (4, 10) }, 1, 0,   140, 0,   fig::prism, fig::prism,  50,  0,   0,   false, 0, choreBitBalanced | choreBitHypno | choreBitCrazy, 0 },
    { "CARRÉS EN ORBITE",       momentGroove, { fig::m (2, 16) }, 1, 140, 0,   0,   fig::prism, fig::prism,  45,  0,   0,   false, 0, choreBitBalanced | choreBitGroove | choreBitCrazy, reactKickSize },
    { "GOUTTES EN HÉLICE",      momentGroove, { fig::m (3, 12) }, 1, 200, 0,   0,   fig::prism, fig::prism,  45,  0,   0,   false, 0, choreBitBalanced | choreBitGroove | choreBitCrazy, reactKickSize },
    // --- Montée : motifs multipliés, de plus en plus vite ---
    { "TUNNEL",                 momentRise,   { fig::m (1, 1) },  1, 0,   140, 0,   fig::prism, fig::prism,  200, 0,   0,   false, 0, choreBitsAll, 0 },
    { "ROUE DE POINTILLÉS",     momentRise,   { fig::m (1, 8) },  1, fig::rotAccel, 0, 0, fig::prism, fig::prism, 160, 0, 0, false, 0, choreBitBalanced | choreBitGroove | choreBitCrazy, 0 },
    { "COURONNE",               momentRise,   { fig::m (3, 14) }, 1, 150, 0,   0,   fig::prism, fig::prism,  160, 0,   0,   false, 0, choreBitBalanced | choreBitCrazy, reactKickSize },
    { "RANGÉE QUI S'ÉCRIT",     momentRise,   { fig::m (4, 9) },  1, 0,   0,   0,   fig::prism, fig::prism,  55,  200, 0,   false, 0, choreBitBalanced | choreBitHypno | choreBitCrazy, 0 },
    // --- Drop : grandes formes multicolores ---
    { "ÉTOILE EN VRILLE",       momentDrop,   { fig::m (5, 8) },  1, 230, 0,   0,   fig::prism, fig::prism,  200, 0,   0,   false, 0, choreBitBalanced | choreBitGroove | choreBitCrazy, 0 },
    { "FLEUR 3D",               momentDrop,   { fig::m (5, 15) }, 1, 0,   150, 150, fig::prism, fig::prism,  55,  0,   0,   true,  0, choreBitBalanced | choreBitCrazy, 0 },
    { "HEXAGONE QUI RESPIRE",   momentDrop,   { fig::m (3, 4) },  1, fig::rotFlip, 0, 0, fig::prism, fig::prism, fig::prism, 0, 0, false, 0, choreBitsAll, reactKickSize },
    { "CROIX STROBOSCOPIQUE",   momentDrop,   { fig::m (4, 16) }, 1, 160, 0,   0,   fig::prism, fig::prism,  55,  230, 0,   false, 0, choreBitBalanced | choreBitCrazy, 0 },
    { "GRAND CERCLE 3D",        momentDrop,   { fig::m (1, 1) },  1, 0,   150, 0,   fig::prism, fig::prism,  63,  0,   0,   false, 0, choreBitBalanced | choreBitHypno | choreBitGroove, 0 },
    // --- Rigolos : quelques temps, puis retour ---
    { "AUTRUCHE QUI COURT",     momentFun,    { fig::m (7, 3), fig::m (7, 4), fig::m (7, 5), fig::m (7, 6), fig::m (7, 7) }, 5,
                                              0, 0, 0, 140, fig::prism, 55, 0, 0, false, 4 },
    { "KANGOUROU QUI SAUTE",    momentFun,    { fig::m (7, 14), fig::m (7, 15), fig::m (7, 16), fig::m (8, 1), fig::m (8, 2), fig::m (8, 3) }, 6,
                                              0, 0, 0, 140, fig::yBounce, 55, 0, 0, false, 4 },
    { "OISEAU QUI VOLE",        momentFun,    { fig::m (7, 8), fig::m (7, 9), fig::m (7, 10), fig::m (7, 11), fig::m (7, 12), fig::m (7, 13) }, 6,
                                              0, 0, 0, 140, fig::prism, 50, 0, 0, false, 4 },
    { "DANSEUSE",               momentFun,    { fig::m (8, 4), fig::m (8, 5), fig::m (8, 6), fig::m (8, 7), fig::m (8, 8), fig::m (8, 9),
                                                fig::m (8, 10), fig::m (8, 11), fig::m (8, 12), fig::m (8, 13) }, 10,
                                              0, 0, 0, fig::prism, fig::prism, 55, 0, 0, false, 4 },
    { "COCHON",                 momentFun,    { fig::m (6, 2) },  1, 0,   135, 0,   fig::prism, fig::prism,  55,  0,   0,   false, 2 },
    { "POISSON",                momentFun,    { fig::m (6, 4) },  1, 0,   135, 0,   fig::prism, fig::prism,  55,  0,   0,   false, 2 },
    { "CŒUR",                   momentFun,    { fig::m (5, 4) },  1, 0,   135, 0,   fig::prism, fig::prism,  55,  0,   0,   false, 2 },
    { "BALLON",                 momentFun,    { fig::m (6, 3) },  1, 0,   0,   0,   fig::prism, fig::prism,  55,  0,   0,   false, 2 },
    { "HAPPY",                  momentFun,    { fig::m (8, 14) }, 1, 0,   0,   0,   fig::prism, fig::prism,  63,  0,   0,   false, 4 },
    { "LOVE",                   momentFun,    { fig::m (8, 15) }, 1, 0,   0,   0,   fig::prism, fig::prism,  63,  0,   0,   false, 4 },
    { "WELCOME",                momentFun,    { fig::m (8, 16) }, 1, 0,   0,   0,   fig::prism, fig::prism,  63,  200, 0,   false, 4 },
    // --- Ajoutées le 14/12 : figures qui réagissent au son (gardées à la fin : les numéros des figures sont sauvegardés) ---
    { "BALAYAGE PUBLIC",        momentCalm,   { fig::m (3, 15) }, 1, 0,   0,   0,   fig::prism, fig::prism,  0,   0,   0,   false, 0,
                                              choreBitBalanced | choreBitHypno | choreBitGroove, reactBass3d, moveSweepY },
    { "PING-PONG",              momentGroove, { fig::m (2, 1) },  1, 0,   0,   0,   fig::prism, fig::prism,  0,   0,   0,   false, 0,
                                              choreBitBalanced | choreBitGroove | choreBitCrazy, reactKickSize, movePingPong },
    { "ESSUIE-GLACE",           momentGroove, { fig::m (3, 16) }, 1, 0,   0,   0,   fig::prism, fig::prism,  0,   0,   0,   false, 0,
                                              choreBitBalanced | choreBitGroove | choreBitCrazy, reactKickSize, moveWiper },
    { "TUNNEL QUI POMPE",       momentRise,   { fig::m (1, 1) },  1, 0,   140, 0,   fig::prism, fig::prism,  0,   0,   0,   false, 0,
                                              choreBitsAll, reactKickSize },
    { "MORPHING",               momentDrop,   { fig::m (1, 16), fig::m (2, 14), fig::m (3, 7) }, 3,
                                              0, 0, 0, fig::prism, fig::prism, 0, 0, 0, false, 0,
                                              choreBitBalanced | choreBitGroove | choreBitCrazy, reactKickSize | reactKickFrames },
    { "ROSACE",                 momentDrop,   { fig::m (5, 15) }, 1, 0,   0,   0,   fig::prism, fig::prism,  0,   0,   0,   false, 0,
                                              choreBitBalanced | choreBitGroove | choreBitCrazy, reactKickSize | reactKickRot },
    { "BATTEMENT DE CŒUR",      momentFun,    { fig::m (5, 4) },  1, 0,   0,   0,   fig::prism, fig::prism,  0,   0,   0,   false, 8,
                                              0, reactKickSize },
    { "COMPTEUR 1-2-3-4",       momentFun,    { fig::m (6, 5), fig::m (6, 6), fig::m (6, 7), fig::m (6, 8) }, 4,
                                              0, 0, 0, fig::prism, fig::prism, 0, 0, 0, false, 8, 0, reactBeatFrames },
    { "DANSEUSE EN RYTHME",     momentFun,    { fig::m (8, 4), fig::m (8, 5), fig::m (8, 6), fig::m (8, 7), fig::m (8, 8), fig::m (8, 9),
                                                fig::m (8, 10), fig::m (8, 11), fig::m (8, 12), fig::m (8, 13) }, 10,
                                              0, 0, 0, fig::prism, fig::prism, 0, 0, 0, false, 8, 0, reactKickFrames | reactKickSize },
};
// clang-format on
constexpr int numLaserFigures = (int) (sizeof (laserFigures) / sizeof (laserFigures[0]));

/** Les chorés : à quelle vitesse les figures changent, et comment elles réagissent au son. */
struct LaserChore
{
    const char* name;
    int bit;                       // choreBit...
    double calm, groove, drop;     // une figure toutes les ... temps
    double rise1, rise2, rise3;    // montée : début (16 temps), puis (8 temps), puis le sommet
    float kickSize;                // le motif grossit de ... sur le kick (0 = pas)
    int react;                     // réactions pour toutes ses figures (react...)
    bool rotOnKick;                // les figures qui tournent avancent d'un cran par kick (au lieu de tourner seules)
    bool flipRotation;             // sens de rotation inversé à chaque mesure
    int colourEvery;               // couleur changée tous les ... temps (0 = le thème habituel)
    bool glitchOnDrop;             // rafale de glitch au premier temps du drop
    int fun;                       // rigolos : -1 = réglage du look, sinon LaserLook::Fun
    double framesPerBeat;          // animations : images par temps
};
inline constexpr LaserChore laserChores[] = {
    { "ÉQUILIBRÉE", choreBitBalanced, 16.0, 8.0, 2.0, 4.0, 2.0, 1.0, 0.15f, 0, false, false, 0, false, -1, 2.0 },
    { "GROOVE",     choreBitGroove,   32.0, 16.0, 8.0, 8.0, 4.0, 2.0, 0.45f, reactHatDots, true, false, 4, false, -1, 2.0 },
    { "HYPNOSE",    choreBitHypno,    32.0, 32.0, 16.0, 16.0, 8.0, 4.0, 0.0f, reactBass3d, false, false, 0, false, 0, 1.0 },
    { "FOLIE",      choreBitCrazy,    8.0, 2.0, 1.0, 2.0, 1.0, 0.5, 0.6f, reactHatDots | reactBass3d, false, true, 1, true, 2, 4.0 },
};
constexpr int numLaserChores = (int) (sizeof (laserChores) / sizeof (laserChores[0]));

/** Largeur apparente de chaque motif combiné à la taille 31 (pixels, mesurée sur la vidéo du catalogue du 12/12) :
    Prism égalise les tailles (un petit cercle est agrandi, une grande nappe réduite). */
inline constexpr uint8_t laserMotifExtent[128] = {
    243, 149, 157, 147, 181, 157, 121, 130, 129, 126, 98, 138, 196, 114, 111, 86,
    37, 112, 131, 80, 131, 106, 126, 126, 90, 134, 137, 128, 187, 95, 110, 123,
    237, 112, 117, 100, 106, 120, 131, 88, 179, 109, 143, 114, 139, 151, 160, 114,
    142, 102, 181, 124, 139, 106, 132, 129, 132, 123, 147, 215, 157, 140, 132, 137,
    196, 186, 142, 112, 51, 100, 110, 128, 149, 117, 112, 95, 141, 171, 117, 119,
    109, 202, 72, 105, 70, 70, 70, 70, 70, 70, 70, 70, 70, 120, 99, 113,
    219, 109, 136, 153, 227, 100, 88, 69, 74, 70, 102, 78, 58, 166, 171, 160,
    142, 155, 196, 130, 94, 77, 146, 85, 78, 62, 62, 66, 66, 102, 97, 121,
};
constexpr float laserTargetExtent = 140.0f;
constexpr uint8_t laserMaxExtent = 243;
/** SÉCURITÉ PUBLIC : demi-hauteur balayée par un motif qui tourne, en part de la course Y (0-1),
    par pixel de largeur mesurée et par unité de taille. Estimation prudente : à la taille normale (100 %),
    un motif égalisé tient dans un rayon d'environ 0,28. */
constexpr float laserSafetyRadius = 1.0f / 250.0f;

/** Compte à rebours 4-3-2-1 (pad) : chiffres de la famille 6. */
inline constexpr int laserCountdownFrames[4] = { fig::m (6, 8), fig::m (6, 7), fig::m (6, 6), fig::m (6, 5) };

/** Thèmes de couleur du laser. Couleurs dans l'ordre du canal COULEUR du KUB :
    0 blanc, 1 rouge, 2 jaune, 3 vert, 4 bleu clair, 5 bleu foncé, 6 rose-violet. */
struct LaserTheme
{
    const char* name;
    int calm, a, b;   // calme ; groove / montée : a et b alternés
    int dropRaw;      // début du drop : valeur brute du canal (0 couleurs d'origine, 90 cycle, 150 arc-en-ciel), -1 = « after »
    int after;        // reste du drop
};
inline constexpr LaserTheme laserThemes[] = {
    { "SUIT LES LUMIÈRES", -1, -1, -1, 0, -1 }, // -1 : la couleur la plus proche de celle des autres lumières
    { "GLACE", 5, 4, 0, 150, 0 },
    { "FEU", 1, 2, 1, 90, 1 },
    { "ACIDE", 3, 3, 2, 150, 3 },
    { "NÉON", 6, 6, 5, 0, 6 },
    { "PUR", 0, 0, 0, -1, 0 },
};
constexpr int numLaserThemes = (int) (sizeof (laserThemes) / sizeof (laserThemes[0]));
constexpr int numLaserColours = 7;
} // namespace prism::lights
