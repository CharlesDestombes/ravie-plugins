#pragma once

// Lumières DMX de Prism Live : appareils, profils, et le moteur qui calcule l'univers DMX
// (512 canaux) à partir de ce que Prism entend et montre (kick, charleys, énergie, tempo,
// palette, HUE, INTENSITY, FADE, LOOKS, FLASH SAFE).
//
// Tout ce fichier est indépendant de l'interface et du boîtier : le même moteur alimente
// le simulateur, le boîtier Enttec et les tests (PrismRender).

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_graphics/juce_graphics.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace prism::lights
{
/** Rôle d'un canal DMX dans un appareil. */
enum class Role
{
    fixed,      // valeur fixe (mode, vitesse interne...) = « value »
    dimmer,     // intensité générale
    red, green, blue, white, amber, uv,
    strobe,     // 0 = pas de strobe ; « value » = début de la plage strobe (souvent 10 à 20)
    pan, panFine, tilt, tiltFine,
    moveSpeed,  // vitesse des moteurs de lyre : « value » (0 = le plus rapide sur la plupart)
    colorWheel, // roue de couleurs : 8 positions réparties sur 0-255 (« value » = décalage)
    gobo,       // roue de gobos : 8 positions réparties
    laserMode,  // laser : « value » = valeur qui l'allume en mode DMX, 0 = éteint
    laserPattern, laserSize, laserX, laserY, laserRotate, laserColor,
    fog,        // machine à fumée / hazer : débit (0 = arrêt) ; voir Rig::fog
    fan,        // ventilateur d'un hazer : « value » (fixe), seulement pendant qu'il fume
    // Lasers à motifs combinés (KUB 1500 RGB) : FAMILLE × MOTIF, rotations 3D, dessin progressif, points.
    // Hors FIGURE / CHORÉ, Prism y envoie 0 (sauf FAMILLE : celle du motif choisi).
    laserFamily, laser3dPan, laser3dTilt, laserDraw, laserDots,
    laserGlitch, // KUB CH14 : glitch chaotique (rafale de la choré FOLIE à l'impact du drop)
    /** Lyres à faisceaux multiples (« Bee Eye ») : rotation de la lentille. Plage = rotation auto, de lente à rapide
        (« ROTATION FAISCEAUX 190-128 » : 190 lent, 128 rapide) ; REPOS = valeur à l'arrêt. Arrêt au CALME et sur une cible,
        lente en groove, rapide au drop. */
    beamRotate,
    numRoles
};

const char* roleName (Role r);
/** Rôle à partir de son nom (sauvegarde) ; fixed si inconnu. */
Role roleFromName (const juce::String& name);

struct Channel
{
    Role role = Role::fixed;
    int value = 0; // voir Role
    /** Plage utile du canal (manuel de l'appareil) : Prism n'envoie rien en dehors. Ex. LASER X 0-127 quand
        128-255 lance un mouvement automatique. Pour MOTIF, COULEUR, ROUE, GOBO : « steps » positions
        réparties dans la plage (0 = le nombre par défaut : 16 motifs, 8 couleurs / gobos). */
    int lo = 0, hi = 255, steps = 0;
    /** STROBE : valeur hors strobe (« REPOS=255 » quand 0 ferme l'obturateur). LASER MODE : valeurs des programmes
        internes du laser (« AUTO=105 SON=190 », -1 = pas de programme). */
    int rest = 0, autoValue = -1, soundValue = -1;
    /** Plage écrite à l'envers (« LASER TAILLE 63-0 ») : la plus grande valeur Prism va vers « lo » (KUB : 0 = le plus grand). */
    bool reversed = false;

    bool hasRange() const noexcept { return lo != 0 || hi != 255 || reversed; }
    /** 0..1 -> lo..hi */
    uint8_t scaled (float v) const noexcept
    {
        const float x = juce::jlimit (0.0f, 1.0f, v);
        return (uint8_t) juce::jlimit (0, 255, lo + juce::roundToInt ((reversed ? 1.0f - x : x) * (float) (hi - lo)));
    }
    /** Position n (0..steps-1) au milieu de sa part de la plage ; « offset » (value) décale le tout. */
    uint8_t step (int n, int defaultSteps) const noexcept
    {
        const int count = steps > 0 ? steps : defaultSteps;
        n = ((n % count) + count) % count;
        const float width = (float) (hi - lo + 1) / (float) count;
        return (uint8_t) juce::jlimit (0, 255, value + lo + (int) std::floor (((float) n + 0.5f) * width));
    }
    int numSteps (int defaultSteps) const noexcept { return steps > 0 ? steps : defaultSteps; }
};
/** Texte d'un canal dans l'éditeur de profils : « ROLE », « ROLE 200 », « ROLE 0-127 », « ROLE 0-255 /32 »,
    « STROBE 64 REPOS=255 », « LASER MODE 60 AUTO=105 SON=190 ». */
juce::String channelText (const Channel& c);
/** Lit une ligne de l'éditeur de profils ; false si le rôle est inconnu. */
bool parseChannel (const juce::String& line, Channel& out);

enum class Kind { par, movingHead, laser, other, fog };
const char* kindName (Kind k);

struct Profile
{
    juce::String name;
    Kind kind = Kind::par;
    std::vector<Channel> channels;
    bool builtIn = false;

    bool has (Role r) const;
};

/** Profils fournis (appareils génériques courants). */
std::vector<Profile> builtInProfiles();

/** Import d'un fichier d'appareil QLC+ (.qxf, aussi exporté par open-fixture-library.org) : un profil par mode.
    Les canaux reconnus (intensité, couleurs, pan / tilt, roues, strobe, vitesse, fumée) prennent leur rôle,
    les autres restent à FIXE 0. Vide + « error » si le fichier n'est pas lisible. */
std::vector<Profile> importQxf (const juce::String& xml, juce::String& error);

/** Ce que fait un appareil dans un LOOK. */
enum FixtureRole { roleFollow = 0, roleAim, roleOff, roleTour, numFixtureRoles };
const char* fixtureRoleName (int role);

/** Cibles nommées (où les lyres peuvent viser) : chaque lyre a sa position pour chacune. */
constexpr int numTargets = 4;
const char* targetName (int target);

/** Couleurs d'un appareil sur sa cible : BLANC, les 3 couleurs de la palette, puis des couleurs fixes. */
constexpr int numAimColours = 11;
const char* aimColourName (int c);

/** Réglage d'un appareil dans un LOOK. */
struct LookPart
{
    uint8_t role = roleFollow;   // FixtureRole
    uint8_t target = 0;          // cible (0..numTargets-1) pour FIXE SUR LA CIBLE
    uint8_t colour = 0;          // couleur sur la cible (aimColourName)
    uint8_t level = 100;         // niveau sur la cible, en %

    bool operator== (const LookPart& o) const noexcept
    {
        return role == o.role && target == o.target && colour == o.colour && level == o.level;
    }
};

/** Groupes d'appareils : pour régler plusieurs appareils d'un coup, l'ambiance GAUCHE-DROITE et les flashs de groupe. */
constexpr int numGroups = 4;
const char* groupName (int group); // 0 = AUCUN, 1..4

struct Fixture
{
    juce::String name;
    juce::String profile;     // nom du profil
    int address = 1;          // 1..512
    float panCentre = 0.5f, tiltCentre = 0.35f; // position de repos des lyres (0..1)
    bool invert = false;      // lyre montée à l'envers / en miroir : mouvements inversés
    /** Position de chaque CIBLE (BOULE, DJ, PISTE, PLAFOND) pour cette lyre. */
    std::array<float, numTargets> aimPan { 0.5f, 0.5f, 0.5f, 0.5f }, aimTilt { 0.35f, 0.35f, 0.35f, 0.35f };
    uint8_t aimsSet = 0;      // cibles réglées (bit par cible) : le TOUR DES CIBLES passe seulement par elles
    /** Réglage de l'appareil dans chaque LOOK. */
    std::array<LookPart, 16> look {};
    int group = 0;            // 0 = aucun, 1..numGroups
    /** SÉCURITÉ PUBLIC : le tilt (lyres) ou la position haut / bas (lasers) reste entre ces bornes (0..1),
        pour qu'un faisceau ne descende jamais à hauteur des yeux de la piste. */
    float tiltMin = 0.0f, tiltMax = 1.0f;
    /** RÉACTION : SUIT TOUT, SANS FLASHS (couleurs et mouvements, lumière stable : ni pulsation, ni chenillard, ni
        strobe) ou AMBIANCE SEULE (couleurs seulement : ni flash, ni mouvement, ni changement de gobo ou de rotation).
        Pour ne pas fatiguer une zone (bar, coin canapés...) tout en gardant l'ambiance de la pièce. */
    int reaction = 0;
};

enum FixtureReaction { reactAll = 0, reactNoFlash, reactAmbient, numReactions };
const char* reactionName (int reaction);

/** Ambiance des lumières. */
enum class Style { autoStyle = 0, pulse, chase, drop, calm, leftRight, numStyles };
const char* styleName (Style s);

/** Trajectoire des lyres. AUTO : celle de l'ambiance (huit en PULSE, 4 coins en CHASE, cercle lent en CALME, centre au drop). */
enum class Move { autoMove = 0, circle, figure8, sweep, tiltWave, fixed, numMoves };
const char* moveName (Move m);

/** Mouvement des lyres : général, ou propre à un LOOK. */
struct Motion
{
    bool own = false;          // LOOK : false = comme le réglage général
    Move move = Move::autoMove;
    float beats = 8.0f;        // durée d'un tour en temps (calé sur le tempo)
    float size = 0.5f;         // amplitude 0..1 (le général utilise Rig::movement)
    float pan = 0.0f, tilt = 0.0f; // décalage de la position de repos (-0.5..0.5) : où les lyres visent
    bool spread = false;       // lyres décalées les unes des autres (vague) au lieu d'ensemble

    bool operator== (const Motion& o) const noexcept
    {
        return own == o.own && move == o.move && juce::exactlyEqual (beats, o.beats) && juce::exactlyEqual (size, o.size)
               && juce::exactlyEqual (pan, o.pan) && juce::exactlyEqual (tilt, o.tilt) && spread == o.spread;
    }
};

/** Un geste d'une figure perso (éditeur FIGURES) : fixe, en mouvement calé sur le tempo, ou sur la musique. */
struct Gesture
{
    enum Mode { fixedMode = 0, movingMode, musicMode, numModes };
    /** SUR LA MUSIQUE : ce qui déclenche le geste. */
    enum Trigger { kickTrigger = 0, bassTrigger, hatTrigger, barTrigger, numTriggers };
    int mode = fixedMode;
    /** Réglage de base, dans l'unité du geste (voir GestureKind) : taille en %, angle en tours (0..1), position 0..1... */
    float value = 0.0f;
    /** EN MOUVEMENT : 0 = lent .. 4 = rapide (16, 8, 4, 2, 1 temps par aller-retour / par tour). */
    int speed = 2;
    int trigger = kickTrigger;
    bool strong = false;  // SUR LA MUSIQUE : gros coup (sinon petit cran)
    bool reverse = false; // ROTATION : dans l'autre sens

    bool operator== (const Gesture& o) const noexcept
    {
        return mode == o.mode && juce::exactlyEqual (value, o.value) && speed == o.speed && trigger == o.trigger && strong == o.strong
               && reverse == o.reverse;
    }
};
/** Les gestes d'une figure perso, dans l'ordre de l'éditeur. Unités de Gesture::value :
    TAILLE 30..200 (%) ; ROTATION 0..1 (tour) ; BASCULE G-D / H-B 0..1 (angle fixe du laser) ; X / Y 0..1 (0,5 = centre) ;
    DESSIN 0..1 (0 = motif complet) ; POINTILLÉS 0..1 ; COULEUR 0 = thème du look, 1..7 couleurs du laser, 8 multicolore, 9 contour. */
enum GestureKind { gestureSize = 0, gestureRotate, gestureTiltLR, gestureTiltUD, gestureX, gestureY, gestureDraw, gestureDots,
                   gestureColour, numGestures };
const char* gestureName (int kind);
const char* triggerName (int trigger);
constexpr int numFigureColours = 10; // THÈME, 7 couleurs, MULTICOLORE, CONTOUR
const char* figureColourName (int c);
/** Valeur par défaut et bornes de Gesture::value pour un geste. */
float gestureDefault (int kind) noexcept;
float gestureMin (int kind) noexcept;
float gestureMax (int kind) noexcept;
/** Temps par tour / aller-retour pour Gesture::speed (0..4). */
double gesturePeriod (int speed) noexcept;

/** Figure du laser faite dans l'éditeur FIGURES : un des 128 motifs + des gestes. */
struct CustomFigure
{
    int id = 0;           // identifiant stable (les looks et les chorés y renvoient)
    juce::String name;
    int motif = 0;        // motif combiné 0..127 (famille × motif du KUB)
    std::array<Gesture, numGestures> gestures {};

    CustomFigure();
    bool operator== (const CustomFigure& o) const noexcept { return id == o.id && name == o.name && motif == o.motif && gestures == o.gestures; }
};

/** Figure perso <-> arbre (sauvegarde, export / import d'un fichier .prismfig). */
juce::ValueTree figureToTree (const CustomFigure& f);
bool figureFromTree (const juce::ValueTree& t, CustomFigure& f);

/** Cases de l'éditeur de chorés : CALME (ambiance calme, ça joue doucement), GROOVE, MONTÉE, DROP, BREAK (plus de kick). */
enum ChoreCase { caseCalm = 0, caseGroove, caseRise, caseDrop, caseBreak, numChoreCases };
const char* choreCaseName (int c);
/** Réglage d'une case : figures cochées, cadence, couleur, réaction au kick. */
struct ChoreMoment
{
    /** Figures cochées : mêmes numéros que LaserLook::figure (1..numLaserFigures intégrées, LaserLook::customFigureBase + id perso). */
    std::vector<int> figures;
    int every = 8;       // une figure toutes les ... temps (1, 2, 4, 8, 16, 32)
    bool speedUp = false; // MONTÉE : de plus en plus vite (cadence / 2 après 4 mesures, / 4 après 6)
    enum Colour { colourFigure = 0, colourMulti = 8, colourEveryBeat = 9, colourEveryBar = 10, numColourChoices = 11 }; // 1..7 : couleur fixe
    int colour = colourFigure;
    enum Kick { kickNone = 0, kickGrow, kickTurn, kickNext, kickSparkle, numKicks };
    int kick = kickNone;

    bool operator== (const ChoreMoment& o) const noexcept
    {
        return figures == o.figures && every == o.every && speedUp == o.speedUp && colour == o.colour && kick == o.kick;
    }
};
const char* choreColourName (int c);
const char* choreKickName (int k);
/** Choré du laser faite dans l'éditeur CHORÉS. */
struct CustomChore
{
    int id = 0;
    juce::String name;
    std::array<ChoreMoment, numChoreCases> moments {};

    bool operator== (const CustomChore& o) const noexcept { return id == o.id && name == o.name && moments == o.moments; }
};

/** Laser DMX : général, ou propre à un LOOK. */
struct LaserLook
{
    static constexpr int autoPattern = 0, offPattern = -1, maxPatterns = 128, numColours = 8;
    /** FIGURE : 0 = motif classique (ci-dessus), -1 = CHORÉ (Prism choisit les figures selon la musique),
        1..numLaserFigures = toujours cette figure (LaserFigures.h). */
    static constexpr int figureNone = 0, figureChore = -1;
    /** Chorés : figure = -1 ÉQUILIBRÉE, -2 GROOVE, -3 HYPNOSE, -4 FOLIE (laserChores dans LaserFigures.h). */
    static constexpr int numChores = 4;
    static int choreIndex (int fig) noexcept { return fig <= -1 && fig >= -numChores ? -fig - 1 : -1; }
    /** Figures et chorés perso (éditeurs FIGURES / CHORÉS) : figure = customFigureBase + id, ou -(customChoreBase + id). */
    static constexpr int customFigureBase = 10000, customChoreBase = 10000, maxCustomId = 99999;
    static bool isCustomFigure (int fig) noexcept { return fig >= customFigureBase; }
    static bool isCustomChore (int fig) noexcept { return fig <= -customChoreBase; }
    static int customId (int fig) noexcept { return fig >= customFigureBase ? fig - customFigureBase : fig <= -customChoreBase ? -fig - customChoreBase : -1; }
    bool own = false;     // LOOK : false = comme le réglage général
    int pattern = 0;      // 0 = AUTO (change toutes les 4 mesures et au drop), -1 = ÉTEINT, 1..32 = ce motif
    int colour = 0;       // 0 = AUTO (palette), 1..8 = cette position de la couleur du laser
    bool still = false;   // FIGÉ : au centre, sans rotation ni balancement, taille fixe
    /** Qui pilote le laser : PRISM (DMX), ou un programme interne du laser (valeurs AUTO= / SON= du canal LASER MODE). */
    enum Program { prismProgram = 0, autoProgram, soundProgram, numPrograms };
    int program = prismProgram;
    int figure = figureNone;
    int theme = 0;        // thème de couleur des figures (laserThemes) : 0 = SUIT LES LUMIÈRES
    enum Fun { funNever = 0, funRare, funOften, numFun };
    int fun = funRare;    // CHORÉ : figures rigolotes (cochon, autruche...) de temps en temps pendant le groove
    int size = 100;       // FIGURES / CHORÉ : taille (%) ; les motifs sont égalisés, ceci règle la taille de tous

    bool operator== (const LaserLook& o) const noexcept
    {
        return own == o.own && pattern == o.pattern && colour == o.colour && still == o.still && program == o.program
               && figure == o.figure && theme == o.theme && fun == o.fun && size == o.size;
    }
};

/** Machine à fumée / hazer : bouffées régulières (les faisceaux restent visibles), une grosse bouffée
    pendant le break avant le drop, et à la main (pad MIDI tenu, téléphone, touche H). */
struct FogSettings
{
    enum Mode { off = 0, autoMode, manualOnly, numModes };
    int mode = autoMode;
    float level = 0.8f;     // débit pendant une bouffée (0..1)
    float puff = 3.0f;      // durée d'une bouffée (s)
    float every = 60.0f;    // une bouffée toutes les ... (s), en AUTO
    bool beforeDrop = true; // AUTO : bouffée pendant le break (drop prêt), pour que le drop tombe dans la fumée
    float dropPuff = 6.0f;  // durée maximale de cette bouffée (s)
};
const char* fogModeName (int mode);

/** Tout le réglage des lumières (sauvegardé dans la session de Prism Live). */
struct Rig
{
    std::vector<Profile> customProfiles;
    std::vector<Fixture> fixtures;
    Style style = Style::autoStyle;
    static constexpr int numLooks = 16;
    std::array<int, numLooks> lookStyle {}; // par LOOK : 0 = comme l'ambiance générale, sinon Style + 1
    float master = 1.0f;
    /** PROFONDEUR des flashs (PULSE, CHENILLARD, GAUCHE-DROITE, drop sans strobe) : le niveau des appareils reste entre
        ces bornes (0..1). Ex. 0,4 - 0,8 : jamais presque éteint, jamais plein pot ; moins fatigant à la longue.
        0 - 1 = comme avant. Pas sur le CALME, le STROBE, les lasers ni la fumée. */
    float flashMin = 0.0f, flashMax = 1.0f;
    float movement = 0.5f;     // amplitude des mouvements des lyres
    Motion motion;             // trajectoire générale des lyres
    std::array<Motion, numLooks> lookMotion {}; // par LOOK (own = false : la générale)
    /** Mouvement utilisé pour un look (1..16, 0 = aucun). */
    const Motion& motionFor (int look) const noexcept
    {
        return look >= 1 && look <= numLooks && lookMotion[(size_t) look - 1].own ? lookMotion[(size_t) look - 1] : motion;
    }
    LaserLook laser;           // laser général
    std::array<LaserLook, numLooks> lookLaser {}; // par LOOK (own = false : le général)
    const LaserLook& laserFor (int look) const noexcept
    {
        return look >= 1 && look <= numLooks && lookLaser[(size_t) look - 1].own ? lookLaser[(size_t) look - 1] : laser;
    }
    /** Figures et chorés du laser faites dans les éditeurs FIGURES et CHORÉS. */
    std::vector<CustomFigure> laserFigures;
    std::vector<CustomChore> laserChores;
    const CustomFigure* findFigure (int id) const noexcept;
    const CustomChore* findChore (int id) const noexcept;
    /** Identifiant libre pour une nouvelle figure / choré. */
    int newFigureId() const noexcept;
    int newChoreId() const noexcept;
    /** Une figure supprimée : les looks et les chorés qui l'utilisaient la perdent (looks : CHORÉ ÉQUILIBRÉE). */
    void forgetFigure (int id);
    /** Une choré supprimée : les looks qui l'utilisaient passent à la CHORÉ ÉQUILIBRÉE. */
    void forgetChore (int id);
    FogSettings fog;
    bool lasers = true;        // lasers autorisés
    bool strobe = true;        // strobe autorisé (toujours limité par FLASH SAFE)
    juce::String port;         // "" = simulateur seulement

    /** Profil par nom (fournis + perso) ; nullptr si absent. */
    const Profile* findProfile (const juce::String& name) const;
    std::vector<Profile> allProfiles() const;

    juce::ValueTree toTree() const;
    static Rig fromTree (const juce::ValueTree& tree);
    static constexpr const char* treeType = "LIGHTS";
};

/** Ce que Prism entend et montre, lu à chaque trame DMX. */
struct Inputs
{
    double beats = 0.0, bpm = 120.0;
    uint32_t kickCount = 0, hatCount = 0;
    float kickStrength = 0.0f;
    std::array<float, 5> bands {}; // SUB LOW MID HI AIR, 0..1
    int palette = 0;
    float hue = 0.0f, intensity = 0.7f, fade = 1.0f;
    bool flashSafe = true;
    int look = 0;          // look actif 1..16, 0 = aucun
    bool blackout = false;
    bool strobe = false;   // STROBE tenu à la main (pad MIDI)
    int dropCount = 0;     // drop cues de l'appli : change à chaque drop
    bool dropBurst = true; // le drop demande la rafale
    bool fog = false;      // FUMEE à la main (pad tenu, bouffée du téléphone / de la touche H)
    bool breakNow = false; // break repéré : le drop peut tomber (drop cues de l'appli)
    int transition = 1;    // TRANSITION du look (COUPE, FONDU TEMPS, FONDU MESURE, VOLET, IRIS, FLASH) : fondu des lumières
    bool aimAll = false;   // à la main : toutes les lyres sur la 1re cible (BOULE)
    bool laserKill = false; // à la main : laser coupé
    int groupFlash = 0;    // à la main : flash blanc des groupes (bit 0 = groupe 1)
    int laserCountdown = 0; // pad COMPTE À REBOURS : change à chaque appui (4-3-2-1 sur les 4 temps suivants)
};

/** État d'un appareil pour le visualiseur. */
struct FixtureView
{
    juce::Colour colour;
    float level = 0.0f;     // 0..1 (après strobe)
    float pan = 0.5f, tilt = 0.5f;
    int gobo = 0;
    bool strobing = false;
    int laserPattern = -1;  // -1 = laser éteint
    float laserX = 0.5f, laserY = 0.5f, laserSize = 0.5f, laserRotate = 0.0f;
    Kind kind = Kind::par;
    int address = 1, numChannels = 0;
    bool overlaps = false;  // adresses qui se chevauchent avec un autre appareil
    float fog = 0.0f;       // machine à fumée : débit envoyé (0..1)
};

class Engine
{
public:
    /** Calcule l'univers (512 canaux) pour une trame ; dt en secondes. */
    void render (const Rig& rig, const Inputs& in, double now, double dt, std::array<uint8_t, 512>& universe,
                 std::vector<FixtureView>& views);

    /** Appareil en test (index dans rig.fixtures, -1 = aucun) : blanc plein, qui clignote. */
    int testFixture = -1;
    /** Test sur la CIBLE : l'appareil en test vise sa cible, en blanc fixe (pour régler la boule à facettes). */
    bool testAim = false;
    int testTarget = 0; // cible visée pendant ce test (0..numTargets-1)

    /** Aperçu des éditeurs FIGURES et CHORÉS : tous les lasers (pilotés par Prism) jouent la figure, ou la case de la choré,
        en boucle sur le tempo ; le reste des lumières continue. Sans musique, Prism joue un kick par temps et des
        charleys pour montrer les réactions au son. BLACKOUT et LASER COUPÉ gagnent toujours ; la SÉCURITÉ aussi. */
    struct LaserPreview
    {
        enum Kind { none = 0, figureKind, choreKind };
        int kind = none;
        CustomFigure figure;        // copie de la figure éditée
        CustomChore chore;          // copie de la choré éditée
        int choreCase = caseGroove; // case jouée
        int dropTest = 0;           // change à chaque TESTER SUR UN DROP : 4 temps de montée, puis 8 mesures de drop
    };
    LaserPreview preview;

    /** Style vraiment utilisé à la dernière trame (AUTO choisit). */
    Style currentStyle() const noexcept { return shownStyle; }
    int strobeCount() const noexcept { return strobeFlashes; }
    /** Débit de fumée de la dernière trame (0..1) et nombre de bouffées lancées (tests, affichage). */
    float fogLevel() const noexcept { return fogOut; }
    int fogPuffs() const noexcept { return fogPuffCount; }

private:
    uint32_t seenKicks = 0, seenHats = 0;
    bool first = true;
    double lastKickTime = -10.0, lastFlash = -10.0, dropUntil = -1.0, strobeStart = 0.0;
    bool strobeWasOn = false;
    int seenDropCues = 0;
    double cueUntil = -1.0;
    float kickPulse = 0.0f, hatPulse = 0.0f, flash = 0.0f, energy = 0.0f, calmLevel = 0.0f;
    int dropCount = 0, strobeFlashes = 0;
    Style shownStyle = Style::pulse;
    // Fumée : fin de la bouffée en cours, début de la dernière, break déjà servi
    double fogUntil = -1.0, lastFogStart = -1.0e9;
    bool fogBreakServed = false, fogInBreak = false, fogWasOn = false;
    float fogOut = 0.0f;
    int fogPuffCount = 0;
    // Fondu entre looks : ce que montrait chaque appareil au changement, et où on en est
    struct Shown
    {
        float pan = 0.5f, tilt = 0.5f, level = 0.0f;
        juce::Colour colour;
    };
    std::vector<Shown> shown, fadeFrom;
    int lastLook = -1;
    double fadeStart = -1.0, fadeLength = 0.0;
    // CHORÉ du laser : moment de la musique, depuis quand, épisode (pour varier les figures)
    int choreMoment = -1, choreEpisode = 0, seenCountdown = 0;
    double momentStartBeat = 0.0, dropCueBeat = -1.0e9, breakStartBeat = 0.0, countdownBeat = -1.0e9;
    bool wasBreak = false;
    float hatRate = 0.0f; // charleys par temps (lissé)
    int kickSteps = 0;    // kicks comptés (figures qui tournent d'un cran / changent d'image sur le kick)
    float lowLevel = 0.0f; // basses lissées (figures qui se penchent en 3D)
    int hatSteps = 0, bassSteps = 0; // charleys comptés, coups de basse comptés (gestes SUR LA MUSIQUE)
    bool bassHigh = false;
    // Aperçu : début, TESTER SUR UN DROP (temps du drop), musique jouée par Prism quand rien n'est entendu
    bool previewWasOn = false;
    int seenDropTest = 0;
    double previewStartBeat = 0.0, previewDropBeat = -1.0e9, synthBeat = -1.0e9;
    float synthKick = 0.0f, synthHat = 0.0f, synthLow = 0.0f;
    int synthKicks = 0, synthHats = 0;

public:
    /** CHORÉ : moment de la musique à la dernière trame (LaserMoment), figure montrée par le premier laser
        (index dans laserFigures, -1 = aucune) ; pour les tests et l'affichage. */
    int laserMoment() const noexcept { return choreMoment; }
    int laserFigureShown() const noexcept { return figureShown; }

private:
    int figureShown = -1;
};

/** Trame Enttec DMX USB Pro « Output Only Send DMX » (label 6) : 0x7E 6 lenLSB lenMSB 0 dmx... 0xE7. */
void encodeEnttecFrame (const uint8_t* dmx, int numChannels, std::vector<uint8_t>& out);
} // namespace prism::lights
