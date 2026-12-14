#pragma once

// Figures du laser (motif + mouvement + rotation), thèmes de couleur et chorégraphie CHORÉ.
// Les valeurs brutes viennent du laser BoomToneDJ KUB 1500 RGB, mesuré canal par canal par Charles
// (ravie-docs/KUB-1500-RGB-fiche-DMX.md et KUB-1500-RGB-figures.md) : un laser à motifs combinés
// FAMILLE (8) × MOTIF (16), rotation 0-127 angle / 128-191 auto dans un sens / 192-255 dans l'autre,
// rotations 3D 128+ auto, X / Y 128+ défilement auto, taille 64+ zooms auto, dessin 128+ dessine / efface,
// points 127+ nuage de points, couleur 0-7 couleurs d'origine / 64-127 cycle / 128-191 arc-en-ciel.

namespace prism::lights
{
/** Moment de la musique (CHORÉ) et catégorie d'une figure. */
enum LaserMoment { momentCalm = 0, momentGroove, momentRise, momentDrop, momentFun, numMoments };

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
};

// clang-format off
inline constexpr LaserFigure laserFigures[] = {
    // --- Calme : lignes, nappes, vagues ---
    { "NAPPE QUI DESCEND",      momentCalm,   { fig::m (3, 15) }, 1, 0,   0,   0,   fig::prism, fig::ySheet, 63,  0,   0,   false, 0 },
    { "NAPPE DOUBLE",           momentCalm,   { fig::m (4, 3) },  1, 0,   0,   0,   fig::prism, fig::prism,  200, 0,   0,   false, 0 },
    { "RIDEAU",                 momentCalm,   { fig::m (3, 16) }, 1, 0,   0,   0,   140,        fig::prism,  63,  0,   0,   false, 0 },
    { "VAGUE QUI PASSE",        momentCalm,   { fig::m (5, 1) },  1, 0,   0,   0,   140,        fig::prism,  50,  0,   0,   false, 0 },
    { "SPIRALE HYPNOTIQUE",     momentCalm,   { fig::m (5, 6) },  1, 140, 0,   0,   fig::prism, fig::prism,  50,  0,   0,   false, 0 },
    { "POUSSIÈRE D'ÉTOILES",    momentCalm,   { fig::m (1, 1) },  1, 0,   0,   0,   fig::prism, fig::prism,  200, 0,   200, false, 0 },
    // --- Groove : formes simples ---
    { "ÉVENTAIL",               momentGroove, { fig::m (4, 10) }, 1, 0,   140, 0,   fig::prism, fig::prism,  50,  0,   0,   false, 0 },
    { "CARRÉS EN ORBITE",       momentGroove, { fig::m (2, 16) }, 1, 140, 0,   0,   fig::prism, fig::prism,  45,  0,   0,   false, 0 },
    { "GOUTTES EN HÉLICE",      momentGroove, { fig::m (3, 12) }, 1, 200, 0,   0,   fig::prism, fig::prism,  45,  0,   0,   false, 0 },
    // --- Montée : motifs multipliés, de plus en plus vite ---
    { "TUNNEL",                 momentRise,   { fig::m (1, 1) },  1, 0,   140, 0,   fig::prism, fig::prism,  200, 0,   0,   false, 0 },
    { "ROUE DE POINTILLÉS",     momentRise,   { fig::m (1, 8) },  1, fig::rotAccel, 0, 0, fig::prism, fig::prism, 160, 0, 0, false, 0 },
    { "COURONNE",               momentRise,   { fig::m (3, 14) }, 1, 150, 0,   0,   fig::prism, fig::prism,  160, 0,   0,   false, 0 },
    { "RANGÉE QUI S'ÉCRIT",     momentRise,   { fig::m (4, 9) },  1, 0,   0,   0,   fig::prism, fig::prism,  55,  200, 0,   false, 0 },
    // --- Drop : grandes formes multicolores ---
    { "ÉTOILE EN VRILLE",       momentDrop,   { fig::m (5, 8) },  1, 230, 0,   0,   fig::prism, fig::prism,  200, 0,   0,   false, 0 },
    { "FLEUR 3D",               momentDrop,   { fig::m (5, 15) }, 1, 0,   150, 150, fig::prism, fig::prism,  55,  0,   0,   true,  0 },
    { "HEXAGONE QUI RESPIRE",   momentDrop,   { fig::m (3, 4) },  1, fig::rotFlip, 0, 0, fig::prism, fig::prism, fig::prism, 0, 0, false, 0 },
    { "CROIX STROBOSCOPIQUE",   momentDrop,   { fig::m (4, 16) }, 1, 160, 0,   0,   fig::prism, fig::prism,  55,  230, 0,   false, 0 },
    { "GRAND CERCLE 3D",        momentDrop,   { fig::m (1, 1) },  1, 0,   150, 0,   fig::prism, fig::prism,  63,  0,   0,   false, 0 },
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
    { "CŒUR",                  momentFun,    { fig::m (5, 4) },  1, 0,   135, 0,   fig::prism, fig::prism,  55,  0,   0,   false, 2 },
    { "BALLON",                 momentFun,    { fig::m (6, 3) },  1, 0,   0,   0,   fig::prism, fig::prism,  55,  0,   0,   false, 2 },
    { "HAPPY",                  momentFun,    { fig::m (8, 14) }, 1, 0,   0,   0,   fig::prism, fig::prism,  63,  0,   0,   false, 4 },
    { "LOVE",                   momentFun,    { fig::m (8, 15) }, 1, 0,   0,   0,   fig::prism, fig::prism,  63,  0,   0,   false, 4 },
    { "WELCOME",                momentFun,    { fig::m (8, 16) }, 1, 0,   0,   0,   fig::prism, fig::prism,  63,  200, 0,   false, 4 },
};
// clang-format on
constexpr int numLaserFigures = (int) (sizeof (laserFigures) / sizeof (laserFigures[0]));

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
