#include "Visuals.h"
#include "Shaders.h"

using namespace juce::gl;

namespace prism
{
const Palette& palette (int index)
{
    static const Palette palettes[] = {
        { juce::Colour (0xff9000ff), juce::Colour (0xffff2bd6), juce::Colour (0xffe8e8ff) }, // RAVIE
        { juce::Colour (0xffb6ff00), juce::Colour (0xff00ff88), juce::Colour (0xfffff36b) }, // ACID
        { juce::Colour (0xff00b4ff), juce::Colour (0xff6a5cff), juce::Colour (0xffe6fbff) }, // ICE
        { juce::Colour (0xffff3b00), juce::Colour (0xffffb000), juce::Colour (0xfffff1c2) }, // FIRE
        { juce::Colour (0xff39ff14), juce::Colour (0xff9000ff), juce::Colour (0xffe8ffe0) }, // TOXIC
        { juce::Colour (0xff6c6c78), juce::Colour (0xffc8c8d2), juce::Colour (0xffffffff) }, // MONO
    };
    return palettes[juce::jlimit (0, 5, index)];
}

//==============================================================================
void ParticleField::spawn (float x, float y, float vx, float vy, float life, float size, int colour)
{
    if ((int) parts.size() >= maxParticles)
        return;
    parts.push_back ({ x, y, vx, vy, life, life, size, colour });
}

void ParticleField::update (float dt, const Drive& d, float aspect, float speed, ravie::dsp::FastRandom& rng)
{
    if (parts.capacity() < (size_t) maxParticles)
        parts.reserve ((size_t) maxParticles);
    const float twoPi = juce::MathConstants<float>::twoPi;
    const float bassE = d.bands[Band::bass], midE = d.bands[Band::mid];

    // Kick : explosion depuis le centre + onde de choc
    if (d.newKicks > 0)
    {
        const float s = d.kickStrength;
        const int count = (int) (90.0f + 260.0f * s);
        for (int i = 0; i < count; ++i)
        {
            const float a = rng.next01() * twoPi, r = rng.next01();
            const float v = (0.35f + 1.7f * r * r) * (0.6f + 0.8f * s) * speed;
            spawn (rng.nextBipolar() * 0.02f, rng.nextBipolar() * 0.02f, std::cos (a) * v, std::sin (a) * v,
                   0.7f + 1.1f * rng.next01(), 0.004f + 0.012f * rng.next01(), rng.next01() < 0.75f ? 0 : 2);
        }
        ringRadius[(size_t) nextRing] = 0.02f;
        ringAmp[(size_t) nextRing] = 0.6f + 0.6f * s;
        nextRing = (nextRing + 1) % 4;
    }

    // Hats : étincelles sur un cercle, qui filent en tournant
    if (d.newHats > 0)
        for (int i = 0; i < 10; ++i)
        {
            const float a = rng.next01() * twoPi, rad = 0.45f + 0.6f * rng.next01();
            const float v = (0.3f + 0.5f * rng.next01()) * speed;
            spawn (std::cos (a) * rad * aspect * 0.8f, std::sin (a) * rad, -std::sin (a) * v, std::cos (a) * v,
                   0.25f + 0.25f * rng.next01(), 0.003f + 0.004f * rng.next01(), rng.next01() < 0.7f ? 1 : 2);
        }

    // Médiums : poussière qui arrive des bords et tourbillonne
    driftAccumulator += dt * (20.0f + 160.0f * midE);
    while (driftAccumulator >= 1.0f)
    {
        driftAccumulator -= 1.0f;
        const float a = rng.next01() * twoPi;
        const float x = std::cos (a) * aspect * 1.05f, y = std::sin (a) * 1.05f;
        spawn (x, y, -x * 0.12f * speed, -y * 0.12f * speed, 2.5f + rng.next01(), 0.003f + 0.005f * rng.next01(), 1);
    }

    const float drag = std::exp (-dt * 1.1f);
    const float swirl = (0.35f + 1.3f * midE) * speed;
    for (auto& p : parts)
    {
        const float r = std::max (0.05f, std::sqrt (p.x * p.x + p.y * p.y));
        p.vx += (-p.y * swirl + p.x / r * bassE * 0.5f) * dt;
        p.vy += (p.x * swirl + p.y / r * bassE * 0.5f) * dt;
        p.vx *= drag;
        p.vy *= drag;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.life -= dt;
    }
    parts.erase (std::remove_if (parts.begin(), parts.end(),
                                 [aspect] (const Particle& p) { return p.life <= 0.0f || std::abs (p.x) > aspect * 1.4f || std::abs (p.y) > 1.4f; }),
                 parts.end());

    for (size_t i = 0; i < 4; ++i)
    {
        ringRadius[i] += dt * 1.3f * speed;
        ringAmp[i] *= std::exp (-dt * 1.8f);
    }
}

int ParticleField::fillVertices (std::vector<float>& out, const Palette& pal) const
{
    out.clear();
    out.reserve (parts.size() * 6 * 9);
    const juce::Colour cols[3] = { pal.c1, pal.c2, pal.c3 };
    static constexpr float corners[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    for (const auto& p : parts)
    {
        const float age = p.maxLife - p.life;
        const float alpha = std::min (1.0f, age * 25.0f) * std::pow (std::max (0.0f, p.life / p.maxLife), 0.7f);
        const auto& c = cols[p.colour];
        const float boost = p.colour == 2 ? 1.5f : 1.1f;
        for (auto& k : corners)
        {
            out.insert (out.end(), { p.x, p.y, k[0], k[1], c.getFloatRed() * boost, c.getFloatGreen() * boost, c.getFloatBlue() * boost, alpha,
                                     p.size * 3.0f });
        }
    }
    return (int) parts.size() * 6;
}

//==============================================================================
VisualView::VisualView (PrismAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    context.setRenderer (this);
    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setComponentPaintingEnabled (false);
    context.setContinuousRepainting (true);
    context.attachTo (*this);
}

VisualView::~VisualView() { context.detach(); }

void VisualView::setPaused (bool shouldPause)
{
    if (shouldPause == paused)
        return;
    paused = shouldPause;
    if (paused)
        context.detach();
    else
        context.attachTo (*this);
    repaint();
}

void VisualView::paint (juce::Graphics& g)
{
    // Visible seulement quand le rendu OpenGL est en pause
    g.fillAll (juce::Colours::black);
    if (paused)
    {
        g.setColour (juce::Colour (0xffb54dff));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold));
        g.drawText ("PRISM EST SUR L'AUTRE ECRAN  //  ECHAP POUR REVENIR", getLocalBounds(), juce::Justification::centred);
    }
}

void VisualView::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onDoubleClick)
        onDoubleClick();
}

std::unique_ptr<juce::OpenGLShaderProgram> VisualView::makeProgram (const char* vertex, const char* fragment)
{
    auto prog = std::make_unique<juce::OpenGLShaderProgram> (context);
    if (prog->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (vertex))
        && prog->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (fragment)) && prog->link())
        return prog;
    DBG ("PRISM shader : " << prog->getLastError());
    return nullptr;
}

void VisualView::newOpenGLContextCreated()
{
    if (juce::OpenGLShaderProgram::getLanguageVersion() >= 1.3 && context.extensions.glGenVertexArrays != nullptr)
    {
        glGenVertexArrays (1, &vao);
        glBindVertexArray (vao);
    }
    feedbackProg = makeProgram (shaders::quadVertex, shaders::feedbackFragment);
    postProg = makeProgram (shaders::quadVertex, shaders::postFragment);
    tunnelProg = makeProgram (shaders::quadVertex, shaders::tunnelFragment);
    kaleidoProg = makeProgram (shaders::quadVertex, shaders::kaleidoFragment);
    ringsProg = makeProgram (shaders::quadVertex, shaders::ringsFragment);
    particleProg = makeProgram (shaders::particleVertex, shaders::particleFragment);

    const float quad[] = { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
    glGenBuffers (1, &quadBuffer);
    glBindBuffer (GL_ARRAY_BUFFER, quadBuffer);
    glBufferData (GL_ARRAY_BUFFER, sizeof (quad), quad, GL_STATIC_DRAW);
    glGenBuffers (1, &particleBuffer);
    fboW = fboH = 0;
}

void VisualView::openGLContextClosing()
{
    feedbackProg.reset();
    postProg.reset();
    tunnelProg.reset();
    kaleidoProg.reset();
    ringsProg.reset();
    particleProg.reset();
    for (auto& f : fbo)
        f.release();
    if (quadBuffer != 0)
        glDeleteBuffers (1, &quadBuffer);
    if (particleBuffer != 0)
        glDeleteBuffers (1, &particleBuffer);
    if (vao != 0)
        glDeleteVertexArrays (1, &vao);
    quadBuffer = particleBuffer = vao = 0;
    fboW = fboH = 0;
}

void VisualView::drawQuad (juce::OpenGLShaderProgram& prog)
{
    glBindBuffer (GL_ARRAY_BUFFER, quadBuffer);
    const auto loc = glGetAttribLocation (prog.getProgramID(), "position");
    if (loc < 0)
        return;
    glEnableVertexAttribArray ((GLuint) loc);
    glVertexAttribPointer ((GLuint) loc, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray ((GLuint) loc);
}

void VisualView::updateDrive (double now, float dt)
{
    auto& f = processor.features;
    const bool safe = processor.apvts.getRawParameterValue ("safe")->load() > 0.5f;

    const auto kicks = f.kickCount.load (std::memory_order_acquire);
    drive.newKicks = (int) juce::jmin (4u, kicks - drive.seenKicks);
    drive.seenKicks = kicks;
    if (drive.newKicks > 0)
    {
        const float s = f.kickStrength.load();
        drive.kickStrength = s;
        drive.move = juce::jmax (drive.move, 0.55f + 0.45f * s);
        // Sécurité : au plus 3 flashs de lumière par seconde (seuil des recommandations pour
        // l'épilepsie photosensible). Le mouvement, lui, suit tous les kicks.
        if (! safe || now - drive.lastFlash >= 0.34)
        {
            drive.flash = juce::jmax (drive.flash, safe ? 0.3f + 0.25f * s : 0.6f + 0.4f * s);
            drive.lastFlash = now;
            flashCount.fetch_add (1);
        }
    }
    const auto hats = f.hatCount.load (std::memory_order_acquire);
    drive.newHats = (int) juce::jmin (4u, hats - drive.seenHats);
    drive.seenHats = hats;
    if (drive.newHats > 0)
        drive.hat = juce::jmax (drive.hat, 0.6f + 0.4f * f.hatStrength.load());

    drive.move *= std::exp (-dt / 0.12f);
    drive.flash *= std::exp (-dt / 0.09f);
    drive.hat *= std::exp (-dt / 0.07f);
    for (int b = 0; b < numBands; ++b)
    {
        const float target = f.bands[b].load (std::memory_order_relaxed);
        auto& v = drive.bands[(size_t) b];
        v += (target - v) * std::min (1.0f, dt / (target > v ? 0.04f : 0.25f));
    }

    if (processor.hostPlaying.load())
        drive.beats = processor.currentPpq();
    else
    {
        freeBeats += dt * 2.0; // 120 BPM quand Ableton est à l'arrêt
        drive.beats = freeBeats;
    }
    drive.time = now;
}

int VisualView::chooseScene()
{
    const int scene = (int) processor.apvts.getRawParameterValue ("scene")->load();
    if (scene < numScenes)
        return scene;
    static constexpr int bars[] = { 4, 8, 16, 32 };
    const int every = bars[juce::jlimit (0, 3, (int) processor.apvts.getRawParameterValue ("autobars")->load())];
    const auto block = (long long) std::floor (drive.beats / (4.0 * every));
    return (int) (((block % numScenes) + numScenes) % numScenes);
}

void VisualView::renderOpenGL()
{
    if (feedbackProg == nullptr || postProg == nullptr)
    {
        juce::OpenGLHelpers::clear (juce::Colours::black);
        return;
    }
    if (vao != 0)
        glBindVertexArray (vao);

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastFrame > 0.0 ? (float) juce::jlimit (0.0, 0.1, now - lastFrame) : 1.0f / 60.0f;
    lastFrame = now;
    updateDrive (now, dt);

    const float scale = (float) context.getRenderingScale();
    const int w = juce::jmax (16, juce::roundToInt (scale * (float) getWidth()));
    const int h = juce::jmax (16, juce::roundToInt (scale * (float) getHeight()));
    if (w != fboW || h != fboH)
    {
        for (auto& f : fbo)
        {
            f.initialise (context, w, h);
            f.clear (juce::Colours::black);
        }
        fboW = w;
        fboH = h;
    }

    auto get = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    const int scene = chooseScene();
    shownScene.store (scene);
    const float speed = 0.25f + 1.5f * get ("speed");
    const float trails = get ("trails");
    const float gain = 0.35f + 0.9f * get ("intensity");
    const auto& pal = palette ((int) get ("palette"));
    const float aspect = (float) w / (float) h;
    const auto& b = drive.bands;

    // Animation commune
    travel += dt * (0.35f + 1.6f * b[bass] + 2.2f * drive.move) * speed;
    twist = 0.06f * (float) std::sin (drive.beats * juce::MathConstants<double>::pi / 8.0) + 0.02f * (float) drive.time * speed;
    if (drive.newKicks > 0)
        ringPhase = 0.45f;
    ringPhase = juce::jmin (40.0f, ringPhase * std::exp (dt * 3.2f * speed));
    hue += dt * 0.03f * speed + 0.015f * (float) drive.newKicks;
    kRot += dt * (0.06f + 0.3f * b[mid]) * speed;
    kZoom = 1.0f + 0.12f * (float) std::sin (drive.beats * juce::MathConstants<double>::pi / 8.0);
    segments = 6.0f + 2.0f * (float) (((long long) std::floor (drive.beats / 16.0)) % 4);
    field.update (dt, drive, aspect, speed, rng);

    const int prev = 1 - current;
    auto c3 = [] (juce::OpenGLShaderProgram& p, const char* name, juce::Colour c)
    { juce::OpenGLShaderProgram::Uniform (p, name).set (c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue()); };
    auto f1 = [] (juce::OpenGLShaderProgram& p, const char* name, float v) { juce::OpenGLShaderProgram::Uniform (p, name).set (v); };
    auto common = [&] (juce::OpenGLShaderProgram& p)
    {
        juce::OpenGLShaderProgram::Uniform (p, "uRes").set ((float) w, (float) h);
        f1 (p, "uTime", (float) std::fmod (drive.time, 10000.0));
        f1 (p, "uMove", drive.move);
        f1 (p, "uFlash", drive.flash);
        f1 (p, "uGain", gain);
        f1 (p, "uSub", b[sub]);
        f1 (p, "uBass", b[bass]);
        f1 (p, "uMid", b[mid]);
        f1 (p, "uHigh", juce::jmax (b[high], drive.hat * 0.7f));
        f1 (p, "uAir", b[air]);
        c3 (p, "uCol1", pal.c1);
        c3 (p, "uCol2", pal.c2);
        c3 (p, "uCol3", pal.c3);
    };

    // 1. Rémanence : l'image précédente, zoomée et assombrie
    fbo[(size_t) current].makeCurrentRenderingTarget();
    glViewport (0, 0, w, h);
    glDisable (GL_BLEND);
    {
        float fade = 0.0f, zoom = 1.0f, rot = 0.0f;
        switch (scene)
        {
            case tunnel: fade = 0.6f * trails; zoom = 1.012f + 0.02f * drive.move; break;
            case particles: fade = 0.55f + 0.38f * trails; zoom = 1.004f; break;
            default: fade = 0.6f * trails; zoom = 1.01f + 0.03f * drive.move; rot = 0.003f; break;
        }
        feedbackProg->use();
        glActiveTexture (GL_TEXTURE0);
        glBindTexture (GL_TEXTURE_2D, fbo[(size_t) prev].getTextureID());
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uPrev").set (0);
        f1 (*feedbackProg, "uFade", fade);
        f1 (*feedbackProg, "uZoom", zoom);
        f1 (*feedbackProg, "uRot", rot);
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uRes").set ((float) w, (float) h);
        drawQuad (*feedbackProg);
    }

    // 2. La scène, mélangée à la rémanence
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE);
    if (scene == tunnel && tunnelProg != nullptr)
    {
        glBlendEquation (GL_MAX);
        tunnelProg->use();
        common (*tunnelProg);
        f1 (*tunnelProg, "uTravel", travel);
        f1 (*tunnelProg, "uTwist", twist);
        f1 (*tunnelProg, "uRing", ringPhase);
        drawQuad (*tunnelProg);
    }
    else if (scene == kaleido && kaleidoProg != nullptr)
    {
        glBlendEquation (GL_MAX);
        kaleidoProg->use();
        common (*kaleidoProg);
        f1 (*kaleidoProg, "uRot", kRot);
        f1 (*kaleidoProg, "uZoom", kZoom);
        f1 (*kaleidoProg, "uSegments", segments);
        f1 (*kaleidoProg, "uHue", hue);
        drawQuad (*kaleidoProg);
    }
    else if (scene == particles && ringsProg != nullptr && particleProg != nullptr)
    {
        glBlendEquation (GL_FUNC_ADD);
        ringsProg->use();
        common (*ringsProg);
        juce::OpenGLShaderProgram::Uniform (*ringsProg, "uRings").set (field.ringRadius.data(), 4);
        juce::OpenGLShaderProgram::Uniform (*ringsProg, "uRingAmp").set (field.ringAmp.data(), 4);
        drawQuad (*ringsProg);

        const int count = field.fillVertices (particleVerts, pal);
        if (count > 0)
        {
            particleProg->use();
            f1 (*particleProg, "uAspect", aspect);
            f1 (*particleProg, "uGain", gain);
            glBindBuffer (GL_ARRAY_BUFFER, particleBuffer);
            glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (particleVerts.size() * sizeof (float)), particleVerts.data(), GL_STREAM_DRAW);
            const auto id = particleProg->getProgramID();
            const GLint locs[4] = { glGetAttribLocation (id, "position"), glGetAttribLocation (id, "corner"),
                                    glGetAttribLocation (id, "colour"), glGetAttribLocation (id, "size") };
            const int sizes[4] = { 2, 2, 4, 1 }, offsets[4] = { 0, 2, 4, 8 };
            for (int k = 0; k < 4; ++k)
                if (locs[k] >= 0)
                {
                    glEnableVertexAttribArray ((GLuint) locs[k]);
                    glVertexAttribPointer ((GLuint) locs[k], sizes[k], GL_FLOAT, GL_FALSE, 9 * sizeof (float),
                                           reinterpret_cast<const void*> ((size_t) offsets[k] * sizeof (float)));
                }
            glDrawArrays (GL_TRIANGLES, 0, count);
            for (auto loc : locs)
                if (loc >= 0)
                    glDisableVertexAttribArray ((GLuint) loc);
        }
    }
    glBlendEquation (GL_FUNC_ADD);
    glDisable (GL_BLEND);

    fbo[(size_t) current].releaseAsRenderingTarget();

    // 3. Post-traitement vers l'écran
    glViewport (0, 0, w, h);
    postProg->use();
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, fbo[(size_t) current].getTextureID());
    juce::OpenGLShaderProgram::Uniform (*postProg, "uTex").set (0);
    juce::OpenGLShaderProgram::Uniform (*postProg, "uRes").set ((float) w, (float) h);
    f1 (*postProg, "uAberr", 0.004f + 0.012f * drive.move);
    f1 (*postProg, "uFlash", drive.flash);
    f1 (*postProg, "uTime", (float) std::fmod (drive.time, 1000.0));
    drawQuad (*postProg);

    // Capture (outil de test) : lecture de l'image finale
    {
        const juce::ScopedLock sl (captureLock);
        if (captureFile != juce::File())
        {
            juce::HeapBlock<uint8_t> pixels ((size_t) (w * h * 4));
            glReadPixels (0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
            juce::Image img (juce::Image::RGB, w, h, false);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const uint8_t* px = pixels.get() + ((h - 1 - y) * w + x) * 4;
                    bd.setPixelColour (x, y, juce::Colour (px[0], px[1], px[2]));
                }
            captureFile.deleteFile();
            juce::FileOutputStream os (captureFile);
            juce::PNGImageFormat().writeImageToStream (img, os);
            captureFile = juce::File();
        }
    }

    current = prev;
    framesRendered.fetch_add (1);
}
} // namespace prism
