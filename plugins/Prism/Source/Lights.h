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
    numRoles
};

const char* roleName (Role r);
/** Rôle à partir de son nom (sauvegarde) ; fixed si inconnu. */
Role roleFromName (const juce::String& name);

struct Channel
{
    Role role = Role::fixed;
    int value = 0; // voir Role
};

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

struct Fixture
{
    juce::String name;
    juce::String profile;     // nom du profil
    int address = 1;          // 1..512
    float panCentre = 0.5f, tiltCentre = 0.35f; // position de repos des lyres (0..1)
    bool invert = false;      // lyre montée à l'envers / en miroir : mouvements inversés
};

/** Ambiance des lumières. */
enum class Style { autoStyle = 0, pulse, chase, drop, calm, numStyles };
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
    float movement = 0.5f;     // amplitude des mouvements des lyres
    Motion motion;             // trajectoire générale des lyres
    std::array<Motion, numLooks> lookMotion {}; // par LOOK (own = false : la générale)
    /** Mouvement utilisé pour un look (1..16, 0 = aucun). */
    const Motion& motionFor (int look) const noexcept
    {
        return look >= 1 && look <= numLooks && lookMotion[(size_t) look - 1].own ? lookMotion[(size_t) look - 1] : motion;
    }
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
};

/** Trame Enttec DMX USB Pro « Output Only Send DMX » (label 6) : 0x7E 6 lenLSB lenMSB 0 dmx... 0xE7. */
void encodeEnttecFrame (const uint8_t* dmx, int numChannels, std::vector<uint8_t>& out);
} // namespace prism::lights
