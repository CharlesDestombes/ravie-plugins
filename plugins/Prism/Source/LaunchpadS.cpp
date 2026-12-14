#include "LaunchpadS.h"

#include "DropDetector.h"
#include "PluginProcessor.h"
#include "Visuals.h"

namespace prism::live
{
namespace
{
using P = PrismAudioProcessor;
// Rangées de la grille (0 en haut)
constexpr int rowLooksA = 0, rowLooksB = 1, rowNav = 2, rowScenesA = 3, rowScenesB = 4, rowPalettes = 5, rowTransitions = 6, rowLive = 7;
constexpr int numTransitions = 6;
// Rangée 8
constexpr int liveBlackout = 0, liveStrobe = 1, liveFog = 2, liveDrop = 3, liveTap = 4, liveDownbeat = 5, liveFlashLeft = 6, liveFlashRight = 7;
// Rangée 3 : OFF, précédent, suivant, LYRES SUR LA BOULE (tenu), LASER coupé / relancé, -, setlist
constexpr int navAim = 3, navLaser = 4;
constexpr int dropReadyButton = LaunchpadS::top + 7;

const uint8_t red = LaunchpadS::colour (3, 0), redDim = LaunchpadS::colour (1, 0), green = LaunchpadS::colour (0, 3),
              greenDim = LaunchpadS::colour (0, 1), amber = LaunchpadS::colour (3, 3), amberDim = LaunchpadS::colour (1, 1),
              yellow = LaunchpadS::colour (2, 3), orange = LaunchpadS::colour (3, 1);

int sceneForPad (int row, int col) noexcept
{
    if (row == rowScenesA)
        return col;
    if (row == rowScenesB && col <= P::autoScene - 8)
        return 8 + col;
    return -1;
}

void setParam (P& p, const char* id, float plain)
{
    // Un look est actif et le réglage en fait partie : on reprend la main à partir du look (comme le clavier)
    if (P::lookIndex (id) >= 0 && p.activeLook() > 0)
        p.leaveLook();
    auto* prm = p.apvts.getParameter (id);
    if (prm == nullptr)
        return;
    const float norm = prm->convertTo0to1 (plain);
    if (std::abs (prm->getValue() - norm) < 1.0e-6f)
        return;
    prm->beginChangeGesture();
    prm->setValueNotifyingHost (norm);
    prm->endChangeGesture();
}
} // namespace

LaunchpadS*& LaunchpadS::instance()
{
    static LaunchpadS* current = nullptr;
    return current;
}

LaunchpadS::LaunchpadS (PrismAudioProcessor& p, juce::AudioDeviceManager* dm) : processor (p), deviceManager (dm)
{
    instance() = this;
    startTimer (25);
}

LaunchpadS::~LaunchpadS()
{
    stopTimer();
    cancelPendingUpdate();
    disconnect();
    if (instance() == this)
        instance() = nullptr;
}

void LaunchpadS::setEnabled (bool on)
{
    enabled.store (on);
    if (! on)
        disconnect();
    ticks = 0; // on cherche l'appareil tout de suite
}

juce::String LaunchpadS::getDeviceName() const
{
    const juce::ScopedLock sl (nameLock);
    return deviceName;
}

bool LaunchpadS::isLaunchpadName (const juce::String& name)
{
    const auto n = name.toLowerCase();
    if (! n.contains ("launchpad"))
        return false;
    // Autres générations (autre protocole) : MK2, Pro, X, Mini MK3
    for (auto* other : { "mk2", "mk3", "pro", "launchpad x", "lpx" })
        if (n.contains (other))
            return false;
    return true;
}

int LaunchpadS::buttonFromMidi (const juce::MidiMessage& m, bool& down) noexcept
{
    if (m.isNoteOnOrOff())
    {
        const int note = m.getNoteNumber(), row = note / 16, col = note % 16;
        down = m.isNoteOn(); // note on de vélocité 0 = relâchement
        if (row > 7 || col > 8)
            return -1;
        return col == 8 ? right + row : pad (row, col);
    }
    if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (cc < 104 || cc > 111)
            return -1;
        down = m.getControllerValue() > 0;
        return top + cc - 104;
    }
    return -1;
}

juce::MidiMessage LaunchpadS::ledMessage (int button, uint8_t velocity)
{
    if (button >= top && button < right)
        return juce::MidiMessage::controllerEvent (1, 104 + button - top, velocity);
    const int note = button >= right ? 16 * (button - right) + 8 : 16 * (button / 8) + button % 8;
    return juce::MidiMessage::noteOn (1, note, velocity);
}

uint8_t LaunchpadS::nearestColour (juce::Colour c, bool bright) noexcept
{
    // Le Launchpad n'a que rouge + vert : on place la teinte entre rouge (0), ambre et vert
    int r = 3, g = 3; // couleurs peu saturées (blanc, gris) : ambre
    if (c.getSaturation() > 0.25f)
    {
        const float h = c.getHue();
        if (h < 0.04f || h >= 0.88f) { r = 3; g = 0; }      // rouge, rose
        else if (h < 0.09f) { r = 3; g = 1; }                // orange
        else if (h < 0.14f) { r = 3; g = 2; }
        else if (h < 0.19f) { r = 3; g = 3; }                // jaune -> ambre
        else if (h < 0.26f) { r = 2; g = 3; }
        else if (h < 0.62f) { r = 0; g = 3; }                // vert, cyan, bleu clair
        else if (h < 0.75f) { r = 1; g = 3; }                // bleu
        else { r = 3; g = 1; }                               // violet, magenta
    }
    if (! bright)
    {
        r = r >= 2 ? 1 : 0;
        g = g >= 2 ? 1 : 0;
    }
    return colour (r, g);
}

void LaunchpadS::press (int button, bool down)
{
    auto& p = processor;
    if (button < 0 || button >= numButtons)
        return;
    // Boutons tenus : actifs tant qu'on appuie
    if (button == pad (rowLive, liveStrobe))
    {
        p.runAction (P::midiStrobe, down);
        return;
    }
    if (button == pad (rowLive, liveFog))
    {
        p.runAction (P::midiFog, down);
        return;
    }
    // Lumières à la main : lyres sur la BOULE et flashs GAUCHE / DROITE, tant qu'on appuie
    if (button == pad (rowNav, navAim))
    {
        p.runAction (P::midiAimAll, down);
        return;
    }
    if (button == pad (rowLive, liveFlashLeft) || button == pad (rowLive, liveFlashRight))
    {
        p.runAction (P::midiFlashGroup1 + (button == pad (rowLive, liveFlashLeft) ? 0 : 1), down);
        return;
    }
    if (! down)
        return;

    if (button >= right)
    {
        setParam (p, "intensity", intensityForRow (button - right));
        return;
    }
    if (button >= top)
    {
        if (button == dropReadyButton)
            p.runAction (P::midiDrop, true);
        else if (button == top)
            p.runAction (P::midiDownbeat, true);
        return;
    }

    const int row = button / 8, col = button % 8;
    if (row == rowLooksA || row == rowLooksB)
    {
        p.runAction (P::actionForLook (row * 8 + col + 1), true); // look vide : rien
        return;
    }
    if (row == rowNav)
    {
        switch (col)
        {
            case 0: p.runAction (P::midiLookOff, true); break;
            case 1: p.runAction (P::midiLookPrev, true); break;
            case 2: p.runAction (P::midiLookNext, true); break;
            case navLaser: p.runAction (P::midiLaserKill, true); break;
            case 6: p.runAction (P::midiSetPrev, true); break;
            case 7: p.runAction (P::midiSetNext, true); break;
            default: break;
        }
        return;
    }
    if (const int scene = sceneForPad (row, col); scene >= 0)
    {
        p.midiScene.store (-1);
        setParam (p, "scene", (float) scene);
        return;
    }
    if (row == rowPalettes)
    {
        if (col < P::numPalettes)
            setParam (p, "palette", (float) col);
        else
            setParam (p, "textover", p.value ("textover") > 0.5f ? 0.0f : 1.0f);
        return;
    }
    if (row == rowTransitions)
    {
        if (col < numTransitions)
            setParam (p, "transition", (float) col);
        else if (col == 6)
            setParam (p, "overlay", p.value ("overlay") > 0.5f ? 0.0f : 1.0f);
        return; // FLASH SAFE : témoin seulement (jamais coupé par erreur en plein set)
    }
    if (row == rowLive)
    {
        switch (col)
        {
            case liveBlackout: p.runAction (P::midiBlackout, true); break;
            case liveDrop: p.runAction (P::midiDrop, true); break;
            case liveTap: p.tap(); break;
            case liveDownbeat: p.runAction (P::midiDownbeat, true); break;
            default: break;
        }
    }
}

std::array<uint8_t, LaunchpadS::numButtons> LaunchpadS::computeLeds() const
{
    auto& p = processor;
    std::array<uint8_t, numButtons> leds;
    leds.fill (off);
    const int active = p.activeLook();
    const int paletteIdx = P::lookIndex ("palette"), hueIdx = P::lookIndex ("hue");
    const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;

    // LOOKS : couleur de la palette du look ; le look actif brille fort
    for (int look = 1; look <= P::numLooks; ++look)
    {
        if (! p.hasLook (look))
            continue;
        auto c = prism::palette (juce::roundToInt (p.lookValue (look, paletteIdx)), 0.0f).c1;
        if (const float hue = p.lookValue (look, hueIdx); hue > 0.001f)
            c = c.withRotatedHue (hue);
        leds[(size_t) look - 1] = nearestColour (c, look == active);
    }

    // Navigation
    leds[(size_t) pad (rowNav, 0)] = active > 0 ? red : redDim;
    leds[(size_t) pad (rowNav, 1)] = greenDim;
    leds[(size_t) pad (rowNav, 2)] = greenDim;
    leds[(size_t) pad (rowNav, navAim)] = p.lightsAimAll() ? yellow : amberDim;
    leds[(size_t) pad (rowNav, navLaser)] = p.lightsLaserKill.load() ? (blink ? red : redDim) : green;
    if (p.setlistLength.load() > 0)
    {
        leds[(size_t) pad (rowNav, 6)] = amberDim;
        leds[(size_t) pad (rowNav, 7)] = amber;
    }

    // Scènes, palettes, transitions : celle à l'image brille
    const int midi = p.midiScene.load();
    const int scene = midi >= 0 ? midi : juce::roundToInt (p.value ("scene"));
    for (int row : { rowScenesA, rowScenesB })
        for (int col = 0; col < 8; ++col)
            if (const int s = sceneForPad (row, col); s >= 0)
                leds[(size_t) pad (row, col)] = s == scene ? (s == P::autoScene ? amber : yellow) : (s == P::autoScene ? amberDim : greenDim);
    const int palette = juce::roundToInt (p.value ("palette"));
    for (int i = 0; i < P::numPalettes; ++i)
        leds[(size_t) pad (rowPalettes, i)] = nearestColour (prism::palette (i, 0.0f).c1, i == palette);
    leds[(size_t) pad (rowPalettes, 7)] = p.value ("textover") > 0.5f ? amber : amberDim;
    const int transition = juce::roundToInt (p.value ("transition"));
    for (int i = 0; i < numTransitions; ++i)
        leds[(size_t) pad (rowTransitions, i)] = i == transition ? orange : redDim;
    leds[(size_t) pad (rowTransitions, 6)] = p.value ("overlay") > 0.5f ? amber : amberDim;
    leds[(size_t) pad (rowTransitions, 7)] = p.value ("safe") > 0.5f ? green : red;

    // Direct
    const bool blackout = p.lightsBlackout.load();
    leds[(size_t) pad (rowLive, liveBlackout)] = blackout ? (blink ? red : redDim) : redDim;
    leds[(size_t) pad (rowLive, liveStrobe)] = p.lightsStrobe.load() ? amber : amberDim;
    leds[(size_t) pad (rowLive, liveFog)] = p.fogManual() ? green : greenDim;
    const bool dropReady = p.dropEnabled.load() && p.dropState.load() == (int) prism::DropDetector::State::armed;
    leds[(size_t) pad (rowLive, liveDrop)] = dropReady ? (blink ? red : orange) : redDim;
    const double ppq = juce::jmax (0.0, p.currentPpq());
    const double inBeat = ppq - std::floor (ppq);
    leds[(size_t) pad (rowLive, liveTap)] = inBeat < 0.2 ? green : greenDim;
    leds[(size_t) pad (rowLive, liveDownbeat)] = amberDim;
    const int flash = p.lightsGroupFlash();
    leds[(size_t) pad (rowLive, liveFlashLeft)] = (flash & 1) != 0 ? yellow : amberDim;
    leds[(size_t) pad (rowLive, liveFlashRight)] = (flash & 2) != 0 ? yellow : amberDim;

    // Rond du haut : les 4 temps (le 1 en rouge), puis DROP PRET
    const int beat = (int) std::floor (std::fmod (ppq, 4.0));
    for (int b = 0; b < 4; ++b)
        leds[(size_t) (top + b)] = b == beat ? (b == 0 ? red : green) : off;
    leds[(size_t) dropReadyButton] = dropReady ? (blink ? red : off) : off;

    // Ronds de droite : INTENSITY en barre (vert en bas, ambre, rouge en haut)
    const float intensity = p.value ("intensity");
    for (int r = 0; r < 8; ++r)
        if (intensity >= intensityForRow (r) - 0.02f)
            leds[(size_t) (right + r)] = r == 0 ? red : (r < 3 ? amber : green);
    return leds;
}

void LaunchpadS::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    bool down = false;
    const int button = buttonFromMidi (m, down);
    if (button < 0)
        return;
    if (button == pad (rowLive, liveTap) && down)
    {
        processor.tap(); // l'instant compte : tout de suite, pas au prochain tour du minuteur
        return;
    }
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0)
        queue[(size_t) scope.startIndex1] = button * 2 + (down ? 1 : 0);
    else if (scope.blockSize2 > 0)
        queue[(size_t) scope.startIndex2] = button * 2 + (down ? 1 : 0);
    triggerAsyncUpdate();
}

void LaunchpadS::playPresses()
{
    for (;;)
    {
        const auto scope = fifo.read (1);
        if (scope.blockSize1 + scope.blockSize2 == 0)
            break;
        const int code = queue[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
        press (code / 2, (code & 1) != 0);
    }
}

void LaunchpadS::timerCallback()
{
    playPresses(); // (au cas où un appui serait arrivé sans réveil)

    // Branché / débranché : vérifié toutes les secondes
    if (ticks++ % 40 == 0)
    {
        if (enabled.load() && deviceManager != nullptr)
            connect();
        else if (! enabled.load())
            disconnect();
    }
    if (output != nullptr)
        sendLeds (ticks % 200 == 0); // tout renvoyé toutes les 5 s (Launchpad rebranché sur un hub...)
}

void LaunchpadS::connect()
{
    // Toujours là ?
    if (input != nullptr)
    {
        bool present = false;
        for (auto& d : juce::MidiInput::getAvailableDevices())
            present = present || d.identifier == inputId;
        if (present)
            return;
        disconnect();
    }

    juce::MidiDeviceInfo in, out;
    for (auto& d : juce::MidiInput::getAvailableDevices())
        if (in.identifier.isEmpty() && isLaunchpadName (d.name))
            in = d;
    if (in.identifier.isEmpty())
        return;
    for (auto& d : juce::MidiOutput::getAvailableDevices())
        if (out.identifier.isEmpty() && isLaunchpadName (d.name))
            out = d;
    if (out.identifier.isEmpty())
        return;

    // Le Launchpad n'est plus un contrôleur ordinaire : retiré de l'entrée MIDI de Prism (sous Windows,
    // un appareil ne s'ouvre qu'une fois)
    if (deviceManager->isMidiInputDeviceEnabled (in.identifier))
        deviceManager->setMidiInputDeviceEnabled (in.identifier, false);

    input = juce::MidiInput::openDevice (in.identifier, this);
    output = juce::MidiOutput::openDevice (out.identifier);
    if (input == nullptr || output == nullptr)
    {
        input.reset();
        output.reset();
        deviceManager->setMidiInputDeviceEnabled (in.identifier, true);
        return;
    }
    inputId = in.identifier;
    {
        const juce::ScopedLock sl (nameLock);
        deviceName = in.name;
    }
    output->sendMessageNow (juce::MidiMessage::controllerEvent (1, 0, 0)); // remise à zéro
    sentValid = false;
    input->start();
    connected.store (true);
}

void LaunchpadS::disconnect()
{
    if (input != nullptr)
        input->stop();
    if (output != nullptr)
        output->sendMessageNow (juce::MidiMessage::controllerEvent (1, 0, 0)); // tout éteint
    input.reset();
    output.reset();
    // Rendu à l'entrée MIDI ordinaire de Prism
    if (deviceManager != nullptr && inputId.isNotEmpty())
        for (auto& d : juce::MidiInput::getAvailableDevices())
            if (d.identifier == inputId)
                deviceManager->setMidiInputDeviceEnabled (inputId, true);
    inputId = {};
    {
        const juce::ScopedLock sl (nameLock);
        deviceName = {};
    }
    connected.store (false);
    sentValid = false;
}

void LaunchpadS::sendLeds (bool all)
{
    const auto leds = computeLeds();
    for (int b = 0; b < numButtons; ++b)
        if (all || ! sentValid || leds[(size_t) b] != sent[(size_t) b])
            output->sendMessageNow (ledMessage (b, leds[(size_t) b]));
    sent = leds;
    sentValid = true;
}
} // namespace prism::live
