#include "Lights.h"
#include "Visuals.h" // palettes de Prism

#include <algorithm>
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
        t << " " << c.lo << "-" << c.hi;
        if (c.steps > 0)
            t << " /" << c.steps;
        if (c.value != 0)
            t << " +" << c.value;
    }
    else if (c.role == Role::fixed || c.value != 0)
        t << " " << c.value;
    return t;
}

bool parseChannel (const juce::String& text, Channel& out)
{
    // « ROLE », « ROLE 200 », « ROLE 0-127 », « ROLE 0-255 /32 » (le rôle peut contenir des espaces)
    auto words = juce::StringArray::fromTokens (text.trim().toUpperCase(), " ", "");
    words.removeEmptyStrings();
    Channel c;
    bool gotValue = false, gotRange = false;
    while (words.size() > 1)
    {
        const auto w = words[words.size() - 1];
        if (w.startsWithChar ('/') && w.substring (1).containsOnly ("0123456789") && w.length() > 1)
            c.steps = juce::jlimit (1, 256, w.substring (1).getIntValue());
        else if (w.startsWithChar ('+') && w.substring (1).containsOnly ("0123456789") && w.length() > 1)
            c.value = juce::jlimit (0, 255, w.substring (1).getIntValue());
        else if (! gotRange && w.containsChar ('-') && w.removeCharacters ("-").containsOnly ("0123456789")
                 && w.upToFirstOccurrenceOf ("-", false, false).isNotEmpty() && w.fromFirstOccurrenceOf ("-", false, false).isNotEmpty())
        {
            const int a = juce::jlimit (0, 255, w.upToFirstOccurrenceOf ("-", false, false).getIntValue());
            const int b = juce::jlimit (0, 255, w.fromFirstOccurrenceOf ("-", false, false).getIntValue());
            c.lo = juce::jmin (a, b);
            c.hi = juce::jmax (a, b);
            gotRange = true;
        }
        else if (! gotValue && ! gotRange && w.containsOnly ("0123456789"))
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
        default: return "?";
    }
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
        make ("LASER DMX 7 CH", Kind::laser, { { R::laserMode, 200 }, { R::laserPattern }, { R::laserSize }, { R::laserX }, { R::laserY }, { R::laserRotate }, { R::laserColor } }),
        // BoomToneDJ KUB 1500 RGB, mode DMX 12 canaux (manuel p. 9-10) : CH1 mode (42-83 = DMX), CH2 motifs groupe A,
        // CH3 groupe B, CH4 rotation (0-127 angle, au-delà rotation auto), CH5-6 rotations G/D H/B (0 = aucune),
        // CH7-8 position G/D H/B (0-127, au-delà mouvement auto), CH9 taille (0-63), CH10 dessin progressif,
        // CH11 balayage / points, CH12 couleur. À vérifier sur l'appareil : le profil se copie et se corrige.
        make ("LASER BOOMTONE KUB 1500 RGB 12 CH", Kind::laser,
              { { R::laserMode, 60 }, { R::laserPattern, 0, 0, 255, 0 }, { R::fixed, 0 }, { R::laserRotate, 0, 0, 127, 0 },
                { R::fixed, 0 }, { R::fixed, 0 }, { R::laserX, 0, 0, 127, 0 }, { R::laserY, 0, 0, 127, 0 }, { R::laserSize, 0, 0, 63, 0 },
                { R::fixed, 0 }, { R::fixed, 0 }, { R::laserColor, 0, 0, 255, 0 } }),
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

juce::ValueTree Rig::toTree() const
{
    juce::ValueTree t (treeType);
    t.setProperty ("style", (int) style, nullptr);
    t.setProperty ("master", master, nullptr);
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
        return lt;
    };
    t.appendChild (laserTree (laser, 0), nullptr);
    for (int i = 0; i < (int) lookLaser.size(); ++i)
        if (lookLaser[(size_t) i].own)
            t.appendChild (laserTree (lookLaser[(size_t) i], i + 1), nullptr);
    for (int i = 0; i < (int) lookMotion.size(); ++i)
        if (lookMotion[(size_t) i].own)
            t.appendChild (motionTree (lookMotion[(size_t) i], i + 1), nullptr);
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
            }
            if (c.steps > 0)
                ct.setProperty ("steps", c.steps, nullptr);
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
        ft.setProperty ("aimpan", f.aimPan, nullptr);
        ft.setProperty ("aimtilt", f.aimTilt, nullptr);
        juce::String roles;
        for (auto v : f.lookRole)
            roles << (int) v;
        ft.setProperty ("lookroles", roles, nullptr);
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
                c.steps = juce::jlimit (0, 256, (int) ct.getProperty ("steps", 0));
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
            const int look = (int) child.getProperty ("look", 0);
            if (look == 0)
            {
                r.laser = l;
                r.laser.own = false;
            }
            else if (look >= 1 && look <= (int) r.lookLaser.size())
                r.lookLaser[(size_t) look - 1] = l;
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
            f.aimPan = juce::jlimit (0.0f, 1.0f, (float) child.getProperty ("aimpan", f.panCentre));
            f.aimTilt = juce::jlimit (0.0f, 1.0f, (float) child.getProperty ("aimtilt", f.tiltCentre));
            const auto roles = child.getProperty ("lookroles").toString();
            for (int i = 0; i < (int) f.lookRole.size() && i < roles.length(); ++i)
                f.lookRole[(size_t) i] = (uint8_t) juce::jlimit (0, (int) numFixtureRoles - 1, (int) (roles[i] - '0'));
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
    if (in.dropCount != seenDropCues)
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

    // Appareils éclairants (pour le chenillard) : PAR, lyres, autres
    // Rôle de chaque appareil dans le LOOK actif : ceux qui sont fixes sur leur cible ou éteints sortent du chenillard
    const bool lookOn = in.look >= 1 && in.look <= Rig::numLooks;
    auto roleOf = [&] (const Fixture& f) { return lookOn ? (int) f.lookRole[(size_t) in.look - 1] : (int) roleFollow; };
    const LaserLook& laserLook = rig.laserFor (in.look);
    int numLit = 0, numHeads = 0;
    for (const auto& f : rig.fixtures)
        if (auto* p = rig.findProfile (f.profile); p != nullptr && p->kind != Kind::laser && p->kind != Kind::fog && roleOf (f) == roleFollow)
        {
            ++numLit;
            numHeads += p->has (Role::pan) || p->has (Role::tilt) ? 1 : 0;
        }
    const Motion& motion = rig.motionFor (in.look);
    const float moveSize = motion.own ? motion.size : rig.movement;

    views.assign (rig.fixtures.size(), {});
    int litIndex = 0, headIndex = 0;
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
        const int role = profile->kind == Kind::fog ? (int) roleFollow : roleOf (fx);
        const int index = profile->kind == Kind::laser || profile->kind == Kind::fog || role != roleFollow ? 0 : litIndex++;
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
        // STROBE à la main (pad MIDI maintenu) : tous les appareils, mêmes règles que les drops
        if (in.strobe)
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
        const bool isHead = profile->has (Role::pan) || profile->has (Role::tilt);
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
        if (mirror)
            pan = 2.0f * fx.panCentre - pan;
        pan = juce::jlimit (0.0f, 1.0f, pan);
        tilt = juce::jlimit (0.0f, 1.0f, tilt);
        int gobo = (int) ((bar / 8 + dropCount) % 8);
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
        const int numPatterns = patternChannel != nullptr ? patternChannel->numSteps (16) : 16;
        const bool pickedPattern = laserLook.pattern > 0;
        bool laserOn = rig.lasers && laserLook.pattern != LaserLook::offPattern && (pickedPattern || (style != Style::calm && ! noKick));
        const int pattern = pickedPattern ? (laserLook.pattern - 1) % numPatterns : (int) ((bar / 4 + dropCount) % numPatterns);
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

        // LOOK : appareil fixe sur sa cible (la boule à facettes...) en blanc plein, ou éteint
        if (role == roleAim)
        {
            pan = fx.aimPan;
            tilt = fx.aimTilt;
            colour = juce::Colours::white;
            level = juce::jlimit (0.0f, 1.0f, rig.master * in.fade);
            strobing = false;
            gobo = 0;
            openWhite = true;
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

        if (testing)
        {
            // Test : blanc plein qui clignote (on repère l'appareil), lyre au centre, laser allumé
            colour = juce::Colours::white;
            level = testAim ? 1.0f : (std::fmod (now, 1.0) < 0.6 ? 1.0f : 0.25f);
            pan = testAim ? fx.aimPan : fx.panCentre;
            tilt = testAim ? fx.aimTilt : fx.tiltCentre;
            strobing = false;
            if (testAim)
            {
                gobo = 0;
                openWhite = true;
            }
        }
        if (in.blackout && ! testing)
        {
            level = 0.0f;
            strobing = false; // canal strobe à 0 aussi
        }
        const bool laserActive = profile->kind == Kind::laser && (testing || (laserOn && ! in.blackout && master > 0.01f));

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
                case Role::strobe: v = strobing ? (uint8_t) juce::jlimit (0, 255, def.value + (255 - def.value) * 3 / 4) : 0; break;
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
                case Role::laserMode: v = laserActive ? (uint8_t) def.value : 0; break;
                case Role::laserPattern: v = laserActive ? def.step (testing ? 0 : pattern, 16) : 0; break;
                case Role::laserSize: v = def.scaled (laserSize); break;
                case Role::laserX: v = def.scaled (laserX); break;
                case Role::laserY: v = def.scaled (laserY); break;
                case Role::laserRotate: v = def.scaled (laserRotate); break;
                case Role::laserColor:
                {
                    // COULEUR choisie (général ou LOOK) : cette position ; sinon la teinte de la palette
                    const int n = def.numSteps (8);
                    const int pos = laserLook.colour > 0 ? laserLook.colour - 1 : (int) std::floor (colour.getHue() * (float) n);
                    v = def.hasRange() || def.steps > 0 ? def.step (pos, 8) : wheelStep (pos, def.value);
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
