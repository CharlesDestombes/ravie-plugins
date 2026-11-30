// PrismRender [dossier de sortie]
// 1. Analyse : son intact, kicks / hats détectés sur une boucle de synthèse (fort et très faible), bandes.
// 2. Visuels (OpenGL, fenêtre réelle) : limite de 3 flashs / s, capture PNG de chaque scène et de l'interface.

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <ravie/ui/EditorShell.h>

#include <iostream>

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
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    auto outDir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    outDir.createDirectory();
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what)
    {
        failures += ok ? 0 : 1;
        std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n";
    };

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
        check (std::abs ((double) k3 - expected) <= expected * 0.12,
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
        bool ok = press ('3', '3') && (int) value ("scene") == 2;
        ok = ok && press (0xe9, 0xe9) && (int) value ("scene") == 1;                // AZERTY : é = 2
        ok = ok && press ('0', '0') && (int) value ("scene") == PrismAudioProcessor::textScene;
        ok = ok && press ('A', 'a') && (int) value ("scene") == PrismAudioProcessor::autoScene;
        ok = ok && press ('P', 'p') && (int) value ("palette") == 1;
        const float speed0 = value ("speed"), int0 = value ("intensity"), trails0 = value ("trails");
        ok = ok && press (juce::KeyPress::rightKey, 0) && value ("speed") > speed0;
        ok = ok && press (juce::KeyPress::downKey, 0) && value ("intensity") < int0;
        ok = ok && press (juce::KeyPress::upKey, 0, juce::ModifierKeys::shiftModifier) && value ("trails") > trails0;
        ok = ok && press ('T', 't') && value ("textover") > 0.5f;
        ok = ok && ! press ('Z', 'z');                                               // touche libre : laissee a Ableton
        check (ok, "raccourcis clavier (dernier retour : " + fb + ")");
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
    proc.setImageFolder (imageDir.getFullPathName());
    waitLoaded (proc);
    {
        const auto imgs = proc.getImages();
        check (imgs.size() == 2 && proc.folderStatus.load() == PrismAudioProcessor::FolderStatus::ready
                   && imgs[0]->image.getWidth() == PrismAudioProcessor::maxImageSide && imgs[0]->name == "01-photo",
               "dossier d'images : " + juce::String ((int) imgs.size()) + " images (le .txt est ignore), photo reduite a "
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
    const char* names[] = { "tunnel", "particles", "kaleido", "scope", "terrain", "lasers", "glitch", "image", "retro", "text" };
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
        setP (proc, "imgfx", 0.0f);
        // Clic sur la 2e vignette
        proc.jumpToImage.store (1);
        pump (900);
        check (view.shownImage.load() == 1, "clic sur la vignette 2 -> image 2 affichee");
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

    // Texte par-dessus le tunnel
    setP (proc, "scene", 0.0f);
    setP (proc, "textover", 1.0f);
    pump (1200);
    view.requestCapture (outDir.getChildFile ("prism-textover.png"));
    for (int k = 0; k < 40 && ! view.captureDone(); ++k)
        pump (50);
    setP (proc, "textover", 0.0f);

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

    // Interface complète : capture des contrôles + image OpenGL collée à sa place
    {
        setP (proc, "scene", (float) PrismAudioProcessor::autoScene);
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
    }

    // Fenêtre plein écran : elle s'ouvre sur l'écran, rend des images, se referme proprement
    {
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->logicalBounds.toNearestInt();
        bool closed = false;
        auto stageWin = std::make_unique<StageWindow> (proc, area, [&closed] { closed = true; });
        pump (1500);
        const int frames = stageWin->view.framesRendered.load();
        stageWin->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (frames > 3 && closed && stageWin->getWidth() == area.getWidth(),
               "plein ecran " + juce::String (area.getWidth()) + "x" + juce::String (area.getHeight()) + " : " + juce::String (frames)
                   + " images, Echap ferme");
        stageWin.reset();
        pump (200);
    }

    runner.stopThread (2000);
    window.clearContentComponent();
    ed.reset();
    std::cout << (failures == 0 ? "TESTS PRISM OK" : "ECHECS PRISM") << "\n";
    return failures == 0 ? 0 : 2;
}
