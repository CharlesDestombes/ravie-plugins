#include "Lights.h"
#include "Visuals.h" // palettes de Prism
#include "LaserFigures.h"

static_assert (prism::lights::LaserLook::numChores == prism::lights::numLaserChores, "une choré par valeur de LaserLook::figure");

#include <algorithm>
#include <map>
#include <cmath>

namespace prism::lights
{
namespace
{
struct RoleInfo
{
    Role role;
    const char* name;
};
const RoleInfo roleInfos[] = {
    { Role::fixed, "FIXE" },         { Role::dimmer, "DIMMER" },       { Role::red, "ROUGE" },
    { Role::green, "VERT" },         { Role::blue, "BLEU" },           { Role::white, "BLANC" },
    { Role::amber, "AMBRE" },        { Role::uv, "UV" },               { Role::strobe, "STROBE" },
    { Role::pan, "PAN" },            { Role::panFine, "PAN FIN" },     { Role::tilt, "TILT" },
    { Role::tiltFine, "TILT FIN" },  { Role::moveSpeed, "VITESSE" },   { Role::colorWheel, "ROUE COULEURS" },
    { Role::gobo, "GOBO" },          { Role::laserMode, "LASER MODE" }, { Role::laserPattern, "LASER MOTIF" },
    { Role::laserSize, "LASER TAILLE" }, { Role::laserX, "LASER X" }, { Role::laserY, "LASER Y" },
    { Role::laserRotate, "LASER ROTATION" }, { Role::laserColor, "LASER COULEUR" },
    { Role::fog, "FUMEE" },          { Role::fan, "VENTILATEUR" },
    { Role::laserFamily, "LASER FAMILLE" }, { Role::laser3dPan, "LASER 3D GD" }, { Role::laser3dTilt, "LASER 3D HB" },
    { Role::laserDraw, "LASER DESSIN" }, { Role::laserDots, "LASER POINTS" }, { Role::laserGlitch, "LASER GLITCH" },
    { Role::beamRotate, "ROTATION FAISCEAUX" },
};
} // namespace

const char* roleName (Role r)
{
    for (const auto& info : roleInfos)
        if (info.role == r)
            return info.name;
    return "FIXE";
}

Role roleFromName (const juce::String& name)
{
    for (const auto& info : roleInfos)
        if (name == info.name)
            return info.role;
    return Role::fixed;
}

juce::String channelText (const Channel& c)
{
    juce::String t (roleName (c.role));
    if (c.hasRange() || c.steps > 0)
    {
        t << " " << (c.reversed ? c.hi : c.lo) << "-" << (c.reversed ? c.lo : c.hi);
        if (c.steps > 0)
            t << " /" << c.steps;
        if (c.value != 0)
            t << " +" << c.value;
    }
    else if (c.role == Role::fixed || c.value != 0)
        t << " " << c.value;
    if (c.rest != 0)
        t << " REPOS=" << c.rest;
    if (c.autoValue >= 0)
        t << " AUTO=" << c.autoValue;
    if (c.soundValue >= 0)
        t << " SON=" << c.soundValue;
    return t;
}

bool parseChannel (const juce::String& text, Channel& out)
{
    // « ROLE », « ROLE 200 », « ROLE 0-127 », « ROLE 0-255 /32 », « STROBE 64 REPOS=255 », « LASER MODE 60 AUTO=105 SON=190 »
    // (le rôle peut contenir des espaces)
    auto words = juce::StringArray::fromTokens (text.trim().toUpperCase(), " ", "");
    words.removeEmptyStrings();
    Channel c;
    bool gotValue = false, gotRange = false;
    auto isNumber = [] (const juce::String& w) { return w.isNotEmpty() && w.containsOnly ("0123456789"); };
    while (words.size() > 1)
    {
        const auto w = words[words.size() - 1];
        const auto key = w.upToFirstOccurrenceOf ("=", false, false), num = w.fromFirstOccurrenceOf ("=", false, false);
        if (w.containsChar ('=') && isNumber (num) && (key == "REPOS" || key == "AUTO" || key == "SON"))
        {
            const int v = juce::jlimit (0, 255, num.getIntValue());
            (key == "REPOS" ? c.rest : key == "AUTO" ? c.autoValue : c.soundValue) = v;
        }
        else if (w.startsWithChar ('/') && isNumber (w.substring (1)))
            c.steps = juce::jlimit (1, 256, w.substring (1).getIntValue());
        else if (w.startsWithChar ('+') && isNumber (w.substring (1)))
            c.value = juce::jlimit (0, 255, w.substring (1).getIntValue());
        else if (! gotRange && w.containsChar ('-') && isNumber (w.upToFirstOccurrenceOf ("-", false, false))
                 && isNumber (w.fromFirstOccurrenceOf ("-", false, false)))
        {
            const int a = juce::jlimit (0, 255, w.upToFirstOccurrenceOf ("-", false, false).getIntValue());
            const int b = juce::jlimit (0, 255, w.fromFirstOccurrenceOf ("-", false, false).getIntValue());
            c.lo = juce::jmin (a, b);
            c.reversed = a > b;
            c.hi = juce::jmax (a, b);
            gotRange = true;
        }
        else if (! gotValue && ! gotRange && isNumber (w))
        {
            c.value = juce::jlimit (0, 255, w.getIntValue());
            gotValue = true;
        }
        else
            break;
        words.remove (words.size() - 1);
    }
    const auto role = words.joinIntoString (" ");
    c.role = roleFromName (role);
    if (c.role == Role::fixed && role != roleName (Role::fixed))
        return false;
    out = c;
    return true;
}

const char* fixtureRoleName (int role)
{
    switch (role)
    {
        case roleFollow: return "SUIT LE LOOK";
        case roleAim: return "FIXE SUR LA CIBLE";
        case roleOff: return "ETEINT";
        case roleTour: return "TOUR DES CIBLES";
        default: return "?";
    }
}

const char* targetName (int target)
{
    static const char* names[] = { "BOULE", "DJ", "PISTE", "PLAFOND" };
    return target >= 0 && target < numTargets ? names[target] : "?";
}

const char* aimColourName (int c)
{
    static const char* names[] = { "BLANC", "PALETTE 1", "PALETTE 2", "PALETTE 3", "ROUGE", "ORANGE", "JAUNE", "VERT", "CYAN", "BLEU", "VIOLET" };
    return c >= 0 && c < numAimColours ? names[c] : "?";
}

const char* reactionName (int reaction)
{
    switch (reaction)
    {
        case reactNoFlash: return "SANS FLASHS";
        case reactAmbient: return "AMBIANCE SEULE";
        default: return "SUIT TOUT";
    }
}

const char* groupName (int group)
{
    static const char* names[] = { "AUCUN", "GAUCHE", "DROITE", "CENTRE", "FOND" };
    return group >= 0 && group <= numGroups ? names[group] : "?";
}

const char* kindName (Kind k)
{
    switch (k)
    {
        case Kind::par: return "PAR / LED";
        case Kind::movingHead: return "LYRE";
        case Kind::laser: return "LASER";
        case Kind::other: return "AUTRE";
        case Kind::fog: return "FUMEE";
    }
    return "AUTRE";
}

const char* fogModeName (int mode)
{
    switch (mode)
    {
        case FogSettings::off: return "OFF";
        case FogSettings::autoMode: return "AUTO";
        case FogSettings::manualOnly: return "A LA MAIN";
        default: return "?";
    }
}

const char* styleName (Style s)
{
    switch (s)
    {
        case Style::autoStyle: return "AUTO";
        case Style::pulse: return "PULSE";
        case Style::chase: return "CHASE";
        case Style::drop: return "STROBE DROP";
        case Style::calm: return "CALME";
        case Style::leftRight: return "GAUCHE-DROITE";
        case Style::numStyles: return "?";
    }
    return "?";
}

const char* moveName (Move m)
{
    switch (m)
    {
        case Move::autoMove: return "AUTO";
        case Move::circle: return "CERCLE";
        case Move::figure8: return "HUIT";
        case Move::sweep: return "BALAYAGE";
        case Move::tiltWave: return "VAGUE";
        case Move::fixed: return "FIXE";
        case Move::numMoves: return "?";
    }
    return "?";
}

const char* gestureName (int kind)
{
    static const char* names[] = { "TAILLE", "ROTATION", "BASCULE G-D", "BASCULE H-B", "POSITION X", "POSITION Y", "DESSIN", "POINTILLÉS", "COULEUR" };
    return kind >= 0 && kind < numGestures ? names[kind] : "?";
}

const char* triggerName (int trigger)
{
    static const char* names[] = { "KICK", "BASSES", "CHARLEYS", "TEMPS 1" };
    return trigger >= 0 && trigger < Gesture::numTriggers ? names[trigger] : "?";
}

const char* figureColourName (int c)
{
    static const char* names[] = { "THÈME DU LOOK", "BLANC", "ROUGE", "JAUNE", "VERT", "BLEU CLAIR", "BLEU FONCÉ", "ROSE", "MULTICOLORE", "CONTOUR QUI COURT" };
    return c >= 0 && c < numFigureColours ? names[c] : "?";
}

float gestureDefault (int kind) noexcept
{
    switch (kind)
    {
        case gestureSize: return 100.0f;
        case gestureX:
        case gestureY: return 0.5f;
        default: return 0.0f;
    }
}

float gestureMin (int kind) noexcept { return kind == gestureSize ? 30.0f : 0.0f; }

float gestureMax (int kind) noexcept
{
    return kind == gestureSize ? 200.0f : kind == gestureColour ? (float) (numFigureColours - 1) : 1.0f;
}

double gesturePeriod (int speed) noexcept
{
    static const double beats[] = { 16.0, 8.0, 4.0, 2.0, 1.0 };
    return beats[juce::jlimit (0, 4, speed)];
}

CustomFigure::CustomFigure()
{
    for (int k = 0; k < numGestures; ++k)
        gestures[(size_t) k].value = gestureDefault (k);
}

const char* choreCaseName (int c)
{
    static const char* names[] = { "CALME", "GROOVE", "MONTÉE", "DROP", "BREAK" };
    return c >= 0 && c < numChoreCases ? names[c] : "?";
}

const char* choreColourName (int c)
{
    static const char* names[] = { "COULEUR DES FIGURES", "BLANC", "ROUGE", "JAUNE", "VERT", "BLEU CLAIR", "BLEU FONCÉ", "ROSE",
                                   "MULTICOLORE", "CHANGE À CHAQUE TEMPS", "CHANGE À CHAQUE MESURE" };
    return c >= 0 && c < ChoreMoment::numColourChoices ? names[c] : "?";
}

const char* choreKickName (int k)
{
    static const char* names[] = { "KICK : RIEN", "KICK : GROSSIT", "KICK : TOURNE D'UN CRAN", "KICK : FIGURE SUIVANTE", "KICK : SCINTILLE" };
    return k >= 0 && k < ChoreMoment::numKicks ? names[k] : "?";
}

namespace
{
juce::ValueTree motionTree (const Motion& m, int look)
{
    juce::ValueTree t ("MOTION");
    t.setProperty ("look", look, nullptr);
    t.setProperty ("own", m.own, nullptr);
    t.setProperty ("move", moveName (m.move), nullptr);
    t.setProperty ("beats", m.beats, nullptr);
    t.setProperty ("size", m.size, nullptr);
    t.setProperty ("pan", m.pan, nullptr);
    t.setProperty ("tilt", m.tilt, nullptr);
    t.setProperty ("spread", m.spread, nullptr);
    return t;
}

Motion motionFromTree (const juce::ValueTree& t)
{
    Motion m;
    m.own = (bool) t.getProperty ("own", false);
    const auto name = t.getProperty ("move").toString();
    for (int i = 0; i < (int) Move::numMoves; ++i)
        if (name == moveName ((Move) i))
            m.move = (Move) i;
    m.beats = juce::jlimit (1.0f, 64.0f, (float) t.getProperty ("beats", 8.0f));
    m.size = juce::jlimit (0.0f, 1.0f, (float) t.getProperty ("size", 0.5f));
    m.pan = juce::jlimit (-0.5f, 0.5f, (float) t.getProperty ("pan", 0.0f));
    m.tilt = juce::jlimit (-0.5f, 0.5f, (float) t.getProperty ("tilt", 0.0f));
    m.spread = (bool) t.getProperty ("spread", false);
    return m;
}
} // namespace

bool Profile::has (Role r) const
{
    for (const auto& c : channels)
        if (c.role == r)
            return true;
    return false;
}

std::vector<Profile> builtInProfiles()
{
    using R = Role;
    auto make = [] (const char* name, Kind kind, std::initializer_list<Channel> chans)
    {
        Profile p;
        p.name = name;
        p.kind = kind;
        p.channels = chans;
        p.builtIn = true;
        return p;
    };
    return {
        make ("PAR LED RGB 3 CH", Kind::par, { { R::red }, { R::green }, { R::blue } }),
        make ("PAR LED RGB 7 CH", Kind::par, { { R::dimmer }, { R::red }, { R::green }, { R::blue }, { R::strobe, 10 }, { R::fixed, 0 }, { R::fixed, 0 } }),
        make ("PAR LED RGBW 8 CH", Kind::par, { { R::dimmer }, { R::red }, { R::green }, { R::blue }, { R::white }, { R::strobe, 10 }, { R::fixed, 0 }, { R::fixed, 0 } }),
        make ("PAR LED RGBWA+UV 6 CH", Kind::par, { { R::red }, { R::green }, { R::blue }, { R::white }, { R::amber }, { R::uv } }),
        make ("PAR LED RGBWA+UV 10 CH", Kind::par, { { R::dimmer }, { R::red }, { R::green }, { R::blue }, { R::white }, { R::amber }, { R::uv }, { R::strobe, 10 }, { R::fixed, 0 }, { R::fixed, 0 } }),
        make ("LYRE SPOT 11 CH", Kind::movingHead, { { R::pan }, { R::panFine }, { R::tilt }, { R::tiltFine }, { R::moveSpeed, 0 }, { R::dimmer }, { R::strobe, 10 }, { R::colorWheel }, { R::gobo }, { R::fixed, 0 }, { R::fixed, 0 } }),
        make ("LYRE WASH RGBW 14 CH", Kind::movingHead, { { R::pan }, { R::panFine }, { R::tilt }, { R::tiltFine }, { R::moveSpeed, 0 }, { R::dimmer }, { R::strobe, 10 }, { R::red }, { R::green }, { R::blue }, { R::white }, { R::fixed, 0 }, { R::fixed, 0 }, { R::fixed, 0 } }),
        // SHEHDS LED Beam+Wash 6x15W RGBW 4in1 « Bee Eye » (mode d'emploi du fabricant : menu 1 = adresse, menu 2 « Aisle » = 10 ou
        // 15 canaux). Pan 540°, tilt 180°. Rotation des faisceaux : 0-127 position, 128-190 sens horaire (lent vers 190),
        // 191-255 l'autre sens ; strobe 0 = aucun, 1-255 rapide -> lent ; 15 CH : CH13 macros couleurs, CH14 leur vitesse,
        // dernier canal RESET (245-255) : toujours à 0.
        make ("LYRE SHEHDS BEE EYE 6X15W 15 CH", Kind::movingHead,
              { { R::pan }, { R::panFine }, { R::tilt }, { R::tiltFine }, { R::moveSpeed, 0 }, { R::beamRotate, 0, 128, 190, 0, 0, -1, -1, true },
                { R::dimmer }, { R::strobe, 0, 1, 40, 0 }, { R::red }, { R::green }, { R::blue }, { R::white }, { R::fixed, 0 }, { R::fixed, 0 },
                { R::fixed, 0 } }),
        make ("LYRE SHEHDS BEE EYE 6X15W 10 CH", Kind::movingHead,
              { { R::pan }, { R::tilt }, { R::beamRotate, 0, 128, 190, 0, 0, -1, -1, true }, { R::dimmer }, { R::strobe, 0, 1, 40, 0 },
                { R::red }, { R::green }, { R::blue }, { R::white }, { R::fixed, 0 } }),
        // lightmaXX Triple Derby HP 5x10W RGBAW (Music Store LIG0011008-000), mode DMX 4 canaux (mode d'emploi du fabricant,
        // p. 3 et 5) : CH1 choix des couleurs 0-255 (30 combinaisons, table non publiée : 30 positions égales),
        // CH2 0 = pas de rotation, 1-255 de lente à rapide (Prism s'arrête à 200 : assez vif sans donner le tournis),
        // CH3 0 = pas de strobe, 1-255 de lent à rapide, CH4 dimmer 0-100 %. Adresse : touche MODE jusqu'à « A001 ».
        make ("DERBY LIGHTMAXX TRIPLE HP RGBAW 4 CH", Kind::other,
              { { R::colorWheel, 0, 0, 255, 30 }, { R::beamRotate, 0, 1, 200, 0 }, { R::strobe, 0, 1, 255, 0 }, { R::dimmer } }),
        make ("LASER DMX 7 CH", Kind::laser, { { R::laserMode, 200 }, { R::laserPattern }, { R::laserSize }, { R::laserX }, { R::laserY }, { R::laserRotate }, { R::laserColor } }),
        // BoomToneDJ KUB 1500 RGB, mode DMX 12 canaux (manuel p. 9-10) : CH1 mode (42-83 = DMX), CH2 motifs groupe A,
        // CH3 groupe B, CH4 rotation (0-127 angle, au-delà rotation auto), CH5-6 rotations G/D H/B (0 = aucune),
        // CH7-8 position G/D H/B (0-127, au-delà mouvement auto), CH9 taille (0-63), CH10 dessin progressif,
        // CH11 balayage / points, CH12 couleur. CH1 : 84-125 = animation auto (AUTO=105), 168-209 = animation au son (SON=190).
        // À vérifier sur l'appareil : le profil se copie et se corrige.
        make ("LASER BOOMTONE KUB 1500 RGB 12 CH", Kind::laser,
              { { R::laserMode, 60, 0, 255, 0, 0, 105, 190 }, { R::laserPattern, 0, 0, 255, 0 }, { R::fixed, 0 }, { R::laserRotate, 0, 0, 127, 0 },
                { R::fixed, 0 }, { R::fixed, 0 }, { R::laserX, 0, 0, 127, 0 }, { R::laserY, 0, 0, 127, 0 }, { R::laserSize, 0, 0, 63, 0 },
                { R::fixed, 0 }, { R::fixed, 0 }, { R::laserColor, 0, 0, 255, 0 } }),
        // Le même KUB, mesuré canal par canal par Charles (12/2026) : 16 canaux. CH2 FAMILLE (8 × 32) × CH3 MOTIF (16 × 16)
        // = 128 motifs ; CH5 / CH6 rotations 3D (128+ auto) ; CH10 dessin ; CH11 points ; CH12 couleurs franches 8-63 par 8
        // (blanc, rouge, jaune, vert, bleu clair, bleu foncé, rose) ; CH13-16 : rien / glitchs (à 0).
        make ("LASER BOOMTONE KUB 1500 RGB 16 CH", Kind::laser,
              { { R::laserMode, 60, 0, 255, 0, 0, 105, 190 }, { R::laserFamily, 0, 0, 255, 8 }, { R::laserPattern, 0, 0, 255, 16 },
                { R::laserRotate, 0, 0, 127, 0 }, { R::laser3dPan }, { R::laser3dTilt }, { R::laserX, 0, 0, 127, 0 }, { R::laserY, 0, 0, 127, 0 },
                { R::laserSize, 0, 0, 63, 0, 0, -1, -1, true }, { R::laserDraw }, { R::laserDots }, { R::laserColor, 0, 8, 63, 7 },
                { R::fixed, 0 }, { R::laserGlitch }, { R::fixed, 0 }, { R::fixed, 0 } }),
        make ("STROBE 2 CH", Kind::other, { { R::dimmer }, { R::strobe, 10 } }),
        make ("DIMMER 1 CH", Kind::other, { { R::dimmer } }),
        make ("MACHINE A FUMEE 1 CH", Kind::fog, { { R::fog } }),
        make ("HAZER 2 CH", Kind::fog, { { R::fog }, { R::fan, 160 } }),
    };
}

//==============================================================================
const Profile* Rig::findProfile (const juce::String& name) const
{
    for (const auto& p : customProfiles)
        if (p.name == name)
            return &p;
    static const auto builtIns = builtInProfiles();
    for (const auto& p : builtIns)
        if (p.name == name)
            return &p;
    return nullptr;
}

std::vector<Profile> Rig::allProfiles() const
{
    auto all = builtInProfiles();
    all.insert (all.end(), customProfiles.begin(), customProfiles.end());
    return all;
}

const CustomFigure* Rig::findFigure (int id) const noexcept
{
    for (const auto& f : laserFigures)
        if (f.id == id)
            return &f;
    return nullptr;
}

const CustomChore* Rig::findChore (int id) const noexcept
{
    for (const auto& c : laserChores)
        if (c.id == id)
            return &c;
    return nullptr;
}

int Rig::newFigureId() const noexcept
{
    int id = 1;
    for (const auto& f : laserFigures)
        id = juce::jmax (id, f.id + 1);
    return juce::jmin (id, LaserLook::maxCustomId);
}

int Rig::newChoreId() const noexcept
{
    int id = 1;
    for (const auto& c : laserChores)
        id = juce::jmax (id, c.id + 1);
    return juce::jmin (id, LaserLook::maxCustomId);
}

void Rig::forgetFigure (int id)
{
    const int ref = LaserLook::customFigureBase + id;
    auto fix = [ref] (LaserLook& l)
    {
        if (l.figure == ref)
            l.figure = -1; // CHORÉ ÉQUILIBRÉE
    };
    fix (laser);
    for (auto& l : lookLaser)
        fix (l);
    for (auto& c : laserChores)
        for (auto& m : c.moments)
            m.figures.erase (std::remove (m.figures.begin(), m.figures.end(), ref), m.figures.end());
    laserFigures.erase (std::remove_if (laserFigures.begin(), laserFigures.end(), [id] (const CustomFigure& f) { return f.id == id; }),
                        laserFigures.end());
}

void Rig::forgetChore (int id)
{
    const int ref = -(LaserLook::customChoreBase + id);
    if (laser.figure == ref)
        laser.figure = -1;
    for (auto& l : lookLaser)
        if (l.figure == ref)
            l.figure = -1;
    laserChores.erase (std::remove_if (laserChores.begin(), laserChores.end(), [id] (const CustomChore& c) { return c.id == id; }),
                       laserChores.end());
}

juce::ValueTree figureToTree (const CustomFigure& f)
{
    juce::ValueTree t ("LASERFIG");
    t.setProperty ("id", f.id, nullptr);
    t.setProperty ("name", f.name, nullptr);
    t.setProperty ("motif", f.motif, nullptr);
    juce::StringArray g;
    for (const auto& x : f.gestures)
        g.add (juce::String (x.mode) + ":" + juce::String (x.value, 4) + ":" + juce::String (x.speed) + ":" + juce::String (x.trigger) + ":"
               + juce::String ((int) x.strong) + ":" + juce::String ((int) x.reverse));
    t.setProperty ("gestures", g.joinIntoString (";"), nullptr);
    return t;
}

bool figureFromTree (const juce::ValueTree& t, CustomFigure& f)
{
    if (! t.hasType ("LASERFIG"))
        return false;
    f = CustomFigure();
    f.id = juce::jlimit (0, LaserLook::maxCustomId, (int) t.getProperty ("id", 0));
    f.name = t.getProperty ("name").toString().substring (0, 40);
    f.motif = juce::jlimit (0, 127, (int) t.getProperty ("motif", 0));
    const auto g = juce::StringArray::fromTokens (t.getProperty ("gestures").toString(), ";", "");
    for (int k = 0; k < numGestures && k < g.size(); ++k)
    {
        const auto v = juce::StringArray::fromTokens (g[k], ":", "");
        if (v.size() < 6)
            continue;
        auto& x = f.gestures[(size_t) k];
        x.mode = juce::jlimit (0, (int) Gesture::numModes - 1, v[0].getIntValue());
        x.value = juce::jlimit (gestureMin (k), gestureMax (k), v[1].getFloatValue());
        x.speed = juce::jlimit (0, 4, v[2].getIntValue());
        x.trigger = juce::jlimit (0, (int) Gesture::numTriggers - 1, v[3].getIntValue());
        x.strong = v[4].getIntValue() != 0;
        x.reverse = v[5].getIntValue() != 0;
    }
    return true;
}

namespace
{
juce::ValueTree choreToTree (const CustomChore& c)
{
    juce::ValueTree t ("LASERCHORE");
    t.setProperty ("id", c.id, nullptr);
    t.setProperty ("name", c.name, nullptr);
    for (int k = 0; k < numChoreCases; ++k)
    {
        const auto& m = c.moments[(size_t) k];
        juce::StringArray figs;
        for (int f : m.figures)
            figs.add (juce::String (f));
        t.setProperty ("case" + juce::String (k),
                       figs.joinIntoString (",") + "|" + juce::String (m.every) + "|" + juce::String ((int) m.speedUp) + "|" + juce::String (m.colour)
                           + "|" + juce::String (m.kick),
                       nullptr);
    }
    return t;
}

CustomChore choreFromTree (const juce::ValueTree& t)
{
    CustomChore c;
    c.id = juce::jlimit (0, LaserLook::maxCustomId, (int) t.getProperty ("id", 0));
    c.name = t.getProperty ("name").toString().substring (0, 40);
    for (int k = 0; k < numChoreCases; ++k)
    {
        const auto parts = juce::StringArray::fromTokens (t.getProperty ("case" + juce::String (k)).toString(), "|", "");
        if (parts.size() < 5)
            continue;
        auto& m = c.moments[(size_t) k];
        for (const auto& f : juce::StringArray::fromTokens (parts[0], ",", ""))
            if (f.trim().isNotEmpty())
                if (const int ref = f.getIntValue();
                    (ref >= 1 && ref <= numLaserFigures) || (ref > LaserLook::customFigureBase && ref <= LaserLook::customFigureBase + LaserLook::maxCustomId))
                    m.figures.push_back (ref);
        m.every = juce::jlimit (1, 32, parts[1].getIntValue());
        m.speedUp = parts[2].getIntValue() != 0;
        m.colour = juce::jlimit (0, (int) ChoreMoment::numColourChoices - 1, parts[3].getIntValue());
        m.kick = juce::jlimit (0, (int) ChoreMoment::numKicks - 1, parts[4].getIntValue());
    }
    return c;
}
} // namespace

juce::ValueTree Rig::toTree() const
{
    juce::ValueTree t (treeType);
    t.setProperty ("style", (int) style, nullptr);
    t.setProperty ("master", master, nullptr);
    t.setProperty ("flashmin", flashMin, nullptr);
    t.setProperty ("flashmax", flashMax, nullptr);
    t.setProperty ("movement", movement, nullptr);
    t.setProperty ("lasers", lasers, nullptr);
    t.setProperty ("strobe", strobe, nullptr);
    t.setProperty ("port", port, nullptr);
    juce::StringArray looks;
    for (auto v : lookStyle)
        looks.add (juce::String (v));
    t.setProperty ("lookstyles", looks.joinIntoString (","), nullptr);
    t.setProperty ("fogmode", fog.mode, nullptr);
    t.setProperty ("foglevel", fog.level, nullptr);
    t.setProperty ("fogpuff", fog.puff, nullptr);
    t.setProperty ("fogevery", fog.every, nullptr);
    t.setProperty ("fogdrop", fog.beforeDrop, nullptr);
    t.setProperty ("fogdroppuff", fog.dropPuff, nullptr);
    t.appendChild (motionTree (motion, 0), nullptr);
    auto laserTree = [] (const LaserLook& l, int look)
    {
        juce::ValueTree lt ("LASERLOOK");
        lt.setProperty ("look", look, nullptr);
        lt.setProperty ("own", l.own, nullptr);
        lt.setProperty ("pattern", l.pattern, nullptr);
        lt.setProperty ("colour", l.colour, nullptr);
        lt.setProperty ("still", l.still, nullptr);
        lt.setProperty ("program", l.program, nullptr);
        lt.setProperty ("figure", l.figure, nullptr);
        lt.setProperty ("theme", l.theme, nullptr);
        lt.setProperty ("fun", l.fun, nullptr);
        lt.setProperty ("size", l.size, nullptr);
        return lt;
    };
    t.appendChild (laserTree (laser, 0), nullptr);
    for (int i = 0; i < (int) lookLaser.size(); ++i)
        if (lookLaser[(size_t) i].own)
            t.appendChild (laserTree (lookLaser[(size_t) i], i + 1), nullptr);
    for (int i = 0; i < (int) lookMotion.size(); ++i)
        if (lookMotion[(size_t) i].own)
            t.appendChild (motionTree (lookMotion[(size_t) i], i + 1), nullptr);
    for (const auto& f : laserFigures)
        t.appendChild (figureToTree (f), nullptr);
    for (const auto& c : laserChores)
        t.appendChild (choreToTree (c), nullptr);
    for (const auto& p : customProfiles)
    {
        juce::ValueTree pt ("PROFILE");
        pt.setProperty ("name", p.name, nullptr);
        pt.setProperty ("kind", (int) p.kind, nullptr);
        for (const auto& c : p.channels)
        {
            juce::ValueTree ct ("CH");
            ct.setProperty ("role", roleName (c.role), nullptr);
            ct.setProperty ("value", c.value, nullptr);
            if (c.hasRange())
            {
                ct.setProperty ("lo", c.lo, nullptr);
                ct.setProperty ("hi", c.hi, nullptr);
                if (c.reversed)
                    ct.setProperty ("rev", true, nullptr);
            }
            if (c.steps > 0)
                ct.setProperty ("steps", c.steps, nullptr);
            if (c.rest != 0)
                ct.setProperty ("rest", c.rest, nullptr);
            if (c.autoValue >= 0)
                ct.setProperty ("auto", c.autoValue, nullptr);
            if (c.soundValue >= 0)
                ct.setProperty ("sound", c.soundValue, nullptr);
            pt.appendChild (ct, nullptr);
        }
        t.appendChild (pt, nullptr);
    }
    for (const auto& f : fixtures)
    {
        juce::ValueTree ft ("FIXTURE");
        ft.setProperty ("name", f.name, nullptr);
        ft.setProperty ("profile", f.profile, nullptr);
        ft.setProperty ("address", f.address, nullptr);
        ft.setProperty ("pan", f.panCentre, nullptr);
        ft.setProperty ("tilt", f.tiltCentre, nullptr);
        ft.setProperty ("invert", f.invert, nullptr);
        juce::StringArray aims, parts;
        for (int k = 0; k < numTargets; ++k)
            aims.add (juce::String (f.aimPan[(size_t) k], 4) + ":" + juce::String (f.aimTilt[(size_t) k], 4));
        ft.setProperty ("aims", aims.joinIntoString (","), nullptr);
        ft.setProperty ("aimsset", (int) f.aimsSet, nullptr);
        bool anyPart = false;
        for (const auto& lp : f.look)
        {
            parts.add (juce::String ((int) lp.role) + ":" + juce::String ((int) lp.target) + ":" + juce::String ((int) lp.colour) + ":" + juce::String ((int) lp.level));
            anyPart = anyPart || ! (lp == LookPart {});
        }
        if (anyPart)
            ft.setProperty ("looks", parts.joinIntoString (","), nullptr);
        ft.setProperty ("group", f.group, nullptr);
        ft.setProperty ("tiltmin", f.tiltMin, nullptr);
        ft.setProperty ("tiltmax", f.tiltMax, nullptr);
        if (f.reaction != reactAll)
            ft.setProperty ("reaction", f.reaction, nullptr);
        t.appendChild (ft, nullptr);
    }
    return t;
}

Rig Rig::fromTree (const juce::ValueTree& t)
{
    Rig r;
    if (! t.hasType (treeType))
        return r;
    r.style = (Style) juce::jlimit (0, (int) Style::numStyles - 1, (int) t.getProperty ("style", 0));
    r.master = juce::jlimit (0.0f, 1.0f, (float) t.getProperty ("master", 1.0f));
    r.flashMin = juce::jlimit (0.0f, 1.0f, (float) t.getProperty ("flashmin", 0.0f));
    r.flashMax = juce::jlimit (r.flashMin, 1.0f, (float) t.getProperty ("flashmax", 1.0f));
    r.movement = juce::jlimit (0.0f, 1.0f, (float) t.getProperty ("movement", 0.5f));
    r.lasers = (bool) t.getProperty ("lasers", true);
    r.strobe = (bool) t.getProperty ("strobe", true);
    r.port = t.getProperty ("port").toString();
    auto looks = juce::StringArray::fromTokens (t.getProperty ("lookstyles").toString(), ",", "");
    for (int i = 0; i < (int) r.lookStyle.size() && i < looks.size(); ++i)
        r.lookStyle[(size_t) i] = juce::jlimit (0, (int) Style::numStyles, looks[i].getIntValue());
    r.fog.mode = juce::jlimit (0, (int) FogSettings::numModes - 1, (int) t.getProperty ("fogmode", (int) FogSettings::autoMode));
    r.fog.level = juce::jlimit (0.05f, 1.0f, (float) t.getProperty ("foglevel", 0.8f));
    r.fog.puff = juce::jlimit (0.5f, 20.0f, (float) t.getProperty ("fogpuff", 3.0f));
    r.fog.every = juce::jlimit (10.0f, 600.0f, (float) t.getProperty ("fogevery", 60.0f));
    r.fog.beforeDrop = (bool) t.getProperty ("fogdrop", true);
    r.fog.dropPuff = juce::jlimit (1.0f, 20.0f, (float) t.getProperty ("fogdroppuff", 6.0f));
    for (const auto& child : t)
    {
        if (child.hasType ("PROFILE"))
        {
            Profile p;
            p.name = child.getProperty ("name").toString();
            p.kind = (Kind) juce::jlimit (0, (int) Kind::fog, (int) child.getProperty ("kind", 0));
            for (const auto& ct : child)
            {
                Channel c;
                c.role = roleFromName (ct.getProperty ("role").toString());
                c.value = juce::jlimit (0, 255, (int) ct.getProperty ("value", 0));
                const int lo = juce::jlimit (0, 255, (int) ct.getProperty ("lo", 0)), hi = juce::jlimit (0, 255, (int) ct.getProperty ("hi", 255));
                c.lo = juce::jmin (lo, hi);
                c.hi = juce::jmax (lo, hi);
                c.reversed = (bool) ct.getProperty ("rev", false);
                c.steps = juce::jlimit (0, 256, (int) ct.getProperty ("steps", 0));
                c.rest = juce::jlimit (0, 255, (int) ct.getProperty ("rest", 0));
                c.autoValue = juce::jlimit (-1, 255, (int) ct.getProperty ("auto", -1));
                c.soundValue = juce::jlimit (-1, 255, (int) ct.getProperty ("sound", -1));
                p.channels.push_back (c);
            }
            if (p.name.isNotEmpty() && ! p.channels.empty())
                r.customProfiles.push_back (p);
        }
        else if (child.hasType ("MOTION"))
        {
            const int look = (int) child.getProperty ("look", 0);
            if (look == 0)
            {
                r.motion = motionFromTree (child);
                r.motion.own = false;
            }
            else if (look >= 1 && look <= (int) r.lookMotion.size())
                r.lookMotion[(size_t) look - 1] = motionFromTree (child);
        }
        else if (child.hasType ("LASERLOOK"))
        {
            LaserLook l;
            l.own = (bool) child.getProperty ("own", false);
            l.pattern = juce::jlimit (LaserLook::offPattern, LaserLook::maxPatterns, (int) child.getProperty ("pattern", 0));
            l.colour = juce::jlimit (0, LaserLook::numColours, (int) child.getProperty ("colour", 0));
            l.still = (bool) child.getProperty ("still", false);
            l.program = juce::jlimit (0, (int) LaserLook::numPrograms - 1, (int) child.getProperty ("program", 0));
            const int fig = (int) child.getProperty ("figure", 0);
            l.figure = LaserLook::isCustomFigure (fig) || LaserLook::isCustomChore (fig)
                           ? juce::jlimit (-(LaserLook::customChoreBase + LaserLook::maxCustomId), LaserLook::customFigureBase + LaserLook::maxCustomId, fig)
                           : juce::jlimit (-LaserLook::numChores, numLaserFigures, fig);
            l.size = juce::jlimit (30, 200, (int) child.getProperty ("size", 100));
            l.theme = juce::jlimit (0, numLaserThemes - 1, (int) child.getProperty ("theme", 0));
            l.fun = juce::jlimit (0, (int) LaserLook::numFun - 1, (int) child.getProperty ("fun", (int) LaserLook::funRare));
            const int look = (int) child.getProperty ("look", 0);
            if (look == 0)
            {
                r.laser = l;
                r.laser.own = false;
            }
            else if (look >= 1 && look <= (int) r.lookLaser.size())
                r.lookLaser[(size_t) look - 1] = l;
        }
        else if (child.hasType ("LASERFIG"))
        {
            CustomFigure f;
            if (figureFromTree (child, f) && f.id > 0 && r.findFigure (f.id) == nullptr)
                r.laserFigures.push_back (f);
        }
        else if (child.hasType ("LASERCHORE"))
        {
            const auto c = choreFromTree (child);
            if (c.id > 0 && r.findChore (c.id) == nullptr)
                r.laserChores.push_back (c);
        }
        else if (child.hasType ("FIXTURE"))
        {
            Fixture f;
            f.name = child.getProperty ("name").toString();
            f.profile = child.getProperty ("profile").toString();
            f.address = juce::jlimit (1, 512, (int) child.getProperty ("address", 1));
            f.panCentre = juce::jlimit (0.0f, 1.0f, (float) child.getProperty ("pan", 0.5f));
            f.tiltCentre = juce::jlimit (0.0f, 1.0f, (float) child.getProperty ("tilt", 0.35f));
            f.invert = (bool) child.getProperty ("invert", false);
            const auto aims = juce::StringArray::fromTokens (child.getProperty ("aims").toString(), ",", "");
            for (int k = 0; k < numTargets; ++k)
            {
                f.aimPan[(size_t) k] = f.panCentre;
                f.aimTilt[(size_t) k] = f.tiltCentre;
                if (k < aims.size() && aims[k].containsChar (':'))
                {
                    f.aimPan[(size_t) k] = juce::jlimit (0.0f, 1.0f, aims[k].upToFirstOccurrenceOf (":", false, false).getFloatValue());
                    f.aimTilt[(size_t) k] = juce::jlimit (0.0f, 1.0f, aims[k].fromFirstOccurrenceOf (":", false, false).getFloatValue());
                }
            }
            f.aimsSet = (uint8_t) juce::jlimit (0, (1 << numTargets) - 1, (int) child.getProperty ("aimsset", 0));
            const auto parts = juce::StringArray::fromTokens (child.getProperty ("looks").toString(), ",", "");
            for (int i = 0; i < (int) f.look.size() && i < parts.size(); ++i)
            {
                const auto v = juce::StringArray::fromTokens (parts[i], ":", "");
                if (v.size() != 4)
                    continue;
                auto& lp = f.look[(size_t) i];
                lp.role = (uint8_t) juce::jlimit (0, (int) numFixtureRoles - 1, v[0].getIntValue());
                lp.target = (uint8_t) juce::jlimit (0, numTargets - 1, v[1].getIntValue());
                lp.colour = (uint8_t) juce::jlimit (0, numAimColours - 1, v[2].getIntValue());
                lp.level = (uint8_t) juce::jlimit (0, 100, v[3].getIntValue());
            }
            f.group = juce::jlimit (0, numGroups, (int) child.getProperty ("group", 0));
            const float lo = juce::jlimit (0.0f, 1.0f, (float) child.getProperty ("tiltmin", 0.0f));
            const float hi = juce::jlimit (0.0f, 1.0f, (float) child.getProperty ("tiltmax", 1.0f));
            f.tiltMin = juce::jmin (lo, hi);
            f.tiltMax = juce::jmax (lo, hi);
            f.reaction = juce::jlimit (0, numReactions - 1, (int) child.getProperty ("reaction", 0));
            r.fixtures.push_back (f);
        }
    }
    return r;
}

//==============================================================================
namespace
{
juce::Colour rotateHue (juce::Colour c, float turns)
{
    return c.withHue (std::fmod (c.getHue() + turns + 10.0f, 1.0f));
}

uint8_t byteOf (float v) { return (uint8_t) juce::jlimit (0, 255, juce::roundToInt (v * 255.0f)); }

/** Position 0..7 d'une roue (couleurs, gobos) : 8 positions réparties, décalées de « offset ». */
uint8_t wheelStep (int step, int offset) { return (uint8_t) juce::jlimit (0, 255, offset + ((step % 8 + 8) % 8) * 32 + 4); }
} // namespace

void Engine::render (const Rig& rig, const Inputs& in, double now, double dt, std::array<uint8_t, 512>& universe,
                     std::vector<FixtureView>& views)
{
    dt = juce::jlimit (0.0, 0.2, dt);
    universe.fill (0);
    if (first)
    {
        seenKicks = in.kickCount;
        seenHats = in.hatCount;
        seenDropCues = in.dropCount;
        seenCountdown = in.laserCountdown;
        first = false;
    }

    // --- Ce qu'on entend ---
    const bool newKick = in.kickCount != seenKicks;
    const bool newHat = in.hatCount != seenHats;
    seenKicks = in.kickCount;
    seenHats = in.hatCount;
    const double beatLen = 60.0 / juce::jlimit (40.0, 300.0, in.bpm);
    // Les impulsions retombent, puis un nouveau kick les relance (à fond dès sa trame)
    kickPulse *= (float) std::exp (-dt / 0.16);
    hatPulse *= (float) std::exp (-dt / 0.08);
    if (newKick)
    {
        // Les drops viennent seulement des drop cues de l'appli (page DROPS) : une seule définition du
        // drop pour les visuels et les lumières, et DETECTION AUTO coupée = plus de drop tout seul.
        lastKickTime = now;
        // FLASH SAFE : au plus 3 éclairs par seconde (recommandations épilepsie photosensible)
        if (! in.flashSafe || now - lastFlash >= 0.34)
        {
            kickPulse = 0.6f + 0.4f * juce::jlimit (0.0f, 1.0f, in.kickStrength);
            lastFlash = now;
            ++strobeFlashes;
        }
    }
    // Drop cue (appli) : gobos et motifs laser changent ; avec ECLAIR + RAFALE, une mesure de
    // STROBE DROP quelle que soit l'ambiance
    const bool dropCueNow = in.dropCount != seenDropCues;
    if (dropCueNow)
    {
        ++dropCount;
        if (in.dropBurst)
            dropUntil = cueUntil = now + 4.0 * beatLen;
        seenDropCues = in.dropCount;
    }
    if (newHat)
        hatPulse = 1.0f;
    const float e = 0.45f * in.bands[0] + 0.35f * in.bands[1] + 0.2f * in.bands[2];
    energy += (e - energy) * (float) std::min (1.0, dt / 0.4);
    const bool noKick = now - lastKickTime > 2.0;

    // --- Ambiance : celle du LOOK actif si elle est choisie, sinon la générale ---
    Style style = rig.style;
    if (in.look >= 1 && in.look <= Rig::numLooks && rig.lookStyle[(size_t) in.look - 1] > 0)
        style = (Style) (rig.lookStyle[(size_t) in.look - 1] - 1);
    const long long bar = (long long) std::floor (in.beats / 4.0);
    const bool inDrop = now < dropUntil;
    if (now < cueUntil)
        style = Style::drop;
    if (style == Style::autoStyle)
        style = inDrop ? Style::drop : (noKick ? Style::calm : ((bar / 8) % 2 == 0 ? Style::pulse : Style::chase));
    shownStyle = style;

    // --- Fumée : à la main, bouffées régulières (AUTO), grosse bouffée pendant le break avant le drop ---
    {
        const auto& fs = rig.fog;
        auto startPuff = [&] (double seconds)
        {
            if (now >= fogUntil)
                ++fogPuffCount;
            fogUntil = juce::jmax (fogUntil, now + seconds);
            lastFogStart = now;
        };
        if (fs.mode == FogSettings::autoMode)
        {
            if (in.breakNow && fs.beforeDrop && ! fogBreakServed)
            {
                fogBreakServed = fogInBreak = true;
                startPuff (fs.dropPuff);
            }
            if (now - lastFogStart >= fs.every)
                startPuff (fs.puff);
        }
        if (! in.breakNow)
        {
            // Le drop est tombé (ou le break est fini) : la bouffée du break s'arrête, la salle est pleine
            if (fogInBreak)
                fogUntil = juce::jmin (fogUntil, now);
            fogInBreak = fogBreakServed = false;
        }
        const bool manualFog = in.fog && fs.mode != FogSettings::off;
        if (manualFog && ! fogWasOn)
            ++fogPuffCount;
        fogWasOn = manualFog;
        const bool on = ! in.blackout && (manualFog || (fs.mode == FogSettings::autoMode && now < fogUntil));
        fogOut = on ? fs.level : 0.0f;
    }

    // --- Couleurs : la palette de Prism, tournée par HUE (MULTI tourne déjà avec HUE) ---
    auto pal = prism::palette (in.palette, in.hue);
    if (in.palette < prism::multiPalette)
        pal = { rotateHue (pal.c1, in.hue), rotateHue (pal.c2, in.hue), rotateHue (pal.c3, in.hue) };
    const juce::Colour cols[3] = { pal.c1, pal.c2, pal.c3 };

    // Strobe des drops (STROBE DROP) : boîtier strobe si FLASH SAFE est coupé, sinon 3 éclairs/s au plus
    const bool strobeBurst = rig.strobe && style == Style::drop && inDrop;
    float softStrobe = 1.0f;
    if (strobeBurst)
    {
        const double period = in.flashSafe ? 1.0 / 3.0 : 1.0 / 10.0;
        const double phase = std::fmod (now - (dropUntil - 4.0 * beatLen), period);
        softStrobe = phase < 0.05 ? 1.0f : 0.08f;
    }

    if (in.strobe && ! strobeWasOn)
        strobeStart = now; // le premier éclair tombe sur l'appui
    strobeWasOn = in.strobe;

    const float master = rig.master * in.fade * (0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, in.intensity));
    calmLevel += ((0.25f + 0.6f * energy) - calmLevel) * (float) std::min (1.0, dt / 1.5);

    // --- CHORÉ du laser : où en est la musique ? ---
    // DROP : les 8 mesures après un drop cue ; MONTÉE : break repéré (ou plus de 4 mesures sans kick) avec des
    // charleys / roulements ; CALME : début de break, break sans rien, ambiance CALME ; GROOVE : le reste.
    hatRate += ((newHat && dt > 0.0 ? (float) (beatLen / dt) : 0.0f) - hatRate) * (float) std::min (1.0, dt / (2.0 * beatLen));
    if (dropCueNow)
        dropCueBeat = in.beats;
    if (noKick && ! wasBreak)
        breakStartBeat = in.beats - 2.0 / beatLen; // le break a commencé 2 s avant d'être repéré
    wasBreak = noKick;
    const double breakBeats = noKick ? in.beats - breakStartBeat : 0.0;
    int moment = momentGroove;
    if (in.beats - dropCueBeat < 32.0 && in.beats >= dropCueBeat && ! noKick)
        moment = momentDrop;
    else if (noKick)
        moment = (in.breakNow || breakBeats >= 16.0) && (hatRate >= 1.5f || breakBeats >= 16.0) && energy >= 0.05f ? momentRise : momentCalm;
    else if (style == Style::calm)
        moment = momentCalm;
    if (moment != choreMoment)
    {
        choreMoment = moment;
        momentStartBeat = in.beats;
        ++choreEpisode;
    }
    if (newKick)
        ++kickSteps;
    if (newHat)
        ++hatSteps;
    lowLevel += (0.5f * (in.bands[0] + in.bands[1]) - lowLevel) * (float) std::min (1.0, dt / 0.15);
    if (! bassHigh && lowLevel > 0.45f)
    {
        bassHigh = true; // un coup de basse (gestes SUR LA MUSIQUE : BASSES)
        ++bassSteps;
    }
    else if (bassHigh && lowLevel < 0.3f)
        bassHigh = false;
    if (in.laserCountdown != seenCountdown)
    {
        // Compte à rebours : les 4 temps qui suivent l'appui (un chiffre par temps : 4, 3, 2, 1)
        countdownBeat = std::ceil (in.beats - 0.05);
        seenCountdown = in.laserCountdown;
    }
    figureShown = -1;

    // Aperçu des éditeurs FIGURES / CHORÉS : début, TESTER SUR UN DROP (4 temps de montée puis le drop), et la musique
    // que Prism joue quand rien n'est entendu (un kick par temps, des charleys entre, des doubles-croches en montée)
    const bool previewOn = preview.kind != LaserPreview::none;
    if (previewOn && ! previewWasOn)
    {
        previewStartBeat = in.beats;
        seenDropTest = preview.dropTest;
        previewDropBeat = -1.0e9;
    }
    previewWasOn = previewOn;
    if (previewOn && preview.dropTest != seenDropTest)
    {
        seenDropTest = preview.dropTest;
        previewDropBeat = std::ceil (in.beats - 0.05) + 4.0;
    }
    synthKick *= (float) std::exp (-dt / 0.16);
    synthHat *= (float) std::exp (-dt / 0.08);
    synthLow *= (float) std::exp (-dt / 0.35);
    const bool synth = previewOn && noKick;
    if (synth)
    {
        const double sixteenth = std::floor (in.beats * 4.0) / 4.0;
        if (std::abs (sixteenth - synthBeat) > 0.01)
        {
            const auto inBeat = (int) std::llround ((sixteenth - std::floor (sixteenth)) * 4.0); // 0..3 : double-croche dans le temps
            const bool rise = in.beats >= previewDropBeat - 4.0 && in.beats < previewDropBeat;
            if (inBeat == 0 && ! rise)
            {
                synthKick = synthLow = 1.0f;
                ++synthKicks;
            }
            if (rise || inBeat == 2)
            {
                synthHat = 1.0f;
                ++synthHats;
            }
            synthBeat = sixteenth;
        }
    }

    // Appareils éclairants (pour le chenillard) : PAR, lyres, autres.
    // Réglage de chaque appareil dans le LOOK actif : ceux qui sont sur une cible ou éteints sortent du chenillard
    const bool lookOn = in.look >= 1 && in.look <= Rig::numLooks;
    static const LookPart followPart {};
    auto partOf = [&] (const Fixture& f) -> const LookPart& { return lookOn ? f.look[(size_t) in.look - 1] : followPart; };
    auto isHeadProfile = [] (const Profile& p) { return p.has (Role::pan) || p.has (Role::tilt); };
    const LaserLook& lookLaser = rig.laserFor (in.look);
    // Aperçu : le laser est piloté par Prism, sans motif ni couleur imposés par le look (son thème et sa TAILLE restent)
    LaserLook previewLook = lookLaser;
    previewLook.program = LaserLook::prismProgram;
    previewLook.pattern = LaserLook::autoPattern;
    previewLook.colour = 0;
    previewLook.still = false;
    int numLit = 0, numHeads = 0;
    bool anySides = false; // des appareils dans les groupes GAUCHE / DROITE (ambiance GAUCHE-DROITE)
    for (const auto& f : rig.fixtures)
        if (auto* p = rig.findProfile (f.profile); p != nullptr && p->kind != Kind::laser && p->kind != Kind::fog)
        {
            anySides = anySides || f.group == 1 || f.group == 2;
            const bool held = in.aimAll && isHeadProfile (*p);
            if (partOf (f).role != roleFollow || held)
                continue;
            numHeads += isHeadProfile (*p) ? 1 : 0;
            if (f.reaction == reactAll) // SANS FLASHS / AMBIANCE SEULE : hors du chenillard
                ++numLit;
        }

    // Fondu entre looks : au changement de look, chaque appareil part de ce qu'il montrait (sauf au drop :
    // coupe nette), sur la durée de la TRANSITION du look (COUPE et FLASH : coupe nette)
    if (shown.size() != rig.fixtures.size())
    {
        shown.assign (rig.fixtures.size(), {});
        fadeFrom = shown;
        fadeStart = -1.0;
        lastLook = in.look;
    }
    if (in.look != lastLook)
    {
        const int t = in.transition;
        const double length = t == 2 ? 4.0 * beatLen : (t == 1 || t == 3 || t == 4 ? beatLen : 0.0);
        if (lastLook >= 0 && length > 0.0 && ! dropCueNow)
        {
            fadeFrom = shown;
            fadeStart = now;
            fadeLength = length;
        }
        else
            fadeStart = -1.0;
        lastLook = in.look;
    }
    float fadeK = 1.0f;
    if (fadeStart >= 0.0 && fadeLength > 0.0)
    {
        const auto x = (float) juce::jlimit (0.0, 1.0, (now - fadeStart) / fadeLength);
        fadeK = x * x * (3.0f - 2.0f * x); // départ et arrivée en douceur
        if (x >= 1.0f)
            fadeStart = -1.0;
    }
    const Motion& motion = rig.motionFor (in.look);
    const float moveSize = motion.own ? motion.size : rig.movement;

    views.assign (rig.fixtures.size(), {});
    int litIndex = 0, steadyIndex = 0, headIndex = 0;
    for (size_t fi = 0; fi < rig.fixtures.size(); ++fi)
    {
        const auto& fx = rig.fixtures[fi];
        auto& view = views[fi];
        const auto* profile = rig.findProfile (fx.profile);
        view.address = fx.address;
        if (profile == nullptr)
            continue;
        view.kind = profile->kind;
        view.numChannels = (int) profile->channels.size();
        const bool testing = testFixture == (int) fi;
        const LaserLook& laserLook = previewOn && profile->kind == Kind::laser ? previewLook : lookLaser;
        const bool isHead = isHeadProfile (*profile);
        const LookPart& part = profile->kind == Kind::fog ? followPart : partOf (fx);
        int role = part.role, target = part.target, aimColour = part.colour, aimLevel = part.level;
        if (previewOn && profile->kind == Kind::laser)
            role = roleFollow; // aperçu : même un laser fixe ou éteint dans le look le joue
        if (in.aimAll && isHead)
        {
            // À la main : toutes les lyres sur la 1re cible (BOULE), en blanc plein
            role = roleAim;
            target = aimColour = 0;
            aimLevel = 100;
        }
        if (role == roleTour)
        {
            // TOUR DES CIBLES : une cible réglée par mesure (celle du look si aucune n'est réglée)
            int used[numTargets] {}, count = 0;
            for (int k = 0; k < numTargets; ++k)
                if ((fx.aimsSet >> k) & 1)
                    used[count++] = k;
            target = count > 0 ? used[(size_t) ((bar % count + count) % count)] : target;
            role = roleAim;
        }
        target = juce::jlimit (0, numTargets - 1, target);
        const int index = profile->kind == Kind::laser || profile->kind == Kind::fog || role != roleFollow ? 0
                          : fx.reaction != reactAll ? numLit + steadyIndex++
                                                    : litIndex++;
        const bool mirror = fx.invert != (index % 2 == 1);

        // Couleur et niveau selon l'ambiance
        juce::Colour colour = cols[(size_t) ((index + bar) % 2)];
        float level = 0.0f;
        bool strobing = false;
        switch (style)
        {
            case Style::pulse:
                level = 0.18f + 0.82f * kickPulse;
                break;
            case Style::chase:
            {
                // Chenillard : un appareil allumé par temps, les autres en veilleuse (étincelles des charleys)
                const long long step = (long long) std::floor (in.beats);
                const int active = numLit > 0 ? (int) (step % numLit) : 0;
                level = index == active ? 1.0f : 0.06f + 0.2f * hatPulse;
                colour = cols[(size_t) (bar % 3)];
                break;
            }
            case Style::drop:
                if (strobeBurst)
                {
                    colour = cols[2];
                    level = softStrobe;
                    strobing = ! in.flashSafe && profile->has (Role::strobe);
                    if (strobing)
                        level = 1.0f;
                }
                else
                    level = 0.12f + 0.55f * kickPulse;
                break;
            case Style::leftRight:
            {
                // GAUCHE-DROITE : le groupe GAUCHE sur les temps impairs, DROITE sur les pairs (sans groupes : un
                // appareil sur deux) ; les autres groupes pulsent
                const int side = anySides ? (fx.group == 1 ? 0 : fx.group == 2 ? 1 : -1) : index % 2;
                if (side < 0)
                    level = 0.18f + 0.82f * kickPulse;
                else
                {
                    const double beatPos = std::floor (in.beats);
                    const bool on = ((long long) beatPos % 2 + 2) % 2 == side;
                    level = on ? 0.3f + 0.7f * (float) (1.0 - (in.beats - beatPos)) : 0.05f;
                    colour = cols[(size_t) side];
                }
                break;
            }
            case Style::calm:
            case Style::autoStyle:
            case Style::numStyles:
            {
                const float t = (float) (0.5 + 0.5 * std::sin (in.beats / 32.0 * juce::MathConstants<double>::twoPi + index));
                colour = cols[0].interpolatedWith (cols[1], t);
                level = calmLevel;
                break;
            }
        }
        // PROFONDEUR des flashs : niveau borné entre MIN et MAX (hors CALME et strobe)
        if (style != Style::calm && ! (style == Style::drop && strobeBurst) && profile->kind != Kind::laser && profile->kind != Kind::fog)
        {
            const float lo = juce::jlimit (0.0f, 1.0f, rig.flashMin), hi = juce::jlimit (lo, 1.0f, rig.flashMax);
            level = juce::jlimit (lo, hi, level);
        }
        // RÉACTION SANS FLASHS / AMBIANCE SEULE : couleurs de l'ambiance en fondu lent, lumière stable qui suit
        // doucement l'énergie (comme en CALME) ; ni pulsation, ni chenillard, ni strobe (pas même au pad STROBE)
        const bool steadyLight = fx.reaction != reactAll && profile->kind != Kind::laser && profile->kind != Kind::fog;
        if (steadyLight)
        {
            const float t = (float) (0.5 + 0.5 * std::sin (in.beats / 32.0 * juce::MathConstants<double>::twoPi + index));
            colour = cols[0].interpolatedWith (cols[1], t);
            level = calmLevel;
            strobing = false;
        }
        // STROBE à la main (pad MIDI maintenu) : tous les appareils, mêmes règles que les drops
        if (in.strobe && ! steadyLight)
        {
            colour = cols[2];
            strobing = ! in.flashSafe && profile->has (Role::strobe);
            const double period = in.flashSafe ? 1.0 / 3.0 : 1.0 / 10.0;
            level = strobing ? 1.0f : (std::fmod (now - strobeStart, period) < 0.05 ? 1.0f : 0.08f);
        }
        level = juce::jlimit (0.0f, 1.0f, level * master);

        // Lyres : mouvements calés sur le tempo (trajectoire du look, sinon la générale)
        const float amp = 0.25f * moveSize;
        float pan = fx.panCentre + motion.pan, tilt = fx.tiltCentre + motion.tilt;
        const double b = in.beats;
        // Phase du tour : 0..1 ; « décalées » : chaque lyre a un temps d'avance sur la suivante
        double phase = b / (double) juce::jmax (1.0f, motion.beats);
        if (motion.spread && isHead && numHeads > 1)
            phase += (double) headIndex / (double) numHeads;
        if (isHead && role == roleFollow)
            ++headIndex;
        const auto angle = (float) (std::fmod (phase, 1.0) * juce::MathConstants<double>::twoPi);
        switch (motion.move)
        {
            case Move::circle:
                pan += amp * std::cos (angle);
                tilt += 0.5f * amp * std::sin (angle);
                break;
            case Move::figure8:
                pan += amp * std::sin (angle);
                tilt += 0.5f * amp * std::sin (2.0f * angle);
                break;
            case Move::sweep: // gauche-droite, tilt fixe
                pan += amp * std::sin (angle);
                break;
            case Move::tiltWave: // haut-bas, pan fixe
                tilt += 0.6f * amp * std::sin (angle);
                break;
            case Move::fixed:
            case Move::autoMove:
            case Move::numMoves:
                break;
        }
        switch (motion.move == Move::autoMove ? style : Style::numStyles)
        {
            case Style::pulse: // huit couché sur 2 mesures
            case Style::leftRight:
                pan += amp * (float) std::sin (b / 8.0 * juce::MathConstants<double>::twoPi);
                tilt += 0.5f * amp * (float) std::sin (b / 4.0 * juce::MathConstants<double>::twoPi);
                break;
            case Style::chase: // 4 positions, une par temps
            {
                static const float px[] = { -1.0f, 1.0f, 1.0f, -1.0f }, py[] = { -1.0f, -1.0f, 1.0f, 1.0f };
                const int k = (int) (((long long) std::floor (b) % 4 + 4) % 4);
                pan += amp * px[k];
                tilt += 0.5f * amp * py[k];
                break;
            }
            case Style::calm: // cercle lent (8 mesures)
                pan += amp * (float) std::cos (b / 32.0 * juce::MathConstants<double>::twoPi);
                tilt += 0.5f * amp * (float) std::sin (b / 32.0 * juce::MathConstants<double>::twoPi);
                break;
            case Style::drop: // au centre (le strobe fait le spectacle)
            case Style::autoStyle:
            case Style::numStyles:
                break;
        }
        const bool stillHead = steadyLight && fx.reaction == reactAmbient;
        if (stillHead)
        {
            // AMBIANCE SEULE : la lyre reste sur sa position de repos (décalage VISÉE du look compris)
            pan = fx.panCentre + motion.pan;
            tilt = fx.tiltCentre + motion.tilt;
        }
        if (mirror)
            pan = 2.0f * fx.panCentre - pan;
        pan = juce::jlimit (0.0f, 1.0f, pan);
        tilt = juce::jlimit (0.0f, 1.0f, tilt);
        int gobo = stillHead ? 0 : (int) ((bar / 8 + dropCount) % 8);
        bool openWhite = false; // roue de couleurs sur blanc (position 0)

        // Lasers : allumés quand ça joue (jamais en CALME, ni pendant un blackout), sauf un motif choisi
        // (général ou LOOK) : allumé tant que LASERS est autorisé ; ÉTEINT : jamais
        const auto* patternChannel = [&]() -> const Channel*
        {
            for (const auto& c : profile->channels)
                if (c.role == Role::laserPattern)
                    return &c;
            return nullptr;
        }();
        const auto* familyChannel = [&]() -> const Channel*
        {
            for (const auto& c : profile->channels)
                if (c.role == Role::laserFamily)
                    return &c;
            return nullptr;
        }();
        // Motif combiné : FAMILLE × MOTIF quand le profil a un canal LASER FAMILLE (motif n -> famille n / motifs, motif n % motifs)
        const int patSteps = patternChannel != nullptr ? patternChannel->numSteps (16) : 16;
        const int numPatterns = patSteps * (familyChannel != nullptr ? familyChannel->numSteps (8) : 1);
        const bool pickedPattern = laserLook.pattern > 0;
        bool laserOn = rig.lasers && laserLook.pattern != LaserLook::offPattern && (pickedPattern || (style != Style::calm && ! noKick));
        int pattern = pickedPattern ? (laserLook.pattern - 1) % numPatterns : (int) ((bar / 4 + dropCount) % patSteps);
        float laserX = 0.5f + 0.3f * rig.movement * (float) std::sin (b / 16.0 * juce::MathConstants<double>::twoPi);
        float laserY = 0.5f + 0.2f * rig.movement * (float) std::sin (b / 8.0 * juce::MathConstants<double>::twoPi);
        float laserSize = 0.45f + 0.4f * kickPulse;
        float laserRotate = (float) std::fmod (b / 16.0, 1.0);
        if (laserLook.still)
        {
            laserX = laserY = 0.5f;
            laserSize = 0.6f;
            laserRotate = 0.0f;
        }
        if (laserLook.colour > 0 && profile->kind == Kind::laser)
            colour = juce::Colour::fromHSV ((float) (laserLook.colour - 1) / (float) LaserLook::numColours, 0.9f, 1.0f, 1.0f);

        // LOOK : appareil fixe sur sa cible (la boule à facettes...) dans sa couleur, ou éteint
        if (role == roleAim)
        {
            pan = fx.aimPan[(size_t) target];
            tilt = fx.aimTilt[(size_t) target];
            static const float hues[] = { 0.0f, 0.07f, 0.15f, 0.33f, 0.5f, 0.64f, 0.78f };
            colour = aimColour == 0 ? juce::Colours::white
                     : aimColour <= 3 ? cols[(size_t) (aimColour - 1)]
                                      : juce::Colour::fromHSV (hues[(size_t) juce::jlimit (0, 6, aimColour - 4)], 1.0f, 1.0f, 1.0f);
            level = juce::jlimit (0.0f, 1.0f, rig.master * in.fade * (float) aimLevel / 100.0f);
            strobing = false;
            gobo = 0;
            openWhite = aimColour == 0;
            if (profile->kind == Kind::laser)
            {
                // Laser « fixe » : toujours allumé (si LASERS est autorisé), figé au centre
                laserOn = rig.lasers && laserLook.pattern != LaserLook::offPattern;
                laserX = laserY = 0.5f;
                laserSize = 0.6f;
                laserRotate = 0.0f;
                if (laserLook.colour > 0)
                    colour = juce::Colour::fromHSV ((float) (laserLook.colour - 1) / (float) LaserLook::numColours, 0.9f, 1.0f, 1.0f);
            }
        }
        else if (role == roleOff)
        {
            level = 0.0f;
            strobing = false;
            laserOn = false;
        }
        // Flash d'un groupe à la main : blanc plein tant que le pad est tenu (pas d'éclairs : FLASH SAFE respecté)
        if (fx.group > 0 && ((in.groupFlash >> (fx.group - 1)) & 1) != 0 && profile->kind != Kind::laser && profile->kind != Kind::fog)
        {
            colour = juce::Colours::white;
            level = juce::jlimit (0.0f, 1.0f, rig.master * in.fade);
            strobing = false;
            openWhite = true;
        }
        // FIGURE (motif + mouvement + rotation) ou CHORÉ : Prism choisit la figure selon la musique ; compte à rebours au pad.
        // Les motifs sont égalisés (laserMotifExtent) et réagissent au son selon la figure et la choré.
        // Figures et chorés perso (éditeurs FIGURES / CHORÉS) ; aperçu des éditeurs sur tous les lasers.
        const LaserFigure* figure = nullptr;
        const CustomFigure* custom = nullptr;
        int rawRot = -1, rawX = -1, rawSize = -1, raw3dPan = 0, raw3dTilt = 0, rawDraw = 0, rawDots = 0, rawGlitch = 0;
        int figureColourRaw = -1, figureColourPos = -1;
        bool laserDark = false; // choré perso : aucune figure cochée dans ce moment -> laser éteint
        if (profile->kind == Kind::laser && role != roleAim && role != roleOff && laserLook.program == LaserLook::prismProgram)
        {
            const bool safety = fx.tiltMin > 0.001f || fx.tiltMax < 0.999f;
            const bool usePreview = previewOn;
            const bool fake = usePreview && synth; // aperçu sans musique : Prism joue un kick par temps et des charleys
            // Ce que le laser entend (la vraie musique, ou celle de l'aperçu)
            const float kp = fake ? synthKick : kickPulse, hp = fake ? synthHat : hatPulse, lowv = fake ? 0.6f * synthLow : lowLevel;
            const int ks = fake ? synthKicks : kickSteps, hs = fake ? synthHats : hatSteps, bs = fake ? synthKicks : bassSteps;
            // Moment de la musique pour le laser (l'aperçu impose le sien)
            int lm = choreMoment;
            bool lmBreak = noKick;
            double lmStart = momentStartBeat, lmDrop = dropCueBeat;
            if (usePreview)
            {
                lmBreak = false;
                lmStart = previewStartBeat;
                if (in.beats >= previewDropBeat - 4.0 && in.beats < previewDropBeat)
                {
                    lm = momentRise;
                    lmStart = previewDropBeat - 4.0;
                }
                else if (in.beats >= previewDropBeat && in.beats < previewDropBeat + 32.0)
                    lm = momentDrop, lmStart = lmDrop = previewDropBeat;
                else if (preview.kind == LaserPreview::choreKind)
                {
                    static const int moments[] = { momentCalm, momentGroove, momentRise, momentDrop, momentCalm };
                    const int c = juce::jlimit (0, numChoreCases - 1, preview.choreCase);
                    lm = moments[c];
                    lmBreak = c == caseBreak;
                    // la case tourne en boucle : la montée recommence toutes les 8 mesures, le drop aussi (couleurs du début du drop)
                    const double loop = std::floor (juce::jmax (0.0, in.beats - previewStartBeat) / 32.0) * 32.0;
                    lmStart = previewStartBeat + loop;
                    if (lm == momentDrop)
                        lmDrop = lmStart;
                }
                else
                    lm = momentGroove;
            }
            auto mix = [] (long long v)
            {
                auto x = (uint64_t) v * 0x9E3779B97F4A7C15ull;
                x ^= x >> 29;
                return (int) (x % 1000003ull);
            };
            const int choreIdx = usePreview ? -1 : LaserLook::choreIndex (laserLook.figure);
            const LaserChore* chore = choreIdx >= 0 && choreIdx < numLaserChores ? &laserChores[choreIdx] : nullptr;
            const CustomChore* myChore = usePreview ? (preview.kind == LaserPreview::choreKind ? &preview.chore : nullptr)
                                         : LaserLook::isCustomChore (laserLook.figure) ? rig.findChore (LaserLook::customId (laserLook.figure))
                                                                                         : nullptr;
            const ChoreMoment* cm = nullptr;
            if (myChore != nullptr)
            {
                const int c = lm == momentCalm ? (lmBreak ? caseBreak : caseCalm) : lm == momentRise ? caseRise : lm == momentDrop ? caseDrop : caseGroove;
                cm = &myChore->moments[(size_t) c];
            }
            auto inChore = [&] (const LaserFigure& f) { return chore == nullptr || f.chores == 0 || (f.chores & chore->bit) != 0; };
            double figureStart = 0.0; // début de la figure (animations)
            static const LaserFigure countdownFigure { "4-3-2-1", momentFun,
                                                       { laserCountdownFrames[0], laserCountdownFrames[1], laserCountdownFrames[2], laserCountdownFrames[3] },
                                                       4, 0, 0, 0, fig::prism, fig::prism, 0, 0, 0, false, 4, 0, reactBeatFrames };
            // Une référence de figure (LaserLook::figure > 0) -> intégrée ou perso
            auto pick = [&] (int ref)
            {
                if (ref >= 1 && ref <= numLaserFigures)
                    figure = &laserFigures[ref - 1];
                else if (LaserLook::isCustomFigure (ref))
                    custom = usePreview && preview.kind == LaserPreview::figureKind && preview.figure.id == LaserLook::customId (ref)
                                 ? &preview.figure
                                 : rig.findFigure (LaserLook::customId (ref));
            };
            if (familyChannel != nullptr && in.beats >= countdownBeat && in.beats < countdownBeat + 4.0)
            {
                figure = &countdownFigure;
                figureStart = countdownBeat;
            }
            else if (usePreview && preview.kind == LaserPreview::figureKind)
            {
                custom = &preview.figure;
                figureStart = previewStartBeat;
            }
            else if (! usePreview && laserLook.figure > 0)
            {
                pick (laserLook.figure);
                figureStart = 0.0;
            }
            else if ((chore != nullptr || myChore != nullptr) && (usePreview || ! (noKick && energy < 0.02f))) // CHORÉ : rien sans musique
            {
                // Figure rigolote : pendant le groove, à la 7e mesure d'un bloc de 8 (SOUVENT : chaque bloc ; RARE : 1 sur 4)
                const int fun = chore != nullptr && chore->fun >= 0 ? chore->fun : laserLook.fun;
                if (lm == momentGroove && fun != LaserLook::funNever && ! usePreview)
                {
                    const long long block = (long long) std::floor (in.beats / 32.0);
                    const double pos = in.beats - (double) block * 32.0;
                    const int h = mix (block + 17);
                    int funs[numLaserFigures], numFuns = 0;
                    for (int k = 0; k < numLaserFigures; ++k)
                        if (laserFigures[k].moment == momentFun && inChore (laserFigures[k]) && ! (laserFigures[k].unsafeY && safety))
                            funs[numFuns++] = k;
                    if (numFuns > 0 && (fun == LaserLook::funOften || h % 4 == 0))
                    {
                        const auto& f = laserFigures[funs[h % numFuns]];
                        if (pos >= 24.0 && pos < 24.0 + f.beats)
                        {
                            figure = &f;
                            figureStart = (double) block * 32.0 + 24.0;
                        }
                    }
                }
                if (figure == nullptr)
                {
                    // Une figure du moment, changée au rythme de la choré ; en montée de plus en plus vite
                    const double progress = in.beats - lmStart;
                    const double every = cm != nullptr ? (double) juce::jmax (1, cm->every) : 0.0;
                    const bool accel = cm != nullptr ? cm->speedUp && lm == momentRise : lm == momentRise;
                    const double r1 = cm != nullptr ? every : chore->rise1, r2 = cm != nullptr ? juce::jmax (0.5, every / 2.0) : chore->rise2,
                                 r3 = cm != nullptr ? juce::jmax (0.25, every / 4.0) : chore->rise3;
                    long long segment = 0;
                    if (accel)
                    {
                        const auto steps1 = (long long) std::floor (16.0 / r1), steps2 = (long long) std::floor (8.0 / r2);
                        segment = progress < 16.0 ? (long long) (progress / r1)
                                  : progress < 24.0 ? steps1 + (long long) ((progress - 16.0) / r2)
                                                    : steps1 + steps2 + (long long) ((progress - 24.0) / r3);
                        figureStart = in.beats; // pas d'animation en montée
                    }
                    else
                    {
                        const double period = cm != nullptr ? every
                                              : lm == momentCalm ? chore->calm : lm == momentDrop ? chore->drop : chore->groove;
                        segment = (long long) std::floor (in.beats / period);
                        figureStart = (double) segment * period;
                    }
                    if (cm != nullptr && cm->kick == ChoreMoment::kickNext)
                        segment = ks; // une figure par kick
                    if (cm != nullptr)
                    {
                        // Choré perso : les figures cochées dans la case (une figure disparue ou dangereuse avec la SÉCURITÉ est sautée)
                        int list[64], n = 0;
                        for (int ref : cm->figures)
                        {
                            if (n >= 64)
                                break;
                            if (ref >= 1 && ref <= numLaserFigures ? ! (laserFigures[ref - 1].unsafeY && safety)
                                                                   : LaserLook::isCustomFigure (ref) && rig.findFigure (LaserLook::customId (ref)) != nullptr)
                                list[n++] = ref;
                        }
                        if (n > 0)
                            pick (list[(mix (choreEpisode) + (int) (segment % 1000000)) % n]);
                        else
                            laserDark = true;
                    }
                    else
                    {
                        // HYPNOSE : en groove, les figures calmes aussi
                        const bool calmToo = chore->bit == choreBitHypno && lm == momentGroove;
                        int list[numLaserFigures], n = 0;
                        for (int k = 0; k < numLaserFigures; ++k)
                        {
                            const auto& f = laserFigures[k];
                            if ((f.moment == lm || (calmToo && f.moment == momentCalm)) && inChore (f) && ! (f.unsafeY && safety))
                                list[n++] = k;
                        }
                        if (n > 0)
                            figure = &laserFigures[list[(mix (choreEpisode) + (int) (segment % 1000000)) % n]];
                    }
                }
            }

            // Couleur du thème selon le moment de la musique (figures intégrées, et gestes COULEUR = THÈME DU LOOK)
            const auto& theme = laserThemes[juce::jlimit (0, numLaserThemes - 1, laserLook.theme)];
            auto nearest = [] (juce::Colour c)
            {
                if (c.getSaturation() < 0.3f)
                    return 0;
                const float h = c.getHue();
                return h < 0.08f || h >= 0.92f ? 1 : h < 0.2f ? 2 : h < 0.42f ? 3 : h < 0.58f ? 4 : h < 0.75f ? 5 : 6;
            };
            const bool follow = theme.calm < 0;
            const long long beat = (long long) std::floor (in.beats);
            auto themeColour = [&]
            {
                if (laserLook.colour > 0)
                    figureColourPos = laserLook.colour - 1;
                else if (lm == momentDrop && in.beats - lmDrop < 8.0 && in.beats >= lmDrop && theme.dropRaw >= 0)
                    figureColourRaw = theme.dropRaw; // le drop arrive en multicolore, 2 mesures
                else if (chore != nullptr && chore->colourEvery > 0 && lm != momentCalm)
                {
                    const long long step = beat / chore->colourEvery;
                    if (follow)
                        figureColourPos = chore->colourEvery == 1 ? (int) (step % numLaserColours) : nearest (colour);
                    else
                    {
                        const int seq[4] = { theme.a, theme.b, theme.after, theme.calm };
                        figureColourPos = seq[(size_t) (step % (chore->colourEvery == 1 ? 4 : 2))];
                    }
                }
                else if (follow)
                    figureColourPos = nearest (colour);
                else if (lm == momentCalm)
                    figureColourPos = theme.calm;
                else if (lm == momentDrop)
                    figureColourPos = theme.after;
                else
                    figureColourPos = ((lm == momentRise ? beat : beat / 8) % 2 == 0) ? theme.a : theme.b;
            };
            // Couleurs qui défilent (geste COULEUR en mouvement / sur la musique, choré perso) : celles du thème, ou les 7 du laser
            auto cycleColour = [&] (long long step)
            {
                if (follow)
                    figureColourPos = (int) (((step % numLaserColours) + numLaserColours) % numLaserColours);
                else
                {
                    const int seq[4] = { theme.a, theme.b, theme.after, theme.calm };
                    figureColourPos = seq[(size_t) (((step % 4) + 4) % 4)];
                }
            };

            if (figure != nullptr)
            {
                const int react = figure->react | (chore != nullptr ? chore->react : 0);
                // Image : une par demi-temps (selon la choré), une par kick, ou le temps de la mesure
                int frame = 0;
                if (figure->numFrames > 1)
                {
                    if ((figure->react & reactBeatFrames) != 0)
                        frame = (int) (((long long) std::floor (in.beats - figureStart)) % figure->numFrames);
                    else if ((figure->react & reactKickFrames) != 0)
                        frame = ks % figure->numFrames;
                    else
                        frame = (int) std::floor (juce::jmax (0.0, in.beats - figureStart) * (chore != nullptr ? chore->framesPerBeat : 2.0))
                                % figure->numFrames;
                }
                pattern = figure->frames[juce::jlimit (0, 9, frame)];
                figureShown = figureShown >= 0 ? figureShown : (figure == &countdownFigure ? numLaserFigures : (int) (figure - laserFigures));
                laserOn = usePreview ? ! in.laserKill : rig.lasers && laserLook.pattern != LaserLook::offPattern;
                const double progress = in.beats - lmStart;
                const long long barNow = (long long) std::floor (in.beats / 4.0);

                // Rotation : celle de la figure ; d'un cran par kick (figure ou choré GROOVE) ; sens inversé à chaque mesure (FOLIE)
                rawRot = figure->rot >= 0 ? figure->rot
                         : figure->rot == fig::rotAccel
                             ? 128 + juce::roundToInt (63.0 * juce::jlimit (0.0, 1.0, lm == momentRise ? progress / 32.0 : 0.5))
                         : figure->rot == fig::rotFlip ? ((barNow % 2) == 0 ? 150 : 214)
                                                       : -1;
                if ((figure->react & reactKickRot) != 0 || (chore != nullptr && chore->rotOnKick && figure->rot != 0))
                    rawRot = (ks * 16) % 128; // angle fixe (0-127), 45° par kick
                else if (chore != nullptr && chore->flipRotation && rawRot >= 128 && barNow % 2 == 1)
                    rawRot = rawRot < 192 ? rawRot + 64 : rawRot - 64;

                raw3dPan = figure->h3d;
                if ((react & reactBass3d) != 0 && figure->h3d == 0)
                    raw3dPan = juce::jlimit (0, 40, juce::roundToInt (48.0f * lowv)); // se penche avec les basses (angle fixe)
                raw3dTilt = safety ? 0 : figure->v3d; // SÉCURITÉ PUBLIC : aucune inclinaison 3D haut / bas (elle déplace tout le dessin)
                rawX = figure->x;
                rawDraw = figure->draw;
                rawDots = figure->dots;
                const bool dotsNow = (figure->react & reactHatDots) != 0
                                     || (chore != nullptr && (chore->react & reactHatDots) != 0
                                         && (lm == momentDrop || chore->bit == choreBitCrazy));
                if (dotsNow && hp > 0.5f)
                    rawDots = 200; // scintille sur les charleys
                if (chore != nullptr && chore->glitchOnDrop && lm == momentDrop && in.beats - lmDrop < 1.0)
                    rawGlitch = 200;

                // Position : centre, ou mouvements calés sur le tempo (Y toujours borné par la SÉCURITÉ PUBLIC, plus bas)
                laserX = 0.5f;
                laserRotate = 0.0f;
                laserY = 0.5f;
                if (figure->y == fig::ySheet)
                    laserY = 0.85f - 0.7f * (float) (std::fmod (juce::jmax (0.0, in.beats), 16.0) / 16.0); // vers le public, bornée plus bas
                else if (figure->y == fig::yBounce)
                    laserY = 0.5f + 0.15f * std::abs ((float) std::sin (in.beats * juce::MathConstants<double>::pi));
                if (figure->move == movePingPong)
                    laserX = ((long long) std::floor (in.beats)) % 2 == 0 ? 0.25f : 0.75f;
                else if (figure->move == moveWiper)
                    laserX = 0.5f + 0.32f * (float) std::sin (in.beats * juce::MathConstants<double>::halfPi);
                else if (figure->move == moveSweepY)
                {
                    const float ph = (float) std::fmod (juce::jmax (0.0, in.beats), 8.0) / 8.0f; // descend en 4 temps, remonte en 4
                    laserY = 0.85f - 0.7f * (ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f);
                }

                // Taille : égalisée (le motif sort à peu près à la même taille que les autres), × TAILLE du look, + le kick.
                // Les zooms automatiques du laser (64+) restent, sauf dans une choré qui tape fort sur le kick.
                const float kickAmt = juce::jmax (chore != nullptr ? chore->kickSize : 0.0f, (react & reactKickSize) != 0 ? 0.35f : 0.0f);
                const bool autoZoom = figure->size >= 64 && ! safety && ! (chore != nullptr && chore->kickSize >= 0.4f); // zoom auto : taille inconnue, pas avec une sécurité
                if (autoZoom)
                    rawSize = figure->size;
                else
                {
                    const float extent = (float) juce::jmax ((uint8_t) 20, laserMotifExtent[(size_t) juce::jlimit (0, 127, pattern)]);
                    const float base = 0.5f * laserTargetExtent / extent * (float) laserLook.size / 100.0f;
                    laserSize = juce::jlimit (0.06f, 1.0f, base * (1.0f + kickAmt * kp));
                    rawSize = -1;
                }

                // Couleur : choisie (COULEUR n), sinon le thème selon le moment de la musique (et la cadence de la choré)
                themeColour();
            }
            else if (custom != nullptr)
            {
                // Figure perso : le motif, puis chaque geste (fixe / en mouvement calé sur le tempo / sur la musique)
                pattern = juce::jlimit (0, 127, custom->motif);
                figureShown = figureShown >= 0 ? figureShown : LaserLook::customFigureBase + custom->id;
                laserOn = usePreview ? ! in.laserKill : rig.lasers && laserLook.pattern != LaserLook::offPattern;
                const double barPos = in.beats - 4.0 * std::floor (in.beats / 4.0);
                auto trigPulse = [&] (int t)
                {
                    switch (t)
                    {
                        case Gesture::bassTrigger: return juce::jlimit (0.0f, 1.0f, 1.6f * lowv);
                        case Gesture::hatTrigger: return hp;
                        case Gesture::barTrigger: return (float) std::exp (-barPos * beatLen / 0.18);
                        default: return kp;
                    }
                };
                auto trigSteps = [&] (int t) -> long long
                {
                    switch (t)
                    {
                        case Gesture::bassTrigger: return bs;
                        case Gesture::hatTrigger: return hs;
                        case Gesture::barTrigger: return (long long) std::floor (in.beats / 4.0);
                        default: return ks;
                    }
                };
                auto wave = [&] (const Gesture& g) // -1..1, un aller-retour par période
                {
                    return (float) std::sin (std::fmod (juce::jmax (0.0, in.beats - figureStart) / gesturePeriod (g.speed), 1.0)
                                             * juce::MathConstants<double>::twoPi);
                };
                auto autoRaw = [] (const Gesture& g) { return 128 + juce::jlimit (0, 127, juce::roundToInt ((float) g.speed / 4.0f * 120.0f) + 4); };
                const auto& gs = custom->gestures;

                // TAILLE (en %, égalisée comme les autres figures, × TAILLE du look) ; « respire » en mouvement
                {
                    const auto& g = gs[gestureSize];
                    float pct = juce::jlimit (30.0f, 200.0f, g.value);
                    if (g.mode == Gesture::movingMode)
                        pct *= 0.6f + 0.2f * (1.0f + wave (g));
                    else if (g.mode == Gesture::musicMode)
                        pct *= 1.0f + (g.strong ? 0.6f : 0.2f) * trigPulse (g.trigger);
                    const float extent = (float) juce::jmax ((uint8_t) 20, laserMotifExtent[(size_t) pattern]);
                    laserSize = juce::jlimit (0.06f, 1.0f, 0.5f * laserTargetExtent / extent * pct / 100.0f * (float) laserLook.size / 100.0f);
                    rawSize = -1;
                }
                // ROTATION à plat : angle (0-127 = un tour), calée sur le tempo par Prism (pas la rotation auto du laser)
                {
                    const auto& g = gs[gestureRotate];
                    const float dir = g.reverse ? -1.0f : 1.0f;
                    double turns = g.value;
                    if (g.mode == Gesture::movingMode)
                        turns += dir * juce::jmax (0.0, in.beats - figureStart) / gesturePeriod (g.speed);
                    else if (g.mode == Gesture::musicMode)
                        turns += dir * (double) trigSteps (g.trigger) * (g.strong ? 0.25 : 0.0625);
                    const double frac = turns - std::floor (turns);
                    rawRot = juce::jlimit (0, 127, (int) std::floor (frac * 128.0));
                    laserRotate = (float) frac;
                }
                // BASCULES 3D : angle fixe (0-127), rotation auto du laser (128+, lent -> rapide), ou penche avec la musique
                auto tilt3d = [&] (const Gesture& g)
                {
                    if (g.mode == Gesture::movingMode)
                        return autoRaw (g);
                    float v = g.value;
                    if (g.mode == Gesture::musicMode)
                        v += (g.strong ? 0.5f : 0.15f) * trigPulse (g.trigger);
                    return juce::jlimit (0, 127, juce::roundToInt (v * 127.0f));
                };
                raw3dPan = tilt3d (gs[gestureTiltLR]);
                raw3dTilt = safety ? 0 : tilt3d (gs[gestureTiltUD]); // SÉCURITÉ PUBLIC : pas de bascule haut / bas
                // POSITION X / Y : va-et-vient calé sur le tempo, ou saut sur la musique (Y borné par la SÉCURITÉ, plus bas)
                {
                    const auto& g = gs[gestureX];
                    float x = g.value;
                    if (g.mode == Gesture::movingMode)
                        x += 0.3f * wave (g);
                    else if (g.mode == Gesture::musicMode)
                        x += (g.strong ? 0.3f : 0.1f) * (trigSteps (g.trigger) % 2 == 0 ? -1.0f : 1.0f);
                    laserX = juce::jlimit (0.0f, 1.0f, x);
                    rawX = -1;
                }
                {
                    const auto& g = gs[gestureY];
                    float y = g.value;
                    if (g.mode == Gesture::movingMode)
                        y += 0.25f * wave (g);
                    else if (g.mode == Gesture::musicMode)
                        y += (g.strong ? 0.25f : 0.08f) * trigPulse (g.trigger);
                    laserY = juce::jlimit (0.0f, 1.0f, y);
                }
                // DESSIN : 0 complet, 1-127 se construit ; en mouvement 128+ se dessine puis s'efface ; sur la musique, complet au coup
                {
                    const auto& g = gs[gestureDraw];
                    const int built = juce::jlimit (0, 127, juce::roundToInt (g.value * 127.0f));
                    rawDraw = g.mode == Gesture::movingMode ? autoRaw (g)
                              : g.mode == Gesture::musicMode ? (trigPulse (g.trigger) > 0.5f ? 0 : juce::jmax (g.strong ? 90 : 30, built))
                                                             : built;
                }
                // POINTILLÉS : traits -> nuage de points ; en mouvement, alterne traits / points ; sur la musique, scintille au coup
                {
                    const auto& g = gs[gestureDots];
                    const int base = juce::jlimit (0, 255, juce::roundToInt (g.value * 255.0f));
                    if (g.mode == Gesture::movingMode)
                        rawDots = wave (g) > 0.0f ? juce::jmax (160, base) : base / 4;
                    else if (g.mode == Gesture::musicMode)
                        rawDots = trigPulse (g.trigger) > 0.4f ? (g.strong ? 220 : 150) : base;
                    else
                        rawDots = base;
                }
                // COULEUR : thème du look, une couleur, multicolore, contour ; en mouvement / sur la musique, elle change
                {
                    const auto& g = gs[gestureColour];
                    const int c = juce::jlimit (0, numFigureColours - 1, juce::roundToInt (g.value));
                    if (laserLook.colour > 0)
                        figureColourPos = laserLook.colour - 1; // la couleur fixe du look gagne
                    else if (g.mode == Gesture::movingMode)
                        cycleColour ((long long) std::floor (juce::jmax (0.0, in.beats - figureStart) / gesturePeriod (g.speed)));
                    else if (g.mode == Gesture::musicMode)
                        cycleColour (trigSteps (g.trigger));
                    else if (c >= 1 && c <= 7)
                        figureColourPos = c - 1;
                    else if (c == 8)
                        figureColourRaw = 150; // arc-en-ciel animé
                    else if (c == 9)
                        figureColourRaw = 220; // couleur qui court sur le contour
                    else
                        themeColour();
                }
            }

            // Choré perso : couleur et réaction au kick de la case (par-dessus la figure)
            if (cm != nullptr && (figure != nullptr || custom != nullptr) && figure != &countdownFigure)
            {
                if (laserLook.colour == 0 && cm->colour != ChoreMoment::colourFigure)
                {
                    figureColourRaw = -1;
                    if (cm->colour >= 1 && cm->colour <= 7)
                        figureColourPos = cm->colour - 1;
                    else if (cm->colour == ChoreMoment::colourMulti)
                        figureColourRaw = 150;
                    else if (cm->colour == ChoreMoment::colourEveryBeat)
                        cycleColour (beat);
                    else if (cm->colour == ChoreMoment::colourEveryBar)
                        cycleColour (beat / 4);
                }
                if (cm->kick == ChoreMoment::kickGrow && rawSize < 0)
                    laserSize = juce::jlimit (0.06f, 1.0f, laserSize * (1.0f + 0.5f * kp));
                else if (cm->kick == ChoreMoment::kickTurn)
                {
                    rawRot = (ks * 16) % 128;
                    laserRotate = (float) rawRot / 128.0f;
                }
                else if (cm->kick == ChoreMoment::kickSparkle && kp > 0.5f)
                    rawDots = 200;
            }
        }
        const bool figureMode = figure != nullptr || custom != nullptr;
        if (laserDark)
            laserOn = false;
        if (in.laserKill)
            laserOn = false;

        // Fondu depuis le look d'avant. Les pads tenus à la main (STROBE, LYRES SUR LA BOULE, FLASH d'un groupe)
        // passent tout de suite à fond : ils ne sont pas pris dans le fondu.
        const bool manualHold = (in.strobe && ! steadyLight) || (in.aimAll && isHead)
                                || (fx.group > 0 && ((in.groupFlash >> (fx.group - 1)) & 1) != 0 && profile->kind != Kind::laser
                                    && profile->kind != Kind::fog);
        if (fadeK < 1.0f && fi < fadeFrom.size() && ! manualHold)
        {
            const auto& from = fadeFrom[fi];
            pan = from.pan + (pan - from.pan) * fadeK;
            tilt = from.tilt + (tilt - from.tilt) * fadeK;
            level = from.level + (level - from.level) * fadeK;
            colour = from.colour.interpolatedWith (colour, fadeK);
        }

        if (testing)
        {
            // Test : blanc plein qui clignote (on repère l'appareil), lyre au centre, laser allumé ;
            // VISER : blanc fixe sur la cible
            const int k = juce::jlimit (0, numTargets - 1, testTarget);
            colour = juce::Colours::white;
            level = testAim ? 1.0f : (std::fmod (now, 1.0) < 0.6 ? 1.0f : 0.25f);
            pan = testAim ? fx.aimPan[(size_t) k] : fx.panCentre;
            tilt = testAim ? fx.aimTilt[(size_t) k] : fx.tiltCentre;
            strobing = false;
            if (testAim)
            {
                gobo = 0;
                openWhite = true;
            }
        }
        // SÉCURITÉ PUBLIC : jamais en dehors des bornes, même en test
        tilt = juce::jlimit (fx.tiltMin, fx.tiltMax, tilt);
        if (profile->kind == Kind::laser)
        {
            // Le centre seul ne suffit pas : un motif qui tourne balaie un cercle de rayon = sa demi-longueur.
            // Le centre reste donc à un rayon des bornes ; si la bande est trop étroite, le motif rétrécit.
            if ((fx.tiltMin > 0.001f || fx.tiltMax < 0.999f) && laserLook.program == LaserLook::prismProgram)
            {
                const int pat = familyChannel != nullptr ? juce::jlimit (0, 127, pattern) : -1;
                const float extent = (float) (pat >= 0 ? laserMotifExtent[(size_t) pat] : laserMaxExtent);
                const float half = 0.5f * (fx.tiltMax - fx.tiltMin);
                float radius = laserSafetyRadius * laserSize * extent;
                if (radius > half)
                {
                    laserSize *= half / juce::jmax (1.0e-4f, radius);
                    radius = half;
                }
                laserY = juce::jlimit (fx.tiltMin + radius, fx.tiltMax - radius, laserY);
                rawSize = -1; // la taille calculée ici est celle envoyée
            }
            laserY = juce::jlimit (fx.tiltMin, fx.tiltMax, laserY);
        }
        if (fi < shown.size() && ! manualHold) // un fondu part de ce que montrait le look, pas du pad tenu
            shown[fi] = { pan, tilt, level, colour };
        if (in.blackout && ! testing)
        {
            level = 0.0f;
            strobing = false; // canal strobe à 0 aussi
        }
        const bool laserActive = profile->kind == Kind::laser && (testing || (laserOn && ! in.blackout && master > 0.01f));
        // Programme interne du laser (AUTO / SON) : le canal LASER MODE prend sa valeur, Prism ne pilote plus le reste
        int programValue = -1;
        if (laserActive && ! testing && laserLook.program != LaserLook::prismProgram)
            for (const auto& c : profile->channels)
                if (c.role == Role::laserMode)
                    programValue = laserLook.program == LaserLook::autoProgram ? c.autoValue : c.soundValue;
        const bool laserProgram = programValue >= 0;

        // Canaux
        const bool hasDimmer = profile->has (Role::dimmer);
        float r = colour.getFloatRed(), g = colour.getFloatGreen(), bl = colour.getFloatBlue();
        float w = 0.0f, a = 0.0f, uv = 0.0f;
        if (profile->has (Role::white))
        {
            w = std::min ({ r, g, bl });
            r -= w;
            g -= w;
            bl -= w;
        }
        if (profile->has (Role::amber))
        {
            a = std::max (0.0f, std::min (r, g) - bl);
            r -= a * 0.5f;
            g -= a;
        }
        if (profile->has (Role::uv))
            uv = std::max (0.0f, std::min (r, bl) - g) * 0.6f;
        // Avec dimmer : couleurs pleines, le dimmer fait le niveau (mais tout à 0 quand c'est éteint : blackout)
        const float scale = hasDimmer ? (level > 0.0f ? 1.0f : 0.0f) : level;
        const int base = fx.address - 1;
        const auto pan16 = (uint32_t) juce::jlimit (0, 65535, juce::roundToInt (juce::jlimit (0.0f, 1.0f, pan) * 65535.0f));
        const auto tilt16 = (uint32_t) juce::jlimit (0, 65535, juce::roundToInt (juce::jlimit (0.0f, 1.0f, tilt) * 65535.0f));
        for (size_t c = 0; c < profile->channels.size(); ++c)
        {
            const int ch = base + (int) c;
            if (ch < 0 || ch >= 512)
                continue;
            const auto& def = profile->channels[c];
            uint8_t v = 0;
            switch (def.role)
            {
                case Role::fixed: v = (uint8_t) def.value; break;
                case Role::dimmer: v = def.hasRange() ? (level > 0.0f ? def.scaled (level) : 0) : byteOf (level); break;
                case Role::red: v = byteOf (r * scale); break;
                case Role::green: v = byteOf (g * scale); break;
                case Role::blue: v = byteOf (bl * scale); break;
                case Role::white: v = byteOf (w * scale); break;
                case Role::amber: v = byteOf (a * scale); break;
                case Role::uv: v = byteOf (uv * scale); break;
                case Role::strobe:
                    // Avec une plage : strobe dans la plage ; hors strobe : REPOS (obturateur ouvert sur certains appareils)
                    v = strobing ? (def.hasRange() ? def.scaled (0.75f) : (uint8_t) juce::jlimit (0, 255, def.value + (255 - def.value) * 3 / 4))
                                 : (uint8_t) def.rest;
                    break;
                case Role::pan: v = (uint8_t) (pan16 >> 8); break;
                case Role::panFine: v = (uint8_t) (pan16 & 0xff); break;
                case Role::tilt: v = (uint8_t) (tilt16 >> 8); break;
                case Role::tiltFine: v = (uint8_t) (tilt16 & 0xff); break;
                case Role::moveSpeed: v = (uint8_t) def.value; break;
                case Role::colorWheel:
                {
                    // Position 0 = blanc ; les autres suivent la teinte. Plage / positions du profil si elles sont données.
                    const int n = def.numSteps (8);
                    const int pos = openWhite ? 0 : 1 + (int) std::floor (colour.getHue() * (float) (n - 1));
                    v = def.hasRange() || def.steps > 0 ? def.step (pos, 8) : wheelStep (pos, def.value);
                    break;
                }
                case Role::gobo: v = def.hasRange() || def.steps > 0 ? def.step (gobo, 8) : wheelStep (gobo, def.value); break;
                case Role::laserMode: v = laserActive ? (uint8_t) (laserProgram ? programValue : def.value) : 0; break;
                case Role::laserPattern: v = laserActive && ! laserProgram ? def.step (testing ? 0 : pattern % patSteps, 16) : 0; break;
                case Role::laserFamily: v = laserActive && ! laserProgram ? def.step (testing ? 0 : pattern / patSteps, 8) : 0; break;
                case Role::laserSize: v = laserProgram ? 0 : (figureMode && rawSize >= 0 && ! testing ? (uint8_t) rawSize : def.scaled (laserSize)); break;
                case Role::laserX: v = laserProgram ? 0 : (figureMode && rawX >= 0 && ! testing ? (uint8_t) rawX : def.scaled (laserX)); break;
                case Role::laserY: v = laserProgram ? 0 : def.scaled (laserY); break;
                case Role::laserRotate: v = laserProgram ? 0 : (figureMode && rawRot >= 0 && ! testing ? (uint8_t) rawRot : def.scaled (laserRotate)); break;
                case Role::laser3dPan: v = laserActive && figureMode && ! testing ? (uint8_t) raw3dPan : 0; break;
                case Role::laser3dTilt: v = laserActive && figureMode && ! testing ? (uint8_t) raw3dTilt : 0; break;
                case Role::laserDraw: v = laserActive && figureMode && ! testing ? (uint8_t) rawDraw : 0; break;
                case Role::laserDots: v = laserActive && figureMode && ! testing ? (uint8_t) rawDots : 0; break;
                case Role::laserGlitch: v = laserActive && figureMode && ! testing ? (uint8_t) rawGlitch : 0; break;
                case Role::laserColor:
                {
                    // FIGURE : couleur du thème (valeur brute pour le multicolore) ; sinon COULEUR choisie (général ou
                    // LOOK) : cette position ; sinon la teinte de la palette
                    const int n = def.numSteps (8);
                    const int pos = figureMode && figureColourPos >= 0 ? figureColourPos
                                    : laserLook.colour > 0 ? laserLook.colour - 1 : (int) std::floor (colour.getHue() * (float) n);
                    v = laserProgram ? 0
                        : figureMode && figureColourRaw >= 0 && ! testing ? (uint8_t) figureColourRaw
                        : (def.hasRange() || def.steps > 0 ? def.step (pos, 8) : wheelStep (pos, def.value));
                    break;
                }
                case Role::beamRotate:
                {
                    // Rotation des faisceaux : arrêt au calme, sur une cible, en test ; lente en groove ; rapide au drop
                    const float spin = testing || role != roleFollow || level <= 0.0f || style == Style::calm
                                               || fx.reaction == reactAmbient ? 0.0f
                                       : style == Style::drop && fx.reaction == reactAll ? 0.85f
                                                              : 0.2f;
                    v = spin > 0.0f ? def.scaled (spin) : (uint8_t) def.rest;
                    break;
                }
                case Role::fog: v = byteOf (testing ? 0.5f : fogOut); break;
                case Role::fan: v = (testing || fogOut > 0.0f) ? (uint8_t) def.value : 0; break;
                case Role::numRoles: break;
            }
            universe[(size_t) ch] = v;
        }

        view.colour = colour;
        view.level = level;
        view.pan = pan;
        view.tilt = tilt;
        view.gobo = gobo;
        view.strobing = strobing;
        view.laserPattern = laserActive ? (testing ? 0 : pattern) : -1;
        view.laserX = laserX;
        view.laserY = laserY;
        view.laserSize = laserSize;
        view.laserRotate = laserRotate;
        view.fog = profile->kind == Kind::fog ? (testing ? 0.5f : fogOut) : 0.0f;
    }

    // Adresses qui se chevauchent : signalées dans la liste des appareils
    for (size_t i = 0; i < views.size(); ++i)
        for (size_t j = 0; j < views.size(); ++j)
            if (i != j && views[i].numChannels > 0 && views[j].numChannels > 0)
            {
                const int a0 = views[i].address, a1 = a0 + views[i].numChannels;
                const int b0 = views[j].address, b1 = b0 + views[j].numChannels;
                if (a0 < b1 && b0 < a1)
                    views[i].overlaps = true;
            }
}

//==============================================================================
namespace
{
/** Rôle d'un canal QLC+ : d'après son « Preset » (QLC+ 4.12, OFL), sinon son « Group » / « Colour » (anciens fichiers). */
Channel qxfChannel (const juce::XmlElement& ch, Kind kind)
{
    Channel c;
    const auto preset = ch.getStringAttribute ("Preset");
    const auto* groupEl = ch.getChildByName ("Group");
    const auto group = groupEl != nullptr ? groupEl->getAllSubText().trim() : juce::String();
    const int byte = groupEl != nullptr ? groupEl->getIntAttribute ("Byte", 0) : 0;
    const auto* colourEl = ch.getChildByName ("Colour");
    const auto colour = colourEl != nullptr ? colourEl->getAllSubText().trim() : juce::String();
    const auto name = ch.getStringAttribute ("Name").toLowerCase();

    // Valeur de début de la première capacité dont le nom contient un des mots
    auto capabilityStart = [&ch] (std::initializer_list<const char*> words, int fallback)
    {
        for (const auto* cap : ch.getChildWithTagNameIterator ("Capability"))
        {
            const auto text = cap->getAllSubText().toLowerCase() + " " + cap->getStringAttribute ("Preset").toLowerCase();
            for (const auto* w : words)
                if (text.contains (w))
                    return juce::jlimit (0, 255, cap->getIntAttribute ("Min", fallback));
        }
        return fallback;
    };
    auto capabilityMiddle = [&ch] (const char* word, int fallback)
    {
        for (const auto* cap : ch.getChildWithTagNameIterator ("Capability"))
            if ((cap->getAllSubText().toLowerCase() + " " + cap->getStringAttribute ("Preset").toLowerCase()).contains (word))
                return juce::jlimit (0, 255, (cap->getIntAttribute ("Min", fallback) + cap->getIntAttribute ("Max", fallback)) / 2);
        return fallback;
    };

    auto roleFor = [&]() -> Role
    {
        if (preset.isNotEmpty())
        {
            if (preset == "IntensityMasterDimmer" || preset == "IntensityDimmer")
                return kind == Kind::fog ? Role::fog : Role::dimmer;
            if (preset == "IntensityRed") return Role::red;
            if (preset == "IntensityGreen") return Role::green;
            if (preset == "IntensityBlue") return Role::blue;
            if (preset == "IntensityWhite") return Role::white;
            if (preset == "IntensityAmber") return Role::amber;
            if (preset == "IntensityUV") return Role::uv;
            if (preset == "PositionPan") return Role::pan;
            if (preset == "PositionPanFine") return Role::panFine;
            if (preset == "PositionTilt") return Role::tilt;
            if (preset == "PositionTiltFine") return Role::tiltFine;
            if (preset.startsWith ("SpeedPanTilt")) return Role::moveSpeed;
            if (preset == "ColorWheel" || preset == "ColorMacro") return Role::colorWheel;
            if (preset == "GoboWheel") return Role::gobo;
            if (preset.startsWith ("ShutterStrobe")) return Role::strobe;
            return Role::fixed;
        }
        if (group == "Intensity")
        {
            if (colour == "Red") return Role::red;
            if (colour == "Green") return Role::green;
            if (colour == "Blue") return Role::blue;
            if (colour == "White") return Role::white;
            if (colour == "Amber") return Role::amber;
            if (colour == "UV") return Role::uv;
            if (kind == Kind::fog && (name.contains ("fan") || name.contains ("ventil"))) return Role::fan;
            return kind == Kind::fog ? Role::fog : Role::dimmer;
        }
        if (group == "Pan") return byte == 1 ? Role::panFine : Role::pan;
        if (group == "Tilt") return byte == 1 ? Role::tiltFine : Role::tilt;
        if (group == "Colour") return Role::colorWheel;
        if (group == "Gobo") return Role::gobo;
        if (group == "Shutter") return Role::strobe;
        if (group == "Speed" && (name.contains ("pan") || name.contains ("tilt") || name.contains ("p/t"))) return Role::moveSpeed;
        if (kind == Kind::fog && (name.contains ("fan") || name.contains ("ventil"))) return Role::fan;
        return Role::fixed;
    };
    c.role = roleFor();
    if (c.role == Role::strobe)
    {
        // Début des éclairs ; hors strobe, l'obturateur « ouvert » s'il ne l'est pas à 0
        c.value = capabilityStart ({ "strobe" }, 10);
        const int open = capabilityMiddle ("open", 0);
        const int closedAtZero = capabilityStart ({ "closed", "blackout", "shutter close" }, -1);
        c.rest = closedAtZero == 0 ? open : 0;
    }
    else if (c.role == Role::moveSpeed)
        c.value = 0;
    else if (c.role == Role::fan)
        c.value = 160;
    else if (c.role == Role::fixed)
        c.value = capabilityMiddle ("no function", capabilityMiddle ("open", 0));
    return c;
}
} // namespace

std::vector<Profile> importQxf (const juce::String& xml, juce::String& error)
{
    std::vector<Profile> out;
    const auto doc = juce::XmlDocument::parse (xml);
    if (doc == nullptr || ! doc->hasTagName ("FixtureDefinition"))
    {
        error = "Ce n'est pas un fichier d'appareil QLC+ (.qxf).";
        return out;
    }
    auto text = [&doc] (const char* tag) { const auto* e = doc->getChildByName (tag); return e != nullptr ? e->getAllSubText().trim() : juce::String(); };
    const auto type = text ("Type").toLowerCase();
    Kind kind = Kind::other;
    if (type.contains ("moving head") || type.contains ("scanner"))
        kind = Kind::movingHead;
    else if (type.contains ("laser"))
        kind = Kind::laser;
    else if (type.contains ("smoke") || type.contains ("hazer") || type.contains ("fog"))
        kind = Kind::fog;
    else if (type.contains ("color changer") || type.contains ("led bar") || type.contains ("par"))
        kind = Kind::par;

    std::map<juce::String, Channel> channels;
    for (const auto* ch : doc->getChildWithTagNameIterator ("Channel"))
        channels[ch->getStringAttribute ("Name")] = qxfChannel (*ch, kind);

    const auto base = (text ("Manufacturer") + " " + text ("Model")).toUpperCase().trim();
    for (const auto* mode : doc->getChildWithTagNameIterator ("Mode"))
    {
        Profile p;
        p.kind = kind;
        std::vector<std::pair<int, Channel>> numbered;
        for (const auto* mc : mode->getChildWithTagNameIterator ("Channel"))
        {
            const auto it = channels.find (mc->getAllSubText().trim());
            numbered.emplace_back (mc->getIntAttribute ("Number", (int) numbered.size()), it != channels.end() ? it->second : Channel {});
        }
        std::sort (numbered.begin(), numbered.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [n, c] : numbered)
            p.channels.push_back (c);
        if (p.channels.empty() || p.channels.size() > 64)
            continue;
        const auto modeName = mode->getStringAttribute ("Name").toUpperCase().trim();
        p.name = (base + (modeName.isNotEmpty() ? " - " + modeName : juce::String())).substring (0, 34).trim()
                 + " " + juce::String ((int) p.channels.size()) + " CH";
        out.push_back (p);
    }
    if (out.empty())
        error = "Aucun mode lisible dans ce fichier.";
    return out;
}

void encodeEnttecFrame (const uint8_t* dmx, int numChannels, std::vector<uint8_t>& out)
{
    // Au moins 24 canaux (minimum du protocole Enttec), au plus 512 ; +1 pour le « start code » DMX (0)
    numChannels = juce::jlimit (24, 512, numChannels);
    const int length = numChannels + 1;
    out.clear();
    out.reserve ((size_t) length + 5);
    out.push_back (0x7E);
    out.push_back (6); // Output Only Send DMX Packet Request
    out.push_back ((uint8_t) (length & 0xff));
    out.push_back ((uint8_t) ((length >> 8) & 0xff));
    out.push_back (0); // start code
    for (int i = 0; i < numChannels; ++i)
        out.push_back (dmx[i]);
    out.push_back (0xE7);
}
} // namespace prism::lights
