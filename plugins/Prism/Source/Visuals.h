#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_opengl/juce_opengl.h>
#include <ravie/dsp/Random.h>

#include "FrameSink.h"
#include "PluginProcessor.h"

#include <array>
#include <complex>
#include <limits>
#include <vector>

namespace prism
{
enum Scene
{
    tunnel = 0,
    particles,
    kaleido,
    scope,
    terrain,
    lasers,
    glitch,
    image,
    retro,
    text,
    fractal,
    bounce,
    ribbons,
    beams,
    numScenes
};

/** FRACTAL : une forme de Julia (c), un point de son cycle répulsif (z0), sa période et le cadrage. */
struct FractalPreset
{
    std::complex<double> c, z0;
    int period, fold; // fold : copies autour du centre (l'écran entier est rempli)
    double view;
};
constexpr int numFractals = 6;
const std::array<FractalPreset, numFractals>& fractalPresets();

/** Couleurs : principale, secondaire, éclat. */
struct Palette
{
    juce::Colour c1, c2, c3;
};
/** Palette n° index ; MULTI (la dernière) tourne sur tout le cercle des couleurs selon hue (en tours). */
Palette palette (int index, float hue = 0.0f);
constexpr int multiPalette = 6;

/**
    Ce que les visuels « entendent », mis à jour à chaque image à partir de l'analyse audio :
    impulsions du kick (mouvement / lumière), étincelles des hats, bandes lissées, phase de mesure.
*/
struct Drive
{
    float move = 0.0f, flash = 0.0f, hat = 0.0f, kickStrength = 0.0f;
    float dropFx = 0.0f; // transition de drop : 1 au drop, retombe en une mesure
    std::array<float, numBands> bands {};
    double time = 0.0, lastFlash = -10.0;
    uint32_t seenKicks = 0, seenHats = 0;
    int newKicks = 0, newHats = 0, flashesThisSecond = 0;
    double beats = 0.0; // position en noires (lecture) ou temps libre
};

/** Nuée de particules simulée sur le processeur, dessinée en disques additifs. */
class ParticleField
{
public:
    static constexpr int maxParticles = 700; // peu nombreuses, mais assez grosses pour qu'on suive chacune

    void update (float dt, const Drive& d, float aspect, float speed, ravie::dsp::FastRandom& rng);
    /** Remplit le tableau de sommets (6 sommets par particule) ; renvoie le nombre de sommets. */
    int fillVertices (std::vector<float>& out, const Palette& pal) const;

    std::array<float, 4> ringRadius { 9, 9, 9, 9 }, ringAmp {};

private:
    struct Particle
    {
        float x, y, vx, vy, life, maxLife, size;
        int colour; // 0, 1, 2 = couleur de la palette
    };
    void spawn (float x, float y, float vx, float vy, float life, float size, int colour);

    std::vector<Particle> parts;
    int nextRing = 0;
    float driftAccumulator = 0.0f;
};

/** Spectre (FFT 2048 points, 96 bandes logarithmiques) et son historique, pour TERRAIN. */
class SpectrumHistory
{
public:
    static constexpr int numBins = 96, numRows = 56, fftOrder = 11, fftSize = 1 << fftOrder;

    /** Ajoute une ligne si c'est le moment (40 par seconde x rate, rate = réglage SPEED).
        Renvoie la fraction 0..1 écoulée vers la suivante. */
    float update (const PrismAudioProcessor& p, float dt, float rate = 1.0f);
    const std::vector<std::array<float, numBins>>& rows() const noexcept { return history; }

private:
    juce::dsp::FFT fft { fftOrder };
    std::vector<float> data = std::vector<float> ((size_t) fftSize * 2), scratchL = std::vector<float> ((size_t) fftSize),
                       scratchR = std::vector<float> ((size_t) fftSize);
    std::vector<std::array<float, numBins>> history;
    float clock = 0.0f, peakDb = -30.0f;
};

/**
    Vue OpenGL : rendu des scènes dans un tampon hors écran avec rémanence (l'image précédente
    est réinjectée, légèrement zoomée), puis post-traitement vers l'écran.
*/
class VisualView : public juce::Component, private juce::OpenGLRenderer, private juce::Timer
{
public:
    /** Fabrique de la sortie vidéo (nulle : pas de sortie). Réglée une fois au lancement de l'appli. */
    static std::function<std::unique_ptr<FrameSink>()>& frameSinkFactory();
    /** État de la sortie vidéo : 0 éteinte, 1 envoie, 2 erreur, 3 en pause (aucune vue affichée, ex. mode SCENE). */
    static std::atomic<int>& frameSinkStatus();

    /** preview : aperçu du look suivant (petite vue, 24 images/s, ni Spout ni mapping, ne prend pas les clics d'image). */
    explicit VisualView (PrismAudioProcessor&, bool preview = false);
    ~VisualView() override;

    /** Aperçu : le look montré (survolé, sinon le suivant ; 0 = aucun). */
    std::atomic<int> previewShown { 0 };
    const bool isPreview;

    /** Transitions (tests) : nombre de transitions lancées, part de l'image d'avant encore visible, mode. */
    std::atomic<int> transitionsStarted { 0 };
    std::atomic<float> transitionShown { 0.0f };
    std::atomic<int> transitionModeShown { 0 };
    /** FAISCEAUX (tests) : nombre de faisceaux dessinés, et s'ils viennent des vraies lumières. */
    std::atomic<int> beamsShown { 0 };
    std::atomic<bool> beamsFromLights { false };
    /** Message du téléphone affiché à la dernière image (tests). */
    std::atomic<bool> messageShown { false };

    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** Met le rendu en pause (quand la scène est affichée en plein écran ailleurs). */
    void setPaused (bool shouldPause);

    /** Enregistre la prochaine image rendue en PNG (outil de test). */
    void requestCapture (const juce::File& file) { const juce::ScopedLock sl (captureLock); captureFile = file; }
    bool captureDone() const { const juce::ScopedLock sl (captureLock); return captureFile == juce::File(); }

    /**
        Export vidéo : la vue rend des images de width x height à fps images par seconde, aussi vite
        que possible, avec une horloge figée (image n = n / fps secondes), et montre un aperçu.
        prepareFrame (n) avance le son jusqu'à l'image n (faux = arrêter) ; deliver reçoit l'image
        en RGBA, ligne du bas en premier (faux = arrêter) ; finished est appelé sur le fil des messages.
    */
    struct ExportTarget
    {
        int width = 1920, height = 1080, fps = 60, totalFrames = 0;
        std::function<bool (int)> prepareFrame;
        std::function<bool (const uint8_t*, int frame)> deliver;
        std::function<void (bool completed)> finished;
    };
    void startExport (ExportTarget target);
    std::atomic<int> exportedFrames { 0 };
    /** Scène montrée sur chaque image exportée (vérification du calage dans les tests). */
    std::vector<int> exportScenes;

    /** Scène affichée en ce moment (utile en mode AUTO). */
    std::atomic<int> shownScene { 0 };
    std::atomic<int> framesRendered { 0 };
    /** Plein écran : part de la résolution de l'écran réellement calculée, en % (affichage à côté des I/S). */
    std::atomic<int> renderPercent { 100 };
    std::atomic<float> dropFxLevel { 0.0f }; // transition de drop en cours (tests)
    /** Vrai si la carte graphique n'a pas OpenGL 3.2 (rien n'est dessiné). */
    std::atomic<bool> glUnavailable { false };
    std::atomic<int> flashCount { 0 }; // flashs de lumière déclenchés (vérification de la limite)

    std::function<void()> onDoubleClick, onClick;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** Vue du plein écran (vidéoprojecteur) : le mapping vidéo s'y applique (touche M pour le régler). */
    bool mappingOutput = false;
    /** Réglage du mapping au clavier : flèches (MAJ = x10), TAB = coin suivant, R = remise à zéro. */
    bool mappingKey (const juce::KeyPress& key);

    /** Le titre dessiné en blanc sur fond transparent (le Λ de RΛVIE est tracé à la main). */
    static juce::Image renderTitle (const juce::String& text);

private:
    void timerCallback() override; // redessine la texture du texte libre quand il change
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;

    /** Calcule l'image en w x h. Vers l'écran (target nul), outW x outH (0 = w x h) : l'image est agrandie
        au dernier passage (plein écran calculé en plus petit sur un PC qui n'a pas la puissance). */
    void renderFrame (int w, int h, double now, float dt, juce::OpenGLFrameBuffer* target, int outW = 0, int outH = 0);
    /** Plein écran : part de la résolution de l'écran à calculer (QUALITÉ AUTO, 100 %, 75 %, 50 %). */
    float stageRenderFactor (int outW, int outH, double frameStartMs);
    /** Réglage pour les visuels : celui du look actif, ou celui du look de l'aperçu. */
    float param (const char* id) const noexcept;
    int previewLookNow = 0;
    // Transitions entre looks / scènes : l'image d'avant (transFbo) recouvre la nouvelle et s'efface
    void updateTransition (int scene, int look, int w, int h, float dt);
    void drawTransition (int w, int h);
    juce::OpenGLFrameBuffer transFbo;
    float transAmount = 0.0f, transBeats = 1.0f;
    int transMode = 0, lastLookShown = -2, lastSceneShown = -1;
    double transLastBeats = 0.0, frameBeats = 0.0;
    // RUBANS
    double ribbonPhase = 0.0;
    float ribbonSwing = 0.0f;
    // Message du téléphone (dessiné sur le fil des messages, envoyé à la carte graphique par le rendu)
    juce::Image pendingMessageImage;
    int pendingMessageVersion = -1, seenMessageVersion = -2, glMessageVersion = -1;
    juce::OpenGLTexture messageTexture;
    float messageAspect = 1.0f;
    bool hasMessageTexture = false;
    void updateFrameSink (int w, int h);
    std::unique_ptr<FrameSink> frameSink;
    bool frameSinkFailed = false;
    void renderExport();
    void updateDrive (double now, float dt);
    int chooseScene();
    void drawQuad (juce::OpenGLShaderProgram& prog);
    std::unique_ptr<juce::OpenGLShaderProgram> makeProgram (const char* vertex, const char* fragment);

    PrismAudioProcessor& processor;
    juce::OpenGLContext context;
    std::unique_ptr<juce::OpenGLShaderProgram> feedbackProg, postProg, tunnelProg, kaleidoProg, ringsProg, particleProg;
    std::unique_ptr<juce::OpenGLShaderProgram> lineProg, skyProg, lasersProg, glitchProg, imageProg, overlayProg, fractalProg, bounceProg;
    std::unique_ptr<juce::OpenGLShaderProgram> transitionProg, ribbonsProg, beamsProg;
    std::array<juce::OpenGLFrameBuffer, 2> fbo;
    int current = 0, fboW = 0, fboH = 0;
    int swapIntervalSet = -1; // synchro écran demandée au contexte (-1 : pas encore)
    GLuint quadBuffer = 0, particleBuffer = 0, lineBuffer = 0, vao = 0;
    std::vector<float> particleVerts, lineVerts;

    // SCOPE / TERRAIN : lignes épaisses (x, y, travers, r, v, b, a)
    void addLine (const std::vector<juce::Point<float>>& pts, float width, juce::Colour c, float alpha, bool closed);
    void addFill (const std::vector<juce::Point<float>>& pts, float bottom);
    void drawLines (float aspect, float gain);
    void buildScope (float aspect, const Palette& pal);
    void drawTerrain (float aspect, float gain, const Palette& pal);
    std::vector<float> scopeL = std::vector<float> (4096), scopeR = std::vector<float> (4096);
    std::vector<juce::Point<float>> pts;
    float scopePeak = 0.1f, scopeSpin = 0.0f;
    SpectrumHistory spectrum;
    float spectrumFrac = 0.0f;

    // GLITCH : le logo, dessiné sur le fil des messages puis envoyé à la carte graphique
    juce::Image logoImage;
    juce::OpenGLTexture logoTexture;
    float glitchAmount = 0.0f, glitchSeed = 0.0f;

    // Textes libres (un par ligne « ; ») : dessinés sur le fil des messages, envoyés à la carte graphique par le rendu
    void refreshText();
    juce::CriticalSection textLock;
    std::vector<juce::Image> pendingTexts; // nouvelles images à envoyer (protégées par textLock)
    int pendingTextVersion = -1, seenTextVersion = -2, glTextVersion = -1;
    int numTexts = 0;          // 0 : la scène TEXT affiche le logo
    std::array<float, PrismAudioProcessor::maxTextLines> textAspects {};
    std::array<juce::OpenGLTexture, PrismAudioProcessor::maxTextLines> textTextures;
    std::array<juce::Rectangle<float>, PrismAudioProcessor::maxTextLines> textCrops; // BOUNCE : partie non vide (coordonnées de texture)
    void drawTitle (juce::OpenGLTexture& tex, float texAspect, bool background, const std::function<void (juce::OpenGLShaderProgram&)>& common);

    // LASERS
    // figure en cours, extinction entre deux figures, break (pas de kick), couleur qui mène
    int laserPattern = 0, laserDropsSeen = 0, laserStep = 0;
    long long laserPhrase = -1;
    float laserCalm = 0.0f, laserAlt = 0.0f;
    void updateLasers (double now);

    // RETRO : champ d'étoiles + polyèdre en fil de fer qui rebondit sur les bords de l'écran
    void buildRetro (float dt, float aspect, float speed, const Palette& pal);
    struct Star { float x, y, z; };
    std::vector<Star> stars;
    ravie::dsp::FastRandom retroRng { 0x5C7EE7u };
    float shapeX = 0.3f, shapeY = 0.1f, shapeVX = 0.33f, shapeVY = 0.24f, shapeRX = 0.0f, shapeRY = 0.0f, shapeRZ = 0.0f, shapeSpin = 0.0f;
    int shapeColour = 0, bounces = 0;

    // FRACTAL : zoom sans fin dans un ensemble de Julia (voir fractalFragment)
    struct FractalState
    {
        int preset = -1, period = 1;
        std::array<std::complex<double>, 4> orbit {};
        std::complex<double> lambda { 2.0, 0.0 };
        double argLambda = 0.0, phase = 0.0, zoomSpeed = 0.3, cycle = 0.0;
    };
    void updateFractal (float dt, float speed);
    FractalState fractalState;

    // BOUNCE : un logo, un texte ou une image qui rebondit sur les bords de l'écran (esprit des vieux
    // économiseurs d'écran de lecteurs de salon), couleur nouvelle à chaque rebond, bonus dans les coins
    struct BounceState
    {
        float x = 0.21f, y = -0.13f, vx = 1.0f, vy = 0.62f; // centre (hauteur d'écran = 2) ; direction (longueur sans importance)
        float squashX = 0.0f, squashY = 0.0f;              // écrasement au rebond (dessin)
        float cornerAge = 99.0f, cornerX = 1.0f, cornerY = 1.0f, rainbow = 0.0f, hitGlow = 0.0f;
        int colour = 0, previousColour = 0, bouncesSinceCorner = 0;
        bool aimCorner = false, aiming = false, aimAxisX = true; // coin à viser au prochain rebond ; trajectoire en cours vers un coin
        double lastBeats = 0.0;
    };
    void updateBounce (float dt, float aspect, float halfW, float halfH, float speedParam);
    BounceState bounceState;
    ravie::dsp::FastRandom bounceRng { 0xB0B0CEu };
    juce::Image bounceLogoImage;
    juce::OpenGLTexture bounceLogoTexture;
    juce::Rectangle<float> bounceLogoCrop;
    /** Partie non transparente d'une image, en coordonnées de texture (0..1, y vers le haut). */
    static juce::Rectangle<float> opaqueBounds (const juce::Image& img);

public:
    /** Le logo par défaut de BOUNCE (blanc sur fond transparent) : RΛVIE au-dessus d'un disque vinyle. */
    static juce::Image renderBounceLogo();
    /** BOUNCE (tests) : rebonds, coins touchés, couleur en cours (0..5), position du centre. */
    std::atomic<int> bounceHits { 0 }, cornerHits { 0 }, bounceColourShown { 0 };
    std::atomic<float> bounceXShown { 0.0f }, bounceYShown { 0.0f };

    /** FRACTAL : forme en cours (0..numFractals-1) et zoom total depuis le début, en facteurs e (tests). */
    std::atomic<int> fractalShown { -1 };
    std::atomic<double> fractalDepth { 0.0 };

private:
    // TUNNEL : vitesse lissée (pas de saccade au kick) ; KALEIDO : densité qui respire
    float tunnelSpeed = 0.5f, kSegments = 6.0f, rainbowHue = 0.0f;
    double lastSegmentChange = 0.0;

    // IMAGE et calque : seules les images affichées sont envoyées à la carte graphique
    struct GpuImage
    {
        std::unique_ptr<juce::OpenGLTexture> texture;
        float aspect = 1.0f;
        int lastUsedFrame = 0;
        // Clip vidéo : tête de lecture (secondes), image envoyée à la carte graphique
        double pos = 0.0;
        int frame = 0, advancedFrame = -1, seenCut = 0, seenRestart = 0;
        // Image suivante du clip, décodée d'avance par un autre fil (le rendu ne l'attend pas)
        struct Prefetch
        {
            juce::CriticalSection lock;
            int frame = -1;
            juce::Image image;
            bool busy = false;
        };
        std::shared_ptr<Prefetch> prefetch;
    };
    /** Texture de l'image ; pour un clip, avance sa lecture (une fois par image rendue) et envoie l'image du moment. */
    GpuImage* textureFor (const std::shared_ptr<const PrismImage>& img);
    /** Décode d'avance, dans clipDecoder, l'image du clip qui suivra celle-ci. */
    void prefetchClipFrame (GpuImage& g, const std::shared_ptr<const PrismImage>& img);
    juce::ThreadPool clipDecoder { juce::ThreadPoolOptions{}.withThreadName ("Prism clips").withNumberOfThreads (1) };
    // CLIPS : vitesse (TEMPO suit l'énergie : pompe au kick, ralenti au break, accélère à la montée),
    // coupes au rythme (saut dans le clip), relance et négatif stroboscopique au drop
    void updateClips (double now, float dt);
    float clipRate = 1.0f, clipRise = 0.0f, clipStrobe = 0.0f;
    double clipStep = 0.0, dropBeat = -1.0e9;
    int clipCuts = 0, clipRestarts = 0;
    long long lastCutBlock = std::numeric_limits<long long>::min();
    // CAMERA : la dernière image de la caméra en direct, à la place des images du dossier.
    // Avec CUT, l'image est figée et ne se rafraîchit qu'à chaque coupe (effet stop-motion au rythme).
    void updateCamera();
    GpuImage cameraImage;
    int cameraSerialSeen = -1, cameraCutSeen = -1;
    bool cameraOn = false;
    /** Source affichée : la caméra si elle est allumée, sinon l'image n du dossier. */
    GpuImage* sourceFor (int index);
    bool isClip (int index) const noexcept { return index >= 0 && index < (int) glImages.size() && glImages[(size_t) index]->clip != nullptr; }
    void updateImageChoice (double now);
    std::map<juce::String, GpuImage> gpuImages;
    std::vector<std::shared_ptr<const PrismImage>> glImages;
    int seenImageFolder = 0, pinnedImage = -1; // sous-dossier du look ; vignette cliquée hors du sous-dossier
    long long pinnedBlock = 0;
    int seenImageVersion = -1, imageIndex = 0, previousImage = -1, imageOffset = 0, changeCount = 0, dropCount = 0, frameCounter = 0, seenDropCues = -1;
    long long lastImageBlock = -1;
    float imageTransition = 1.0f;
    double lastKickTime = 0.0;
    // MOSAIC : nombre de vignettes (BEAT : 2, 4, 8, 4... sur les kicks), remis à 2 x 2 au drop
    void updateMosaic (float speedParam);
    int mosaicStep = 0, kicksSinceMosaic = 0;
    float mosaicTiles = 2.0f, mosaicPop = 0.0f;
    double lastMosaicBeat = 0.0;
    bool dropThisFrame = false;
    std::atomic<float> mosaicTilesShown { 2.0f };

public:
    std::atomic<int> shownImage { -1 }; // image affichée (vignette surlignée dans l'interface)
    // CLIPS (tests) : image du clip affichée, vitesse de lecture, sauts, négatif du drop
    std::atomic<int> clipFrameShown { -1 }, clipCutsShown { 0 };
    std::atomic<float> clipRateShown { 1.0f }, clipStrobeShown { 0.0f };
    std::atomic<double> clipDecodeMs { 0.0 }; // temps du dernier décodage d'image de clip
    std::atomic<int> cameraFramesShown { 0 };    // images de la caméra envoyées à la carte graphique (tests)
    std::atomic<bool> cameraShown { false };
    float mosaicTilesNow() const noexcept { return mosaicTilesShown.load(); } // MOSAIC : vignettes par côté (tests)

private:

    Drive drive;
    ParticleField field;
    ravie::dsp::FastRandom rng { 0x9A1A5u };
    double lastFrame = 0.0, freeBeats = 0.0, silentBeats = 0.0; // silentBeats : horloge des visuels sans son
    // Plafond d'images par seconde quand la synchro écran ne marche pas (pilote qui l'ignore) : sinon le
    // rendu tourne à plusieurs centaines d'images par seconde et le PC chauffe pour rien
    double lastRenderStartMs = 0.0;
    int fastFrames = 0;
    bool noVsync = false;
    // QUALITÉ AUTO du plein écran : images comptées par seconde ; trop lent 2 s de suite -> un cran plus bas ;
    // fluide 20 s -> on réessaie un cran plus haut, et si ça rame aussitôt on n'y revient plus
    double autoWindowStart = 0.0;
    int autoWindowFrames = 0, autoLevel = -1, autoFloor = 0, autoSlow = 0, autoGood = 0, autoProbe = 0;
    float travel = 0.0f, kDetail = 1.0f, twist = 0.0f, ringPhase = 9.0f, hue = 0.0f, kRot = 0.0f, kZoom = 1.0f, segments = 8.0f;
    int lastScene = -1;
    bool paused = false;

    juce::CriticalSection captureLock;
    juce::File captureFile;

    // Export vidéo
    ExportTarget exportTarget;
    bool exporting = false, exportDone = false;
    int exportFrame = 0;
    juce::OpenGLFrameBuffer exportFbo;
    juce::HeapBlock<uint8_t> exportPixels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualView)
};
} // namespace prism
