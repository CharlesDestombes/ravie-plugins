#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/*
    Identité visuelle RΛVIE — style "industriel" :
    angles droits, gris métal, typo monospace en capitales, graduations,
    vis de panneau, une seule couleur forte (#9000FF).
*/
namespace ravie::ui
{
namespace colours
{
    inline const juce::Colour background { 0xff0b0b0c };
    inline const juce::Colour panel { 0xff151517 };
    inline const juce::Colour panelLight { 0xff1e1f22 };
    inline const juce::Colour outline { 0xff2a2b2f };
    inline const juce::Colour outlineStrong { 0xff41434a };
    inline const juce::Colour text { 0xffdadadd };
    inline const juce::Colour textDim { 0xff7c7f87 };
    inline const juce::Colour accent { 0xff9000ff };       // couleur principale
    inline const juce::Colour accentBright { 0xffb54dff };
    inline const juce::Colour accentDim { 0xff2c0a4d };
    inline const juce::Colour highlight { 0xffe8e8ea };    // blanc "acier"
} // namespace colours

/** "RΛVIE" encodé proprement (Λ = U+039B). */
inline juce::String brandName() { return juce::String (juce::CharPointer_UTF8 ("R\xce\x9bVIE")); }

/** Police intégrée facultative (Prism / Prism Live : JetBrains Mono). Vide : police monospace du système. */
inline juce::Typeface::Ptr& embeddedMonoTypeface (bool bold)
{
    static juce::Typeface::Ptr regular, boldFace;
    return bold ? boldFace : regular;
}

/** À appeler une fois (constructeur du processeur) avec les fichiers .ttf intégrés. */
inline void setEmbeddedMonoFont (const void* regular, size_t regularSize, const void* bold, size_t boldSize)
{
    if (embeddedMonoTypeface (false) == nullptr)
    {
        embeddedMonoTypeface (false) = juce::Typeface::createSystemTypefaceFor (regular, regularSize);
        embeddedMonoTypeface (true) = juce::Typeface::createSystemTypefaceFor (bold, boldSize);
    }
}

/** Police monospace en capitales, légèrement espacée. */
inline juce::Font monoFont (float height, bool bold = false)
{
    if (auto tf = embeddedMonoTypeface (bold))
        return juce::Font (juce::FontOptions (tf).withHeight (height).withKerningFactor (0.04f));
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                          bold ? juce::Font::bold : juce::Font::plain)
                           .withKerningFactor (0.06f));
}

/** Texte avec accents (UTF-8) : "Entrée"_fr. juce::String ("é") seul lirait les octets comme de l'ASCII. */
inline juce::String operator""_fr (const char* text, size_t) { return juce::String (juce::CharPointer_UTF8 (text)); }

/** Vis de panneau. */
inline void drawScrew (juce::Graphics& g, juce::Point<float> c, float r = 3.5f)
{
    using namespace colours;
    g.setColour (outlineStrong);
    g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
    g.setColour (background);
    g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), 1.0f);
    g.drawLine ({ c.translated (-r * 0.6f, r * 0.6f), c.translated (r * 0.6f, -r * 0.6f) }, 1.2f);
}

/** Panneau métallique : fond, filet, onglet de titre et 4 vis. */
inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    using namespace colours;
    g.setColour (panel);
    g.fillRect (r);
    g.setColour (outline);
    g.drawRect (r, 1.0f);

    const float inset = 9.0f;
    for (auto c : { r.getTopLeft().translated (inset, inset), r.getTopRight().translated (-inset, inset),
                    r.getBottomLeft().translated (inset, -inset), r.getBottomRight().translated (-inset, -inset) })
        drawScrew (g, c);

    if (title.isNotEmpty())
    {
        const auto font = monoFont (11.0f, true);
        const float w = juce::GlyphArrangement::getStringWidth (font, title) + 16.0f;
        auto tab = juce::Rectangle<float> (r.getX() + 22.0f, r.getY(), w, 18.0f);
        g.setColour (accent);
        g.fillRect (tab.removeFromLeft (3.0f));
        g.setColour (textDim);
        g.setFont (font);
        g.drawText (title, tab.withTrimmedLeft (6.0f), juce::Justification::centredLeft);
    }
}

/** Bande de signalisation (rayures diagonales). */
inline void drawHazardStripes (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour colour, float pitch = 14.0f)
{
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (colour);
    for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += pitch)
    {
        juce::Path p;
        p.addQuadrilateral (x, r.getBottom(), x + pitch * 0.5f, r.getBottom(),
                            x + pitch * 0.5f + r.getHeight(), r.getY(), x + r.getHeight(), r.getY());
        g.fillPath (p);
    }
}

/** En-tête commun : logo, nom du modèle, sous-titre et bande de signalisation. */
inline void drawPluginHeader (juce::Graphics& g, int width, const juce::String& model, const juce::String& subtitle)
{
    using namespace colours;
    g.setColour (accent);
    g.setFont (monoFont (28.0f, true));
    g.drawText (brandName(), 20, 12, 120, 34, juce::Justification::centredLeft);

    g.setColour (outlineStrong);
    g.fillRect (134, 16, 1, 26);

    g.setColour (highlight);
    g.setFont (monoFont (20.0f, true));
    g.drawText (model, 148, 10, 260, 22, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (monoFont (10.0f));
    g.drawText (subtitle, 148, 32, 320, 14, juce::Justification::centredLeft);

    const auto band = juce::Rectangle<float> (16.0f, 56.0f, (float) width - 32.0f, 5.0f);
    g.setColour (panel);
    g.fillRect (band);
    drawHazardStripes (g, band, accent.withAlpha (0.55f));
}

/** Plaque "constructeur" en bas à droite. */
inline void drawSerialPlate (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& serial)
{
    g.setColour (colours::outlineStrong);
    g.setFont (monoFont (9.0f));
    g.drawText (serial, bounds.reduced (18, 4), juce::Justification::bottomRight);
}

/** Séparateur vertical gravé, pour grouper des potards dans un panneau. */
inline void drawGroupDivider (juce::Graphics& g, float x, float top, float bottom)
{
    g.setColour (colours::background);
    g.fillRect (x, top, 1.0f, bottom - top);
    g.setColour (colours::outline);
    g.fillRect (x + 1.0f, top, 1.0f, bottom - top);
}

class RavieLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RavieLookAndFeel()
    {
        using namespace colours;
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.5f));
        setColour (juce::Slider::rotarySliderFillColourId, accent);
        setColour (juce::Slider::rotarySliderOutlineColourId, outline);
        setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.5f));
        setColour (juce::CaretComponent::caretColourId, accent);
        setColour (juce::TextButton::buttonColourId, panelLight);
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, highlight);
        setColour (juce::ComboBox::backgroundColourId, panelLight);
        setColour (juce::ComboBox::outlineColourId, outlineStrong);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, accent);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, highlight);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::ToggleButton::textColourId, text);
    }

    // --- Polices -------------------------------------------------------------
    juce::Font getLabelFont (juce::Label&) override { return monoFont (12.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return monoFont (12.0f, true); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return monoFont (13.0f, true); }
    juce::Font getPopupMenuFont() override { return monoFont (13.0f); }
    juce::Font getAlertWindowTitleFont() override { return monoFont (16.0f, true); }
    juce::Font getAlertWindowMessageFont() override { return monoFont (13.0f); }
    juce::Font getAlertWindowFont() override { return monoFont (13.0f); }

    /** Police intégrée : aussi pour tout ce qui demande la police par défaut (listes, champs, infobulles...). */
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        if (auto tf = embeddedMonoTypeface (f.isBold()))
            if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()
                || f.getTypefaceName() == juce::Font::getDefaultMonospacedFontName())
                return tf;
        return juce::LookAndFeel_V4::getTypefaceForFont (f);
    }

    // --- Potards : disque mat, graduations, arc fin ---------------------------
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        using namespace colours;
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        const bool hot = slider.isMouseOverOrDragging();

        // Graduations
        constexpr int numTicks = 11;
        for (int t = 0; t < numTicks; ++t)
        {
            const float frac = (float) t / (float) (numTicks - 1);
            const float a = startAngle + frac * (endAngle - startAngle);
            const bool major = t == 0 || t == numTicks - 1 || t == numTicks / 2;
            g.setColour (frac <= sliderPos + 1.0e-3f ? accentBright : outlineStrong);
            g.drawLine ({ centre.getPointOnCircumference (radius - (major ? 5.0f : 3.5f), a),
                          centre.getPointOnCircumference (radius, a) },
                        major ? 1.6f : 1.1f);
        }

        // Arc de valeur
        const float arcR = radius - 8.0f;
        juce::Path track, value;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (outline);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        g.setColour (accent);
        g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // Corps du potard
        const float bodyR = arcR - 5.0f;
        const auto body = juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
        g.setColour (panelLight);
        g.fillEllipse (body);
        g.setColour (hot ? accent : outlineStrong);
        g.drawEllipse (body, 1.0f);

        // Moletage discret
        g.setColour (background.withAlpha (0.6f));
        for (int k = 0; k < 24; ++k)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) k / 24.0f;
            g.drawLine ({ centre.getPointOnCircumference (bodyR - 2.5f, a), centre.getPointOnCircumference (bodyR - 0.5f, a) }, 1.0f);
        }

        // Index
        juce::Path pointer;
        pointer.addRectangle (-1.25f, -bodyR + 3.0f, 2.5f, bodyR * 0.55f);
        g.setColour (highlight);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
    }

    // --- Boutons : rectangles, filet, voyant ---------------------------------
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down) override
    {
        using namespace colours;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool lit = base == accent; // bouton "sélectionné" (ex. onglet actif)
        g.setColour (down ? accentDim : base);
        g.fillRect (r);
        g.setColour (lit ? accentBright : (over || down ? accent : outlineStrong));
        g.drawRect (r, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (b.findColour (juce::TextButton::buttonColourId) == colours::accent ? colours::highlight : colours::text);
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        using namespace colours;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        g.setColour (panelLight);
        g.fillRect (r);
        g.setColour (over ? accent : outlineStrong);
        g.drawRect (r, 1.0f);

        // Voyant
        auto led = juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ r.getX() + 16.0f, r.getCentreY() });
        if (on)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.fillRect (led.expanded (3.0f));
        }
        g.setColour (on ? accentBright : outline);
        g.fillRect (led);
        g.setColour (background);
        g.drawRect (led, 1.0f);

        g.setColour (on ? highlight : textDim);
        g.setFont (monoFont (13.0f, true));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (30.0f), juce::Justification::centredLeft);
    }

    // --- Menu déroulant ------------------------------------------------------
    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace colours;
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        g.setColour (panelLight);
        g.fillRect (r);
        g.setColour (box.isMouseOver (true) ? accent : outlineStrong);
        g.drawRect (r, 1.0f);

        auto arrowZone = r.removeFromRight ((float) height);
        g.setColour (outline);
        g.drawVerticalLine ((int) arrowZone.getX(), r.getY() + 1.0f, r.getBottom() - 1.0f);
        juce::Path arrow;
        const auto c = arrowZone.getCentre();
        arrow.addTriangle (c.x - 4.0f, c.y - 2.0f, c.x + 4.0f, c.y - 2.0f, c.x, c.y + 3.0f);
        g.setColour (accent);
        g.fillPath (arrow);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - box.getHeight() - 8, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }
};
} // namespace ravie::ui
