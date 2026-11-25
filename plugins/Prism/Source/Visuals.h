#pragma once

#include <juce_opengl/juce_opengl.h>
#include <ravie/dsp/Random.h>

#include "PluginProcessor.h"

#include <array>
#include <vector>

namespace prism
{
enum Scene
{
    tunnel = 0,
    particles,
    kaleido,
    numScenes
};

/** Couleurs : principale, secondaire, éclat. */
struct Palette
{
    juce::Colour c1, c2, c3;
};
const Palette& palette (int index);

/**
    Ce que les visuels « entendent », mis à jour à chaque image à partir de l'analyse audio :
    impulsions du kick (mouvement / lumière), étincelles des hats, bandes lissées, phase de mesure.
*/
struct Drive
{
    float move = 0.0f, flash = 0.0f, hat = 0.0f, kickStrength = 0.0f;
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
    static constexpr int maxParticles = 3000;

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

/**
    Vue OpenGL : rendu des scènes dans un tampon hors écran avec rémanence (l'image précédente
    est réinjectée, légèrement zoomée), puis post-traitement vers l'écran.
*/
class VisualView : public juce::Component, private juce::OpenGLRenderer
{
public:
    explicit VisualView (PrismAudioProcessor&);
    ~VisualView() override;

    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** Met le rendu en pause (quand la scène est affichée en plein écran ailleurs). */
    void setPaused (bool shouldPause);

    /** Enregistre la prochaine image rendue en PNG (outil de test). */
    void requestCapture (const juce::File& file) { const juce::ScopedLock sl (captureLock); captureFile = file; }
    bool captureDone() const { const juce::ScopedLock sl (captureLock); return captureFile == juce::File(); }

    /** Scène affichée en ce moment (utile en mode AUTO). */
    std::atomic<int> shownScene { 0 };
    std::atomic<int> framesRendered { 0 };
    std::atomic<int> flashCount { 0 }; // flashs de lumière déclenchés (vérification de la limite)

    std::function<void()> onDoubleClick;

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;

    void updateDrive (double now, float dt);
    int chooseScene();
    void drawQuad (juce::OpenGLShaderProgram& prog);
    std::unique_ptr<juce::OpenGLShaderProgram> makeProgram (const char* vertex, const char* fragment);

    PrismAudioProcessor& processor;
    juce::OpenGLContext context;
    std::unique_ptr<juce::OpenGLShaderProgram> feedbackProg, postProg, tunnelProg, kaleidoProg, ringsProg, particleProg;
    std::array<juce::OpenGLFrameBuffer, 2> fbo;
    int current = 0, fboW = 0, fboH = 0;
    GLuint quadBuffer = 0, particleBuffer = 0, vao = 0;
    std::vector<float> particleVerts;

    Drive drive;
    ParticleField field;
    ravie::dsp::FastRandom rng { 0x9A1A5u };
    double lastFrame = 0.0, freeBeats = 0.0;
    float travel = 0.0f, twist = 0.0f, ringPhase = 9.0f, hue = 0.0f, kRot = 0.0f, kZoom = 1.0f, segments = 8.0f;
    int lastScene = -1;
    bool paused = false;

    juce::CriticalSection captureLock;
    juce::File captureFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualView)
};
} // namespace prism
