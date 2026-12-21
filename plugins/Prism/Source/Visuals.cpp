#include "Visuals.h"
#include "Shaders.h"

#include <ravie/ui/RavieLookAndFeel.h>

// Les index de scènes du paramètre « scene » et ceux des visuels doivent rester alignés
static_assert (PrismAudioProcessor::imageScene == prism::image && PrismAudioProcessor::retroScene == prism::retro
               && PrismAudioProcessor::textScene == prism::text && PrismAudioProcessor::fractalScene == prism::fractal
               && PrismAudioProcessor::bounceScene == prism::bounce && PrismAudioProcessor::ribbonsScene == prism::ribbons
               && PrismAudioProcessor::beamsScene == prism::beams
               && PrismAudioProcessor::autoScene == prism::numScenes, "scenes : PluginProcessor.h et Visuals.h ne correspondent plus");

using namespace juce::gl;

namespace prism
{
Palette palette (int index, float hue)
{
    if (index >= multiPalette)
    {
        // MULTI : trois teintes à 120° qui font le tour du cercle des couleurs
        auto at = [hue] (float offset, float sat, float bright) { return juce::Colour::fromHSV (std::fmod (hue + offset + 10.0f, 1.0f), sat, bright, 1.0f); };
        return { at (0.0f, 1.0f, 1.0f), at (0.33f, 1.0f, 1.0f), at (0.66f, 0.35f, 1.0f) };
    }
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
        const int count = (int) (22.0f + 40.0f * s);
        for (int i = 0; i < count; ++i)
        {
            const float a = rng.next01() * twoPi, r = rng.next01();
            const float v = (0.35f + 1.7f * r * r) * (0.6f + 0.8f * s) * speed;
            spawn (rng.nextBipolar() * 0.02f, rng.nextBipolar() * 0.02f, std::cos (a) * v, std::sin (a) * v,
                   0.8f + 1.2f * rng.next01(), 0.008f + 0.016f * rng.next01(), rng.next01() < 0.75f ? 0 : 2);
        }
        ringRadius[(size_t) nextRing] = 0.02f;
        ringAmp[(size_t) nextRing] = 0.6f + 0.6f * s;
        nextRing = (nextRing + 1) % 4;
    }

    // Hats : étincelles sur un cercle, qui filent en tournant
    if (d.newHats > 0)
        for (int i = 0; i < 3; ++i)
        {
            const float a = rng.next01() * twoPi, rad = 0.45f + 0.6f * rng.next01();
            const float v = (0.3f + 0.5f * rng.next01()) * speed;
            spawn (std::cos (a) * rad * aspect * 0.8f, std::sin (a) * rad, -std::sin (a) * v, std::cos (a) * v,
                   0.3f + 0.3f * rng.next01(), 0.005f + 0.006f * rng.next01(), rng.next01() < 0.7f ? 1 : 2);
        }

    // Médiums : poussière qui arrive des bords et tourbillonne
    driftAccumulator += dt * (4.0f + 22.0f * midE);
    while (driftAccumulator >= 1.0f)
    {
        driftAccumulator -= 1.0f;
        const float a = rng.next01() * twoPi;
        const float x = std::cos (a) * aspect * 1.05f, y = std::sin (a) * 1.05f;
        spawn (x, y, -x * 0.12f * speed, -y * 0.12f * speed, 2.5f + rng.next01(), 0.005f + 0.007f * rng.next01(), 1);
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
float SpectrumHistory::update (const PrismAudioProcessor& p, float dt, float rate)
{
    const float period = 1.0f / (40.0f * juce::jlimit (0.1f, 3.0f, rate));
    if (history.empty())
        history.assign ((size_t) numRows, std::array<float, numBins> {});
    clock += dt;
    if (clock < period)
        return clock / period;
    clock = std::fmod (clock, period);

    p.copyRecent (scratchL.data(), scratchR.data(), fftSize);
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1));
        data[(size_t) i] = 0.5f * (scratchL[(size_t) i] + scratchR[(size_t) i]) * w;
    }
    std::fill (data.begin() + fftSize, data.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (data.data());

    const float sr = (float) p.currentSampleRate.load();
    std::array<float, numBins> row {};
    float rowMax = -200.0f;
    for (int b = 0; b < numBins; ++b)
    {
        // Bandes logarithmiques de 35 Hz à 16 kHz, avec +3 dB par octave pour que les aigus se voient
        const float lo = 35.0f * std::pow (16000.0f / 35.0f, (float) b / numBins);
        const float hi = 35.0f * std::pow (16000.0f / 35.0f, (float) (b + 1) / numBins);
        const int binLo = juce::jlimit (1, fftSize / 2 - 1, (int) (lo / sr * fftSize));
        const int binHi = juce::jlimit (binLo, fftSize / 2 - 1, (int) (hi / sr * fftSize));
        float m = 0.0f;
        for (int k = binLo; k <= binHi; ++k)
            m = std::max (m, data[(size_t) k]);
        const float db = juce::Decibels::gainToDecibels (m / (float) fftSize * 4.0f, -140.0f) + 3.0f * std::log2 (std::sqrt (lo * hi) / 1000.0f);
        row[(size_t) b] = db;
        rowMax = std::max (rowMax, db);
    }
    // Contrôle de gain : la ligne la plus forte récente sert de référence (55 dB de dynamique affichée)
    peakDb = std::max (rowMax, peakDb - 4.0f * period);
    peakDb = std::max (peakDb, -100.0f);
    for (auto& v : row)
        v = rowMax < -120.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, (v - (peakDb - 55.0f)) / 55.0f);

    history.insert (history.begin(), row);
    history.pop_back();
    return clock / period;
}

//==============================================================================
void VisualView::addLine (const std::vector<juce::Point<float>>& line, float width, juce::Colour c, float alpha, bool closed)
{
    const int n = (int) line.size();
    if (n < 2)
        return;
    const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
    const int segmentCount = closed ? n : n - 1;
    for (int i = 0; i < segmentCount; ++i)
    {
        const auto p0 = line[(size_t) i], p1 = line[(size_t) ((i + 1) % n)];
        auto d = p1 - p0;
        const float len = std::sqrt (d.x * d.x + d.y * d.y);
        if (len < 1.0e-6f)
            continue;
        const juce::Point<float> nrm (-d.y / len * width, d.x / len * width);
        // On prolonge un peu chaque segment pour boucher les jointures
        const juce::Point<float> ext (d.x / len * width * 0.5f, d.y / len * width * 0.5f);
        const juce::Point<float> a = p0 - ext, e = p1 + ext;
        const float quad[6][3] = { { a.x + nrm.x, a.y + nrm.y, 1.0f },  { a.x - nrm.x, a.y - nrm.y, -1.0f }, { e.x + nrm.x, e.y + nrm.y, 1.0f },
                                   { a.x - nrm.x, a.y - nrm.y, -1.0f }, { e.x - nrm.x, e.y - nrm.y, -1.0f }, { e.x + nrm.x, e.y + nrm.y, 1.0f } };
        for (auto& v : quad)
            lineVerts.insert (lineVerts.end(), { v[0], v[1], v[2], r, g, b, alpha });
    }
}

void VisualView::addFill (const std::vector<juce::Point<float>>& line, float bottom)
{
    for (size_t i = 0; i + 1 < line.size(); ++i)
    {
        const auto p0 = line[i], p1 = line[i + 1];
        const float quad[6][2] = { { p0.x, p0.y }, { p0.x, bottom }, { p1.x, p1.y }, { p0.x, bottom }, { p1.x, bottom }, { p1.x, p1.y } };
        for (auto& v : quad)
            lineVerts.insert (lineVerts.end(), { v[0], v[1], 0.0f, 0.0f, 0.0f, 0.0f, 1.0f });
    }
}

void VisualView::drawLines (float aspect, float gain)
{
    if (lineVerts.empty() || lineProg == nullptr)
        return;
    lineProg->use();
    juce::OpenGLShaderProgram::Uniform (*lineProg, "uAspect").set (aspect);
    juce::OpenGLShaderProgram::Uniform (*lineProg, "uGain").set (gain);
    glBindBuffer (GL_ARRAY_BUFFER, lineBuffer);
    glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (lineVerts.size() * sizeof (float)), lineVerts.data(), GL_STREAM_DRAW);
    const auto id = lineProg->getProgramID();
    const GLint locs[3] = { glGetAttribLocation (id, "position"), glGetAttribLocation (id, "across"), glGetAttribLocation (id, "colour") };
    const int sizes[3] = { 2, 1, 4 }, offsets[3] = { 0, 2, 3 };
    for (int k = 0; k < 3; ++k)
        if (locs[k] >= 0)
        {
            glEnableVertexAttribArray ((GLuint) locs[k]);
            glVertexAttribPointer ((GLuint) locs[k], sizes[k], GL_FLOAT, GL_FALSE, 7 * sizeof (float),
                                   reinterpret_cast<const void*> ((size_t) offsets[k] * sizeof (float)));
        }
    glDrawArrays (GL_TRIANGLES, 0, (GLsizei) (lineVerts.size() / 7));
    for (auto loc : locs)
        if (loc >= 0)
            glDisableVertexAttribArray ((GLuint) loc);
    lineVerts.clear();
}

void VisualView::buildScope (float aspect, const Palette& pal)
{
    // 4096 derniers échantillons, normalisés par le niveau récent
    processor.copyRecent (scopeL.data(), scopeR.data(), 4096);
    float peak = 0.0f;
    for (size_t i = 2048; i < 4096; ++i)
        peak = std::max ({ peak, std::abs (scopeL[i]), std::abs (scopeR[i]) });
    scopePeak = std::max (peak, scopePeak * 0.97f);
    const float norm = 1.0f / std::max (0.02f, scopePeak);
    const float twoPi = juce::MathConstants<float>::twoPi;

    // Anneaux : la forme d'onde enroulée sur un cercle (le plus récent au milieu, deux échos plus anciens)
    const float r0 = 0.52f + 0.1f * drive.bands[bass] + 0.07f * drive.move;
    const struct { float radius, alpha, width; int offset; juce::Colour c; } rings[] = {
        { r0 * 1.38f, 0.35f, 0.006f, 0, pal.c2 }, { r0 * 0.68f, 0.5f, 0.007f, 1300, pal.c2 }, { r0, 1.0f, 0.009f, 2600, pal.c1 } };
    constexpr int points = 650;
    for (auto& ring : rings)
    {
        pts.clear();
        for (int i = 0; i < points; ++i)
        {
            const size_t idx = (size_t) (ring.offset + i * 2);
            // les extrémités de la fenêtre sont ramenées vers 0 pour que l'anneau se referme sans cassure
            const float edge = std::min (1.0f, (float) std::min (i, points - 1 - i) / 40.0f);
            const float v = 0.5f * (scopeL[idx] + scopeR[idx]) * norm * edge;
            const float a = twoPi * (float) i / (float) points + scopeSpin;
            const float rad = ring.radius * (1.0f + 0.22f * v);
            pts.emplace_back (std::cos (a) * rad, std::sin (a) * rad);
        }
        addLine (pts, ring.width * 3.0f, ring.c, ring.alpha * 0.25f, true); // halo
        addLine (pts, ring.width, ring.c.interpolatedWith (pal.c3, 0.25f), ring.alpha, true);
    }

    // Au centre : la stéréo en XY (côté en largeur, milieu en hauteur), qui tourne lentement
    pts.clear();
    const float c = std::cos (scopeSpin * 0.5f), sn = std::sin (scopeSpin * 0.5f);
    for (size_t i = 4096 - 1100; i < 4096; i += 2)
    {
        const float side = (scopeL[i] - scopeR[i]) * 0.5f * norm * 0.55f, midv = (scopeL[i] + scopeR[i]) * 0.5f * norm * 0.38f;
        pts.emplace_back (side * c - midv * sn, side * sn + midv * c);
    }
    addLine (pts, 0.004f, pal.c3, 0.85f, false);
    juce::ignoreUnused (aspect);
}

void VisualView::drawTerrain (float aspect, float gain, const Palette& pal)
{
    const auto& rows = spectrum.rows();
    if (rows.empty())
        return;
    constexpr float f = 1.15f, camH = 1.15f, horizon = 0.3f, dz = 0.13f;
    const int numRows = (int) rows.size(), bins = SpectrumHistory::numBins;
    const float zMax = 1.0f + (float) numRows * dz;
    const float lift = 0.32f + 0.18f * drive.bands[bass] + 0.1f * drive.move;

    // Du fond vers l'avant : chaque ligne cache celles de derrière (remplissage noir), puis son trait
    for (int k = numRows - 1; k >= 0; --k)
    {
        const float z = 1.0f + ((float) k + spectrumFrac) * dz;
        pts.clear();
        for (int b = 0; b < bins; ++b)
        {
            const float t = (float) b / (float) (bins - 1);
            const float taper = std::pow (std::sin (juce::MathConstants<float>::pi * t), 0.35f);
            const float y = rows[(size_t) k][(size_t) b] * taper * lift;
            const float x = (t - 0.5f) * 5.2f;
            pts.emplace_back (x * f / z, horizon + (y - camH) * f / z);
        }
        const float fade = std::pow (1.0f - (z - 1.0f) / (zMax - 1.0f), 1.2f);
        glDisable (GL_BLEND);
        addFill (pts, -1.3f);
        drawLines (aspect, gain);
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE);
        const auto colour = k < 2 ? pal.c3 : pal.c1.interpolatedWith (pal.c2, 0.5f + 0.5f * std::sin ((float) k * 0.15f));
        addLine (pts, 0.0035f + 0.006f / z, colour, fade * (k < 2 ? 1.0f : 0.85f), false);
        drawLines (aspect, gain);
    }
}

//==============================================================================
VisualView::VisualView (PrismAudioProcessor& p, bool preview) : isPreview (preview), processor (p)
{
    setOpaque (true);
    // Logo pour GLITCH (dessiné ici, sur le fil des messages ; envoyé à la carte graphique plus tard)
    logoImage = renderTitle (juce::String (juce::CharPointer_UTF8 ("R\xce\x9bVIE")));
    bounceLogoImage = renderBounceLogo();
    bounceLogoCrop = opaqueBounds (bounceLogoImage);
    timerCallback();
    startTimerHz (isPreview ? 24 : 10);
    context.setRenderer (this);
    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setComponentPaintingEnabled (false);
    context.setContinuousRepainting (! isPreview); // l'aperçu : 24 images/s (timerCallback), il coûte peu
    context.attachTo (*this);
}

float VisualView::param (const char* id) const noexcept
{
    return isPreview ? processor.valueForLook (id, previewLookNow) : processor.value (id);
}

VisualView::~VisualView()
{
    stopTimer();
    context.detach();
}

juce::Image VisualView::renderTitle (const juce::String& text)
{
    // Lettres une par une (police mono) ; le Λ est tracé à la main : selon les PC, la police
    // n'a pas toujours ce caractère grec et afficherait un A ou un carré
    constexpr int height = 300, maxWidth = 2048;
    const int count = juce::jmax (1, text.length());
    float fontH = 250.0f;
    auto font = ravie::ui::monoFont (fontH, true);
    float cw = (float) juce::GlyphArrangement::getStringWidthInt (font, "R");
    if (cw * ((float) count + 0.6f) > (float) maxWidth) // texte long : lettres plus petites
    {
        fontH *= (float) maxWidth / (cw * ((float) count + 0.6f));
        font = ravie::ui::monoFont (fontH, true);
        cw = (float) juce::GlyphArrangement::getStringWidthInt (font, "R");
    }
    const int width = juce::jlimit (height, maxWidth, juce::roundToInt (cw * ((float) count + 0.6f)));
    juce::Image img (juce::Image::ARGB, width, height, true);
    juce::Graphics g (img);
    g.setColour (juce::Colours::white);
    g.setFont (font);
    const float capH = font.getAscent() * 0.72f;
    const float x0 = ((float) width - (float) count * cw) * 0.5f;
    const float baseline = (float) height * 0.5f + capH * 0.5f;
    for (int i = 0; i < text.length(); ++i)
    {
        const auto ch = text[i];
        const float lx = x0 + (float) i * cw;
        if (ch == 0x039b) // Λ
        {
            juce::Path lambda;
            lambda.startNewSubPath (lx + cw * 0.12f, baseline);
            lambda.lineTo (lx + cw * 0.5f, baseline - capH);
            lambda.lineTo (lx + cw * 0.88f, baseline);
            g.strokePath (lambda, juce::PathStrokeType (cw * 0.19f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        }
        else if (ch != ' ')
            g.drawSingleLineText (juce::String::charToString (ch), juce::roundToInt (lx), juce::roundToInt (baseline));
    }
    return img;
}

juce::Image VisualView::renderBounceLogo()
{
    // Logo maison dans l'esprit des économiseurs d'écran de salon (sans en copier un) : le mot RΛVIE
    // penché, au-dessus d'un disque vinyle vu de biais (sillons et étiquette)
    constexpr int width = 1024, height = 600;
    juce::Image img (juce::Image::ARGB, width, height, true);
    juce::Graphics g (img);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    const auto title = renderTitle (juce::String (juce::CharPointer_UTF8 ("R\xce\x9bVIE")));
    const auto crop = opaqueBounds (title);
    // partie utile du titre (en pixels), mise à l'échelle sur la largeur du logo, penchée vers la droite
    const float tx = crop.getX() * (float) title.getWidth(), tw = crop.getWidth() * (float) title.getWidth();
    const float ty = (1.0f - crop.getBottom()) * (float) title.getHeight(), th = crop.getHeight() * (float) title.getHeight();
    const float scale = 900.0f / tw;
    const float shear = -0.22f;
    g.drawImageTransformed (title, juce::AffineTransform::translation (-tx - tw * 0.5f, -ty - th)
                                       .sheared (shear, 0.0f)
                                       .scaled (scale)
                                       .translated ((float) width * 0.5f, 40.0f + th * scale));
    // Disque : anneaux en pair-impair (sillons transparents), trou au centre
    juce::Path disc;
    disc.setUsingNonZeroWinding (false);
    const float cx = (float) width * 0.5f, cy = 40.0f + th * scale + 120.0f, rx = 400.0f, ry = 92.0f;
    for (float k : { 1.0f, 0.93f, 0.89f, 0.78f, 0.74f, 0.62f, 0.58f, 0.13f })
        disc.addEllipse (cx - rx * k, cy - ry * k, 2.0f * rx * k, 2.0f * ry * k);
    g.setColour (juce::Colours::white);
    g.fillPath (disc);
    return img;
}

juce::Rectangle<float> VisualView::opaqueBounds (const juce::Image& img)
{
    const int w = img.getWidth(), h = img.getHeight();
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    const juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (bd.getPixelColour (x, y).getAlpha() > 24)
            {
                x0 = juce::jmin (x0, x);
                x1 = juce::jmax (x1, x);
                y0 = juce::jmin (y0, y);
                y1 = juce::jmax (y1, y);
            }
    if (x1 < 0 || w == 0 || h == 0)
        return { 0.0f, 0.0f, 1.0f, 1.0f };
    // y vers le haut (texture OpenGL) : la ligne 0 de l'image est en haut
    return juce::Rectangle<float>::leftTopRightBottom ((float) x0 / (float) w, 1.0f - (float) (y1 + 1) / (float) h,
                                                       (float) (x1 + 1) / (float) w, 1.0f - (float) y0 / (float) h);
}

void VisualView::timerCallback()
{
    if (! exporting) // pendant un export, le rendu s'en occupe lui-même (au bon moment de la prise)
        refreshText();
    // Message du téléphone : dessiné ici (fil des messages), envoyé à la carte graphique par le rendu
    if (const int v = processor.messageVersion.load(); v != seenMessageVersion)
    {
        seenMessageVersion = v;
        const auto text = processor.getMessage();
        auto img = text.isNotEmpty() ? renderTitle (text) : juce::Image();
        const juce::ScopedLock sl (textLock);
        pendingMessageImage = img;
        pendingMessageVersion = v;
    }
    if (isPreview && ! paused)
        context.triggerRepaint();
}

void VisualView::refreshText()
{
    const int version = processor.textVersion.load();
    if (version == seenTextVersion)
        return;
    seenTextVersion = version;
    std::vector<juce::Image> images;
    for (const auto& line : processor.getTextLines())
        if (line.isNotEmpty())
            images.push_back (renderTitle (line));
    const juce::ScopedLock sl (textLock);
    pendingTexts = std::move (images);
    pendingTextVersion = version;
}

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
        g.drawText (juce::String (juce::CharPointer_UTF8 ("PRISM EST SUR L'AUTRE ÉCRAN  //  ÉCHAP POUR REVENIR")), getLocalBounds(), juce::Justification::centred);
    }
}

void VisualView::mouseDown (const juce::MouseEvent& e)
{
    if (mappingOutput && processor.mapEditing.load())
    {
        // Le coin le plus proche du clic est attrapé
        const auto p = e.position;
        int best = 0;
        float bestDist = 1.0e9f;
        for (int i = 0; i < 4; ++i)
        {
            const juce::Point<float> c { processor.mapCorners[(size_t) i * 2].load() * (float) getWidth(),
                                         processor.mapCorners[(size_t) i * 2 + 1].load() * (float) getHeight() };
            if (const float d = c.getDistanceFrom (p); d < bestDist)
            {
                bestDist = d;
                best = i;
            }
        }
        processor.mapSelected.store (best);
        mouseDrag (e);
        return;
    }
    if (onClick)
        onClick();
}

void VisualView::mouseDrag (const juce::MouseEvent& e)
{
    if (! mappingOutput || ! processor.mapEditing.load() || getWidth() <= 0 || getHeight() <= 0)
        return;
    const auto i = (size_t) juce::jlimit (0, 3, processor.mapSelected.load());
    processor.mapCorners[i * 2].store (juce::jlimit (0.0f, 1.0f, e.position.x / (float) getWidth()));
    processor.mapCorners[i * 2 + 1].store (juce::jlimit (0.0f, 1.0f, e.position.y / (float) getHeight()));
}

bool VisualView::mappingKey (const juce::KeyPress& key)
{
    if (! mappingOutput || ! processor.mapEditing.load())
        return false;
    const auto code = key.getKeyCode();
    const auto i = (size_t) juce::jlimit (0, 3, processor.mapSelected.load());
    if (code == juce::KeyPress::tabKey)
    {
        processor.mapSelected.store (((int) i + (key.getModifiers().isShiftDown() ? 3 : 1)) % 4);
        return true;
    }
    if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'R')
    {
        processor.resetMapping();
        return true;
    }
    const float step = key.getModifiers().isShiftDown() ? 10.0f : 1.0f;
    float dx = 0.0f, dy = 0.0f;
    if (code == juce::KeyPress::leftKey) dx = -step;
    else if (code == juce::KeyPress::rightKey) dx = step;
    else if (code == juce::KeyPress::upKey) dy = -step;
    else if (code == juce::KeyPress::downKey) dy = step;
    else
        return false;
    const float w = (float) juce::jmax (1, getWidth()), h = (float) juce::jmax (1, getHeight());
    processor.mapCorners[i * 2].store (juce::jlimit (0.0f, 1.0f, processor.mapCorners[i * 2].load() + dx / w));
    processor.mapCorners[i * 2 + 1].store (juce::jlimit (0.0f, 1.0f, processor.mapCorners[i * 2 + 1].load() + dy / h));
    return true;
}

void VisualView::mouseDoubleClick (const juce::MouseEvent&)
{
    if (mappingOutput && processor.mapEditing.load())
        return; // pendant le réglage, un double-clic ne ferme pas le plein écran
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
    // Pilote trop ancien (ou carte graphique de base de Windows, OpenGL 1.1) : les fonctions
    // OpenGL modernes n'existent pas, les appeler planterait. On reste sur un écran noir.
    {
        int major = 0, minor = 0;
        if (const auto* version = reinterpret_cast<const char*> (glGetString (GL_VERSION)))
        {
            const juce::String v (version);
            major = v.upToFirstOccurrenceOf (".", false, false).getIntValue();
            minor = v.fromFirstOccurrenceOf (".", false, false).getIntValue();
        }
        const bool modern = (major > 3 || (major == 3 && minor >= 2)) && juce::gl::glCreateShader != nullptr
                            && juce::gl::glGenBuffers != nullptr && juce::gl::glGenFramebuffers != nullptr;
        glUnavailable.store (! modern);
        if (! modern)
            return;
    }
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
    lineProg = makeProgram (shaders::lineVertex, shaders::lineFragment);
    skyProg = makeProgram (shaders::quadVertex, shaders::skyFragment);
    lasersProg = makeProgram (shaders::quadVertex, shaders::lasersFragment);
    glitchProg = makeProgram (shaders::quadVertex, shaders::glitchFragment);
    imageProg = makeProgram (shaders::quadVertex, shaders::imageFragment);
    overlayProg = makeProgram (shaders::quadVertex, shaders::overlayFragment);
    fractalProg = makeProgram (shaders::quadVertex, shaders::fractalFragment);
    bounceProg = makeProgram (shaders::quadVertex, shaders::bounceFragment);
    transitionProg = makeProgram (shaders::quadVertex, shaders::transitionFragment);
    ribbonsProg = makeProgram (shaders::quadVertex, shaders::ribbonsFragment);
    beamsProg = makeProgram (shaders::quadVertex, shaders::beamsFragment);
    logoTexture.loadImage (logoImage);
    bounceLogoTexture.loadImage (bounceLogoImage);
    glTextVersion = -1;
    swapIntervalSet = -1;

    const float quad[] = { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
    glGenBuffers (1, &quadBuffer);
    glBindBuffer (GL_ARRAY_BUFFER, quadBuffer);
    glBufferData (GL_ARRAY_BUFFER, sizeof (quad), quad, GL_STATIC_DRAW);
    glGenBuffers (1, &particleBuffer);
    glGenBuffers (1, &lineBuffer);
    fboW = fboH = 0;
}

void VisualView::openGLContextClosing()
{
    if (frameSink != nullptr)
        frameSinkStatus().store (3); // en pause tant qu'aucune vue ne reprend l'envoi (mode SCENE...)
    frameSink.reset(); // la sortie vidéo dépend de ce contexte OpenGL
    frameSinkFailed = false;
    feedbackProg.reset();
    postProg.reset();
    tunnelProg.reset();
    kaleidoProg.reset();
    ringsProg.reset();
    particleProg.reset();
    lineProg.reset();
    skyProg.reset();
    lasersProg.reset();
    glitchProg.reset();
    imageProg.reset();
    overlayProg.reset();
    fractalProg.reset();
    bounceProg.reset();
    transitionProg.reset();
    ribbonsProg.reset();
    beamsProg.reset();
    transFbo.release();
    messageTexture.release();
    hasMessageTexture = false;
    glMessageVersion = -1;
    lastSceneShown = -1;
    gpuImages.clear();
    seenImageVersion = -1;
    logoTexture.release();
    bounceLogoTexture.release();
    for (auto& t : textTextures)
        t.release();
    exportFbo.release();
    for (auto& f : fbo)
        f.release();
    if (quadBuffer != 0)
        glDeleteBuffers (1, &quadBuffer);
    if (particleBuffer != 0)
        glDeleteBuffers (1, &particleBuffer);
    if (lineBuffer != 0)
        glDeleteBuffers (1, &lineBuffer);
    if (vao != 0)
        glDeleteVertexArrays (1, &vao);
    quadBuffer = particleBuffer = lineBuffer = vao = 0;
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

/** LASERS : choisit la figure. Elle change à chaque phrase de 16 temps (en fondu d'un demi-temps),
    et tout de suite au drop, avec l'autre couleur de la palette. Pendant un break (plus de kick),
    seulement les figures douces : nappe, tunnel, éventail lent. */
void VisualView::updateLasers (double now)
{
    const bool calm = lastKickTime <= 0.0 || now - lastKickTime > 1.6;
    const auto phrase = (long long) std::floor (drive.beats / 16.0);
    // FIGURE choisie (panneau du texte, mémorisée dans les looks) : elle reste ; le drop change seulement la couleur
    if (const int fig = juce::roundToInt (param ("laserfig")); fig >= 1 && fig <= 5)
    {
        laserPattern = fig - 1;
        if (dropCount != laserDropsSeen)
        {
            laserDropsSeen = dropCount;
            laserAlt = 1.0f - laserAlt;
        }
        laserPhrase = phrase;
        return;
    }
    if (dropCount != laserDropsSeen)
    {
        laserDropsSeen = dropCount;
        laserPattern = laserPattern == 0 ? 1 : 0;
        laserAlt = 1.0f - laserAlt;
        // la figure du drop tient toute la phrase, même si le kick arrive juste avant la barre de phrase
        laserPhrase = (long long) std::floor ((drive.beats + 1.0) / 16.0);
        return;
    }
    if (laserPhrase < 0) // première image : on commence par l'éventail
        laserPhrase = phrase;
    if (phrase == laserPhrase || phrase + 1 == laserPhrase) // (2e cas : juste avant la phrase réservée par un drop)
        return;
    laserPhrase = phrase;
    static const int busy[] = { 0, 1, 2, 4, 0, 3, 1, 2 };
    static const int quiet[] = { 3, 4, 0 };
    const int before = laserPattern;
    for (int tries = 0; tries < 3 && laserPattern == before; ++tries)
    {
        ++laserStep;
        laserPattern = calm ? quiet[laserStep % 3] : busy[laserStep % 8];
    }
    if (laserStep % 2 == 0)
        laserAlt = 1.0f - laserAlt; // la couleur qui mène change toutes les deux phrases
}

void VisualView::updateDrive (double now, float dt)
{
    auto& f = processor.features;
    const bool safe = param ("safe") > 0.5f;

    dropThisFrame = false;
    // Appli autonome : les kicks à montrer, avec AVANCE IMAGE (RÉGLAGES > SON) ; plug-in : les kicks reconnus
    const auto kicks = processor.imageKicks();
    drive.newKicks = (int) juce::jmin (4u, kicks - drive.seenKicks);
    drive.seenKicks = kicks;
    if (drive.newKicks > 0)
    {
        // Un « drop » : le kick revient après au moins 1,5 s de silence du kick. Pas dans l'appli
        // autonome : ses drops viennent de la page DROPS (un seul drop pour les visuels et les lumières).
        if (! processor.isLive() && now - lastKickTime > 1.5 && lastKickTime > 0.0)
        {
            ++dropCount;
            drive.dropFx = 1.0f; // transition de drop (zoom, onde de choc)
            dropThisFrame = true;
        }
        lastKickTime = now;
        const float s = processor.imageKickStrength();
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
    // Drop cue de l'appli : transition de drop, AUTO / image / forme « au drop » ; avec ECLAIR + RAFALE,
    // éclair plein (le kick du drop a déjà compté pour FLASH SAFE)
    if (const int drops = processor.dropCount.load(); drops != seenDropCues)
    {
        if (seenDropCues >= 0)
        {
            if (processor.isLive())
                ++dropCount;
            drive.dropFx = 1.0f;
            dropThisFrame = true;
            // Drop à la main, sans kick : il compte comme un éclair (et respecte FLASH SAFE)
            const bool onKick = now - lastKickTime <= 0.05;
            if (processor.dropFlashNow.load() && (onKick || ! safe || now - drive.lastFlash >= 0.34))
            {
                drive.flash = juce::jmax (drive.flash, safe ? 0.6f : 1.0f);
                if (! onKick)
                    drive.lastFlash = now;
            }
        }
        seenDropCues = drops;
    }
    const auto hats = f.hatCount.load (std::memory_order_acquire);
    drive.newHats = (int) juce::jmin (4u, hats - drive.seenHats);
    drive.seenHats = hats;
    if (drive.newHats > 0)
        drive.hat = juce::jmax (drive.hat, 0.6f + 0.4f * f.hatStrength.load());

    // Sans son (appli autonome, rien depuis 4 s) : plutôt qu'une image figée, les visuels respirent sur
    // l'horloge (un petit coup par temps, des charleys entre les temps, des basses qui pulsent), sans aucun
    // éclair. Les lumières DMX ne sont pas concernées : elles lisent le vrai son.
    float silentBands[numBands] {};
    const bool silent = processor.isLive() && processor.inputSilent();
    if (silent)
    {
        const double bpm = juce::jlimit (60.0, 200.0, processor.liveBpm.load());
        const double before = silentBeats;
        silentBeats += (double) dt * bpm / 60.0;
        if (std::floor (silentBeats) > std::floor (before))
        {
            drive.newKicks = 1;
            drive.kickStrength = 0.5f;
            drive.move = juce::jmax (drive.move, 0.6f);
        }
        else if (std::floor (silentBeats * 2.0) > std::floor (before * 2.0))
        {
            drive.newHats = 1;
            drive.hat = juce::jmax (drive.hat, 0.5f);
        }
        const float beat = (float) (silentBeats - std::floor (silentBeats));
        const float half = (float) (silentBeats * 2.0 - std::floor (silentBeats * 2.0));
        const float slow = 0.5f + 0.5f * (float) std::sin (silentBeats * juce::MathConstants<double>::pi / 8.0); // 4 mesures
        silentBands[0] = 0.15f + 0.45f * std::exp (-beat * 5.0f);
        silentBands[1] = 0.15f + 0.35f * std::exp (-beat * 3.0f);
        silentBands[2] = 0.25f + 0.15f * slow;
        silentBands[3] = 0.15f + 0.15f * slow;
        silentBands[4] = 0.08f + 0.25f * std::exp (-half * 7.0f);
    }
    else
        silentBeats = 0.0;

    drive.move *= std::exp (-dt / 0.12f);
    drive.flash *= std::exp (-dt / 0.09f);
    {
        // La transition de drop dure environ une mesure
        const double bpm = juce::jlimit (60.0, 220.0, processor.hostBpm.load());
        drive.dropFx *= std::exp (-dt / (float) (0.9 * 60.0 / bpm));
        dropFxLevel.store (drive.dropFx);
    }
    drive.hat *= std::exp (-dt / 0.07f);
    for (int b = 0; b < numBands; ++b)
    {
        const float target = silent ? silentBands[b] : f.bands[b].load (std::memory_order_relaxed);
        auto& v = drive.bands[(size_t) b];
        v += (target - v) * std::min (1.0f, dt / (target > v ? 0.04f : 0.25f));
    }

    if (processor.hostPlaying.load())
        drive.beats = processor.currentPpq() + (processor.isLive() ? processor.advanceBeats (processor.advanceImageMs.load()) : 0.0);
    else
    {
        freeBeats += dt * 2.0; // 120 BPM quand Ableton est à l'arrêt
        drive.beats = freeBeats;
    }
    drive.time = now;
}

void VisualView::updateMosaic (float speedParam)
{
    static constexpr float fixedGrid[] = { 2.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f };
    static constexpr float beatGrid[] = { 2.0f, 4.0f, 8.0f, 4.0f };
    const int gridParam = juce::jlimit (0, 5, juce::roundToInt (param ("mosgrid")));
    if (dropThisFrame)
    {
        mosaicStep = 0; // au drop : retour aux grandes vignettes
        lastMosaicBeat = drive.beats;
    }
    else if (drive.newKicks > 0 || drive.beats - lastMosaicBeat >= 4.0 || drive.beats < lastMosaicBeat)
    {
        // SPEED : toutes les 4 kicks (lent), toutes les 2, ou à chaque kick ; sans kick, une fois par mesure
        const int every = speedParam < 0.34f ? 4 : (speedParam < 0.67f ? 2 : 1);
        if (drive.newKicks > 0)
            ++kicksSinceMosaic;
        if (kicksSinceMosaic >= every || drive.beats - lastMosaicBeat >= 4.0 || drive.beats < lastMosaicBeat)
        {
            ++mosaicStep;
            kicksSinceMosaic = 0;
            lastMosaicBeat = drive.beats;
        }
    }
    if (drive.newKicks > 0)
        mosaicPop = std::fmod (mosaicPop + 1.0f, 997.0f); // autres vignettes allumées à chaque kick
    mosaicTiles = gridParam == 0 ? beatGrid[mosaicStep % 4] : fixedGrid[gridParam];
    mosaicTilesShown.store (mosaicTiles);
}

// Mipmaps : versions réduites précalculées par la carte graphique ; une photo affichée plus petite que sa taille
// (mosaïque, logo qui rebondit) reste lisse au lieu de scintiller et de crénelé
static void enableMipmaps (juce::OpenGLTexture& tex)
{
    using namespace juce::gl;
    if (glGenerateMipmap == nullptr)
        return;
    tex.bind();
    glGenerateMipmap (GL_TEXTURE_2D);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    tex.unbind();
}

VisualView::GpuImage* VisualView::textureFor (const std::shared_ptr<const PrismImage>& img)
{
    if (img == nullptr)
        return nullptr;
    auto& g = gpuImages[img->id];
    if (g.texture == nullptr)
    {
        g.texture = std::make_unique<juce::OpenGLTexture>();
        g.texture->loadImage (img->image);
        if (img->clip == nullptr)
            enableMipmaps (*g.texture); // photo : nette aussi en petit (vignettes MOSAIC, BOUNCE, KALEIDO)
        g.aspect = (float) img->image.getWidth() / (float) juce::jmax (1, img->image.getHeight());
        g.seenCut = clipCuts;
        g.seenRestart = clipRestarts;
    }
    g.lastUsedFrame = frameCounter;

    // Clip vidéo : la tête de lecture avance une fois par image rendue, même s'il est dessiné deux fois
    if (img->clip != nullptr && g.advancedFrame != frameCounter && img->clip->numFrames() > 1)
    {
        const auto& clip = *img->clip;
        const double duration = clip.duration();
        g.advancedFrame = frameCounter;
        if (g.seenRestart != clipRestarts)
        {
            g.pos = 0.0; // drop : le clip repart du début
            g.seenRestart = clipRestarts;
            g.seenCut = clipCuts;
        }
        else if (g.seenCut != clipCuts)
        {
            // Coupe : saut à l'un des 8 repères du clip, tiré au sort (le même à chaque export), jamais sur place
            g.seenCut = clipCuts;
            const auto h = (uint32_t) img->id.hashCode() * 2654435761u + (uint32_t) clipCuts * 40503u;
            int cue = (int) ((h >> 8) % 8u);
            if (std::abs (cue * duration / 8.0 - g.pos) < duration / 16.0)
                cue = (cue + 3) % 8;
            g.pos = cue * duration / 8.0;
        }
        else
            g.pos += clipStep;
        g.pos = std::fmod (g.pos, duration);
        if (g.pos < 0.0)
            g.pos += duration;
        const int frame = juce::jlimit (0, clip.numFrames() - 1, (int) (g.pos * clip.fps));
        if (frame != g.frame)
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            juce::Image image;
            if (g.prefetch != nullptr)
            {
                const juce::ScopedLock sl (g.prefetch->lock);
                if (g.prefetch->frame == frame)
                {
                    image = g.prefetch->image; // déjà prête
                    g.prefetch->image = {};
                    g.prefetch->frame = -1;
                }
            }
            if (! image.isValid())
                image = clip.decode (frame); // saut (coupe, drop) ou décodage d'avance pas fini : tout de suite
            if (image.isValid())
            {
                g.texture->loadImage (image);
                g.frame = frame;
            }
            clipDecodeMs.store (juce::Time::getMillisecondCounterHiRes() - t0);
            prefetchClipFrame (g, img);
        }
        clipFrameShown.store (g.frame);
    }
    return &g;
}

void VisualView::prefetchClipFrame (GpuImage& g, const std::shared_ptr<const PrismImage>& img)
{
    if (img == nullptr || img->clip == nullptr || img->clip->numFrames() < 2)
        return;
    if (g.prefetch == nullptr)
        g.prefetch = std::make_shared<GpuImage::Prefetch>();
    // L'image d'après dans le sens de lecture (BOUNCE et vitesses négatives : en arrière)
    const int n = img->clip->numFrames();
    const int next = ((g.frame + (clipStep < 0.0 ? -1 : 1)) % n + n) % n;
    auto pf = g.prefetch;
    {
        const juce::ScopedLock sl (pf->lock);
        if (pf->busy || pf->frame == next)
            return;
        pf->busy = true;
    }
    // Le travail garde le clip et la place du résultat en vie (shared_ptr) : rien ne pointe vers la vue
    clipDecoder.addJob ([pf, img, next]
    {
        auto image = img->clip->decode (next);
        const juce::ScopedLock sl (pf->lock);
        pf->image = image;
        pf->frame = image.isValid() ? next : -1;
        pf->busy = false;
    });
}

void VisualView::updateCamera()
{
    int serial = processor.cameraFrameSerial();
    cameraOn = param ("camera") > 0.5f && serial > 0;
    cameraShown.store (cameraOn);
    if (! cameraOn)
    {
        if (cameraImage.texture != nullptr && frameCounter - cameraImage.lastUsedFrame > 240)
            cameraImage.texture.reset(); // libère la carte graphique
        cameraSerialSeen = -1;
        return;
    }
    // CUT : image figée entre deux coupes (stop-motion au rythme) ; sinon chaque nouvelle image
    const bool frozen = juce::roundToInt (param ("clipcut")) > 0 && cameraImage.texture != nullptr && cameraCutSeen == clipCuts
                        && cameraSerialSeen > 0;
    if (frozen || serial == cameraSerialSeen)
        return;
    const auto img = processor.getCameraFrame (serial);
    if (! img.isValid())
        return;
    if (cameraImage.texture == nullptr)
        cameraImage.texture = std::make_unique<juce::OpenGLTexture>();
    cameraImage.texture->loadImage (img);
    cameraImage.aspect = (float) img.getWidth() / (float) juce::jmax (1, img.getHeight());
    cameraSerialSeen = serial;
    cameraCutSeen = clipCuts;
    cameraFramesShown.fetch_add (1);
}

VisualView::GpuImage* VisualView::sourceFor (int index)
{
    if (cameraOn && cameraImage.texture != nullptr)
    {
        cameraImage.lastUsedFrame = frameCounter;
        return &cameraImage;
    }
    if (index < 0 || index >= (int) glImages.size())
        return nullptr;
    return textureFor (glImages[(size_t) index]);
}

void VisualView::updateClips (double now, float dt)
{
    auto get = [this] (const char* id) { return param (id); };
    const double beatSeconds = 60.0 / juce::jlimit (60.0, 220.0, processor.hostBpm.load());
    // Break : plus de kick depuis 2 temps et demi (ou pas encore de kick)
    const bool inBreak = now - lastKickTime > 2.5 * beatSeconds;
    const float rise = juce::jlimit (0.0f, 1.0f, juce::jmax (drive.bands[high], drive.bands[air]));
    clipRise += (rise - clipRise) * std::min (1.0f, dt * 1.5f);
    float rate = 1.0f;
    switch (juce::roundToInt (get ("clipspeed")))
    {
        case 0: // TEMPO : vitesse normale qui pompe sur chaque kick ; au break, ralenti puis accélération avec la montée
        {
            const float target = inBreak ? 0.3f + 1.4f * clipRise : 1.0f;
            clipRate += (target - clipRate) * std::min (1.0f, dt * 2.5f);
            rate = clipRate + (inBreak ? 0.0f : 1.4f * drive.move);
            break;
        }
        case 2: rate = 0.5f; break;
        case 3: rate = 2.0f; break;
        case 4: rate = (((long long) std::floor (drive.beats / 4.0)) % 2 == 0) ? 1.0f : -1.0f; break; // BOUNCE : une mesure dans chaque sens
        default: break;
    }
    clipStep = (double) dt * rate;
    clipRateShown.store (rate);

    // Coupes : saut dans le clip sur chaque kick, chaque temps, chaque mesure ou toutes les 4 mesures
    const int cut = juce::roundToInt (get ("clipcut"));
    if (cut == 1 && drive.newKicks > 0)
        ++clipCuts;
    else if (cut >= 2)
    {
        static constexpr double every[] = { 1.0, 4.0, 16.0 };
        const auto block = (long long) std::floor (drive.beats / every[juce::jlimit (0, 2, cut - 2)]);
        if (block != lastCutBlock)
        {
            if (lastCutBlock != std::numeric_limits<long long>::min())
                ++clipCuts;
            lastCutBlock = block;
        }
    }
    clipCutsShown.store (clipCuts);

    // Drop : le clip repart du début, en négatif pendant un temps (clignotant en double croches sans FLASH SAFE,
    // un seul coup d'une croche, adouci, avec FLASH SAFE)
    if (dropThisFrame)
    {
        ++clipRestarts;
        dropBeat = drive.beats;
    }
    const double e = drive.beats - dropBeat;
    if (e >= 0.0 && e < 1.0)
        clipStrobe = get ("safe") > 0.5f ? (e < 0.5 ? 0.7f : 0.0f) : (std::fmod (e * 4.0, 1.0) < 0.5 ? 1.0f : 0.0f);
    else
        clipStrobe = 0.0f;
}

void VisualView::updateImageChoice (double now)
{
    juce::ignoreUnused (now);
    const int version = processor.imageVersion.load();
    if (version != seenImageVersion)
    {
        seenImageVersion = version;
        glImages = processor.getImages();
        previousImage = -1;
        imageTransition = 1.0f;
    }
    const int n = (int) glImages.size();
    if (n == 0)
    {
        shownImage.store (-1);
        return;
    }
    // Quelle image ? Toutes les N mesures, ou au drop
    static constexpr int bars[] = { 4, 8, 16 };
    const int mode = (int) param ("imgchange");
    long long block = mode < 3 ? (long long) std::floor (drive.beats / (4.0 * bars[juce::jlimit (0, 2, mode)])) : (long long) dropCount;
    // SOUS-DOSSIER du look : le diaporama ne tourne que sur ses images (TOUS, ou sous-dossier vide = tout le dossier)
    const int folder = juce::roundToInt (param ("imgfolder"));
    std::vector<int> pool;
    if (folder > 0)
        for (int i = 0; i < n; ++i)
            if (glImages[(size_t) i]->folder == folder)
                pool.push_back (i);
    const bool filtered = ! pool.empty();
    const int m = filtered ? (int) pool.size() : n;
    auto poolIndex = [&] (int k) { return filtered ? pool[(size_t) k] : k; };
    if (folder != seenImageFolder)
    {
        seenImageFolder = folder;
        pinnedImage = -1;
    }
    if (const int jump = isPreview ? -1 : processor.jumpToImage.exchange (-1); jump >= 0 && jump < n)
    {
        // clic sur une vignette : si elle est dans le sous-dossier, le diaporama repart d'elle ;
        // sinon on la montre quand même, jusqu'au prochain changement d'image
        const auto it = filtered ? std::find (pool.begin(), pool.end(), jump) : pool.end();
        const int pos = filtered ? (it != pool.end() ? (int) (it - pool.begin()) : -1) : jump;
        if (pos >= 0)
        {
            imageOffset = pos - (int) (((block % m) + m) % m);
            pinnedImage = -1;
        }
        else
        {
            pinnedImage = jump;
            pinnedBlock = block;
        }
    }
    if (pinnedImage >= 0 && (pinnedBlock != block || pinnedImage >= n))
        pinnedImage = -1;
    // Paramètre IMAGE : 1..64 impose une image (automation), AUTO suit le réglage CHANGE
    const int forced = juce::roundToInt (param ("image"));
    const int target = forced > 0 ? (forced - 1) % n
                     : pinnedImage >= 0 ? pinnedImage
                     : poolIndex ((int) ((((block + imageOffset) % m) + m) % m));
    if (block != lastImageBlock || target != imageIndex)
    {
        if (lastImageBlock >= 0 && target != imageIndex)
        {
            previousImage = imageIndex;
            imageTransition = 0.0f;
            ++changeCount;
        }
        lastImageBlock = block;
        imageIndex = target;
    }
    shownImage.store (imageIndex);

    // On libère les textures qui ne servent plus depuis un moment (mémoire de la carte graphique)
    for (auto it = gpuImages.begin(); it != gpuImages.end();)
        if (frameCounter - it->second.lastUsedFrame > 240)
            it = gpuImages.erase (it);
        else
            ++it;
}

// FRACTAL : formes de Julia choisies pour leur dessin autour du cycle visé (c, point du cycle, période,
// cadrage). Le point exact est recalculé (Newton) à chaque image, car c bouge un peu avec la musique.
const std::array<FractalPreset, numFractals>& fractalPresets()
{
    static const std::array<FractalPreset, numFractals> presets { {
        { { -0.162, 1.04 }, { -0.9445497426164104, 0.7017277232595139 }, 3, 3, 0.5 },   // dendrite (éclairs)
        { { -0.56, 0.64 }, { -1.0858605275147417, 0.2413372869283504 }, 3, 2, 0.5 },    // fleurs
        { { 0.4, 0.3 }, { -0.4711315964925462, -0.2834890775947347 }, 4, 2, 0.5 },      // spirales
        { { -0.123, 0.745 }, { -1.1154670724124376, 0.70779964586671 }, 4, 3, 0.5 },    // lapin de Douady
        { { -0.835, -0.2321 }, { -1.1509640077416037, -0.3327304209123592 }, 4, 2, 0.5 }, // hippocampes
        { { -0.56, 0.64 }, { -1.1906012960280297, 0.5543493076176476 }, 4, 2, 0.5 },    // étoiles
    } };
    return presets;
}

static bool findCycle (std::complex<double> c, std::complex<double> start, int period, std::array<std::complex<double>, 4>& orbit,
                std::complex<double>& lambda)
{
    auto z = start;
    for (int it = 0; it < 12; ++it)
    {
        auto w = z;
        std::complex<double> deriv { 1.0, 0.0 };
        for (int k = 0; k < period; ++k)
        {
            deriv *= 2.0 * w;
            w = w * w + c;
        }
        const auto g = w - z, gd = deriv - 1.0;
        if (std::abs (gd) < 1e-12)
            return false;
        z -= g / gd;
        if (! std::isfinite (z.real()) || ! std::isfinite (z.imag()) || std::abs (z - start) > 0.2)
            return false;
    }
    lambda = { 1.0, 0.0 };
    auto w = z;
    for (int k = 0; k < period; ++k)
    {
        orbit[(size_t) k] = w;
        lambda *= 2.0 * w;
        w = w * w + c;
    }
    return std::abs (w - z) < 1e-9 && std::abs (lambda) > 1.5;
}

void VisualView::updateFractal (float dt, float speed)
{
    auto& fs = fractalState;
    // Une nouvelle forme toutes les 16 mesures et à chaque drop
    const auto block = (long long) std::floor (drive.beats / 64.0) + dropCount;
    const int preset = (int) (((block % numFractals) + numFractals) % numFractals);
    const auto& pr = fractalPresets()[(size_t) preset];
    const bool changed = preset != fs.preset;
    // c respire : lentement sur les mesures, et avec les basses
    const double beatAngle = drive.beats * juce::MathConstants<double>::pi / 16.0;
    const auto wobble = std::complex<double> (0.0035 * std::sin (beatAngle), 0.0035 * std::cos (0.7 * beatAngle))
                        + 0.004 * (double) drive.bands[bass] * std::polar (1.0, 0.5 * beatAngle);
    std::array<std::complex<double>, 4> orbit {};
    std::complex<double> lambda;
    if (! findCycle (pr.c + wobble, pr.z0, pr.period, orbit, lambda) && ! findCycle (pr.c, pr.z0, pr.period, orbit, lambda))
        return; // ne devrait pas arriver : on garde l'image précédente
    double arg = std::arg (lambda);
    if (! changed) // angle continu (sinon la rotation sauterait d'un tour)
    {
        while (arg - fs.argLambda > juce::MathConstants<double>::pi) arg -= juce::MathConstants<double>::twoPi;
        while (arg - fs.argLambda < -juce::MathConstants<double>::pi) arg += juce::MathConstants<double>::twoPi;
    }
    fs.preset = preset;
    fs.period = pr.period;
    fs.orbit = orbit;
    fs.lambda = lambda;
    fs.argLambda = arg;
    // Vitesse du zoom (en facteurs e par seconde) : basses, kick, et une poussée au drop
    const double target = (0.22 + 0.45 * drive.bands[bass] + 0.55 * drive.move + 1.4 * drive.dropFx) * speed;
    fs.zoomSpeed += (target - fs.zoomSpeed) * std::min (1.0, (double) dt * 2.5);
    fs.phase += dt * fs.zoomSpeed / std::log (std::abs (lambda));
    fs.phase -= std::floor (fs.phase); // la boucle : l'image est la même un facteur lambda plus loin
    fs.cycle = std::fmod (fs.cycle + dt * 0.03 * speed + 0.02 * drive.newKicks, 1.0);
    fractalShown.store (preset);
    fractalDepth.store (fractalDepth.load() + dt * fs.zoomSpeed);
}

void VisualView::updateBounce (float dt, float aspect, float halfW, float halfH, float speed)
{
    auto& b = bounceState;
    // Vitesse calée sur le tempo (distance par temps), poussée par le kick ; la direction ne change qu'aux rebonds
    double dBeats = drive.beats - b.lastBeats;
    if (dBeats < 0.0 || dBeats > 1.0)
        dBeats = dt * 2.0;
    b.lastBeats = drive.beats;
    const float dist = (float) dBeats * 0.24f * speed * (1.0f + 1.4f * drive.move);
    const float len = std::sqrt (b.vx * b.vx + b.vy * b.vy);
    const float stepX = std::abs (b.vx / len * dist), stepY = std::abs (b.vy / len * dist);
    b.x += b.vx / len * dist;
    b.y += b.vy / len * dist;

    const float lx = juce::jmax (0.02f, aspect - halfW), ly = juce::jmax (0.02f, 1.0f - halfH);
    // Rebond en miroir (le dépassement repart dans l'autre sens) : la trajectoire reste exacte
    auto reflect = [] (float& pos, float& vel, float limit)
    {
        if ((pos > limit && vel > 0.0f) || (pos < -limit && vel < 0.0f))
        {
            const float wall = pos > 0.0f ? limit : -limit;
            pos = juce::jlimit (-limit, limit, 2.0f * wall - pos);
            vel = -vel;
            return true;
        }
        pos = juce::jlimit (-limit - 0.05f, limit + 0.05f, pos); // fenêtre redimensionnée : on revient dans l'écran
        return false;
    };
    const bool hitX = reflect (b.x, b.vx, lx), hitY = reflect (b.y, b.vy, ly);
    // Coin : l'autre bord est touché à la même image ou à moins d'un pas de là. La marge grandit avec le pas,
    // sinon, quand l'image saccade (gros pas par image), les deux bords tombent sur deux images et le coin est raté
    constexpr float near = 0.035f;
    const bool corner = (hitX && (hitY || std::abs (b.y) > ly - near - stepY)) || (hitY && std::abs (b.x) > lx - near - stepX);

    if ((hitX || hitY) && ! (corner && b.cornerAge < 0.4f)) // le 2e bord d'un coin ne compte pas pour un 2e rebond
    {
        bounceHits.fetch_add (1);
        b.previousColour = b.colour;
        b.colour = (b.colour + 1 + (int) (bounceRng.nextInt() % 4u)) % 6; // jamais deux fois la même couleur
        b.hitGlow = 1.0f;
        if (hitX) b.squashX = 1.0f;
        if (hitY) b.squashY = 1.0f;
        ++b.bouncesSinceCorner;
        if (corner)
        {
            cornerHits.fetch_add (1);
            b.cornerAge = 0.0f;
            b.cornerX = b.x > 0.0f ? aspect : -aspect;
            b.cornerY = b.y > 0.0f ? 1.0f : -1.0f;
            b.bouncesSinceCorner = 0;
            b.aiming = false;
            // Éclair du bonus (FLASH SAFE : au plus 3 par seconde, comme le kick)
            const bool safe = param ("safe") > 0.5f;
            if (! safe || drive.time - drive.lastFlash >= 0.34)
            {
                drive.flash = juce::jmax (drive.flash, safe ? 0.45f : 0.8f);
                drive.lastFlash = drive.time;
                flashCount.fetch_add (1);
            }
        }
        else if (b.aiming && hitX == b.aimAxisX)
        {
            b.aiming = false; // le coin visé est raté (taille changée en route) : on réessaie dès ce rebond
            b.aimCorner = true;
        }
        // Viser un coin : seulement au drop (sinon la trajectoire, qui passe par les coins, se répète)
        if (! corner && ! b.aiming && b.aimCorner)
        {
            // Après un rebond sur l'axe a, le prochain bord de a est à 2 La : on choisit la pente pour que
            // l'autre axe arrive pile sur un de ses bords à ce moment-là (après 0 à 4 rebonds sur lui)
            const bool axisX = hitX;
            const float la = axisX ? lx : ly, lb = axisX ? ly : lx;
            float& va = axisX ? b.vx : b.vy;
            float& vb = axisX ? b.vy : b.vx;
            const float pb = axisX ? b.y : b.x;
            const float s = vb >= 0.0f ? 1.0f : -1.0f;
            const float ratio0 = std::abs (vb) / std::abs (va);
            float best = -1.0f, bestScore = 1.0e9f;
            for (int m = 0; m < 5; ++m)
            {
                const float r = ((float) (2 * m + 1) * lb - s * pb) / (2.0f * la);
                const float score = std::abs (std::log (juce::jmax (1.0e-4f, r) / ratio0));
                if (r > 0.3f && r < 2.6f && score < bestScore)
                {
                    best = r;
                    bestScore = score;
                }
            }
            if (best > 0.0f)
            {
                vb = s * best * std::abs (va);
                b.aiming = true;
                b.aimAxisX = axisX;
            }
            b.aimCorner = false;
        }
        // Hors visée : la pente varie un peu à chaque rebond (et repart au hasard après un coin), sinon
        // l'objet refait toujours les mêmes lignes et laisse des zones de l'écran vides
        if (! b.aiming)
        {
            const float ratio = corner ? 0.45f + 1.05f * bounceRng.next01()
                                       : juce::jlimit (0.4f, 1.7f, std::abs (b.vy / b.vx) * std::exp (0.3f * bounceRng.nextBipolar()));
            b.vy = (b.vy >= 0.0f ? 1.0f : -1.0f) * ratio * std::abs (b.vx);
        }
    }
    if (dropThisFrame)
    {
        b.aimCorner = true; // au drop, la prochaine trajectoire vise un coin
        b.hitGlow = 1.0f;
        b.previousColour = b.colour;
        b.colour = (b.colour + 3) % 6;
    }
    b.squashX *= std::exp (-dt / 0.09f);
    b.squashY *= std::exp (-dt / 0.09f);
    b.hitGlow *= std::exp (-dt / 0.25f);
    b.cornerAge = juce::jmin (99.0f, b.cornerAge + dt);
    b.rainbow = juce::jlimit (0.0f, 1.0f, 1.0f - (b.cornerAge - 1.4f) / 0.8f);
    bounceColourShown.store (b.colour);
    bounceXShown.store (b.x);
    bounceYShown.store (b.y);
}

int VisualView::chooseScene()
{
    const int midi = isPreview ? -1 : processor.midiScene.load();
    if (midi >= 0 && midi < numScenes)
        return midi;
    const int scene = (int) param ("scene");
    if (scene < numScenes)
        return scene;
    static constexpr int bars[] = { 4, 8, 16, 32 };
    const int everyIndex = juce::jlimit (0, 4, (int) param ("autobars"));
    // ON DROP : nouvelle scène à chaque retour du kick après un break
    const auto block = everyIndex == 4 ? (long long) dropCount : (long long) std::floor (drive.beats / (4.0 * bars[everyIndex]));
    const int count = glImages.empty() ? numScenes - 1 : numScenes; // pas de scène IMAGE sans images
    const int pick = (int) (((block % count) + count) % count);
    return glImages.empty() && pick >= image ? pick + 1 : pick;
}

void VisualView::drawTitle (juce::OpenGLTexture& tex, float texAspect, bool background, const std::function<void (juce::OpenGLShaderProgram&)>& common)
{
    glitchProg->use();
    common (*glitchProg);
    glActiveTexture (GL_TEXTURE0);
    tex.bind();
    juce::OpenGLShaderProgram::Uniform (*glitchProg, "uLogo").set (0);
    juce::OpenGLShaderProgram::Uniform (*glitchProg, "uGlitch").set (glitchAmount);
    juce::OpenGLShaderProgram::Uniform (*glitchProg, "uSeed").set (glitchSeed);
    juce::OpenGLShaderProgram::Uniform (*glitchProg, "uLogoAspect").set (texAspect);
    juce::OpenGLShaderProgram::Uniform (*glitchProg, "uBg").set (background ? 1.0f : 0.0f);
    drawQuad (*glitchProg);
}

void VisualView::buildRetro (float dt, float aspect, float speed, const Palette& pal)
{
    // Champ d'étoiles : chaque étoile laisse une traînée entre sa position d'avant et la nouvelle
    if (stars.empty())
        for (int i = 0; i < 220; ++i)
            stars.push_back ({ retroRng.nextBipolar() * 1.6f, retroRng.nextBipolar() * 1.0f, 0.2f + 2.8f * retroRng.next01() });
    const float starSpeed = (0.35f + 0.9f * drive.bands[bass] + 2.4f * drive.move) * speed;
    std::vector<juce::Point<float>> seg (2);
    for (auto& st : stars)
    {
        const float f = 0.9f;
        seg[0] = { st.x * f / st.z * aspect * 0.6f, st.y * f / st.z };
        st.z -= dt * starSpeed;
        if (st.z < 0.12f || std::abs (seg[0].x) > aspect * 1.2f || std::abs (seg[0].y) > 1.2f)
        {
            st = { retroRng.nextBipolar() * 1.6f, retroRng.nextBipolar() * 1.0f, 2.6f + 0.4f * retroRng.next01() };
            continue;
        }
        seg[1] = { st.x * f / st.z * aspect * 0.6f, st.y * f / st.z };
        const float near = juce::jlimit (0.0f, 1.0f, 1.0f - st.z / 3.0f);
        addLine (seg, 0.0025f + 0.005f * near, pal.c3, 0.35f + 0.65f * near, false);
    }

    // Polyèdre en fil de fer (cube + octaèdre imbriqués) qui rebondit sur les bords, change de couleur à chaque rebond
    const float radius = 0.4f + 0.06f * drive.bands[bass] + 0.05f * drive.move;
    const float step = dt * speed * (1.0f + 1.5f * drive.move);
    shapeX += shapeVX * step;
    shapeY += shapeVY * step;
    auto bounce = [this] (float& pos, float& vel, float limit)
    {
        if (std::abs (pos) > limit)
        {
            pos = juce::jlimit (-limit, limit, pos);
            vel = -vel;
            ++shapeColour;
            ++bounces;
        }
    };
    bounce (shapeX, shapeVX, aspect - radius * 1.1f);
    bounce (shapeY, shapeVY, 1.0f - radius * 1.1f);
    if (drive.newKicks > 0)
        shapeSpin = std::max (shapeSpin, 2.5f * drive.kickStrength + 1.0f);
    shapeSpin *= std::exp (-dt * 3.0f);
    shapeRX += dt * (0.5f + shapeSpin) * speed;
    shapeRY += dt * (0.8f + 0.6f * drive.bands[mid] + shapeSpin) * speed;
    shapeRZ += dt * 0.25f * speed;

    static const float cube[8][3] = { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 }, { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } };
    static const int cubeEdges[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    static const float octa[6][3] = { { 1.7f, 0, 0 }, { -1.7f, 0, 0 }, { 0, 1.7f, 0 }, { 0, -1.7f, 0 }, { 0, 0, 1.7f }, { 0, 0, -1.7f } };
    static const int octaEdges[12][2] = { { 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 2, 4 }, { 2, 5 }, { 3, 4 }, { 3, 5 } };
    const float cx = std::cos (shapeRX), sx = std::sin (shapeRX), cy = std::cos (shapeRY), sy = std::sin (shapeRY), cz = std::cos (shapeRZ), sz = std::sin (shapeRZ);
    auto project = [&] (const float* v, float scale)
    {
        float x = v[0] * scale, y = v[1] * scale, z = v[2] * scale;
        float y1 = y * cx - z * sx, z1 = y * sx + z * cx;
        float x2 = x * cy + z1 * sy, z2 = -x * sy + z1 * cy;
        float x3 = x2 * cz - y1 * sz, y3 = x2 * sz + y1 * cz;
        const float persp = 3.5f / (3.5f + z2);
        return juce::Point<float> (shapeX + x3 * persp * radius * 0.62f, shapeY + y3 * persp * radius * 0.62f);
    };
    const juce::Colour cols[3] = { pal.c1, pal.c2, pal.c3 };
    const auto mainCol = cols[shapeColour % 3], second = cols[(shapeColour + 1) % 3];
    for (auto& e : cubeEdges)
    {
        seg[0] = project (cube[e[0]], 1.0f);
        seg[1] = project (cube[e[1]], 1.0f);
        addLine (seg, 0.02f, mainCol, 0.22f, false);   // halo
        addLine (seg, 0.0055f, mainCol.interpolatedWith (juce::Colours::white, 0.2f), 1.0f, false);
    }
    for (auto& e : octaEdges)
    {
        seg[0] = project (octa[e[0]], 1.0f);
        seg[1] = project (octa[e[1]], 1.0f);
        addLine (seg, 0.004f, second, 0.8f, false);
    }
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
    if (exporting)
    {
        renderExport();
        return;
    }

    // Synchro écran : seulement pour la vue principale (plein écran ou fenêtre). Toutes les vues OpenGL
    // de l'appli sont dessinées l'une après l'autre par le même fil : si l'aperçu attendait lui aussi le
    // rafraîchissement de l'écran, chacune de ses images retarderait le plein écran (moins de 60 i/s).
    if (const int wanted = isPreview ? 0 : 1; wanted != swapIntervalSet)
    {
        context.setSwapInterval (wanted);
        swapIntervalSet = wanted;
    }

    if (! isPreview)
    {
        // Moins de 4 ms entre deux images, 30 fois de suite : aucun écran ne va si vite (240 Hz au plus),
        // la synchro écran est ignorée. On attend alors pour rester à 60 images par seconde.
        const double startMs = juce::Time::getMillisecondCounterHiRes();
        if (lastRenderStartMs > 0.0)
        {
            const double interval = startMs - lastRenderStartMs;
            fastFrames = interval < 4.0 ? fastFrames + 1 : 0;
            noVsync = noVsync || fastFrames >= 30;
            if (noVsync && 1000.0 / 60.0 - interval > 1.0)
                juce::Thread::sleep ((int) (1000.0 / 60.0 - interval));
        }
        lastRenderStartMs = juce::Time::getMillisecondCounterHiRes();
    }

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastFrame > 0.0 ? (float) juce::jlimit (0.0, 0.1, now - lastFrame) : 1.0f / 60.0f;
    lastFrame = now;
    // Taille de l'écran en vrais pixels (à 125 % de mise à l'échelle Windows, 1536 x 864 « points » = 1920 x 1080)
    const float scale = (float) context.getRenderingScale();
    const int w = juce::jmax (16, juce::roundToInt (scale * (float) getWidth()));
    const int h = juce::jmax (16, juce::roundToInt (scale * (float) getHeight()));
    if (isPreview)
    {
        const int hover = processor.hoverLook.load();
        previewLookNow = hover > 0 ? hover : processor.nextLook();
        previewShown.store (previewLookNow);
    }
    // Plein écran : l'image peut être calculée plus petite puis agrandie (PC portable : 1920 x 1080 coûte
    // environ 5 fois plus cher que la vue dans la fenêtre)
    const float factor = mappingOutput && ! isPreview ? stageRenderFactor (w, h, lastRenderStartMs) : 1.0f;
    renderPercent.store (juce::roundToInt (factor * 100.0f));
    const int iw = factor < 0.999f ? juce::jmax (16, juce::roundToInt ((float) w * factor)) : w;
    const int ih = factor < 0.999f ? juce::jmax (16, juce::roundToInt ((float) h * factor)) : h;
    renderFrame (iw, ih, now, dt, nullptr, w, h);
    if (! isPreview) // l'aperçu n'est jamais envoyé en Spout
        updateFrameSink (w, h);
}

float VisualView::stageRenderFactor (int outW, int outH, double frameStartMs)
{
    switch (processor.stageQuality.load())
    {
        case 1: return 1.0f;
        case 2: return 0.75f;
        case 3: return 0.5f;
        default: break;
    }
    // AUTO
    static constexpr float levels[] = { 1.0f, 0.85f, 0.7f, 0.6f, 0.5f };
    constexpr int numLevels = (int) std::size (levels);
    if (autoLevel < 0) // reprend le cran trouvé à la dernière ouverture du plein écran
        autoLevel = juce::jlimit (0, numLevels - 1, processor.stageAutoLevel.load());
    if (autoWindowStart <= 0.0 || frameStartMs < autoWindowStart)
    {
        autoWindowStart = frameStartMs;
        autoWindowFrames = 0;
    }
    else
        ++autoWindowFrames;
    if (const double elapsed = frameStartMs - autoWindowStart; elapsed >= 1000.0)
    {
        const double fps = autoWindowFrames * 1000.0 / elapsed;
        autoWindowStart = frameStartMs;
        autoWindowFrames = 0;
        if (fps < 48.0)
        {
            autoGood = 0;
            if (autoProbe > 0) // on vient de monter d'un cran et ça rame : on redescend pour de bon
            {
                autoLevel = juce::jmin (numLevels - 1, autoLevel + 1);
                autoFloor = autoLevel;
                autoProbe = 0;
                autoSlow = 0;
            }
            else if (++autoSlow >= 2 && autoLevel < numLevels - 1)
            {
                ++autoLevel;
                autoSlow = 0;
            }
        }
        else
        {
            autoSlow = 0;
            autoProbe = juce::jmax (0, autoProbe - 1);
            if (fps >= 56.0 && ++autoGood >= 20 && autoLevel > autoFloor)
            {
                --autoLevel;
                autoGood = 0;
                autoProbe = 3;
            }
        }
        processor.stageAutoLevel.store (autoLevel);
    }
    float factor = levels[autoLevel];
    // Jamais plus que l'équivalent de 1920 x 1080 en AUTO (vidéoprojecteur 4K : l'image serait 4 fois plus chère)
    const double pixels = (double) outW * (double) outH;
    if (pixels * factor * factor > 1920.0 * 1080.0)
        factor = (float) std::sqrt (1920.0 * 1080.0 / pixels);
    return factor;
}

std::function<std::unique_ptr<FrameSink>()>& VisualView::frameSinkFactory()
{
    static std::function<std::unique_ptr<FrameSink>()> factory;
    return factory;
}

std::atomic<int>& VisualView::frameSinkStatus()
{
    static std::atomic<int> status { 0 };
    return status;
}

void VisualView::updateFrameSink (int w, int h)
{
    const bool wanted = processor.spoutOut.load() && frameSinkFactory() != nullptr;
    if (! wanted)
    {
        if (frameSink != nullptr || frameSinkFailed)
            frameSinkStatus().store (0);
        frameSink.reset();
        frameSinkFailed = false;
        return;
    }
    if (frameSink == nullptr && ! frameSinkFailed)
        frameSink = frameSinkFactory()();
    if (frameSink == nullptr || ! frameSink->send (w, h))
    {
        // Pas de nouvel essai à chaque image : il faudra recouper puis rallumer la sortie
        frameSink.reset();
        frameSinkFailed = true;
        frameSinkStatus().store (2);
        return;
    }
    frameSinkStatus().store (1);
}

void VisualView::startExport (ExportTarget target)
{
    // Appelé avant que le rendu ne démarre (la vue vient d'être créée pour l'export)
    exportTarget = std::move (target);
    exportFrame = 0;
    exportedFrames.store (0);
    exportDone = false;
    exportScenes.clear();
    exportScenes.reserve ((size_t) juce::jmax (0, exportTarget.totalFrames));
    // Les compteurs de kicks partent de l'état actuel du processeur (pas d'explosion à la 1re image)
    drive.seenKicks = processor.features.kickCount.load();
    drive.seenHats = processor.features.hatCount.load();
    exporting = true;
}

void VisualView::renderExport()
{
    const int W = exportTarget.width, H = exportTarget.height;
    if (! exportDone)
    {
        if (exportFbo.getWidth() != W || exportFbo.getHeight() != H)
        {
            exportFbo.initialise (context, W, H);
            exportPixels.malloc ((size_t) W * (size_t) H * 4);
        }
        // Autant d'images que possible en ~50 ms, puis on rafraîchit l'aperçu
        const double start = juce::Time::getMillisecondCounterHiRes();
        bool stopped = false;
        while (exportFrame < exportTarget.totalFrames && juce::Time::getMillisecondCounterHiRes() - start < 50.0)
        {
            if (! exportTarget.prepareFrame (exportFrame))
            {
                stopped = true;
                break;
            }
            refreshText();
            const double fps = (double) exportTarget.fps;
            renderFrame (W, H, (double) exportFrame / fps, (float) (1.0 / fps), &exportFbo);
            exportScenes.push_back (shownScene.load());
            exportFbo.makeCurrentRenderingTarget();
            glPixelStorei (GL_PACK_ALIGNMENT, 1);
            glReadPixels (0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, exportPixels.get());
            exportFbo.releaseAsRenderingTarget();
            if (! exportTarget.deliver (exportPixels.get(), exportFrame))
            {
                stopped = true;
                break;
            }
            exportedFrames.store (++exportFrame);
        }
        if (stopped || exportFrame >= exportTarget.totalFrames)
        {
            exportDone = true;
            const bool completed = ! stopped;
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VisualView> (this), completed]
                                             {
                                                 if (safe != nullptr && safe->exportTarget.finished)
                                                     safe->exportTarget.finished (completed);
                                             });
        }
    }

    // Aperçu : la dernière image, à sa taille dans la fenêtre (bandes noires autour)
    const float scale = (float) context.getRenderingScale();
    const int sw = juce::jmax (1, juce::roundToInt (scale * (float) getWidth())), sh = juce::jmax (1, juce::roundToInt (scale * (float) getHeight()));
    glViewport (0, 0, sw, sh);
    juce::OpenGLHelpers::clear (juce::Colours::black);
    if (exportFbo.getWidth() > 0)
    {
        const auto fit = juce::RectanglePlacement (juce::RectanglePlacement::centred)
                             .appliedTo (juce::Rectangle<float> ((float) W, (float) H), juce::Rectangle<float> ((float) sw, (float) sh))
                             .toNearestInt();
        glViewport (fit.getX(), sh - fit.getBottom(), fit.getWidth(), fit.getHeight());
        glDisable (GL_BLEND);
        feedbackProg->use();
        glActiveTexture (GL_TEXTURE0);
        glBindTexture (GL_TEXTURE_2D, exportFbo.getTextureID());
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uPrev").set (0);
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uFade").set (1.0f);
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uZoom").set (1.0f);
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uRot").set (0.0f);
        juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uRes").set ((float) W, (float) H);
        drawQuad (*feedbackProg);
    }
}

namespace
{
/** Homographie inverse (écran -> image) pour le mapping : coins en coordonnées GL (y vers le haut),
    dans l'ordre bas gauche, bas droite, haut droite, haut gauche. Matrice en colonnes (pour mat3). */
bool inverseMapping (const float (&x)[4], const float (&y)[4], float (&out)[9])
{
    // Carré unité -> quadrilatère (Heckbert)
    const double dx1 = x[1] - x[2], dx2 = x[3] - x[2], dx3 = x[0] - x[1] + x[2] - x[3];
    const double dy1 = y[1] - y[2], dy2 = y[3] - y[2], dy3 = y[0] - y[1] + y[2] - y[3];
    double g = 0.0, hh = 0.0;
    if (std::abs (dx3) > 1.0e-9 || std::abs (dy3) > 1.0e-9)
    {
        const double det = dx1 * dy2 - dx2 * dy1;
        if (std::abs (det) < 1.0e-12)
            return false;
        g = (dx3 * dy2 - dx2 * dy3) / det;
        hh = (dx1 * dy3 - dx3 * dy1) / det;
    }
    const double m[3][3] = { { x[1] - x[0] + g * x[1], x[3] - x[0] + hh * x[3], x[0] },
                             { y[1] - y[0] + g * y[1], y[3] - y[0] + hh * y[3], y[0] },
                             { g, hh, 1.0 } };
    // Inverse 3 x 3 (cofacteurs)
    const double c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2],
                 c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const double det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
    if (std::abs (det) < 1.0e-12)
        return false;
    const double inv[3][3] = { { c00 / det, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det },
                               { c01 / det, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det },
                               { c02 / det, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det } };
    for (int col = 0; col < 3; ++col)
        for (int row = 0; row < 3; ++row)
            out[col * 3 + row] = (float) inv[row][col];
    return true;
}
} // namespace

void VisualView::updateTransition (int scene, int look, int w, int h, float dt)
{
    // Temps écoulés depuis l'image d'avant (les fondus et les RUBANS sont calés sur le tempo)
    frameBeats = drive.beats - transLastBeats;
    if (frameBeats < 0.0 || frameBeats > 1.0)
        frameBeats = dt * 2.0;
    transLastBeats = drive.beats;

    const bool changed = lastSceneShown >= 0 && (scene != lastSceneShown || look != lastLookShown);
    lastSceneShown = scene;
    lastLookShown = look;
    if (changed)
    {
        const int mode = juce::jlimit (0, 5, juce::roundToInt (param ("transition")));
        // Au drop, la coupe reste nette : la transition de drop (onde de choc, éclair) fait le spectacle
        const bool onDrop = drive.dropFx > 0.85f;
        if (mode > 0 && ! onDrop && transitionProg != nullptr && feedbackProg != nullptr && fboW == w && fboH == h)
        {
            if (transFbo.getWidth() != w || transFbo.getHeight() != h)
                transFbo.initialise (context, w, h);
            // Copie de la dernière image (avant post-traitement)
            transFbo.makeCurrentRenderingTarget();
            glViewport (0, 0, w, h);
            glDisable (GL_BLEND);
            feedbackProg->use();
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, fbo[(size_t) (1 - current)].getTextureID());
            juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uPrev").set (0);
            juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uFade").set (1.0f);
            juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uZoom").set (1.0f);
            juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uRot").set (0.0f);
            juce::OpenGLShaderProgram::Uniform (*feedbackProg, "uRes").set ((float) w, (float) h);
            drawQuad (*feedbackProg);
            transFbo.releaseAsRenderingTarget();
            transMode = mode;
            transAmount = 1.0f;
            transBeats = mode == 2 ? 4.0f : (mode == 5 ? 0.5f : 1.0f); // FADE BAR : une mesure ; FLASH : un demi-temps
            transitionsStarted.fetch_add (1);
        }
        else
            transAmount = 0.0f;
    }
    else if (transAmount > 0.0f)
        transAmount = juce::jmax (0.0f, transAmount - (float) frameBeats / transBeats);
    transitionShown.store (transAmount);
    transitionModeShown.store (transAmount > 0.0f ? transMode : 0);
}

void VisualView::drawTransition (int w, int h)
{
    if (transAmount <= 0.0f || transitionProg == nullptr || transFbo.getWidth() != w || transFbo.getHeight() != h)
        return;
    glEnable (GL_BLEND);
    glBlendEquation (GL_FUNC_ADD);
    glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    transitionProg->use();
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, transFbo.getTextureID());
    juce::OpenGLShaderProgram::Uniform (*transitionProg, "uOld").set (0);
    juce::OpenGLShaderProgram::Uniform (*transitionProg, "uRes").set ((float) w, (float) h);
    juce::OpenGLShaderProgram::Uniform (*transitionProg, "uAmount").set (transAmount);
    juce::OpenGLShaderProgram::Uniform (*transitionProg, "uMode").set ((float) transMode);
    juce::OpenGLShaderProgram::Uniform (*transitionProg, "uSafe").set (param ("safe") > 0.5f ? 1.0f : 0.0f);
    drawQuad (*transitionProg);
}

void VisualView::renderFrame (int w, int h, double now, float dt, juce::OpenGLFrameBuffer* target, int outW, int outH)
{
    // Taille du dernier passage : celle de l'écran (vers l'écran), sinon celle du calcul
    const int ow = target == nullptr && outW > 0 ? outW : w;
    const int oh = target == nullptr && outH > 0 ? outH : h;
    ++frameCounter;
    updateDrive (now, dt);
    updateImageChoice (now);
    updateClips (now, dt);
    updateCamera();
    imageTransition = juce::jmin (1.0f, imageTransition + dt / 0.45f);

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

    // Nouveau texte libre : envoyé à la carte graphique
    {
        const juce::ScopedLock sl (textLock);
        if (pendingTextVersion != glTextVersion)
        {
            glTextVersion = pendingTextVersion;
            numTexts = juce::jmin ((int) pendingTexts.size(), (int) textTextures.size());
            for (int i = 0; i < (int) textTextures.size(); ++i)
                if (i < numTexts)
                {
                    textTextures[(size_t) i].loadImage (pendingTexts[(size_t) i]);
                    textAspects[(size_t) i] = (float) pendingTexts[(size_t) i].getWidth() / (float) pendingTexts[(size_t) i].getHeight();
                    textCrops[(size_t) i] = opaqueBounds (pendingTexts[(size_t) i]);
                }
                else
                    textTextures[(size_t) i].release();
        }
    }

    auto get = [this] (const char* id) { return param (id); };
    // TEXT LINE : quel texte (les numéros au-delà du nombre de textes reprennent au début)
    const int textIndex = numTexts > 0 ? juce::roundToInt (get ("textline")) % numTexts : 0;
    const bool hasText = numTexts > 0;
    const int scene = chooseScene();
    shownScene.store (scene);
    updateTransition (scene, isPreview ? previewLookNow : processor.activeLook(), w, h, dt);
    const float speed = 0.25f + 1.5f * get ("speed");
    const float trails = get ("trails");
    const float gain = 0.35f + 0.9f * get ("intensity");
    const int paletteIndex = (int) get ("palette");
    rainbowHue = std::fmod (rainbowHue + dt * (0.04f + 0.05f * drive.move) * speed, 1.0f);
    const auto pal = palette (paletteIndex, rainbowHue);
    const float aspect = (float) w / (float) h;
    const auto& b = drive.bands;

    // Animation commune
    // Tunnel : la vitesse suit les graves et le kick, mais lissée (sinon le couloir tremble à chaque coup)
    tunnelSpeed += ((0.45f + 1.3f * b[bass] + 1.0f * drive.move) - tunnelSpeed) * std::min (1.0f, dt * 2.5f);
    travel += dt * tunnelSpeed * speed;
    twist = 0.06f * (float) std::sin (drive.beats * juce::MathConstants<double>::pi / 8.0) + 0.02f * (float) drive.time * speed;
    if (drive.newKicks > 0)
        ringPhase = 0.45f;
    ringPhase = juce::jmin (40.0f, ringPhase * std::exp (dt * 3.2f * speed));
    hue += dt * 0.03f * speed + 0.015f * (float) drive.newKicks;
    kRot += dt * (0.06f + 0.3f * b[mid]) * speed;
    kZoom = 1.0f + 0.12f * (float) std::sin (drive.beats * juce::MathConstants<double>::pi / 8.0);
    segments = 6.0f + 2.0f * (float) (((long long) std::floor (drive.beats / 16.0)) % 4);
    // Kaléidoscope : alterne lentement (16 mesures) entre une version chargée et une version épurée
    kDetail = 0.5f + 0.5f * (float) std::cos (drive.beats * juce::MathConstants<double>::pi / 32.0);
    {
        const float wanted = kDetail > 0.66f ? 8.0f : (kDetail > 0.33f ? 6.0f : 4.0f);
        // nombre de miroirs changé sur un kick (ou après 2 s sans kick) : le saut passe inaperçu
        if (wanted != kSegments && (drive.newKicks > 0 || now - lastSegmentChange > 2.0))
        {
            kSegments = wanted;
            lastSegmentChange = now;
        }
        if (drive.newKicks > 0)
            lastSegmentChange = now;
    }
    updateMosaic (get ("speed"));
    field.update (dt, drive, aspect, speed, rng);
    spectrumFrac = spectrum.update (processor, dt, speed); // SPEED règle le défilement du terrain
    scopeSpin += dt * (0.05f + 0.25f * b[mid]) * speed;
    if (scene == lasers)
        updateLasers (now);
    laserCalm += (((now - lastKickTime > 1.6 || lastKickTime <= 0.0) ? 1.0f : 0.0f) - laserCalm) * std::min (1.0f, dt * 1.5f);
    glitchAmount = juce::jmax (glitchAmount * std::exp (-dt / 0.15f), drive.move * 0.9f, b[high] * 0.25f, 0.05f);
    if (drive.newKicks > 0 || rng.chance (glitchAmount * 0.6f))
        glitchSeed = rng.next01() * 100.0f;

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
            case tunnel: fade = 0.6f * trails; zoom = 1.012f; break;
            case particles: fade = 0.55f + 0.38f * trails; zoom = 1.004f; break;
            case kaleido: fade = 0.6f * trails; zoom = 1.01f + 0.03f * drive.move; rot = 0.003f; break;
            case scope: fade = 0.45f + 0.45f * trails; zoom = 1.006f + 0.02f * drive.move; rot = 0.002f; break;
            case terrain: fade = 0.3f * trails; zoom = 1.0f; break;
            case lasers: fade = 0.25f * trails; zoom = 1.0f; break; // peu de traînées : un faisceau reste net
            case image:
                if (cameraOn || isClip (imageIndex)) // clip ou caméra : traînées psychédéliques (TRAILS), légère dérive tournante
                {
                    fade = 0.7f * trails;
                    zoom = 1.0f + 0.012f * trails + 0.012f * drive.move;
                    rot = 0.003f * trails;
                }
                else
                {
                    fade = 0.3f * trails;
                    zoom = 1.0f + 0.01f * drive.move;
                }
                break;
            case retro: fade = 0.72f + 0.24f * trails; zoom = 1.0f; break;  // échos des traits, façon vieil écran
            case bounce: fade = 0.88f * trails; zoom = 1.0f; break; // échos du logo derrière lui
            case fractal: fade = 0.45f * trails; zoom = 1.0f + 0.004f + 0.01f * drive.move; break; // traînées dans le sens du zoom
            case ribbons: fade = 0.55f * trails; zoom = 1.0f + 0.003f * drive.move; break;     // les rubans laissent un sillage
            case beams: fade = 0.3f * trails; zoom = 1.0f; break;
            default: fade = 0.35f * trails; zoom = 1.0f + 0.01f * drive.move; break;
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
        f1 (*kaleidoProg, "uSegments", kSegments);
        f1 (*kaleidoProg, "uDetail", kDetail);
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
    else if (scene == scope)
    {
        glBlendEquation (GL_FUNC_ADD);
        buildScope (aspect, pal);
        drawLines (aspect, gain);
    }
    else if (scene == terrain && skyProg != nullptr)
    {
        glBlendEquation (GL_MAX);
        skyProg->use();
        common (*skyProg);
        f1 (*skyProg, "uHorizon", 0.3f);
        drawQuad (*skyProg);
        glBlendEquation (GL_FUNC_ADD);
        drawTerrain (aspect, gain, pal);
    }
    else if (scene == lasers && lasersProg != nullptr)
    {
        glBlendEquation (GL_MAX);
        lasersProg->use();
        common (*lasersProg);
        // Mouvements calés sur le tempo : SPEED choisit demi-vitesse, normal ou double ; un break ralentit encore
        const float rate = get ("speed") < 0.34f ? 0.5f : (get ("speed") < 0.67f ? 1.0f : 2.0f);
        f1 (*lasersProg, "uBeat", (float) std::fmod (drive.beats * rate, 1024.0));
        // Les figures changent à la phrase (16 temps) : extinction d'un demi-temps de part et d'autre
        const float inPhrase = (float) std::fmod (juce::jmax (0.0, drive.beats), 16.0);
        // (figure choisie : pas d'extinction, elle ne change pas)
        const float env = juce::roundToInt (param ("laserfig")) >= 1
                              ? 1.0f
                              : juce::jlimit (0.0f, 1.0f, inPhrase / 0.5f) * juce::jlimit (0.0f, 1.0f, (16.0f - inPhrase) / 0.5f);
        f1 (*lasersProg, "uPattern", (float) laserPattern);
        f1 (*lasersProg, "uEnv", juce::jmax (env, drive.dropFx));
        f1 (*lasersProg, "uCalm", laserCalm);
        f1 (*lasersProg, "uDrop", drive.dropFx);
        f1 (*lasersProg, "uPhrase", inPhrase);
        f1 (*lasersProg, "uAlt", laserAlt);
        drawQuad (*lasersProg);
    }
    else if (scene == glitch && glitchProg != nullptr)
    {
        glBlendEquation (GL_MAX);
        drawTitle (logoTexture, (float) logoImage.getWidth() / (float) logoImage.getHeight(), true, common);
    }
    else if (scene == text && glitchProg != nullptr)
    {
        glBlendEquation (GL_MAX);
        if (hasText)
            drawTitle (textTextures[(size_t) textIndex], textAspects[(size_t) textIndex], true, common);
        else
            drawTitle (logoTexture, (float) logoImage.getWidth() / (float) logoImage.getHeight(), true, common);
    }
    else if (scene == fractal && fractalProg != nullptr)
    {
        updateFractal (dt, speed);
        const auto& fs = fractalState;
        const double logLam = std::log (std::abs (fs.lambda));
        // écran -> coordonnées linéarisées : s . lambda^-phase (zoom + rotation), petit coup de zoom au kick
        const auto scale = fractalPresets()[(size_t) fs.preset].view * std::exp (-0.07 * drive.move)
                           * std::exp (std::complex<double> (-fs.phase * logLam, -fs.phase * fs.argLambda));
        auto c2 = [&] (const char* name, std::complex<double> v)
        { juce::OpenGLShaderProgram::Uniform (*fractalProg, name).set ((float) v.real(), (float) v.imag()); };
        glBlendEquation (GL_MAX);
        fractalProg->use();
        common (*fractalProg);
        const char* names[] = { "uO0", "uO1", "uO2", "uO3" };
        for (int k = 0; k < 4; ++k)
            c2 (names[k], fs.orbit[(size_t) juce::jmin (k, fs.period - 1)]);
        f1 (*fractalProg, "uPeriod", (float) fs.period);
        f1 (*fractalProg, "uLogLam", (float) logLam);
        f1 (*fractalProg, "uArgLam", (float) fs.argLambda);
        c2 ("uScale", scale);
        f1 (*fractalProg, "uShift", (float) (fs.period * fs.phase));
        f1 (*fractalProg, "uCycle", (float) fs.cycle);
        f1 (*fractalProg, "uFold", (float) fractalPresets()[(size_t) fs.preset].fold);
        drawQuad (*fractalProg);
    }
    else if (scene == bounce && bounceProg != nullptr)
    {
        // Source : LOGO (le logo maison), TEXT (le texte en cours, sinon le logo) ou IMAGE (image, clip ou caméra, sinon le logo)
        const int src = juce::roundToInt (get ("bouncesrc"));
        juce::OpenGLTexture* tex = &bounceLogoTexture;
        GpuImage* img = nullptr;
        auto crop = bounceLogoCrop;
        float texAsp = (float) bounceLogoImage.getWidth() / (float) bounceLogoImage.getHeight();
        float baseHalf = 0.2f;
        if (src == 1 && hasText)
        {
            tex = &textTextures[(size_t) textIndex];
            crop = textCrops[(size_t) textIndex];
            texAsp = textAspects[(size_t) textIndex];
            baseHalf = 0.13f;
        }
        else if (src == 2)
            if ((img = sourceFor (glImages.empty() ? -1 : juce::jlimit (0, (int) glImages.size() - 1, imageIndex))) != nullptr)
            {
                crop = { 0.0f, 0.0f, 1.0f, 1.0f };
                texAsp = img->aspect;
                baseHalf = 0.3f;
            }
        const float contentAsp = texAsp * crop.getWidth() / juce::jmax (0.01f, crop.getHeight());
        float halfH = baseHalf, halfW = baseHalf * contentAsp;
        if (halfW > 0.42f * aspect) // texte long : il garde de la place pour voyager
        {
            halfW = 0.42f * aspect;
            halfH = halfW / contentAsp;
        }
        updateBounce (dt, aspect, halfW, halfH, speed);
        const auto& bs = bounceState;
        const juce::Colour cols[6] = { pal.c1, pal.c2, pal.c3, pal.c1.interpolatedWith (pal.c2, 0.5f),
                                       pal.c2.interpolatedWith (pal.c3, 0.5f), pal.c3.interpolatedWith (pal.c1, 0.5f) };
        // Kick : le logo grossit un peu ; rebond : écrasé contre le bord
        const float pulse = 1.0f + 0.1f * drive.move;
        const float sx = pulse * (1.0f - 0.16f * bs.squashX + 0.07f * bs.squashY);
        const float sy = pulse * (1.0f - 0.16f * bs.squashY + 0.07f * bs.squashX);
        glBlendEquation (GL_MAX);
        bounceProg->use();
        common (*bounceProg);
        glActiveTexture (GL_TEXTURE0);
        if (img != nullptr) img->texture->bind(); else tex->bind();
        juce::OpenGLShaderProgram::Uniform (*bounceProg, "uImg").set (0);
        juce::OpenGLShaderProgram::Uniform (*bounceProg, "uPos").set (bs.x, bs.y);
        juce::OpenGLShaderProgram::Uniform (*bounceProg, "uHalf").set (halfW * sx, halfH * sy);
        juce::OpenGLShaderProgram::Uniform (*bounceProg, "uCrop").set (crop.getX(), crop.getY(), crop.getRight(), crop.getBottom());
        c3 (*bounceProg, "uColour", cols[bs.colour % 6]);
        f1 (*bounceProg, "uMode", img != nullptr ? 1.0f : 0.0f);
        f1 (*bounceProg, "uTintAmt", 0.2f + 0.8f * get ("tint"));
        f1 (*bounceProg, "uRainbow", bs.rainbow);
        juce::OpenGLShaderProgram::Uniform (*bounceProg, "uCorner").set (bs.cornerX, bs.cornerY);
        f1 (*bounceProg, "uCornerAge", bs.cornerAge);
        f1 (*bounceProg, "uHitGlow", bs.hitGlow);
        drawQuad (*bounceProg);
    }
    else if (scene == ribbons && ribbonsProg != nullptr)
    {
        // RUBANS : la phase avance au tempo (plus vite avec la basse), le kick fait onduler plus fort
        ribbonPhase = std::fmod (ribbonPhase + (frameBeats * 0.85 + dt * 0.12) * speed * (0.7 + 0.6 * b[bass]), 10000.0);
        ribbonSwing += (drive.move - ribbonSwing) * std::min (1.0f, dt * 6.0f);
        glBlendEquation (GL_MAX);
        ribbonsProg->use();
        common (*ribbonsProg);
        f1 (*ribbonsProg, "uPhase", (float) ribbonPhase);
        f1 (*ribbonsProg, "uSwing", ribbonSwing);
        f1 (*ribbonsProg, "uCount", drive.dropFx > 0.3f ? 7.0f : 5.0f);
        f1 (*ribbonsProg, "uDrop", drive.dropFx);
        drawQuad (*ribbonsProg);
    }
    else if (scene == beams && beamsProg != nullptr)
    {
        // FAISCEAUX : les vraies lumières (Prism Live, page Lumières), sinon 6 faisceaux qui bougent au tempo
        std::array<PrismAudioProcessor::Beam, PrismAudioProcessor::maxBeams> list {};
        int n = isPreview ? 0 : processor.getBeams (list);
        beamsFromLights.store (n > 0);
        if (n == 0)
        {
            n = 6;
            const double turn = drive.beats / 8.0 * juce::MathConstants<double>::twoPi; // un huit toutes les 2 mesures
            const float amp = 0.5f - 0.3f * laserCalm;
            for (int i = 0; i < n; ++i)
            {
                auto& bm = list[(size_t) i];
                const float side = (i % 2 == 0) ? 1.0f : -1.0f;
                bm.x = ((float) i + 0.5f) / (float) n;
                bm.angle = amp * (float) std::sin (turn * (laserCalm > 0.5f ? 0.25 : 1.0) + i * 0.7) * side;
                bm.spread = 0.04f + 0.03f * drive.move;
                bm.level = juce::jlimit (0.0f, 1.0f, 0.35f + 0.65f * juce::jmax (drive.move, drive.dropFx));
                const auto c = (drive.dropFx > 0.3f) ? pal.c3 : (i % 2 == 0 ? pal.c1 : pal.c2);
                bm.argb = c.getARGB();
            }
        }
        beamsShown.store (n);
        glBlendEquation (GL_MAX);
        beamsProg->use();
        common (*beamsProg);
        float data[PrismAudioProcessor::maxBeams * 4] {}, cols[PrismAudioProcessor::maxBeams * 3] {};
        for (int i = 0; i < n; ++i)
        {
            const auto& bm = list[(size_t) i];
            data[i * 4 + 0] = bm.x;
            data[i * 4 + 1] = bm.angle;
            data[i * 4 + 2] = bm.spread;
            data[i * 4 + 3] = bm.level;
            const juce::Colour c (bm.argb);
            cols[i * 3 + 0] = c.getFloatRed();
            cols[i * 3 + 1] = c.getFloatGreen();
            cols[i * 3 + 2] = c.getFloatBlue();
        }
        {
            const juce::OpenGLShaderProgram::Uniform beamU (*beamsProg, "uBeam"), colU (*beamsProg, "uBeamCol");
            if (beamU.uniformID >= 0)
                glUniform4fv (beamU.uniformID, PrismAudioProcessor::maxBeams, data);
            if (colU.uniformID >= 0)
                glUniform3fv (colU.uniformID, PrismAudioProcessor::maxBeams, cols);
        }
        f1 (*beamsProg, "uBeamCount", (float) n);
        f1 (*beamsProg, "uHaze", 0.85f);
        drawQuad (*beamsProg);
    }
    else if (scene == retro)
    {
        glBlendEquation (GL_FUNC_ADD);
        buildRetro (dt, aspect, speed, pal);
        drawLines (aspect, gain);
    }
    else if (scene == image && imageProg != nullptr)
    {
        const int n = (int) glImages.size();
        auto* a = sourceFor (imageIndex);
        auto* prevTex = (! cameraOn && n > 0 && previousImage >= 0 && previousImage < n && imageTransition < 1.0f) ? textureFor (glImages[(size_t) previousImage]) : nullptr;
        const int fxParam = (int) get ("imgfx");
        // MIX (5) : un effet différent par image, MOSAIC compris ; MOSAIC (6) est l'effet n° 5 du shader
        const int fx = fxParam == 5 ? changeCount % 6 : (fxParam == 6 ? 5 : fxParam);
        const int fxB = fxParam == 5 ? (changeCount + 5) % 6 : fx;
        glBlendEquation (GL_MAX);
        imageProg->use();
        common (*imageProg);
        glActiveTexture (GL_TEXTURE0);
        if (a != nullptr) a->texture->bind(); else logoTexture.bind();      // sans image : le logo RΛVIE
        glActiveTexture (GL_TEXTURE1);
        if (prevTex != nullptr) prevTex->texture->bind(); else if (a != nullptr) a->texture->bind(); else logoTexture.bind();
        glActiveTexture (GL_TEXTURE0);
        const float logoAspect = (float) logoImage.getWidth() / (float) logoImage.getHeight();
        juce::OpenGLShaderProgram::Uniform (*imageProg, "uImgA").set (0);
        juce::OpenGLShaderProgram::Uniform (*imageProg, "uImgB").set (1);
        f1 (*imageProg, "uAspA", a != nullptr ? a->aspect : logoAspect);
        f1 (*imageProg, "uAspB", prevTex != nullptr ? prevTex->aspect : (a != nullptr ? a->aspect : logoAspect));
        f1 (*imageProg, "uMix", prevTex != nullptr ? imageTransition : 1.0f);
        f1 (*imageProg, "uFx", (float) fx);
        f1 (*imageProg, "uFxB", (float) fxB);
        f1 (*imageProg, "uFit", a != nullptr ? get ("imgfit") : 1.0f);
        f1 (*imageProg, "uTrans", prevTex != nullptr ? 1.0f - imageTransition : 0.0f);
        f1 (*imageProg, "uSeed", glitchSeed);
        f1 (*imageProg, "uSegments", segments);
        f1 (*imageProg, "uRot", kRot);
        f1 (*imageProg, "uTint", get ("tint"));
        f1 (*imageProg, "uSat", get ("csat") * 2.0f);
        f1 (*imageProg, "uContrast", 0.4f + 1.2f * get ("ccontrast"));
        f1 (*imageProg, "uColFx", (float) juce::roundToInt (get ("cfx")));
        f1 (*imageProg, "uBlur", get ("blur"));
        f1 (*imageProg, "uBlurMode", (float) juce::roundToInt (get ("blurmode")));
        // Négatif du drop : seulement sur les clips
        const float strobe = (cameraOn || isClip (imageIndex)) ? clipStrobe : 0.0f;
        f1 (*imageProg, "uStrobe", strobe);
        clipStrobeShown.store (strobe);
        {
            // MOSAIC : défilement d'une vignette toutes les 4 temps, quart de tour en début de mesure, vague à chaque temps
            const double rate = get ("speed") < 0.34f ? 0.5 : (get ("speed") < 0.67f ? 1.0 : 2.0);
            const double bars = drive.beats / 4.0;
            const double barFrac = bars - std::floor (bars);
            const double ease = juce::jlimit (0.0, 1.0, barFrac * 4.0);
            const double turn = std::floor (bars) + ease * ease * (3.0 - 2.0 * ease);
            f1 (*imageProg, "uTiles", mosaicTiles);
            f1 (*imageProg, "uTileMove", (float) juce::roundToInt (get ("mosmove")));
            f1 (*imageProg, "uTileMirror", get ("mosmirror"));
            f1 (*imageProg, "uTileScroll", (float) std::fmod (drive.beats * 0.25 * rate, 64.0));
            f1 (*imageProg, "uTileSpin", (float) std::fmod (turn * juce::MathConstants<double>::halfPi, juce::MathConstants<double>::twoPi));
            f1 (*imageProg, "uTileWave", (float) std::fmod (drive.beats * rate, 1.0));
            f1 (*imageProg, "uTilePop", mosaicPop);
        }
        drawQuad (*imageProg);
    }

    // Calque : l'image en cours (ou le logo) par-dessus les autres scènes
    if (get ("overlay") > 0.5f && scene != image && overlayProg != nullptr)
    {
        auto* a = sourceFor (glImages.empty() ? -1 : juce::jlimit (0, (int) glImages.size() - 1, imageIndex));
        // BOX : dans un carré au centre ; SCREEN : plein écran, s'ajoute à la scène ; MASK : la scène
        // n'apparaît qu'à travers les parties claires de l'image (le logo s'affiche toujours en BOX)
        const int blend = a != nullptr ? juce::roundToInt (get ("ovblend")) : 0;
        glEnable (GL_BLEND);
        glBlendEquation (GL_FUNC_ADD);
        if (blend == 1)
            glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_COLOR);
        else if (blend == 2)
            glBlendFunc (GL_ZERO, GL_SRC_COLOR);
        else
            glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        overlayProg->use();
        f1 (*overlayProg, "uMode", (float) blend);
        f1 (*overlayProg, "uPalTint", a != nullptr ? get ("tint") : 0.0f);
        f1 (*overlayProg, "uSat", a != nullptr ? get ("csat") * 2.0f : 1.0f); // COULEUR : pas sur le logo
        f1 (*overlayProg, "uContrast", a != nullptr ? 0.4f + 1.2f * get ("ccontrast") : 1.0f);
        f1 (*overlayProg, "uColFx", a != nullptr ? (float) juce::roundToInt (get ("cfx")) : 0.0f);
        c3 (*overlayProg, "uCol1", pal.c1);
        c3 (*overlayProg, "uCol2", pal.c2);
        glActiveTexture (GL_TEXTURE0);
        if (a != nullptr) a->texture->bind(); else logoTexture.bind();
        juce::OpenGLShaderProgram::Uniform (*overlayProg, "uImg").set (0);
        juce::OpenGLShaderProgram::Uniform (*overlayProg, "uRes").set ((float) w, (float) h);
        f1 (*overlayProg, "uAsp", a != nullptr ? a->aspect : (float) logoImage.getWidth() / (float) logoImage.getHeight());
        f1 (*overlayProg, "uSize", 0.12f + 0.85f * get ("ovsize"));
        f1 (*overlayProg, "uOpacity", get ("ovopacity"));
        f1 (*overlayProg, "uMove", drive.move);
        f1 (*overlayProg, "uFlash", drive.flash);
        f1 (*overlayProg, "uTint", a != nullptr ? 0.0f : 0.85f);
        c3 (*overlayProg, "uCol3", pal.c3.interpolatedWith (pal.c1, 0.35f));
        drawQuad (*overlayProg);
    }
    // Texte libre par-dessus les autres scènes (mêmes effets que le logo de GLITCH)
    if (get ("textover") > 0.5f && hasText && scene != text && glitchProg != nullptr)
    {
        glEnable (GL_BLEND);
        glBlendEquation (GL_FUNC_ADD);
        glBlendFunc (GL_ONE, GL_ONE);
        drawTitle (textTextures[(size_t) textIndex], textAspects[(size_t) textIndex], false, common);
    }
    // Transition : l'image d'avant s'efface par-dessus (fondu, volet, iris) ou éclair blanc
    drawTransition (w, h);
    // Message du téléphone : par-dessus tout, aux couleurs de la palette (effets du logo)
    {
        {
            const juce::ScopedLock sl (textLock);
            if (pendingMessageVersion != glMessageVersion)
            {
                glMessageVersion = pendingMessageVersion;
                hasMessageTexture = pendingMessageImage.isValid();
                if (hasMessageTexture)
                {
                    messageTexture.loadImage (pendingMessageImage);
                    messageAspect = (float) pendingMessageImage.getWidth() / (float) pendingMessageImage.getHeight();
                }
                else
                    messageTexture.release();
            }
        }
        const bool show = hasMessageTexture && processor.messageActive() && glitchProg != nullptr;
        messageShown.store (show);
        if (show)
        {
            glEnable (GL_BLEND);
            glBlendEquation (GL_MAX);
            glBlendFunc (GL_ONE, GL_ONE);
            drawTitle (messageTexture, messageAspect, false, common);
        }
    }
    glBlendEquation (GL_FUNC_ADD);
    glDisable (GL_BLEND);

    fbo[(size_t) current].releaseAsRenderingTarget();

    // 3. Post-traitement vers l'écran (ou vers l'image exportée)
    if (target != nullptr)
        target->makeCurrentRenderingTarget();
    glViewport (0, 0, ow, oh); // (image agrandie en douceur si elle a été calculée plus petite)
    postProg->use();
    glActiveTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, fbo[(size_t) current].getTextureID());
    juce::OpenGLShaderProgram::Uniform (*postProg, "uTex").set (0);
    juce::OpenGLShaderProgram::Uniform (*postProg, "uRes").set ((float) ow, (float) oh); // grain, lignes d'écran : à la taille de l'écran
    // LASERS : image « propre » (pas de franges de couleur ni de lignes d'écran sur des faisceaux d'un pixel,
    // pas d'arc-en-ciel MULTI en travers des faisceaux, flash du kick discret)
    const bool clean = scene == lasers;
    f1 (*postProg, "uAberr", clean ? 0.0f : 0.004f + 0.012f * drive.move);
    f1 (*postProg, "uClean", clean ? 1.0f : 0.0f);
    // BOUNCE : l'objet doit rester visible jusque dans les coins ; FAISCEAUX : les appareils du bord de scène aussi ;
    // message du téléphone : lisible jusqu'à la dernière lettre
    f1 (*postProg, "uVig", scene == bounce ? 0.2f : (scene == beams ? 0.4f : (messageShown.load() ? 0.5f : 1.0f)));
    f1 (*postProg, "uFlash", clean ? 0.35f * drive.flash : drive.flash);
    f1 (*postProg, "uTime", (float) std::fmod (drive.time, 1000.0));
    f1 (*postProg, "uRainbow", paletteIndex >= multiPalette && ! clean ? 1.0f : 0.0f);
    f1 (*postProg, "uHueShift", rainbowHue * juce::MathConstants<float>::twoPi);
    f1 (*postProg, "uHue", get ("hue") * juce::MathConstants<float>::twoPi);
    f1 (*postProg, "uFade", get ("fade"));
    f1 (*postProg, "uBandFx", get ("bands"));
    f1 (*postProg, "uLow", juce::jmax (drive.bands[0], drive.bands[1]));
    f1 (*postProg, "uMidE", drive.bands[2]);
    f1 (*postProg, "uHighE", juce::jmax (drive.bands[3], drive.bands[4]));
    f1 (*postProg, "uDropFx", drive.dropFx);
    f1 (*postProg, "uSafe", param ("safe") > 0.5f ? 1.0f : 0.0f);
    // Mapping vidéo : seulement sur l'écran du plein écran (pas l'aperçu ni l'export)
    {
        const bool mapOutput = mappingOutput && target == nullptr;
        const bool editing = mapOutput && processor.mapEditing.load();
        float inv[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        float cx[4], cy[4];
        for (int i = 0; i < 4; ++i)
        {
            cx[i] = processor.mapCorners[(size_t) i * 2].load();
            cy[i] = 1.0f - processor.mapCorners[(size_t) i * 2 + 1].load(); // y vers le haut (GL)
        }
        // Coins stockés : haut gauche, haut droite, bas droite, bas gauche -> bas gauche, bas droite, haut droite, haut gauche
        const float qx[4] = { cx[3], cx[2], cx[1], cx[0] }, qy[4] = { cy[3], cy[2], cy[1], cy[0] };
        const bool mapped = mapOutput && (editing || processor.mappingActive()) && inverseMapping (qx, qy, inv);
        f1 (*postProg, "uMap", mapped ? 1.0f : 0.0f);
        f1 (*postProg, "uMapEdit", editing ? 1.0f : 0.0f);
        juce::OpenGLShaderProgram::Uniform (*postProg, "uInvMap").setMatrix3 (inv, 1, GL_FALSE);
        const char* names[4] = { "uC0", "uC1", "uC2", "uC3" };
        for (int i = 0; i < 4; ++i)
            juce::OpenGLShaderProgram::Uniform (*postProg, names[i]).set (cx[i], cy[i]);
        f1 (*postProg, "uMapActive", (float) processor.mapSelected.load());
    }
    drawQuad (*postProg);

    // Capture (outil de test) : lecture de l'image finale
    {
        const juce::ScopedLock sl (captureLock);
        if (captureFile != juce::File())
        {
            juce::HeapBlock<uint8_t> pixels ((size_t) (ow * oh * 4));
            glReadPixels (0, 0, ow, oh, GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
            juce::Image img (juce::Image::RGB, ow, oh, false);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < oh; ++y)
                for (int x = 0; x < ow; ++x)
                {
                    const uint8_t* px = pixels.get() + ((oh - 1 - y) * ow + x) * 4;
                    bd.setPixelColour (x, y, juce::Colour (px[0], px[1], px[2]));
                }
            captureFile.deleteFile();
            juce::FileOutputStream os (captureFile);
            juce::PNGImageFormat().writeImageToStream (img, os);
            captureFile = juce::File();
        }
    }
    if (target != nullptr)
        target->releaseAsRenderingTarget();

    current = prev;
    framesRendered.fetch_add (1);
}
} // namespace prism
