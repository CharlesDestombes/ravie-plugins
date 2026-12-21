#include "DmxOutput.h"

#include <ravie/ui/RavieLookAndFeel.h>

static_assert (PrismAudioProcessor::numLooks == prism::lights::Rig::numLooks, "Lights.h : une ambiance et une trajectoire par look");

namespace prism::lights
{
using ravie::ui::operator""_fr;

DmxOutput::DmxOutput (PrismAudioProcessor& p) : juce::Thread ("Prism DMX"), processor (p)
{
    for (auto& m : manual)
        m.store (-1);
    seenLightsVersion = processor.lightsVersion.load();
    reloadFromProcessor();
    startThread (juce::Thread::Priority::high);
}

void DmxOutput::setManual (int channel, int value)
{
    if (channel < 1 || channel > 512)
        return;
    const int v = value < 0 ? -1 : juce::jlimit (0, 255, value);
    const int old = manual[(size_t) channel - 1].exchange (v);
    if ((old < 0) != (v < 0))
        manualCount += v < 0 ? -1 : 1;
}

void DmxOutput::releaseManual()
{
    for (auto& m : manual)
        m.store (-1);
    manualCount.store (0);
}

DmxOutput::~DmxOutput()
{
    stopThread (2000);
    // Dernière trame : tout éteint. Le boîtier Enttec répète la dernière trame reçue même après la
    // fermeture du port : sans ça, un laser ou un strobe resterait allumé quand on quitte Prism Live.
    if (port.isOpen())
    {
        auto in = readInputs();
        in.blackout = true; // les lyres gardent leur position
        in.strobe = false;
        engine.testFixture = -1;
        engine.preview = {};
        std::array<uint8_t, 512> universe {};
        std::vector<FixtureView> views;
        engine.render (getRig(), in, juce::Time::getMillisecondCounterHiRes() / 1000.0, 0.0, universe, views);
        encodeEnttecFrame (universe.data(), 512, frame);
        port.write (frame.data(), frame.size());
        juce::Thread::sleep (60); // le temps que la trame parte avant de fermer le port
    }
    port.close();
}

void DmxOutput::reloadFromProcessor()
{
    const juce::ScopedLock sl (rigLock);
    const auto previousPort = rig.port;
    rig = Rig::fromTree (processor.getLightsState());
    portChanged = portChanged || rig.port != previousPort;
}

void DmxOutput::setRig (const Rig& r)
{
    {
        const juce::ScopedLock sl (rigLock);
        portChanged = portChanged || r.port != rig.port;
        rig = r;
    }
    processor.setLightsState (r.toTree());
}

void DmxOutput::setLaserPreview (const Engine::LaserPreview& p)
{
    const juce::ScopedLock sl (rigLock);
    laserPreview = p;
}

void DmxOutput::stopLaserPreview()
{
    const juce::ScopedLock sl (rigLock);
    laserPreview = {};
}

Rig DmxOutput::getRig() const
{
    const juce::ScopedLock sl (rigLock);
    return rig;
}

DmxOutput::Snapshot DmxOutput::snapshot() const
{
    const juce::ScopedLock sl (snapLock);
    return snap;
}

void DmxOutput::publishBeams (const Rig& r, const std::vector<FixtureView>& views)
{
    // Scène FAISCEAUX : un faisceau par lyre et par PAR, dans l'ordre de la liste (comme le simulateur)
    std::array<PrismAudioProcessor::Beam, PrismAudioProcessor::maxBeams> b {};
    int lit = 0;
    for (const auto& v : views)
        lit += v.kind == Kind::par || v.kind == Kind::movingHead || v.kind == Kind::other ? 1 : 0;
    int n = 0, k = 0;
    for (size_t i = 0; i < views.size() && n < PrismAudioProcessor::maxBeams; ++i)
    {
        const auto& v = views[i];
        if (v.kind != Kind::par && v.kind != Kind::movingHead && v.kind != Kind::other)
            continue;
        auto& beam = b[(size_t) n++];
        beam.x = ((float) k++ + 0.5f) / (float) juce::jmax (1, lit);
        if (v.kind == Kind::movingHead)
        {
            beam.angle = (v.pan - 0.5f) * 1.7f;
            beam.spread = 0.035f + 0.05f * (1.0f - v.tilt);
        }
        else
        {
            beam.angle = 0.0f;
            beam.spread = 0.16f;
        }
        beam.level = juce::jlimit (0.0f, 1.0f, v.level);
        beam.argb = v.colour.getARGB();
    }
    juce::ignoreUnused (r);
    processor.setBeams (b.data(), n);
}

Inputs DmxOutput::readInputs() const
{
    Inputs in;
    // AVANCE LUMIÈRES (RÉGLAGES > SON) : temps et kicks montrés en avance du retard du son (0 = tels quels)
    in.beats = processor.livePpq.load() + processor.advanceBeats (processor.advanceLightsMs.load());
    in.bpm = processor.liveBpm.load();
    in.kickCount = processor.lightKickCount.load();
    in.hatCount = processor.features.hatCount.load();
    in.kickStrength = processor.lightKickForce.load();
    for (size_t b = 0; b < in.bands.size(); ++b)
        in.bands[b] = processor.features.bands[b].load();
    in.palette = juce::roundToInt (processor.value ("palette"));
    in.hue = processor.value ("hue");
    in.intensity = processor.value ("intensity");
    in.fade = processor.value ("fade");
    in.flashSafe = processor.value ("safe") > 0.5f;
    in.look = processor.activeLook();
    in.blackout = processor.lightsBlackout.load();
    in.strobe = processor.strobeHeld();
    in.dropCount = processor.dropCount.load();
    in.dropBurst = processor.dropFlashNow.load();
    in.fog = processor.fogManual();
    in.breakNow = processor.dropEnabled.load() && processor.dropState.load() == (int) prism::DropDetector::State::armed;
    in.transition = juce::roundToInt (processor.value ("transition"));
    in.aimAll = processor.lightsAimAll();
    in.laserKill = processor.lightsLaserKill.load();
    in.laserCountdown = processor.lightsLaserCountdown.load();
    in.groupFlash = processor.lightsGroupFlash();
    return in;
}

void DmxOutput::run()
{
    const double period = 1000.0 / framesPerSecond;
    double next = juce::Time::getMillisecondCounterHiRes();
    double last = next, lastAttempt = -1.0e9, fpsWindowStart = next;
    int framesInWindow = 0;
    std::array<uint8_t, 512> universe {};
    std::vector<FixtureView> views;
    Status status = Status::simulator;
    juce::String message = "SIMULATEUR (aucun boîtier choisi)"_fr;
    double fps = 0.0;
    juce::String openedAs; // port vraiment ouvert (celui du réglage, ou celui où le boîtier a été retrouvé)

    while (! threadShouldExit())
    {
        processor.runClockWithoutAudio(); // carte son perdue : le rythme continue quand même
        if (const int v = processor.lightsVersion.load(); v != seenLightsVersion)
        {
            seenLightsVersion = v;
            reloadFromProcessor();
        }
        const double now = juce::Time::getMillisecondCounterHiRes();
        Rig current;
        bool reopen = false;
        {
            const juce::ScopedLock sl (rigLock);
            current = rig;
            engine.preview = laserPreview;
            reopen = portChanged;
            portChanged = false;
        }
        engine.testFixture = testFixture.load();
        engine.testAim = testAim.load();
        engine.testTarget = testTarget.load();
        engine.render (current, readInputs(), now / 1000.0, (now - last) / 1000.0, universe, views);
        last = now;
        publishBeams (current, views);
        // Fenêtre CANAUX : les canaux tenus à la main passent avant le calcul de Prism (même pendant un blackout)
        if (manualCount.load() > 0)
            for (size_t c = 0; c < universe.size(); ++c)
                if (const int v = manual[c].load(); v >= 0)
                    universe[c] = (uint8_t) v;

        // Boîtier : (ré)ouverture du port, toutes les 2 s tant qu'il manque
        if (reopen)
        {
            port.close();
            lastAttempt = -1.0e9;
        }
        if (current.port.isEmpty())
        {
            port.close();
            status = Status::simulator;
            message = "SIMULATEUR (aucun boîtier choisi)"_fr;
        }
        else
        {
            if (! port.isOpen() && now - lastAttempt > 2000.0)
            {
                lastAttempt = now;
                status = Status::connecting;
                openedAs = current.port;
                if (! port.open (current.port.toStdString()))
                {
                    status = Status::error;
                    message = current.port + " : " + juce::String (port.lastError());
                    // Boîtier rebranché ailleurs : son port a changé de nom ; s'il n'y en a qu'un du même genre, c'est lui
                    const auto moved = SerialPort::findMovedPort (current.port.toStdString());
                    if (! moved.empty() && port.open (moved))
                        openedAs = juce::String (moved);
                }
            }
            if (port.isOpen())
            {
                encodeEnttecFrame (universe.data(), 512, frame);
                if (port.write (frame.data(), frame.size()))
                {
                    status = Status::sending;
                    message = openedAs == current.port ? current.port + " : ENVOI DMX"
                                                       : openedAs + " : ENVOI DMX (BOÎTIER RETROUVÉ, CHOISI SUR "_fr + current.port + ")";
                    ++framesInWindow;
                }
                else
                {
                    status = Status::error;
                    message = current.port + " : " + juce::String (port.lastError());
                    port.close();
                }
            }
        }
        if (now - fpsWindowStart >= 1000.0)
        {
            fps = framesInWindow * 1000.0 / (now - fpsWindowStart);
            framesInWindow = 0;
            fpsWindowStart = now;
        }

        {
            const juce::ScopedLock sl (snapLock);
            snap.universe = universe;
            snap.views = views;
            snap.status = status;
            snap.message = message;
            snap.fps = status == Status::sending ? fps : 0.0;
            snap.style = engine.currentStyle();
            snap.fog = engine.fogLevel();
            snap.fogPuffs = engine.fogPuffs();
            snap.laserMoment = engine.laserMoment();
            snap.laserFigure = engine.laserFigureShown();
            snap.laserPreview = engine.preview.kind != Engine::LaserPreview::none;
        }

        next += period;
        const double wait = next - juce::Time::getMillisecondCounterHiRes();
        if (wait < -100.0)
            next = juce::Time::getMillisecondCounterHiRes(); // retard (veille, débogueur) : on repart
        else if (wait > 0.0)
            juce::Thread::wait ((int) wait);
    }
}
} // namespace prism::lights
