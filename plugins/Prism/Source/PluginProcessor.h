#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Analyzer.h"
#include "KickCalibration.h"
#include "TempoDetector.h"
#include "DropDetector.h"
#include "TakeRecorder.h"
#include "LiveInput.h"

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <thread>
#include <vector>

/**
    Un clip vidéo du dossier (MP4, MOV...) : images réduites, gardées en JPEG en mémoire
    (environ 1 Mo par seconde de clip), décodées une à une au moment de les afficher.
*/
struct PrismClip
{
    double fps = 25.0; // cadence gardée (30 au plus)
    std::vector<std::shared_ptr<const juce::MemoryBlock>> frames;
    bool truncated = false; // clip plus long que maxClipSeconds : seul le début est gardé
    int numFrames() const noexcept { return (int) frames.size(); }
    double duration() const noexcept { return frames.empty() ? 0.0 : (double) frames.size() / fps; }
    size_t bytes() const noexcept;
    /** Image n (ARGB) ; image vide si elle est illisible. */
    juce::Image decode (int index) const;
};

/** Une image du dossier : décodée et réduite (pour l'affichage), et sa vignette. Pour un clip : sa première image. */
struct PrismImage
{
    juce::String id; // chemin + date de modification
    juce::Image image, thumbnail;
    juce::String name;
    std::shared_ptr<const PrismClip> clip; // nul : image fixe
    int folder = 0; // 0 : à la racine du dossier ; 1..16 : sous-dossier n° (ordre alphabétique)
};

/**
    PRISM : visuels qui réagissent au son. Le son traverse le plugin sans aucune modification ;
    le processeur ne fait qu'analyser (kick, hats, bandes) et noter la position d'Ableton.
*/
class PrismAudioProcessor : public juce::AudioProcessor, private juce::Thread
{
public:
    PrismAudioProcessor();
    ~PrismAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Prism"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    prism::Features features;

    // Position d'Ableton : noire au début du dernier bloc, et instant (ms) où on l'a lue
    std::atomic<double> hostPpq { 0.0 }, hostBpm { 120.0 }, hostStampMs { 0.0 };
    std::atomic<bool> hostPlaying { false };

    /** Position estimée maintenant (en noires), extrapolée entre deux blocs audio. */
    double currentPpq() const noexcept;
    // --- Version live (Prisme en appli autonome) : pas d'Ableton, une horloge interne ---
    /** Vrai dans l'appli autonome : horloge interne et sortie audio coupée (on écoute seulement). */
    bool isLive() const noexcept { return wrapperType == wrapperType_Standalone; }
    /** Appli autonome : aucun son n'arrive depuis 4 s (carte son muette, mauvaise entrée, micro refusé, ou
        pas encore de musique). Les visuels respirent alors seuls sur l'horloge ; les lumières ne changent pas. */
    bool inputSilent() const noexcept
    {
        return isLive() && juce::Time::getMillisecondCounterHiRes() - lastSoundMs.load (std::memory_order_relaxed) > 4000.0;
    }
    /** Tempo de l'horloge interne (BPM). */
    std::atomic<double> liveBpm { 124.0 };
    /** Position de l'horloge interne (noires), avancée à chaque bloc audio. */
    std::atomic<double> livePpq { 0.0 };
    /** Demande de recaler l'horloge : le prochain bloc tombe sur un temps 1 (début de mesure). */
    std::atomic<bool> liveDownbeat { false };
    /** Crête du signal entrant (le vu-mètre la relâche). */
    std::atomic<float> inputPeak { 0.0f };

    /** D'où vient le tempo : réglé à la main (et TAP), détecté dans le son, ou Ableton Link. */
    enum LiveSource { sourceManual = 0, sourceAudio = 1, sourceLink = 2 };
    std::atomic<int> liveSource { sourceManual };

    /** Horloge extérieure (Ableton Link, fournie par l'appli). Appelée dans le fil audio. */
    struct ExternalClock
    {
        virtual ~ExternalClock() = default;
        /** Position (noires, mesures de 4 alignées) et tempo maintenant ; faux si personne d'autre n'est connecté. */
        virtual bool read (double& beat, double& bpm) noexcept = 0;
        /** Même chose, lu ailleurs que dans le fil du son (horloge de secours sans carte son). */
        virtual bool readOffAudioThread (double& beat, double& bpm) noexcept { return read (beat, bpm); }
        virtual void setEnabled (bool) = 0;
        virtual int numPeers() const noexcept = 0;
    };
    std::atomic<ExternalClock*> externalClock { nullptr };
    /** Appli autonome : horloge de secours quand la carte son ne tourne plus (débranchée, perdue). Sans elle,
        l'image et les lumières se figeraient sur le même temps. Appelée 40 fois par seconde par le fil DMX. */
    void runClockWithoutAudio() noexcept;
    /** Heure du dernier bloc de son reçu (ms). */
    std::atomic<double> lastBlockMs { 0.0 };
    std::atomic<double> lastSoundMs { -1.0e9 }; // dernier bloc où le son dépassait environ -50 dB
    /** Vrai quand le tempo vient vraiment de Link (au moins une autre appli connectée). */
    std::atomic<bool> linkActive { false };

    /** TAP : un appui = un temps. 2 appuis ou plus donnent le tempo ; chaque appui recale le temps. */
    void tap() noexcept { tapRequestMs.store (juce::Time::getMillisecondCounterHiRes()); }
    /** Pad MIDI du TAP : 0 = aucun, 0x100 + note, 0x200 + numéro de CC. */
    std::atomic<int> tapMidi { 0 };
    /** Le prochain message MIDI (note ou CC) devient le TAP. */
    std::atomic<bool> learnTapMidi { false };
    std::atomic<int> tapCount { 0 }; // nombre d'appuis de la série en cours (affichage)

    /** Lumières DMX (appli autonome) : réglage gardé tel quel dans la session (voir Lights.h). */
    juce::ValueTree getLightsState() const;
    void setLightsState (const juce::ValueTree& tree);
    std::atomic<int> lightsVersion { 0 }; // change quand une session recharge les lumières

    /** Fichier de show (appli autonome, RÉGLAGES > AFFICHAGE, INFOS) : toute la session en un fichier
        .prismshow lisible (XML) : looks, setlist, pads MIDI, drops, lumières, figures et chorés laser.
        Pas la carte son ni les réglages de l'ordinateur. */
    bool saveShowFile (const juce::File& file, const juce::String& appVersion);
    /** Relit un fichier de show. Garde le port DMX de cet ordinateur. Faux (rien changé) si le fichier
        n'est pas un show de Prism. */
    bool loadShowFile (const juce::File& file, juce::String& error);
    /** BLACKOUT des lumières (touche B, bouton de la page Lumières). */
    std::atomic<bool> lightsBlackout { false };
    /** Appli autonome : clavier verrouillé (bouton VERROU, Ctrl+L / Cmd+L). Seuls TAP (espace),
        TEMPS 1 (Entrée) et BLACKOUT (B) passent : une touche effleurée ne change plus la scène. */
    std::atomic<bool> keysLocked { false };
    /** STROBE des lumières tenu à la main (pad MIDI maintenu, bouton du mode SCENE). */
    std::atomic<bool> lightsStrobe { false };
    /** STROBE tenu sur le téléphone : la page le confirme toutes les 300 ms ; sans confirmation
        depuis 1 s (wifi perdu, téléphone en veille), il s'éteint tout seul. */
    void holdStrobe (bool on) noexcept // pad MIDI, mode SCENE : tenu tant qu'on appuie
    {
        remoteStrobeUntilMs.store (0.0);
        lightsStrobe.store (on);
    }
    void holdStrobeFromRemote (bool on) noexcept
    {
        remoteStrobeUntilMs.store (on ? juce::Time::getMillisecondCounterHiRes() + 1000.0 : 0.0);
        lightsStrobe.store (on);
    }
    /** FUMEE (machine à fumée / hazer en DMX) : tenue au pad MIDI, ou bouffée de quelques secondes
        (téléphone, touche H, mode SCENE). */
    std::atomic<bool> fogHeld { false };
    std::atomic<double> fogUntilMs { 0.0 };
    void fogPuff (double seconds) noexcept { fogUntilMs.store (juce::Time::getMillisecondCounterHiRes() + 1000.0 * seconds); }
    bool fogManual() const noexcept { return fogHeld.load() || juce::Time::getMillisecondCounterHiRes() < fogUntilMs.load(); }
    /** Lumières à la main (pads, Launchpad, téléphone) : lyres sur la BOULE (pad tenu, ou bascule du téléphone),
        laser coupé (bascule), flash blanc d'un groupe (pad tenu ; le téléphone le confirme toutes les 300 ms). */
    std::atomic<bool> aimHeld { false }, aimLatched { false }, lightsLaserKill { false };
    std::atomic<int> lightsLaserCountdown { 0 }; // pad COMPTE À REBOURS : +1 à chaque appui
    std::atomic<int> groupFlashHeld { 0 };
    std::array<std::atomic<double>, 4> remoteFlashUntilMs {};
    bool lightsAimAll() const noexcept { return aimHeld.load() || aimLatched.load(); }
    int lightsGroupFlash() const noexcept
    {
        int mask = groupFlashHeld.load();
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (size_t g = 0; g < remoteFlashUntilMs.size(); ++g)
            if (now < remoteFlashUntilMs[g].load())
                mask |= 1 << (int) g;
        return mask;
    }
    void flashGroupFromRemote (int group, bool on) noexcept
    {
        if (group >= 1 && group <= (int) remoteFlashUntilMs.size())
            remoteFlashUntilMs[(size_t) group - 1].store (on ? juce::Time::getMillisecondCounterHiRes() + 1000.0 : 0.0);
    }
    /** Le STROBE est-il tenu maintenant ? (éteint celui du téléphone s'il n'est plus confirmé) */
    bool strobeHeld() noexcept
    {
        const double until = remoteStrobeUntilMs.load();
        if (until > 0.0 && juce::Time::getMillisecondCounterHiRes() > until)
        {
            remoteStrobeUntilMs.store (0.0);
            lightsStrobe.store (false);
        }
        return lightsStrobe.load();
    }

    /** Faisceaux des vraies lumières (Prism Live, page Lumières) pour la scène FAISCEAUX : écrits par la sortie DMX,
        lus par les visuels. x = position sur le pont (0..1), angle (radians, 0 = vers le bas), ouverture, niveau 0..1. */
    struct Beam
    {
        float x = 0.5f, angle = 0.0f, spread = 0.1f, level = 0.0f;
        juce::uint32 argb = 0xffffffff;
    };
    static constexpr int maxBeams = 12;
    void setBeams (const Beam* b, int n) noexcept
    {
        const juce::SpinLock::ScopedLockType sl (beamLock);
        numBeams = juce::jlimit (0, maxBeams, n);
        for (int i = 0; i < numBeams; ++i)
            beams[(size_t) i] = b[i];
        beamsStampMs = juce::Time::getMillisecondCounterHiRes();
    }
    /** Faisceaux reçus il y a moins d'une seconde (0 : pas de lumières, la scène invente les siens). */
    int getBeams (std::array<Beam, maxBeams>& out) const noexcept
    {
        const juce::SpinLock::ScopedLockType sl (beamLock);
        if (juce::Time::getMillisecondCounterHiRes() - beamsStampMs > 1000.0)
            return 0;
        out = beams;
        return numBeams;
    }

    // --- Contrôleur MIDI (appli autonome) : chaque action peut être apprise sur un pad / bouton ---
    enum MidiAction
    {
        midiLook1 = 0, // .. midiLook1 + 7
        midiLookOff = 8, midiLookNext, midiLookPrev, midiStrobe, midiBlackout, midiDownbeat, midiDrop, midiSetNext, midiSetPrev,
        // ajoutées ensuite (l'ordre est celui de la sauvegarde « midimap » : toujours ajouter à la fin)
        midiLook9,              // .. midiLook9 + 7 : LOOKS 9 à 16 (banque B)
        midiFog = midiLook9 + 8, // FUMEE tant que le pad est tenu
        midiBankToggle,         // passe de la banque A à la B (et retour)
        midiAimAll,             // toutes les lyres sur la BOULE tant que le pad est tenu
        midiLaserKill,          // laser coupé / relancé
        midiFlashGroup1,        // .. midiFlashGroup1 + 3 : flash blanc d'un groupe tant que le pad est tenu
        midiLooksAuto = midiFlashGroup1 + 4, // LOOKS AUTO marche / arrêt
        midiLaserCountdown = midiFlashGroup1 + 5, // laser : compte à rebours 4-3-2-1 sur les 4 temps suivants
        numMidiActions
    };
    static juce::String midiActionName (int action);
    /** Joue une action comme un pad appris (Launchpad, fil des messages). */
    void runAction (int action, bool pressed) { runMidiAction (action, pressed); }
    /** Look (1..16) lancé par une action MIDI, 0 si l'action n'est pas un look. */
    static int lookForAction (int action) noexcept
    {
        if (action >= midiLook1 && action < midiLook1 + 8)
            return action - midiLook1 + 1;
        if (action >= midiLook9 && action < midiLook9 + 8)
            return action - midiLook9 + 9;
        return 0;
    }
    /** Action MIDI qui lance le look (1..16). */
    static int actionForLook (int look) noexcept { return look <= 8 ? midiLook1 + look - 1 : midiLook9 + look - 9; }
    /** Pad de chaque action : 0 = aucun, 0x100 + note, 0x200 + numéro de CC (le TAP a son propre pad : tapMidi). */
    std::array<std::atomic<int>, numMidiActions> midiActions {};
    /** Action en apprentissage (-1 = aucune) : le prochain pad frappé lui est assigné. */
    std::atomic<int> learnMidiAction { -1 };
    /** Dernière action jouée au MIDI (affichage) et compteur (change à chaque appui). */
    std::atomic<int> lastMidiAction { -1 }, midiActionCount { 0 };
    /** Appli : une note non apprise change-t-elle la scène (C..B, comme dans Ableton) ? Coupé par défaut :
        un contrôleur DJ envoie des notes pour tous ses boutons (play, cue...). */
    std::atomic<bool> midiNotesScenes { false };
    /** Code MIDI (note / CC) en texte : « NOTE C3 », « CC 21 ». */
    static juce::String midiCodeName (int code);

    // --- Setlist (appli autonome) : enchaînement de looks préparé, on avance d'un pad / d'une touche ---
    static constexpr int maxSetlist = 64;
    std::array<std::atomic<int>, maxSetlist> setlist {}; // look (1..8) de chaque étape
    std::atomic<int> setlistLength { 0 };
    std::atomic<int> setlistPos { -1 };                  // étape en cours (-1 = pas commencée)
    /** Look mémorisé suivant (+1) ou précédent (-1), en boucle (les vides sont sautés). */
    void lookStep (int direction);
    /** Avance (+1) ou recule (-1) d'une étape et lance son look ; s'arrête au bout. Sans setlist : lookStep. */
    void setlistStep (int direction);
    /** Va à une étape précise et lance son look. */
    void setlistGo (int index);
    /** Nom de chaque étape (« INTRO », « DROP 1 »...) : modifié sur le fil des messages seulement ;
        les autres fils (télécommande) lisent une copie avec getSetlistNames(). */
    juce::StringArray setlistNames;
    juce::StringArray getSetlistNames() const { const juce::ScopedLock sl (setlistLock); return setlistNames; }
    void setSetlistNames (const juce::StringArray& names) { const juce::ScopedLock sl (setlistLock); setlistNames = names; }

    // --- LOOKS AUTO (appli autonome) : les looks mémorisés s'enchaînent tout seuls (les vides sont sautés),
    //     toutes les N mesures et au drop. Un look choisi à la main (pad, clavier, écran, setlist, téléphone) reprend la main. ---
    std::atomic<bool> autoLooks { false };
    std::atomic<int> autoLooksBars { 8 };          // 4, 8, 16, 32 ; 0 = au drop seulement
    std::atomic<double> autoLooksDue { -1.0 };     // position (temps) du prochain changement, -1 = au drop / en pause
    std::atomic<int> autoLooksStops { 0 };         // change quand une action manuelle coupe LOOKS AUTO (message à l'écran)
    /** Allume / éteint LOOKS AUTO. */
    void setAutoLooks (bool on) { autoLooks.store (on); }
    /** Look rempli suivant après « from » (0..16), en boucle ; 0 = aucun look mémorisé. */
    int nextFilledLook (int from) const noexcept;

    // --- Télécommande sur téléphone (appli autonome) : page web locale protégée par un code ---
    std::atomic<bool> remoteEnabled { false };
    std::atomic<bool> spoutOut { false }; // Prism Live (Windows) : image envoyée en Spout à OBS, Resolume...
    std::atomic<int> remotePort { 8080 };
    std::atomic<int> remoteCode { 0 }; // 4 chiffres, tiré au hasard au premier lancement

    // --- Drop cues (appli autonome) : break repéré (plus de kick depuis N temps), le kick revient -> drop ---
    std::atomic<bool> dropEnabled { true };
    std::atomic<int> dropLook { 0 };          // look lancé sur le drop (0 = on garde le look)
    std::atomic<int> dropBars { 8 };          // durée du look du drop, en mesures, puis retour au look d'avant
    std::atomic<int> dropBreakBars { 2 };     // mesures sans kick avant d'attendre un drop
    std::atomic<bool> dropFlash { true };     // éclair des visuels et rafale des lumières (FLASH SAFE respecté)
    std::atomic<bool> dropRealign { true };   // le drop devient le temps 1 (sauf Link, qui donne déjà les mesures)
    std::atomic<int> dropState { 0 };         // DropDetector::State (affichage)
    std::atomic<int> dropCount { 0 };         // change à chaque drop (lumières, visuels, affichage)
    std::atomic<bool> dropFlashNow { false }; // le dernier drop demande l'éclair / la rafale
    /** Drop à la main (pad MIDI, bouton) : comme un drop détecté. */
    void triggerDrop() { dropRequest.store (true); }

    // --- Mapping vidéo du plein écran : 4 coins (x, y de 0 à 1, y vers le bas), haut gauche, haut droite,
    //     bas droite, bas gauche. Coins aux angles de l'écran = pas de mapping. Touche M en plein écran. ---
    std::array<std::atomic<float>, 8> mapCorners { { { 0.0f }, { 0.0f }, { 1.0f }, { 0.0f }, { 1.0f }, { 1.0f }, { 0.0f }, { 1.0f } } };
    std::atomic<bool> mapEditing { false };

    // --- Plein écran : QUALITÉ (0 AUTO, 1 100 %, 2 75 %, 3 50 % de la résolution de l'écran) et fenêtre
    //     FENÊTRÉE (Windows : 1 point plus courte que l'écran, voir StageWindow). Sauvés avec la session. ---
    std::atomic<int> stageQuality { 0 };
    std::atomic<bool> stageWindowed { true };
    std::atomic<int> stageAutoLevel { 0 }; // cran trouvé par AUTO (gardé d'une ouverture à l'autre, pas sauvé)
    std::atomic<int> mapSelected { 0 };
    bool mappingActive() const noexcept;
    void resetMapping() noexcept;

    /** Détection du tempo dans le son (toujours active dans l'appli, pour l'afficher). */
    prism::TempoDetector tempoDetector;
    std::atomic<double> detectedBpm { 0.0 }, detectedConfidence { 0.0 };
    /** Le tempo détecté est-il calé (assez sûr et suivi par l'horloge) ? */
    std::atomic<bool> detectedLocked { false };
    // AVANCE IMAGE / AVANCE LUMIÈRES (appli autonome, RÉGLAGES > SON) : le son arrive en retard (carte son,
    // reconnaissance du kick) et l'image encore plus (carte graphique, vidéoprojecteur). Avec une avance, les
    // kicks réguliers sur les temps sont montrés en avance d'autant (voir runKickLead) ; à 0 ms, rien ne change.
    static constexpr float maxAdvanceMs = 200.0f;
    std::atomic<float> advanceImageMs { 0.0f }, advanceLightsMs { 0.0f };
    /** Kicks à montrer par les visuels (appli : avec l'avance ; plug-in : les kicks reconnus) et leur force. */
    uint32_t imageKicks() const noexcept { return isLive() ? imageKickCount.load (std::memory_order_acquire) : features.kickCount.load (std::memory_order_acquire); }
    float imageKickStrength() const noexcept { return isLive() ? imageKickForce.load (std::memory_order_relaxed) : features.kickStrength.load (std::memory_order_relaxed); }
    /** Kicks à montrer par les lumières DMX (avec l'avance) et leur force. */
    std::atomic<uint32_t> lightKickCount { 0 };
    std::atomic<float> lightKickForce { 0.0f };
    /** Temps d'avance (en noires) correspondant à une avance en ms, au tempo de l'horloge. */
    double advanceBeats (float ms) const noexcept { return juce::jlimit (0.0f, maxAdvanceMs, ms) / 60000.0 * liveBpm.load (std::memory_order_relaxed); }
    std::atomic<bool> beatFallback { false }; // filet de sécurité actif : les temps de l'horloge font office de kicks

    // Enregistrement de l'entrée pour envoyer un vrai extrait (fil des messages seulement)
    bool startInputCapture (double seconds);
    void stopInputCapture() noexcept { captureStop.store (true); }
    /** -1 : rien en cours ; sinon 0..1 (1 : fini, à enregistrer avec saveInputCapture). */
    float inputCaptureProgress() const noexcept;
    bool inputCaptureFinished() const noexcept { return captureState.load() == captureFinished; }
    /** Écrit le WAV dans Documents/RAVIE Prism Live/Enregistrements (fichier vide si rien). */
    juce::File saveInputCapture();

    /** CALIBRER (RÉGLAGES > SON) : écoute 10 s, puis règle SENS (voir KickCalibration.h). L'écoute passe par
        le même tampon que ENREGISTRER 30 S ; le calcul tourne sur un fil à part. Faux si déjà occupé. */
    bool startKickCalibration();
    enum CalibrationState { calibrationIdle = 0, calibrationListening, calibrationComputing, calibrationDone };
    int calibrationState() const noexcept { return calibState.load (std::memory_order_acquire); }
    /** Résultat du dernier calcul (à lire quand l'état est calibrationDone). */
    prism::KickCalibration lastCalibration() const noexcept { return calibResult; }

    /** Export vidéo : horloge figée, la position est celle de la fin du dernier bloc (rien n'est extrapolé). */
    bool fixedClock = false;
    double fallbackStampMs = 0.0; // horloge de secours (fil DMX seulement)
    std::atomic<double> hostPpqEnd { 0.0 };

    /** Derniers échantillons (gauche / droite) pour l'oscilloscope et le spectre. */
    static constexpr int ringSize = 8192;
    std::array<float, ringSize> ringL {}, ringR {};
    std::atomic<int> ringWrite { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    /** Copie les n derniers échantillons (n <= ringSize), du plus ancien au plus récent. */
    void copyRecent (float* left, float* right, int n) const noexcept;

    static constexpr int imageScene = 7, retroScene = 8, textScene = 9, fractalScene = 10, bounceScene = 11, ribbonsScene = 12, beamsScene = 13,
                         autoScene = 14; // index dans le paramètre "scene"
    static constexpr int numPalettes = 7;
    /** Scène imposée par une note MIDI (C = TUNNEL ... G = IMAGE, G# = retour au réglage, A = RETRO, A# = TEXT, B = FRACTAL) ; -1 = aucune. */
    std::atomic<int> midiScene { -1 };

    // --- Images : un dossier, chargé en tâche de fond. La session ne garde que son chemin. ---
    static constexpr int maxImages = 64, maxImageSide = 1280; // maxImages : numéros du paramètre IMAGE
    // Sous-dossiers du dossier d'images : chaque look peut n'utiliser que l'un d'eux (paramètre "imgfolder").
    // Tout est chargé au départ (racine puis sous-dossiers par ordre alphabétique) : changer de look est instantané.
    static constexpr int maxImageFolders = 16, maxLoadedImages = 200;
    // Photos : gardées assez grandes pour remplir un écran 1920 x 1080 sans agrandissement (donc sans pixels visibles),
    // 4096 px au plus ; 640 Mo au total, au-delà les photos suivantes reprennent l'ancienne taille (1280 px)
    static constexpr int photoScreenW = 1920, photoScreenH = 1080, maxPhotoSide = 4096;
    static constexpr size_t maxPhotoMemory = (size_t) 640 * 1024 * 1024;
    // Clips vidéo : réduits à 854 px (le côté le plus long), 30 images/s et 30 s au plus chacun,
    // 1,2 Go au total (au-delà, les clips suivants sont coupés plus court)
    static constexpr int maxClipSide = 854;
    static constexpr double maxClipFps = 30.0, maxClipSeconds = 30.0;
    static constexpr size_t maxClipMemory = (size_t) 1200 * 1024 * 1024;
    /** Change de dossier (chaîne vide = aucun) et lance le chargement. */
    void setImageFolder (const juce::String& path);
    juce::String getImageFolder() const;
    /** Recharge le dossier (pour prendre en compte des images ajoutées). */
    void reloadImages();
    std::vector<std::shared_ptr<const PrismImage>> getImages() const;
    /** Noms des sous-dossiers chargés (index 0 = sous-dossier n° 1). */
    juce::StringArray getImageFolders() const;
    /** Lit une photo : redressée selon son EXIF, réduite pour remplir un écran 1080p ; budget = mémoire photo restante. */
    static std::shared_ptr<PrismImage> loadImageFile (const juce::File& f, size_t& budget);
    std::atomic<int> imageVersion { 0 };
    std::atomic<int> jumpToImage { -1 }; // clic sur une vignette : afficher cette image tout de suite
    enum class FolderStatus { none, loading, ready, missing, empty };
    std::atomic<FolderStatus> folderStatus { FolderStatus::none };
    /** Image ou clip vidéo (ce que le dossier accepte). */
    static bool isImageFile (const juce::File& f);
    static bool isVideoFile (const juce::File& f);
    /** Fichier du dossier en cours de lecture (clips : pourcentage lu), pour l'affichage. */
    std::atomic<int> loadingIndex { 0 }, loadingCount { 0 }, loadingPercent { 0 };

    // --- Texte libre : affiché comme le logo RΛVIE (scène TEXT, ou par-dessus les autres scènes) ---
    static constexpr int maxTextLength = 40;
    void setText (const juce::String& text);
    juce::String getText() const;
    /** Plusieurs textes séparés par « ; » : le paramètre TEXT LINE choisit lequel est affiché. */
    static constexpr int maxTextLines = 8;
    juce::StringArray getTextLines() const;
    std::atomic<int> textVersion { 0 }; // change à chaque nouveau texte (la vue redessine sa texture)

    // --- Message en direct (télécommande du téléphone) : affiché par-dessus tout, sans toucher aux textes préparés ---
    static constexpr int maxMessageLength = 60;
    /** Affiche un message pendant « seconds » secondes (0 = jusqu'à ce qu'on l'enlève) ; texte vide = l'enlever. */
    void showMessage (const juce::String& text, double seconds);
    juce::String getMessage() const;
    /** Message à afficher maintenant (vide s'il n'y en a pas, ou s'il a expiré). */
    bool messageActive() const noexcept;
    std::atomic<int> messageVersion { 0 };

    // --- Caméra en direct (webcam, carte d'acquisition) : remplace les images du dossier quand CAMERA est
    //     allumé (scène IMAGE, calque). Prism Live (Windows et Mac) et le VST3 sous Windows. ---
    /** La caméra peut-elle servir ici ? (pas dans le VST3 Mac : Ableton n'a pas l'autorisation caméra ; pas à l'export) */
    bool cameraAllowed() const noexcept;
    /** Caméra choisie (nom ; vide = la première). Gardée dans la session. */
    void setCameraName (const juce::String& name) { apvts.state.setProperty ("cameraName", name, nullptr); }
    juce::String getCameraName() const { return apvts.state.getProperty ("cameraName").toString(); }
    /** Caméras branchées (relues au plus toutes les 3 s, ou tout de suite avec refresh). */
    juce::StringArray getCameraNames (bool refresh = false);
    /** Image reçue de la caméra (n'importe quel fil). */
    void pushCameraFrame (const juce::Image& image);
    /** Dernière image de la caméra ; serial change à chaque image (0 : aucune). */
    juce::Image getCameraFrame (int& serial) const;
    int cameraFrameSerial() const noexcept { return cameraSerial.load(); }
    enum CameraStatus { cameraOff = 0, cameraWaiting, cameraReceiving, cameraError, cameraUnavailable };
    std::atomic<int> cameraStatus { cameraOff };
    std::atomic<float> cameraFps { 0.0f };
    juce::String getCameraMessage() const { const juce::ScopedLock sl (cameraLock); return cameraMessage; }
    /** Ouvre ou ferme la caméra selon le réglage CAMERA (appelé toutes les 250 ms sur le fil des messages). */
    void updateCamera();

    /** Clic sur une vignette : l'image tout de suite (et notée dans la prise vidéo). */
    void showImageNow (int index) { jumpToImage.store (index); jumpEvent.store (index); }

    // --- LOOKS : 16 mises en scène mémorisées (scène, palette, effets, texte...), en 2 banques de 8 ---
    // Le paramètre LOOK (OFF, 1..8) choisit dans la banque du paramètre BANK (A = 1 à 8, B = 9 à 16) : les
    // automations d'Ableton faites avec 8 looks restent valables. Quand un look est actif, les réglages
    // couverts viennent du look (les potards restent sur leurs valeurs « manuelles », qui reprennent la main avec OFF).
    // INTENSITY, FADE, SENS et FLASH SAFE ne font jamais partie d'un look : on peut les automatiser par-dessus.
    static constexpr int numLooks = 16, looksPerBank = 8;
    static constexpr int numLookParams = 33;
    static const std::array<const char*, numLookParams> lookParamIds;
    /** Position du réglage dans un look (-1 : ne fait pas partie des looks). */
    static int lookIndex (const char* id) noexcept;
    /** Valeur à utiliser pour les visuels (celle du look actif si le réglage en fait partie). */
    float value (const char* id) const noexcept;
    /** Valeur du réglage pour un look donné (1..16, celui-ci même s'il n'est pas actif) ; 0 = réglages manuels.
        Sert à l'aperçu du look suivant. */
    float valueForLook (const char* id, int look) const noexcept;
    /** Look actif (1..16) ou 0 (OFF, ou emplacement vide). */
    int activeLook() const noexcept;
    /** Look choisi par les paramètres BANK + LOOK (1..16, même vide) ou 0. */
    int selectedSlot() const noexcept;
    /** Banque affichée / jouée (0 = A, 1 = B). */
    int currentBank() const noexcept;
    /** Look suivant pour l'aperçu : l'étape suivante de la setlist, sinon le look rempli suivant ; 0 = aucun. */
    int nextLook() const noexcept;
    /** Look survolé dans l'interface (aperçu), 0 = aucun. */
    std::atomic<int> hoverLook { 0 };
    bool hasLook (int slot) const noexcept { return slot >= 1 && slot <= numLooks && lookUsed[(size_t) slot - 1].load(); }
    float lookValue (int slot, int index) const noexcept { return looks[(size_t) slot - 1][(size_t) index].load(); }
    /** Mémorise ce qu'on voit maintenant dans l'emplacement 1..16. */
    void storeLook (int slot);
    void clearLook (int slot);
    /** Choisit le look (0 = OFF, 1..16) comme un geste sur les paramètres BANK et LOOK : Ableton peut l'enregistrer en automation. */
    void selectLook (int slot);
    /** Changement de look fait par Prism lui-même (LOOKS AUTO, drop) : ne coupe pas LOOKS AUTO. */
    void selectLookInternal (int slot);
    /** Change de banque (0 = A, 1 = B) ; un look actif passe au même numéro dans l'autre banque. */
    void selectBank (int bank);
    /** Reprend la main : les réglages manuels prennent les valeurs du look actif, puis LOOK = OFF. */
    void leaveLook();
    /** Copie les looks d'un autre PRISM (export vidéo). */
    void copyLooksFrom (const PrismAudioProcessor& other);

    // --- Export vidéo ---
    prism::video::TakeRecorder recorder;
    /** Identifiants de tous les paramètres, dans l'ordre (ceux notés dans la prise). */
    juce::StringArray getParameterIds() const;
    /** Fenêtre d'export en cours (gardée par le plugin : elle survit à la fermeture de l'interface). */
    std::unique_ptr<juce::Component> exportWindow;

private:
    void run() override; // chargement des images
    void runLiveClock (const float* left, const float* right, int n, int midiTapOffset, double& ppq, double& bpm) noexcept;
    void tapAt (long long sample, double& ppq, double& bpm) noexcept;
    /** MIDI de l'appli : renvoie vrai si le message a servi (TAP, action apprise). */
    bool handleLiveMidi (const juce::MidiMessage& m, int samplePosition, int& midiTapOffset);
    void runMidiAction (int action, bool pressed);
    std::array<bool, 128> ccHeld {};
    void runDropCues (double ppq, int numSamples) noexcept;
    void runAutoLooks (double ppq, bool dropped) noexcept;
    void autoLooksAdvance (int from, double ppq) noexcept;
    double autoLooksGrid (double ppq, bool justChanged) const noexcept;
    bool autoLooksRunning = false;
    std::atomic<bool> autoLooksRestart { false };
    int autoLooksExpected = 0;
    prism::DropDetector dropDetector;
    juce::CriticalSection setlistLock;
    mutable juce::CriticalSection messageLock;
    mutable juce::SpinLock beamLock;
    /** Un seul changement de look à la fois (pad MIDI, téléphone, Launchpad, écran, drop) : sinon, au passage
        d'une banque à l'autre, deux demandes mêlées pouvaient afficher un troisième look. */
    juce::SpinLock lookChangeLock;
    void selectLookUnlocked (int slot);
    /** Un changement de look manuel coupe LOOKS AUTO. */
    void stopAutoLooksByHand() noexcept;
    std::array<Beam, maxBeams> beams {};
    int numBeams = 0;
    double beamsStampMs = -1.0e9;
    juce::String message;
    std::atomic<double> messageUntilMs { 0.0 }; // -1 : sans limite
    std::atomic<bool> dropRequest { false };
    std::atomic<double> remoteStrobeUntilMs { 0.0 };
    int lookBeforeDrop = -1, dropLookShown = 0;
    double dropLookEnd = -1.0;
    std::atomic<double> tapRequestMs { 0.0 };
    mutable juce::CriticalSection lightsLock;
    juce::ValueTree lightsState;
    long long liveSamples = 0;
    std::array<long long, 8> taps {};
    int numTaps = 0;
    prism::TempoFollower tempoFollower;
    enum { captureIdle = 0, captureRecording = 1, captureFinished = 2 };
    std::vector<float> captureL, captureR;
    std::atomic<int> calibState { calibrationIdle };
    std::atomic<bool> calibQuit { false };
    prism::KickCalibration calibResult;
    std::thread calibThread;
    std::atomic<int> captureState { captureIdle }, captureWritten { 0 };
    std::atomic<bool> captureStop { false };
    int captureLength = 0;
    double captureRate = 48000.0;
    prism::TempoFollower analysisFollower; // MANUEL / TAP : grille du kick sur le tempo détecté
    double analysisPpq = 0.0, analysisBpm = 120.0;
    // Avance des kicks (voir runKickLead)
    struct KickLead
    {
        long long lastAnticipated = -(1LL << 40); // dernier temps déjà montré en avance
    };
    KickLead leadImage, leadLights;
    long long leadLastBeat = -(1LL << 40); // dernier temps où un kick est vraiment tombé
    int leadStreak = 0;                     // kicks consécutifs pile sur les temps
    float leadStrength = 0.7f;
    std::atomic<uint32_t> imageKickCount { 0 };
    std::atomic<float> imageKickForce { 0.0f };
    void runKickLead (int realKicks, float realStrength, bool fallbackKick, bool fallbackOn, double gridPpq0, double gridBpm, bool gridValid,
                      double clockPpq0, double clockBpm, int n) noexcept;
    // Grille des temps passée à l'analyse du bloc suivant (reconnaissance du kick)
    double gridNextPpq = 0.0, gridNextBpm = 120.0;
    bool gridNextValid = false;
    std::atomic<int> jumpEvent { -1 };
    std::array<std::array<std::atomic<float>, numLookParams>, numLooks> looks {};
    std::array<std::atomic<bool>, numLooks> lookUsed {};
    std::array<std::atomic<float>*, numLookParams> lookRaw {};
    std::atomic<float>* lookParam = nullptr;
    std::atomic<float>* bankParam = nullptr;
    /** Lit un clip vidéo ; budget = mémoire encore permise pour les clips (diminuée de ce que prend celui-ci). */
    std::shared_ptr<PrismImage> loadClipFile (const juce::File& f, size_t& budget, size_t share = (size_t) -1);
    static void trimClip (PrismClip& clip, size_t allowance);
public:
    /** Cache disque des clips déjà lus (images JPEG gardées) : au démarrage suivant, un clip se relit en
        une fraction de seconde au lieu d'être redécodé. Dossier de l'utilisateur (RAVIE/Prism/Clips), 4 Go au plus. */
    static juce::File clipCacheFolder();
    static juce::File& clipCacheFolderOverride(); // tests : autre dossier (vide = dossier normal)
    static constexpr juce::int64 maxClipCacheBytes = (juce::int64) 4 * 1024 * 1024 * 1024;
    std::atomic<int> clipsFromCache { 0 }, clipsDecoded { 0 }; // compteurs (tests, affichage)
    static void trimClipForTest (PrismClip& c, size_t allowance) { trimClip (c, allowance); }
    std::shared_ptr<PrismImage> loadClipFileForTest (const juce::File& f, size_t& budget, size_t share = (size_t) -1) { return loadClipFile (f, budget, share); }
private:
    static juce::File clipCacheFile (const juce::File& video);
    std::shared_ptr<PrismClip> readClipCache (const juce::File& video, size_t budget, bool& cutByBudget) const;
    static void writeClipCache (const juce::File& video, const PrismClip& clip);

    // Caméra
    struct CameraTimer : juce::Timer
    {
        PrismAudioProcessor& owner;
        explicit CameraTimer (PrismAudioProcessor& o) : owner (o) {}
        void timerCallback() override { owner.updateCamera(); }
    };
    std::unique_ptr<CameraTimer> cameraTimer;
    std::unique_ptr<prism::CameraSource> camera;
    int cameraIndex = -1;
    double cameraRetryMs = 0.0, cameraListMs = -1.0e9;
    juce::StringArray cameraNames;
    mutable juce::CriticalSection cameraLock;
    juce::Image cameraImage;
    juce::String cameraMessage;
    std::atomic<int> cameraSerial { 0 };
    std::atomic<double> lastCameraFrameMs { 0.0 };
    double fpsWindowStart = 0.0;
    int fpsWindowFrames = 0;

    prism::Analyzer analyzer;
    juce::CriticalSection imageLock;
    std::vector<std::shared_ptr<const PrismImage>> images;
    std::map<juce::String, std::shared_ptr<const PrismImage>> imageCache; // évite de redécoder au rechargement
    juce::String loadingFolder;
    juce::StringArray imageFolders; // sous-dossiers chargés (sous imageLock)
    // Sous-dossier de chaque look retenu par son NOM (sous imageLock), pour qu'un sous-dossier ajouté ou retiré
    // (qui décale les numéros) ne fasse pas changer de vidéos un look déjà réglé
    std::array<juce::String, numLooks> lookFolderNames;
    bool lookFolderNamesFromState = false; // noms lus dans la session : ils priment sur les numéros
    void rememberLookFolderNames();  // sous imageLock : noms d'après les numéros actuels
    void remapLookFolders();         // sous imageLock : numéros d'après les noms retenus

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismAudioProcessor)
};
