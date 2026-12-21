#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

#include "VideoDecoder.h"
#include "ImageLoading.h"

#include <cstring>

using ravie::ui::operator""_fr;

juce::AudioProcessorValueTreeState::ParameterLayout PrismAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto number = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> { 0.0f, 1.0f }, def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    };
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scene", 1 }, "Scene", StringArray { "TUNNEL", "PARTICLES", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH", "IMAGE", "RETRO", "TEXT", "FRACTAL", "BOUNCE", "RUBANS", "FAISCEAUX", "AUTO" }, autoScene));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "autobars", 1 }, "Auto Every", StringArray { "4 MESURES", "8 MESURES", "16 MESURES", "32 MESURES", "AU DROP" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "palette", 1 }, "Palette",
                                                        StringArray { "RAVIE", "ACID", "ICE", "FIRE", "TOXIC", "MONO", "MULTI" }, 0));
    number ("sens", "Sensitivity", 0.5f);
    number ("speed", "Speed", 0.5f);
    number ("trails", "Trails", 0.5f);
    number ("intensity", "Intensity", 0.7f);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "safe", 1 }, "Flash Safe", true));

    // Images
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgfx", 1 }, "Image FX",
                                                        StringArray { "PULSE", "LIQUID", "KALEIDO", "GLITCH", "HALFTONE", "MIX", "MOSAIC" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgchange", 1 }, "Image Change",
                                                        StringArray { "4 MESURES", "8 MESURES", "16 MESURES", "AU DROP" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgfit", 1 }, "Image Fit", StringArray { "REMPLIR", "ENTIER" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "overlay", 1 }, "Overlay", false));
    number ("ovsize", "Overlay Size", 0.35f);
    number ("ovopacity", "Overlay Opacity", 0.85f);

    // Texte libre (le texte lui-même est gardé dans la session, pas dans un paramètre)
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "textover", 1 }, "Text Overlay", false));

    // Mise en scène (v5) : tout s'automatise dans Ableton
    number ("hue", "Hue Shift", 0.0f);
    number ("fade", "Fade", 1.0f);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "textline", 1 }, "Text Line",
                                                        StringArray { "1", "2", "3", "4", "5", "6", "7", "8" }, 0));
    StringArray imageChoices { "AUTO" };
    for (int i = 1; i <= maxImages; ++i)
        imageChoices.add (String (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "image", 1 }, "Image", imageChoices, 0));
    StringArray lookChoices { "OFF" };
    for (int i = 1; i <= numLooks; ++i)
        lookChoices.add ("LOOK " + String (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "look", 1 }, "Look", lookChoices, 0));
    // v6 : réaction par bandes (basses qui déforment, médiums qui colorent, aigus qui scintillent)
    number ("bands", "Band FX", 0.4f);
    // v7 : MOSAIC (effet d'image n° 6) : l'image répétée en grille de vignettes
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mosgrid", 1 }, "Mosaic Grid",
                                                        StringArray { "TEMPS", "2x2", "3x3", "4x4", "6x6", "8x8" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mosmove", 1 }, "Mosaic Move",
                                                        StringArray { "FIXE", "DÉFILE"_fr, "TOURNE", "VAGUE" }, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "mosmirror", 1 }, "Mosaic Mirror", false));
    // v8 : clips vidéo du dossier (vitesse, coupes au rythme), teinte de la palette, mélange du calque
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "clipspeed", 1 }, "Clip Speed",
                                                        StringArray { "TEMPO", "1X", "1/2X", "2X", "REBOND" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "clipcut", 1 }, "Clip Cut",
                                                        StringArray { "OFF", "KICK", "TEMPS", "MESURE", "4 MESURES" }, 0));
    number ("tint", "Palette Tint", 0.0f);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "camera", 1 }, "Live Camera", false));
    // BOUNCE : ce qui rebondit (le logo, le texte en cours, l'image en cours)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "bouncesrc", 1 }, "Bounce Source", StringArray { "LOGO", "TEXTE", "IMAGE" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "ovblend", 1 }, "Overlay Blend",
                                                        StringArray { "CADRE", "ÉCRAN"_fr, "MASQUE" }, 0));
    // v9 : COULEUR des images et clips (saturation, contraste, effet)
    number ("csat", "Colour Saturation", 0.5f);
    number ("ccontrast", "Colour Contrast", 0.5f);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "cfx", 1 }, "Colour FX",
                                                        StringArray { "OFF", "N&B", "SÉPIA"_fr, "NÉGATIF"_fr, "DUOTONE" }, 0));
    number ("blur", "Blur", 0.0f);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "blurmode", 1 }, "Blur Mode",
                                                        StringArray { "MOUVEMENT", "KICK", "BASSE" }, 0));
    // 16 looks en 2 banques (LOOK garde OFF + 1..8 : les automations faites avec 8 looks restent bonnes)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lookbank", 1 }, "Look Bank", StringArray { "A (1-8)", "B (9-16)" }, 0));
    // Passage d'un look / d'une scène à l'autre : coupe nette, fondus calés sur le tempo, volet, iris, éclair blanc
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "transition", 1 }, "Transition",
                                                        StringArray { "COUPE", "FONDU TEMPS", "FONDU MESURE", "VOLET", "IRIS", "FLASH" }, 1));
    // Scène LASERS : figure choisie (AUTO = change à chaque phrase de 16 temps et au drop)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "laserfig", 1 }, "Laser Figure",
                                                        StringArray { "AUTO", "ÉVENTAIL"_fr, "4 TÊTES"_fr, "CROISEMENT", "NAPPE", "TUNNEL" }, 0));
    // Sous-dossier d'images / clips utilisé (TOUS = tout le dossier, comme avant ; n = n-ième sous-dossier par ordre alphabétique)
    StringArray folderChoices { "TOUS" };
    for (int i = 1; i <= maxImageFolders; ++i)
        folderChoices.add (String (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgfolder", 1 }, "Image Folder", folderChoices, 0));
    return layout;
}

// Réglages qu'un look mémorise (INTENSITY, FADE, SENS, FLASH SAFE restent toujours manuels)
const std::array<const char*, PrismAudioProcessor::numLookParams> PrismAudioProcessor::lookParamIds = {
    "scene", "autobars", "palette", "hue", "speed", "trails", "imgfx", "imgchange", "imgfit", "image",
    "overlay", "ovsize", "ovopacity", "textover", "textline", "bands", "mosgrid", "mosmove", "mosmirror",
    "clipspeed", "clipcut", "tint", "ovblend", "camera", "csat", "ccontrast", "cfx", "blur", "blurmode", "bouncesrc",
    "transition", "laserfig", "imgfolder"
};

PrismAudioProcessor::PrismAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Prism images"),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    remoteCode.store (juce::Random::getSystemRandom().nextInt (juce::Range<int> (1000, 10000)));
    for (size_t i = 0; i < lookParamIds.size(); ++i)
        lookRaw[i] = apvts.getRawParameterValue (lookParamIds[i]);
    lookParam = apvts.getRawParameterValue ("look");
    bankParam = apvts.getRawParameterValue ("lookbank");
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
    {
        cameraTimer = std::make_unique<CameraTimer> (*this);
        cameraTimer->startTimer (250);
    }
}

PrismAudioProcessor::~PrismAudioProcessor()
{
    exportWindow.reset();
    cameraTimer.reset();
    camera.reset(); // plus d'image de la caméra après ce point
    stopThread (4000);
    calibQuit.store (true);
    if (calibThread.joinable())
        calibThread.join();
}

bool PrismAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void PrismAudioProcessor::prepareToPlay (double sampleRate, int)
{
    analyzer.prepare (sampleRate);
    tempoDetector.prepare (sampleRate);
    tempoFollower.reset();
    analysisFollower.reset();
    analysisPpq = 0.0;
    analysisBpm = 120.0;
    currentSampleRate.store (sampleRate);
}

void PrismAudioProcessor::copyRecent (float* left, float* right, int n) const noexcept
{
    n = juce::jlimit (1, ringSize, n);
    const int w = ringWrite.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
    {
        const int idx = (w - n + i + ringSize) % ringSize;
        left[i] = ringL[(size_t) idx];
        right[i] = ringR[(size_t) idx];
    }
}

double PrismAudioProcessor::currentPpq() const noexcept
{
    if (fixedClock)
        return hostPpqEnd.load();
    const double ppq = hostPpq.load();
    if (! hostPlaying.load())
        return ppq;
    const double elapsedMs = juce::jlimit (0.0, 500.0, juce::Time::getMillisecondCounterHiRes() - hostStampMs.load());
    return ppq + elapsedMs / 60000.0 * hostBpm.load();
}

void PrismAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // Notes MIDI (toutes octaves) : C..G choisissent la scène, G# rend la main au réglage SCENE
    int midiTapOffset = -1;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (isLive() && handleLiveMidi (m, meta.samplePosition, midiTapOffset))
            continue;
        if (! m.isNoteOn() || (isLive() && ! midiNotesScenes.load()))
            continue;
        const int pc = m.getNoteNumber() % 12;
        if (pc <= imageScene)
            midiScene.store (pc);
        else if (pc == 8)
            midiScene.store (-1);
        else if (pc == 9)
            midiScene.store (retroScene);
        else if (pc == 10)
            midiScene.store (textScene);
        else if (pc == 11)
            midiScene.store (fractalScene);
    }
    midi.clear();
    // Le son n'est jamais modifié : on l'analyse seulement.
    const int n = buffer.getNumSamples();
    const float* left = buffer.getReadPointer (0);
    const float* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr;
    // Grille des temps pour reconnaître le kick : position prévue à la fin du bloc précédent (hôte en
    // lecture, Link, ou tempo détecté calé ; en MANUEL / TAP, grille d'analyse sur le tempo détecté)
    analyzer.setBeatGrid (gridNextPpq, gridNextBpm, gridNextValid);
    const double leadGridPpq = gridNextPpq, leadGridBpm = gridNextBpm;
    const bool leadGridValid = gridNextValid;
    const auto kicksBefore = features.kickCount.load (std::memory_order_relaxed);
    analyzer.process (left, right, n, apvts.getRawParameterValue ("sens")->load(), features);
    // Les kicks reconnus aident la détection du tempo à savoir où tombe le temps
    for (auto k = kicksBefore; k != features.kickCount.load (std::memory_order_relaxed); ++k)
        tempoDetector.noteKick();

    int w = ringWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        ringL[(size_t) w] = left[i];
        ringR[(size_t) w] = right != nullptr ? right[i] : left[i];
        w = (w + 1) % ringSize;
    }
    ringWrite.store (w, std::memory_order_release);

    auto host = ravie::ui::HostPosition::read (getPlayHead());
    if (isLive())
    {
        // Appli autonome : horloge interne, toujours « en lecture »
        float peak = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, n));
        if (peak > inputPeak.load (std::memory_order_relaxed))
            inputPeak.store (peak, std::memory_order_relaxed);
        if (peak > 0.003f) // environ -50 dB, comme le « PAS DE SIGNAL » du vu-mètre
            lastSoundMs.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);

        // Enregistrement de l'entrée (RÉGLAGES > SON > ENREGISTRER 30 S) : copie dans un tampon déjà prêt
        if (captureState.load (std::memory_order_acquire) == captureRecording)
        {
            const int done = captureWritten.load (std::memory_order_relaxed);
            const bool stop = captureStop.load (std::memory_order_relaxed);
            const int m = stop ? 0 : juce::jmin (n, captureLength - done);
            for (int i = 0; i < m; ++i)
            {
                captureL[(size_t) (done + i)] = left[i];
                captureR[(size_t) (done + i)] = right != nullptr ? right[i] : left[i];
            }
            captureWritten.store (done + m, std::memory_order_release);
            if (stop || done + m >= captureLength)
                captureState.store (captureFinished, std::memory_order_release);
        }

        const int realKicks = (int) (features.kickCount.load (std::memory_order_relaxed) - kicksBefore);
        const float realStrength = features.kickStrength.load (std::memory_order_relaxed);
        double ppq = 0.0, bpm = 120.0;
        runLiveClock (left, right, n, midiTapOffset, ppq, bpm);
        bool fallbackKick = false;
        // Filet de sécurité : la musique joue à plein mais aucun kick n'est reconnu. Plutôt que des
        // lumières figées, chaque temps de l'horloge compte comme un kick (si l'horloge est sûre :
        // tempo à la main, Link, ou tempo détecté calé).
        {
            const int src = liveSource.load (std::memory_order_relaxed);
            const bool clockSure = src != sourceAudio || linkActive.load (std::memory_order_relaxed) || detectedLocked.load (std::memory_order_relaxed);
            const bool fallback = clockSure && analyzer.kicksMissing();
            beatFallback.store (fallback, std::memory_order_relaxed);
            if (fallback && std::floor (ppq + n / currentSampleRate.load() * bpm / 60.0) > std::floor (ppq))
            {
                features.kickStrength.store (0.7f, std::memory_order_relaxed);
                features.kickCount.fetch_add (1, std::memory_order_release);
                fallbackKick = true;
            }
            runKickLead (realKicks, realStrength, fallbackKick, fallback, leadGridPpq, leadGridBpm, leadGridValid, ppq, bpm, n);
        }
        lastBlockMs.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
        host.playing = true;
        host.bpm = bpm;
        host.ppq = ppq;
        host.ppqBar = std::floor (ppq / 4.0) * 4.0;
        runDropCues (ppq, n);
    }
    hostPpq.store (host.ppq);
    hostBpm.store (host.bpm);
    hostPlaying.store (host.playing);
    hostPpqEnd.store (host.playing ? host.ppq + n / currentSampleRate.load() * host.bpm / 60.0 : host.ppq);
    gridNextPpq = hostPpqEnd.load (std::memory_order_relaxed);
    gridNextBpm = host.bpm;
    gridNextValid = host.playing
                    && (! isLive() || linkActive.load (std::memory_order_relaxed)
                        || (liveSource.load (std::memory_order_relaxed) == sourceAudio && detectedLocked.load (std::memory_order_relaxed)));
    if (isLive() && ! gridNextValid && analysisFollower.locked)
    {
        gridNextPpq = analysisPpq;
        gridNextBpm = analysisBpm;
        gridNextValid = true;
    }
    if (! fixedClock)
        hostStampMs.store (juce::Time::getMillisecondCounterHiRes());

    // Prise vidéo : position, paramètres et son de ce bloc
    if (recorder.wantsBlocks())
    {
        prism::video::Snapshot snap;
        snap.ppq = host.ppq;
        snap.bpm = (float) host.bpm;
        snap.playing = host.playing ? 1 : 0;
        snap.midiScene = (int16_t) midiScene.load();
        snap.jump = (int16_t) jumpEvent.exchange (-1);
        const auto& params = getParameters();
        for (int i = 0; i < juce::jmin (params.size(), prism::video::maxParams); ++i)
            snap.params[(size_t) i] = params[i]->getValue();
        recorder.process (left, right, n, currentSampleRate.load(), snap, isNonRealtime());
    }

    // Appli autonome : on écoute la table de mixage sans rien renvoyer vers les enceintes
    if (isLive())
        buffer.clear();
}

//==============================================================================
// AVANCE IMAGE / AVANCE LUMIÈRES. Un kick n'est vu qu'après coup : le son arrive par paquets de la carte son,
// la reconnaissance attend ~12 ms, puis l'image passe par la carte graphique et le vidéoprojecteur. Quand le
// kick tombe pile sur les temps depuis 4 temps, on sait quand viendra le suivant : on le montre en avance
// (de l'avance réglée), et le vrai kick, quand il arrive, n'est pas montré une deuxième fois. Si le kick
// attendu ne vient pas (break), un seul coup de trop, puis on revient à l'écoute. Les kicks hors des temps
// (roulements, breakbeat) sont montrés dès qu'ils sont reconnus. Avance à 0 : les kicks tels quels.
void PrismAudioProcessor::runKickLead (int realKicks, float realStrength, bool fallbackKick, bool fallbackOn, double gridPpq0,
                                       double gridBpm, bool gridValid, double clockPpq0, double clockBpm, int n) noexcept
{
    const double sr = juce::jmax (1.0, currentSampleRate.load());
    const double gridBeatsPerSecond = juce::jlimit (30.0, 300.0, gridBpm) / 60.0;
    const double gridPpq1 = gridPpq0 + n / sr * gridBeatsPerSecond;
    const double offset = analyzer.gridOffsetBeats();
    gridValid = gridValid && gridBpm > 30.0;

    // Le kick reconnu dans ce bloc tombe-t-il sur un temps ? (son début : ~12 ms avant sa reconnaissance)
    long long realBeat = -(1LL << 40);
    bool realOnBeat = false;
    if (realKicks > 0)
    {
        leadStrength += 0.3f * (realStrength - leadStrength);
        if (gridValid)
        {
            const double pos = 0.5 * (gridPpq0 + gridPpq1) - 0.012 * gridBeatsPerSecond - offset;
            const double nearest = std::floor (pos + 0.5);
            realOnBeat = std::abs (pos - nearest) / gridBeatsPerSecond < 0.07;
            if (realOnBeat)
            {
                realBeat = (long long) nearest;
                if (realBeat == leadLastBeat + 1)
                    ++leadStreak;
                else if (realBeat != leadLastBeat)
                    leadStreak = 1;
                leadLastBeat = realBeat;
            }
        }
    }
    // Plus de grille, grille recalée en arrière, ou un temps passé sans kick : on n'anticipe plus
    if (! gridValid || (double) leadLastBeat > gridPpq1 + 2.0 || gridPpq1 - offset > (double) leadLastBeat + 1.3)
        leadStreak = 0;
    const bool armed = gridValid && leadStreak >= 4;

    auto lead = [&] (KickLead& o, float advanceMs, std::atomic<uint32_t>& count, std::atomic<float>& force)
    {
        const int total = realKicks + (fallbackKick ? 1 : 0);
        if (advanceMs < 1.0f)
        {
            o.lastAnticipated = -(1LL << 40);
            if (total > 0)
            {
                force.store (fallbackKick && realKicks == 0 ? 0.7f : realStrength, std::memory_order_relaxed);
                count.fetch_add ((uint32_t) total, std::memory_order_release);
            }
            return;
        }
        if ((double) o.lastAnticipated > gridPpq1 + 4.0)
            o.lastAnticipated = -(1LL << 40); // grille recalée en arrière (TAP, TEMPS 1)
        int show = 0;
        float s = 0.0f;
        // Vrai kick : déjà montré en avance s'il tombe sur le temps anticipé
        if (realKicks > 0 && ! (realOnBeat && realBeat == o.lastAnticipated))
        {
            show += realKicks;
            s = realStrength;
        }
        // Kick attendu sur le prochain temps : montré quand il reste « avance » avant lui
        const double a = juce::jlimit (0.0f, maxAdvanceMs, advanceMs) / 1000.0 * gridBeatsPerSecond;
        if (armed)
        {
            const double target = std::floor (gridPpq1 + a - offset);
            if (target > std::floor (gridPpq0 + a - offset) && (long long) target > o.lastAnticipated && (long long) target > leadLastBeat)
            {
                ++show;
                s = juce::jmax (s, leadStrength);
                o.lastAnticipated = (long long) target;
            }
        }
        // Filet de sécurité (aucun kick reconnu) : les temps de l'horloge, eux aussi en avance
        if (fallbackOn && realKicks == 0)
        {
            const double ca = juce::jlimit (0.0f, maxAdvanceMs, advanceMs) / 60000.0 * juce::jlimit (40.0, 250.0, clockBpm);
            const double c1 = clockPpq0 + n / sr * clockBpm / 60.0;
            if (std::floor (c1 + ca) > std::floor (clockPpq0 + ca))
            {
                ++show;
                s = juce::jmax (s, 0.7f);
            }
        }
        if (show > 0)
        {
            force.store (s, std::memory_order_relaxed);
            count.fetch_add ((uint32_t) show, std::memory_order_release);
        }
    };
    lead (leadImage, advanceImageMs.load (std::memory_order_relaxed), imageKickCount, imageKickForce);
    lead (leadLights, advanceLightsMs.load (std::memory_order_relaxed), lightKickCount, lightKickForce);
}

//==============================================================================
bool PrismAudioProcessor::mappingActive() const noexcept
{
    static constexpr float identity[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    for (size_t i = 0; i < mapCorners.size(); ++i)
        if (std::abs (mapCorners[i].load() - identity[i]) > 1.0e-4f)
            return true;
    return false;
}

void PrismAudioProcessor::resetMapping() noexcept
{
    static constexpr float identity[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    for (size_t i = 0; i < mapCorners.size(); ++i)
        mapCorners[i].store (identity[i]);
}

//==============================================================================
// Drop cues : au drop, look du drop pendant N mesures (puis retour au look d'avant), éclair et rafale
void PrismAudioProcessor::runDropCues (double ppq, int numSamples) noexcept
{
    juce::ignoreUnused (numSamples);
    dropDetector.breakBeats = 4.0 * juce::jlimit (1, 16, dropBreakBars.load());
    const bool detected = dropDetector.process (ppq, features.kickCount.load (std::memory_order_acquire), features.level.load());
    dropState.store ((int) dropDetector.state, std::memory_order_relaxed);
    const bool manual = dropRequest.exchange (false);
    const bool dropped = manual || (detected && dropEnabled.load());
    bool dropLookStarted = false;
    if (dropped)
    {
        // Le drop est le temps 1 (Link donne déjà les mesures)
        if (dropRealign.load() && liveSource.load() != sourceLink)
        {
            const double bar = std::floor (ppq / 4.0 + 0.5) * 4.0;
            livePpq.store (livePpq.load() - (ppq - bar));
            ppq = bar;
        }
        dropFlashNow.store (dropFlash.load());
        dropCount.fetch_add (1);
        const int look = dropLook.load();
        if (look >= 1 && hasLook (look))
        {
            const int current = selectedSlot();
            if (current != look)
                lookBeforeDrop = current;
            selectLookInternal (look);
            dropLookShown = look;
            dropLookEnd = ppq + 4.0 * juce::jlimit (1, 64, dropBars.load());
            dropLookStarted = true;
        }
    }
    // Fin du look du drop : retour au look d'avant (avec LOOKS AUTO : le look qui suit celui d'avant),
    // sauf si on en a choisi un autre entre-temps
    if (! dropLookStarted && dropLookEnd >= 0.0 && ppq >= dropLookEnd)
    {
        if (selectedSlot() == dropLookShown && lookBeforeDrop >= 0)
        {
            if (autoLooks.load() && autoLooksRunning)
                autoLooksAdvance (lookBeforeDrop, ppq);
            else
                selectLookInternal (lookBeforeDrop);
        }
        dropLookEnd = -1.0;
        lookBeforeDrop = -1;
    }
    runAutoLooks (ppq, dropped && ! dropLookStarted);
}

//==============================================================================
// LOOKS AUTO : look rempli suivant toutes les N mesures (calé sur les mesures) et au drop
int PrismAudioProcessor::nextFilledLook (int from) const noexcept
{
    from = juce::jlimit (0, numLooks, from);
    for (int i = 1; i <= numLooks; ++i)
    {
        const int slot = ((from - 1 + i + numLooks) % numLooks) + 1;
        if (hasLook (slot))
            return slot;
    }
    return 0;
}

void PrismAudioProcessor::autoLooksAdvance (int from, double ppq) noexcept
{
    const int next = nextFilledLook (from);
    if (next > 0 && next != selectedSlot())
        selectLookInternal (next);
    autoLooksExpected = selectedSlot();
    autoLooksDue.store (autoLooksGrid (ppq, true));
}

double PrismAudioProcessor::autoLooksGrid (double ppq, bool justChanged) const noexcept
{
    // Même grille que AUTO des scènes (blocs de N mesures comptés depuis le début) : looks et scènes changent
    // sur les mêmes mesures. Juste après un changement (drop, mise en marche), un look reste au moins N/2 mesures.
    const int bars = autoLooksBars.load();
    if (bars <= 0)
        return -1.0;
    const double len = 4.0 * bars;
    double due = (std::floor (ppq / len + 1.0e-6) + 1.0) * len;
    if (justChanged && due - ppq < len * 0.5)
        due += len;
    return due;
}

void PrismAudioProcessor::runAutoLooks (double ppq, bool dropped) noexcept
{
    if (! autoLooks.load())
    {
        autoLooksRunning = false;
        autoLooksDue.store (-1.0);
        return;
    }
    const bool dropLookPlaying = dropLookEnd >= 0.0;
    if (autoLooksRestart.exchange (false))
        autoLooksRunning = false; // session rechargée : on repart du look chargé
    if (! autoLooksRunning)
    {
        // Mise en marche : sans look actif, on part tout de suite sur le premier look rempli
        autoLooksRunning = true;
        if (dropLookPlaying)
        {
            autoLooksExpected = selectedSlot();
            autoLooksDue.store (-1.0);
        }
        else if (activeLook() == 0)
            autoLooksAdvance (selectedSlot(), ppq);
        else
        {
            autoLooksExpected = selectedSlot();
            autoLooksDue.store (autoLooksGrid (ppq, false));
        }
        return;
    }
    // Look changé par autre chose que LOOKS AUTO ou le drop (sécurité : les gestes passent déjà par selectLook)
    if (! dropLookPlaying && selectedSlot() != autoLooksExpected)
    {
        if (autoLooks.exchange (false))
            autoLooksStops.fetch_add (1);
        autoLooksRunning = false;
        autoLooksDue.store (-1.0);
        return;
    }
    if (dropLookPlaying)
    {
        autoLooksExpected = selectedSlot();
        autoLooksDue.store (-1.0); // en pause pendant le look du drop
        return;
    }
    if (dropped)
    {
        autoLooksAdvance (selectedSlot(), ppq);
        return;
    }
    const int bars = autoLooksBars.load();
    double due = autoLooksDue.load();
    if (bars > 0)
    {
        // Durée changée, mesures recalées (TEMPS 1, drop, Link) : on reprend la grille
        if (due < 0.0 || due - ppq > 8.0 * bars + 0.5)
        {
            due = autoLooksGrid (ppq, false);
            autoLooksDue.store (due);
        }
        if (ppq >= due - 1.0e-6)
            autoLooksAdvance (selectedSlot(), ppq);
    }
    else
        autoLooksDue.store (-1.0);
}

//==============================================================================
// Horloge de l'appli autonome : tempo à la main / TAP, détecté dans le son, ou Ableton Link.
void PrismAudioProcessor::runLiveClock (const float* left, const float* right, int n, int midiTapOffset, double& ppq, double& bpm) noexcept
{
    const double sr = currentSampleRate.load();
    const bool fresh = tempoDetector.process (left, right, n);
    const auto& est = tempoDetector.latest();
    if (fresh)
    {
        detectedBpm.store (est.bpm, std::memory_order_relaxed);
        detectedConfidence.store (est.confidence, std::memory_order_relaxed);
    }

    ppq = livePpq.load (std::memory_order_relaxed);
    bpm = juce::jlimit (40.0, 250.0, liveBpm.load (std::memory_order_relaxed));
    const int source = liveSource.load (std::memory_order_relaxed);

    // Ableton Link : position et tempo de la session (rekordbox, Ableton, Traktor...)
    auto* ext = externalClock.load (std::memory_order_acquire);
    double linkBeat = 0.0, linkBpm = 0.0;
    const bool useLink = source == sourceLink && ext != nullptr && ext->read (linkBeat, linkBpm);
    linkActive.store (useLink, std::memory_order_relaxed);
    if (useLink)
    {
        liveDownbeat.store (false); // c'est la session Link qui donne les mesures
        tapRequestMs.store (0.0);
        ppq = linkBeat;
        bpm = juce::jlimit (20.0, 400.0, linkBpm);
        liveBpm.store (bpm, std::memory_order_relaxed);
        livePpq.store (ppq + n / sr * bpm / 60.0, std::memory_order_relaxed);
        liveSamples += n;
        return;
    }

    if (liveDownbeat.exchange (false))
        ppq = std::round (ppq / 4.0) * 4.0; // maintenant = temps 1 (mesure la plus proche)

    // TAP (souris, clavier : position estimée d'après l'heure ; pad MIDI : à l'échantillon près)
    if (const double tapMs = tapRequestMs.exchange (0.0); tapMs > 0.0)
    {
        const double ago = juce::jmax (0.0, juce::Time::getMillisecondCounterHiRes() - tapMs) / 1000.0;
        tapAt (liveSamples - (long long) (ago * sr), ppq, bpm);
    }
    if (midiTapOffset >= 0)
        tapAt (liveSamples + midiTapOffset, ppq, bpm);

    // Tempo détecté dans le son : l'horloge le suit (calage rapide, puis tempo tenu ; pendant un
    // break sans kick, la cadence est gardée telle quelle). Voir TempoFollower dans TempoDetector.h.
    if (source == sourceAudio)
    {
        const bool kicksPresent = analyzer.samplesSinceKick() < (long long) (8.0 * 60.0 / bpm * sr);
        tempoFollower.follow (est, fresh, n, sr, ppq, bpm, kicksPresent);
        detectedLocked.store (tempoFollower.locked, std::memory_order_relaxed);
        analysisFollower.reset();
    }
    else
    {
        tempoFollower.reset();
        detectedLocked.store (false, std::memory_order_relaxed);
        // MANUEL / TAP : l'horloge des lumières suit le tempo choisi, mais la reconnaissance du kick
        // garde sa propre grille, calée sur le tempo détecté dans le son (le tempo à la main peut être
        // approximatif : sans cette grille, le kick n'était plus jamais reconnu).
        const bool kicksPresent = analyzer.samplesSinceKick() < (long long) (8.0 * 60.0 / analysisBpm * sr);
        analysisFollower.follow (est, fresh, n, sr, analysisPpq, analysisBpm, kicksPresent);
        analysisBpm = juce::jlimit (40.0, 250.0, analysisBpm);
        analysisPpq += n / sr * analysisBpm / 60.0;
    }

    bpm = juce::jlimit (40.0, 250.0, bpm);
    liveBpm.store (bpm, std::memory_order_relaxed);
    livePpq.store (ppq + n / sr * bpm / 60.0, std::memory_order_relaxed);
    liveSamples += n;
}

void PrismAudioProcessor::runClockWithoutAudio() noexcept
{
    if (! isLive() || fixedClock)
        return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    // Le son arrive (moins de 150 ms sans bloc) : c'est lui qui fait avancer l'horloge
    if (now - lastBlockMs.load (std::memory_order_relaxed) < 150.0)
    {
        fallbackStampMs = 0.0;
        return;
    }
    const double previous = fallbackStampMs > 0.0 ? fallbackStampMs : now;
    fallbackStampMs = now;
    const double seconds = juce::jlimit (0.0, 0.5, (now - previous) / 1000.0);

    double ppq = livePpq.load (std::memory_order_relaxed);
    double bpm = juce::jlimit (40.0, 250.0, liveBpm.load (std::memory_order_relaxed));
    auto* ext = externalClock.load (std::memory_order_acquire);
    double linkBeat = 0.0, linkBpm = 0.0;
    if (liveSource.load() == sourceLink && ext != nullptr && ext->readOffAudioThread (linkBeat, linkBpm))
    {
        ppq = linkBeat;
        bpm = juce::jlimit (20.0, 400.0, linkBpm);
        liveBpm.store (bpm, std::memory_order_relaxed);
    }
    else
    {
        ppq += seconds * bpm / 60.0;
        if (liveDownbeat.exchange (false))
            ppq = std::round (ppq / 4.0) * 4.0; // TEMPS 1 marche aussi sans son
    }
    livePpq.store (ppq, std::memory_order_relaxed);
    hostPpq.store (ppq);
    hostBpm.store (bpm);
    hostPlaying.store (true);
    hostPpqEnd.store (ppq);
    hostStampMs.store (now);
}

void PrismAudioProcessor::tapAt (long long sample, double& ppq, double& bpm) noexcept
{
    const double sr = currentSampleRate.load();
    // Plus de 2 s depuis le dernier appui : nouvelle série
    if (numTaps > 0 && (sample - taps[(size_t) (numTaps - 1)] > (long long) (2.0 * sr) || sample <= taps[(size_t) (numTaps - 1)]))
        numTaps = 0;
    if (numTaps == (int) taps.size())
    {
        std::copy (taps.begin() + 1, taps.end(), taps.begin());
        --numTaps;
    }
    taps[(size_t) numTaps++] = sample;
    tapCount.store (numTaps, std::memory_order_relaxed);
    if (numTaps >= 2)
    {
        const double interval = (double) (taps[(size_t) (numTaps - 1)] - taps[0]) / (numTaps - 1);
        bpm = juce::jlimit (40.0, 250.0, 60.0 * sr / interval);
        // Taper, c'est reprendre la main : on quitte la détection automatique
        if (liveSource.load() == sourceAudio)
            liveSource.store (sourceManual);
    }
    // L'appui tombe sur un temps : on décale l'horloge pour qu'il soit entier
    const double ppqAtTap = ppq + (double) (sample - liveSamples) / sr * bpm / 60.0;
    ppq += std::round (ppqAtTap) - ppqAtTap;
}

juce::ValueTree PrismAudioProcessor::getLightsState() const
{
    const juce::ScopedLock sl (lightsLock);
    return lightsState.createCopy();
}

void PrismAudioProcessor::setLightsState (const juce::ValueTree& tree)
{
    const juce::ScopedLock sl (lightsLock);
    lightsState = tree.createCopy();
}

//==============================================================================
// Contrôleur MIDI de l'appli autonome : TAP, LOOKS, STROBE, BLACKOUT, TEMPS 1
juce::String PrismAudioProcessor::midiActionName (int action)
{
    if (const int look = lookForAction (action); look > 0)
        return "LOOK " + juce::String (look);
    switch (action)
    {
        case midiFog: return "FUMÉE (MAINTENU)"_fr;
        case midiBankToggle: return "BANQUE A / B";
        case midiAimAll: return "LYRES SUR LA BOULE (MAINTENU)";
        case midiLaserKill: return "LASER COUPÉ / RELANCÉ"_fr;
        case midiFlashGroup1: return "FLASH GAUCHE (MAINTENU)";
        case midiFlashGroup1 + 1: return "FLASH DROITE (MAINTENU)";
        case midiFlashGroup1 + 2: return "FLASH CENTRE (MAINTENU)";
        case midiFlashGroup1 + 3: return "FLASH FOND (MAINTENU)";
        case midiLaserCountdown: return "LASER 4-3-2-1";
        case midiLookOff: return "LOOK OFF";
        case midiLookNext: return "LOOK SUIVANT";
        case midiLookPrev: return "LOOK PRÉCÉDENT"_fr;
        case midiStrobe: return "STROBE (MAINTENU)";
        case midiBlackout: return "BLACKOUT";
        case midiDownbeat: return "TEMPS 1";
        case midiDrop: return "DROP (À LA MAIN)"_fr;
        case midiSetNext: return "SETLIST SUIVANT (SANS SETLIST : LOOK)";
        case midiSetPrev: return "SETLIST PRÉCÉDENT (SANS SETLIST : LOOK)"_fr;
        case midiLooksAuto: return "LOOKS AUTO (MARCHE / ARRÊT)"_fr;
        default: return "?";
    }
}

juce::String PrismAudioProcessor::midiCodeName (int code)
{
    if (code >= 0x200)
        return "CC " + juce::String (code - 0x200);
    if (code >= 0x100)
        return "NOTE " + juce::MidiMessage::getMidiNoteName (code - 0x100, true, true, 3);
    return {};
}

bool PrismAudioProcessor::handleLiveMidi (const juce::MidiMessage& m, int samplePosition, int& midiTapOffset)
{
    // Appui / relâchement : note on / off, ou CC qui passe au-dessus / au-dessous de 64
    int code = 0;
    bool pressed = false, edge = false;
    if (m.isNoteOn())
    {
        code = 0x100 + m.getNoteNumber();
        pressed = edge = true;
    }
    else if (m.isNoteOff())
    {
        code = 0x100 + m.getNoteNumber();
        edge = true;
    }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        code = 0x200 + cc;
        pressed = m.getControllerValue() >= 64;
        edge = pressed != ccHeld[(size_t) cc];
        ccHeld[(size_t) cc] = pressed;
    }
    if (code == 0)
        return false;

    // Apprentissage : le premier appui est assigné (et retiré des autres actions)
    if (pressed && edge && learnTapMidi.exchange (false))
    {
        tapMidi.store (code);
        for (auto& a : midiActions)
            if (a.load() == code)
                a.store (0);
        return true;
    }
    if (const int learn = learnMidiAction.load(); pressed && edge && learn >= 0 && learn < numMidiActions)
    {
        learnMidiAction.store (-1);
        for (auto& a : midiActions)
            if (a.load() == code)
                a.store (0);
        if (tapMidi.load() == code)
            tapMidi.store (0);
        midiActions[(size_t) learn].store (code);
        return true;
    }

    bool used = false;
    if (code == tapMidi.load())
    {
        if (pressed && edge && midiTapOffset < 0)
            midiTapOffset = samplePosition;
        used = true;
    }
    for (int a = 0; a < numMidiActions; ++a)
        if (midiActions[(size_t) a].load() == code)
        {
            if (edge)
                runMidiAction (a, pressed);
            used = true;
        }
    return used; // une note apprise ne change plus la scène
}

void PrismAudioProcessor::runMidiAction (int action, bool pressed)
{
    // Lumières à la main tenues : actives tant que le pad est enfoncé
    if (action == midiAimAll || (action >= midiFlashGroup1 && action < midiFlashGroup1 + 4))
    {
        if (action == midiAimAll)
            aimHeld.store (pressed);
        else
        {
            const int bit = 1 << (action - midiFlashGroup1);
            if (pressed)
                groupFlashHeld.fetch_or (bit);
            else
                groupFlashHeld.fetch_and (~bit);
        }
        if (pressed)
        {
            lastMidiAction.store (action);
            midiActionCount.fetch_add (1);
        }
        return;
    }
    if (action == midiFog)
    {
        fogHeld.store (pressed); // tant que le pad est tenu
        if (pressed)
        {
            lastMidiAction.store (action);
            midiActionCount.fetch_add (1);
        }
        return;
    }
    if (action == midiStrobe)
    {
        holdStrobe (pressed); // tant que le pad est tenu
        if (pressed)
        {
            lastMidiAction.store (action);
            midiActionCount.fetch_add (1);
        }
        return;
    }
    if (! pressed)
        return;
    lastMidiAction.store (action);
    midiActionCount.fetch_add (1);
    if (const int look = lookForAction (action); look > 0)
    {
        if (hasLook (look))
            selectLook (look);
        return;
    }
    switch (action)
    {
        case midiLookOff: selectLook (0); break;
        case midiLookNext: lookStep (1); break;
        case midiLookPrev: lookStep (-1); break;
        case midiBlackout: lightsBlackout.store (! lightsBlackout.load()); break;
        case midiLaserKill: lightsLaserKill.store (! lightsLaserKill.load()); break;
        case midiLaserCountdown: lightsLaserCountdown.fetch_add (1); break;
        case midiDownbeat: liveDownbeat.store (true); break;
        case midiDrop: triggerDrop(); break;
        case midiSetNext: setlistStep (1); break;
        case midiSetPrev: setlistStep (-1); break;
        case midiBankToggle: selectBank (1 - currentBank()); break;
        case midiLooksAuto: setAutoLooks (! autoLooks.load()); break;
        default: break;
    }
}

void PrismAudioProcessor::lookStep (int direction)
{
    // Looks mémorisés seulement, en boucle
    const int dir = direction >= 0 ? 1 : -1;
    int slot = selectedSlot();
    for (int i = 0; i < numLooks; ++i)
    {
        slot = ((slot - 1 + dir + numLooks) % numLooks) + 1;
        if (hasLook (slot))
        {
            selectLook (slot);
            break;
        }
    }
}

void PrismAudioProcessor::setlistStep (int direction)
{
    const int length = setlistLength.load();
    if (length <= 0)
    {
        lookStep (direction); // pas de setlist : PRÉC / SUIVANT passent d'un look mémorisé à l'autre
        return;
    }
    setlistGo (juce::jlimit (0, length - 1, setlistPos.load() + (direction >= 0 ? 1 : -1)));
}

void PrismAudioProcessor::setlistGo (int index)
{
    const int length = setlistLength.load();
    if (index < 0 || index >= length)
        return;
    stopAutoLooksByHand(); // une étape de setlist reprend la main, même sur le look déjà affiché
    setlistPos.store (index);
    const int look = setlist[(size_t) index].load();
    if (hasLook (look))
        selectLook (look);
}

juce::StringArray PrismAudioProcessor::getParameterIds() const
{
    juce::StringArray ids;
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            ids.add (withId->getParameterID());
    return ids;
}

//==============================================================================
int PrismAudioProcessor::lookIndex (const char* id) noexcept
{
    for (size_t i = 0; i < lookParamIds.size(); ++i)
        if (std::strcmp (lookParamIds[i], id) == 0)
            return (int) i;
    return -1;
}

float PrismAudioProcessor::value (const char* id) const noexcept
{
    if (const int i = lookIndex (id); i >= 0)
    {
        const int look = activeLook();
        return look > 0 ? looks[(size_t) look - 1][(size_t) i].load (std::memory_order_relaxed) : lookRaw[(size_t) i]->load (std::memory_order_relaxed);
    }
    return apvts.getRawParameterValue (id)->load (std::memory_order_relaxed);
}

float PrismAudioProcessor::valueForLook (const char* id, int look) const noexcept
{
    if (const int i = lookIndex (id); i >= 0)
        return hasLook (look) ? looks[(size_t) look - 1][(size_t) i].load (std::memory_order_relaxed) : lookRaw[(size_t) i]->load (std::memory_order_relaxed);
    return apvts.getRawParameterValue (id)->load (std::memory_order_relaxed);
}

int PrismAudioProcessor::currentBank() const noexcept
{
    return juce::jlimit (0, 1, juce::roundToInt (bankParam->load (std::memory_order_relaxed)));
}

int PrismAudioProcessor::selectedSlot() const noexcept
{
    const int slot = juce::roundToInt (lookParam->load (std::memory_order_relaxed));
    return slot <= 0 ? 0 : juce::jlimit (1, numLooks, currentBank() * looksPerBank + slot);
}

int PrismAudioProcessor::activeLook() const noexcept
{
    const int slot = selectedSlot();
    return hasLook (slot) ? slot : 0;
}

int PrismAudioProcessor::nextLook() const noexcept
{
    if (autoLooks.load())
    {
        const int next = nextFilledLook (activeLook());
        return next != activeLook() ? next : 0;
    }
    const int length = setlistLength.load(), pos = setlistPos.load();
    if (length > 0 && pos + 1 < length)
        return setlist[(size_t) pos + 1].load();
    const int current = activeLook();
    for (int i = 1; i <= numLooks; ++i)
    {
        const int slot = ((current - 1 + i + numLooks) % numLooks) + 1;
        if (slot != current && hasLook (slot))
            return slot;
    }
    return 0;
}

void PrismAudioProcessor::storeLook (int slot)
{
    if (slot < 1 || slot > numLooks)
        return;
    for (size_t i = 0; i < lookParamIds.size(); ++i)
        looks[(size_t) slot - 1][i].store (value (lookParamIds[i]));
    lookUsed[(size_t) slot - 1].store (true);
}

void PrismAudioProcessor::clearLook (int slot)
{
    if (slot < 1 || slot > numLooks)
        return;
    if (activeLook() == slot)
        selectLook (0);
    lookUsed[(size_t) slot - 1].store (false);
}

void PrismAudioProcessor::selectLook (int slot)
{
    stopAutoLooksByHand();
    const juce::SpinLock::ScopedLockType sl (lookChangeLock);
    selectLookUnlocked (slot);
}

void PrismAudioProcessor::selectLookInternal (int slot)
{
    const juce::SpinLock::ScopedLockType sl (lookChangeLock);
    selectLookUnlocked (slot);
}

void PrismAudioProcessor::stopAutoLooksByHand() noexcept
{
    if (autoLooks.exchange (false))
        autoLooksStops.fetch_add (1);
}

void PrismAudioProcessor::selectLookUnlocked (int slot)
{
    midiScene.store (-1); // un look choisi reprend la main sur la scène imposée par une note MIDI
    slot = juce::jlimit (0, numLooks, slot);
    auto set = [this] (const char* id, int index)
    {
        auto* p = apvts.getParameter (id);
        const float norm = p->convertTo0to1 ((float) index);
        if (std::abs (p->getValue() - norm) < 1.0e-6f)
            return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    };
    if (slot == 0)
    {
        set ("look", 0); // la banque reste celle qu'on regarde
        return;
    }
    // LOOK d'abord à OFF : pas d'image d'un look intermédiaire (nouvelle banque + ancien numéro)
    const int bank = (slot - 1) / looksPerBank;
    if (bank != currentBank())
    {
        set ("look", 0);
        set ("lookbank", bank);
    }
    set ("look", (slot - 1) % looksPerBank + 1);
}

void PrismAudioProcessor::selectBank (int bank)
{
    stopAutoLooksByHand();
    const juce::SpinLock::ScopedLockType sl (lookChangeLock);
    bank = juce::jlimit (0, 1, bank);
    const int slot = juce::roundToInt (lookParam->load());
    if (slot > 0)
    {
        selectLookUnlocked (bank * looksPerBank + slot);
        return;
    }
    auto* p = apvts.getParameter ("lookbank");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) bank));
    p->endChangeGesture();
}

void PrismAudioProcessor::leaveLook()
{
    const int look = activeLook();
    if (look == 0)
        return;
    for (size_t i = 0; i < lookParamIds.size(); ++i)
    {
        auto* p = apvts.getParameter (lookParamIds[i]);
        const float norm = p->convertTo0to1 (looks[(size_t) look - 1][i].load());
        if (std::abs (p->getValue() - norm) > 1.0e-6f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (norm);
            p->endChangeGesture();
        }
    }
    selectLook (0);
}

void PrismAudioProcessor::copyLooksFrom (const PrismAudioProcessor& other)
{
    for (size_t s = 0; s < (size_t) numLooks; ++s)
    {
        lookUsed[s].store (other.lookUsed[s].load());
        for (size_t i = 0; i < lookParamIds.size(); ++i)
            looks[s][i].store (other.looks[s][i].load());
    }
}

//==============================================================================
bool PrismAudioProcessor::cameraAllowed() const noexcept
{
    if (fixedClock || ! prism::camerasSupported())
        return false;
   #if JUCE_MAC
    return isLive() || prism::cameraOpenOverride() != nullptr;
   #else
    return true;
   #endif
}

juce::StringArray PrismAudioProcessor::getCameraNames (bool refresh)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    // Relire la liste prend du temps (DirectShow sous Windows) : à la demande, ou toutes les 3 s seulement
    // quand on cherche une caméra à ouvrir (CAMERA allumé, aucune caméra ouverte)
    const bool searching = camera == nullptr && value ("camera") > 0.5f;
    if (cameraAllowed() && (refresh || (searching && now - cameraListMs > 3000.0) || cameraListMs < 0.0))
    {
        cameraNames = prism::listCameras();
        cameraListMs = now;
    }
    return cameraNames;
}

void PrismAudioProcessor::pushCameraFrame (const juce::Image& image)
{
    if (! image.isValid())
        return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    {
        const juce::ScopedLock sl (cameraLock);
        cameraImage = image;
        if (now - fpsWindowStart > 1000.0)
        {
            cameraFps.store (fpsWindowStart > 0.0 ? (float) (fpsWindowFrames * 1000.0 / (now - fpsWindowStart)) : 0.0f);
            fpsWindowStart = now;
            fpsWindowFrames = 0;
        }
        ++fpsWindowFrames;
    }
    lastCameraFrameMs.store (now);
    cameraSerial.fetch_add (1);
}

juce::Image PrismAudioProcessor::getCameraFrame (int& serial) const
{
    const juce::ScopedLock sl (cameraLock);
    serial = cameraSerial.load();
    return cameraImage;
}

void PrismAudioProcessor::updateCamera()
{
    auto setMessage = [this] (const juce::String& m) { const juce::ScopedLock sl (cameraLock); cameraMessage = m; };
    const bool want = value ("camera") > 0.5f;
    if (! want || ! cameraAllowed())
    {
        if (camera != nullptr)
        {
            camera.reset(); // la caméra s'éteint (voyant éteint)
            cameraIndex = -1;
            const juce::ScopedLock sl (cameraLock);
            cameraImage = {};
            cameraSerial.store (0);
        }
        cameraStatus.store (want ? cameraUnavailable : cameraOff);
        setMessage (want ? "CAMERA : DANS PRISM LIVE SEULEMENT" : "");
        return;
    }
    const auto names = getCameraNames();
    int index = names.indexOf (getCameraName());
    if (index < 0)
        index = names.isEmpty() ? -1 : 0;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (camera != nullptr && index == cameraIndex)
    {
        const bool live = now - lastCameraFrameMs.load() < 2000.0 && cameraSerial.load() > 0;
        cameraStatus.store (live ? cameraReceiving : cameraWaiting);
        if (! live)
            cameraFps.store (0.0f);
        setMessage (names[index]);
        return;
    }
    camera.reset();
    cameraIndex = -1;
    if (index < 0)
    {
        cameraStatus.store (cameraError);
        setMessage ("AUCUNE CAMERA BRANCHEE");
        return;
    }
    if (now < cameraRetryMs)
        return;
    juce::String error;
    camera = prism::openCamera (index, *this, error);
    if (camera == nullptr)
    {
        cameraStatus.store (cameraError);
        setMessage (error.isNotEmpty() ? error.toUpperCase() : "CAMÉRA INACCESSIBLE"_fr);
        cameraRetryMs = now + 3000.0; // on réessaie dans 3 s (caméra prise par une autre appli...)
        return;
    }
    cameraIndex = index;
    lastCameraFrameMs.store (now);
    cameraStatus.store (cameraWaiting);
    setMessage (names[index]);
}

bool PrismAudioProcessor::isImageFile (const juce::File& f)
{
    return f.hasFileExtension ("png;jpg;jpeg;gif;bmp") || isVideoFile (f);
}

bool PrismAudioProcessor::isVideoFile (const juce::File& f)
{
    // Ce que Windows (Media Foundation) et macOS (AVFoundation) savent lire sans rien installer
    return f.hasFileExtension ("mp4;m4v;mov;wmv;avi");
}

size_t PrismClip::bytes() const noexcept
{
    size_t total = 0;
    const juce::MemoryBlock* last = nullptr;
    for (const auto& f : frames)
        if (f.get() != last) // une image répétée (cadence irrégulière) n'est gardée qu'une fois
        {
            total += f->getSize();
            last = f.get();
        }
    return total;
}

juce::Image PrismClip::decode (int index) const
{
    if (frames.empty())
        return {};
    const auto& f = frames[(size_t) juce::jlimit (0, (int) frames.size() - 1, index)];
    juce::MemoryInputStream in (f->getData(), f->getSize(), false);
    return juce::JPEGImageFormat().decodeImage (in);
}

//==============================================================================
// Cache disque des clips : fichier « clé.prismclip » = en-tête, puis les images JPEG déjà réduites.
// La clé dépend du chemin, de la taille, de la date du fichier et des réglages de lecture : un clip
// modifié (ou des réglages changés dans une nouvelle version) est simplement relu et réécrit.
namespace
{
constexpr juce::uint32 clipCacheMagic = 0x43435250; // "PRCC"
constexpr int clipCacheVersion = 1;
}

juce::File& PrismAudioProcessor::clipCacheFolderOverride()
{
    static juce::File folder;
    return folder;
}

juce::File PrismAudioProcessor::clipCacheFolder()
{
    if (clipCacheFolderOverride() != juce::File())
        return clipCacheFolderOverride();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("RAVIE").getChildFile ("Prism").getChildFile ("Clips");
}

juce::File PrismAudioProcessor::clipCacheFile (const juce::File& video)
{
    juce::String key;
    key << video.getFullPathName() << "|" << video.getSize() << "|" << video.getLastModificationTime().toMilliseconds() << "|" << maxClipSide << "|"
        << maxClipFps << "|" << maxClipSeconds << "|" << clipCacheVersion;
    return clipCacheFolder().getChildFile (juce::String::toHexString (key.hashCode64()) + ".prismclip");
}

std::shared_ptr<PrismClip> PrismAudioProcessor::readClipCache (const juce::File& video, size_t budget, bool& cutByBudget) const
{
    cutByBudget = false;
    const auto file = clipCacheFile (video);
    if (! file.existsAsFile())
        return nullptr;
    juce::FileInputStream in (file);
    if (! in.openedOk() || (juce::uint32) in.readInt() != clipCacheMagic || in.readInt() != clipCacheVersion)
        return nullptr;
    auto clip = std::make_shared<PrismClip>();
    clip->fps = in.readDouble();
    clip->truncated = in.readBool();
    const int numUnique = in.readInt(), numFrames = in.readInt();
    if (! (clip->fps > 0.0) || numUnique <= 0 || numFrames < numUnique || numFrames > 100000)
        return nullptr;
    std::vector<int> refs ((size_t) numFrames);
    for (auto& r : refs)
    {
        r = in.readInt();
        if (r < 0 || r >= numUnique)
            return nullptr;
    }
    // Comme à la première lecture : au-delà du budget mémoire des clips, le clip est coupé plus court
    std::vector<std::shared_ptr<const juce::MemoryBlock>> unique;
    size_t used = 0;
    for (int i = 0; i < numUnique; ++i)
    {
        const int size = in.readInt();
        if (size <= 0 || size > 16 * 1024 * 1024 || in.isExhausted())
            return nullptr;
        if (i > 0 && used + (size_t) size > budget)
        {
            cutByBudget = true; // la suite ne tient plus dans la part de ce clip (au moins une image gardée)
            break;
        }
        auto block = std::make_shared<juce::MemoryBlock> ((size_t) size);
        if (in.read (block->getData(), size) != size)
            return nullptr;
        used += (size_t) size;
        unique.push_back (std::move (block));
    }
    for (const int r : refs)
    {
        if (r >= (int) unique.size())
            break;
        clip->frames.push_back (unique[(size_t) r]);
    }
    if (cutByBudget)
        clip->truncated = true;
    file.setLastModificationTime (juce::Time::getCurrentTime()); // gardé en priorité au nettoyage
    return clip->frames.empty() ? nullptr : clip;
}

void PrismAudioProcessor::writeClipCache (const juce::File& video, const PrismClip& clip)
{
    const auto folder = clipCacheFolder();
    if (! folder.createDirectory())
        return;
    // Images uniques (une image répétée n'est écrite qu'une fois) et, pour chaque instant, l'image à montrer
    std::vector<const juce::MemoryBlock*> unique;
    std::vector<int> refs;
    for (const auto& f : clip.frames)
    {
        if (unique.empty() || unique.back() != f.get())
            unique.push_back (f.get());
        refs.push_back ((int) unique.size() - 1);
    }
    const auto file = clipCacheFile (video);
    const auto temp = file.getSiblingFile (file.getFileNameWithoutExtension() + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()) + ".tmp");
    {
        juce::FileOutputStream out (temp);
        if (! out.openedOk())
            return;
        out.writeInt ((int) clipCacheMagic);
        out.writeInt (clipCacheVersion);
        out.writeDouble (clip.fps);
        out.writeBool (clip.truncated);
        out.writeInt ((int) unique.size());
        out.writeInt ((int) refs.size());
        for (const int r : refs)
            out.writeInt (r);
        for (const auto* b : unique)
        {
            out.writeInt ((int) b->getSize());
            out.write (b->getData(), b->getSize());
        }
        out.flush();
        if (out.getStatus().failed())
        {
            temp.deleteFile();
            return; // disque plein... : pas de cache, rien de grave
        }
    }
    if (! temp.moveFileTo (file))
    {
        temp.deleteFile();
        return;
    }
    // Nettoyage : au-delà de 4 Go, les clips servis il y a le plus longtemps sont effacés
    auto cached = folder.findChildFiles (juce::File::findFiles, false, "*.prismclip");
    juce::int64 total = 0;
    for (const auto& c : cached)
        total += c.getSize();
    if (total <= maxClipCacheBytes)
        return;
    std::sort (cached.begin(), cached.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() < b.getLastModificationTime(); });
    for (const auto& c : cached)
    {
        if (total <= maxClipCacheBytes)
            break;
        if (c == file)
            continue;
        total -= c.getSize();
        c.deleteFile();
    }
}

void PrismAudioProcessor::trimClip (PrismClip& clip, size_t allowance)
{
    // Garde le début du clip tant que ses images tiennent dans allowance (au moins une image)
    size_t used = 0;
    const juce::MemoryBlock* last = nullptr;
    for (size_t i = 0; i < clip.frames.size(); ++i)
    {
        const auto* b = clip.frames[i].get();
        if (b != last)
        {
            if (i > 0 && used + b->getSize() > allowance)
            {
                clip.frames.resize (i);
                clip.truncated = true;
                return;
            }
            used += b->getSize();
            last = b;
        }
    }
}

std::shared_ptr<PrismImage> PrismAudioProcessor::loadClipFile (const juce::File& f, size_t& budget, size_t share)
{
    auto makeEntry = [&f] (std::shared_ptr<PrismClip> clip, const juce::Image& first)
    {
        auto entry = std::make_shared<PrismImage>();
        entry->id = f.getFullPathName() + "@" + juce::String (f.getLastModificationTime().toMilliseconds());
        entry->name = f.getFileNameWithoutExtension();
        entry->image = first;
        const double tk = 160.0 / juce::jmax (first.getWidth(), first.getHeight());
        entry->thumbnail = first.rescaled (juce::jmax (1, juce::roundToInt (first.getWidth() * tk)), juce::jmax (1, juce::roundToInt (first.getHeight() * tk)),
                                           juce::Graphics::mediumResamplingQuality);
        entry->clip = std::move (clip);
        return entry;
    };
    // Déjà lu lors d'un démarrage précédent : relu depuis le cache disque
    bool cutByBudget = false;
    if (auto cached = readClipCache (f, juce::jmin (budget, share), cutByBudget))
    {
        const auto first = cached->decode (0);
        if (first.isValid())
        {
            budget -= juce::jmin (budget, cached->bytes());
            loadingPercent.store (100);
            clipsFromCache.fetch_add (1);
            return makeEntry (std::move (cached), first.convertedToFormat (juce::Image::ARGB));
        }
    }

    auto clip = std::make_shared<PrismClip>();
    juce::Image first;
    juce::JPEGImageFormat jpeg;
    jpeg.setQuality (0.82f);
    double keepEvery = 1.0 / maxClipFps;
    int next = 0; // prochaine image gardée (instant next / fps)
    size_t used = 0;

    prism::video::DecodeSettings settings;
    settings.path = f.getFullPathName().toStdString();
    settings.maxSide = maxClipSide;
    settings.maxSeconds = maxClipSeconds + 0.5;
    std::string error;
    const bool ok = prism::video::decodeVideo (settings,
        [&] (double sourceFps)
        {
            // On garde la cadence du clip (25, 30...), 30 images/s au plus
            clip->fps = sourceFps >= 5.0 ? juce::jmin (maxClipFps, sourceFps) : maxClipFps;
            keepEvery = 1.0 / clip->fps;
        },
        [&] (prism::video::DecodedFrame& frame)
        {
            if (threadShouldExit())
                return false;
            // Images à garder : toutes celles dont l'instant est atteint (une image de 60 i/s sur deux,
            // une image répétée si le clip en saute une)
            if ((double) next * keepEvery > frame.seconds + 0.5 * keepEvery)
                return true;
            juce::Image img (juce::Image::ARGB, frame.width, frame.height, false);
            {
                juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < frame.height; ++y)
                    std::memcpy (bd.getLinePointer (y), frame.bgra.data() + (size_t) y * (size_t) frame.width * 4, (size_t) frame.width * 4);
            }
            auto block = std::make_shared<juce::MemoryBlock>();
            {
                juce::MemoryOutputStream out (*block, false);
                if (! jpeg.writeImageToStream (img, out))
                    return true;
            }
            if (first.isNull())
                first = img;
            used += block->getSize();
            std::shared_ptr<const juce::MemoryBlock> shared = std::move (block);
            while ((double) next * keepEvery <= frame.seconds + 0.5 * keepEvery)
            {
                clip->frames.push_back (shared);
                ++next;
            }
            loadingPercent.store (juce::jlimit (0, 100, juce::roundToInt (100.0 * frame.seconds / maxClipSeconds)));
            if ((double) next * keepEvery >= maxClipSeconds)
            {
                clip->truncated = true;
                return false;
            }
            return true;
        },
        error);
    if (! ok || clip->frames.empty() || first.isNull())
    {
        DBG ("Prism : clip illisible " << f.getFullPathName() << " : " << error);
        return nullptr;
    }
    clipsDecoded.fetch_add (1);
    // Le cache garde le clip entier ; en mémoire, il est coupé à la part qui lui revient
    if (! threadShouldExit())
        writeClipCache (f, *clip);
    trimClip (*clip, juce::jmin (budget, share));
    budget -= juce::jmin (budget, clip->bytes());
    return makeEntry (std::move (clip), first);
}

std::shared_ptr<PrismImage> PrismAudioProcessor::loadImageFile (const juce::File& f, size_t& budget)
{
    juce::MemoryBlock data;
    if (! f.loadFileAsData (data) || data.isEmpty())
        return nullptr;
    auto img = juce::ImageFileFormat::loadFrom (data.getData(), data.getSize());
    if (! img.isValid())
        return nullptr;
    // Photo de téléphone : l'appareil enregistre l'image couchée et note dans l'EXIF comment la redresser
    const int orientation = prism::imageload::readOrientation (data.getData(), data.getSize());
    data.reset();
    const bool swap = orientation >= 5;
    const int w = swap ? img.getHeight() : img.getWidth(), h = swap ? img.getWidth() : img.getHeight();
    // Assez de pixels pour remplir un écran 1080p sans agrandir ; au-delà du budget mémoire, l'ancienne taille réduite
    auto size = prism::imageload::fitForScreen (w, h, photoScreenW, photoScreenH, maxPhotoSide);
    if ((size_t) size.x * (size_t) size.y * 4 > budget)
    {
        const double k = juce::jmin (1.0, (double) maxImageSide / juce::jmax (w, h));
        size = { juce::jmax (1, juce::roundToInt (w * k)), juce::jmax (1, juce::roundToInt (h * k)) };
    }
    // On réduit avant de tourner (moins de pixels à déplacer)
    img = prism::imageload::downscale (img, swap ? size.y : size.x, swap ? size.x : size.y);
    img = prism::imageload::applyOrientation (img, orientation);
    budget -= juce::jmin (budget, (size_t) img.getWidth() * (size_t) img.getHeight() * 4);
    auto entry = std::make_shared<PrismImage>();
    entry->id = f.getFullPathName() + "@" + juce::String (f.getLastModificationTime().toMilliseconds());
    entry->name = f.getFileNameWithoutExtension();
    entry->image = img;
    const double tk = 160.0 / juce::jmax (img.getWidth(), img.getHeight());
    entry->thumbnail = prism::imageload::downscale (img, juce::roundToInt (img.getWidth() * tk), juce::roundToInt (img.getHeight() * tk));
    return entry;
}

void PrismAudioProcessor::setImageFolder (const juce::String& path)
{
    apvts.state.setProperty ("imageFolder", path, nullptr);
    reloadImages();
}

juce::String PrismAudioProcessor::getImageFolder() const
{
    return apvts.state.getProperty ("imageFolder").toString();
}

void PrismAudioProcessor::reloadImages()
{
    stopThread (4000);
    {
        const juce::ScopedLock sl (imageLock);
        loadingFolder = getImageFolder();
    }
    if (loadingFolder.isEmpty())
    {
        const juce::ScopedLock sl (imageLock);
        images.clear();
        if (! lookFolderNamesFromState)
            rememberLookFolderNames();
        imageFolders.clear();
        folderStatus.store (FolderStatus::none);
        imageVersion.fetch_add (1);
        return;
    }
    folderStatus.store (FolderStatus::loading);
    startThread (juce::Thread::Priority::low);
}

void PrismAudioProcessor::run()
{
    juce::String path;
    {
        const juce::ScopedLock sl (imageLock);
        path = loadingFolder;
    }
    const juce::File folder (path);
    if (! folder.isDirectory())
    {
        const juce::ScopedLock sl (imageLock);
        images.clear();
        if (! lookFolderNamesFromState)
            rememberLookFolderNames();
        imageFolders.clear();
        folderStatus.store (FolderStatus::missing);
        imageVersion.fetch_add (1);
        return;
    }
    // Les fichiers à la racine d'abord, puis ceux de chaque sous-dossier (un seul niveau), tout par ordre alphabétique :
    // 01-..., 02-... pour choisir l'ordre du diaporama. Sans sous-dossier, rien ne change par rapport à avant.
    auto listFiles = [] (const juce::File& dir)
    {
        auto found = dir.findChildFiles (juce::File::findFiles, false);
        found.removeIf ([] (const juce::File& f) { return ! isImageFile (f) || f.isHidden(); });
        found.sort();
        return found;
    };
    auto subDirs = folder.findChildFiles (juce::File::findDirectories, false);
    subDirs.removeIf ([] (const juce::File& d) { return d.isHidden() || d.getFileName().startsWithChar ('.'); });
    subDirs.sort();
    std::vector<std::pair<juce::File, int>> files; // fichier, sous-dossier (0 = racine)
    for (const auto& f : listFiles (folder))
        files.emplace_back (f, 0);
    juce::StringArray folderNames;
    for (const auto& dir : subDirs)
    {
        auto inside = listFiles (dir);
        if (inside.isEmpty())
            continue; // sous-dossier sans image ni clip : pas proposé
        if (folderNames.size() >= maxImageFolders)
            break;
        folderNames.add (dir.getFileName());
        for (const auto& f : inside)
            files.emplace_back (f, folderNames.size());
    }

    std::vector<std::shared_ptr<const PrismImage>> loaded;
    std::map<juce::String, std::shared_ptr<const PrismImage>> cache;
    {
        const juce::ScopedLock sl (imageLock);
        cache = imageCache;
        // Avant que les numéros des sous-dossiers ne bougent : le sous-dossier de chaque look, par son nom
        if (! lookFolderNamesFromState)
            rememberLookFolderNames();
        // Les noms des sous-dossiers sont connus tout de suite (menu SOUS-DOSSIER rempli pendant la lecture des clips,
        // qui peut durer plusieurs minutes) ; les looks retrouvent leur sous-dossier dès maintenant
        imageFolders = folderNames;
        remapLookFolders();
    }
    // Une même image garde son décodage ; seul son numéro de sous-dossier peut changer (sous-dossier ajouté)
    auto withFolder = [] (std::shared_ptr<const PrismImage> e, int folderIndex) -> std::shared_ptr<const PrismImage>
    {
        if (e == nullptr || e->folder == folderIndex)
            return e;
        auto copy = std::make_shared<PrismImage> (*e);
        copy->folder = folderIndex;
        return copy;
    };
    size_t clipBudget = maxClipMemory, photoBudget = maxPhotoMemory;
    // Mémoire des clips partagée équitablement : chaque clip a droit au plus à la mémoire restante divisée par
    // le nombre de clips restant à lire (un clip plus court laisse sa part aux suivants). Avant, les derniers clips
    // n'avaient plus rien et restaient figés sur une image.
    int clipsLeft = 0;
    for (size_t i = 0; i < files.size() && (int) i < maxLoadedImages; ++i)
        clipsLeft += isVideoFile (files[i].first) ? 1 : 0;
    loadingCount.store (juce::jmin (maxLoadedImages, (int) files.size()));
    for (const auto& [f, folderIndex] : files)
    {
        if (threadShouldExit())
            return;
        if ((int) loaded.size() >= maxLoadedImages)
            break;
        loadingIndex.store ((int) loaded.size());
        loadingPercent.store (0);
        const auto id = f.getFullPathName() + "@" + juce::String (f.getLastModificationTime().toMilliseconds());
        if (auto it = cache.find (id); it != cache.end())
        {
            if (it->second->clip != nullptr)
            {
                clipBudget -= juce::jmin (clipBudget, it->second->clip->bytes());
                --clipsLeft;
            }
            else
                photoBudget -= juce::jmin (photoBudget, (size_t) it->second->image.getWidth() * (size_t) it->second->image.getHeight() * 4);
            loaded.push_back (withFolder (it->second, folderIndex));
            continue;
        }
        if (isVideoFile (f))
        {
            const size_t share = clipBudget / (size_t) juce::jmax (1, clipsLeft--);
            if (auto entry = loadClipFile (f, clipBudget, share))
            {
                entry->folder = folderIndex;
                loaded.push_back (entry);
                // Un clip est long à lire : on montre déjà ce qui est prêt
                const juce::ScopedLock sl (imageLock);
                images = loaded;
                imageVersion.fetch_add (1);
            }
        }
        else if (auto entry = loadImageFile (f, photoBudget))
        {
            entry->folder = folderIndex;
            loaded.push_back (entry);
        }
    }
    const juce::ScopedLock sl (imageLock);
    imageCache.clear();
    for (auto& e : loaded)
        imageCache[e->id] = e;
    images = std::move (loaded);
    imageFolders = folderNames;
    remapLookFolders();
    folderStatus.store (images.empty() ? FolderStatus::empty : FolderStatus::ready);
    imageVersion.fetch_add (1);
}

void PrismAudioProcessor::rememberLookFolderNames()
{
    if (imageFolders.isEmpty())
        return; // rien de chargé encore : on garde les noms déjà connus
    const int fi = lookIndex ("imgfolder");
    for (int slot = 1; slot <= numLooks; ++slot)
    {
        const int index = juce::roundToInt (looks[(size_t) slot - 1][(size_t) fi].load());
        lookFolderNames[(size_t) slot - 1] = index >= 1 && index <= imageFolders.size() ? imageFolders[index - 1] : juce::String();
    }
}

void PrismAudioProcessor::remapLookFolders()
{
    const int fi = lookIndex ("imgfolder");
    for (int slot = 1; slot <= numLooks; ++slot)
    {
        const auto& name = lookFolderNames[(size_t) slot - 1];
        if (name.isEmpty())
            continue;
        if (const int j = imageFolders.indexOf (name); j >= 0)
            looks[(size_t) slot - 1][(size_t) fi].store ((float) (j + 1));
        // sous-dossier renommé ou retiré : le numéro reste ; sans images à ce numéro, le look prend TOUS
    }
    lookFolderNamesFromState = false;
}

juce::StringArray PrismAudioProcessor::getImageFolders() const
{
    const juce::ScopedLock sl (imageLock);
    return imageFolders;
}

std::vector<std::shared_ptr<const PrismImage>> PrismAudioProcessor::getImages() const
{
    const juce::ScopedLock sl (imageLock);
    return images;
}

//==============================================================================
void PrismAudioProcessor::setText (const juce::String& text)
{
    // Chaque texte (séparé par « ; ») est limité à maxTextLength caractères, 8 textes au plus
    auto lines = juce::StringArray::fromTokens (text.replaceCharacters ("\r\n\t", "   "), ";", {});
    lines.removeRange (maxTextLines, lines.size());
    for (auto& line : lines)
        line = line.substring (0, maxTextLength);
    const auto clean = lines.joinIntoString (";");
    if (clean == getText())
        return;
    apvts.state.setProperty ("text", clean, nullptr);
    textVersion.fetch_add (1);
}

juce::String PrismAudioProcessor::getText() const
{
    return apvts.state.getProperty ("text").toString();
}

void PrismAudioProcessor::showMessage (const juce::String& text, double seconds)
{
    {
        const juce::ScopedLock sl (messageLock);
        message = text.trim().toUpperCase().substring (0, maxMessageLength);
    }
    messageUntilMs.store (seconds > 0.0 ? juce::Time::getMillisecondCounterHiRes() + 1000.0 * seconds : -1.0);
    messageVersion.fetch_add (1);
}

juce::String PrismAudioProcessor::getMessage() const
{
    const juce::ScopedLock sl (messageLock);
    return message;
}

bool PrismAudioProcessor::messageActive() const noexcept
{
    const double until = messageUntilMs.load();
    if (until == 0.0)
        return false;
    if (until > 0.0 && juce::Time::getMillisecondCounterHiRes() > until)
        return false;
    const juce::ScopedLock sl (messageLock);
    return message.isNotEmpty();
}

juce::StringArray PrismAudioProcessor::getTextLines() const
{
    auto lines = juce::StringArray::fromTokens (getText(), ";", {});
    for (auto& line : lines)
        line = line.trim();
    return lines;
}

//==============================================================================
void PrismAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState(); // contient aussi le chemin du dossier d'images
    state.setProperty ("version", 8, nullptr);
    if (isLive())
    {
        state.setProperty ("livebpm", liveBpm.load(), nullptr);
        state.setProperty ("livesource", liveSource.load(), nullptr);
        state.setProperty ("tapmidi", tapMidi.load(), nullptr);
        state.setProperty ("notescenes", midiNotesScenes.load(), nullptr);
        juce::StringArray codes;
        for (const auto& a : midiActions)
            codes.add (juce::String (a.load()));
        state.setProperty ("midimap", codes.joinIntoString (","), nullptr);
        state.setProperty ("tempomin", tempoDetector.minBpm.load(), nullptr);
        juce::StringArray steps;
        for (int i = 0; i < setlistLength.load(); ++i)
            steps.add (juce::String (setlist[(size_t) i].load()) + ":" + setlistNames[i].replace (",", " ").replace (":", " "));
        state.setProperty ("setlist", steps.joinIntoString (","), nullptr);
        state.setProperty ("setlistpos", setlistPos.load(), nullptr);
        state.setProperty ("autolooks", juce::String ((int) autoLooks.load()) + "," + juce::String (autoLooksBars.load()), nullptr);
        state.setProperty ("avance", juce::String (advanceImageMs.load(), 0) + "," + juce::String (advanceLightsMs.load(), 0), nullptr);
        state.setProperty ("remote", remoteEnabled.load(), nullptr);
        state.setProperty ("spout", spoutOut.load(), nullptr);
        state.setProperty ("remoteport", remotePort.load(), nullptr);
        state.setProperty ("remotecode", remoteCode.load(), nullptr);
        state.setProperty ("dropcue", juce::StringArray { juce::String ((int) dropEnabled.load()), juce::String (dropLook.load()),
                                                          juce::String (dropBars.load()), juce::String (dropBreakBars.load()),
                                                          juce::String ((int) dropFlash.load()), juce::String ((int) dropRealign.load()) }
                                          .joinIntoString (","),
                           nullptr);
    }
    if (mappingActive())
    {
        juce::StringArray corners;
        for (const auto& c : mapCorners)
            corners.add (juce::String (c.load(), 5));
        state.setProperty ("mapping", corners.joinIntoString (","), nullptr);
    }
    state.setProperty ("stagequality", stageQuality.load(), nullptr);
    state.setProperty ("stagewindowed", stageWindowed.load(), nullptr);
    std::array<juce::String, numLooks> folderNames;
    {
        const juce::ScopedLock sl (imageLock);
        if (! lookFolderNamesFromState)
            rememberLookFolderNames();
        folderNames = lookFolderNames;
    }
    juce::ValueTree lookTree ("LOOKS");
    for (int slot = 1; slot <= numLooks; ++slot)
        if (hasLook (slot))
        {
            juce::ValueTree look ("LOOK");
            look.setProperty ("slot", slot, nullptr);
            for (size_t i = 0; i < lookParamIds.size(); ++i)
                look.setProperty (lookParamIds[i], lookValue (slot, (int) i), nullptr);
            // le sous-dossier aussi par son nom : retrouvé même si un autre sous-dossier est ajouté entre-temps
            if (folderNames[(size_t) slot - 1].isNotEmpty())
                look.setProperty ("imgfoldername", folderNames[(size_t) slot - 1], nullptr);
            lookTree.appendChild (look, nullptr);
        }
    state.appendChild (lookTree, nullptr);
    if (isLive())
        if (auto lights = getLightsState(); lights.isValid())
            state.appendChild (lights, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    // Anciennes versions : AUTO était l'index 3 (v1), 7 (v2), 8 (v3), 10 (v4, v5), 11 (v6) puis 12 (v7), il est maintenant à 14
    const int version = (int) state.getProperty ("version", 1);
    if (state.hasProperty ("livebpm"))
    {
        liveBpm.store (juce::jlimit (40.0, 250.0, (double) state.getProperty ("livebpm")));
        liveSource.store (juce::jlimit (0, 2, (int) state.getProperty ("livesource", 0)));
        tapMidi.store ((int) state.getProperty ("tapmidi", 0));
        midiNotesScenes.store ((bool) state.getProperty ("notescenes", false));
        const auto codes = juce::StringArray::fromTokens (state.getProperty ("midimap").toString(), ",", "");
        for (int a = 0; a < numMidiActions; ++a)
            midiActions[(size_t) a].store (a < codes.size() ? codes[a].getIntValue() : 0);
        tempoDetector.minBpm.store (juce::jlimit (60.0, 125.0, (double) state.getProperty ("tempomin", 90.0)));
        {
            const auto a = juce::StringArray::fromTokens (state.getProperty ("avance", "0,0").toString(), ",", "");
            advanceImageMs.store (juce::jlimit (0.0f, maxAdvanceMs, a[0].getFloatValue()));
            advanceLightsMs.store (juce::jlimit (0.0f, maxAdvanceMs, a[1].getFloatValue()));
        }
        if (state.hasProperty ("dropcue"))
        {
            const auto d = juce::StringArray::fromTokens (state.getProperty ("dropcue").toString(), ",", "");
            auto at = [&d] (int i, int fallback) { return i < d.size() ? d[i].getIntValue() : fallback; };
            dropEnabled.store (at (0, 1) != 0);
            dropLook.store (juce::jlimit (0, numLooks, at (1, 0)));
            dropBars.store (juce::jlimit (1, 64, at (2, 8)));
            dropBreakBars.store (juce::jlimit (1, 16, at (3, 2)));
            dropFlash.store (at (4, 1) != 0);
            dropRealign.store (at (5, 1) != 0);
        }
        {
            // LOOKS AUTO : marche / arrêt, N mesures (0 = au drop)
            const auto a = juce::StringArray::fromTokens (state.getProperty ("autolooks", "0,8").toString(), ",", "");
            autoLooks.store (a[0].getIntValue() != 0);
            autoLooksRestart.store (true);
            const int bars = a.size() > 1 ? a[1].getIntValue() : 8;
            autoLooksBars.store (bars == 0 || bars == 4 || bars == 8 || bars == 16 || bars == 32 ? bars : 8);
        }
        {
            const auto steps = juce::StringArray::fromTokens (state.getProperty ("setlist").toString(), ",", "");
            juce::StringArray names;
            int n = 0;
            for (const auto& step : steps)
            {
                if (n >= maxSetlist || step.isEmpty())
                    continue;
                setlist[(size_t) n].store (juce::jlimit (1, numLooks, step.upToFirstOccurrenceOf (":", false, false).getIntValue()));
                names.add (step.fromFirstOccurrenceOf (":", false, false));
                ++n;
            }
            setSetlistNames (names);
            setlistLength.store (n);
            setlistPos.store (juce::jlimit (-1, n - 1, (int) state.getProperty ("setlistpos", -1)));
            remoteEnabled.store ((bool) state.getProperty ("remote", false));
            spoutOut.store ((bool) state.getProperty ("spout", false));
            remotePort.store (juce::jlimit (1024, 65535, (int) state.getProperty ("remoteport", 8080)));
            if (const int code = (int) state.getProperty ("remotecode", 0); code >= 1000 && code <= 9999)
                remoteCode.store (code);
        }
        for (auto id : { "livebpm", "livesource", "tapmidi", "notescenes", "tempomin", "midimap", "dropcue", "autolooks", "setlist", "setlistpos", "remote", "remoteport", "remotecode", "spout" })
            state.removeProperty (id, nullptr);
    }
    // Plein écran : qualité et fenêtre (absents des anciennes sessions : AUTO, fenêtré)
    stageQuality.store (juce::jlimit (0, 3, (int) state.getProperty ("stagequality", 0)));
    stageWindowed.store ((bool) state.getProperty ("stagewindowed", true));
    state.removeProperty ("stagequality", nullptr);
    state.removeProperty ("stagewindowed", nullptr);
    // Mapping vidéo du plein écran
    resetMapping();
    if (state.hasProperty ("mapping"))
    {
        const auto corners = juce::StringArray::fromTokens (state.getProperty ("mapping").toString(), ",", "");
        if (corners.size() == (int) mapCorners.size())
            for (size_t i = 0; i < mapCorners.size(); ++i)
                mapCorners[i].store (juce::jlimit (-0.5f, 1.5f, corners[(int) i].getFloatValue()));
        state.removeProperty ("mapping", nullptr);
    }
    if (version < 4)
        for (auto child : state)
            if (child.getProperty ("id").toString() == "scene")
            {
                const int v = (int) child.getProperty ("value");
                if ((version < 2 && v == 3) || (version == 2 && v == 7) || (version == 3 && v == 8))
                    child.setProperty ("value", autoScene, nullptr);
            }
    if (version >= 4 && version < 6) // FRACTAL a pris l'index 10, AUTO passe à 11
        for (auto child : state)
            if (child.getProperty ("id").toString() == "scene" && (int) child.getProperty ("value") == fractalScene)
                child.setProperty ("value", autoScene, nullptr);
    if (version == 6) // BOUNCE a pris l'index 11, AUTO passe à 12
        for (auto child : state)
            if (child.getProperty ("id").toString() == "scene" && (int) child.getProperty ("value") == bounceScene)
                child.setProperty ("value", autoScene, nullptr);
    if (version == 7) // RUBANS et FAISCEAUX ont pris les index 12 et 13, AUTO passe à 14
        for (auto child : state)
            if (child.getProperty ("id").toString() == "scene" && (int) child.getProperty ("value") == ribbonsScene)
                child.setProperty ("value", autoScene, nullptr);
    // Looks : lus puis retirés de l'arbre (l'arbre des paramètres ne garde que les paramètres)
    for (auto& used : lookUsed)
        used.store (false);
    std::array<juce::String, numLooks> folderNames;
    const auto lookTree = state.getChildWithName ("LOOKS");
    for (const auto& look : lookTree)
    {
        const int slot = (int) look.getProperty ("slot", 0);
        if (slot < 1 || slot > numLooks)
            continue;
        folderNames[(size_t) slot - 1] = look.getProperty ("imgfoldername").toString();
        for (size_t i = 0; i < lookParamIds.size(); ++i)
        {
            // un réglage absent (look d'une version plus ancienne) prend sa valeur par défaut
            auto* p = apvts.getParameter (lookParamIds[i]);
            const float def = p->convertFrom0to1 (p->getDefaultValue());
            float v = (float) look.getProperty (lookParamIds[i], def);
            if (version < 6 && juce::String (lookParamIds[i]) == "scene" && juce::roundToInt (v) == fractalScene)
                v = (float) autoScene; // look d'avant FRACTAL réglé sur AUTO
            if (version == 6 && juce::String (lookParamIds[i]) == "scene" && juce::roundToInt (v) == bounceScene)
                v = (float) autoScene; // look d'avant BOUNCE réglé sur AUTO
            if (version == 7 && juce::String (lookParamIds[i]) == "scene" && juce::roundToInt (v) == ribbonsScene)
                v = (float) autoScene; // look d'avant RUBANS réglé sur AUTO
            looks[(size_t) slot - 1][i].store (v);
        }
        lookUsed[(size_t) slot - 1].store (true);
    }
    state.removeChild (lookTree, nullptr);
    {
        const juce::ScopedLock sl (imageLock);
        lookFolderNames = folderNames;
        lookFolderNamesFromState = true; // appliqués à la fin du chargement du dossier (ou tout de suite plus bas)
    }
    // Lumières DMX (appli autonome) : gardées à part, comme les looks
    if (const auto lights = state.getChildWithName ("LIGHTS"); lights.isValid())
    {
        setLightsState (lights.createCopy());
        state.removeChild (lights, nullptr);
        lightsVersion.fetch_add (1);
    }

    const auto previousFolder = getImageFolder();
    const auto previousText = getText();
    apvts.replaceState (state);
    if (getText() != previousText)
        textVersion.fetch_add (1);
    ravie::ui::syncParametersToState (apvts);
    if (getImageFolder() != previousFolder || folderStatus.load() == FolderStatus::none)
        reloadImages();
    else if (folderStatus.load() != FolderStatus::loading)
    {
        // même dossier, déjà chargé : les sous-dossiers des looks d'après leur nom
        const juce::ScopedLock sl (imageLock);
        remapLookFolders();
    }
}

bool PrismAudioProcessor::saveShowFile (const juce::File& file, const juce::String& appVersion)
{
    juce::MemoryBlock block;
    getStateInformation (block);
    auto state = getXmlFromBinary (block.getData(), (int) block.getSize());
    if (state == nullptr)
        return false;
    juce::XmlElement show ("PRISMSHOW");
    show.setAttribute ("format", 1);
    show.setAttribute ("app", appVersion);
    show.setAttribute ("saved", juce::Time::getCurrentTime().toISO8601 (true));
    show.addChildElement (state.release());
    file.getParentDirectory().createDirectory();
    return show.writeTo (file);
}

bool PrismAudioProcessor::loadShowFile (const juce::File& file, juce::String& error)
{
    auto show = juce::XmlDocument::parse (file);
    auto* state = show != nullptr && show->hasTagName ("PRISMSHOW") ? show->getChildByName (apvts.state.getType()) : nullptr;
    if (state == nullptr)
    {
        error = "Ce fichier n'est pas un show de Prism Live."_fr;
        return false;
    }
    // Le boîtier DMX dépend de l'ordinateur (COM3 sous Windows, /dev/cu.usbserial... sur Mac) : on garde celui d'ici
    const auto localPort = getLightsState().getProperty ("port").toString();
    if (localPort.isNotEmpty())
        if (auto* lights = state->getChildByName ("LIGHTS"))
            lights->setAttribute ("port", localPort);
    juce::MemoryBlock block;
    copyXmlToBinary (*state, block);
    setStateInformation (block.getData(), (int) block.getSize());
    return true;
}

juce::AudioProcessorEditor* PrismAudioProcessor::createEditor()
{
    prismUseEmbeddedFont(); // avant tout composant : même police dans Ableton, sous Windows et sur Mac
    return new ravie::ui::EditorShell<PrismAudioProcessorEditor> (*this);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismAudioProcessor(); }

//==============================================================================
bool PrismAudioProcessor::startInputCapture (double seconds)
{
    if (captureState.load (std::memory_order_acquire) == captureRecording)
        return false;
    // Le fil audio ne touche pas au tampon tant que l'enregistrement n'est pas lancé
    const int length = juce::jmax (1, (int) (seconds * currentSampleRate.load()));
    if ((int) captureL.size() < length)
    {
        captureL.assign ((size_t) length, 0.0f);
        captureR.assign ((size_t) length, 0.0f);
    }
    captureLength = length;
    captureRate = currentSampleRate.load();
    captureWritten.store (0, std::memory_order_relaxed);
    captureStop.store (false, std::memory_order_relaxed);
    captureState.store (captureRecording, std::memory_order_release);
    return true;
}

bool PrismAudioProcessor::startKickCalibration()
{
    const int state = calibState.load (std::memory_order_acquire);
    if (state == calibrationListening || state == calibrationComputing || ! startInputCapture (10.0))
        return false;
    if (calibThread.joinable())
        calibThread.join(); // le calcul d'avant est fini (état « fini »)
    calibState.store (calibrationListening, std::memory_order_release);
    calibThread = std::thread ([this]
    {
        // 1. Attendre la fin des 10 s d'écoute (sans carte son, aucun bloc n'arrive : on abandonne après 13 s)
        const auto started = std::chrono::steady_clock::now();
        while (captureState.load (std::memory_order_acquire) == captureRecording)
        {
            if (calibQuit.load())
                return;
            if (std::chrono::steady_clock::now() - started > std::chrono::seconds (13))
            {
                captureStop.store (true);
                if (juce::Time::getMillisecondCounterHiRes() - lastBlockMs.load() > 1000.0)
                    captureState.store (captureFinished, std::memory_order_release); // le son ne tourne pas
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (50));
        }
        const int frames = captureWritten.load (std::memory_order_acquire);
        std::vector<float> left (captureL.begin(), captureL.begin() + frames), right (captureR.begin(), captureR.begin() + frames);
        const double rate = captureRate;
        captureState.store (captureIdle, std::memory_order_release); // le tampon est libre (pas de WAV écrit)
        calibState.store (calibrationComputing, std::memory_order_release);

        // 2. Le tempo de l'horloge (s'il est sûr), puis le calcul (moins d'une seconde)
        const int src = liveSource.load();
        const bool clockSure = src != sourceAudio || linkActive.load() || detectedLocked.load();
        const double bpm = clockSure ? hostBpm.load() : 0.0;
        auto* sens = apvts.getParameter ("sens");
        const float before = sens->convertFrom0to1 (sens->getValue());
        const auto result = prism::calibrateKick (left.data(), right.data(), (int) left.size(), rate, bpm, before);
        if (result.outcome == prism::KickCalibration::calibrated && std::abs (result.sensitivity - before) > 0.001f)
            sens->setValueNotifyingHost (sens->convertTo0to1 (result.sensitivity));
        calibResult = result;
        calibState.store (calibrationDone, std::memory_order_release);
    });
    return true;
}

float PrismAudioProcessor::inputCaptureProgress() const noexcept
{
    const int state = captureState.load (std::memory_order_acquire);
    if (state == captureIdle)
        return -1.0f;
    return captureLength > 0 ? (float) captureWritten.load (std::memory_order_acquire) / (float) captureLength : 0.0f;
}

juce::File PrismAudioProcessor::saveInputCapture()
{
    if (captureState.load (std::memory_order_acquire) != captureFinished)
        return {};
    const int frames = captureWritten.load (std::memory_order_acquire);
    captureState.store (captureIdle, std::memory_order_release);
    if (frames <= 0)
        return {};
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE Prism Live").getChildFile ("Enregistrements");
    dir.createDirectory();
    auto file = dir.getChildFile ("Prism entree " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".wav");
    std::unique_ptr<juce::OutputStream> stream (new juce::FileOutputStream (file));
    if (static_cast<juce::FileOutputStream*> (stream.get())->failedToOpen())
        return {};
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                     .withSampleRate (captureRate)
                                                                     .withNumChannels (2)
                                                                     .withBitsPerSample (24));
    if (writer == nullptr)
        return {};
    const float* chans[] = { captureL.data(), captureR.data() };
    writer->writeFromFloatArrays (chans, 2, frames);
    writer.reset();
    return file;
}
