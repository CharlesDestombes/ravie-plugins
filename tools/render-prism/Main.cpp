// PrismRender [dossier de sortie]
// 1. Analyse : son intact, kicks / hats détectés sur une boucle de synthèse (fort et très faible), bandes.
// 2. Visuels (OpenGL, fenêtre réelle) : limite de 3 flashs / s, capture PNG de chaque scène et de l'interface.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "VideoExport.h"
#include "VideoDecoder.h"
#include "LiveInput.h"
#include "DmxOutput.h"
#include "LiveStage.h"
#include "RemoteControl.h"
#include "Lights.h"
#include "LaserFigures.h"
#include "LaunchpadS.h"
#include "SerialPort.h"

#include <ravie/ui/EditorShell.h>

#include <iostream>
#include <set>
#if JUCE_LINUX
 #include <fcntl.h>
 #include <pty.h>
 #include <termios.h>
 #include <unistd.h>
#endif

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 512;

struct FakePlayHead : juce::AudioPlayHead
{
    std::atomic<double> bpm { 170.0 }, ppq { 0.0 };
    std::atomic<bool> playing { true };
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm.load());
        info.setPpqPosition (ppq.load());
        info.setIsPlaying (playing.load());
        return info;
    }
};

/** Boucle de test : kick sur chaque temps, charley ouvert sur chaque contretemps, basse, nappe. */
struct TestMusic
{
    double bpm = 170.0;
    float gain = 1.0f, kicksPerBeat = 1.0f;
    juce::Random rnd { 42 };

    void render (juce::AudioBuffer<float>& buf, double startSample)
    {
        const double beat = 60.0 / bpm, kickPeriod = beat / kicksPerBeat;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const double t = (startSample + i) / sr;
            const double tk = std::fmod (t, kickPeriod);
            const double phase = 50.0 * tk + 100.0 * 0.03 * (1.0 - std::exp (-tk / 0.03));
            // kick saturé dont la queue retombe (comme un vrai kick hardcore, et comme ceux d'EUCLIDE)
            const float kick = (float) (std::tanh (3.0 * std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-tk / 0.12))
                                        * std::exp (-tk / 0.07) * 0.9);
            const double th = std::fmod (t + beat * 0.5, beat);
            const float hat = (rnd.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-th / 0.015) * 0.35f;
            const float duck = (float) (1.0 - std::exp (-tk / 0.08));
            const float bass = (float) (2.0 * std::fmod (t * 55.0, 1.0) - 1.0) * 0.12f * duck;
            const float pad = (float) (std::sin (juce::MathConstants<double>::twoPi * 440.0 * t) + std::sin (juce::MathConstants<double>::twoPi * 554.37 * t)) * 0.04f;
            const float x = (kick + hat + bass + pad) * gain;
            buf.setSample (0, i, x);
            buf.setSample (1, i, x);
        }
    }
};

/** Fait tourner la boucle dans le processeur comme le ferait Ableton (temps réel ou aussi vite que possible). */
struct Runner : juce::Thread
{
    Runner (PrismAudioProcessor& p, FakePlayHead& h, TestMusic& m) : juce::Thread ("audio"), proc (p), head (h), music (m) {}
    void run() override
    {
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        double pos = 0.0;
        auto next = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            music.render (buf, pos);
            head.ppq.store (pos / sr * head.bpm.load() / 60.0);
            proc.processBlock (buf, midi);
            pos += block;
            next += block / sr * 1000.0;
            const auto wait = next - juce::Time::getMillisecondCounterHiRes();
            if (wait > 0)
                juce::Thread::sleep ((int) wait);
        }
    }
    PrismAudioProcessor& proc;
    FakePlayHead& head;
    TestMusic& music;
};

void setP (PrismAudioProcessor& proc, const char* id, float v)
{
    auto* p = proc.apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

/** Joue n secondes hors temps réel, renvoie (kicks, hats) détectés. */
std::pair<uint32_t, uint32_t> analyse (PrismAudioProcessor& proc, FakePlayHead& head, TestMusic& music, double seconds)
{
    proc.prepareToPlay (sr, block);
    const auto k0 = proc.features.kickCount.load(), h0 = proc.features.hatCount.load();
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (double pos = 0.0; pos < seconds * sr; pos += block)
    {
        music.render (buf, pos);
        head.ppq.store (pos / sr * head.bpm.load() / 60.0);
        proc.processBlock (buf, midi);
    }
    return { proc.features.kickCount.load() - k0, proc.features.hatCount.load() - h0 };
}

void pump (double ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) ms); }

/** Fausse caméra : 30 images/s de 640 x 360 (bandes de couleur qui défilent, un disque qui danse). */
struct FakeCamera : prism::CameraSource, juce::Thread
{
    static inline std::atomic<int> alive { 0 }, lastIndex { -1 };
    FakeCamera (int i, PrismAudioProcessor& pr) : juce::Thread ("fausse camera"), proc (pr), index (i)
    {
        alive.fetch_add (1);
        lastIndex.store (i);
        startThread();
    }
    ~FakeCamera() override
    {
        stopThread (2000);
        alive.fetch_sub (1);
    }
    void run() override
    {
        for (int n = 0; ! threadShouldExit(); ++n)
        {
            juce::Image img (juce::Image::RGB, 640, 360, true);
            {
                juce::Graphics g (img);
                for (int b = 0; b < 8; ++b)
                {
                    g.setColour (juce::Colour::fromHSV (std::fmod (b / 8.0f + index * 0.5f, 1.0f), 0.8f, 0.9f, 1.0f));
                    g.fillRect ((float) ((b * 80 + n * 4) % 720) - 80.0f, 0.0f, 80.0f, 360.0f);
                }
                g.setColour (juce::Colours::white);
                const float x = 320.0f + 200.0f * std::sin ((float) n * 0.08f);
                g.fillEllipse (x - 60.0f, 120.0f, 120.0f, 120.0f);
            }
            proc.pushCameraFrame (img);
            wait (33);
        }
    }
    PrismAudioProcessor& proc;
    int index;
};

/**
    Démo : PrismRender --demo <son.wav> <sortie.mp4> [bpm] [largeur hauteur img/s] [fractal|lasers|bounce]
    Une prise scriptée sur le son (fondu d'entrée, TUNNEL + texte, puis LOOK 1, 2, 3 toutes les
    4 mesures, fondu de sortie), exportée comme le ferait le bouton EXPORTER MP4.
*/
int runDemo (const juce::File& wavFile, const juce::File& output, double bpm, int w, int h, int fps, int onlyScene = -1)
{
    std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (new juce::FileInputStream (wavFile), true));
    if (reader == nullptr)
    {
        std::cout << "WAV illisible\n";
        return 1;
    }
    const double rate = reader->sampleRate;
    const auto total = reader->lengthInSamples;
    PrismAudioProcessor tp;
    FakePlayHead th;
    th.bpm.store (bpm);
    tp.setPlayHead (&th);
    tp.setPlayConfigDetails (2, 2, rate, block);
    tp.prepareToPlay (rate, block);
    tp.setNonRealtime (true);
    tp.setText ("RAVIE;PRISM;HARDCORE");
    auto look = [&] (int slot, int scene, int pal, float speed, float trails, bool textOver, int line)
    {
        setP (tp, "scene", (float) scene);
        setP (tp, "palette", (float) pal);
        setP (tp, "speed", speed);
        setP (tp, "trails", trails);
        setP (tp, "textover", textOver ? 1.0f : 0.0f);
        setP (tp, "textline", (float) line);
        tp.storeLook (slot);
    };
    if (onlyScene >= 0) // une seule scène, avec trois palettes
    {
        look (1, onlyScene, 6, 0.6f, 0.5f, false, 0);
        look (2, onlyScene, 3, 0.7f, 0.5f, false, 0);
        look (3, onlyScene, 1, 0.6f, 0.6f, false, 0);
    }
    else
    {
        look (1, prism::kaleido, 6, 0.6f, 0.6f, false, 0);
        look (2, prism::lasers, 3, 0.7f, 0.5f, true, 1);
        look (3, prism::retro, 2, 0.6f, 0.7f, true, 2);
    }
    setP (tp, "scene", (float) (onlyScene >= 0 ? onlyScene : prism::tunnel));
    setP (tp, "palette", 0.0f);
    setP (tp, "textover", onlyScene >= 0 ? 0.0f : 1.0f);
    setP (tp, "textline", 0.0f);
    tp.recorder.arm (tp.getParameterIds());
    th.playing = true;
    const double bar = 4.0 * 60.0 / bpm;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (juce::int64 pos = 0; pos < total; pos += block)
    {
        const double t = (double) pos / rate, end = (double) total / rate;
        const int section = (int) (t / (4.0 * bar));
        setP (tp, "look", (float) juce::jlimit (0, 3, section));
        setP (tp, "fade", (float) juce::jlimit (0.0, 1.0, juce::jmin (t / bar, (end - t) / bar)));
        reader->read (&buf, 0, block, pos, true, true);
        th.ppq.store (t * bpm / 60.0);
        tp.processBlock (buf, midi);
    }
    th.playing = false;
    tp.processBlock (buf, midi);
    for (int k = 0; k < 500 && ! tp.recorder.hasTake(); ++k)
        pump (10);
    prism::video::openExportWindow (tp, { w, h, fps, output });
    auto* panel = prism::video::findExportPanel (tp);
    while (panel != nullptr && panel->getJob() != nullptr)
    {
        const auto st = panel->getJob()->getStatus();
        if (st != prism::video::ExportJob::Status::running && st != prism::video::ExportJob::Status::waiting)
            break;
        pump (200);
        std::cout << "\r" << panel->getJob()->framesEncoded.load() << " / " << panel->getJob()->getTotalFrames() << std::flush;
    }
    const bool ok = panel != nullptr && panel->getJob()->getStatus() == prism::video::ExportJob::Status::done;
    std::cout << (ok ? "\nvideo OK : " + output.getFullPathName() : "\nECHEC : " + panel->getJob()->getError()) << "\n";
    tp.exportWindow.reset();
    return ok ? 0 : 2;
}
/**
    Démo des clips : PrismRender --clipdemo <son.wav> <dossier de clips> <sortie.mp4> [bpm] [largeur hauteur img/s]
    6 parties de 4 mesures : clip 2 (PULSE, TEMPO), clip 1 (KALEIDO, coupes au temps), clip 1 au break
    (LIQUID, teinte), drop (GLITCH, coupes au kick), calque SCREEN sur LASERS, calque MASK sur FRACTAL.
*/
int runClipDemo (const juce::File& wavFile, const juce::File& folder, const juce::File& output, double bpm, int w, int h, int fps)
{
    std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (new juce::FileInputStream (wavFile), true));
    if (reader == nullptr)
    {
        std::cout << "WAV illisible\n";
        return 1;
    }
    const double rate = reader->sampleRate;
    const auto total = reader->lengthInSamples;
    PrismAudioProcessor tp;
    FakePlayHead th;
    th.bpm.store (bpm);
    tp.setPlayHead (&th);
    tp.setPlayConfigDetails (2, 2, rate, block);
    tp.prepareToPlay (rate, block);
    tp.setNonRealtime (true);
    tp.setImageFolder (folder.getFullPathName());
    for (int k = 0; k < 3000 && tp.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
        pump (20);
    std::cout << tp.getImages().size() << " fichiers dans le dossier\n";
    setP (tp, "imgchange", 3.0f);
    setP (tp, "trails", 0.6f);
    struct Part { int scene, image, fx, palette, speed, cut, overlay, blend; float tint, opacity; };
    const Part parts[] = {
        { prism::image, 2, 0, 0, 0, 0, 0, 0, 0.0f, 0.85f },  // lumières, PULSE, TEMPO
        { prism::image, 1, 2, 6, 0, 2, 0, 0, 0.6f, 0.85f },  // fumée, KALEIDO, coupe à chaque temps, teinte MULTI
        { prism::image, 1, 1, 2, 0, 0, 0, 0, 0.9f, 0.85f },  // break : fumée, LIQUID, teinte ICE (ralenti puis montée)
        { prism::image, 2, 3, 3, 0, 1, 0, 0, 0.3f, 0.85f },  // drop : lumières, GLITCH, coupe à chaque kick
        { prism::lasers, 1, 0, 1, 0, 0, 1, 1, 0.0f, 0.9f },  // calque SCREEN (fumée) sur LASERS
        { prism::fractal, 1, 0, 6, 0, 0, 1, 2, 0.0f, 1.0f }, // calque MASK (fumée) sur FRACTAL
    };
    tp.recorder.arm (tp.getParameterIds());
    th.playing = true;
    const double bar = 4.0 * 60.0 / bpm;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    int lastPart = -1;
    for (juce::int64 pos = 0; pos < total; pos += block)
    {
        const double t = (double) pos / rate, end = (double) total / rate;
        const int part = juce::jlimit (0, 5, (int) (t / (4.0 * bar)));
        if (part != lastPart)
        {
            const auto& p = parts[part];
            setP (tp, "scene", (float) p.scene);
            setP (tp, "image", (float) p.image);
            setP (tp, "imgfx", (float) p.fx);
            setP (tp, "palette", (float) p.palette);
            setP (tp, "clipspeed", (float) p.speed);
            setP (tp, "clipcut", (float) p.cut);
            setP (tp, "overlay", (float) p.overlay);
            setP (tp, "ovblend", (float) p.blend);
            setP (tp, "tint", p.tint);
            setP (tp, "ovopacity", p.opacity);
            lastPart = part;
        }
        setP (tp, "fade", (float) juce::jlimit (0.0, 1.0, juce::jmin (t / (0.5 * bar), (end - t) / bar)));
        reader->read (&buf, 0, block, pos, true, true);
        th.ppq.store (t * bpm / 60.0);
        tp.processBlock (buf, midi);
    }
    th.playing = false;
    tp.processBlock (buf, midi);
    for (int k = 0; k < 500 && ! tp.recorder.hasTake(); ++k)
        pump (10);
    prism::video::openExportWindow (tp, { w, h, fps, output });
    auto* panel = prism::video::findExportPanel (tp);
    while (panel != nullptr && panel->getJob() != nullptr)
    {
        const auto st = panel->getJob()->getStatus();
        if (st != prism::video::ExportJob::Status::running && st != prism::video::ExportJob::Status::waiting)
            break;
        pump (200);
        std::cout << "\r" << panel->getJob()->framesEncoded.load() << " / " << panel->getJob()->getTotalFrames() << std::flush;
    }
    const bool ok = panel != nullptr && panel->getJob()->getStatus() == prism::video::ExportJob::Status::done;
    std::cout << (ok ? "\nvideo OK : " + output.getFullPathName() : "\nECHEC : " + panel->getJob()->getError()) << "\n";
    tp.exportWindow.reset();
    return ok ? 0 : 2;
}
/**
    Bande démo : PrismRender --showreel <son.wav> <sortie.mp4> [bpm] [largeur hauteur img/s]
    Toutes les scènes deux mesures chacune, puis pause (couleur / flou), montée, drop avec un
    changement par mesure, fond calme pour les captures et sortie sur BOUNCE.
*/
int runShowreel (const juce::File& wavFile, const juce::File& output, double bpm, int w, int h, int fps)
{
    std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (new juce::FileInputStream (wavFile), true));
    if (reader == nullptr)
    {
        std::cout << "WAV illisible\n";
        return 1;
    }
    const double rate = reader->sampleRate;
    const auto total = reader->lengthInSamples;
    PrismAudioProcessor tp;
    FakePlayHead th;
    th.bpm.store (bpm);
    tp.setPlayHead (&th);
    tp.setPlayConfigDetails (2, 2, rate, block);
    tp.prepareToPlay (rate, block);
    tp.setNonRealtime (true);
    tp.setText ("RAVIE;PRISM;BONNE SOIREE");
    struct Step { int bar, scene, palette, transition; float speed, trails; int textover = 0, cfx = 0; float blur = 0.0f; int blurmode = 0, bouncesrc = 0; };
    using namespace prism;
    // transition : 0 CUT, 1 FADE BEAT, 2 FADE BAR, 3 WIPE, 4 IRIS, 5 FLASH ; palette : RAVIE ACID ICE FIRE TOXIC MONO MULTI
    const Step steps[] = {
        { 0, tunnel, 0, 1, 0.35f, 0.6f },
        { 4, tunnel, 6, 0, 0.6f, 0.6f },
        { 6, particles, 1, 1, 0.6f, 0.6f },
        { 8, kaleido, 6, 3, 0.6f, 0.6f },
        { 10, scope, 4, 4, 0.6f, 0.5f },
        { 12, terrain, 0, 1, 0.6f, 0.5f },
        { 14, lasers, 3, 5, 0.7f, 0.5f },
        { 16, glitch, 2, 0, 0.6f, 0.5f },
        { 18, retro, 0, 3, 0.6f, 0.6f },
        { 20, text, 6, 4, 0.6f, 0.5f },
        { 22, fractal, 6, 1, 0.6f, 0.5f },
        { 24, bounce, 0, 5, 0.6f, 0.4f },
        { 26, ribbons, 4, 3, 0.6f, 0.6f },
        { 28, beams, 3, 4, 0.6f, 0.5f },
        { 30, fractal, 2, 2, 0.35f, 0.6f },
        { 32, kaleido, 6, 1, 0.7f, 0.6f, 0, 4, 0.6f, 1 },
        { 34, lasers, 3, 0, 0.8f, 0.5f },
        { 35, beams, 1, 5, 0.8f, 0.5f },
        { 36, kaleido, 6, 5, 0.8f, 0.6f },
        { 37, glitch, 4, 0, 0.8f, 0.5f },
        { 38, ribbons, 0, 5, 0.8f, 0.6f },
        { 39, fractal, 3, 5, 0.8f, 0.5f },
        { 40, tunnel, 6, 0, 0.8f, 0.6f, 1 },
        { 41, lasers, 1, 5, 0.8f, 0.5f },
        { 42, particles, 2, 2, 0.5f, 0.7f },
        { 46, ribbons, 6, 2, 0.5f, 0.6f },
        { 50, terrain, 1, 2, 0.5f, 0.6f },
        { 54, beams, 0, 2, 0.5f, 0.6f },
        { 58, bounce, 6, 2, 0.5f, 0.4f },
    };
    auto apply = [&] (const Step& s)
    {
        setP (tp, "transition", (float) s.transition);
        setP (tp, "palette", (float) s.palette);
        setP (tp, "speed", s.speed);
        setP (tp, "trails", s.trails);
        setP (tp, "textover", (float) s.textover);
        setP (tp, "textline", s.scene == text ? 1.0f : (s.bar >= 40 ? 2.0f : 0.0f));
        setP (tp, "cfx", (float) s.cfx);
        setP (tp, "blur", s.blur);
        setP (tp, "blurmode", (float) s.blurmode);
        setP (tp, "bouncesrc", (float) s.bouncesrc);
        setP (tp, "scene", (float) s.scene);
    };
    apply (steps[0]);
    tp.recorder.arm (tp.getParameterIds());
    th.playing = true;
    const double bar = 4.0 * 60.0 / bpm;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    size_t next = 1;
    for (juce::int64 pos = 0; pos < total; pos += block)
    {
        const double t = (double) pos / rate, end = (double) total / rate;
        while (next < std::size (steps) && t >= steps[next].bar * bar)
            apply (steps[next++]);
        setP (tp, "fade", (float) juce::jlimit (0.0, 1.0, juce::jmin (t / (2.0 * bar), (end - t) / (3.0 * bar))));
        reader->read (&buf, 0, block, pos, true, true);
        th.ppq.store (t * bpm / 60.0);
        tp.processBlock (buf, midi);
    }
    th.playing = false;
    tp.processBlock (buf, midi);
    for (int k = 0; k < 500 && ! tp.recorder.hasTake(); ++k)
        pump (10);
    prism::video::openExportWindow (tp, { w, h, fps, output });
    auto* panel = prism::video::findExportPanel (tp);
    while (panel != nullptr && panel->getJob() != nullptr)
    {
        const auto st = panel->getJob()->getStatus();
        if (st != prism::video::ExportJob::Status::running && st != prism::video::ExportJob::Status::waiting)
            break;
        pump (200);
        std::cout << "\r" << panel->getJob()->framesEncoded.load() << " / " << panel->getJob()->getTotalFrames() << std::flush;
    }
    const bool ok = panel != nullptr && panel->getJob()->getStatus() == prism::video::ExportJob::Status::done;
    std::cout << (ok ? "\nvideo OK : " + output.getFullPathName() : "\nECHEC : " + panel->getJob()->getError()) << "\n";
    tp.exportWindow.reset();
    return ok ? 0 : 2;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 4 && juce::String (argv[1]) == "--demo")
    {
        const auto cwd = juce::File::getCurrentWorkingDirectory();
        return runDemo (cwd.getChildFile (argv[2]), cwd.getChildFile (argv[3]), argc > 4 ? juce::String (argv[4]).getDoubleValue() : 150.0,
                        argc > 7 ? juce::String (argv[5]).getIntValue() : 1280, argc > 7 ? juce::String (argv[6]).getIntValue() : 720,
                        argc > 7 ? juce::String (argv[7]).getIntValue() : 30,
                        argc > 8 && juce::String (argv[8]) == "fractal" ? (int) prism::fractal
                        : argc > 8 && juce::String (argv[8]) == "lasers" ? (int) prism::lasers
                        : argc > 8 && juce::String (argv[8]) == "bounce" ? (int) prism::bounce : -1);
    }
    if (argc >= 4 && juce::String (argv[1]) == "--showreel")
    {
        const auto cwd = juce::File::getCurrentWorkingDirectory();
        return runShowreel (cwd.getChildFile (argv[2]), cwd.getChildFile (argv[3]), argc > 4 ? juce::String (argv[4]).getDoubleValue() : 140.0,
                            argc > 7 ? juce::String (argv[5]).getIntValue() : 1920, argc > 7 ? juce::String (argv[6]).getIntValue() : 1080,
                            argc > 7 ? juce::String (argv[7]).getIntValue() : 30);
    }
    if (argc >= 5 && juce::String (argv[1]) == "--clipdemo")
    {
        const auto cwd = juce::File::getCurrentWorkingDirectory();
        return runClipDemo (cwd.getChildFile (argv[2]), cwd.getChildFile (argv[3]), cwd.getChildFile (argv[4]),
                            argc > 5 ? juce::String (argv[5]).getDoubleValue() : 160.0,
                            argc > 8 ? juce::String (argv[6]).getIntValue() : 1280, argc > 8 ? juce::String (argv[7]).getIntValue() : 720,
                            argc > 8 ? juce::String (argv[8]).getIntValue() : 30);
    }
    auto outDir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    outDir.createDirectory();
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what)
    {
        failures += ok ? 0 : 1;
        std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n";
    };

    // Cache disque des clips : un dossier propre aux tests, vidé à chaque lancement (le 1er chargement décode vraiment)
    PrismAudioProcessor::clipCacheFolderOverride() = outDir.getChildFile ("clip-cache");
    PrismAudioProcessor::clipCacheFolderOverride().deleteRecursively();
    PrismAudioProcessor proc;
    FakePlayHead head;
    proc.setPlayHead (&head);
    proc.setPlayConfigDetails (2, 2, sr, block);
    TestMusic music;

    // 1. Le son traverse intact
    {
        proc.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buf (2, block), ref (2, block);
        juce::MidiBuffer midi;
        bool same = true;
        for (int k = 0; k < 50; ++k)
        {
            music.render (buf, k * block);
            ref.makeCopyOf (buf);
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                same = same && std::memcmp (buf.getReadPointer (c), ref.getReadPointer (c), sizeof (float) * block) == 0;
        }
        check (same, "son intact (comparaison bit a bit)");
    }

    // 2. Détection : 32 kicks et 32 charleys en 8 mesures à 170 BPM, fort puis à -30 dB
    {
        const double seconds = 8 * 4 * 60.0 / 170.0;
        auto [kicks, hats] = analyse (proc, head, music, seconds + 0.01);
        check (std::abs ((int) kicks - 32) <= 1 && std::abs ((int) hats - 32) <= 2,
               "boucle 170 BPM : " + juce::String (kicks) + " kicks (32), " + juce::String (hats) + " charleys (32)");
        music.gain = 0.0316f;
        auto [k2, h2] = analyse (proc, head, music, seconds + 0.01);
        check (std::abs ((int) k2 - 32) <= 1 && std::abs ((int) h2 - 32) <= 2,
               "meme boucle a -30 dB : " + juce::String (k2) + " kicks, " + juce::String (h2) + " charleys");
        music.gain = 1.0f;
        // Roulement : ~8 kicks par seconde qui se chevauchent
        music.kicksPerBeat = 2.85f;
        const double expected = 4.0 * 170.0 / 60.0 * 2.85 - 2.0; // 4 s, moins l'échauffement
        auto [k3, h3] = analyse (proc, head, music, 4.0);
        juce::ignoreUnused (h3);
        // (roulement hors de la grille des temps, dès le départ : depuis la refonte de 2026-12-13, la
        // détection n'en garde qu'une partie, le prix pour ne plus prendre la basse pour un kick)
        check (k3 >= expected * 0.6 && k3 <= expected * 1.12,
               "roulement de 8 kicks / s : " + juce::String (k3) + " detectes (environ " + juce::String (juce::roundToInt (expected)) + ")");
        music.kicksPerBeat = 1.0f;
    }

    // 3. Bandes : un sinus grave allume SUB, un sinus aigu allume HIGH
    {
        auto bandsFor = [&] (double hz)
        {
            proc.prepareToPlay (sr, block);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            for (int k = 0; k < 200; ++k)
            {
                for (int i = 0; i < block; ++i)
                {
                    const float x = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (k * block + i) / sr);
                    buf.setSample (0, i, x);
                    buf.setSample (1, i, x);
                }
                proc.processBlock (buf, midi);
            }
            std::array<float, prism::numBands> v {};
            for (int b = 0; b < prism::numBands; ++b)
                v[(size_t) b] = proc.features.bands[b].load();
            return v;
        };
        auto argmax = [] (const std::array<float, prism::numBands>& v) { return (int) (std::max_element (v.begin(), v.end()) - v.begin()); };
        // les bandes sont normalisées par leur propre maximum récent : on compare le niveau brut via un 2e son
        const auto lo = bandsFor (40.0), hi = bandsFor (4000.0);
        check (lo[prism::sub] > 0.5f && hi[prism::high] > 0.5f && argmax (hi) == prism::high,
               "bandes : 40 Hz -> SUB " + juce::String (lo[prism::sub], 2) + ", 4 kHz -> HIGH " + juce::String (hi[prism::high], 2));
    }

    // Ancienne session (3 scènes, AUTO = index 3) : doit rester en AUTO
    {
        juce::ValueTree old ("PARAMS");
        juce::ValueTree scene ("PARAM");
        scene.setProperty ("id", "scene", nullptr);
        scene.setProperty ("value", 3, nullptr);
        old.addChild (scene, -1, nullptr);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        PrismAudioProcessor fresh;
        fresh.setStateInformation (mb.getData(), (int) mb.getSize());
        const int value = (int) fresh.apvts.getRawParameterValue ("scene")->load();
        check (value == PrismAudioProcessor::autoScene, "ancienne session en AUTO -> reste en AUTO (" + juce::String (value) + ")");
    }
    // Session v3 (AUTO = index 8, avant RETRO et TEXT) : doit rester en AUTO ; une session v3 sur IMAGE reste sur IMAGE
    for (int before : { 8, 7 })
    {
        juce::ValueTree old ("PARAMS");
        old.setProperty ("version", 3, nullptr);
        juce::ValueTree scene ("PARAM");
        scene.setProperty ("id", "scene", nullptr);
        scene.setProperty ("value", before, nullptr);
        old.addChild (scene, -1, nullptr);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        PrismAudioProcessor fresh;
        fresh.setStateInformation (mb.getData(), (int) mb.getSize());
        const int value = (int) fresh.apvts.getRawParameterValue ("scene")->load();
        const int expected = before == 8 ? PrismAudioProcessor::autoScene : PrismAudioProcessor::imageScene;
        check (value == expected, "session v3 scene " + juce::String (before) + " -> " + juce::String (value) + " (" + juce::String (expected) + ")");
    }

    // Session v5 (AUTO = index 10, avant FRACTAL) : doit rester en AUTO, y compris dans un look ; TEXT reste TEXT
    for (int before : { 10, 9 })
    {
        juce::ValueTree old ("PARAMS");
        old.setProperty ("version", 5, nullptr);
        juce::ValueTree scene ("PARAM");
        scene.setProperty ("id", "scene", nullptr);
        scene.setProperty ("value", before, nullptr);
        old.addChild (scene, -1, nullptr);
        juce::ValueTree looksTree ("LOOKS"), look ("LOOK");
        look.setProperty ("slot", 1, nullptr);
        look.setProperty ("scene", before, nullptr);
        looksTree.addChild (look, -1, nullptr);
        old.addChild (looksTree, -1, nullptr);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        PrismAudioProcessor fresh;
        fresh.setStateInformation (mb.getData(), (int) mb.getSize());
        const int value = (int) fresh.apvts.getRawParameterValue ("scene")->load();
        const int inLook = juce::roundToInt (fresh.lookValue (1, PrismAudioProcessor::lookIndex ("scene")));
        const int expected = before == 10 ? PrismAudioProcessor::autoScene : PrismAudioProcessor::textScene;
        check (value == expected && inLook == expected,
               "session v5 scene " + juce::String (before) + " -> " + juce::String (value) + ", look " + juce::String (inLook) + " (" + juce::String (expected) + ")");
    }

    // Session v6 (AUTO = index 11, avant BOUNCE) : doit rester en AUTO, y compris dans un look ; FRACTAL reste FRACTAL
    for (int before : { 11, 10 })
    {
        juce::ValueTree old ("PARAMS");
        old.setProperty ("version", 6, nullptr);
        juce::ValueTree scene ("PARAM");
        scene.setProperty ("id", "scene", nullptr);
        scene.setProperty ("value", before, nullptr);
        old.addChild (scene, -1, nullptr);
        juce::ValueTree looksTree ("LOOKS"), look ("LOOK");
        look.setProperty ("slot", 1, nullptr);
        look.setProperty ("scene", before, nullptr);
        looksTree.addChild (look, -1, nullptr);
        old.addChild (looksTree, -1, nullptr);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        PrismAudioProcessor fresh;
        fresh.setStateInformation (mb.getData(), (int) mb.getSize());
        const int value = (int) fresh.apvts.getRawParameterValue ("scene")->load();
        const int inLook = juce::roundToInt (fresh.lookValue (1, PrismAudioProcessor::lookIndex ("scene")));
        const int src = juce::roundToInt (fresh.lookValue (1, PrismAudioProcessor::lookIndex ("bouncesrc")));
        const int expected = before == 11 ? PrismAudioProcessor::autoScene : PrismAudioProcessor::fractalScene;
        check (value == expected && inLook == expected && src == 0,
               "session v6 scene " + juce::String (before) + " -> " + juce::String (value) + ", look " + juce::String (inLook) + " (" + juce::String (expected) + ")");
    }

    // Texte libre : gardé dans la session, retours à la ligne retirés, longueur limitée
    {
        PrismAudioProcessor a;
        a.setText ("HARDCORE\nNIGHT 2026 avec un texte beaucoup trop long pour tenir");
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        PrismAudioProcessor b;
        const int v0 = b.textVersion.load();
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.getText() == a.getText() && b.getText().length() == PrismAudioProcessor::maxTextLength && ! b.getText().containsChar ('\n')
                   && b.textVersion.load() != v0,
               "texte libre sauve dans la session : \"" + b.getText() + "\"");
    }

    // Raccourcis clavier : chiffres (QWERTY et AZERTY), A = AUTO, P = palette, fleches = SPEED / INTENSITY, T = texte
    {
        PrismAudioProcessor k;
        juce::String fb;
        auto press = [&] (int code, juce::juce_wchar c, int mods = 0) { return handlePrismShortcut (k, juce::KeyPress (code, juce::ModifierKeys (mods), c), fb); };
        auto value = [&] (const char* id) { return k.apvts.getRawParameterValue (id)->load(); };
        const int sh = juce::ModifierKeys::shiftModifier;
        bool ok = press ('3', '3', sh) && (int) value ("scene") == 2;               // MAJ + chiffre = scène
        ok = ok && press ('2', '2', sh) && (int) value ("scene") == 1;              // AZERTY : MAJ+é donne 2
        ok = ok && press ('0', '0', sh) && (int) value ("scene") == PrismAudioProcessor::textScene;
        // Sans MAJ : looks de la banque en cours (vide = rien), 9 = banque, 0 = OFF
        k.storeLook (3);
        k.storeLook (10);
        ok = ok && press ('3', '3') && k.activeLook() == 3 && (int) value ("scene") == PrismAudioProcessor::textScene;
        ok = ok && press (0xe9, 0xe9) && k.activeLook() == 3 && fb.contains ("VIDE");  // AZERTY : é = look 2 (vide)
        ok = ok && press ('9', '9') && k.currentBank() == 1;
        ok = ok && press ('2', '2') && k.activeLook() == 10;
        ok = ok && press (juce::KeyPress::numberPad0, '0') && k.activeLook() == 0;
        k.selectBank (0);
        ok = ok && press ('A', 'a') && (int) value ("scene") == PrismAudioProcessor::autoScene;
        ok = ok && press ('P', 'p') && (int) value ("palette") == 1;
        const float speed0 = value ("speed"), int0 = value ("intensity"), trails0 = value ("trails");
        ok = ok && press (juce::KeyPress::rightKey, 0) && value ("speed") > speed0;
        ok = ok && press (juce::KeyPress::downKey, 0) && value ("intensity") < int0;
        ok = ok && press (juce::KeyPress::upKey, 0, juce::ModifierKeys::shiftModifier) && value ("trails") > trails0;
        ok = ok && press ('T', 't') && value ("textover") > 0.5f;
        ok = ok && press ('Z', 'z') && (int) value ("scene") == PrismAudioProcessor::fractalScene; // Z = FRACTAL
        ok = ok && press ('X', 'x') && (int) value ("scene") == PrismAudioProcessor::bounceScene;  // X = BOUNCE
        ok = ok && ! press ('Q', 'q');                                               // touche libre : laissee a Ableton
        check (ok, "raccourcis clavier (dernier retour : " + fb + ")");
    }

    // Mise en scène : les nouveaux réglages existent et tous les paramètres s'automatisent
    {
        PrismAudioProcessor a;
        bool ok = true;
        for (auto* id : { "hue", "fade", "textline", "image", "look" })
            ok = ok && a.apvts.getParameter (id) != nullptr;
        for (auto* prm : a.getParameters())
            ok = ok && prm->isAutomatable();
        check (ok && a.getParameters().size() <= prism::video::maxParams,
               "nouveaux reglages (HUE, FADE, TEXT LINE, IMAGE, LOOK), " + juce::String (a.getParameters().size()) + " parametres automatisables");
    }

    // Looks : mémoriser, rappeler (sans toucher aux réglages manuels), garder dans la session, reprendre la main
    {
        PrismAudioProcessor a;
        auto raw = [&] (const char* id) { return a.apvts.getRawParameterValue (id)->load(); };
        setP (a, "scene", 2.0f);
        setP (a, "palette", 3.0f);
        setP (a, "speed", 0.9f);
        setP (a, "textline", 2.0f);
        a.storeLook (1);
        setP (a, "scene", 5.0f);
        setP (a, "palette", 0.0f);
        setP (a, "speed", 0.2f);
        bool ok = a.activeLook() == 0 && (int) a.value ("scene") == 5;
        setP (a, "look", 1.0f); // comme une automation d'Ableton
        setP (a, "intensity", 0.25f);
        ok = ok && a.activeLook() == 1 && (int) a.value ("scene") == 2 && (int) a.value ("palette") == 3 && std::abs (a.value ("speed") - 0.9f) < 1e-4f
             && (int) a.value ("textline") == 2 && (int) raw ("scene") == 5 && std::abs (a.value ("intensity") - 0.25f) < 1e-4f;
        setP (a, "look", 4.0f); // emplacement vide : rien ne change
        ok = ok && a.activeLook() == 0 && (int) a.value ("scene") == 5;
        setP (a, "look", 1.0f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        PrismAudioProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        ok = ok && b.hasLook (1) && ! b.hasLook (2) && b.activeLook() == 1 && (int) b.value ("scene") == 2 && (int) b.apvts.getRawParameterValue ("scene")->load() == 5;
        b.leaveLook();
        ok = ok && b.activeLook() == 0 && (int) b.apvts.getRawParameterValue ("scene")->load() == 2 && (int) b.value ("palette") == 3;
        b.clearLook (1);
        ok = ok && ! b.hasLook (1);
        // Raccourci clavier pendant un look : on reprend la main à partir du look
        juce::String fb;
        a.selectLook (1);
        handlePrismShortcut (a, juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys(), 0), fb);
        ok = ok && a.activeLook() == 0 && (int) raw ("scene") == 2 && raw ("speed") > 0.9f;
        check (ok, "looks : rappel, session, reprendre la main, raccourcis");
    }

    // Textes multiples : « ; » sépare les textes, 8 au plus, 40 caractères chacun
    {
        PrismAudioProcessor a;
        a.setText ("DJ CHARLES ; HARDCORE NIGHT;200 BPM;4;5;6;7;8;9");
        const auto lines = a.getTextLines();
        check (lines.size() == 8 && lines[0] == "DJ CHARLES" && lines[1] == "HARDCORE NIGHT", "textes multiples : " + lines.joinIntoString (" | "));
    }

    // 16 looks en 2 banques : BANK + LOOK, session, pads MIDI, look suivant (aperçu)
    {
        PrismAudioProcessor a;
        auto raw = [&] (const char* id) { return juce::roundToInt (a.apvts.getRawParameterValue (id)->load()); };
        setP (a, "scene", 3.0f);
        a.storeLook (2);
        setP (a, "scene", 6.0f);
        a.storeLook (12);
        a.selectLook (12);
        bool ok = raw ("lookbank") == 1 && raw ("look") == 4 && a.activeLook() == 12 && (int) a.value ("scene") == 6;
        a.selectBank (0); // même numéro dans la banque A : emplacement 4, vide
        ok = ok && raw ("lookbank") == 0 && a.selectedSlot() == 4 && a.activeLook() == 0;
        a.runAction (PrismAudioProcessor::actionForLook (12), true);
        ok = ok && a.activeLook() == 12 && PrismAudioProcessor::lookForAction (PrismAudioProcessor::actionForLook (12)) == 12;
        a.runAction (PrismAudioProcessor::midiLookNext, true); // en boucle : 12 -> 2
        ok = ok && a.activeLook() == 2 && a.nextLook() == 12;
        a.runAction (PrismAudioProcessor::midiBankToggle, true);
        ok = ok && raw ("lookbank") == 1 && a.selectedSlot() == 10;
        a.selectLook (12);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        PrismAudioProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        ok = ok && b.hasLook (12) && b.hasLook (2) && ! b.hasLook (10) && b.activeLook() == 12 && (int) b.value ("scene") == 6
             && std::abs (b.valueForLook ("scene", 2) - 3.0f) < 1e-4f;
        check (ok, "16 looks en 2 banques : BANK + LOOK, pads 9-16, banque A/B, session, look suivant");
    }

    // Session v7 (AUTO = index 12, avant RUBANS et FAISCEAUX) : reste en AUTO, y compris dans un look ; BOUNCE reste BOUNCE
    for (int before : { 12, 11 })
    {
        juce::ValueTree old ("PARAMS");
        old.setProperty ("version", 7, nullptr);
        juce::ValueTree scene ("PARAM");
        scene.setProperty ("id", "scene", nullptr);
        scene.setProperty ("value", before, nullptr);
        old.addChild (scene, -1, nullptr);
        juce::ValueTree looksTree ("LOOKS"), look ("LOOK");
        look.setProperty ("slot", 1, nullptr);
        look.setProperty ("scene", before, nullptr);
        looksTree.addChild (look, -1, nullptr);
        old.addChild (looksTree, -1, nullptr);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        PrismAudioProcessor fresh;
        fresh.setStateInformation (mb.getData(), (int) mb.getSize());
        const int value = (int) fresh.apvts.getRawParameterValue ("scene")->load();
        const int inLook = juce::roundToInt (fresh.lookValue (1, PrismAudioProcessor::lookIndex ("scene")));
        const int trans = juce::roundToInt (fresh.lookValue (1, PrismAudioProcessor::lookIndex ("transition")));
        const int expected = before == 12 ? PrismAudioProcessor::autoScene : PrismAudioProcessor::bounceScene;
        check (value == expected && inLook == expected && trans == 1,
               "session v7 scene " + juce::String (before) + " -> " + juce::String (value) + ", look " + juce::String (inLook) + " (" + juce::String (expected)
                   + "), transition FADE BEAT");
    }

    // Message du téléphone : majuscules, 60 caractères au plus, durée limitée ou fixe, effacé
    {
        PrismAudioProcessor a;
        a.showMessage ("  joyeux anniversaire julie  ", 0.2);
        bool ok = a.messageActive() && a.getMessage() == "JOYEUX ANNIVERSAIRE JULIE";
        juce::Thread::sleep (300);
        ok = ok && ! a.messageActive();
        a.showMessage (juce::String::repeatedString ("A", 100), 0.0);
        ok = ok && a.messageActive() && a.getMessage().length() == PrismAudioProcessor::maxMessageLength;
        a.showMessage ({}, 0.0);
        ok = ok && ! a.messageActive();
        check (ok, "message du telephone : majuscules, 60 caracteres, 10 s / fixe, efface");
    }

    // Mode Launchpad S : boutons <-> MIDI, couleurs, et chaque rangée pilote Prism
    {
        using prism::live::LaunchpadS;
        PrismAudioProcessor a;
        LaunchpadS lp (a, nullptr);
        bool down = false;
        bool ok = LaunchpadS::buttonFromMidi (juce::MidiMessage::noteOn (1, 0x23, (uint8_t) 127), down) == LaunchpadS::pad (2, 3) && down
                  && LaunchpadS::buttonFromMidi (juce::MidiMessage::noteOn (1, 0x23, (uint8_t) 0), down) == LaunchpadS::pad (2, 3) && ! down
                  && LaunchpadS::buttonFromMidi (juce::MidiMessage::noteOn (1, 0x58, (uint8_t) 127), down) == LaunchpadS::right + 5
                  && LaunchpadS::buttonFromMidi (juce::MidiMessage::controllerEvent (1, 111, 127), down) == LaunchpadS::top + 7
                  && LaunchpadS::buttonFromMidi (juce::MidiMessage::controllerEvent (1, 7, 127), down) == -1;
        const auto led = LaunchpadS::ledMessage (LaunchpadS::pad (7, 7), LaunchpadS::colour (3, 3));
        ok = ok && led.isNoteOn() && led.getNoteNumber() == 0x77 && led.getVelocity() == 0x3F
             && LaunchpadS::ledMessage (LaunchpadS::top + 2, 0x0F).getControllerNumber() == 106
             && LaunchpadS::ledMessage (LaunchpadS::right + 1, 0x0F).getNoteNumber() == 0x18;
        ok = ok && LaunchpadS::nearestColour (juce::Colours::red, true) == LaunchpadS::colour (3, 0)
             && LaunchpadS::nearestColour (juce::Colours::lime, true) == LaunchpadS::colour (0, 3)
             && LaunchpadS::nearestColour (juce::Colours::white, false) == LaunchpadS::colour (1, 1);
        ok = ok && LaunchpadS::isLaunchpadName ("Launchpad S") && LaunchpadS::isLaunchpadName ("Launchpad Mini")
             && ! LaunchpadS::isLaunchpadName ("Launchpad MK2") && ! LaunchpadS::isLaunchpadName ("Launchpad Pro") && ! LaunchpadS::isLaunchpadName ("nanoKONTROL2");
        // Looks
        setP (a, "palette", 3.0f);
        a.storeLook (1);
        setP (a, "palette", 2.0f);
        a.storeLook (9);
        auto leds = lp.computeLeds();
        const bool lookLeds = leds[0] != LaunchpadS::off && leds[8] != LaunchpadS::off && leds[1] == LaunchpadS::off;
        lp.press (LaunchpadS::pad (1, 0), true);
        ok = ok && a.activeLook() == 9;
        leds = lp.computeLeds();
        ok = ok && lookLeds && leds[8] == LaunchpadS::nearestColour (prism::palette (2).c1, true);
        lp.press (LaunchpadS::pad (2, 0), true); // LOOK OFF
        ok = ok && a.activeLook() == 0;
        // Scène pendant un look : on reprend la main à partir du look
        a.selectLook (1);
        lp.press (LaunchpadS::pad (4, 4), true); // RUBANS
        ok = ok && a.activeLook() == 0 && (int) a.value ("scene") == PrismAudioProcessor::ribbonsScene && (int) a.value ("palette") == 3;
        lp.press (LaunchpadS::pad (4, 6), true);
        ok = ok && (int) a.value ("scene") == PrismAudioProcessor::autoScene;
        lp.press (LaunchpadS::pad (5, 6), true); // palette MULTI
        lp.press (LaunchpadS::pad (6, 4), true); // IRIS
        lp.press (LaunchpadS::pad (6, 6), true); // CALQUE
        ok = ok && (int) a.value ("palette") == 6 && (int) a.value ("transition") == 4 && a.value ("overlay") > 0.5f;
        lp.press (LaunchpadS::pad (6, 7), true); // FLASH SAFE : témoin seulement
        ok = ok && a.value ("safe") > 0.5f;
        // Direct : STROBE et FUMEE tenus, BLACKOUT, INTENSITY
        lp.press (LaunchpadS::pad (7, 1), true);
        lp.press (LaunchpadS::pad (7, 2), true);
        ok = ok && a.lightsStrobe.load() && a.fogManual();
        lp.press (LaunchpadS::pad (7, 1), false);
        lp.press (LaunchpadS::pad (7, 2), false);
        ok = ok && ! a.lightsStrobe.load() && ! a.fogManual();
        lp.press (LaunchpadS::pad (7, 0), true);
        ok = ok && a.lightsBlackout.load();
        lp.press (LaunchpadS::right + 7, true);
        const float low = a.value ("intensity");
        lp.press (LaunchpadS::right + 0, true);
        leds = lp.computeLeds();
        ok = ok && std::abs (low - 0.12f) < 0.01f && a.value ("intensity") > 0.99f && leds[(size_t) LaunchpadS::right] != LaunchpadS::off;
        // Plan du Launchpad (image pour le guide) : les couleurs que Prism envoie, avec le nom de chaque pad
        {
            static const char* labels[8][8] = {
                { "LOOK 1", "LOOK 2", "LOOK 3", "LOOK 4", "LOOK 5", "LOOK 6", "LOOK 7", "LOOK 8" },
                { "LOOK 9", "LOOK 10", "LOOK 11", "LOOK 12", "LOOK 13", "LOOK 14", "LOOK 15", "LOOK 16" },
                { "OFF", "LOOK <", "LOOK >", "", "", "", "SETLIST <", "SETLIST >" },
                { "TUNNEL", "PARTIC.", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH", "IMAGE" },
                { "RETRO", "TEXT", "FRACTAL", "BOUNCE", "RUBANS", "FAISC.", "AUTO", "" },
                { "RAVIE", "ACID", "ICE", "FIRE", "TOXIC", "MONO", "MULTI", "TEXTE" },
                { "CUT", "FADE B.", "FADE BAR", "WIPE", "IRIS", "FLASH", "CALQUE", "SAFE" },
                { "BLACKOUT", "STROBE", "FUMEE", "DROP", "TAP", "TEMPS 1", "", "" } };
            static const char* topLabels[8] = { "1", "2", "3", "4", "", "", "", "DROP PRET" };
            const int cell = 96, gap = 8, margin = 24;
            juce::Image img (juce::Image::RGB, margin * 2 + 9 * (cell + gap), margin * 2 + 9 * (cell + gap), true);
            juce::Graphics g (img);
            g.fillAll (juce::Colour (0xff1a1a1e));
            auto toColour = [] (uint8_t v)
            {
                const int red = (v - 12) % 16 & 3, green = ((v - 12) / 16) & 3;
                if (red == 0 && green == 0)
                    return juce::Colour (0xff2c2c30);
                return juce::Colour ((uint8_t) (70 + 61 * red), (uint8_t) (70 + 61 * green), (uint8_t) 40);
            };
            a.lightsBlackout.store (false);
            a.selectLook (1);
            leds = lp.computeLeds();
            auto drawButton = [&] (juce::Rectangle<float> r, uint8_t v, const juce::String& text, bool round)
            {
                g.setColour (toColour (v));
                if (round)
                    g.fillEllipse (r.reduced (14.0f));
                else
                    g.fillRoundedRectangle (r, 8.0f);
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
                g.drawFittedText (text, r.reduced (4.0f).toNearestInt(), juce::Justification::centred, 2, 0.7f);
            };
            for (int c = 0; c < 8; ++c)
                drawButton ({ (float) (margin + c * (cell + gap)), (float) margin, (float) cell, (float) cell }, leds[(size_t) (LaunchpadS::top + c)], topLabels[c], true);
            for (int r = 0; r < 8; ++r)
            {
                const float y = (float) (margin + (r + 1) * (cell + gap));
                for (int c = 0; c < 8; ++c)
                    drawButton ({ (float) (margin + c * (cell + gap)), y, (float) cell, (float) cell }, leds[(size_t) LaunchpadS::pad (r, c)], labels[r][c], false);
                drawButton ({ (float) (margin + 8 * (cell + gap)), y, (float) cell, (float) cell }, leds[(size_t) (LaunchpadS::right + r)],
                            "INT " + juce::String (juce::roundToInt (LaunchpadS::intensityForRow (r) * 100.0f)) + "%", true);
            }
            auto file = outDir.getChildFile ("prism-launchpad-plan.png");
            file.deleteFile();
            juce::FileOutputStream os (file);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        check (ok, "mode Launchpad S : MIDI des boutons, couleurs, looks, scenes, palettes, transitions, strobe / fumee tenus, intensity");
    }

    // Machine à fumée / hazer : bouffées régulières, grosse bouffée pendant le break, à la main, coupée au blackout
    {
        using namespace prism::lights;
        Rig rig;
        rig.fixtures.push_back ({ "HAZER", "HAZER 2 CH", 1 });
        rig.fixtures.push_back ({ "PAR", "PAR LED RGB 3 CH", 3 });
        rig.fog.mode = FogSettings::autoMode;
        rig.fog.every = 10.0f;
        rig.fog.puff = 2.0f;
        rig.fog.level = 0.5f;
        rig.fog.dropPuff = 6.0f;
        Engine e;
        Inputs in;
        std::array<uint8_t, 512> u {};
        std::vector<FixtureView> views;
        double onSeconds = 0.0;
        bool fanOk = true;
        auto run = [&] (double from, double to)
        {
            for (double t = from; t < to; t += 0.025)
            {
                in.beats = t * 2.0;
                e.render (rig, in, t, 0.025, u, views);
                onSeconds += u[0] > 0 ? 0.025 : 0.0;
                fanOk = fanOk && (u[0] > 0 ? u[1] == 160 : u[1] == 0);
            }
        };
        run (0.0, 25.0); // bouffées à 0, 10, 20 s
        const int puffs = e.fogPuffs();
        const bool regular = puffs == 3 && std::abs (onSeconds - 6.0) < 0.2 && fanOk;
        // Break : la bouffée part tout de suite, et s'arrête quand le drop tombe
        in.breakNow = true;
        run (25.0, 26.0);
        const bool breakOn = u[0] == 128 || u[0] == 127;
        in.breakNow = false;
        run (26.0, 26.1);
        const bool dropOff = u[0] == 0;
        // À la main, même en MANUEL SEULEMENT ; jamais pendant le blackout
        rig.fog.mode = FogSettings::manualOnly;
        in.fog = true;
        run (26.1, 26.5);
        const bool manual = u[0] > 0;
        in.blackout = true;
        run (26.5, 26.6);
        const bool blackout = u[0] == 0;
        in.blackout = in.fog = false;
        const auto back = Rig::fromTree (rig.toTree());
        check (regular && breakOn && dropOff && manual && blackout && back.fog.mode == FogSettings::manualOnly && std::abs (back.fog.every - 10.0f) < 1e-4f
                   && views.size() == 2 && views[0].kind == Kind::fog,
               "fumee : " + juce::String (puffs) + " bouffees en 25 s (" + juce::String (onSeconds, 1) + " s de fumee), break " + (breakOn ? "oui" : "non")
                   + ", coupee au drop, a la main, blackout, sauvegarde");
    }

    // Version live (appli autonome) : horloge interne au tempo réglé, sortie muette, crête d'entrée, tempo sauvegardé
    {
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        PrismAudioProcessor live;
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        const double sr = 48000.0;
        live.setRateAndBufferSizeDetails (sr, 512);
        live.prepareToPlay (sr, 512);
        live.liveBpm.store (150.0);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        bool silentOut = true;
        float peak = 0.0f;
        for (int b = 0; b < 375; ++b) // 4 s
        {
            for (int i = 0; i < 512; ++i)
                buf.setSample (0, i, 0.5f * std::sin ((float) (b * 512 + i) * 0.05f)), buf.setSample (1, i, buf.getSample (0, i));
            live.processBlock (buf, midi);
            silentOut = silentOut && buf.getMagnitude (0, 512) == 0.0f && buf.getMagnitude (1, 512) == 0.0f;
            peak = juce::jmax (peak, live.inputPeak.exchange (0.0f));
        }
        const double beats = live.livePpq.load(); // 4 s à 150 BPM = 10 temps
        const bool clockOk = std::abs (beats - 10.0) < 0.05 && live.hostPlaying.load() && std::abs (live.hostBpm.load() - 150.0) < 1e-9;
        for (int b = 0; b < 60; ++b) // + 1,25 temps : 11,25 -> la mesure la plus proche commence à 12
            live.processBlock (buf, midi);
        live.liveDownbeat.store (true);
        live.processBlock (buf, midi);
        const bool downbeatOk = std::abs (live.hostPpq.load() - 12.0) < 1e-9;
        juce::MemoryBlock mb;
        live.getStateInformation (mb);
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        PrismAudioProcessor reopened;
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        reopened.setStateInformation (mb.getData(), (int) mb.getSize());
        PrismAudioProcessor plugin; // le VST3 : rien ne change (son intact, horloge d'Ableton)
        juce::MemoryBlock pmb;
        plugin.getStateInformation (pmb);
        const bool pluginClean = ! plugin.isLive() && ! juce::String::fromUTF8 ((const char*) pmb.getData(), (int) pmb.getSize()).contains ("livebpm");
        check (clockOk && silentOut && peak > 0.45f && downbeatOk && std::abs (reopened.liveBpm.load() - 150.0) < 1e-9 && pluginClean,
               "live : horloge " + juce::String (beats, 3) + " temps en 4 s a 150 BPM, sortie muette, crete " + juce::String (peak, 2)
                   + ", recalage temps 1, tempo sauvegarde");
    }

    // Prism Live, tempo : détection dans le son, horloge qui se cale dessus, TAP au pad MIDI
    {
        const double sr = 48000.0;
        // Boucle de batterie : kick sur les temps, charley sur les contretemps, basse sur le 2 et le 4
        auto drums = [sr] (double bpm, double offsetSec, int sample) -> float
        {
            const double t = sample / sr - offsetSec;
            if (t < 0.0)
                return 0.0f;
            const double beatLen = 60.0 / bpm;
            const double inBeat = std::fmod (t, beatLen);
            const auto beatIndex = (long long) (t / beatLen);
            float x = 0.0f;
            const double kickPhase = 2.0 * juce::MathConstants<double>::pi * (45.0 * inBeat + 60.0 * (1.0 - std::exp (-inBeat * 30.0)) / 30.0);
            x += (float) (0.8 * std::exp (-inBeat * 9.0) * std::sin (kickPhase));
            const double off = std::fmod (t + beatLen * 0.5, beatLen);
            const uint32_t noise = (uint32_t) (sample * 1103515245u + 12345u);
            x += (float) (0.15 * std::exp (-off * 60.0) * (((noise >> 16) & 0x7fff) / 16384.0 - 1.0));
            if (beatIndex % 2 == 1)
                x += (float) (0.2 * std::exp (-inBeat * 4.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t));
            return x;
        };
        auto makeLive = []
        {
            juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
            auto proc = std::make_unique<PrismAudioProcessor>();
            juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
            proc->setRateAndBufferSizeDetails (48000.0, 512);
            proc->prepareToPlay (48000.0, 512);
            return proc;
        };
        struct Case { double bpm, minBpm, offset; };
        bool allOk = true;
        juce::String report;
        for (const auto& c : { Case { 128.0, 90.0, 0.13 }, Case { 150.0, 90.0, 0.31 }, Case { 174.0, 90.0, 0.05 }, Case { 200.0, 120.0, 0.2 } })
        {
            auto proc = makeLive();
            proc->liveSource.store (PrismAudioProcessor::sourceAudio);
            proc->tempoDetector.minBpm.store (c.minBpm);
            proc->liveBpm.store (c.bpm * 0.97); // horloge un peu à côté, et pas en phase
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            const int blocks = (int) (20.0 * sr / 512);
            double worstPhase = 0.0;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float x = drums (c.bpm, c.offset, b * 512 + i);
                    buf.setSample (0, i, x);
                    buf.setSample (1, i, x);
                }
                proc->processBlock (buf, midi);
                // 5 dernières secondes : où tombe l'horloge par rapport aux vrais temps ?
                if (b * 512 > 15.0 * sr)
                {
                    const double tEnd = (b + 1) * 512 / sr - c.offset;
                    const double trueBeats = tEnd * c.bpm / 60.0;
                    double err = (proc->livePpq.load() - std::floor (proc->livePpq.load())) - (trueBeats - std::floor (trueBeats));
                    err -= std::round (err);
                    worstPhase = juce::jmax (worstPhase, std::abs (err));
                }
            }
            const double got = proc->liveBpm.load(), det = proc->detectedBpm.load();
            const bool ok = std::abs (got - c.bpm) < 0.5 && std::abs (det - c.bpm) < 1.0 && worstPhase < 0.08 && proc->detectedLocked.load();
            allOk = allOk && ok;
            report << juce::String (c.bpm, 0) << " -> " << juce::String (got, 2) << " (phase " << juce::String (worstPhase, 3) << ")  ";
        }
        check (allOk, "tempo detecte et horloge calee : " + report.trim());

        // Silence : aucun tempo inventé
        {
            auto proc = makeLive();
            proc->liveSource.store (PrismAudioProcessor::sourceAudio);
            juce::AudioBuffer<float> buf (2, 512);
            buf.clear();
            juce::MidiBuffer midi;
            for (int b = 0; b < (int) (8.0 * sr / 512); ++b)
            {
                buf.clear();
                proc->processBlock (buf, midi);
            }
            check (proc->detectedBpm.load() == 0.0 && std::abs (proc->liveBpm.load() - 124.0) < 1e-9, "silence : pas de tempo invente");
        }

        // TAP au pad MIDI : apprentissage du pad, 4 appuis à 140 BPM, le dernier tombe sur un temps
        {
            auto proc = makeLive();
            proc->liveSource.store (PrismAudioProcessor::sourceAudio);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            proc->learnTapMidi.store (true);
            midi.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), 0);
            proc->processBlock (buf, midi);
            const bool learned = proc->tapMidi.load() == 0x100 + 36 && ! proc->learnTapMidi.load();
            const double interval = 60.0 / 140.0 * sr;
            long long pos = 512;
            double ppqAtLastTap = -1.0;
            int tapsDone = 0;
            const int sceneBefore = proc->midiScene.load();
            for (int b = 1; b < 200; ++b, pos += 512)
            {
                midi.clear();
                buf.clear();
                const long long nextTap = (long long) (sr * 0.5 + tapsDone * interval);
                if (tapsDone < 4 && nextTap >= pos && nextTap < pos + 512)
                {
                    midi.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), (int) (nextTap - pos));
                    ++tapsDone;
                    proc->processBlock (buf, midi);
                    if (tapsDone == 4)
                        ppqAtLastTap = proc->hostPpq.load() + (double) (nextTap - pos) / sr * proc->liveBpm.load() / 60.0;
                }
                else
                    proc->processBlock (buf, midi);
            }
            const bool tapOk = std::abs (proc->liveBpm.load() - 140.0) < 0.05 && std::abs (ppqAtLastTap - std::round (ppqAtLastTap)) < 0.01
                               && proc->liveSource.load() == PrismAudioProcessor::sourceManual && proc->midiScene.load() == sceneBefore;
            check (learned && tapOk, "TAP au pad MIDI : " + juce::String (proc->liveBpm.load(), 2) + " BPM, recale sur le temps, "
                                         "repasse en MANUEL, la note ne change pas la scene");
        }

        // Drop cues : 4 mesures avec kick, break de 4,5 mesures (charleys et nappe), le kick revient sur le
        // « 3 » de l'horloge -> drop : recalé sur un 1, LOOK 3 pendant 4 mesures, puis retour au LOOK 1
        {
            auto run = [&] (bool enabled, int& drops, bool& armedBefore, int& lookAfterDrop, double& barPhase, int& lookAtEnd)
            {
                auto proc = makeLive();
                proc->liveBpm.store (128.0);
                proc->storeLook (1);
                proc->storeLook (3);
                proc->selectLook (1);
                proc->dropEnabled.store (enabled);
                proc->dropLook.store (3);
                proc->dropBars.store (4);
                juce::AudioBuffer<float> buf (2, 512);
                juce::MidiBuffer midi;
                const double beatLen = 60.0 / 128.0;
                const int startDrop = proc->dropCount.load();
                armedBefore = false;
                lookAfterDrop = -1;
                barPhase = -1.0;
                for (int b = 0; b < (int) (60.0 * beatLen * sr / 512); ++b)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const int sample = b * 512 + i;
                        const double t = sample / sr;
                        const auto beat = (long long) (t / beatLen);
                        float x = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * t);
                        if (beat < 16 || beat >= 34)
                            x += drums (128.0, 0.0, sample);
                        else
                        {
                            const double off = std::fmod (t + beatLen * 0.5, beatLen);
                            const uint32_t noise = (uint32_t) (sample * 1103515245u + 12345u);
                            x += (float) (0.15 * std::exp (-off * 60.0) * (((noise >> 16) & 0x7fff) / 16384.0 - 1.0));
                        }
                        buf.setSample (0, i, x);
                        buf.setSample (1, i, x);
                    }
                    const int before = proc->dropCount.load();
                    proc->processBlock (buf, midi);
                    const double t = (b + 1) * 512 / sr;
                    if (t > 33.5 * beatLen && t < 33.9 * beatLen)
                        armedBefore = proc->dropState.load() == (int) prism::DropDetector::State::armed;
                    if (proc->dropCount.load() != before && lookAfterDrop < 0)
                    {
                        lookAfterDrop = proc->activeLook();
                        const double ppq = proc->livePpq.load();
                        barPhase = ppq - 4.0 * std::floor (ppq / 4.0);
                    }
                }
                drops = proc->dropCount.load() - startDrop;
                lookAtEnd = proc->activeLook();
            };
            int drops = 0, lookAfter = 0, lookEnd = 0, offDrops = 0, offLookAfter = 0, offLookEnd = 0;
            bool armed = false, offArmed = false;
            double phase = 0.0, offPhase = 0.0;
            run (true, drops, armed, lookAfter, phase, lookEnd);
            run (false, offDrops, offArmed, offLookAfter, offPhase, offLookEnd);
            // Drop à la main, et sauvegarde des réglages
            auto proc = makeLive();
            proc->dropLook.store (5);
            proc->dropBars.store (16);
            proc->dropRealign.store (false);
            juce::AudioBuffer<float> buf (2, 512);
            buf.clear();
            juce::MidiBuffer midi;
            const int c0 = proc->dropCount.load();
            proc->triggerDrop();
            proc->processBlock (buf, midi);
            const bool manual = proc->dropCount.load() == c0 + 1;
            juce::MemoryBlock state;
            proc->getStateInformation (state);
            auto other = makeLive();
            other->setStateInformation (state.getData(), (int) state.getSize());
            const bool saved = other->dropLook.load() == 5 && other->dropBars.load() == 16 && ! other->dropRealign.load() && other->dropEnabled.load();
            // phase = position dans la mesure à la fin du bloc du drop (quelques centièmes de temps après le 1)
            check (drops == 1 && armed && lookAfter == 3 && phase < 0.1 && lookEnd == 1 && offDrops == 0 && offLookEnd == 1 && manual && saved,
                   "drops : break repere, 1 drop recale sur le 1 (phase " + juce::String (phase, 3) + "), LOOK 3 puis retour au LOOK 1, "
                       "detection coupee : rien, drop a la main, sauvegarde");
        }

        // Setlist : étapes, SUIVANT au pad MIDI (s'arrête au bout), look vide sauté, sauvegarde ; vérification
        {
            auto proc = makeLive();
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            auto send = [&] (const juce::MidiMessage& m)
            {
                midi.clear();
                buf.clear();
                midi.addEvent (m, 0);
                proc->processBlock (buf, midi);
            };
            proc->storeLook (2);
            proc->storeLook (5);
            const int steps[] = { 5, 2, 7, 5 }; // le LOOK 7 est vide
            for (int i = 0; i < 4; ++i)
                proc->setlist[(size_t) i].store (steps[i]);
            proc->setlistNames = { "INTRO", "MONTEE", "VIDE", "DROP 1" };
            proc->setlistLength.store (4);
            proc->learnMidiAction.store (PrismAudioProcessor::midiSetNext);
            send (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100));
            std::vector<int> looksSeen;
            for (int i = 0; i < 5; ++i)
            {
                send (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100));
                looksSeen.push_back (proc->activeLook());
            }
            const bool stepsOk = looksSeen == std::vector<int> { 5, 2, 2, 5, 5 } && proc->setlistPos.load() == 3;
            proc->setlistStep (-1);
            const bool back = proc->setlistPos.load() == 2;
            juce::MemoryBlock state;
            proc->getStateInformation (state);
            auto other = makeLive();
            other->setStateInformation (state.getData(), (int) state.getSize());
            const bool saved = other->setlistLength.load() == 4 && other->setlist[3].load() == 5 && other->setlistNames[3] == "DROP 1"
                               && other->setlistPos.load() == 2;
            const auto lines = prism::live::runChecks (*proc, nullptr, nullptr);
            const bool checks = lines.size() >= 6 && lines[0].level == 2 && lines.back().name == "FLASH SAFE" && lines.back().level == 0;
            check (stepsOk && back && saved && checks, "setlist : SUIVANT au pad (look vide saute, arret au bout), PRECEDENT, sauvegarde ; verification");
        }

        // LOOKS AUTO : looks remplis en boucle toutes les N mesures (sur un 1), vides sautés, banque B comprise ;
        // look du drop puis look suivant ; drop sans look du drop = look suivant ; look à la main = arrêt ; sauvegarde
        {
            auto proc = makeLive();
            proc->liveBpm.store (120.0);
            proc->storeLook (2);
            proc->storeLook (5);
            proc->storeLook (11);
            juce::AudioBuffer<float> buf (2, 512);
            buf.clear();
            juce::MidiBuffer midi;
            auto runFor = [&] (double seconds, std::vector<int>* changes, std::vector<double>* phases)
            {
                for (int b = 0; b < (int) (seconds * sr / 512); ++b)
                {
                    const int before = proc->activeLook();
                    proc->processBlock (buf, midi);
                    if (proc->activeLook() != before && changes != nullptr)
                    {
                        changes->push_back (proc->activeLook());
                        const double ppq = proc->hostPpq.load();
                        phases->push_back (ppq - 4.0 * std::floor (ppq / 4.0));
                    }
                }
            };
            proc->autoLooksBars.store (4); // 4 mesures à 120 BPM = 8 s
            proc->setAutoLooks (true);
            std::vector<int> seen;
            std::vector<double> phases;
            runFor (0.05, &seen, &phases); // mise en marche sans look : premier look rempli tout de suite
            const bool startOk = proc->activeLook() == 2;
            seen.clear();
            phases.clear();
            runFor (25.0, &seen, &phases);
            bool onBar = ! phases.empty();
            for (auto ph : phases)
                onBar = onBar && (ph < 0.1 || ph > 3.9);
            const bool cycleOk = seen == std::vector<int> { 5, 11, 2 };
            // Drop avec LOOK DU DROP : le look du drop 1 mesure, puis le look qui suit celui d'avant
            proc->dropLook.store (11);
            proc->dropBars.store (1);
            const int lookBefore = proc->activeLook(); // 2
            proc->triggerDrop();
            runFor (0.02, nullptr, nullptr);
            const bool dropLookOk = proc->activeLook() == 11 && proc->autoLooks.load();
            runFor (2.5, nullptr, nullptr);
            const bool afterDropOk = lookBefore == 2 && proc->activeLook() == 5 && proc->autoLooks.load();
            // Drop sans look du drop : look suivant tout de suite
            proc->dropLook.store (0);
            proc->triggerDrop();
            runFor (0.02, nullptr, nullptr);
            const bool plainDropOk = proc->activeLook() == 11;
            // AU DROP seulement : rien ne change en 20 s
            proc->autoLooksBars.store (0);
            runFor (20.0, nullptr, nullptr);
            const bool dropOnlyOk = proc->activeLook() == 11 && proc->autoLooks.load();
            // Pad MIDI LOOKS AUTO, sauvegarde, puis look choisi à la main : arrêt
            proc->autoLooksBars.store (16);
            proc->runAction (PrismAudioProcessor::midiLooksAuto, true);
            const bool padOff = ! proc->autoLooks.load();
            proc->runAction (PrismAudioProcessor::midiLooksAuto, true);
            const bool padOn = proc->autoLooks.load() && PrismAudioProcessor::midiActionName (PrismAudioProcessor::midiLooksAuto).startsWith ("LOOKS AUTO");
            juce::MemoryBlock state;
            proc->getStateInformation (state);
            auto other = makeLive();
            other->setStateInformation (state.getData(), (int) state.getSize());
            const bool saved = other->autoLooks.load() && other->autoLooksBars.load() == 16;
            const int stops = proc->autoLooksStops.load();
            proc->runAction (PrismAudioProcessor::actionForLook (5), true);
            runFor (1.0, nullptr, nullptr);
            const bool manualStops = ! proc->autoLooks.load() && proc->autoLooksStops.load() == stops + 1 && proc->activeLook() == 5;
            // Setlist : une étape reprend la main aussi
            proc->setAutoLooks (true);
            runFor (0.05, nullptr, nullptr);
            proc->setlist[0].store (2);
            proc->setlistLength.store (1);
            proc->setlistGo (0);
            const bool setlistStops = ! proc->autoLooks.load() && proc->activeLook() == 2;
            // Sans setlist, PRÉC / SUIVANT (téléphone, mode SCÈNE, pad, touche N) passent d'un look mémorisé à l'autre
            proc->setlistLength.store (0);
            proc->setlistStep (1);
            const bool noSetlistNext = proc->activeLook() == 5;
            proc->setlistStep (-1);
            proc->setlistStep (-1);
            const bool noSetlistPrev = proc->activeLook() == 11; // en boucle : 2 -> 11
            if (! (noSetlistNext && noSetlistPrev))
                check (false, "setlist vide : PREC / SUIVANT devraient changer de look");
            check (startOk && cycleOk && onBar && dropLookOk && afterDropOk && plainDropOk && dropOnlyOk && padOff && padOn && saved && manualStops && setlistStops,
                   "LOOKS AUTO : 2 -> 5 -> 11 -> 2 toutes les 4 mesures sur le 1 (vides sautes, banque B), look du drop puis suivant, "
                   "drop = look suivant, AU DROP, pad MIDI, sauvegarde, look a la main et setlist = arret ("
                       + juce::String ((int) startOk) + juce::String ((int) cycleOk) + juce::String ((int) onBar) + juce::String ((int) dropLookOk)
                       + juce::String ((int) afterDropOk) + juce::String ((int) plainDropOk) + juce::String ((int) dropOnlyOk) + juce::String ((int) padOff)
                       + juce::String ((int) padOn) + juce::String ((int) saved) + juce::String ((int) manualStops) + juce::String ((int) setlistStops) + ")");
        }

        // Carte son perdue : l'horloge de secours fait avancer le temps (au tempo), puis rend la main au son
        {
            auto proc = makeLive();
            proc->liveBpm.store (120.0);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            buf.clear();
            proc->processBlock (buf, midi); // le son tourne...
            const double before = proc->livePpq.load();
            proc->runClockWithoutAudio();   // ... moins de 150 ms : l'horloge de secours ne touche à rien
            const bool untouched = proc->livePpq.load() == before;
            juce::Thread::sleep (200);      // ... puis plus rien (carte débranchée)
            proc->runClockWithoutAudio();
            const double start = proc->livePpq.load();
            juce::Thread::sleep (500);
            proc->runClockWithoutAudio();
            const double moved = proc->livePpq.load() - start; // 0,5 s à 120 BPM = 1 temps
            check (untouched && std::abs (moved - 1.0) < 0.15,
                   "horloge de secours : " + juce::String (moved, 2) + " temps en 0,5 s sans carte son (attendu 1), rien tant que le son arrive");
        }

        // Télécommande sur téléphone : vrai serveur HTTP local, page, état JSON, actions, code exigé
        {
            auto proc = makeLive();
            proc->storeLook (2);
            proc->remoteCode.store (4321);
            prism::live::RemoteServer server (*proc);
            const bool started = server.start (0);
            auto get = [&] (const juce::String& path)
            {
                juce::StreamingSocket s;
                if (! s.connect ("127.0.0.1", server.getPort(), 2000))
                    return juce::String();
                const auto req = ("GET " + path + " HTTP/1.1\r\nHost: x\r\n\r\n").toStdString();
                s.write (req.data(), (int) req.size());
                juce::MemoryBlock data;
                char buf[4096];
                for (int i = 0; i < 100; ++i)
                {
                    if (s.waitUntilReady (true, 100) <= 0)
                        continue;
                    const int got = s.read (buf, sizeof (buf), false);
                    if (got <= 0)
                        break;
                    data.append (buf, (size_t) got);
                }
                return data.toString();
            };
            const auto page = get ("/?code=4321");
            const auto refused = get ("/api/action?code=1111&do=look&n=2");
            const bool notChanged = proc->activeLook() == 0;
            const auto done = get ("/api/action?code=4321&do=look&n=2");
            const bool look2 = proc->activeLook() == 2;
            get ("/api/action?code=4321&do=blackout");
            const auto state = get ("/api/state?code=4321");
            const bool ok = started && page.startsWith ("HTTP/1.1 200") && page.contains ("<html") && refused.startsWith ("HTTP/1.1 403")
                            && notChanged && done.contains ("\"ok\":true") && look2 && proc->lightsBlackout.load()
                            && state.contains ("\"look\":2") && state.contains ("\"blackout\":true") && server.urls().size() >= 0;
            // Connexions ouvertes d'avance par le navigateur, qui n'envoient rien : la requête suivante n'attend pas
            juce::StreamingSocket idle1, idle2;
            const bool idleOpen = idle1.connect ("127.0.0.1", server.getPort(), 2000) && idle2.connect ("127.0.0.1", server.getPort(), 2000);
            juce::Thread::sleep (50);
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            const auto quick = get ("/api/state?code=4321");
            const double waitedMs = juce::Time::getMillisecondCounterHiRes() - t0;
            check (idleOpen && quick.startsWith ("HTTP/1.1 200") && waitedMs < 400.0,
                   "telecommande : reponse en " + juce::String (juce::roundToInt (waitedMs)) + " ms malgre 2 connexions muettes (avant : jusqu'a 2 s)");
            idle1.close();
            idle2.close();
            server.stop();
            // QR code de l'adresse : taille d'un vrai QR (21 + 4k modules), coins de repérage noirs
            int qrSize = 0;
            const auto qr = prism::live::makeQr ("http://192.168.1.23:8080/?code=4321", qrSize);
            const bool qrOk = qrSize >= 21 && (qrSize - 21) % 4 == 0 && qr.size() == (size_t) (qrSize * qrSize) && qr[0]
                              && qr[(size_t) (qrSize - 1)] && qr[(size_t) ((qrSize - 1) * qrSize)] && ! qr[(size_t) (qrSize * qrSize - 1)];
            check (qrOk, "telecommande : QR code de l'adresse (" + juce::String (qrSize) + " x " + juce::String (qrSize) + " modules)");
            check (ok, "telecommande : page, code refuse (403), LOOK 2 et BLACKOUT depuis le telephone, etat JSON (port "
                           + juce::String (server.getPort()) + ")");
        }

        // Pads MIDI des LOOKS, STROBE (tenu) et BLACKOUT : apprentissage, action, sauvegarde
        {
            auto proc = makeLive();
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            auto send = [&] (const juce::MidiMessage& m)
            {
                midi.clear();
                buf.clear();
                midi.addEvent (m, 0);
                proc->processBlock (buf, midi);
            };
            auto learn = [&] (int action, const juce::MidiMessage& m)
            {
                proc->learnMidiAction.store (action);
                send (m);
            };
            proc->storeLook (1);
            proc->storeLook (2);
            proc->selectLook (1);
            learn (PrismAudioProcessor::midiLook1 + 1, juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100));
            learn (PrismAudioProcessor::midiLook1 + 4, juce::MidiMessage::noteOn (1, 41, (juce::uint8) 100)); // look 5 : vide
            learn (PrismAudioProcessor::midiStrobe, juce::MidiMessage::controllerEvent (1, 20, 127));
            send (juce::MidiMessage::controllerEvent (1, 20, 0));
            learn (PrismAudioProcessor::midiBlackout, juce::MidiMessage::noteOn (1, 42, (juce::uint8) 100));
            learn (PrismAudioProcessor::midiLookNext, juce::MidiMessage::noteOn (1, 43, (juce::uint8) 100));
            const bool learned = proc->midiActions[(size_t) PrismAudioProcessor::midiLook1 + 1].load() == 0x100 + 40
                                 && proc->midiActions[(size_t) PrismAudioProcessor::midiStrobe].load() == 0x200 + 20
                                 && proc->learnMidiAction.load() == -1 && proc->activeLook() == 1;
            const int sceneBefore = proc->midiScene.load();
            send (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100));
            const bool look2 = proc->activeLook() == 2 && proc->midiScene.load() == sceneBefore;
            send (juce::MidiMessage::noteOn (1, 41, (juce::uint8) 100));
            const bool emptyIgnored = proc->activeLook() == 2;
            send (juce::MidiMessage::noteOn (1, 43, (juce::uint8) 100));
            const bool next = proc->activeLook() == 1; // 2 -> 1 (seuls 1 et 2 sont mémorisés)
            send (juce::MidiMessage::controllerEvent (1, 20, 127));
            const bool held = proc->lightsStrobe.load();
            send (juce::MidiMessage::controllerEvent (1, 20, 100)); // toujours tenu : pas de nouvel appui
            send (juce::MidiMessage::controllerEvent (1, 20, 0));
            const bool released = ! proc->lightsStrobe.load();
            send (juce::MidiMessage::noteOn (1, 42, (juce::uint8) 100));
            send (juce::MidiMessage::noteOff (1, 42));
            const bool bo = proc->lightsBlackout.load();
            send (juce::MidiMessage::noteOn (1, 42, (juce::uint8) 100));
            const bool boOff = ! proc->lightsBlackout.load();
            // Réapprendre la note 40 pour BLACKOUT la retire de LOOK 2
            learn (PrismAudioProcessor::midiBlackout, juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100));
            const bool moved = proc->midiActions[(size_t) PrismAudioProcessor::midiLook1 + 1].load() == 0
                               && proc->midiActions[(size_t) PrismAudioProcessor::midiBlackout].load() == 0x100 + 40;
            juce::MemoryBlock state;
            proc->getStateInformation (state);
            auto other = makeLive();
            other->setStateInformation (state.getData(), (int) state.getSize());
            bool saved = true;
            for (int a = 0; a < PrismAudioProcessor::numMidiActions; ++a)
                saved = saved && other->midiActions[(size_t) a].load() == proc->midiActions[(size_t) a].load();
            saved = saved && other->midiActions[(size_t) PrismAudioProcessor::midiStrobe].load() == 0x200 + 20;
            check (learned && look2 && emptyIgnored && next && held && released && bo && boOff && moved && saved,
                   "pads MIDI : LOOK 2, look vide ignore, SUIVANT, STROBE tenu, BLACKOUT, reapprentissage, sauvegarde");

            // Notes non apprises : ignorées par défaut (contrôleur DJ) ; avec NOTES = SCENES, B = FRACTAL ;
            // un look choisi reprend la main sur la scène imposée
            proc->midiScene.store (-1);
            send (juce::MidiMessage::noteOn (1, 59, (juce::uint8) 100)); // B
            const bool ignored = proc->midiScene.load() == -1;
            proc->midiNotesScenes.store (true);
            send (juce::MidiMessage::noteOn (1, 59, (juce::uint8) 100));
            const bool fractal = proc->midiScene.load() == PrismAudioProcessor::fractalScene;
            proc->selectLook (2);
            const bool lookWins = proc->midiScene.load() == -1;
            proc->getStateInformation (state);
            other->setStateInformation (state.getData(), (int) state.getSize());
            check (ignored && fractal && lookWins && other->midiNotesScenes.load(),
                   "notes MIDI : ignorees par defaut, B = FRACTAL avec NOTES = SCENES, un look reprend la main, sauvegarde");

            // STROBE du téléphone : s'éteint seul sans confirmation depuis 1 s ; celui d'un pad reste tenu
            proc->holdStrobeFromRemote (true);
            const bool remoteOn = proc->strobeHeld();
            juce::Thread::sleep (1100);
            const bool remoteOff = ! proc->strobeHeld();
            proc->holdStrobeFromRemote (true);
            proc->holdStrobe (true);
            juce::Thread::sleep (1100);
            const bool padHeld = proc->strobeHeld();
            proc->holdStrobe (false);
            check (remoteOn && remoteOff && padHeld, "STROBE du telephone : eteint seul sans confirmation, celui du pad reste tenu");
        }
    }

    // Prism Live, lumières DMX : trame Enttec, moteur (couleurs, kicks, FLASH SAFE, strobe, blackout,
    // lyres, lasers), sauvegarde, et envoi réel sur un port série (pseudo-terminal sous Linux)
    {
        using namespace prism::lights;
        // Trame Enttec « Output Only Send DMX » (label 6)
        {
            std::array<uint8_t, 512> u {};
            for (int i = 0; i < 512; ++i)
                u[(size_t) i] = (uint8_t) (i * 7);
            std::vector<uint8_t> frame;
            encodeEnttecFrame (u.data(), 512, frame);
            bool ok = frame.size() == 518 && frame[0] == 0x7E && frame[1] == 6 && frame[2] == (513 & 0xff) && frame[3] == (513 >> 8)
                      && frame[4] == 0 && frame[5] == 0 && frame[6] == 7 && frame[516] == (uint8_t) (511 * 7) && frame[517] == 0xE7;
            encodeEnttecFrame (u.data(), 3, frame); // au moins 24 canaux
            ok = ok && frame.size() == 24 + 6 && frame[2] == 25;
            check (ok, "trame Enttec : 0x7E, label 6, longueur 513, start code 0, 512 canaux, 0xE7");
        }

        Rig rig;
        rig.fixtures.push_back ({ "PAR 1", "PAR LED RGB 7 CH", 1 });
        rig.fixtures.push_back ({ "PAR 2", "PAR LED RGB 3 CH", 8 });
        rig.fixtures.push_back ({ "LYRE 1", "LYRE SPOT 11 CH", 20 });
        rig.fixtures.push_back ({ "LYRE 2", "LYRE SPOT 11 CH", 31 });
        rig.fixtures.push_back ({ "LASER", "LASER DMX 7 CH", 50 });
        Inputs in;
        in.bpm = 140.0;
        in.palette = 3; // FIRE
        in.intensity = 1.0f;
        in.kickStrength = 0.9f;
        for (auto& b : in.bands)
            b = 0.7f;

        // Joue « seconds » secondes à 40 trames/s, un kick par temps ; rappel à chaque trame
        auto play = [] (Engine& e, const Rig& r, Inputs& inp, double seconds, double kicksPerSecond, double start,
                        const std::function<void (const std::array<uint8_t, 512>&, const std::vector<FixtureView>&, double)>& onFrame)
        {
            std::array<uint8_t, 512> u {};
            std::vector<FixtureView> views;
            const int frames = (int) (seconds * 40.0);
            for (int f = 0; f < frames; ++f)
            {
                const double t = start + f / 40.0;
                if (kicksPerSecond > 0.0)
                    inp.kickCount = (uint32_t) std::floor (t * kicksPerSecond) + 1;
                inp.beats = t * inp.bpm / 60.0;
                e.render (r, inp, t, 1.0 / 40.0, u, views);
                onFrame (u, views, t);
            }
        };

        // PULSE : le dimmer du PAR 1 suit les kicks ; couleur FIRE (rouge dominant, pas de bleu)
        {
            Engine e;
            rig.style = Style::pulse;
            uint8_t lo = 255, hi = 0;
            bool fire = true, laserOn = false;
            play (e, rig, in, 4.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double t)
            {
                if (t > 11.0)
                {
                    lo = std::min (lo, u[0]);
                    hi = std::max (hi, u[0]);
                    fire = fire && u[1] >= u[3] && u[3] == 0 && u[7] >= u[9]; // PAR 1 : R >= B ; PAR 2 (sans dimmer) : R >= B
                    laserOn = laserOn || u[49] == 200;
                }
            });
            check (hi > 230 && lo < 90 && fire && laserOn, "lumieres PULSE : dimmer " + juce::String (lo) + " -> " + juce::String (hi)
                                                            + " sur les kicks, couleurs FIRE, laser allume");
        }

        // PROFONDEUR des flashs : FLASH MIN 40 % / MAX 80 % -> le dimmer du PAR 1 reste entre 102 et 204 (master 100 %)
        {
            Engine e;
            rig.style = Style::pulse;
            rig.flashMin = 0.4f;
            rig.flashMax = 0.8f;
            uint8_t lo = 255, hi = 0;
            play (e, rig, in, 4.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double t)
            {
                if (t > 11.0)
                {
                    lo = std::min (lo, u[0]);
                    hi = std::max (hi, u[0]);
                }
            });
            const auto back = Rig::fromTree (rig.toTree());
            const bool saved = std::abs (back.flashMin - 0.4f) < 1.0e-4f && std::abs (back.flashMax - 0.8f) < 1.0e-4f;
            rig.flashMin = 0.0f;
            rig.flashMax = 1.0f;
            check (lo >= 100 && lo <= 104 && hi >= 200 && hi <= 206 && saved,
                   "FLASH MIN 40 % / MAX 80 % : dimmer " + juce::String (lo) + " -> " + juce::String (hi) + (saved ? "" : " (sauvegarde ?)"));
        }

        // FLASH SAFE : 8 kicks / s -> au plus 3 éclairs / s ; sans FLASH SAFE ils passent tous
        {
            Engine safe, free;
            in.flashSafe = true;
            play (safe, rig, in, 5.0, 8.0, 20.0, [] (const auto&, const auto&, double) {});
            in.flashSafe = false;
            play (free, rig, in, 5.0, 8.0, 20.0, [] (const auto&, const auto&, double) {});
            in.flashSafe = true;
            check (safe.strobeCount() <= 16 && free.strobeCount() >= 36,
                   "FLASH SAFE lumieres : " + juce::String (safe.strobeCount()) + " eclairs en 5 s (" + juce::String (free.strobeCount()) + " sans)");
        }

        // STROBE DROP : drop cue (le kick revient après un break) -> rafale. FLASH SAFE : canal strobe jamais utilisé,
        // 3 éclairs / s au plus ; sans FLASH SAFE : canal strobe du PAR 1 (canal 5) ouvert
        {
            auto burst = [&] (bool safeOn, int& strobeMax, int& flashes)
            {
                Engine e;
                rig.style = Style::drop;
                in.flashSafe = safeOn;
                strobeMax = 0;
                flashes = 0;
                bool wasOn = false;
                in.kickCount = 0;
                in.dropCount = 0;
                play (e, rig, in, 1.0, 0.0, 30.0, [] (const auto&, const auto&, double) {}); // break
                in.dropCount = 1; // le drop cue de l'appli
                play (e, rig, in, 1.5, 140.0 / 60.0, 31.0, [&] (const auto& u, const auto&, double)
                {
                    strobeMax = std::max (strobeMax, (int) u[4]);
                    const bool on = u[0] > 200;
                    if (on && ! wasOn)
                        ++flashes;
                    wasOn = on;
                });
            };
            int safeStrobe = 0, safeFlashes = 0, freeStrobe = 0, freeFlashes = 0;
            burst (true, safeStrobe, safeFlashes);
            burst (false, freeStrobe, freeFlashes);
            in.flashSafe = true;
            in.dropCount = 0;
            check (safeStrobe == 0 && safeFlashes >= 3 && safeFlashes <= 5 && freeStrobe > 100,
                   "STROBE DROP : avec FLASH SAFE " + juce::String (safeFlashes) + " eclairs en 1,5 s sans canal strobe ; sans : canal strobe "
                       + juce::String (freeStrobe));
        }

        // Lyres : mouvement dans la plage, LYRE 2 en miroir de LYRE 1 ; blackout : tout éteint sauf les positions
        {
            Engine e;
            rig.style = Style::pulse;
            rig.movement = 1.0f;
            float minPan = 1.0f, maxPan = 0.0f;
            bool mirrored = true, blackoutOk = true;
            play (e, rig, in, 4.0, 140.0 / 60.0, 40.0, [&] (const auto& u, const auto& views, double t)
            {
                minPan = std::min (minPan, views[2].pan);
                maxPan = std::max (maxPan, views[2].pan);
                mirrored = mirrored && std::abs ((views[2].pan - 0.5f) + (views[3].pan - 0.5f)) < 0.01f;
                juce::ignoreUnused (t, u);
            });
            in.blackout = true;
            play (e, rig, in, 1.0, 140.0 / 60.0, 45.0, [&] (const auto& u, const auto&, double)
            {
                // PAR 1 dimmer+RGB, PAR 2 RGB, dimmer des lyres (canal 6 de chaque), laser éteint
                for (int ch : { 0, 1, 2, 3, 7, 8, 9, 24, 35, 49, 50 })
                    blackoutOk = blackoutOk && u[(size_t) ch] == 0;
                blackoutOk = blackoutOk && (u[19] != 0 || u[21] != 0); // pan/tilt gardés
            });
            in.blackout = false;
            check (minPan < 0.30f && maxPan > 0.70f && mirrored && blackoutOk,
                   "lyres : pan " + juce::String (minPan, 2) + " -> " + juce::String (maxPan, 2) + ", miroir, blackout");
        }

        // Trajectoires des lyres : CERCLE d'une mesure propre au LOOK 3, visée décalée, lyres décalées ;
        // les autres looks gardent la trajectoire générale (BALAYAGE : tilt fixe) ; sauvegarde
        {
            Rig m = rig;
            m.movement = 1.0f;
            m.motion.move = Move::sweep;
            m.motion.beats = 8.0f;
            auto& l3 = m.lookMotion[2];
            l3.own = true;
            l3.move = Move::circle;
            l3.beats = 4.0f;
            l3.size = 0.8f;
            l3.tilt = 0.2f;
            l3.spread = true;
            Engine e;
            in.look = 1;
            in.transition = 0; // COUPE : on mesure la trajectoire elle-même (le fondu entre looks a son propre test)
            float tiltMin = 1.0f, tiltMax = 0.0f, panMin = 1.0f, panMax = 0.0f;
            play (e, m, in, 4.0, 140.0 / 60.0, 60.0, [&] (const auto&, const auto& views, double)
            {
                tiltMin = std::min (tiltMin, views[2].tilt);
                tiltMax = std::max (tiltMax, views[2].tilt);
                panMin = std::min (panMin, views[2].pan);
                panMax = std::max (panMax, views[2].pan);
            });
            const bool sweepOk = tiltMax - tiltMin < 0.001f && panMax - panMin > 0.4f;
            in.look = 3;
            float radiusErr = 0.0f, tiltSum = 0.0f, phaseGap = 0.0f;
            int n = 0;
            double loopErr = 0.0;
            std::vector<float> firstPan;
            play (e, m, in, 60.0 / 140.0 * 8.0, 140.0 / 60.0, 70.0, [&] (const auto&, const auto& views, double)
            {
                // Cercle autour de (repos + visée) : rayon 0.25*0.8 en pan, moitié en tilt
                const float dx = (views[2].pan - rig.fixtures[2].panCentre) / (0.25f * 0.8f);
                const float dy = (views[2].tilt - (rig.fixtures[2].tiltCentre + 0.2f)) / (0.125f * 0.8f);
                radiusErr = std::max (radiusErr, std::abs (std::sqrt (dx * dx + dy * dy) - 1.0f));
                tiltSum += views[2].tilt;
                // LYRE 2 (miroir) a un demi-tour d'avance : son tilt est l'opposé autour du centre
                phaseGap = std::max (phaseGap, std::abs ((views[3].tilt - 0.55f) + (views[2].tilt - 0.55f)));
                firstPan.push_back (views[2].pan);
                ++n;
            });
            // Un tour = 1 mesure : après 4 temps on revient au même point
            const int perBar = (int) std::round (60.0 / 140.0 * 4.0 * 40.0);
            for (int i = 0; i + perBar < (int) firstPan.size(); ++i)
                loopErr = std::max (loopErr, (double) std::abs (firstPan[(size_t) i + (size_t) perBar] - firstPan[(size_t) i]));
            in.look = 0;
            const Rig back = Rig::fromTree (m.toTree());
            const bool saved = back.motion == m.motion && back.lookMotion[2] == m.lookMotion[2] && ! back.lookMotion[0].own;
            check (sweepOk && radiusErr < 0.02f && std::abs (tiltSum / (float) n - 0.55f) < 0.02f && phaseGap < 0.02f && loopErr < 0.03 && saved,
                   "lyres : BALAYAGE general, CERCLE du LOOK 3 (1 mesure, visee +20 %, decalees), sauvegarde (rayon "
                       + juce::String (radiusErr, 3) + ")");
        }

        // Drop cue : une mesure de rafale STROBE DROP, même en ambiance CALME
        {
            Engine e;
            rig.style = Style::calm;
            in.dropCount = 0;
            Style during = Style::calm, after = Style::drop;
            play (e, rig, in, 0.5, 0.0, 80.0, [] (const auto&, const auto&, double) {});
            in.dropCount = 1;
            play (e, rig, in, 1.0, 0.0, 80.5, [&] (const auto&, const auto&, double t)
            {
                if (t < 81.0)
                    during = e.currentStyle();
            });
            play (e, rig, in, 1.0, 0.0, 81.5, [&] (const auto&, const auto&, double) { after = e.currentStyle(); });
            in.dropCount = 0;
            rig.style = Style::pulse;
            check (during == Style::drop && after == Style::calm, "drop cue : rafale STROBE DROP pendant une mesure, puis CALME");
        }

        // STROBE tenu à la main : sans FLASH SAFE canal strobe ouvert ; avec, 3 éclairs / s au plus, canal jamais utilisé
        {
            auto run = [&] (bool safeOn, int& strobeMax, int& flashes)
            {
                Engine e;
                rig.style = Style::calm;
                in.flashSafe = safeOn;
                in.strobe = true;
                strobeMax = 0;
                flashes = 0;
                bool wasOn = false;
                play (e, rig, in, 2.0, 0.0, 50.0, [&] (const auto& u, const auto&, double)
                {
                    strobeMax = std::max (strobeMax, (int) u[4]);
                    const bool on = u[0] > 200;
                    if (on && ! wasOn)
                        ++flashes;
                    wasOn = on;
                });
                in.strobe = false;
            };
            int safeStrobe = 0, safeFlashes = 0, freeStrobe = 0, freeFlashes = 0;
            run (true, safeStrobe, safeFlashes);
            run (false, freeStrobe, freeFlashes);
            in.flashSafe = true;
            rig.style = Style::pulse;
            check (safeStrobe == 0 && safeFlashes >= 5 && safeFlashes <= 7 && freeStrobe > 100,
                   "STROBE tenu : avec FLASH SAFE " + juce::String (safeFlashes) + " eclairs en 2 s ; sans : canal strobe " + juce::String (freeStrobe));
        }

        // CALME (pas de kick) : lasers éteints ; un LOOK peut imposer son ambiance ; chevauchement d'adresses signalé
        {
            Engine e;
            rig.style = Style::autoStyle;
            bool laserOff = true;
            in.kickCount = 0;
            play (e, rig, in, 3.0, 0.0, 50.0, [&] (const auto& u, const auto&, double t) { if (t > 52.5) laserOff = laserOff && u[49] == 0; });
            const bool calm = e.currentStyle() == Style::calm;
            rig.lookStyle[2] = (int) Style::chase + 1;
            in.look = 3;
            play (e, rig, in, 0.5, 140.0 / 60.0, 60.0, [] (const auto&, const auto&, double) {});
            const bool chase = e.currentStyle() == Style::chase;
            in.look = 0;
            rig.lookStyle[2] = 0;
            auto overlapRig = rig;
            overlapRig.fixtures[1].address = 5; // PAR 2 (3 canaux) dans PAR 1 (canaux 1-7)
            std::array<uint8_t, 512> u {};
            std::vector<FixtureView> views;
            e.render (overlapRig, in, 70.0, 0.025, u, views);
            check (laserOff && calm && chase && views[0].overlaps && views[1].overlaps && ! views[2].overlaps,
                   "CALME sans kick (lasers eteints), ambiance du LOOK 3, adresses qui se chevauchent");
        }

        // Profil perso + sauvegarde dans la session de Prism Live (le VST3 n'en garde rien)
        {
            Profile custom;
            custom.name = "MON PAR";
            custom.kind = Kind::par;
            custom.channels = { { Role::fixed, 255 }, { Role::red }, { Role::green }, { Role::blue }, { Role::uv } };
            rig.customProfiles.push_back (custom);
            rig.fixtures.push_back ({ "PERSO", "MON PAR", 100 });
            rig.port = "COM7";
            rig.lookStyle[5] = 3;
            juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
            PrismAudioProcessor a, b;
            juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
            a.setLightsState (rig.toTree());
            juce::MemoryBlock mb;
            a.getStateInformation (mb);
            const int before = b.lightsVersion.load();
            b.setStateInformation (mb.getData(), (int) mb.getSize());
            const auto back = Rig::fromTree (b.getLightsState());
            const bool same = back.toTree().isEquivalentTo (rig.toTree()) && b.lightsVersion.load() == before + 1
                              && ! b.apvts.state.getChildWithName ("LIGHTS").isValid();
            Engine e;
            std::array<uint8_t, 512> u {};
            std::vector<FixtureView> views;
            in.kickCount = 1;
            e.render (back, in, 80.0, 0.025, u, views);
            PrismAudioProcessor plugin;
            plugin.setLightsState (rig.toTree());
            juce::MemoryBlock pmb;
            plugin.getStateInformation (pmb);
            const bool pluginClean = ! juce::String::fromUTF8 ((const char*) pmb.getData(), (int) pmb.getSize()).contains ("FIXTURE");
            check (same && u[99] == 255 && pluginClean, "profil perso, lumieres sauvegardees dans la session (" + juce::String ((int) mb.getSize())
                                                            + " octets), VST3 sans lumieres");
            rig.fixtures.pop_back();
            rig.customProfiles.clear();
        }

        // Scène composée dans un LOOK : LYRE 1 fixe sur sa CIBLE (boule à facettes) en blanc plein, LYRE 2 suit,
        // PAR 2 éteint ; laser du look : MOTIF 7, COULEUR 3, FIGÉ, allumé même en CALME ; LOOK 6 : laser ÉTEINT
        {
            Rig m = rig;
            m.style = Style::pulse;
            m.movement = 1.0f;
            m.motion = {};
            m.motion.move = Move::circle;
            m.fixtures[2].aimPan[0] = 0.8f;
            m.fixtures[2].aimTilt[0] = 0.2f;
            m.fixtures[2].look[4].role = roleAim;
            m.fixtures[1].look[4].role = roleOff;
            auto& l5 = m.lookLaser[4];
            l5.own = true;
            l5.pattern = 7;
            l5.colour = 3;
            l5.still = true;
            m.lookLaser[5].own = true;
            m.lookLaser[5].pattern = LaserLook::offPattern;
            Engine e;
            in.look = 5;
            in.blackout = false;
            in.strobe = false;
            bool aimOk = true, parOff = true, laserOk = true;
            float pan2Min = 1.0f, pan2Max = 0.0f;
            play (e, m, in, 4.0, 140.0 / 60.0, 200.0, [&] (const auto& u, const auto& views, double)
            {
                // LYRE 1 à l'adresse 20 : PAN 1, DIMMER 6, ROUE 8, GOBO 9 ; PAR 2 : 8-10 ; laser à 50 : mode, motif, taille, X, Y, rotation, couleur
                aimOk = aimOk && std::abs (views[2].pan - 0.8f) < 1e-4f && std::abs (views[2].tilt - 0.2f) < 1e-4f && u[24] == 255
                        && u[26] == 4 && u[27] == 4 && u[25] == 0;
                parOff = parOff && u[7] == 0 && u[8] == 0 && u[9] == 0;
                laserOk = laserOk && u[49] == 200 && u[50] == 6 * 16 + 8 && u[52] == 128 && u[53] == 128 && u[54] == 0 && u[55] == 2 * 32 + 4;
                pan2Min = std::min (pan2Min, views[3].pan);
                pan2Max = std::max (pan2Max, views[3].pan);
            });
            // CALME (plus de kick) : le motif choisi reste allumé
            m.style = Style::calm;
            bool calmOn = true;
            play (e, m, in, 1.0, 0.0, 210.0, [&] (const auto& u, const auto&, double) { calmOn = calmOn && u[49] == 200; });
            m.style = Style::pulse;
            in.look = 6;
            bool off6 = true;
            play (e, m, in, 2.0, 140.0 / 60.0, 220.0, [&] (const auto& u, const auto&, double) { off6 = off6 && u[49] == 0 && u[50] == 0; });
            // VISER : la lyre en test va sur sa cible, blanc fixe
            in.look = 0;
            e.testFixture = 2;
            e.testAim = true;
            bool viser = true;
            play (e, m, in, 2.0, 140.0 / 60.0, 230.0, [&] (const auto& u, const auto& views, double)
            {
                viser = viser && std::abs (views[2].pan - 0.8f) < 1e-4f && u[24] == 255;
            });
            e.testFixture = -1;
            e.testAim = false;
            const Rig back = Rig::fromTree (m.toTree());
            const bool saved = back.fixtures[2].look == m.fixtures[2].look && back.fixtures[1].look == m.fixtures[1].look
                               && std::abs (back.fixtures[2].aimPan[0] - 0.8f) < 1e-4f && back.lookLaser[4] == m.lookLaser[4]
                               && back.lookLaser[5] == m.lookLaser[5] && ! back.lookLaser[0].own && back.toTree().isEquivalentTo (m.toTree());
            check (aimOk && parOff && laserOk && pan2Max - pan2Min > 0.3f && calmOn && off6 && viser && saved,
                   "LOOK compose : lyre fixe sur la boule (blanc, gobo ouvert), autre lyre libre, PAR eteint, laser MOTIF 7 / COULEUR 3 / FIGE "
                   "(meme en CALME), laser ETEINT au LOOK 6, VISER, sauvegarde");
        }

        // Profil du laser BoomToneDJ KUB 1500 RGB : plages respectées (X / Y / rotation 0-127, taille 0-63, mode DMX 60) ;
        // éditeur de profils : plages et nombre de positions écrits et relus
        {
            Rig k;
            k.fixtures.push_back ({ "KUB", "LASER BOOMTONE KUB 1500 RGB 12 CH", 100 });
            k.movement = 1.0f;
            k.style = Style::pulse;
            Engine e;
            in.look = 0;
            int maxX = 0, maxRot = 0, maxSize = 0, minX = 255, patterns = 0, lastPattern = -1;
            bool mode = true, idle = true;
            int onFrames = 0;
            play (e, k, in, 40.0, 140.0 / 60.0, 300.0, [&] (const auto& u, const auto&, double)
            {
                // (éteint tant qu'aucun kick n'est arrivé)
                mode = mode && (u[99] == 60 || u[99] == 0);
                onFrames += u[99] == 60 ? 1 : 0;
                idle = idle && u[101] == 0 && u[103] == 0 && u[104] == 0 && u[108] == 0 && u[109] == 0; // CH3, 5, 6, 10, 11 à 0
                maxX = std::max ({ maxX, (int) u[105], (int) u[106] });
                minX = std::min (minX, (int) u[105]);
                maxRot = std::max (maxRot, (int) u[102]);
                maxSize = std::max (maxSize, (int) u[107]);
                if (u[100] != lastPattern)
                {
                    lastPattern = u[100];
                    ++patterns;
                }
            });
            bool parse = true;
            for (auto* text : { "LASER TAILLE 63-0", "LASER X 0-127", "LASER MOTIF 0-255 /32", "LASER MODE 60", "FIXE 0", "ROUE COULEURS 0-127 /6 +2", "LASER TAILLE" })
            {
                Channel c;
                parse = parse && parseChannel (text, c) && channelText (c) == juce::String (text);
            }
            Channel c;
            parse = parse && parseChannel ("laser motif 0-255 /32", c) && c.role == Role::laserPattern && c.lo == 0 && c.hi == 255 && c.steps == 32
                    && c.step (1, 16) == 12 && ! parseChannel ("LAZER 0-127", c);
            Profile pr;
            pr.name = "KUB PERSO";
            pr.kind = Kind::laser;
            pr.channels = { { Role::laserMode, 60 }, { Role::laserPattern, 0, 0, 255, 32 }, { Role::laserX, 0, 0, 127, 0 } };
            k.customProfiles.push_back (pr);
            const auto kb = Rig::fromTree (k.toTree());
            const bool rangesSaved = kb.customProfiles.size() == 1 && kb.customProfiles[0].channels[1].steps == 32
                                     && kb.customProfiles[0].channels[2].hi == 127 && kb.toTree().isEquivalentTo (k.toTree());
            mode = mode && onFrames > 1500;
            check (mode && idle && maxX <= 127 && minX < 64 && maxX > 64 && maxRot <= 127 && maxSize <= 63 && patterns >= 3 && parse && rangesSaved,
                   "laser KUB 1500 RGB : X/Y <= " + juce::String (maxX) + ", rotation <= " + juce::String (maxRot) + ", taille <= "
                       + juce::String (maxSize) + ", " + juce::String (patterns) + " motifs ; plages des profils"
                       + (mode && idle && parse && rangesSaved ? juce::String() : " (mode " + juce::String ((int) mode) + " repos " + juce::String ((int) idle)
                                                                                     + " lecture " + juce::String ((int) parse) + " sauvegarde " + juce::String ((int) rangesSaved) + ")"));
        }

        // Laser KUB 1500 RGB 16 CH : motifs combinés FAMILLE × MOTIF, FIGURES, CHORÉ selon la musique, thèmes, rigolos, 4-3-2-1
        {
            // KUB à l'adresse 100 : u[99] = CH1 ... u[114] = CH16
            Rig k;
            k.fixtures.push_back ({ "KUB", "LASER BOOMTONE KUB 1500 RGB 16 CH", 100 });
            k.style = Style::pulse;
            in.look = 0;
            in.blackout = in.strobe = in.laserKill = in.aimAll = false;
            in.groupFlash = 0;
            in.breakNow = false;
            const bool profileOk = k.findProfile ("LASER BOOMTONE KUB 1500 RGB 16 CH") != nullptr
                                   && k.findProfile ("LASER BOOMTONE KUB 1500 RGB 16 CH")->channels.size() == 16;
            // 1. MOTIF choisi n° 82 = famille 6, motif 2 (le cochon) : CH2 = 176, CH3 = 24
            k.laser.pattern = 82;
            bool pig = true;
            {
                Engine e;
                play (e, k, in, 2.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double t)
                      { if (t > 10.5) pig = pig && u[99] == 60 && u[100] == 176 && u[101] == 24 && u[103] == 0 && u[108] == 0; });
            }
            k.laser.pattern = 0;

            // 2. CHORÉ en groove : plusieurs figures du groove, laser allumé, CH13-16 à 0, couleurs du thème GLACE (bleu clair / blanc)
            k.laser.figure = LaserLook::figureChore;
            k.laser.theme = 1; // GLACE
            k.laser.fun = LaserLook::funNever;
            std::set<int> grooveFigs;
            bool grooveOk = true, quiet = true, iceColours = true;
            in.dropCount = 0;
            Engine e;
            play (e, k, in, 60.0, 140.0 / 60.0, 100.0, [&] (const auto& u, const auto&, double t)
            {
                if (t < 101.0)
                    return;
                grooveOk = grooveOk && e.laserMoment() == momentGroove && u[99] == 60;
                grooveFigs.insert (e.laserFigureShown());
                quiet = quiet && u[111] == 0 && u[112] == 0 && u[113] == 0 && u[114] == 0;
                iceColours = iceColours && (u[110] == 44 || u[110] == 12); // bleu clair (40-47) / blanc (8-15)
            });
            for (int f : grooveFigs)
                grooveOk = grooveOk && f >= 0 && f < numLaserFigures && laserFigures[f].moment == momentGroove;

            // 3. DROP (drop cue) avec SÉCURITÉ PUBLIC : figures du drop sans la FLEUR 3D (pas de culbute haut / bas, CH6 = 0),
            //    Y borné, arc-en-ciel (150) les 2 premières mesures, puis blanc
            k.fixtures[0].tiltMin = 0.4f;
            k.fixtures[0].tiltMax = 0.6f;
            ++in.dropCount;
            std::set<int> dropFigs;
            bool dropOk = true, rainbow = false, after = false;
            int yMin = 255, yMax = 0;
            const double dropAt = 160.0;
            play (e, k, in, 12.0, 140.0 / 60.0, dropAt, [&] (const auto& u, const auto&, double t)
            {
                if (t < dropAt + 0.1)
                    return;
                dropOk = dropOk && e.laserMoment() == momentDrop && u[103 + 1] == 0;
                dropFigs.insert (e.laserFigureShown());
                yMin = std::min (yMin, (int) u[106]);
                yMax = std::max (yMax, (int) u[106]);
                const double beats = (t - dropAt) * 140.0 / 60.0;
                if (beats < 7.5)
                    rainbow = rainbow || u[110] == 150;
                if (beats > 8.5)
                    after = after || u[110] == 12;
            });
            for (int f : dropFigs)
                dropOk = dropOk && f >= 0 && laserFigures[f].moment == momentDrop && ! laserFigures[f].unsafeY;
            dropOk = dropOk && dropFigs.size() >= 3 && yMin >= 50 && yMax <= 77; // 0,4 × 127 .. 0,6 × 127
            k.fixtures[0].tiltMin = 0.0f;
            k.fixtures[0].tiltMax = 1.0f;

            // 4. Break : plus de kick -> CALME (laser toujours allumé, une seule couleur bleu foncé), puis MONTÉE après 4 mesures,
            //    figures de plus en plus rapides
            int calmFrames = 0, riseFrames = 0, riseChangesEarly = 0, riseChangesLate = 0, lastRiseFig = -2;
            bool calmOk = true;
            const double breakAt = 200.0;
            play (e, k, in, 30.0, 0.0, breakAt, [&] (const auto& u, const auto&, double t)
            {
                const int m = e.laserMoment();
                if (m == momentCalm)
                {
                    ++calmFrames;
                    calmOk = calmOk && u[99] == 60 && u[110] == 52 && laserFigures[e.laserFigureShown()].moment == momentCalm;
                }
                else if (m == momentRise)
                {
                    ++riseFrames;
                    const int key = e.laserFigureShown();
                    if (key != lastRiseFig && lastRiseFig != -2)
                        ++(t < breakAt + 15.0 ? riseChangesEarly : riseChangesLate);
                    lastRiseFig = key;
                }
            });
            const bool breakOk = calmFrames > 100 && riseFrames > 200 && calmOk && riseChangesLate > riseChangesEarly;

            // 5. Rigolos SOUVENT : un rigolo (2 à 4 temps) à la 7e mesure de chaque bloc de 8
            k.laser.fun = LaserLook::funOften;
            int funFrames = 0;
            play (e, k, in, 40.0, 140.0 / 60.0, 300.0, [&] (const auto&, const auto&, double)
                  { funFrames += e.laserFigureShown() >= 0 && laserFigures[e.laserFigureShown()].moment == momentFun ? 1 : 0; });
            const bool funOk = funFrames > 40 && funFrames < 40 * 40 / 2;

            // 6. Compte à rebours (pad) : 4, 3, 2, 1 (famille 6 : CH2 176, CH3 120 / 104 / 88 / 72) sur les 4 temps suivants
            ++in.laserCountdown;
            std::vector<int> digits;
            play (e, k, in, 3.0, 140.0 / 60.0, 400.0, [&] (const auto& u, const auto&, double)
            {
                if (u[100] == 176 && (digits.empty() || digits.back() != u[101]))
                    digits.push_back (u[101]);
            });
            const bool countdownOk = digits == std::vector<int> { 120, 104, 88, 72 };

            // 7. FIGURE choisie : AUTRUCHE QUI COURT = 5 images (famille 7) qui défilent, X en défilement auto (140)
            int ostrich = 0;
            for (int f = 0; f < numLaserFigures; ++f)
                if (juce::String (juce::CharPointer_UTF8 (laserFigures[f].name)) == "AUTRUCHE QUI COURT")
                    ostrich = f + 1;
            k.laser.figure = ostrich;
            std::set<int> frames;
            bool runs = ostrich > 0;
            play (e, k, in, 4.0, 140.0 / 60.0, 500.0, [&] (const auto& u, const auto&, double)
            {
                frames.insert (u[101]);
                runs = runs && u[100] == 208 && u[105] == 140;
            });
            runs = runs && frames.size() == 5;

            // 8. Sauvegarde : figure, thème, rigolos
            k.laser.figure = LaserLook::figureChore;
            k.lookLaser[2] = k.laser;
            k.lookLaser[2].own = true;
            k.lookLaser[2].figure = 3;
            k.lookLaser[2].theme = 2;
            const auto kb = Rig::fromTree (k.toTree());
            const bool saved = kb.laser.figure == LaserLook::figureChore && kb.laser.fun == LaserLook::funOften && kb.laser.theme == 1
                               && kb.lookLaser[2].figure == 3 && kb.lookLaser[2].theme == 2 && kb.toTree().isEquivalentTo (k.toTree());
            check (profileOk && pig && grooveOk && grooveFigs.size() >= 2 && quiet && iceColours && dropOk && rainbow && after && breakOk && funOk
                       && countdownOk && runs && saved,
                   "laser KUB 16 CH : cochon (176/24), CHORE groove " + juce::String ((int) grooveFigs.size()) + " figures, drop "
                       + juce::String ((int) dropFigs.size()) + " figures (Y " + juce::String (yMin) + "-" + juce::String (yMax)
                       + ", sans FLEUR 3D), break " + juce::String (calmFrames) + " calme / " + juce::String (riseFrames) + " montee ("
                       + juce::String (riseChangesEarly) + " -> " + juce::String (riseChangesLate) + " changements), rigolos "
                       + juce::String (funFrames) + ", 4-3-2-1 " + juce::String ((int) digits.size()) + ", autruche "
                       + juce::String ((int) frames.size()) + " images"
                       + " [" + juce::String ((int) profileOk) + juce::String ((int) pig) + juce::String ((int) grooveOk) + juce::String ((int) quiet)
                       + juce::String ((int) iceColours) + juce::String ((int) dropOk) + juce::String ((int) rainbow) + juce::String ((int) after)
                       + juce::String ((int) breakOk) + juce::String ((int) funOk) + juce::String ((int) countdownOk) + juce::String ((int) runs)
                       + juce::String ((int) saved) + "]");
        }

        // Chorés laser (14/12) : tailles égalisées, GROOVE (change peu, tape sur le kick), FOLIE (un motif par temps, glitch), COMPTEUR
        {
            Rig k;
            k.fixtures.push_back ({ "KUB", "LASER BOOMTONE KUB 1500 RGB 16 CH", 100 });
            k.style = Style::pulse;
            in.look = 0;
            in.blackout = in.strobe = in.laserKill = in.aimAll = false;
            in.breakNow = false;
            auto figureNumber = [] (const char* name)
            {
                for (int f = 0; f < numLaserFigures; ++f)
                    if (juce::String (juce::CharPointer_UTF8 (laserFigures[f].name)) == juce::String (juce::CharPointer_UTF8 (name)))
                        return f + 1;
                return 0;
            };
            // 1. Tailles égalisées : le petit cercle du PING-PONG sort plus grand (CH9) que la barre de l'ESSUIE-GLACE ;
            //    le PING-PONG saute de gauche à droite (CH7) à chaque temps
            int maxPing = 0, maxWiper = 0, xLo = 255, xHi = 0;
            {
                Engine e;
                k.laser.figure = figureNumber ("PING-PONG");
                play (e, k, in, 4.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double)
                {
                    maxPing = std::max (maxPing, (int) u[107]);
                    xLo = std::min (xLo, (int) u[105]);
                    xHi = std::max (xHi, (int) u[105]);
                });
                k.laser.figure = figureNumber ("ESSUIE-GLACE");
                play (e, k, in, 4.0, 140.0 / 60.0, 20.0, [&] (const auto& u, const auto&, double) { maxWiper = std::max (maxWiper, (int) u[107]); });
            }
            // KUB : CH9 à l'envers (0 = le plus grand) : le petit cercle agrandi a une valeur plus PETITE que la barre
            const bool sizes = maxPing + 15 < maxWiper && maxWiper <= 63 && xLo < 40 && xHi > 88;

            // 2. COMPTEUR 1-2-3-4 : le chiffre suit le temps de la mesure (famille 6, CH3 72 / 88 / 104 / 120)
            std::set<int> digits;
            {
                Engine e;
                k.laser.figure = figureNumber ("COMPTEUR 1-2-3-4");
                play (e, k, in, 4.0, 140.0 / 60.0, 30.0, [&] (const auto& u, const auto&, double) { if (u[100] == 176) digits.insert (u[101]); });
            }
            const bool counter = digits == std::set<int> { 72, 88, 104, 120 };

            // 3. Drop en GROOVE puis en FOLIE : nombre de figures, taille qui tape sur le kick, glitch à l'impact (FOLIE)
            auto dropRun = [&] (int choreFigure, int& changes, int& sizeLo, int& sizeHi, bool& glitch, std::set<int>& colours)
            {
                Engine e;
                k.laser.figure = choreFigure;
                k.laser.fun = LaserLook::funNever;
                play (e, k, in, 3.0, 140.0 / 60.0, 100.0, [&] (const auto&, const auto&, double) {});
                ++in.dropCount;
                int last = -2;
                changes = 0;
                sizeLo = 255;
                sizeHi = 0;
                glitch = false;
                play (e, k, in, 12.0, 140.0 / 60.0, 103.0, [&] (const auto& u, const auto&, double t)
                {
                    const int f = e.laserFigureShown();
                    if (f != last && last != -2)
                        ++changes;
                    last = f;
                    sizeLo = std::min (sizeLo, (int) u[107]);
                    sizeHi = std::max (sizeHi, (int) u[107]);
                    glitch = glitch || (t < 103.5 && u[112] == 200);
                    if (t > 107.0)
                        colours.insert (u[110]);
                });
            };
            int gChanges = 0, gLo = 0, gHi = 0, cChanges = 0, cLo = 0, cHi = 0;
            bool gGlitch = false, cGlitch = false;
            std::set<int> gColours, cColours;
            dropRun (-2, gChanges, gLo, gHi, gGlitch, gColours);
            dropRun (-4, cChanges, cLo, cHi, cGlitch, cColours);
            const bool grooveOk = gChanges <= 6 && ! gGlitch;
            const bool crazyOk = cChanges >= 18 && cGlitch && cColours.size() >= 3;

            // 5. SÉCURITÉ PUBLIC (Y MIN 0,4) : même un motif qui tourne, à 200 %, en FOLIE au drop, ne descend jamais
            //    sous la borne (centre - rayon du motif), et aucune inclinaison 3D haut / bas
            float worstLow = 1.0f;
            int tilt3d = 0;
            {
                Engine e;
                k.fixtures[0].tiltMin = 0.4f;
                k.laser.figure = -4;
                k.laser.size = 200;
                play (e, k, in, 3.0, 140.0 / 60.0, 200.0, [&] (const auto&, const auto&, double) {});
                ++in.dropCount;
                play (e, k, in, 16.0, 140.0 / 60.0, 203.0, [&] (const auto& u, const auto&, double)
                {
                    if (u[99] == 0)
                        return;
                    const int pat = juce::jlimit (0, 127, ((int) u[100] / 32) * 16 + (int) u[101] / 16);
                    const float size = 1.0f - (float) u[107] / 63.0f;
                    const float low = (float) u[106] / 127.0f - laserSafetyRadius * size * (float) laserMotifExtent[(size_t) pat];
                    worstLow = std::min (worstLow, low);
                    tilt3d = std::max (tilt3d, (int) u[104]);
                });
                k.fixtures[0].tiltMin = 0.0f;
            }
            const bool safe = worstLow >= 0.4f - 0.03f && tilt3d == 0;

            // 4. Sauvegarde : choré et taille
            k.laser.figure = -3;
            k.laser.size = 140;
            const auto kb = Rig::fromTree (k.toTree());
            const bool saved = kb.laser.figure == -3 && kb.laser.size == 140;
            k.laser = {};
            check (sizes && counter && grooveOk && crazyOk && saved && safe,
                   "chores laser : tailles egalisees (ping-pong " + juce::String (maxPing) + " / essuie-glace " + juce::String (maxWiper)
                       + ", X " + juce::String (xLo) + "-" + juce::String (xHi) + "), compteur " + juce::String ((int) digits.size())
                       + " chiffres, drop GROOVE " + juce::String (gChanges) + " changements (taille " + juce::String (gLo) + "-" + juce::String (gHi)
                       + "), FOLIE " + juce::String (cChanges) + " changements, glitch " + juce::String ((int) cGlitch) + ", "
                       + juce::String ((int) cColours.size()) + " couleurs ; securite Y MIN 0.4 : bas du motif " + juce::String (worstLow, 2)
                       + ", 3D HB " + juce::String (tilt3d) + " ; sauvegarde " + juce::String ((int) saved));
        }

        // Éditeurs FIGURES / CHORÉS (16/12) : figure perso (motif + gestes), choré perso par moment, aperçu sur le laser,
        // sauvegarde, suppression ; lyres SHEHDS Bee Eye 6x15W (profils 15 et 10 canaux)
        {
            // KUB à l'adresse 100 : u[99] = CH1 ... u[114] = CH16
            Rig k;
            k.fixtures.push_back ({ "KUB", "LASER BOOMTONE KUB 1500 RGB 16 CH", 100 });
            k.style = Style::pulse;
            in.look = 0;
            in.blackout = in.strobe = in.laserKill = in.aimAll = false;
            in.groupFlash = 0;
            in.breakNow = false;
            auto figureNumber = [] (const char* name)
            {
                for (int f = 0; f < numLaserFigures; ++f)
                    if (juce::String (juce::CharPointer_UTF8 (laserFigures[f].name)) == juce::String (juce::CharPointer_UTF8 (name)))
                        return f + 1;
                return 0;
            };
            // 1. « HEXAGONE QUI COGNE » : hexagone (F3 M4 : CH2 80, CH3 56), grossit fort sur le kick, tourne (1 tour / 4 temps), rouge (CH12 20)
            CustomFigure hex;
            hex.id = 7;
            hex.name = "HEXAGONE QUI COGNE";
            hex.motif = fig::m (3, 4);
            hex.gestures[gestureSize] = { Gesture::musicMode, 100.0f, 2, Gesture::kickTrigger, true, false };
            hex.gestures[gestureRotate] = { Gesture::movingMode, 0.0f, 2, Gesture::kickTrigger, false, false };
            hex.gestures[gestureColour].value = 2.0f; // ROUGE
            k.laserFigures.push_back (hex);
            k.laser.figure = LaserLook::customFigureBase + hex.id;
            bool hexOk = true;
            std::set<int> angles;
            int sizeLo = 255, sizeHi = 0;
            {
                Engine e;
                play (e, k, in, 4.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double t)
                {
                    if (t < 10.5)
                        return;
                    hexOk = hexOk && u[99] == 60 && u[100] == 80 && u[101] == 56 && u[110] == 20 && e.laserFigureShown() == LaserLook::customFigureBase + 7;
                    angles.insert (u[102]);
                    sizeLo = std::min (sizeLo, (int) u[107]);
                    sizeHi = std::max (sizeHi, (int) u[107]);
                });
            }
            hexOk = hexOk && angles.size() >= 60 && sizeHi - sizeLo >= 5 && sizeHi <= 63;

            // 2. Va-et-vient X (1 temps) ; SÉCURITÉ Y MIN 0,4 : Y en mouvement jamais sous la borne, bascule haut / bas coupée
            CustomFigure moving = hex;
            moving.id = 8;
            moving.name = "BALAIE";
            moving.gestures[gestureX] = { Gesture::movingMode, 0.5f, 4, 0, false, false };
            moving.gestures[gestureY] = { Gesture::movingMode, 0.3f, 3, 0, false, false };
            moving.gestures[gestureTiltUD] = { Gesture::fixedMode, 0.8f, 2, 0, false, false };
            k.laserFigures.push_back (moving);
            k.laser.figure = LaserLook::customFigureBase + 8;
            k.fixtures[0].tiltMin = 0.4f;
            int xLo = 255, xHi = 0, yLo = 255, tiltUD = 0;
            {
                Engine e;
                play (e, k, in, 4.0, 140.0 / 60.0, 20.0, [&] (const auto& u, const auto&, double)
                {
                    xLo = std::min (xLo, (int) u[105]);
                    xHi = std::max (xHi, (int) u[105]);
                    yLo = std::min (yLo, (int) u[106]);
                    tiltUD = std::max (tiltUD, (int) u[104]);
                });
            }
            k.fixtures[0].tiltMin = 0.0f;
            const bool moveOk = xHi - xLo >= 60 && yLo >= 50 && tiltUD == 0;

            // 3. Choré perso : GROOVE = PING-PONG + HEXAGONE toutes les 4 temps, en VERT (CH12 36) ; DROP = HEXAGONE, d'un cran
            //    par kick ; BREAK = rien (laser éteint)
            CustomChore ch;
            ch.id = 3;
            ch.name = "MA CHORE";
            const int ping = figureNumber ("PING-PONG");
            ch.moments[caseGroove].figures = { ping, LaserLook::customFigureBase + 7 };
            ch.moments[caseGroove].every = 4;
            ch.moments[caseGroove].colour = 4; // VERT
            ch.moments[caseDrop].figures = { LaserLook::customFigureBase + 7 };
            ch.moments[caseDrop].kick = ChoreMoment::kickTurn;
            ch.moments[caseCalm].figures = { figureNumber ("RIDEAU") };
            k.laserChores.push_back (ch);
            k.laser.figure = -(LaserLook::customChoreBase + 3);
            k.laser.fun = LaserLook::funNever;
            std::set<int> grooveFigs, dropAngles;
            bool grooveOk = true, dropOk = true, breakOff = true;
            {
                Engine e;
                in.dropCount = 0;
                play (e, k, in, 20.0, 140.0 / 60.0, 100.0, [&] (const auto& u, const auto&, double t)
                {
                    if (t < 100.5)
                        return;
                    grooveOk = grooveOk && u[99] == 60 && u[110] == 36 && e.laserMoment() == momentGroove;
                    grooveFigs.insert (e.laserFigureShown());
                });
                ++in.dropCount;
                play (e, k, in, 8.0, 140.0 / 60.0, 121.0, [&] (const auto& u, const auto&, double t)
                {
                    if (t < 121.2)
                        return;
                    dropOk = dropOk && e.laserMoment() == momentDrop && e.laserFigureShown() == LaserLook::customFigureBase + 7 && u[102] % 16 == 0;
                    dropAngles.insert (u[102]);
                });
                play (e, k, in, 6.0, 0.0, 130.0, [&] (const auto& u, const auto&, double t)
                {
                    if (t > 133.0 && t < 135.0) // break sans roulements : CALME (la MONTÉE vient après 16 temps)
                        breakOff = breakOff && u[99] == 0 && e.laserMoment() == momentCalm;
                });
            }
            grooveOk = grooveOk && grooveFigs == std::set<int> { ping - 1, LaserLook::customFigureBase + 7 };
            dropOk = dropOk && dropAngles.size() >= 4;

            // 4. Aperçu : laser ÉTEINT dans le réglage et LASERS coupé, sans musique ; la figure joue quand même, grossit sur les
            //    kicks que Prism joue ; TESTER SUR UN DROP (thème GLACE) : arc-en-ciel (150) après 4 temps ; fin : éteint
            k.laser = {};
            k.laser.pattern = LaserLook::offPattern;
            k.laser.theme = 1; // GLACE
            k.lasers = false;
            CustomFigure themed = hex;
            themed.gestures[gestureColour].value = 0.0f; // THÈME DU LOOK
            bool previewOn = true, previewSize = false, beforeDrop = true, rainbow = false, offAfter = true, blackoutOff = true;
            {
                Engine e;
                e.preview.kind = Engine::LaserPreview::figureKind;
                e.preview.figure = themed;
                int lo = 255, hi = 0;
                play (e, k, in, 4.0, 0.0, 300.0, [&] (const auto& u, const auto&, double t)
                {
                    if (t < 300.5)
                        return;
                    previewOn = previewOn && u[99] == 60 && u[100] == 80 && u[101] == 56;
                    lo = std::min (lo, (int) u[107]);
                    hi = std::max (hi, (int) u[107]);
                });
                previewSize = hi - lo >= 5;
                ++e.preview.dropTest;
                const double testAt = 304.0;
                play (e, k, in, 6.0, 0.0, testAt, [&] (const auto& u, const auto&, double t)
                {
                    const double beats = (t - testAt) * 140.0 / 60.0;
                    if (beats < 3.0)
                        beforeDrop = beforeDrop && u[110] != 150;
                    if (beats > 5.5 && beats < 10.0)
                        rainbow = rainbow || u[110] == 150;
                });
                in.blackout = true;
                play (e, k, in, 1.0, 0.0, 311.0, [&] (const auto& u, const auto&, double) { blackoutOff = blackoutOff && u[99] == 0; });
                in.blackout = false;
                e.preview = {};
                play (e, k, in, 2.0, 0.0, 312.0, [&] (const auto& u, const auto&, double) { offAfter = offAfter && u[99] == 0; });
            }
            const bool previewOk = previewOn && previewSize && beforeDrop && rainbow && offAfter && blackoutOff;

            // 5. Sauvegarde (figures, choré, look qui joue une figure perso) ; suppression : les looks et la choré la perdent
            k.laser.figure = -(LaserLook::customChoreBase + 3);
            k.lookLaser[1].own = true;
            k.lookLaser[1].figure = LaserLook::customFigureBase + 7;
            const auto back = Rig::fromTree (k.toTree());
            const bool saved = back.laserFigures.size() == 2 && back.laserFigures[0] == k.laserFigures[0] && back.laserFigures[1] == k.laserFigures[1]
                               && back.laserChores.size() == 1 && back.laserChores[0] == k.laserChores[0]
                               && back.laser.figure == k.laser.figure && back.lookLaser[1].figure == k.lookLaser[1].figure
                               && back.toTree().isEquivalentTo (k.toTree());
            juce::ValueTree file ("PRISMFIGURES");
            file.appendChild (figureToTree (hex), nullptr);
            CustomFigure imported;
            const bool exported = figureFromTree (juce::ValueTree::fromXml (*file.createXml()).getChild (0), imported) && imported == hex;
            k.forgetFigure (7);
            const bool forgotFig = k.findFigure (7) == nullptr && k.lookLaser[1].figure == -1
                                   && k.laserChores[0].moments[caseGroove].figures == std::vector<int> { ping }
                                   && k.laserChores[0].moments[caseDrop].figures.empty();
            k.forgetChore (3);
            const bool forgotChore = k.laserChores.empty() && k.laser.figure == -1;
            check (hexOk && moveOk && grooveOk && dropOk && breakOff && previewOk && saved && exported && forgotFig && forgotChore,
                   "laser FIGURES / CHOREES perso : hexagone (" + juce::String ((int) angles.size()) + " angles, taille " + juce::String (sizeLo) + "-"
                       + juce::String (sizeHi) + "), va-et-vient X " + juce::String (xLo) + "-" + juce::String (xHi) + ", Y >= " + juce::String (yLo)
                       + " (SECURITE), choree : groove " + juce::String ((int) grooveFigs.size()) + " figures en vert, drop "
                       + juce::String ((int) dropAngles.size()) + " crans, break eteint, apercu sans musique / drop / blackout, sauvegarde, "
                         "export, suppression ["
                       + juce::String ((int) hexOk) + juce::String ((int) moveOk) + juce::String ((int) grooveOk) + juce::String ((int) dropOk)
                       + juce::String ((int) breakOff) + juce::String ((int) previewOk) + juce::String ((int) saved) + juce::String ((int) exported)
                       + juce::String ((int) forgotFig) + juce::String ((int) forgotChore) + "]");
        }
        {
            // Lyres SHEHDS Bee Eye 6x15W : 15 CH à l'adresse 41 (u[40]..u[54]), 10 CH à 61 (u[60]..u[69])
            Rig s;
            s.fixtures.push_back ({ "LYRE 1", "LYRE SHEHDS BEE EYE 6X15W 15 CH", 41 });
            s.fixtures.push_back ({ "LYRE 2", "LYRE SHEHDS BEE EYE 6X15W 10 CH", 61 });
            s.style = Style::pulse;
            s.movement = 1.0f;
            s.motion.move = Move::circle;
            in.look = 0;
            in.blackout = in.strobe = false;
            const auto* p15 = s.findProfile ("LYRE SHEHDS BEE EYE 6X15W 15 CH");
            const auto* p10 = s.findProfile ("LYRE SHEHDS BEE EYE 6X15W 10 CH");
            bool profiles = p15 != nullptr && p10 != nullptr && p15->channels.size() == 15 && p10->channels.size() == 10
                            && p15->kind == Kind::movingHead;
            Channel parsed;
            profiles = profiles && parseChannel ("ROTATION FAISCEAUX 190-128", parsed) && parsed.role == Role::beamRotate && parsed.lo == 128
                       && parsed.hi == 190 && parsed.reversed && channelText (p15->channels[5]) == "ROTATION FAISCEAUX 190-128";
            int dimLo = 255, dimHi = 0, panLo = 255, panHi = 0, rotGroove = -1;
            bool quiet = true;
            {
                Engine e;
                play (e, s, in, 4.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double)
                {
                    dimLo = std::min (dimLo, (int) u[46]);
                    dimHi = std::max (dimHi, (int) u[46]);
                    panLo = std::min (panLo, (int) u[60]);
                    panHi = std::max (panHi, (int) u[60]);
                    rotGroove = u[45];
                    quiet = quiet && u[47] == 0 && u[52] == 0 && u[53] == 0 && u[54] == 0 && u[69] == 0 && u[64] == 0;
                });
            }
            // Drop avec FLASH SAFE coupé : strobe de la lyre (CH8 = 30), faisceaux qui tournent vite (CH6 près de 128) ; CALME : arrêt
            int strobeVal = 0, rotDrop = 0, rotCalm = -1;
            {
                Engine e;
                in.flashSafe = false;
                play (e, s, in, 1.0, 140.0 / 60.0, 29.0, [&] (const auto&, const auto&, double) {});
                ++in.dropCount;
                play (e, s, in, 1.0, 140.0 / 60.0, 30.0, [&] (const auto& u, const auto&, double)
                {
                    strobeVal = std::max (strobeVal, (int) u[47]);
                    rotDrop = u[45];
                });
                in.flashSafe = true;
                s.style = Style::calm;
                play (e, s, in, 2.0, 0.0, 40.0, [&] (const auto& u, const auto&, double) { rotCalm = u[45]; });
            }
            check (profiles && dimHi - dimLo > 100 && panHi - panLo > 20 && quiet && rotGroove >= 170 && rotGroove <= 190 && strobeVal == 30
                       && rotDrop >= 128 && rotDrop <= 140 && rotCalm == 0,
                   "lyres SHEHDS Bee Eye 15 / 10 CH : dimmer " + juce::String (dimLo) + "-" + juce::String (dimHi) + ", pan " + juce::String (panLo)
                       + "-" + juce::String (panHi) + ", rotation des faisceaux groove " + juce::String (rotGroove) + " / drop "
                       + juce::String (rotDrop) + " / calme " + juce::String (rotCalm) + ", strobe " + juce::String (strobeVal)
                       + ", macros et RESET a 0");
        }
        {
            // Derby lightmaXX Triple Derby HP 4 CH à l'adresse 81 (u[80] couleurs, u[81] rotation, u[82] strobe, u[83] dimmer)
            Rig s;
            s.fixtures.push_back ({ "DERBY", "DERBY LIGHTMAXX TRIPLE HP RGBAW 4 CH", 81 });
            s.style = Style::pulse;
            in.look = 0;
            in.blackout = in.strobe = false;
            const auto* p = s.findProfile ("DERBY LIGHTMAXX TRIPLE HP RGBAW 4 CH");
            bool profileOk = p != nullptr && p->channels.size() == 4 && p->kind == Kind::other
                             && channelText (p->channels[0]) == "ROUE COULEURS 0-255 /30"
                             && channelText (p->channels[1]) == "ROTATION FAISCEAUX 1-200" && channelText (p->channels[2]) == "STROBE 1-255"
                             && channelText (p->channels[3]) == "DIMMER";
            for (const char* line : { "ROUE COULEURS 0-255 /30", "ROTATION FAISCEAUX 1-200", "STROBE 1-255", "DIMMER" })
            {
                Channel c;
                profileOk = profileOk && parseChannel (line, c) && channelText (c) == line;
            }
            std::set<int> colours;
            int dimLo = 255, dimHi = 0, rotGroove = -1, strobeGroove = 0;
            {
                Engine e;
                in.flashSafe = false;
                play (e, s, in, 16.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double)
                {
                    colours.insert ((int) u[80]);
                    dimLo = std::min (dimLo, (int) u[83]);
                    dimHi = std::max (dimHi, (int) u[83]);
                    rotGroove = u[81];
                    strobeGroove = std::max (strobeGroove, (int) u[82]);
                });
            }
            // Drop : strobe (FLASH SAFE coupé), rotation rapide ; FLASH SAFE : jamais de strobe ; SANS FLASHS : rotation lente,
            // pas de strobe ; CALME : rotation arrêtée ; BLACKOUT : tout à 0 sauf la couleur
            int strobeDrop = 0, rotDrop = 0, strobeSafe = 0, strobeNoFlash = 0, rotNoFlash = 0, rotCalm = -1, dimBlack = -1, rotBlack = -1;
            const auto drop = [&] (bool safe, int reaction, int& strobeOut, int& rotOut)
            {
                Engine e;
                in.flashSafe = safe;
                s.fixtures[0].reaction = (uint8_t) reaction;
                play (e, s, in, 1.0, 140.0 / 60.0, 29.0, [&] (const auto&, const auto&, double) {});
                ++in.dropCount;
                play (e, s, in, 1.0, 140.0 / 60.0, 30.0, [&] (const auto& u, const auto&, double)
                {
                    strobeOut = std::max (strobeOut, (int) u[82]);
                    rotOut = std::max (rotOut, (int) u[81]);
                });
            };
            int rotSafe = 0;
            drop (false, reactAll, strobeDrop, rotDrop);
            drop (true, reactAll, strobeSafe, rotSafe);
            drop (false, reactNoFlash, strobeNoFlash, rotNoFlash);
            s.fixtures[0].reaction = reactAll;
            in.flashSafe = true;
            {
                Engine e;
                s.style = Style::calm;
                play (e, s, in, 2.0, 0.0, 40.0, [&] (const auto& u, const auto&, double) { rotCalm = u[81]; });
                s.style = Style::pulse;
                in.blackout = true;
                play (e, s, in, 1.0, 140.0 / 60.0, 41.0, [&] (const auto& u, const auto&, double)
                {
                    dimBlack = u[83];
                    rotBlack = u[81];
                });
                in.blackout = false;
            }
            check (profileOk && (int) colours.size() >= 2 && dimHi - dimLo > 100 && rotGroove >= 30 && rotGroove <= 60 && strobeGroove == 0
                       && strobeDrop >= 150 && rotDrop >= 150 && rotDrop <= 200 && strobeSafe == 0 && strobeNoFlash == 0
                       && rotNoFlash > 0 && rotNoFlash <= 60 && rotCalm == 0 && dimBlack == 0 && rotBlack == 0,
                   "derby lightmaXX Triple HP 4 CH : " + juce::String ((int) colours.size()) + " couleurs, dimmer " + juce::String (dimLo) + "-"
                       + juce::String (dimHi) + ", rotation groove " + juce::String (rotGroove) + " / drop " + juce::String (rotDrop)
                       + " / sans flashs " + juce::String (rotNoFlash) + " / calme " + juce::String (rotCalm) + ", strobe drop "
                       + juce::String (strobeDrop) + " / FLASH SAFE " + juce::String (strobeSafe) + " / sans flashs "
                       + juce::String (strobeNoFlash) + ", blackout " + juce::String (dimBlack) + "/" + juce::String (rotBlack));
        }

        {
            // RÉACTION par appareil : PAR 1 (1) suit tout, PAR 2 (4) SANS FLASHS, LYRE 15 CH (41) AMBIANCE SEULE,
            // LYRE 10 CH (61) SANS FLASHS : lumière stable, pas de strobe (ni au drop ni au pad), la lyre AMBIANCE ne bouge pas
            Rig s;
            s.fixtures.push_back ({ "PAR 1", "PAR LED RGB 3 CH", 1 });
            s.fixtures.push_back ({ "PAR 2", "PAR LED RGB 3 CH", 4 });
            s.fixtures.push_back ({ "LYRE 1", "LYRE SHEHDS BEE EYE 6X15W 15 CH", 41 });
            s.fixtures.push_back ({ "LYRE 2", "LYRE SHEHDS BEE EYE 6X15W 10 CH", 61 });
            s.fixtures[1].reaction = reactNoFlash;
            s.fixtures[2].reaction = reactAmbient;
            s.fixtures[3].reaction = reactNoFlash;
            s.style = Style::pulse;
            s.movement = 1.0f;
            s.motion.move = Move::circle;
            in.look = 0;
            in.blackout = in.strobe = false;
            in.flashSafe = false;
            const auto sum = [] (const std::array<uint8_t, 512>& u, int a) { return (int) u[(size_t) a] + u[(size_t) a + 1] + u[(size_t) a + 2]; };
            int jump1 = 0, jump2 = 0, prev1 = -1, prev2 = -1, pan1Lo = 255, pan1Hi = 0, pan2Lo = 255, pan2Hi = 0, strobes = 0, rot = 0, lit2 = 0;
            int dim3Lo = 255, dim3Hi = 0;
            const auto watch = [&] (const std::array<uint8_t, 512>& u, bool measure)
            {
                const int a = sum (u, 0), b = sum (u, 3);
                if (measure && prev1 >= 0)
                {
                    jump1 = std::max (jump1, std::abs (a - prev1));
                    jump2 = std::max (jump2, std::abs (b - prev2));
                }
                prev1 = a;
                prev2 = b;
                if (! measure)
                    return;
                lit2 = std::max (lit2, b);
                pan1Lo = std::min (pan1Lo, (int) u[40]);
                pan1Hi = std::max (pan1Hi, (int) u[40]);
                pan2Lo = std::min (pan2Lo, (int) u[60]);
                pan2Hi = std::max (pan2Hi, (int) u[60]);
                dim3Lo = std::min (dim3Lo, (int) u[63]);
                dim3Hi = std::max (dim3Hi, (int) u[63]);
                strobes = std::max ({ strobes, (int) u[47], (int) u[64] });
                rot = std::max (rot, (int) u[45]);
            };
            {
                Engine e;
                play (e, s, in, 3.0, 140.0 / 60.0, 10.0, [&] (const auto& u, const auto&, double) { watch (u, false); });
                play (e, s, in, 4.0, 140.0 / 60.0, 13.0, [&] (const auto& u, const auto&, double) { watch (u, true); });
                ++in.dropCount; // drop : strobe des autres, pas des appareils calmes
                play (e, s, in, 2.0, 140.0 / 60.0, 17.0, [&] (const auto& u, const auto&, double) { watch (u, true); });
                in.strobe = true; // pad STROBE tenu
                play (e, s, in, 1.0, 140.0 / 60.0, 19.0, [&] (const auto& u, const auto&, double) { watch (u, true); });
                in.strobe = false;
            }
            in.flashSafe = true;
            const Rig back = Rig::fromTree (s.toTree());
            const bool saved = back.fixtures.size() == 4 && back.fixtures[0].reaction == reactAll && back.fixtures[1].reaction == reactNoFlash
                               && back.fixtures[2].reaction == reactAmbient;
            const bool oldFormat = ! s.toTree().getChildWithName ("FIXTURE").hasProperty ("reaction"); // SUIT TOUT : rien d'écrit
            check (jump1 > 150 && jump2 <= 12 && lit2 > 60 && pan1Hi == pan1Lo && pan2Hi - pan2Lo > 20 && strobes == 0 && rot == 0
                       && dim3Hi - dim3Lo <= 40 && saved && oldFormat,
                   "REACTION par appareil : PAR qui suit tout saute de " + juce::String (jump1) + ", PAR SANS FLASHS de " + juce::String (jump2)
                       + " max (allume " + juce::String (lit2) + "), lyre AMBIANCE pan " + juce::String (pan1Lo) + "-" + juce::String (pan1Hi)
                       + " rotation " + juce::String (rot) + ", lyre SANS FLASHS pan " + juce::String (pan2Lo) + "-" + juce::String (pan2Hi)
                       + " dimmer " + juce::String (dim3Lo) + "-" + juce::String (dim3Hi) + ", strobe " + juce::String (strobes)
                       + (oldFormat ? "" : " (ecrit pour SUIT TOUT)"));
        }

        // Scène LASERS : la FIGURE fait partie des looks
        check (PrismAudioProcessor::lookIndex ("laserfig") >= 0, "FIGURE de la scene LASERS memorisee dans les looks");

        // --- Lumières, 2e série : sécurité public, programmes du laser, fondus, cibles, groupes, à la main, import ---
        {
            // Banc : PAR 1 (7 CH, adresse 1) groupe GAUCHE, PAR 2 (3 CH, 8) groupe DROITE, LYRE 1 (20), LYRE 2 (31), KUB (50)
            Rig m;
            m.fixtures.push_back ({ "PAR 1", "PAR LED RGB 7 CH", 1 });
            m.fixtures.push_back ({ "PAR 2", "PAR LED RGB 3 CH", 8 });
            m.fixtures.push_back ({ "LYRE 1", "LYRE SPOT 11 CH", 20 });
            m.fixtures.push_back ({ "LYRE 2", "LYRE SPOT 11 CH", 31 });
            m.fixtures.push_back ({ "KUB", "LASER BOOMTONE KUB 1500 RGB 12 CH", 50 });
            m.fixtures[0].group = 1;
            m.fixtures[1].group = 2;
            m.style = Style::pulse;
            m.movement = 1.0f;
            m.motion.move = Move::tiltWave;
            in.look = 0;
            in.blackout = in.strobe = false;
            in.transition = 0;

            // 1. SÉCURITÉ PUBLIC : tilt de la LYRE 1 entre 40 et 60 %, même en VAGUE ample, même en VISER sur une cible plus basse ;
            //    position haut / bas du laser bornée aussi
            m.fixtures[2].tiltMin = 0.4f;
            m.fixtures[2].tiltMax = 0.6f;
            m.fixtures[2].aimTilt[1] = 0.05f;
            m.fixtures[4].tiltMin = 0.45f;
            m.fixtures[4].tiltMax = 0.55f;
            {
                Engine e;
                float tMin = 1.0f, tMax = 0.0f, t2Min = 1.0f;
                int yMin = 255, yMax = 0;
                play (e, m, in, 6.0, 140.0 / 60.0, 400.0, [&] (const auto& u, const auto& views, double)
                {
                    tMin = std::min (tMin, views[2].tilt);
                    tMax = std::max (tMax, views[2].tilt);
                    t2Min = std::min (t2Min, views[3].tilt);
                    if (u[49] == 60)
                    {
                        yMin = std::min (yMin, (int) u[56]);
                        yMax = std::max (yMax, (int) u[56]);
                    }
                });
                e.testFixture = 2;
                e.testAim = true;
                e.testTarget = 1;
                float aimed = 0.0f;
                play (e, m, in, 0.5, 140.0 / 60.0, 410.0, [&] (const auto&, const auto& views, double) { aimed = views[2].tilt; });
                const int y0 = juce::roundToInt (0.45f * 127.0f), y1 = juce::roundToInt (0.55f * 127.0f);
                check (tMin >= 0.4f - 1e-4f && tMax <= 0.6f + 1e-4f && t2Min < 0.3f && std::abs (aimed - 0.4f) < 1e-4f && yMin >= y0 && yMax <= y1,
                       "SECURITE PUBLIC : tilt " + juce::String (tMin, 2) + "-" + juce::String (tMax, 2) + " (autre lyre libre jusqu'a "
                           + juce::String (t2Min, 2) + "), VISER borne, laser Y " + juce::String (yMin) + "-" + juce::String (yMax));
            }
            m.fixtures[2].tiltMin = m.fixtures[4].tiltMin = 0.0f;
            m.fixtures[2].tiltMax = m.fixtures[4].tiltMax = 1.0f;

            // 2. Programmes du laser : AUTO (105) et SON (190) du KUB, Prism ne pilote plus les autres canaux ;
            //    laser sans valeur AUTO= : reste piloté par Prism ; laser coupé à la main : CH1 à 0
            {
                Rig r = m;
                r.lookLaser[1].own = true;
                r.lookLaser[1].pattern = 3;
                r.lookLaser[1].program = LaserLook::autoProgram;
                r.lookLaser[2] = r.lookLaser[1];
                r.lookLaser[2].program = LaserLook::soundProgram;
                Engine e;
                bool autoOk = true, soundOk = true, killOk = true;
                in.look = 2;
                play (e, r, in, 1.0, 140.0 / 60.0, 420.0, [&] (const auto& u, const auto&, double)
                {
                    autoOk = autoOk && u[49] == 105 && u[50] == 0 && u[55] == 0 && u[56] == 0 && u[60] == 0;
                });
                in.look = 3;
                play (e, r, in, 1.0, 140.0 / 60.0, 422.0, [&] (const auto& u, const auto&, double) { soundOk = soundOk && u[49] == 190; });
                in.laserKill = true;
                play (e, r, in, 1.0, 140.0 / 60.0, 424.0, [&] (const auto& u, const auto&, double) { killOk = killOk && u[49] == 0; });
                in.laserKill = false;
                // Laser générique (pas de AUTO=) : le programme AUTO est ignoré, Prism garde la main
                Rig g = r;
                g.fixtures[4].profile = "LASER DMX 7 CH";
                in.look = 2;
                bool genericOk = true;
                Engine e2;
                play (e2, g, in, 1.0, 140.0 / 60.0, 426.0, [&] (const auto& u, const auto&, double) { genericOk = genericOk && u[49] == 200 && u[50] == 2 * 16 + 8; });
                in.look = 0;
                const auto back = Rig::fromTree (r.toTree());
                check (autoOk && soundOk && killOk && genericOk && back.lookLaser[2].program == LaserLook::soundProgram,
                       "laser : programme AUTO (105) et SON (190) du KUB, laser generique pilote par Prism, coupe a la main, sauvegarde");
            }

            // 3. Fondu entre looks : LOOK 1 (lyre sur la BOULE, pan 90 %) -> LOOK 2 (lyre libre au centre) ;
            //    FONDU MESURE : à mi-mesure la lyre est à mi-chemin ; COUPE : tout de suite ; drop : coupe nette
            {
                Rig r = m;
                r.motion.move = Move::fixed;
                r.fixtures[2].panCentre = 0.5f;
                r.fixtures[2].aimPan[0] = 0.9f;
                r.fixtures[2].look[0].role = roleAim;
                const double bar = 4.0 * 60.0 / 140.0;
                auto runFade = [&] (int transition, bool withDrop)
                {
                    Engine e;
                    in.transition = transition;
                    in.look = 1;
                    play (e, r, in, 1.0, 140.0 / 60.0, 430.0, [] (const auto&, const auto&, double) {});
                    in.look = 2;
                    if (withDrop)
                        ++in.dropCount;
                    float firstPan = -1.0f, midPan = -1.0f, lastPan = -1.0f;
                    int frame = 0;
                    const int mid = (int) std::round (bar * 0.5 * 40.0);
                    play (e, r, in, bar + 0.2, 140.0 / 60.0, 431.0, [&] (const auto&, const auto& views, double)
                    {
                        if (frame == 0)
                            firstPan = views[2].pan;
                        if (frame == mid)
                            midPan = views[2].pan;
                        lastPan = views[2].pan;
                        ++frame;
                    });
                    in.look = 0;
                    return std::array<float, 3> { firstPan, midPan, lastPan };
                };
                const auto fade = runFade (2, false), cut = runFade (0, false), drop = runFade (2, true);
                check (fade[0] > 0.85f && std::abs (fade[1] - 0.7f) < 0.03f && std::abs (fade[2] - 0.5f) < 1e-3f && std::abs (cut[0] - 0.5f) < 1e-3f
                           && std::abs (drop[0] - 0.5f) < 1e-3f,
                       "fondu des lumieres : FONDU MESURE " + juce::String (fade[0], 2) + " -> " + juce::String (fade[1], 2) + " -> "
                           + juce::String (fade[2], 2) + ", COUPE et drop : coupe nette");
                in.transition = 0;
            }

            // 4-5. Cibles nommées, couleur et niveau : LYRE 1 en ROUGE à 50 % sur PISTE ; TOUR DES CIBLES (BOULE, PISTE) : une par mesure
            {
                Rig r = m;
                r.fixtures[2].aimPan[0] = 0.2f;
                r.fixtures[2].aimPan[2] = 0.8f;
                r.fixtures[2].aimsSet = 0b0101;
                auto& lp = r.fixtures[2].look[3];
                lp.role = roleAim;
                lp.target = 2;
                lp.colour = 4; // ROUGE
                lp.level = 50;
                r.fixtures[2].look[4].role = roleTour;
                Engine e;
                in.look = 4;
                bool aimOk = true;
                play (e, r, in, 1.0, 140.0 / 60.0, 440.0, [&] (const auto& u, const auto& views, double)
                {
                    // dimmer 50 % (canal 6), roue sur une couleur (pas le blanc), pan sur PISTE
                    aimOk = aimOk && std::abs (views[2].pan - 0.8f) < 1e-3f && std::abs ((int) u[24] - 128) <= 1 && u[26] != 4
                            && views[2].colour.getRed() > 200 && views[2].colour.getGreen() < 60;
                });
                in.look = 5;
                std::set<int> pans;
                play (e, r, in, 4.0 * 4.0 * 60.0 / 140.0, 140.0 / 60.0, 450.0, [&] (const auto&, const auto& views, double)
                {
                    pans.insert (juce::roundToInt (views[2].pan * 100.0f));
                });
                in.look = 0;
                check (aimOk && pans == std::set<int> { 20, 80 }, "cibles : PISTE en ROUGE a 50 %, TOUR DES CIBLES BOULE / PISTE ("
                                                                 + juce::String ((int) pans.size()) + " positions)");
            }

            // 7. Groupes : GAUCHE-DROITE alterne PAR 1 (GAUCHE) et PAR 2 (DROITE) à chaque temps ; flash DROITE à la main ;
            //    toutes les lyres sur la BOULE à la main
            {
                Rig r = m;
                r.style = Style::leftRight;
                r.fixtures[2].aimPan[0] = 0.15f;
                r.fixtures[3].aimPan[0] = 0.85f;
                Engine e;
                int leftWins = 0, rightWins = 0, frames = 0;
                play (e, r, in, 4.0 * 60.0 / 140.0 * 4.0, 140.0 / 60.0, 460.0, [&] (const auto&, const auto& views, double)
                {
                    leftWins += views[0].level > views[1].level + 0.2f ? 1 : 0;
                    rightWins += views[1].level > views[0].level + 0.2f ? 1 : 0;
                    ++frames;
                });
                in.groupFlash = 2;
                bool flashOk = true;
                play (e, r, in, 0.5, 140.0 / 60.0, 470.0, [&] (const auto& u, const auto& views, double)
                {
                    flashOk = flashOk && u[7] == 255 && u[8] == 255 && u[9] == 255 && views[1].level > 0.99f;
                });
                in.groupFlash = 0;
                in.aimAll = true;
                bool aimAllOk = true;
                play (e, r, in, 0.5, 140.0 / 60.0, 471.0, [&] (const auto& u, const auto& views, double)
                {
                    aimAllOk = aimAllOk && std::abs (views[2].pan - 0.15f) < 1e-3f && std::abs (views[3].pan - 0.85f) < 1e-3f && u[24] == 255 && u[35] == 255;
                });
                in.aimAll = false;
                const auto back = Rig::fromTree (r.toTree());
                check (leftWins > frames / 3 && rightWins > frames / 3 && flashOk && aimAllOk && back.fixtures[1].group == 2 && back.style == Style::leftRight,
                       "groupes : GAUCHE-DROITE (" + juce::String (leftWins) + " / " + juce::String (rightWins) + " trames), flash DROITE, "
                           "lyres sur la BOULE a la main, sauvegarde");
            }

            // Sauvegarde complète de la 2e série
            {
                Rig r = m;
                r.fixtures[2].look[7] = { (uint8_t) roleTour, 3, 9, 35 };
                r.fixtures[2].aimsSet = 0b1010;
                r.fixtures[2].aimPan[3] = 0.123f;
                r.fixtures[3].tiltMin = 0.25f;
                r.fixtures[3].tiltMax = 0.75f;
                const auto back = Rig::fromTree (r.toTree());
                check (back.fixtures[2].look == r.fixtures[2].look && back.fixtures[2].aimsSet == 0b1010 && std::abs (back.fixtures[2].aimPan[3] - 0.123f) < 1e-3f
                           && std::abs (back.fixtures[3].tiltMin - 0.25f) < 1e-4f && std::abs (back.fixtures[3].tiltMax - 0.75f) < 1e-4f
                           && back.toTree().isEquivalentTo (r.toTree()),
                       "lumieres : cibles, roles par look, groupes et securite sauvegardes");
            }

            // Pads à la main (MIDI / Launchpad / téléphone passent par les mêmes actions)
            {
                PrismAudioProcessor proc;
                proc.runAction (PrismAudioProcessor::midiAimAll, true);
                const bool aimOn = proc.lightsAimAll();
                proc.runAction (PrismAudioProcessor::midiAimAll, false);
                proc.runAction (PrismAudioProcessor::midiLaserKill, true);
                const bool killed = proc.lightsLaserKill.load();
                proc.runAction (PrismAudioProcessor::midiLaserKill, true);
                proc.runAction (PrismAudioProcessor::midiFlashGroup1 + 1, true);
                const int mask = proc.lightsGroupFlash();
                proc.runAction (PrismAudioProcessor::midiFlashGroup1 + 1, false);
                proc.flashGroupFromRemote (1, true);
                const int remote = proc.lightsGroupFlash();
                proc.flashGroupFromRemote (1, false);
                check (aimOn && ! proc.lightsAimAll() && killed && ! proc.lightsLaserKill.load() && mask == 2 && remote == 1 && proc.lightsGroupFlash() == 0
                           && PrismAudioProcessor::midiActionName (PrismAudioProcessor::midiFlashGroup1 + 3) != "?",
                       "pads : LYRES SUR LA BOULE tenu, LASER coupe / relance, FLASH DROITE tenu, flash du telephone");
            }

            // 8. Import QLC+ (.qxf, aussi exporté par open-fixture-library.org) : format 4.12 (Preset) et ancien (Group)
            {
                const juce::String qxf = R"(<?xml version="1.0" encoding="UTF-8"?>
<FixtureDefinition xmlns="http://www.qlcplus.org/FixtureDefinition">
 <Manufacturer>Acme</Manufacturer><Model>Spot 60</Model><Type>Moving Head</Type>
 <Channel Name="Pan" Preset="PositionPan"/>
 <Channel Name="Pan fine" Preset="PositionPanFine"/>
 <Channel Name="Tilt"><Group Byte="0">Tilt</Group></Channel>
 <Channel Name="Tilt fine"><Group Byte="1">Tilt</Group></Channel>
 <Channel Name="Dimmer" Preset="IntensityMasterDimmer"/>
 <Channel Name="Shutter"><Group Byte="0">Shutter</Group>
  <Capability Min="0" Max="7">Shutter closed</Capability>
  <Capability Min="8" Max="15">Shutter open</Capability>
  <Capability Min="16" Max="255">Strobe slow to fast</Capability></Channel>
 <Channel Name="Colour"><Group Byte="0">Colour</Group></Channel>
 <Channel Name="Red"><Group Byte="0">Intensity</Group><Colour>Red</Colour></Channel>
 <Channel Name="Macro"><Group Byte="0">Effect</Group><Capability Min="0" Max="9">No function</Capability></Channel>
 <Mode Name="Basic"><Channel Number="0">Pan</Channel><Channel Number="1">Tilt</Channel><Channel Number="2">Dimmer</Channel>
  <Channel Number="3">Shutter</Channel></Mode>
 <Mode Name="Extended"><Channel Number="0">Pan</Channel><Channel Number="1">Pan fine</Channel><Channel Number="2">Tilt</Channel>
  <Channel Number="3">Tilt fine</Channel><Channel Number="4">Dimmer</Channel><Channel Number="5">Shutter</Channel>
  <Channel Number="6">Colour</Channel><Channel Number="7">Red</Channel><Channel Number="8">Macro</Channel></Mode>
</FixtureDefinition>)";
                juce::String error, error2;
                const auto profiles = importQxf (qxf, error);
                const auto none = importQxf ("<html>pas un appareil</html>", error2);
                bool ok = profiles.size() == 2 && profiles[0].kind == Kind::movingHead && profiles[0].channels.size() == 4
                          && profiles[1].channels.size() == 9 && profiles[0].name.startsWith ("ACME SPOT 60 - BASIC");
                if (ok)
                {
                    const auto& c = profiles[1].channels;
                    ok = c[0].role == Role::pan && c[1].role == Role::panFine && c[2].role == Role::tilt && c[3].role == Role::tiltFine
                         && c[4].role == Role::dimmer && c[5].role == Role::strobe && c[5].value == 16 && c[5].rest == 11
                         && c[6].role == Role::colorWheel && c[7].role == Role::red && c[8].role == Role::fixed && c[8].value == 4;
                }
                // L'appareil importé fonctionne : obturateur ouvert hors strobe, lyre au repos
                bool works = false;
                if (ok)
                {
                    Rig r;
                    r.customProfiles.push_back (profiles[1]);
                    r.fixtures.push_back ({ "SPOT", profiles[1].name, 1 });
                    r.style = Style::pulse;
                    Engine e;
                    play (e, r, in, 0.5, 140.0 / 60.0, 480.0, [&] (const auto& u, const auto&, double) { works = u[5] == 11 && u[8] == 4; });
                }
                check (ok && works && none.empty() && error2.isNotEmpty(), "import QLC+ / Open Fixture Library : 2 modes, roles reconnus, "
                                                                           "obturateur ouvert hors strobe, fichier invalide refuse");
            }

            // Profils : REPOS et programmes écrits et relus
            {
                bool parse = true;
                for (auto* text : { "STROBE 64 REPOS=255", "LASER MODE 60 AUTO=105 SON=190", "STROBE 16-255 REPOS=11" })
                {
                    Channel c;
                    parse = parse && parseChannel (text, c) && channelText (c) == juce::String (text);
                }
                Channel c;
                parse = parse && parseChannel ("laser mode 60 auto=105 son=190", c) && c.autoValue == 105 && c.soundValue == 190;
                check (parse, "profils : REPOS= (obturateur) et AUTO= / SON= (programmes du laser) lus et ecrits");
            }

            // Pas de latence : une trame DMX de 32 appareils (lyres, PAR, lasers) se calcule bien plus vite que les 25 ms entre deux trames
            {
                Rig big;
                for (int i = 0; i < 32; ++i)
                    big.fixtures.push_back ({ "F", i % 3 == 0 ? "LYRE SPOT 11 CH" : (i % 3 == 1 ? "PAR LED RGBW 8 CH" : "LASER BOOMTONE KUB 1500 RGB 12 CH"),
                                              1 + (i * 15) % 500 });
                for (auto& f : big.fixtures)
                {
                    f.look[0].role = roleTour;
                    f.aimsSet = 0b1111;
                    f.group = 1 + (int) (&f - big.fixtures.data()) % 4;
                    f.tiltMin = 0.2f;
                }
                big.style = Style::leftRight;
                Engine e;
                std::array<uint8_t, 512> u {};
                std::vector<FixtureView> views;
                in.transition = 2;
                const int frames = 4000;
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int f = 0; f < frames; ++f)
                {
                    in.look = (f / 200) % 2; // changement de look (fondu) toutes les 5 s
                    in.kickCount = (uint32_t) (f / 17);
                    in.beats = f / 40.0 * 140.0 / 60.0;
                    e.render (big, in, 500.0 + f / 40.0, 1.0 / 40.0, u, views);
                }
                const double perFrame = (juce::Time::getMillisecondCounterHiRes() - t0) / frames;
                in.look = 0;
                in.transition = 0;
                check (perFrame < 0.5, "latence : une trame DMX de 32 appareils en " + juce::String (perFrame * 1000.0, 1) + " us (budget 25 000 us)");
            }
        }

       #if JUCE_LINUX
        // Envoi réel : port série simulé (pseudo-terminal), on relit les trames comme le boîtier
        {
            int master = -1, slave = -1;
            char name[256] = {};
            if (openpty (&master, &slave, name, nullptr, nullptr) == 0)
            {
                termios tio {};
                tcgetattr (master, &tio);
                cfmakeraw (&tio);
                tcsetattr (master, TCSANOW, &tio);
                juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
                PrismAudioProcessor proc;
                juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
                auto r = rig;
                r.port = name;
                r.style = Style::pulse;
                proc.setLightsState (r.toTree());
                std::vector<uint8_t> received;
                {
                    DmxOutput out (proc);
                    const double start = juce::Time::getMillisecondCounterHiRes();
                    uint8_t buf[4096];
                    fcntl (master, F_SETFL, O_NONBLOCK);
                    while (juce::Time::getMillisecondCounterHiRes() - start < 1000.0)
                    {
                        const auto n = read (master, buf, sizeof (buf));
                        if (n > 0)
                            received.insert (received.end(), buf, buf + n);
                        else
                            juce::Thread::sleep (2);
                    }
                    const auto snap = out.snapshot();
                    juce::ignoreUnused (snap);
                }
                // À la fermeture : la trame d'extinction (lue après la destruction de la sortie)
                {
                    uint8_t buf[4096];
                    for (int tries = 0; tries < 50; ++tries)
                    {
                        const auto n = read (master, buf, sizeof (buf));
                        if (n > 0)
                            received.insert (received.end(), buf, buf + n);
                        else
                            juce::Thread::sleep (2);
                    }
                }
                // Découpe en trames : 0x7E 6 len len ... 0xE7
                int frames = 0, bad = 0, litFrames = 0, lastLevel = -1;
                size_t i = 0;
                while (i + 4 < received.size())
                {
                    if (received[i] != 0x7E) { ++bad; ++i; continue; }
                    const size_t len = (size_t) received[i + 2] | ((size_t) received[i + 3] << 8);
                    if (i + 4 + len + 1 > received.size())
                        break;
                    if (received[i + 1] == 6 && len == 513 && received[i + 4] == 0 && received[i + 4 + len] == 0xE7)
                    {
                        ++frames;
                        // PAR 1 (canaux 1 à 3) : allumé pendant le jeu, éteint dans la dernière trame
                        lastLevel = received[i + 5] + received[i + 6] + received[i + 7];
                        litFrames += lastLevel > 0 ? 1 : 0;
                    }
                    else
                        ++bad;
                    i += 4 + len + 1;
                }
                close (slave);
                close (master);
                check (frames >= 30 && frames <= 46 && bad == 0, "envoi DMX sur port serie : " + juce::String (frames) + " trames valides en 1 s");
                check (litFrames > 10 && lastLevel == 0, "DMX : lumieres eteintes dans la derniere trame, a la fermeture ("
                                                             + juce::String (litFrames) + " trames allumees avant)");
            }
            else
                check (false, "pseudo-terminal indisponible pour le test DMX");
        }
       #endif
    }

    // Images : un dossier de test (photo opaque en JPG, logo transparent en PNG, fichier texte ignoré)
    auto imageDir = outDir.getChildFile ("images-test");
    imageDir.deleteRecursively();
    imageDir.createDirectory();
    {
        juce::Image photo (juce::Image::RGB, 1920, 1080, true);
        {
            juce::Graphics g (photo);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff102040), 0, 0, juce::Colour (0xffe0a040), 1920, 1080, false));
            g.fillAll();
            juce::Random rnd (7);
            for (int i = 0; i < 40; ++i)
            {
                g.setColour (juce::Colour::fromHSV (rnd.nextFloat(), 0.8f, 1.0f, 0.8f));
                g.fillEllipse ((float) rnd.nextInt (1800), (float) rnd.nextInt (1000), 60.0f + rnd.nextFloat() * 200.0f, 60.0f + rnd.nextFloat() * 200.0f);
            }
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (200.0f, juce::Font::bold));
            g.drawText ("TEST", photo.getBounds(), juce::Justification::centred);
        }
        juce::FileOutputStream a (imageDir.getChildFile ("01-photo.jpg"));
        juce::JPEGImageFormat().writeImageToStream (photo, a);
        juce::Image logo (juce::Image::ARGB, 600, 600, true);
        {
            juce::Graphics g (logo);
            g.setColour (juce::Colours::white);
            g.drawEllipse (50.0f, 50.0f, 500.0f, 500.0f, 40.0f);
            g.fillRect (250, 120, 100, 360);
        }
        juce::FileOutputStream b (imageDir.getChildFile ("02-logo.png"));
        juce::PNGImageFormat().writeImageToStream (logo, b);
        imageDir.getChildFile ("notes.txt").replaceWithText ("pas une image");
    }
    auto waitLoaded = [&] (PrismAudioProcessor& pr)
    {
        for (int k = 0; k < 200 && pr.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
            juce::Thread::sleep (20);
    };
    // Photos de téléphone : orientation EXIF (1 à 8) appliquée au chargement, et grande photo réduite pour remplir le 1080p
    {
        auto exifDir = outDir.getChildFile ("images-exif");
        exifDir.deleteRecursively();
        exifDir.createDirectory();
        // Image enregistrée « couchée » : moitié gauche rouge, moitié droite bleue, bande verte en haut
        juce::Image stored (juce::Image::RGB, 400, 300, true);
        {
            juce::Graphics g (stored);
            g.fillAll (juce::Colours::blue);
            g.setColour (juce::Colours::red);
            g.fillRect (0, 0, 200, 300);
            g.setColour (juce::Colours::lime);
            g.fillRect (0, 0, 400, 60);
        }
        juce::MemoryOutputStream jpg;
        juce::JPEGImageFormat().writeImageToStream (stored, jpg);
        auto withOrientation = [&] (int o)
        {
            // Bloc APP1 « Exif » minimal (TIFF petit-boutiste, un seul tag Orientation) inséré juste après SOI
            const uint8_t tiff[] = { 'I', 'I', 42, 0, 8, 0, 0, 0, 1, 0, 0x12, 0x01, 3, 0, 1, 0, 0, 0, (uint8_t) o, 0, 0, 0, 0, 0, 0, 0 };
            juce::MemoryOutputStream out;
            const auto* d = static_cast<const uint8_t*> (jpg.getData());
            out.write (d, 2);
            const int len = 2 + 6 + (int) sizeof (tiff);
            const uint8_t head[] = { 0xFF, 0xE1, (uint8_t) (len >> 8), (uint8_t) (len & 0xff), 'E', 'x', 'i', 'f', 0, 0 };
            out.write (head, sizeof (head));
            out.write (tiff, sizeof (tiff));
            out.write (d + 2, jpg.getDataSize() - 2);
            return out.getMemoryBlock();
        };
        // Où doivent se trouver le rouge (gauche enregistrée) et le vert (haut enregistré) une fois redressée
        struct Case { int o, w, h; juce::Point<int> red, blue, green; };
        const Case cases[] = { { 1, 400, 300, { 100, 200 }, { 300, 200 }, { 200, 20 } },
                               { 3, 400, 300, { 300, 100 }, { 100, 100 }, { 200, 280 } },
                               { 6, 300, 400, { 100, 100 }, { 100, 300 }, { 280, 200 } },
                               { 8, 300, 400, { 100, 300 }, { 100, 100 }, { 20, 200 } },
                               { 2, 400, 300, { 300, 200 }, { 100, 200 }, { 200, 20 } },
                               { 4, 400, 300, { 100, 100 }, { 300, 100 }, { 200, 280 } },
                               { 5, 300, 400, { 100, 100 }, { 100, 300 }, { 20, 200 } },
                               { 7, 300, 400, { 100, 300 }, { 100, 100 }, { 280, 200 } } };
        auto near = [] (juce::Colour c, juce::Colour want)
        { return std::abs (c.getRed() - want.getRed()) < 60 && std::abs (c.getGreen() - want.getGreen()) < 60 && std::abs (c.getBlue() - want.getBlue()) < 60; };
        juce::String bad;
        for (const auto& c : cases)
        {
            const auto f = exifDir.getChildFile ("o" + juce::String (c.o) + ".jpg");
            f.replaceWithData (withOrientation (c.o).getData(), withOrientation (c.o).getSize());
            size_t budget = PrismAudioProcessor::maxPhotoMemory;
            auto e = PrismAudioProcessor::loadImageFile (f, budget);
            const bool ok = e != nullptr && e->image.getWidth() == c.w && e->image.getHeight() == c.h
                            && near (e->image.getPixelAt (c.red.x, c.red.y), juce::Colours::red)
                            && near (e->image.getPixelAt (c.blue.x, c.blue.y), juce::Colours::blue)
                            && near (e->image.getPixelAt (c.green.x, c.green.y), juce::Colours::lime);
            if (! ok)
                bad << " " << c.o;
        }
        check (bad.isEmpty(), "photos EXIF : les 8 orientations redressees" + (bad.isEmpty() ? juce::String() : " (fausses :" + bad + ")"));

        // Grande photo de téléphone en portrait (3024 x 4032, orientation 6) : 1920 de large pour remplir un écran 1080p
        juce::Image big (juce::Image::RGB, 4032, 3024, true);
        {
            juce::Graphics g (big);
            g.fillAll (juce::Colours::grey);
            for (int x = 0; x < 4032; x += 4) // fines rayures : un mauvais filtre ferait du moiré
            {
                g.setColour (juce::Colours::white);
                g.fillRect (x, 0, 2, 3024);
            }
        }
        juce::MemoryOutputStream bigJpg;
        juce::JPEGImageFormat().writeImageToStream (big, bigJpg);
        jpg.reset();
        jpg.write (bigJpg.getData(), bigJpg.getDataSize());
        const auto bigFile = exifDir.getChildFile ("telephone.jpg");
        const auto bigData = withOrientation (6);
        bigFile.replaceWithData (bigData.getData(), bigData.getSize());
        size_t budget = PrismAudioProcessor::maxPhotoMemory;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        auto e = PrismAudioProcessor::loadImageFile (bigFile, budget);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        check (e != nullptr && e->image.getWidth() == 1920 && e->image.getHeight() == 2560 && e->thumbnail.getHeight() == 160,
               "photo de telephone 3024x4032 : chargee en " + (e == nullptr ? juce::String ("ECHEC") : juce::String (e->image.getWidth()) + "x" + juce::String (e->image.getHeight()))
                   + " en " + juce::String (ms, 0) + " ms (avant : 960x1280, agrandie 2x en plein ecran)");
        // Budget épuisé : on retombe sur l'ancienne taille
        size_t small = 1000;
        auto e2 = PrismAudioProcessor::loadImageFile (bigFile, small);
        check (e2 != nullptr && e2->image.getHeight() == PrismAudioProcessor::maxImageSide, "budget memoire epuise : photo reduite a 1280 px");
    }
    proc.setImageFolder (imageDir.getFullPathName());
    waitLoaded (proc);
    {
        const auto imgs = proc.getImages();
        check (imgs.size() == 2 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::ready
                   && imgs[0]->image.getWidth() == 1920 && imgs[0]->name == "01-photo",
               "dossier d'images : " + juce::String ((int) imgs.size()) + " images (le .txt est ignore), photo 1080p gardee a "
                   + juce::String (imgs.empty() ? 0 : imgs[0]->image.getWidth()) + " px");
        // La session garde le chemin et recharge le dossier
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        PrismAudioProcessor copy;
        copy.setStateInformation (mb.getData(), (int) mb.getSize());
        waitLoaded (copy);
        check (copy.getImageFolder() == imageDir.getFullPathName() && copy.getImages().size() == 2 && mb.getSize() < 4000,
               "session : chemin sauvegarde (" + juce::String ((int) mb.getSize()) + " octets), images rechargees");
        PrismAudioProcessor lost;
        lost.setImageFolder ("/dossier/qui/n-existe/pas");
        waitLoaded (lost);
        check (lost.folderStatus.load() == PrismAudioProcessor::FolderStatus::missing && lost.getImages().empty(),
               "dossier introuvable -> signale, pas de plantage");
    }

    // Sous-dossiers : chaque look peut n'utiliser que les images / clips d'un sous-dossier (PAYSAGES, DESSINS ANIMES...)
    const auto treeDir = outDir.getChildFile ("folder-tree");
    {
        treeDir.deleteRecursively();
        treeDir.createDirectory();
        auto put = [&] (const juce::String& rel)
        {
            // Une image différente par fichier (couleur tirée du nom, nom écrit dessus) : vignettes reconnaissables
            const auto f = treeDir.getChildFile (rel);
            f.getParentDirectory().createDirectory();
            juce::Image im (juce::Image::RGB, 640, 360, true);
            juce::Graphics g (im);
            const float hue = (float) (rel.hashCode() & 0xffff) / 65535.0f;
            g.setGradientFill (juce::ColourGradient (juce::Colour::fromHSV (hue, 0.8f, 0.9f, 1.0f), 0, 0,
                                                     juce::Colour::fromHSV (hue + 0.15f, 0.9f, 0.3f, 1.0f), 640, 360, false));
            g.fillAll();
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (56.0f, juce::Font::bold));
            g.drawText (f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("-", false, false).toUpperCase(), im.getBounds(), juce::Justification::centred);
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::JPEGImageFormat().writeImageToStream (im, out);
        };
        put ("racine.jpg");
        put ("PAYSAGES/01-mer.jpg");
        put ("PAYSAGES/02-montagne.jpg");
        put ("DESSINS ANIMES/01-chat.jpg");
        treeDir.getChildFile ("VIDE").createDirectory();               // sans image : pas proposé
        treeDir.getChildFile ("PAYSAGES/notes.txt").replaceWithText ("x"); // ignoré
        PrismAudioProcessor tp;
        tp.setImageFolder (treeDir.getFullPathName());
        waitLoaded (tp);
        auto imgs = tp.getImages();
        auto names = tp.getImageFolders();
        check (imgs.size() == 4 && names == juce::StringArray { "DESSINS ANIMES", "PAYSAGES" } && imgs[0]->folder == 0
                   && imgs[1]->folder == 1 && imgs[2]->folder == 2 && imgs[3]->folder == 2 && imgs[2]->name == "01-mer",
               "sous-dossiers : " + juce::String ((int) imgs.size()) + " images, sous-dossiers " + names.joinIntoString (" / ")
                   + " (racine d'abord, puis par ordre alphabetique, sous-dossier vide ignore)");
        const int fi = PrismAudioProcessor::lookIndex ("imgfolder");
        check (fi == PrismAudioProcessor::numLookParams - 1 && tp.value ("imgfolder") == 0.0f,
               "SOUS-DOSSIER : reglage de look ajoute en fin de liste, TOUS par defaut");
        setP (tp, "imgfolder", 2.0f); // PAYSAGES
        tp.storeLook (1);
        setP (tp, "imgfolder", 1.0f); // DESSINS ANIMES
        tp.storeLook (2);
        setP (tp, "imgfolder", 0.0f);
        tp.storeLook (3);
        juce::MemoryBlock mb;
        tp.getStateInformation (mb);
        // Un nouveau sous-dossier « ABSTRAIT » arrive en tête : PAYSAGES passe au n° 3, DESSINS ANIMES au n° 2
        put ("ABSTRAIT/01-forme.jpg");
        PrismAudioProcessor copy;
        copy.setStateInformation (mb.getData(), (int) mb.getSize());
        waitLoaded (copy);
        check (copy.getImageFolders().size() == 3 && juce::roundToInt (copy.lookValue (1, fi)) == 3 && juce::roundToInt (copy.lookValue (2, fi)) == 2
                   && juce::roundToInt (copy.lookValue (3, fi)) == 0,
               "session rechargee apres ajout d'un sous-dossier : look 1 toujours sur PAYSAGES (n. " + juce::String (copy.lookValue (1, fi))
                   + "), look 2 sur DESSINS ANIMES, look 3 sur TOUS");
        // Même chose avec RELIRE sur le même processeur
        tp.reloadImages();
        waitLoaded (tp);
        check (juce::roundToInt (tp.lookValue (1, fi)) == 3 && juce::roundToInt (tp.lookValue (2, fi)) == 2 && tp.getImages().size() == 5,
               "RELIRE apres ajout d'un sous-dossier : les looks gardent leur sous-dossier");
        // Session d'avant les sous-dossiers : les looks prennent TOUS
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
        {
            if (auto* looksXml = xml->getChildByName ("LOOKS"))
                for (auto* look : looksXml->getChildIterator())
                {
                    look->removeAttribute ("imgfolder");
                    look->removeAttribute ("imgfoldername");
                }
            juce::MemoryBlock oldMb;
            juce::AudioProcessor::copyXmlToBinary (*xml, oldMb);
            PrismAudioProcessor old;
            old.setStateInformation (oldMb.getData(), (int) oldMb.getSize());
            waitLoaded (old);
            check (old.hasLook (1) && juce::roundToInt (old.lookValue (1, fi)) == 0 && juce::roundToInt (old.lookValue (2, fi)) == 0,
                   "ancienne session (sans sous-dossier) : looks sur TOUS, rien ne change");
        }
        else
            check (false, "ancienne session : lecture XML");
        treeDir.getChildFile ("ABSTRAIT").deleteRecursively();
    }

    // Clips vidéo : un clip de test 1280 x 720 à 60 i/s (ffmpeg), lu, réduit à 854 px et 30 i/s, gardé en JPEG
    const auto clipDir = outDir.getChildFile ("clip-folder");
    bool haveClip = false;
    {
        clipDir.deleteRecursively();
        clipDir.createDirectory();
        imageDir.getChildFile ("01-photo.jpg").copyFileTo (clipDir.getChildFile ("02-photo.jpg"));
        const auto clipFile = clipDir.getChildFile ("01-clip.mp4");
        juce::ChildProcess ff;
        if (ff.start (juce::StringArray { "ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=60:duration=4",
                                          "-pix_fmt", "yuv420p", "-c:v", "libx264", clipFile.getFullPathName() }))
            ff.waitForProcessToFinish (60000);
        haveClip = clipFile.existsAsFile();
        if (! haveClip)
            std::cout << "ffmpeg absent : tests des clips video sautes\n";
    }
    // Rotation des vidéos de téléphone (filmées en hauteur) : 90 degrés dans le sens horaire
    {
        // Image 3 x 2 : pixel (x, y) = valeur 10 * y + x (dans le canal bleu)
        uint8_t src[2 * 3 * 4] = {};
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 3; ++x)
                src[(y * 3 + x) * 4] = (uint8_t) (10 * y + x);
        prism::video::DecodedFrame r90, r270, small;
        prism::video::shrinkAndRotate (src, 3, 2, 12, 90, 1000, r90);
        prism::video::shrinkAndRotate (src, 3, 2, 12, 270, 1000, r270);
        // Rangée de bas en haut (pas négatif)
        prism::video::shrinkAndRotate (src + 12, 3, 2, -12, 0, 1000, small);
        check (r90.width == 2 && r90.height == 3 && r90.bgra[0] == 10 && r90.bgra[4] == 0 && r90.bgra[(2 * 2 + 1) * 4] == 2
                   && r270.bgra[0] == 2 && r270.bgra[4] == 12 && small.bgra[0] == 10 && small.bgra[3] == 255,
               "clips : redressement des videos filmees en hauteur (90 / 270 degres), lignes de bas en haut");
    }
    if (haveClip)
    {
        PrismAudioProcessor clipProc;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        clipProc.setImageFolder (clipDir.getFullPathName());
        for (int k = 0; k < 1500 && clipProc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
            juce::Thread::sleep (20);
        const double loadSeconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        const auto items = clipProc.getImages();
        const auto* clip = items.size() == 2 ? items[0]->clip.get() : nullptr;
        const auto frame = clip != nullptr ? clip->decode (60) : juce::Image();
        const double mb = clip != nullptr ? (double) clip->bytes() / (1024.0 * 1024.0) : 0.0;
        // Décodage d'une image à l'affichage : rapide (il se fait pendant le rendu)
        double decodeMs = 0.0;
        if (clip != nullptr)
        {
            const double d0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 20; ++i)
                juce::ignoreUnused (clip->decode (i * 5));
            decodeMs = (juce::Time::getMillisecondCounterHiRes() - d0) / 20.0;
        }
        check (clip != nullptr && items[1]->clip == nullptr && std::abs (clip->fps - 30.0) < 0.01 && std::abs (clip->numFrames() - 120) <= 1
                   && frame.getWidth() == PrismAudioProcessor::maxClipSide && frame.getHeight() == 480 && items[0]->thumbnail.getWidth() == 160
                   && PrismAudioProcessor::isImageFile (clipDir.getChildFile ("x.MOV")) && decodeMs < 15.0,
               "clips : MP4 60 i/s lu en " + juce::String (loadSeconds, 1) + " s, " + juce::String (clip != nullptr ? clip->numFrames() : 0)
                   + " images a 30 i/s, " + juce::String (frame.getWidth()) + " x " + juce::String (frame.getHeight()) + ", "
                   + juce::String (mb, 1) + " Mo, decodage " + juce::String (decodeMs, 1) + " ms par image");
        // Fichier abîmé : ignoré, pas de plantage
        clipDir.getChildFile ("03-casse.mp4").replaceWithText ("pas une video");
        clipProc.reloadImages();
        for (int k = 0; k < 1500 && clipProc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
            juce::Thread::sleep (20);
        check (clipProc.getImages().size() == 2 && clipProc.folderStatus.load() == PrismAudioProcessor::FolderStatus::ready,
               "clips : fichier video abime ignore, clip deja lu repris sans le relire");
        clipDir.getChildFile ("03-casse.mp4").deleteFile();

        // Démarrage suivant : le clip est relu depuis le cache disque, identique, sans être redécodé
        {
            const auto cacheFiles = PrismAudioProcessor::clipCacheFolder().findChildFiles (juce::File::findFiles, false, "*.prismclip");
            PrismAudioProcessor again;
            const double c0 = juce::Time::getMillisecondCounterHiRes();
            again.setImageFolder (clipDir.getFullPathName());
            for (int k = 0; k < 1500 && again.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
                juce::Thread::sleep (5);
            const double cachedSeconds = (juce::Time::getMillisecondCounterHiRes() - c0) / 1000.0;
            const auto items2 = again.getImages();
            const auto* clip2 = items2.size() == 2 ? items2[0]->clip.get() : nullptr;
            bool same = clip != nullptr && clip2 != nullptr && clip2->numFrames() == clip->numFrames() && clip2->fps == clip->fps
                        && clip2->bytes() == clip->bytes() && items2[0]->thumbnail.getWidth() == 160;
            for (int i = 0; same && i < clip->numFrames(); i += 7)
                same = clip2->frames[(size_t) i]->matches (clip->frames[(size_t) i]->getData(), clip->frames[(size_t) i]->getSize());
            check (cacheFiles.size() == 1 && again.clipsFromCache.load() == 1 && again.clipsDecoded.load() == 0 && same && cachedSeconds < loadSeconds,
                   "clips : 2e demarrage relu depuis le cache disque en " + juce::String (cachedSeconds, 2) + " s (au lieu de "
                       + juce::String (loadSeconds, 1) + " s), images identiques");
            // Cache abîmé : ignoré, le clip est redécodé
            if (! cacheFiles.isEmpty())
                cacheFiles[0].replaceWithText ("abime");
            PrismAudioProcessor broken;
            broken.setImageFolder (clipDir.getFullPathName());
            for (int k = 0; k < 1500 && broken.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
                juce::Thread::sleep (20);
            check (broken.clipsDecoded.load() == 1 && broken.clipsFromCache.load() == 0 && broken.getImages().size() == 2
                       && broken.getImages()[0]->clip != nullptr && broken.getImages()[0]->clip->numFrames() == clip->numFrames(),
                   "clips : fichier de cache abime -> clip relu normalement et cache refait");
            // Budget mémoire presque épuisé : relu coupé plus court depuis le cache, comme au décodage
            bool cut = false;
            size_t small = clip->bytes() / 3;
            juce::ignoreUnused (cut);
            auto shortEntry = again.loadClipFileForTest (clipDir.getChildFile ("01-clip.mp4"), small);
            check (shortEntry != nullptr && shortEntry->clip->truncated && shortEntry->clip->numFrames() < clip->numFrames() / 2 && small < clip->bytes() / 3,
                   "clips : depuis le cache, coupe plus court si la memoire des clips est pleine");
            // Part équitable : beaucoup de clips -> chacun coupé à sa part, jamais une seule image figée ;
            // le cache disque garde le clip entier
            size_t big = PrismAudioProcessor::maxClipMemory;
            const size_t half = clip->bytes() / 2;
            auto halfEntry = again.loadClipFileForTest (clipDir.getChildFile ("01-clip.mp4"), big, half);
            size_t big2 = PrismAudioProcessor::maxClipMemory;
            auto fullEntry = again.loadClipFileForTest (clipDir.getChildFile ("01-clip.mp4"), big2);
            check (halfEntry != nullptr && halfEntry->clip->numFrames() > clip->numFrames() / 3 && halfEntry->clip->numFrames() < clip->numFrames() * 2 / 3
                       && PrismAudioProcessor::maxClipMemory - big <= half && fullEntry != nullptr && fullEntry->clip->numFrames() == clip->numFrames(),
                   "clips : part memoire equitable (" + juce::String (halfEntry != nullptr ? halfEntry->clip->numFrames() : 0) + " images sur "
                       + juce::String (clip->numFrames()) + "), le cache garde le clip entier");
            // Mémoire épuisée : le clip garde au moins une image (pas de plantage)
            PrismClip tiny = *clip;
            PrismAudioProcessor::trimClipForTest (tiny, 0);
            check (tiny.numFrames() >= 1 && tiny.truncated, "clips : memoire epuisee -> au moins une image");
        }
    }

    // Caméra en direct : sans caméra possible (Linux), signalé ; avec une fausse caméra, ouverte, choisie, fermée
    {
        PrismAudioProcessor camProc;
        setP (camProc, "camera", 1.0f);
        camProc.updateCamera();
        const bool unavailable = camProc.cameraStatus.load() == PrismAudioProcessor::cameraUnavailable;
        prism::cameraListOverride() = [] { return juce::StringArray { "FAUSSE CAM A", "FAUSSE CAM B" }; };
        prism::cameraOpenOverride() = [] (int i, PrismAudioProcessor& pr) -> std::unique_ptr<prism::CameraSource>
        { return std::make_unique<FakeCamera> (i, pr); };
        pump (1500);
        const int st = camProc.cameraStatus.load();
        const float fps = camProc.cameraFps.load();
        const int first = FakeCamera::lastIndex.load();
        camProc.setCameraName ("FAUSSE CAM B");
        pump (600);
        const int second = FakeCamera::lastIndex.load();
        const int aliveOn = FakeCamera::alive.load();
        juce::MemoryBlock mb;
        camProc.getStateInformation (mb);
        PrismAudioProcessor copy;
        copy.setStateInformation (mb.getData(), (int) mb.getSize());
        pump (600);
        const bool restored = copy.getCameraName() == "FAUSSE CAM B" && copy.cameraStatus.load() == PrismAudioProcessor::cameraReceiving;
        setP (copy, "camera", 0.0f);
        setP (camProc, "camera", 0.0f);
        pump (600);
        check (unavailable && st == PrismAudioProcessor::cameraReceiving && fps > 20.0f && first == 0 && second == 1 && aliveOn == 1 && restored
                   && FakeCamera::alive.load() == 0 && camProc.cameraFrameSerial() == 0,
               "camera : indisponible sans camera, fausse camera " + juce::String (juce::roundToInt (fps)) + " img/s, choix de la 2e, session, eteinte");
    }

    // 4. Visuels OpenGL dans une vraie fenêtre
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* shell = dynamic_cast<ravie::ui::EditorShell<PrismAudioProcessorEditor>*> (ed.get());
    auto& view = shell->getInner().getView();
    juce::DocumentWindow window ("PRISM", juce::Colours::black, 0);
    window.setUsingNativeTitleBar (false);
    window.setContentNonOwned (ed.get(), true);
    window.setVisible (true);
    pump (800);
    proc.prepareToPlay (sr, block);
    Runner runner (proc, head, music);
    runner.startThread();
    pump (1200);
    check (view.framesRendered.load() > 10, "rendu OpenGL actif (" + juce::String (view.framesRendered.load()) + " images en 2 s)");

    // Sortie vidéo (Spout sous Windows) : une fausse sortie reçoit chaque image ; une panne s'affiche
    {
        struct FakeSink : prism::FrameSink
        {
            std::atomic<int>* frames;
            bool fail;
            FakeSink (std::atomic<int>* f, bool shouldFail) : frames (f), fail (shouldFail) {}
            bool send (int w, int h) override
            {
                if (w > 0 && h > 0 && ! fail)
                    frames->fetch_add (1);
                return ! fail;
            }
        };
        static std::atomic<int> sinkFrames { 0 };
        static std::atomic<bool> sinkFail { false };
        prism::VisualView::frameSinkFactory() = [] { return std::make_unique<FakeSink> (&sinkFrames, sinkFail.load()); };
        proc.spoutOut.store (true);
        pump (600);
        const int sent = sinkFrames.load();
        const int statusOn = prism::VisualView::frameSinkStatus().load();
        proc.spoutOut.store (false);
        pump (200);
        const int statusOff = prism::VisualView::frameSinkStatus().load();
        const int afterOff = sinkFrames.load();
        pump (300);
        const bool stopped = sinkFrames.load() == afterOff;
        sinkFail.store (true);
        proc.spoutOut.store (true);
        pump (300);
        const int statusFail = prism::VisualView::frameSinkStatus().load();
        proc.spoutOut.store (false);
        pump (100);
        prism::VisualView::frameSinkFactory() = nullptr;
        check (sent > 10 && statusOn == 1 && statusOff == 0 && stopped && statusFail == 2,
               "sortie video (Spout) : " + juce::String (sent) + " images envoyees, arret, panne signalee");
    }

    // Transition de DROP : zoom + onde de choc, qui retombe en une mesure environ
    {
        setP (proc, "scene", 0.0f);
        pump (300);
        proc.dropFlashNow.store (true);
        proc.dropCount.fetch_add (1);
        pump (120);
        const float peak = view.dropFxLevel.load();
        view.requestCapture (outDir.getChildFile ("prism-drop.png"));
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (20);
        pump (2500);
        const float after = view.dropFxLevel.load();
        proc.dropFlashNow.store (false);
        check (peak > 0.5f && after < 0.1f, "transition de drop : " + juce::String (peak, 2) + " au drop, " + juce::String (after, 2) + " 2,5 s apres");
    }

    // Limite de flashs : 8 kicks par seconde pendant 3 s
    {
        setP (proc, "scene", 0.0f);
        music.kicksPerBeat = 2.85f; // ~8 kicks / s à 170 BPM
        auto countFlashes = [&] (bool safe)
        {
            setP (proc, "safe", safe ? 1.0f : 0.0f);
            pump (400);
            const int f0 = view.flashCount.load();
            const auto k0 = proc.features.kickCount.load();
            pump (3000);
            return std::make_pair (view.flashCount.load() - f0, (int) (proc.features.kickCount.load() - k0));
        };
        const auto [safeFlashes, safeKicks] = countFlashes (true);
        const auto [freeFlashes, freeKicks] = countFlashes (false);
        check (safeFlashes <= 10 && safeKicks >= 18 && freeFlashes > safeFlashes,
               "FLASH SAFE : " + juce::String (safeFlashes) + " flashs pour " + juce::String (safeKicks) + " kicks en 3 s (max 10) ; sans : "
                   + juce::String (freeFlashes) + " pour " + juce::String (freeKicks));
        setP (proc, "safe", 1.0f);
        music.kicksPerBeat = 1.0f;
    }

    // Captures de chaque scène
    const char* names[] = { "tunnel", "particles", "kaleido", "scope", "terrain", "lasers", "glitch", "image", "retro", "text", "fractal", "bounce", "rubans", "faisceaux" };
    proc.setText ("HARDCORE 200");
    for (int s = 0; s < prism::numScenes; ++s)
    {
        setP (proc, "scene", (float) s);
        pump (2500);
        const auto file = outDir.getChildFile (juce::String ("prism-") + names[s] + ".png");
        view.requestCapture (file);
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
        check (file.existsAsFile() && view.shownScene.load() == s, juce::String ("capture ") + names[s]);
    }
    // Plein écran calculé plus petit puis agrandi (QUALITÉ 50 %) : l'image envoyée à l'écran garde la taille de l'écran
    {
        proc.stageQuality.store (3);
        auto stageWin = std::make_unique<StageWindow> (proc, juce::Rectangle<int> (0, 0, 960, 540), [] {});
        pump (1500);
        const int fixedPercent = stageWin->view.renderPercent.load();
        const auto file = outDir.getChildFile ("prism-plein-ecran-50.png");
        stageWin->view.requestCapture (file);
        for (int k = 0; k < 40 && ! stageWin->view.captureDone(); ++k)
            pump (50);
        const auto img = juce::ImageFileFormat::loadFrom (file);
        const int viewW = stageWin->view.getWidth(), viewH = stageWin->view.getHeight();
        proc.stageQuality.store (0);
        pump (3500);
        const int autoPercent = stageWin->view.renderPercent.load();
        const int frames = stageWin->view.framesRendered.load();
        stageWin.reset();
        // Réglages sauvés avec la session
        proc.stageQuality.store (2);
        proc.stageWindowed.store (false);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        PrismAudioProcessor copy;
        copy.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool saved = copy.stageQuality.load() == 2 && ! copy.stageWindowed.load();
        proc.stageQuality.store (0);
        proc.stageWindowed.store (true);
        check (fixedPercent == 50 && img.getWidth() == viewW && img.getHeight() == viewH && viewW >= 959 && autoPercent >= 50 && saved,
               "plein ecran QUALITE 50 % : calcul a " + juce::String (fixedPercent) + " %, image " + juce::String (img.getWidth()) + "x"
                   + juce::String (img.getHeight()) + " (vue " + juce::String (viewW) + "x" + juce::String (viewH) + ") ; AUTO ici : "
                   + juce::String (autoPercent) + " % (" + juce::String (frames) + " images) ; session " + (saved ? "OK" : "PERDUE"));
    }
    // Transitions entre scènes / looks : fondu calé sur le tempo, coupe nette en CUT
    {
        auto shot = [&] (const juce::String& name)
        {
            const auto file = outDir.getChildFile (name);
            view.requestCapture (file);
            for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                pump (20);
            return file.existsAsFile();
        };
        setP (proc, "transition", 1.0f); // FADE BEAT
        setP (proc, "scene", 0.0f);
        pump (800);
        const int t0 = view.transitionsStarted.load();
        setP (proc, "scene", 2.0f);
        pump (60);
        const float mid = view.transitionShown.load();
        const int mode = view.transitionModeShown.load();
        bool shots = shot ("prism-transition-fade.png");
        pump (1500); // un temps à 170 BPM = 0,35 s
        const float after = view.transitionShown.load();
        setP (proc, "transition", 4.0f); // IRIS
        setP (proc, "scene", 5.0f);
        pump (100);
        shots = shot ("prism-transition-iris.png") && shots;
        pump (1500);
        setP (proc, "transition", 0.0f); // CUT
        const int t1 = view.transitionsStarted.load();
        setP (proc, "scene", 0.0f);
        pump (300);
        const bool cut = view.transitionsStarted.load() == t1 && view.transitionShown.load() == 0.0f;
        setP (proc, "transition", 1.0f);
        check (view.transitionsStarted.load() - t0 == 2 && mid > 0.05f && mode == 1 && after == 0.0f && cut && shots,
               "transitions : FADE BEAT " + juce::String (mid, 2) + " juste apres le changement, fini en un temps ; IRIS ; CUT net");
    }

    // FAISCEAUX : les faisceaux suivent les vraies lumières quand il y en a, sinon 6 faisceaux inventés
    {
        setP (proc, "scene", (float) PrismAudioProcessor::beamsScene);
        pump (600);
        const bool own = view.beamsShown.load() == 6 && ! view.beamsFromLights.load();
        std::array<PrismAudioProcessor::Beam, 3> beams;
        const juce::uint32 cols[] = { 0xffff2020, 0xff20ff40, 0xff3070ff };
        for (int i = 0; i < 3; ++i)
            beams[(size_t) i] = { 0.3f + 0.2f * (float) i, (float) (i - 1) * 0.35f, 0.08f, 1.0f, cols[i] };
        for (int k = 0; k < 10; ++k)
        {
            proc.setBeams (beams.data(), 3);
            pump (50);
        }
        const bool fromLights = view.beamsShown.load() == 3 && view.beamsFromLights.load();
        const auto file = outDir.getChildFile ("prism-faisceaux-lyres.png");
        proc.setBeams (beams.data(), 3);
        view.requestCapture (file);
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (20);
        check (own && fromLights && file.existsAsFile(), "FAISCEAUX : 6 faisceaux sans lumieres, 3 faisceaux qui suivent les lyres");
    }

    // Message du téléphone par-dessus l'image
    {
        setP (proc, "scene", 0.0f);
        proc.showMessage ("Joyeux anniversaire Julie", 0.0);
        pump (500);
        const bool shown = view.messageShown.load();
        const auto file = outDir.getChildFile ("prism-message.png");
        view.requestCapture (file);
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (20);
        proc.showMessage ({}, 0.0);
        pump (300);
        check (shown && ! view.messageShown.load() && file.existsAsFile(), "message du telephone affiche puis efface");
    }

    // FRACTAL : le zoom avance sans fin (il ne s'arrête jamais sur une limite de précision) et la forme change au drop
    {
        setP (proc, "scene", (float) PrismAudioProcessor::fractalScene);
        pump (300);
        const double depth0 = view.fractalDepth.load();
        const int shape0 = view.fractalShown.load();
        pump (3000);
        const double depth1 = view.fractalDepth.load();
        check (view.shownScene.load() == prism::fractal && shape0 >= 0 && shape0 < prism::numFractals && depth1 - depth0 > 0.5,
               "FRACTAL : zoom x" + juce::String (std::exp (depth1 - depth0), 1) + " en 3 s, forme " + juce::String (shape0));
    }
    // BOUNCE : l'objet rebondit (couleur nouvelle à chaque rebond, jamais hors de l'écran), vise un coin après un drop
    {
        auto shot = [&] (const juce::String& name)
        {
            const auto file = outDir.getChildFile (name);
            view.requestCapture (file);
            for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                pump (50);
            return file.existsAsFile();
        };
        {
            const auto logo = prism::VisualView::renderBounceLogo();
            auto logoFile = outDir.getChildFile ("prism-bounce-logo.png");
            logoFile.deleteFile();
            juce::FileOutputStream os (logoFile);
            juce::PNGImageFormat().writeImageToStream (logo, os);
        }
        setP (proc, "scene", (float) PrismAudioProcessor::bounceScene);
        setP (proc, "speed", 1.0f);
        setP (proc, "bouncesrc", 0.0f);
        pump (300);
        const int hits0 = view.bounceHits.load();
        juce::Array<int> colours;
        float maxX = 0.0f, maxY = 0.0f;
        for (int k = 0; k < 120; ++k)
        {
            pump (50);
            colours.addIfNotAlreadyThere (view.bounceColourShown.load());
            maxX = juce::jmax (maxX, std::abs (view.bounceXShown.load()));
            maxY = juce::jmax (maxY, std::abs (view.bounceYShown.load()));
        }
        const int hits = view.bounceHits.load() - hits0;
        check (view.shownScene.load() == prism::bounce && hits >= 2 && colours.size() >= 3 && maxY <= 1.0f && maxX <= (float) view.getWidth() / (float) juce::jmax (1, view.getHeight()),
               "BOUNCE : " + juce::String (hits) + " rebonds en 6 s, " + juce::String (colours.size()) + " couleurs, x max "
                   + juce::String (maxX, 2) + ", y max " + juce::String (maxY, 2));
        // Tout l'écran est parcouru : 4 x 3 zones, en 20 s
        {
            std::array<bool, 12> zones {};
            for (int k = 0; k < 400; ++k)
            {
                pump (50);
                const float zx = view.bounceXShown.load() / juce::jmax (0.1f, maxX), zy = view.bounceYShown.load() / juce::jmax (0.1f, maxY);
                zones[(size_t) (juce::jlimit (0, 3, (int) ((zx + 1.0f) * 2.0f)) + 4 * juce::jlimit (0, 2, (int) ((zy + 1.0f) * 1.5f)))] = true;
            }
            const int seen = (int) std::count (zones.begin(), zones.end(), true);
            check (seen >= 11, "BOUNCE : " + juce::String (seen) + " zones de l'ecran sur 12 parcourues en 20 s");
        }
        // Drop : la trajectoire suivante vise un coin -> bonus
        const int corners0 = view.cornerHits.load();
        proc.dropCount.fetch_add (1);
        bool cornerShot = false;
        // Jusqu'à 40 s : sur une machine lente (CI, rendu logiciel), l'image saccade et le temps de l'objet
        // avance moins vite que l'horloge (pas d'image plafonné à 0,1 s) ; on s'arrête dès le coin touché
        for (int k = 0; k < 800 && view.cornerHits.load() == corners0; ++k)
            pump (50);
        if (view.cornerHits.load() > corners0)
        {
            pump (350);
            cornerShot = shot ("prism-bounce-corner.png");
        }
        check (view.cornerHits.load() > corners0 && cornerShot, "BOUNCE : coin touche apres le drop (bonus), " + juce::String (view.cornerHits.load() - corners0) + " coin(s)");
        // Les trois sources : le logo, le texte en cours, l'image en cours
        setP (proc, "bouncesrc", 1.0f);
        pump (1500);
        bool sources = shot ("prism-bounce-text.png");
        setP (proc, "bouncesrc", 2.0f);
        proc.jumpToImage.store (0);
        pump (1500);
        sources = shot ("prism-bounce-image.png") && sources;
        check (sources, "BOUNCE : captures TEXT et IMAGE");
        setP (proc, "bouncesrc", 0.0f);
        setP (proc, "speed", 0.5f);
    }
    // Effets d'image (sur la photo) puis le calque (le logo PNG transparent) sur le tunnel
    {
        const char* fxNames[] = { "pulse", "liquid", "kaleido", "glitch", "halftone" };
        setP (proc, "scene", (float) PrismAudioProcessor::imageScene);
        setP (proc, "imgchange", 3.0f); // ON DROP : pas de changement d'image pendant les captures
        proc.jumpToImage.store (0);
        for (int fx = 0; fx < 5; ++fx)
        {
            setP (proc, "imgfx", (float) fx);
            pump (1200);
            const auto file = outDir.getChildFile (juce::String ("prism-image-") + fxNames[fx] + ".png");
            view.requestCapture (file);
            for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                pump (50);
            check (file.existsAsFile() && view.shownImage.load() == 0, juce::String ("capture image ") + fxNames[fx]);
        }
        // MOSAIC : l'image en grille de vignettes (fixe 4x4, puis BEAT qui change sur les kicks)
        {
            setP (proc, "imgfx", 6.0f);
            setP (proc, "mosgrid", 3.0f); // 4x4
            setP (proc, "mosmove", 0.0f);
            pump (1200);
            check (view.mosaicTilesNow() == 4.0f, "MOSAIC 4x4 : " + juce::String (view.mosaicTilesNow()) + " vignettes par cote");
            setP (proc, "mosgrid", 0.0f); // BEAT
            setP (proc, "speed", 1.0f);   // a chaque kick
            juce::Array<float> seen;
            for (int k = 0; k < 40; ++k)
            {
                pump (50);
                seen.addIfNotAlreadyThere (view.mosaicTilesNow());
            }
            check (seen.contains (2.0f) && seen.contains (4.0f) && seen.contains (8.0f),
                   "MOSAIC BEAT : la grille passe par 2x2, 4x4 et 8x8 sur les kicks (" + juce::String (seen.size()) + " tailles vues)");
            setP (proc, "speed", 0.5f);
            const char* moveNames[] = { "still", "scroll", "spin", "wave" };
            setP (proc, "mosgrid", 3.0f);
            for (int m = 0; m < 4; ++m)
            {
                setP (proc, "mosmove", (float) m);
                setP (proc, "mosmirror", m == 3 ? 1.0f : 0.0f);
                pump (700);
                const auto file = outDir.getChildFile (juce::String ("prism-image-mosaic-") + moveNames[m] + ".png");
                view.requestCapture (file);
                for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                    pump (50);
                check (file.existsAsFile() && view.shownImage.load() == 0, juce::String ("capture mosaic ") + moveNames[m]);
            }
            setP (proc, "mosgrid", 0.0f);
            setP (proc, "mosmove", 1.0f);
            setP (proc, "mosmirror", 0.0f);
        }
        setP (proc, "imgfx", 0.0f);
        // Clic sur la 2e vignette
        proc.jumpToImage.store (1);
        pump (900);
        check (view.shownImage.load() == 1, "clic sur la vignette 2 -> image 2 affichee");
        // SOUS-DOSSIER : le diaporama ne tourne que sur les images du sous-dossier du look, changement instantané
        {
            const auto previousFolder = proc.getImageFolder();
            proc.setImageFolder (treeDir.getFullPathName()); // racine, DESSINS ANIMES (1), PAYSAGES (2 et 3)
            waitLoaded (proc);
            setP (proc, "imgchange", 0.0f); // toutes les 4 mesures
            setP (proc, "imgfolder", 2.0f);
            juce::Array<int> seenPaysages;
            for (int k = 0; k < 60; ++k)
            {
                pump (200);
                seenPaysages.addIfNotAlreadyThere (view.shownImage.load());
            }
            // Capture de l'interface : SOUS-DOSSIER sur PAYSAGES, vignettes des autres sous-dossiers assombries
            juce::Desktop::getInstance().getMainMouseSource().setScreenPosition ({ 0.0f, 0.0f }); // pas de bulle d'aide
            pump (800);
            {
                const auto shotFile = outDir.getChildFile ("prism-ui-sous-dossier.png");
                shotFile.deleteFile();
                juce::FileOutputStream os (shotFile);
                juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), os);
            }
            setP (proc, "imgfolder", 1.0f);
            pump (150);
            const int cartoon = view.shownImage.load();
            setP (proc, "imgfolder", 0.0f);
            juce::Array<int> seenAll;
            for (int k = 0; k < 120; ++k)
            {
                pump (200);
                seenAll.addIfNotAlreadyThere (view.shownImage.load());
            }
            seenPaysages.sort();
            check (seenPaysages == juce::Array<int> { 2, 3 } && cartoon == 1 && seenAll.size() >= 3,
                   "SOUS-DOSSIER PAYSAGES : images vues " + juce::String (seenPaysages.size()) + " (2 et 3 seulement), DESSINS ANIMES : image "
                       + juce::String (cartoon + 1) + " tout de suite, TOUS : " + juce::String (seenAll.size()) + " images");
            // Vignette cliquée hors du sous-dossier : montrée quand même
            setP (proc, "imgfolder", 2.0f);
            setP (proc, "imgchange", 3.0f);
            proc.jumpToImage.store (0);
            pump (300);
            check (view.shownImage.load() == 0, "SOUS-DOSSIER : clic sur une vignette d'un autre sous-dossier -> affichee quand meme");
            setP (proc, "imgfolder", 0.0f);
            proc.setImageFolder (previousFolder);
            waitLoaded (proc);
            proc.jumpToImage.store (1);
            pump (300);
        }
        setP (proc, "scene", 0.0f);
        setP (proc, "overlay", 1.0f);
        setP (proc, "ovsize", 0.5f);
        pump (1500);
        view.requestCapture (outDir.getChildFile ("prism-overlay.png"));
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
        setP (proc, "overlay", 0.0f);
        setP (proc, "imgchange", 1.0f);
    }

    // CLIPS : lecture, vitesses, coupes au rythme, drop, teinte et mélange avec les scènes
    if (haveClip)
    {
        auto capture = [&] (const juce::String& name)
        {
            const auto file = outDir.getChildFile (name);
            view.requestCapture (file);
            for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                pump (50);
            return file.existsAsFile();
        };
        proc.setImageFolder (clipDir.getFullPathName());
        for (int k = 0; k < 1500 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
            pump (20);
        setP (proc, "scene", (float) PrismAudioProcessor::imageScene);
        setP (proc, "imgchange", 3.0f);
        setP (proc, "image", 1.0f); // le clip
        setP (proc, "imgfx", 0.0f);
        setP (proc, "clipcut", 0.0f);
        setP (proc, "clipspeed", 1.0f); // 1X
        pump (600);
        // Vitesse : la position avance au rythme du clip (1X), deux fois moins vite en 1/2X
        auto advance = [&] (double ms)
        {
            int last = view.clipFrameShown.load(), total = 0;
            const double end = juce::Time::getMillisecondCounterHiRes() + ms;
            while (juce::Time::getMillisecondCounterHiRes() < end)
            {
                pump (20);
                const int f = view.clipFrameShown.load();
                int d = f - last;
                if (d < -60) d += 120; // le clip boucle
                if (d > 60) d -= 120;
                total += d;
                last = f;
            }
            return total;
        };
        const int normal = advance (1000);
        setP (proc, "clipspeed", 2.0f); // 1/2X
        pump (200);
        const int half = advance (1000);
        setP (proc, "clipspeed", 4.0f); // BOUNCE : une mesure dans chaque sens
        float minRate = 1.0f;
        for (int k = 0; k < 120; ++k)
        {
            pump (25);
            minRate = juce::jmin (minRate, view.clipRateShown.load());
        }
        check (view.shownImage.load() == 0 && normal > 22 && normal < 40 && half > 9 && half < 21 && minRate < -0.5f
                   && view.clipDecodeMs.load() < 15.0,
               "clips : lecture 1X " + juce::String (normal) + " images/s (30), 1/2X " + juce::String (half) + ", BOUNCE en arriere, decodage "
                   + juce::String (view.clipDecodeMs.load(), 1) + " ms");
        // TEMPO : pompe sur les kicks, ralenti au break (plus de kick)
        setP (proc, "clipspeed", 0.0f);
        float maxRate = 0.0f;
        for (int k = 0; k < 60; ++k)
        {
            pump (25);
            maxRate = juce::jmax (maxRate, view.clipRateShown.load());
        }
        music.gain = 0.0f;
        pump (2500);
        const float breakRate = view.clipRateShown.load();
        music.gain = 1.0f;
        pump (1500);
        check (maxRate > 1.6f && breakRate < 0.6f, "clips TEMPO : " + juce::String (maxRate, 2) + "x sur le kick, " + juce::String (breakRate, 2)
                                                        + "x au break");
        // Coupes : un saut à chaque kick, puis à chaque mesure
        setP (proc, "clipcut", 1.0f);
        pump (200);
        const int c0 = view.clipCutsShown.load();
        const auto k0 = proc.features.kickCount.load();
        pump (2000);
        const int kickCuts = view.clipCutsShown.load() - c0;
        const int kicks = (int) (proc.features.kickCount.load() - k0);
        setP (proc, "clipcut", 3.0f); // BAR
        pump (200);
        const int c1 = view.clipCutsShown.load();
        pump (2900); // ~2 mesures à 170 BPM
        const int barCuts = view.clipCutsShown.load() - c1;
        check (kicks > 3 && std::abs (kickCuts - kicks) <= 1 && barCuts >= 1 && barCuts <= 3,
               "clips CUT : " + juce::String (kickCuts) + " sauts pour " + juce::String (kicks) + " kicks, " + juce::String (barCuts) + " en 2 mesures (BAR)");
        setP (proc, "clipcut", 0.0f);
        // Drop : le clip repart du début, en négatif pendant un temps
        {
            setP (proc, "safe", 0.0f);
            music.gain = 0.0f;
            pump (2000);
            music.gain = 1.0f;
            float strobe = 0.0f;
            int frameAtDrop = 1000;
            for (int k = 0; k < 60; ++k)
            {
                pump (10);
                if (view.clipStrobeShown.load() > 0.5f)
                {
                    strobe = 1.0f;
                    frameAtDrop = juce::jmin (frameAtDrop, view.clipFrameShown.load());
                }
            }
            pump (1000);
            setP (proc, "safe", 1.0f);
            check (strobe > 0.5f && frameAtDrop < 10 && view.clipStrobeShown.load() < 0.5f,
                   "clips DROP : relance au debut (image " + juce::String (frameAtDrop) + "), negatif puis retour a la normale");
        }
        // Captures : effets, teinte, calque SCREEN et MASK sur les scènes
        setP (proc, "clipspeed", 1.0f);
        setP (proc, "imgfx", 2.0f); // KALEIDO
        pump (900);
        bool shots = capture ("prism-clip-kaleido.png");
        setP (proc, "imgfx", 3.0f); // GLITCH
        setP (proc, "tint", 0.8f);
        pump (900);
        shots = capture ("prism-clip-glitch-tint.png") && shots;
        setP (proc, "tint", 0.0f);
        setP (proc, "imgfx", 0.0f);
        setP (proc, "overlay", 1.0f);
        setP (proc, "ovopacity", 0.8f);
        setP (proc, "scene", 5.0f); // LASERS
        setP (proc, "ovblend", 1.0f);
        pump (1200);
        shots = capture ("prism-clip-screen-lasers.png") && shots;
        setP (proc, "scene", (float) PrismAudioProcessor::fractalScene);
        setP (proc, "ovblend", 2.0f);
        setP (proc, "ovopacity", 1.0f);
        pump (1200);
        shots = capture ("prism-clip-mask-fractal.png") && shots;
        check (shots, "captures des clips (KALEIDO, GLITCH + TINT, calque SCREEN sur LASERS, MASK sur FRACTAL)");
        setP (proc, "overlay", 0.0f);
        // COULEUR : N&B, SEPIA, NEGATIF, DUOTONE, saturation et contraste sur le clip
        {
            setP (proc, "scene", (float) PrismAudioProcessor::imageScene);
            setP (proc, "imgfx", 0.0f); // PULSE
            // Écart moyen entre canaux (0 = gris) et luminosité moyenne d'une capture
            auto measure = [&] (const juce::String& name, double& chroma, double& light)
            {
                chroma = light = -1.0;
                if (! capture (name))
                    return;
                const auto img = juce::ImageFileFormat::loadFrom (outDir.getChildFile (name));
                if (! img.isValid())
                    return;
                double c = 0.0, l = 0.0;
                int n = 0;
                for (int y = 0; y < img.getHeight(); y += 4)
                    for (int x = 0; x < img.getWidth(); x += 4)
                    {
                        const auto px = img.getPixelAt (x, y);
                        const int r = px.getRed(), g = px.getGreen(), b = px.getBlue();
                        c += std::abs (r - g) + std::abs (g - b) + std::abs (b - r);
                        l += (r + g + b) / 3.0;
                        ++n;
                    }
                chroma = c / juce::jmax (1, n);
                light = l / juce::jmax (1, n);
            };
            double c0, l0, cBw, lBw, cSat0, lSat0, cNeg, lNeg, cHi, lHi;
            setP (proc, "clipspeed", 0.0f);
            setP (proc, "image", 2.0f); // la photo : une image fixe, mesures comparables
            pump (900);
            measure ("prism-colour-off.png", c0, l0);
            setP (proc, "cfx", 1.0f); // N&B
            pump (900);
            measure ("prism-colour-nb.png", cBw, lBw);
            setP (proc, "cfx", 2.0f); // SEPIA
            pump (900);
            bool shots2 = capture ("prism-colour-sepia.png");
            setP (proc, "cfx", 3.0f); // NEGATIF
            pump (900);
            measure ("prism-colour-negatif.png", cNeg, lNeg);
            // NEGATIF : écart moyen pixel à pixel avec la capture sans effet (la lumière moyenne peut rester proche)
            {
                const auto a = juce::ImageFileFormat::loadFrom (outDir.getChildFile ("prism-colour-off.png"));
                const auto b = juce::ImageFileFormat::loadFrom (outDir.getChildFile ("prism-colour-negatif.png"));
                double d = 0.0;
                int n = 0;
                if (a.isValid() && b.isValid() && a.getBounds() == b.getBounds())
                    for (int y = 0; y < a.getHeight(); y += 4)
                        for (int x = 0; x < a.getWidth(); x += 4)
                        {
                            const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
                            d += (std::abs (p.getRed() - q.getRed()) + std::abs (p.getGreen() - q.getGreen()) + std::abs (p.getBlue() - q.getBlue())) / 3.0;
                            ++n;
                        }
                lNeg = n > 0 ? d / n : -1.0;
            }
            setP (proc, "cfx", 4.0f); // DUOTONE
            pump (900);
            shots2 = capture ("prism-colour-duotone.png") && shots2;
            setP (proc, "cfx", 0.0f);
            setP (proc, "csat", 0.0f);
            pump (900);
            measure ("prism-colour-sat0.png", cSat0, lSat0);
            setP (proc, "csat", 0.5f);
            setP (proc, "ccontrast", 1.0f);
            pump (900);
            measure ("prism-colour-contrast.png", cHi, lHi);
            setP (proc, "ccontrast", 0.5f);
            // BLUR : la netteté (écart au carré entre pixels voisins) baisse dans les trois modes. Au carré, car un flou
            // étale un bord sans changer la somme de ses écarts : l'écart simple ne baissait que de ~10 %, trop près du seuil.
            // L'image bouge avec la musique (clip, PULSE, kicks) : mesurer « net » une fois pour toutes puis chaque mode
            // plus tard comparait des instants différents (échecs au hasard sur une machine lente). Chaque prise floue
            // est donc comparée à une prise nette faite juste avant, 6 paires par mode.
            auto sharpness = [&] (const juce::String& name)
            {
                if (! capture (name))
                    return -1.0;
                // réduite au tiers : le grain et les lignes d'écran ne comptent plus
                auto img = juce::ImageFileFormat::loadFrom (outDir.getChildFile (name));
                img = img.rescaled (juce::jmax (1, img.getWidth() / 3), juce::jmax (1, img.getHeight() / 3), juce::Graphics::highResamplingQuality);
                double d = 0.0;
                int n = 0;
                for (int y = 0; y < img.getHeight(); ++y)
                    for (int x = 0; x + 1 < img.getWidth(); ++x)
                    {
                        const double e = img.getPixelAt (x, y).getBrightness() - img.getPixelAt (x + 1, y).getBrightness();
                        d += e * e;
                        ++n;
                    }
                return n > 0 ? d / n : -1.0;
            };
            double sharp[3] {}, blurred[3] {};
            bool blurShots = true;
            const char* blurNames[] = { "motion", "kick", "bass" };
            for (int m = 0; m < 3; ++m)
            {
                setP (proc, "blurmode", (float) m);
                for (int k = 0; k < 6; ++k)
                {
                    setP (proc, "blur", 0.0f);
                    pump (150);
                    const double a = sharpness ("prism-blur-off.png");
                    setP (proc, "blur", 1.0f);
                    pump (150);
                    const double b = sharpness (juce::String ("prism-blur-") + blurNames[m] + ".png");
                    blurShots = blurShots && a > 0.0 && b >= 0.0;
                    sharp[m] += a / 6.0;
                    blurred[m] += b / 6.0;
                }
            }
            setP (proc, "blur", 0.0f);
            setP (proc, "blurmode", 0.0f);
            std::printf ("  flou (net > flou) : MOTION %.5f > %.5f | KICK %.5f > %.5f | BASS %.5f > %.5f\n",
                         sharp[0], blurred[0], sharp[1], blurred[1], sharp[2], blurred[2]);
            check (blurShots && blurred[0] < sharp[0] * 0.8 && blurred[1] < sharp[1] * 0.8 && blurred[2] < sharp[2] * 0.8,
                   "BLUR : l'image est plus floue en MOTION, KICK et BASS");
            setP (proc, "image", 1.0f);
            std::printf ("  couleur : OFF chroma %.1f lum %.1f | N&B %.1f | SAT 0 %.1f | NEGATIF ecart %.1f | CONTRAST+ chroma %.1f\n",
                         c0, l0, cBw, cSat0, lNeg, cHi);
            check (shots2 && c0 > 0.0 && cBw >= 0.0 && cBw < c0 * 0.5 && cSat0 >= 0.0 && cSat0 < c0 * 0.5
                       && lNeg > 30.0 && cHi > c0 * 1.05,
                   "COULEUR : N&B et SAT 0 retirent les couleurs, NEGATIF change la lumiere, CONTRAST les pousse");
        }
        // Interface avec des clips (PRISM_DEMO_CLIPS : un autre dossier de clips pour la capture)
        {
            const auto demoClips = juce::SystemStats::getEnvironmentVariable ("PRISM_DEMO_CLIPS", {});
            if (demoClips.isNotEmpty())
            {
                proc.setImageFolder (demoClips);
                for (int k = 0; k < 3000 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
                    pump (20);
            }
            setP (proc, "scene", (float) PrismAudioProcessor::imageScene);
            setP (proc, "imgfx", 2.0f);
            setP (proc, "palette", 6.0f);
            setP (proc, "tint", 0.6f);
            setP (proc, "clipcut", 2.0f);
            setP (proc, "clipspeed", 0.0f);
            pump (2500);
            auto glFile = outDir.getChildFile ("prism-view-clips.png");
            view.requestCapture (glFile);
            for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                pump (50);
            auto ui = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            if (auto glImg = juce::ImageFileFormat::loadFrom (glFile); glImg.isValid())
            {
                juce::Graphics g (ui);
                g.drawImage (glImg, ed->getLocalArea (&view, view.getLocalBounds()).toFloat());
            }
            const auto uiFile = outDir.getChildFile ("prism-ui-clips.png");
            uiFile.deleteFile();
            juce::FileOutputStream os (uiFile);
            juce::PNGImageFormat().writeImageToStream (ui, os);
            setP (proc, "palette", 0.0f);
            setP (proc, "tint", 0.0f);
            setP (proc, "clipcut", 0.0f);
            setP (proc, "imgfx", 0.0f);
        }
        // Interface avec un dossier de photos (PRISM_DEMO_PHOTOS) : bande de vignettes au début puis défilée,
        // et chaque photo telle que Prism la garde en mémoire (redressée, réduite) dans photos-chargees/
        {
            const auto demoPhotos = juce::SystemStats::getEnvironmentVariable ("PRISM_DEMO_PHOTOS", {});
            if (demoPhotos.isNotEmpty())
            {
                const auto previousFolder = proc.getImageFolder();
                proc.setImageFolder (demoPhotos);
                for (int k = 0; k < 3000 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
                    pump (20);
                auto loadedDir = outDir.getChildFile ("photos-chargees");
                loadedDir.createDirectory();
                for (const auto& img : proc.getImages())
                {
                    juce::FileOutputStream os (loadedDir.getChildFile (img->name + ".png"));
                    os.setPosition (0);
                    os.truncate();
                    juce::PNGImageFormat().writeImageToStream (img->image, os);
                }
                ImageStrip* strip = nullptr;
                std::function<void (juce::Component&)> find = [&] (juce::Component& c)
                {
                    for (auto* child : c.getChildren())
                    {
                        if (auto* st = dynamic_cast<ImageStrip*> (child))
                            strip = st;
                        else
                            find (*child);
                    }
                };
                find (*ed);
                setP (proc, "scene", (float) PrismAudioProcessor::imageScene);
                setP (proc, "imgfx", 0.0f);
                setP (proc, "imgchange", 0.0f);
                auto shoot = [&] (const juce::String& name)
                {
                    pump (1500);
                    auto glFile = outDir.getChildFile (name + "-vue.png");
                    view.requestCapture (glFile);
                    for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                        pump (50);
                    auto ui = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                    if (auto glImg = juce::ImageFileFormat::loadFrom (glFile); glImg.isValid())
                    {
                        juce::Graphics g (ui);
                        g.drawImage (glImg, ed->getLocalArea (&view, view.getLocalBounds()).toFloat());
                    }
                    juce::FileOutputStream os (outDir.getChildFile (name + ".png"));
                    os.setPosition (0);
                    os.truncate();
                    juce::PNGImageFormat().writeImageToStream (ui, os);
                };
                proc.showImageNow (4);
                shoot ("prism-ui-photos-debut");
                if (strip != nullptr)
                    strip->scrollTo (strip->maxScroll());
                proc.showImageNow (16);
                shoot ("prism-ui-photos-defilee");
                check (strip != nullptr && strip->maxScroll() > 0.0f && strip->getScroll() > 0.0f,
                       "bande de vignettes : " + juce::String ((int) proc.getImages().size()) + " photos, defilement jusqu'a "
                           + juce::String (strip != nullptr ? strip->getScroll() : 0.0f, 0) + " px");
                proc.setImageFolder (previousFolder);
                for (int k = 0; k < 3000 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
                    pump (20);
            }
        }
        setP (proc, "ovblend", 0.0f);
        setP (proc, "ovopacity", 0.85f);
        setP (proc, "image", 0.0f);
        setP (proc, "imgchange", 1.0f);
        setP (proc, "clipspeed", 0.0f);
        proc.setImageFolder (imageDir.getFullPathName());
        for (int k = 0; k < 200 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::loading; ++k)
            pump (20);
    }

    // Caméra en direct dans les visuels : scène IMAGE, gel au rythme (CUT), calque SCREEN
    {
        auto capture = [&] (const juce::String& name)
        {
            const auto file = outDir.getChildFile (name);
            view.requestCapture (file);
            for (int k = 0; k < 40 && ! view.captureDone(); ++k)
                pump (50);
            return file.existsAsFile();
        };
        setP (proc, "scene", (float) PrismAudioProcessor::imageScene);
        setP (proc, "imgfx", 0.0f);
        setP (proc, "clipcut", 0.0f);
        setP (proc, "camera", 1.0f);
        pump (1200);
        const int f0 = view.cameraFramesShown.load();
        pump (1000);
        const int live = view.cameraFramesShown.load() - f0;
        setP (proc, "clipcut", 3.0f); // BAR : l'image ne change qu'à chaque mesure
        pump (300);
        const int f1 = view.cameraFramesShown.load();
        pump (2900); // ~2 mesures à 170 BPM
        const int frozen = view.cameraFramesShown.load() - f1;
        setP (proc, "clipcut", 0.0f);
        setP (proc, "imgfx", 2.0f);
        pump (800);
        bool shots = capture ("prism-camera-kaleido.png");
        {
            // Interface avec la caméra allumée
            auto ui = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            if (auto glImg = juce::ImageFileFormat::loadFrom (outDir.getChildFile ("prism-camera-kaleido.png")); glImg.isValid())
            {
                juce::Graphics g (ui);
                g.drawImage (glImg, ed->getLocalArea (&view, view.getLocalBounds()).toFloat());
            }
            const auto uiFile = outDir.getChildFile ("prism-ui-camera.png");
            uiFile.deleteFile();
            juce::FileOutputStream os (uiFile);
            juce::PNGImageFormat().writeImageToStream (ui, os);
        }
        setP (proc, "imgfx", 0.0f);
        setP (proc, "scene", 5.0f);
        setP (proc, "overlay", 1.0f);
        setP (proc, "ovblend", 1.0f);
        pump (1000);
        shots = capture ("prism-camera-screen-lasers.png") && shots;
        const bool shown = view.cameraShown.load();
        setP (proc, "overlay", 0.0f);
        setP (proc, "ovblend", 0.0f);
        setP (proc, "camera", 0.0f);
        pump (800);
        check (shown && live >= 15 && frozen >= 1 && frozen <= 3 && shots && ! view.cameraShown.load() && FakeCamera::alive.load() == 0,
               "camera dans les visuels : " + juce::String (live) + " images/s, " + juce::String (frozen)
                   + " images en 2 mesures avec CUT BAR, KALEIDO, calque SCREEN sur LASERS, eteinte");
    }
    prism::cameraListOverride() = nullptr;
    prism::cameraOpenOverride() = nullptr;

    // Texte par-dessus le tunnel
    setP (proc, "scene", 0.0f);
    setP (proc, "textover", 1.0f);
    pump (1200);
    view.requestCapture (outDir.getChildFile ("prism-textover.png"));
    for (int k = 0; k < 40 && ! view.captureDone(); ++k)
        pump (50);
    setP (proc, "textover", 0.0f);

    // Mapping vidéo (plein écran) : surface en trapèze ; noir autour, image dedans ; réglage (poignées) ; sauvegarde
    {
        setP (proc, "scene", 0.0f);
        setP (proc, "fade", 1.0f);
        view.mappingOutput = true;
        const float corners[8] = { 0.30f, 0.15f, 0.85f, 0.25f, 0.80f, 0.85f, 0.20f, 0.75f };
        for (size_t i = 0; i < 8; ++i)
            proc.mapCorners[i].store (corners[i]);
        pump (1200);
        const auto file = outDir.getChildFile ("prism-mapping.png");
        view.requestCapture (file);
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
        const auto img = juce::ImageFileFormat::loadFrom (file);
        auto brightness = [&img] (float x, float y)
        {
            float sum = 0.0f;
            for (int dy = -3; dy <= 3; ++dy)
                for (int dx = -3; dx <= 3; ++dx)
                    sum += img.getPixelAt (juce::roundToInt (x * (float) img.getWidth()) + dx, juce::roundToInt (y * (float) img.getHeight()) + dy).getBrightness();
            return sum / 49.0f;
        };
        // Dehors : coins de l'écran, au-dessus du bord haut ; dedans : vers le centre de la surface
        const float outside = std::max ({ brightness (0.05f, 0.05f), brightness (0.95f, 0.95f), brightness (0.55f, 0.08f), brightness (0.1f, 0.5f) });
        float inside = 0.0f;
        for (auto [x, y] : { std::pair { 0.45f, 0.45f }, std::pair { 0.6f, 0.55f }, std::pair { 0.5f, 0.65f }, std::pair { 0.4f, 0.35f } })
            inside = std::max (inside, brightness (x, y));
        proc.mapEditing.store (true);
        pump (600);
        view.requestCapture (outDir.getChildFile ("prism-mapping-reglage.png"));
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
        proc.mapEditing.store (false);
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        proc.resetMapping();
        const bool reset = ! proc.mappingActive();
        proc.setStateInformation (state.getData(), (int) state.getSize());
        const bool saved = proc.mappingActive() && std::abs (proc.mapCorners[4].load() - 0.80f) < 1.0e-3f;
        proc.resetMapping();
        view.mappingOutput = false;
        check (img.isValid() && outside < 0.01f && inside > 0.05f && reset && saved,
               "mapping 4 coins : noir autour (" + juce::String (outside, 3) + "), image dedans (" + juce::String (inside, 3) + "), sauvegarde");
    }

    // Lasers à d'autres moments (les figures changent toutes les 2 mesures)
    setP (proc, "scene", (float) prism::lasers);
    for (int shot = 1; shot <= 3; ++shot)
    {
        pump (2900);
        view.requestCapture (outDir.getChildFile ("prism-lasers-" + juce::String (shot) + ".png"));
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
    }
    setP (proc, "scene", (float) prism::kaleido);

    for (int pal : { 1, 2, 3, 6 }) // quelques palettes sur le kaléidoscope (6 = MULTI)
    {
        setP (proc, "palette", (float) pal);
        pump (1500);
        view.requestCapture (outDir.getChildFile ("prism-kaleido-palette" + juce::String (pal) + ".png"));
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
    }
    setP (proc, "palette", 0.0f);

    // Interface complète : capture des contrôles + image OpenGL collée à sa place (3 looks, le 2e actif)
    {
        const int lookScenes[] = { prism::tunnel, prism::lasers, prism::kaleido };
        const int lookPalettes[] = { 0, 3, 6 };
        for (int k = 0; k < 3; ++k)
        {
            setP (proc, "scene", (float) lookScenes[k]);
            setP (proc, "palette", (float) lookPalettes[k]);
            proc.storeLook (k + 1);
        }
        setP (proc, "palette", 0.0f);
        setP (proc, "scene", (float) PrismAudioProcessor::autoScene);
        proc.selectLook (2);
        pump (2000);
        auto glFile = outDir.getChildFile ("prism-view.png");
        view.requestCapture (glFile);
        for (int k = 0; k < 40 && ! view.captureDone(); ++k)
            pump (50);
        auto ui = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto glImg = juce::ImageFileFormat::loadFrom (glFile);
        if (glImg.isValid())
        {
            juce::Graphics g (ui);
            g.drawImage (glImg, ed->getLocalArea (&view, view.getLocalBounds()).toFloat());
        }
        juce::FileOutputStream os (outDir.getChildFile ("prism-ui.png"));
        os.setPosition (0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream (ui, os);
        proc.selectLook (0);
        for (int k = 1; k <= 3; ++k)
            proc.clearLook (k);
    }

    // Fenêtre plein écran : elle s'ouvre sur l'écran, rend des images, se referme proprement
    {
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->logicalBounds.toNearestInt();
        bool closed = false;
        auto stageWin = std::make_unique<StageWindow> (proc, area, [&closed] { closed = true; });
        // Rendu logiciel de la CI (llvmpipe) : une image 1920x1080 peut prendre 0,5 s, on attend jusqu'à 6 s
        pump (1500);
        for (int k = 0; k < 45 && stageWin->view.framesRendered.load() <= 3; ++k)
            pump (100);
        const int frames = stageWin->view.framesRendered.load();
        stageWin->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (frames > 3 && closed && stageWin->getWidth() == area.getWidth(),
               "plein ecran " + juce::String (area.getWidth()) + "x" + juce::String (area.getHeight()) + " : " + juce::String (frames)
                   + " images, Echap ferme");
        stageWin.reset();
        pump (200);
    }

    // Vidéo : une prise de 6 s (TUNNEL, puis LOOK 1 = RETRO, puis KALEIDO), exportée image par image.
    // Hors Windows, l'encodeur passe par ffmpeg : sans lui, le test est sauté.
    const bool canEncode =
       #if JUCE_WINDOWS
        true;
       #else
        std::system ("ffmpeg -version > /dev/null 2>&1") == 0;
       #endif
    if (! canEncode)
        std::cout << "export video : ffmpeg absent, test saute\n";
    else
    {
        PrismAudioProcessor tp;
        FakePlayHead th;
        TestMusic tm;
        tp.setPlayHead (&th);
        tp.setPlayConfigDetails (2, 2, sr, block);
        tp.prepareToPlay (sr, block);
        tp.setNonRealtime (true); // comme pendant « Exporter audio » d'Ableton
        tp.recorder.setFolder (outDir.getChildFile ("take-test"));
        tp.setText ("HARDCORE;NIGHT");
        setP (tp, "scene", (float) prism::retro);
        setP (tp, "palette", 3.0f);
        tp.storeLook (1);
        setP (tp, "scene", (float) prism::tunnel);
        setP (tp, "palette", 0.0f);
        const bool armed = tp.recorder.arm (tp.getParameterIds());
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        // Ableton à l'arrêt : la prise attend la lecture
        th.playing = false;
        tm.render (buf, 0);
        tp.processBlock (buf, midi);
        const bool waited = tp.recorder.getState() == prism::video::TakeRecorder::State::armed;
        th.playing = true;
        const double seconds = 6.0;
        for (double pos = 0.0; pos < seconds * sr; pos += block)
        {
            if (pos >= 2.0 * sr && pos < 4.0 * sr)
                setP (tp, "look", 1.0f);
            else if (pos >= 4.0 * sr)
            {
                setP (tp, "look", 0.0f);
                setP (tp, "scene", (float) prism::kaleido);
            }
            tm.render (buf, pos);
            th.ppq.store (pos / sr * th.bpm.load() / 60.0);
            tp.processBlock (buf, midi);
        }
        th.playing = false;
        tp.processBlock (buf, midi); // lecture arrêtée : fin de la prise
        for (int k = 0; k < 400 && ! tp.recorder.hasTake(); ++k)
            pump (10);
        const double took = tp.recorder.getSeconds();
        check (armed && waited && tp.recorder.hasTake() && std::abs (took - seconds) < 0.02,
               "prise : demarre avec la lecture, " + juce::String (took, 3) + " s enregistrees (6 s)");

        auto runExport = [&] (const juce::File& file, int w, int h, int fps)
        {
            prism::video::ExportJob::Settings settings { w, h, fps, file };
            prism::video::openExportWindow (tp, settings);
            auto* panel = prism::video::findExportPanel (tp);
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 6000 && panel != nullptr && panel->getJob() != nullptr; ++k)
            {
                const auto st = panel->getJob()->getStatus();
                if (st == prism::video::ExportJob::Status::done || st == prism::video::ExportJob::Status::failed
                    || st == prism::video::ExportJob::Status::cancelled)
                    break;
                pump (20);
            }
            pump (300);
            return std::make_tuple (panel, (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001);
        };

        const auto file = outDir.getChildFile ("prism-video-test.mp4");
        auto [panel, took1] = runExport (file, 320, 180, 30);
        auto* job = panel != nullptr ? panel->getJob() : nullptr;
        const bool done = job != nullptr && job->getStatus() == prism::video::ExportJob::Status::done;
        const int frames = (int) std::ceil (took * 30.0);
        check (done && file.getSize() > 20000 && job->framesEncoded.load() == frames,
               "export MP4 320x180 30 img/s : " + juce::String (job != nullptr ? job->framesEncoded.load() : 0) + " images (" + juce::String (frames) + "), "
                   + juce::String (file.getSize() / 1024) + " Ko en " + juce::String (took1, 1) + " s"
                   + (job != nullptr && job->getError().isNotEmpty() ? " (" + job->getError() + ")" : juce::String()));
        // Calage : chaque image montre la scène du moment de la prise (changements à 2 s et 4 s = images 60 et 120)
        if (panel != nullptr && panel->getView() != nullptr)
        {
            const auto& scenes = panel->getView()->exportScenes;
            int wrong = 0, firstRetro = -1, firstKaleido = -1;
            for (int f = 0; f < (int) scenes.size(); ++f)
            {
                const int expected = f < 60 ? prism::tunnel : (f < 120 ? prism::retro : prism::kaleido);
                if (scenes[(size_t) f] != expected && std::abs (f - 60) > 1 && std::abs (f - 120) > 1)
                    ++wrong;
                if (firstRetro < 0 && scenes[(size_t) f] == prism::retro)
                    firstRetro = f;
                if (firstKaleido < 0 && scenes[(size_t) f] == prism::kaleido)
                    firstKaleido = f;
            }
            check ((int) scenes.size() == frames && wrong == 0 && std::abs (firstRetro - 60) <= 1 && std::abs (firstKaleido - 120) <= 1,
                   "calage image par image : LOOK 1 des l'image " + juce::String (firstRetro) + " (60), KALEIDO des l'image "
                       + juce::String (firstKaleido) + " (120), " + juce::String (wrong) + " image(s) fausse(s)");
        }
        const auto hash1 = job != nullptr ? job->getFrameHash() : 0;

        // ffprobe (s'il est installé) : nombre d'images, taille, piste son AAC
        juce::ChildProcess probe;
        if (done && probe.start ("ffprobe -v error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of csv=p=0 " + file.getFullPathName()))
        {
            const auto out = probe.readAllProcessOutput().trim();
            check (out.contains ("h264,320,180," + juce::String (frames)) && out.contains ("aac"), "ffprobe : " + out.replace ("\n", " / "));
        }

        // Deux exports de la même prise : exactement les mêmes images
        auto [panel2, took2] = runExport (outDir.getChildFile ("prism-video-test2.mp4"), 320, 180, 30);
        const auto hash2 = panel2 != nullptr && panel2->getJob() != nullptr ? panel2->getJob()->getFrameHash() : 1;
        check (hash1 == hash2 && hash1 != 0, "export reproductible (memes images au pixel pres, " + juce::String (took2, 1) + " s)");
        outDir.getChildFile ("prism-video-test2.mp4").deleteFile();
        tp.exportWindow.reset();
    }

    runner.stopThread (2000);
    window.clearContentComponent();
    ed.reset();
    std::cout << (failures == 0 ? "TESTS PRISM OK" : "ECHECS PRISM") << "\n";
    return failures == 0 ? 0 : 2;
}
