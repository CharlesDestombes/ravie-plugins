#include "PluginEditor.h"

#include <ravie/ui/EditorShell.h>

using namespace ravie::ui;

namespace verdict::ui
{
using namespace ravie::ui::colours;

juce::Colour severityColour (Severity s)
{
    switch (s)
    {
        case Severity::ok: return juce::Colour (0xff3ddc84);
        case Severity::info: return textDim;
        case Severity::warning: return juce::Colour (0xffffb020);
        case Severity::problem: return juce::Colour (0xffff4060);
    }
    return text;
}

juce::String fmt (float v, int decimals = 1, const juce::String& unit = {})
{
    if (v <= -119.0f)
        return "--";
    return juce::String (v, decimals) + unit;
}

float xForHz (juce::Rectangle<float> r, float hz) { return r.getX() + r.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }

void drawFreqGrid (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setFont (monoFont (9.0f));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForHz (r, hz);
        g.setColour (outline);
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        g.setColour (textDim);
        g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000)) + "K" : juce::String ((int) hz),
                    juce::Rectangle<float> (x - 20, r.getBottom() + 2, 40, 11), juce::Justification::centred);
    }
}

void drawRemarks (juce::Graphics& g, juce::Rectangle<float> r, const std::vector<Remark>& list, float lineH = 18.0f)
{
    g.setFont (monoFont (11.0f));
    for (auto& rem : list)
    {
        if (r.getHeight() < lineH)
            break;
        auto line = r.removeFromTop (lineH);
        g.setColour (severityColour (rem.severity));
        g.fillRect (line.removeFromLeft (4.0f).reduced (0.0f, 3.0f));
        line.removeFromLeft (8.0f);
        g.setColour (text);
        g.drawText (rem.text, line, juce::Justification::centredLeft, true);
    }
}

//==============================================================================
// Titres et légendes : chaque graphique dit clairement quelle musique il montre.

/** Le mix analysé : le son de la piste où VERDICT est inséré (en général le Master). */
juce::String mixLabel (const VerdictAudioProcessor& p)
{
    const auto name = p.trackName.trim();
    return name.isEmpty() || name == "MA TRACK" ? juce::String ("TON MIX") : "TON MIX (" + name.toUpperCase() + ")";
}

/** Nom court de la cible de comparaison : la référence active (avec sa région) ou le profil. */
juce::String targetLabel (VerdictAudioProcessor& p)
{
    if (p.apvts.getRawParameterValue ("target")->load() > 0.5f)
        return "PROFIL " + p.getProfileName().toUpperCase();
    const int slot = p.getActiveSlot();
    auto name = p.getSlotName (slot).toUpperCase();
    if (name.isEmpty())
        return "REF " + juce::String (slot + 1) + " (VIDE)";
    if (name.length() > 30)
        name = name.substring (0, 28) + "..";
    juce::String s = "REF " + juce::String (slot + 1) + " : " + name;
    const float rs = p.regionStart.load(), re = p.regionEnd.load();
    if (rs > 0.002f || re < 0.998f)
        s << " (REGION " << juce::roundToInt (rs * 100.0f) << "-" << juce::roundToInt (re * 100.0f) << " %)";
    return s;
}

struct LegendItem
{
    juce::Colour colour;
    juce::String label;
};

/** Titre du graphique en haut à gauche, légende (pastilles de couleur) en haut à droite. */
void drawChartHeader (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, const std::vector<LegendItem>& legend = {})
{
    auto row = area.reduced (8.0f, 4.0f).removeFromTop (13.0f);
    g.setColour (background.withAlpha (0.8f)); // lisible même sur un spectrogramme très lumineux
    g.fillRect (area.reduced (1.0f).removeFromTop (20.0f));
    g.setFont (monoFont (9.0f));
    for (auto it = legend.rbegin(); it != legend.rend(); ++it)
    {
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), it->label) + 4.0f;
        auto item = row.removeFromRight (w);
        g.setColour (textDim);
        g.drawText (it->label, item, juce::Justification::centredLeft, false);
        auto chip = row.removeFromRight (14.0f).withSizeKeepingCentre (9.0f, 9.0f);
        g.setColour (it->colour);
        g.fillRect (chip);
        row.removeFromRight (10.0f);
    }
    g.setColour (highlight);
    g.setFont (monoFont (10.0f, true));
    g.drawText (title, row, juce::Justification::centredLeft, true);
}

//==============================================================================
/** Forme d'onde de la référence + région de comparaison (glisser pour la choisir). */
class RefWaveform : public juce::Component
{
public:
    explicit RefWaveform (VerdictAudioProcessor& p) : processor (p) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (background);
        g.fillRect (r);
        auto* ref = processor.getReference();
        if (ref == nullptr)
        {
            g.setColour (textDim);
            g.setFont (monoFont (12.0f, true));
            g.drawText ("CHARGE UNE REFERENCE (WAV / MP3 / AIFF / FLAC)", r, juce::Justification::centred);
        }
        else
        {
            const float rs = processor.regionStart.load(), re = processor.regionEnd.load();
            g.setColour (accent.withAlpha (0.18f));
            g.fillRect (juce::Rectangle<float> (r.getX() + rs * r.getWidth(), r.getY(), (re - rs) * r.getWidth(), r.getHeight()));
            const auto& ov = ref->overview;
            for (int px = 0; px < (int) r.getWidth(); ++px)
            {
                const float x = (float) px / r.getWidth();
                const float v = ov[(size_t) juce::jlimit (0, (int) ov.size() - 1, (int) (x * (float) ov.size()))];
                const bool in = x >= rs && x <= re;
                g.setColour (in ? accentBright : outlineStrong);
                const float h = v * r.getHeight() * 0.45f;
                g.fillRect (r.getX() + (float) px, r.getCentreY() - h, 1.0f, juce::jmax (1.0f, 2.0f * h));
            }
            for (float edge : { rs, re })
            {
                g.setColour (highlight);
                g.fillRect (juce::Rectangle<float> (r.getX() + edge * r.getWidth() - 1.0f, r.getY(), 2.0f, r.getHeight()));
            }
            // Position de lecture de la référence
            const int total = ref->audio.getNumSamples();
            if (total > 0)
            {
                const float pos = (float) (processor.refPosition.load() / total);
                g.setColour (accent);
                g.fillRect (juce::Rectangle<float> (r.getX() + pos * r.getWidth() - 1.0f, r.getY(), 2.0f, r.getHeight()));
            }
            drawChartHeader (g, r, "FORME D'ONDE DE LA REFERENCE " + juce::String (processor.getActiveSlot() + 1) + " : " + ref->name.toUpperCase(),
                             { { accent.withAlpha (0.5f), "GLISSE POUR CHOISIR LA REGION (EX. LE DROP)" } });
        }
        g.setColour (outlineStrong);
        g.drawRect (r, 1.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override { anchor = toNorm (e.position.x); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float x = toNorm (e.position.x);
        processor.regionStart.store (juce::jmin (anchor, x));
        processor.regionEnd.store (juce::jmax (anchor, x));
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (processor.regionEnd.load() - processor.regionStart.load() < 0.005f) // simple clic : toute la track
        {
            processor.regionStart.store (0.0f);
            processor.regionEnd.store (1.0f);
        }
        processor.analyseRegion();
    }

private:
    float toNorm (float x) const { return juce::jlimit (0.0f, 1.0f, x / (float) getWidth()); }
    VerdictAudioProcessor& processor;
    float anchor = 0.0f;
};

//==============================================================================
class ComparePage : public Page
{
public:
    explicit ComparePage (VerdictAudioProcessor& p)
        : Page (p, 30.0), waveform (p), targetSelector (*p.apvts.getParameter ("target"), 2)
    {
        loadButton.onClick = [this] { chooseReference(); };
        buildButton.onClick = [this] { buildProfile(); };
        loadProfileButton.onClick = [this] { chooseProfile(); };
        snapshotButton.onClick = [this]
        {
            const auto f = processor.snapshotMix();
            if (f.existsAsFile())
                snapshotInfo = "PHOTO ENREGISTREE : " + f.getFileNameWithoutExtension().toUpperCase() + " (CHARGE-LA COMME PROFIL POUR COMPARER)";
            else
                snapshotInfo = "LANCE LA LECTURE AVANT DE PRENDRE UNE PHOTO DU MIX";
            repaint();
        };
        snapshotButton.setTooltip ("Enregistre l'equilibre actuel du mix. Charge-le plus tard comme PROFIL pour voir ce qui a change entre deux versions.");
        for (auto* c : std::initializer_list<juce::Component*> { &loadButton, &buildButton, &loadProfileButton, &snapshotButton, &waveform, &targetSelector })
            addAndMakeVisible (c);
        for (int i = 0; i < VerdictAudioProcessor::numRefSlots; ++i)
        {
            auto& b = slotButtons[(size_t) i];
            b.setButtonText (juce::String (i + 1));
            b.onClick = [this, i] { processor.selectReference (i); refresh(); };
            addAndMakeVisible (b);
        }
        loadButton.setTooltip ("Charge un fichier dans l'emplacement de reference choisi (1 a 4)");
        refresh();
    }

    void refresh() override
    {
        // Emplacements de référence : l'actif est allumé, l'infobulle donne le nom du fichier
        for (int i = 0; i < VerdictAudioProcessor::numRefSlots; ++i)
        {
            auto& b = slotButtons[(size_t) i];
            b.setToggleState (i == processor.getActiveSlot(), juce::dontSendNotification);
            const auto name = processor.getSlotName (i);
            b.setTooltip ("Reference " + juce::String (i + 1) + (name.isEmpty() ? juce::String (" : vide") : " : " + name));
            b.setAlpha (name.isEmpty() && i != processor.getActiveSlot() ? 0.55f : 1.0f);
        }
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        auto top = r.removeFromTop (30);
        for (auto& b : slotButtons)
            b.setBounds (top.removeFromLeft (34).reduced (1, 0));
        top.removeFromLeft (8);
        loadButton.setBounds (top.removeFromLeft (160));
        statusArea = top.withTrimmedLeft (12);
        r.removeFromTop (8);
        waveform.setBounds (r.removeFromTop (90));
        r.removeFromTop (8);
        gainArea = r.removeFromTop (20);
        r.removeFromTop (8);
        auto targetRow = r.removeFromTop (30);
        targetArea = targetRow.removeFromLeft (70);
        targetSelector.setBounds (targetRow.removeFromLeft (240));
        targetRow.removeFromLeft (12);
        buildButton.setBounds (targetRow.removeFromLeft (200));
        targetRow.removeFromLeft (6);
        loadProfileButton.setBounds (targetRow.removeFromLeft (150));
        snapshotButton.setBounds (targetRow.removeFromRight (170));
        profileArea = targetRow.withTrimmedLeft (12).withTrimmedRight (8);
        r.removeFromTop (10);
        chartArea = r.removeFromTop (r.getHeight() - 150);
        r.removeFromTop (8);
        remarksArea = r.removeFromLeft (r.getWidth() * 56 / 100);
        r.removeFromLeft (14);
        eqArea = r;
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (monoFont (11.0f, true));
        g.setColour (text);
        g.drawText (processor.getStatus(), statusArea, juce::Justification::centredLeft);
        g.setColour (textDim);
        g.drawText ("CIBLE", targetArea, juce::Justification::centredLeft);
        g.drawText ("PROFIL : " + processor.getProfileName(), profileArea.withTrimmedBottom (profileArea.getHeight() / 2), juce::Justification::centredLeft);
        g.setFont (monoFont (9.0f));
        g.drawText ("DOCUMENTS/RAVIE/VERDICT PROFILES", profileArea.withTrimmedTop (profileArea.getHeight() / 2), juce::Justification::centredLeft);
        g.setFont (monoFont (11.0f, true));

        // Alignement de volume
        const auto refP = processor.getReferenceProfile();
        const float mixL = processor.integrated.load();
        juce::String gain = "ALIGNEMENT DE VOLUME : ";
        if (refP.valid && mixL > -70.0f)
            gain << "REF " << fmt (refP.lufs) << " LUFS / MIX " << fmt (mixL) << " LUFS -> REF CORRIGEE DE "
                 << (processor.refGainDb.load() > 0 ? "+" : "") << fmt (processor.refGainDb.load()) << " DB";
        else
            gain << "EN ATTENTE (CHARGE UNE REF ET LANCE LA LECTURE)";
        g.setColour (accentBright);
        g.drawText (gain, gainArea, juce::Justification::centredLeft);

        // Écart par tiers d'octave
        const auto mix = processor.analyzer.getSnapshot().average;
        const auto target = processor.getTarget();
        auto chart = chartArea.toFloat();
        g.setColour (background);
        g.fillRect (chart);
        auto plot = chart.reduced (36.0f, 10.0f).withTrimmedBottom (12.0f);
        auto yFor = [&] (float db) { return plot.getCentreY() - juce::jlimit (-12.0f, 12.0f, db) / 12.0f * plot.getHeight() * 0.5f; };
        for (int step = -2; step <= 2; ++step)
        {
            const float db = 6.0f * (float) step;
            g.setColour (step == 0 ? outlineStrong : outline);
            g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
            g.setColour (textDim);
            g.setFont (monoFont (9.0f));
            g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (chart.getX(), yFor (db) - 6, 30, 12),
                        juce::Justification::centredRight);
        }
        smoother.nextFrame();
        if (mix.valid && target.valid)
        {
            // les barres rejoignent la nouvelle mesure en douceur
            const float k = smoother.coefficient (0.15f);
            for (int i = 0; i < numThirds; ++i)
            {
                const float d = mix.thirdsDb[(size_t) i] - target.thirdsDb[(size_t) i];
                shownDiff[(size_t) i] = primed ? shownDiff[(size_t) i] + (d - shownDiff[(size_t) i]) * k : d;
            }
            primed = true;
            const float w = plot.getWidth() / (float) numThirds;
            for (int i = 0; i < numThirds; ++i)
            {
                const float tol = std::max (2.5f, target.thirdsStd[(size_t) i]);
                const float d = shownDiff[(size_t) i];
                auto col = juce::Rectangle<float> (plot.getX() + (float) i * w, plot.getY(), w, plot.getHeight()).reduced (2.0f, 0.0f);
                g.setColour (juce::Colour (0xff3ddc84).withAlpha (0.12f)); // zone de tolérance
                g.fillRect (col.withTop (yFor (tol)).withBottom (yFor (-tol)));
                const float y0 = yFor (0.0f), y1 = yFor (d);
                g.setColour (std::abs (d) <= tol ? accent : (std::abs (d) > 5.0f ? severityColour (Severity::problem) : severityColour (Severity::warning)));
                g.fillRect (col.withTop (juce::jmin (y0, y1)).withBottom (juce::jmax (y0, y1)));
                if (i % 3 == 0)
                {
                    const float hz = thirdCentres()[(size_t) i];
                    g.setColour (textDim);
                    g.drawText (hz >= 1000 ? juce::String (hz / 1000.0f, hz >= 10000 ? 0 : 1) + "K" : juce::String ((int) hz),
                                juce::Rectangle<float> (col.getX() - 10, plot.getBottom() + 2, col.getWidth() + 20, 10), juce::Justification::centred);
                }
            }
        }
        else
        {
            primed = false;
            g.setColour (background); // efface la ligne du 0 dB derrière le message
            g.fillRect (plot.withSizeKeepingCentre (juce::jmin (plot.getWidth(), 520.0f), 22.0f));
            g.setColour (textDim);
            g.setFont (monoFont (12.0f, true));
            g.drawText (target.valid ? "LANCE LA LECTURE POUR ANALYSER TON MIX" : "CHOISIS UNE CIBLE : REFERENCE CHARGEE OU PROFIL DE GENRE",
                        plot, juce::Justification::centred);
        }
        g.setColour (textDim);
        g.setFont (monoFont (9.0f));
        // Courbe d'EQ suggérée (ce qu'il faudrait appliquer au mix)
        const auto moves = eqSuggestions (mix, target);
        if (! moves.empty())
        {
            juce::Path curve;
            const float w = plot.getWidth() / (float) numThirds;
            for (int px = 0; px <= (int) plot.getWidth(); px += 2)
            {
                const float idx = (float) px / w - 0.5f;
                float db = 0.0f;
                for (auto& m : moves)
                    db += eqMoveResponse (m, idx);
                const float x = plot.getX() + (float) px, y = yFor (db);
                if (px == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
            }
            g.setColour (highlight);
            g.strokePath (curve, juce::PathStrokeType (2.0f));
            for (auto& m : moves)
            {
                const float x = plot.getX() + (m.centreIndex + 0.5f) * w;
                g.fillEllipse (x - 4.0f, yFor (eqMoveResponse (m, m.centreIndex)) - 4.0f, 8.0f, 8.0f);
            }
        }
        drawChartHeader (g, chart, "ECART " + mixLabel (processor) + " - " + targetLabel (processor) + " (TIERS D'OCTAVE, MEME VOLUME)",
                         { { accent, "AU-DESSUS = TON MIX A PLUS" }, { juce::Colour (0xff3ddc84).withAlpha (0.5f), "TOLERANCE" },
                           { highlight, "EQ SUGGEREE" } });
        g.setColour (outlineStrong);
        g.drawRect (chart, 1.0f);

        auto remarks = remarksArea.toFloat();
        if (snapshotInfo.isNotEmpty())
        {
            g.setColour (accentBright);
            g.setFont (monoFont (10.0f, true));
            g.drawText (snapshotInfo, remarks.removeFromTop (16.0f), juce::Justification::centredLeft, true);
        }
        drawRemarks (g, remarks, spectralRemarks (mix, target));

        // Liste des réglages d'EQ
        auto eq = eqArea.toFloat();
        g.setColour (panelLight);
        g.fillRect (eq);
        g.setColour (outlineStrong);
        g.drawRect (eq, 1.0f);
        auto inner = eq.reduced (12.0f, 8.0f);
        g.setFont (monoFont (10.0f, true));
        g.setColour (textDim);
        g.drawText ("EQ SUGGEREE (PISTE DE DEPART, A L'OREILLE ENSUITE)", inner.removeFromTop (16.0f), juce::Justification::centredLeft);
        g.setFont (monoFont (11.0f));
        if (moves.empty())
        {
            g.setColour (text);
            g.drawText (mix.valid && target.valid ? "Rien a corriger : equilibre dans la tolerance" : "En attente d'une cible et d'un mix analyse",
                        inner.removeFromTop (20.0f), juce::Justification::centredLeft);
        }
        for (int i = 0; i < (int) moves.size(); ++i)
        {
            auto line = inner.removeFromTop (20.0f);
            g.setColour (moves[(size_t) i].gainDb > 0 ? accentBright : highlight);
            g.drawText (juce::String (i + 1) + ".", line.removeFromLeft (22.0f), juce::Justification::centredLeft);
            g.setColour (text);
            g.drawText (describe (moves[(size_t) i]), line, juce::Justification::centredLeft, true);
        }
    }

private:
    void chooseReference()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choisir une reference", juce::File(), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile())
            {
                processor.regionStart.store (0.0f);
                processor.regionEnd.store (1.0f);
                processor.loadReference (fc.getResult());
            }
        });
    }

    void buildProfile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choisir 5 a 10 references du meme style", juce::File(), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
        {
            const auto files = fc.getResults();
            if (files.isEmpty())
                return;
            auto folder = VerdictAudioProcessor::profileFolder();
            folder.createDirectory();
            saver = std::make_unique<juce::FileChooser> ("Nom du profil (ex. HARDCORE)", folder.getChildFile ("HARDCORE.verdictprofile"), "*.verdictprofile");
            saver->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [this, files] (const juce::FileChooser& sc)
            {
                if (sc.getResult() != juce::File())
                {
                    processor.buildProfile (files, sc.getResult().withFileExtension ("verdictprofile"));
                    processor.apvts.getParameter ("target")->setValueNotifyingHost (1.0f);
                }
            });
        });
    }

    void chooseProfile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Charger un profil", VerdictAudioProcessor::profileFolder(), "*.verdictprofile");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (processor.loadProfile (fc.getResult()))
                processor.apvts.getParameter ("target")->setValueNotifyingHost (1.0f);
        });
    }

    RefWaveform waveform;
    SegmentedChoice targetSelector;
    juce::TextButton loadButton { "CHARGER REF" }, buildButton { "CREER UN PROFIL..." }, loadProfileButton { "CHARGER PROFIL" },
        snapshotButton { "PHOTO DU MIX" };
    std::array<juce::TextButton, VerdictAudioProcessor::numRefSlots> slotButtons;
    std::unique_ptr<juce::FileChooser> chooser, saver;
    juce::Rectangle<int> statusArea, gainArea, targetArea, profileArea, chartArea, remarksArea, eqArea;
    juce::String snapshotInfo;
    DisplaySmoother smoother;
    std::array<float, numThirds> shownDiff {};
    bool primed = false;
};

//==============================================================================
class SpectrumPage : public Page
{
public:
    using Page::Page;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (16).toFloat();
        auto specArea = r.removeFromTop (r.getHeight() * 0.5f);
        auto bandsArea = specArea.removeFromRight (300.0f);
        specArea.removeFromRight (12.0f);
        r.removeFromTop (14.0f);
        auto spectroArea = r;

        const auto snap = processor.analyzer.getSnapshot();
        const auto target = processor.getTarget();
        const float lufs = processor.integrated.load() > -70.0f ? processor.integrated.load() : -14.0f;

        // Lissage d'affichage : le spectre suit l'analyse sans à-coups
        smoother.nextFrame();
        {
            const float kFast = smoother.coefficient (0.045f), kSlow = smoother.coefficient (0.3f);
            for (int i = 0; i < numDisplayBins; ++i)
            {
                auto& f = shownFast[(size_t) i];
                f += (snap.fastDb[(size_t) i] - f) * kFast;
                if (snap.average.valid)
                    shownAverage[(size_t) i] += (snap.average.curveDb[(size_t) i] - shownAverage[(size_t) i]) * (averagePrimed ? kSlow : 1.0f);
            }
            if (snap.average.valid)
                for (int b = 0; b < numBands; ++b)
                    shownBands[(size_t) b] += (snap.average.bandsDb[(size_t) b] - shownBands[(size_t) b]) * (averagePrimed ? kSlow : 1.0f);
            averagePrimed = snap.average.valid;
        }

        // --- Spectre ---
        g.setColour (background);
        g.fillRect (specArea);
        auto plot = specArea.reduced (34.0f, 8.0f).withTrimmedBottom (12.0f);
        auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (-100.0f, -10.0f, db), -100.0f, -10.0f, plot.getBottom(), plot.getY()); };
        drawFreqGrid (g, plot);
        g.setFont (monoFont (9.0f));
        for (float db = -90.0f; db <= -20.0f; db += 10.0f)
        {
            g.setColour (outline);
            g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
            g.setColour (textDim);
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (specArea.getX(), yFor (db) - 6, 30, 12), juce::Justification::centredRight);
        }
        auto curve = [&] (auto valueAt, juce::Colour c, float thickness, bool filled)
        {
            juce::Path p;
            for (int i = 0; i < numDisplayBins; ++i)
            {
                const float x = xForHz (plot, displayBinHz (i)), y = yFor (valueAt (i));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            p = p.createPathWithRoundedCorners (3.0f);
            if (filled)
            {
                auto f = p;
                f.lineTo (plot.getRight(), plot.getBottom());
                f.lineTo (plot.getX(), plot.getBottom());
                f.closeSubPath();
                g.setColour (c.withAlpha (0.18f));
                g.fillPath (f);
            }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        if (target.valid)
            curve ([&] (int i) { return target.curveDb[(size_t) i] + lufs; }, highlight.withAlpha (0.7f), 1.5f, false);
        if (snap.average.valid)
            curve ([&] (int i) { return shownAverage[(size_t) i] + lufs; }, accentBright.withAlpha (0.8f), 1.2f, false);
        curve ([&] (int i) { return shownFast[(size_t) i]; }, accent, 1.8f, true);
        std::vector<LegendItem> legend { { accent, "TEMPS REEL" }, { accentBright, "MOYENNE" } };
        if (target.valid)
            legend.push_back ({ highlight, targetLabel (processor) });
        drawChartHeader (g, specArea, "SPECTRE DE " + mixLabel (processor), legend);
        g.setColour (outlineStrong);
        g.drawRect (specArea, 1.0f);

        // --- Énergie par bande avec zone verte ---
        g.setColour (background);
        g.fillRect (bandsArea);
        auto inner = bandsArea.reduced (10.0f, 22.0f);
        const float bw = inner.getWidth() / (float) numBands;
        auto yRel = [&] (float db) { return juce::jmap (juce::jlimit (-40.0f, 10.0f, db), -40.0f, 10.0f, inner.getBottom(), inner.getY()); };
        for (int b = 0; b < numBands; ++b)
        {
            auto col = juce::Rectangle<float> (inner.getX() + (float) b * bw, inner.getY(), bw, inner.getHeight()).reduced (6.0f, 0.0f);
            if (target.valid)
            {
                const float t = target.bandsDb[(size_t) b];
                g.setColour (juce::Colour (0xff3ddc84).withAlpha (0.25f));
                g.fillRect (col.withTop (yRel (t + 2.0f)).withBottom (yRel (t - 2.0f)));
            }
            if (snap.average.valid)
            {
                const float v = shownBands[(size_t) b];
                const bool inZone = ! target.valid || std::abs (v - target.bandsDb[(size_t) b]) <= 2.0f;
                g.setColour (inZone ? accent : severityColour (Severity::warning));
                g.fillRect (col.withTop (yRel (v)).withBottom (inner.getBottom()).reduced (4.0f, 0.0f));
            }
            g.setColour (textDim);
            g.drawText (bands()[(size_t) b].shortName, juce::Rectangle<float> (col.getX() - 6, inner.getBottom() + 4, col.getWidth() + 12, 12),
                        juce::Justification::centred);
        }
        drawChartHeader (g, bandsArea, "BANDES : " + mixLabel (processor), { { juce::Colour (0xff3ddc84).withAlpha (0.6f), "CIBLE +/-2 DB" } });
        g.setColour (outlineStrong);
        g.drawRect (bandsArea, 1.0f);

        // --- Spectrogramme : défile en continu (la colonne la plus récente glisse depuis la droite) ---
        const auto written = processor.analyzer.copySpectrogram (spectro);
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (image.getWidth() != spectrogramColumns || image.getHeight() != spectrogramRows)
        {
            image = juce::Image (juce::Image::RGB, spectrogramColumns, spectrogramRows, true);
            for (int v = 0; v < 256; ++v)
            {
                const float x = (float) v / 255.0f;
                palette[(size_t) v] = x < 0.5f ? background.interpolatedWith (accent, x * 2.0f) : accent.interpolatedWith (highlight, (x - 0.5f) * 2.0f);
            }
            lastWritten = -1;
        }
        if (written != lastWritten)
        {
            lastWritten = written;
            lastColumnMs = now;
            juce::Image::BitmapData px (image, juce::Image::BitmapData::writeOnly);
            for (int c = 0; c < spectrogramColumns; ++c)
                for (int row = 0; row < spectrogramRows; ++row)
                    px.setPixelColour (c, spectrogramRows - 1 - row, palette[spectro[(size_t) (c * spectrogramRows + row)]]);
        }
        if (spectroArea.getWidth() > 1.0f && spectroArea.getHeight() > 1.0f)
        {
            const float colW = spectroArea.getWidth() / (float) (spectrogramColumns - 1);
            const float frac = (float) juce::jlimit (0.0, 1.0, (now - lastColumnMs) / 1000.0 / processor.analyzer.getDisplayPeriod());
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (spectroArea.toNearestInt());
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImage (image, juce::Rectangle<float> (spectroArea.getRight() - frac * colW - (float) (spectrogramColumns - 1) * colW, spectroArea.getY(),
                                                        (float) spectrogramColumns * colW, spectroArea.getHeight()),
                         juce::RectanglePlacement::stretchToFit);
        }
        drawChartHeader (g, spectroArea, "SPECTROGRAMME DE " + mixLabel (processor) + " (~30 S, GRAVE EN BAS)",
                         { { highlight, "FORT" }, { accent, "MOYEN" } });
        {
            auto noteRow = spectroArea.reduced (1.0f).removeFromBottom (16.0f).withWidth (360.0f);
            g.setColour (background.withAlpha (0.8f));
            g.fillRect (noteRow);
            g.setColour (textDim);
            g.setFont (monoFont (9.0f));
            g.drawText ("UNE RESONANCE QUI REVIENT = UNE LIGNE QUI CLIGNOTE", noteRow.withTrimmedLeft (7.0f), juce::Justification::centredLeft);
        }
        g.setColour (outlineStrong);
        g.drawRect (spectroArea, 1.0f);
    }

private:
    std::vector<uint8_t> spectro;
    juce::Image image;
    std::array<juce::Colour, 256> palette;
    long long lastWritten = -1;
    double lastColumnMs = 0.0;
    DisplaySmoother smoother;
    std::array<float, numDisplayBins> shownFast = [] { std::array<float, numDisplayBins> a {}; a.fill (-120.0f); return a; }();
    std::array<float, numDisplayBins> shownAverage {};
    std::array<float, numBands> shownBands {};
    bool averagePrimed = false;
};

//==============================================================================
class LoudnessPage : public Page
{
public:
    explicit LoudnessPage (VerdictAudioProcessor& p) : Page (p)
    {
        const auto platforms = processor.getPlatforms();
        for (int i = 0; i < (int) platforms.size(); ++i)
        {
            auto* l = editors.add (new juce::Label());
            l->setEditable (true);
            l->setFont (monoFont (12.0f, true));
            l->setColour (juce::Label::textColourId, highlight);
            l->setColour (juce::Label::backgroundColourId, panelLight);
            l->setColour (juce::Label::outlineColourId, outlineStrong);
            l->setJustificationType (juce::Justification::centred);
            l->onTextChange = [this, i, l] { processor.setPlatformTarget (i, l->getText().getFloatValue()); };
            addAndMakeVisible (l);
        }
        for (auto* b : { &recentButton, &songButton })
            addAndMakeVisible (b);
        recentButton.onClick = [this] { songView = false; updateViewButtons(); };
        songButton.onClick = [this] { songView = true; updateViewButtons(); };
        songButton.setTooltip ("Toute la duree du morceau, rangee selon la position dans Ableton : drops et breaks d'un coup d'oeil");
        updateViewButtons();
        refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        metersTitle = r.removeFromTop (18);
        metersArea = r.removeFromTop (138);
        r.removeFromTop (12);
        auto bottom = r;
        platformArea = bottom.removeFromRight (520);
        bottom.removeFromRight (12);
        historyArea = bottom;
        {
            auto br = historyArea.reduced (8, 20).removeFromBottom (24).removeFromRight (180);
            songButton.setBounds (br.removeFromRight (90).reduced (1, 0));
            recentButton.setBounds (br.removeFromRight (90).reduced (1, 0));
        }
        auto rows = platformArea.reduced (10, 34);
        for (auto* e : editors)
        {
            auto row = rows.removeFromTop (30);
            e->setBounds (row.withTrimmedLeft (150).withWidth (90).reduced (0, 3));
        }
    }

    void paint (juce::Graphics& g) override
    {
        const float values[] = { processor.momentary.load(), processor.shortTerm.load(), processor.integrated.load(), processor.truePeak.load(),
                                 processor.lra.load(), processor.truePeak.load() - processor.integrated.load(), processor.psr.load(),
                                 processor.maxShortTerm.load() };
        const char* names[] = { "MOMENTARY", "SHORT TERM", "INTEGRATED", "TRUE PEAK", "LRA", "PLR (CRETE/MOY.)", "PUNCH (PSR)", "MAX SHORT TERM" };
        const char* units[] = { "LUFS", "LUFS", "LUFS", "DBTP", "LU", "DB", "DB", "LUFS" };
        // Valeurs de la cible (référence ou profil) pour PLR, à titre de comparaison
        const auto target = processor.getTarget();
        const float targetPlr = target.valid && target.lufs > -70.0f ? target.truePeak - target.lufs : -1000.0f;
        g.setColour (highlight);
        g.setFont (monoFont (10.0f, true));
        g.drawText ("LOUDNESS DE " + mixLabel (processor) + " (LA REFERENCE N'EST PAS MESUREE ICI)", metersTitle.withTrimmedLeft (4),
                    juce::Justification::centredLeft, true);
        auto r = metersArea.toFloat();
        const float w = r.getWidth() / 8.0f;
        for (int i = 0; i < 8; ++i)
        {
            auto cell = juce::Rectangle<float> (r.getX() + (float) i * w, r.getY(), w, r.getHeight()).reduced (4.0f);
            const bool main = i == 2;
            g.setColour (main ? accent : panelLight);
            g.fillRect (cell);
            g.setColour (outlineStrong);
            g.drawRect (cell, 1.0f);
            g.setColour (main ? highlight : textDim);
            g.setFont (monoFont (10.0f, true));
            g.drawText (names[i], cell.reduced (8.0f).removeFromTop (14.0f), juce::Justification::topLeft);
            juce::Colour c = text;
            if (i == 3 && values[3] > -1.0f) c = severityColour (Severity::problem);
            if (i == 5 && values[5] < 6.0f && processor.integrated.load() > -70.0f) c = severityColour (Severity::warning);
            if (i == 6 && values[6] > -100.0f && values[6] < 5.0f) c = severityColour (Severity::warning); // mix écrasé : peu de punch
            g.setColour (main ? highlight : c);
            g.setFont (monoFont (i == 2 ? 34.0f : 28.0f, true));
            const bool invalid = ((i == 4 || i == 5) && processor.integrated.load() <= -70.0f) || (i == 6 && values[6] < -100.0f);
            g.drawText (invalid ? juce::String ("--") : fmt (values[i]), cell.withTrimmedTop (20.0f).withTrimmedBottom (20.0f), juce::Justification::centred);
            g.setFont (monoFont (10.0f));
            g.setColour (main ? highlight : textDim);
            g.drawText (units[i], cell.reduced (8.0f).removeFromBottom (14.0f), juce::Justification::bottomRight);
            if (i == 5 && targetPlr > -100.0f)
                g.drawText ("CIBLE " + fmt (targetPlr), cell.reduced (8.0f).removeFromBottom (14.0f), juce::Justification::bottomLeft);
        }

        // Historique court terme (60 s)
        auto h = historyArea.toFloat();
        g.setColour (background);
        g.fillRect (h);
        auto plot = h.reduced (34.0f, 24.0f);
        auto yFor = [&] (float l) { return juce::jmap (juce::jlimit (-40.0f, 0.0f, l), -40.0f, 0.0f, plot.getBottom(), plot.getY()); };
        g.setFont (monoFont (9.0f));
        for (float l = -40.0f; l <= 0.0f; l += 10.0f)
        {
            g.setColour (outline);
            g.drawHorizontalLine ((int) yFor (l), plot.getX(), plot.getRight());
            g.setColour (textDim);
            g.drawText (juce::String ((int) l), juce::Rectangle<float> (h.getX(), yFor (l) - 6, 30, 12), juce::Justification::centredRight);
        }
        const auto plats = processor.getPlatforms();
        if (! plats.empty())
        {
            g.setColour (juce::Colour (0xff3ddc84).withAlpha (0.6f));
            const float dash[] = { 4, 4 };
            g.drawDashedLine ({ plot.getX(), yFor (plats[0].target), plot.getRight(), yFor (plats[0].target) }, dash, 2, 1.0f);
        }
        juce::Path p;
        const int songLen = processor.songLength.load();
        const bool song = songView && songLen > 1;
        const int size = song ? songLen : (int) processor.shortTermHistory.size();
        const int w0 = processor.historyWrite.load();
        auto valueAt = [&] (int i)
        {
            return song ? processor.songMap[(size_t) i].load() : processor.shortTermHistory[(size_t) ((w0 + i) % size)].load();
        };
        bool started = false;
        for (int i = 0; i < size; ++i)
        {
            const float v = valueAt (i);
            if (v < -70.0f) { started = false; continue; }
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (size - 1);
            if (! started) { p.startNewSubPath (x, yFor (v)); started = true; } else p.lineTo (x, yFor (v));
        }
        g.setColour (accentBright);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (textDim);
        if (song)
        {
            // graduations en minutes + passages le plus fort / le plus calme (fenêtres de 8 s)
            const int stepSec = songLen > 360 ? 60 : 30;
            for (int t = stepSec; t < songLen; t += stepSec)
            {
                const float x = plot.getX() + plot.getWidth() * (float) t / (float) (size - 1);
                g.setColour (outline);
                g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
                g.setColour (textDim);
                g.drawText (juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2),
                            juce::Rectangle<float> (x - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
            }
            float loud = -200.0f, quiet = 200.0f;
            int loudAt = 0, quietAt = 0;
            for (int i = 0; i + 8 <= songLen; ++i)
            {
                float sum = 0.0f;
                int count = 0;
                for (int k = 0; k < 8; ++k)
                    if (const float v = processor.songMap[(size_t) (i + k)].load(); v > -70.0f) { sum += v; ++count; }
                if (count < 6) continue;
                const float m = sum / (float) count;
                if (m > loud) { loud = m; loudAt = i; }
                if (m < quiet) { quiet = m; quietAt = i; }
            }
            juce::String info = "CARTE DU MORCEAU : " + mixLabel (processor) + " (SHORT TERM PAR SECONDE)";
            if (loud > -100.0f && quiet < 100.0f)
            {
                auto mmss = [] (int t) { return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); };
                info << "   PLUS FORT " << mmss (loudAt) << " : " << fmt (loud) << " LUFS   PLUS CALME " << mmss (quietAt) << " : "
                     << fmt (quiet) << " LUFS   ECART " << fmt (loud - quiet) << " LU";
                for (int at : { loudAt, quietAt })
                {
                    const float x0 = plot.getX() + plot.getWidth() * (float) at / (float) (size - 1);
                    const float x1 = plot.getX() + plot.getWidth() * (float) (at + 8) / (float) (size - 1);
                    g.setColour ((at == loudAt ? accent : juce::Colour (0xff3ddc84)).withAlpha (0.18f));
                    g.fillRect (juce::Rectangle<float> (x0, plot.getY(), x1 - x0, plot.getHeight()));
                }
            }
            drawChartHeader (g, h, info);
        }
        else
            drawChartHeader (g, h, songView ? "CARTE DU MORCEAU : LANCE LA LECTURE DANS ABLETON" : "SHORT TERM DE " + mixLabel (processor) + " SUR 60 S",
                             { { accentBright, mixLabel (processor) }, { juce::Colour (0xff3ddc84).withAlpha (0.6f), "CIBLE SPOTIFY" } });
        g.setColour (outlineStrong);
        g.drawRect (h, 1.0f);

        // Plateformes
        auto pa = platformArea.toFloat();
        g.setColour (panelLight);
        g.fillRect (pa);
        g.setColour (outlineStrong);
        g.drawRect (pa, 1.0f);
        g.setColour (textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText ("PLATEFORME          CIBLE (LUFS)   CE QU'IL SE PASSE", pa.reduced (10, 8).removeFromTop (16), juce::Justification::topLeft);
        auto rows = pa.reduced (10.0f, 34.0f);
        const float integ = processor.integrated.load();
        for (auto& pl : plats)
        {
            auto row = rows.removeFromTop (30.0f);
            g.setColour (text);
            g.setFont (monoFont (12.0f, true));
            g.drawText (pl.name, row.withWidth (150.0f), juce::Justification::centredLeft);
            juce::String result;
            juce::Colour c = textDim;
            if (integ <= -70.0f)
                result = "EN ATTENTE DE MESURE";
            else if (integ > pl.target + 0.2f)
            {
                result = "BAISSEE DE " + juce::String (integ - pl.target, 1) + " DB";
                c = (integ - pl.target) > 4.0f ? severityColour (Severity::warning) : text;
            }
            else
            {
                result = "PAS BAISSEE (" + juce::String (pl.target - integ, 1) + " DB SOUS LA CIBLE)";
                c = severityColour (Severity::ok);
            }
            g.setColour (c);
            g.setFont (monoFont (11.0f));
            g.drawText (result, row.withTrimmedLeft (255.0f), juce::Justification::centredLeft);
        }
        g.setColour (textDim);
        g.setFont (monoFont (9.0f));
        g.drawMultiLineText ("Valeurs par defaut 2026 (Apple -16, Deezer -15, les autres -14) ; SoundCloud est incertain.\n"
                             "Clique sur une valeur pour la changer. Une baisse de 4 dB ou plus = du volume ecrase pour rien.",
                             (int) pa.getX() + 10, (int) pa.getBottom() - 28, (int) pa.getWidth() - 20);
    }

private:
    void updateViewButtons()
    {
        recentButton.setColour (juce::TextButton::buttonColourId, songView ? panelLight : accent);
        songButton.setColour (juce::TextButton::buttonColourId, songView ? accent : panelLight);
        repaint();
    }
    juce::TextButton recentButton { "60 S" }, songButton { "MORCEAU" };
    bool songView = false;

    void refresh() override
    {
        const auto plats = processor.getPlatforms();
        for (int i = 0; i < editors.size() && i < (int) plats.size(); ++i)
            if (! editors[i]->isBeingEdited())
                editors[i]->setText (juce::String (plats[(size_t) i].target, 1), juce::dontSendNotification);
        repaint();
    }

    juce::OwnedArray<juce::Label> editors;
    juce::Rectangle<int> metersTitle, metersArea, historyArea, platformArea;
};

//==============================================================================
class StereoPage : public Page
{
public:
    using Page::Page;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (16).toFloat();
        auto scope = r.removeFromLeft (r.getHeight()).reduced (0.0f);
        r.removeFromLeft (16.0f);

        // --- Vectorscope ---
        g.setColour (background);
        g.fillRect (scope);
        const auto c = scope.getCentre();
        const float rad = scope.getWidth() * 0.45f;
        g.setColour (outline);
        g.drawEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c), 1.0f);
        g.drawLine ({ c.translated (0, -rad), c.translated (0, rad) }, 1.0f);
        g.drawLine ({ c.translated (-rad * 0.7f, -rad * 0.7f), c.translated (rad * 0.7f, rad * 0.7f) }, 1.0f);
        g.drawLine ({ c.translated (rad * 0.7f, -rad * 0.7f), c.translated (-rad * 0.7f, rad * 0.7f) }, 1.0f);
        g.setFont (monoFont (10.0f, true));
        g.setColour (textDim);
        g.drawText ("M", juce::Rectangle<float> (20, 14).withCentre (c.translated (0, -rad - 8)), juce::Justification::centred);
        g.drawText ("L", juce::Rectangle<float> (20, 14).withCentre (c.translated (-rad * 0.75f, -rad * 0.78f)), juce::Justification::centred);
        g.drawText ("R", juce::Rectangle<float> (20, 14).withCentre (c.translated (rad * 0.75f, -rad * 0.78f)), juce::Justification::centred);

        const int ready = processor.scopeFifo.getNumReady();
        const auto block = processor.scopeFifo.read (ready);
        for (int part = 0; part < 2; ++part)
        {
            const int size = part == 0 ? block.blockSize1 : block.blockSize2;
            const int start = part == 0 ? block.startIndex1 : block.startIndex2;
            for (int i = 0; i < size; ++i)
            {
                const float l = processor.scopeData[0][(size_t) (start + i)], rr = processor.scopeData[1][(size_t) (start + i)];
                points[(size_t) writePoint] = { (rr - l) * 0.7071f, (l + rr) * 0.7071f };
                writePoint = (writePoint + 1) % (int) points.size();
            }
        }
        // Persistance : les points les plus récents sont les plus lumineux, les anciens s'effacent
        constexpr int groups = 8;
        const int total = (int) points.size(), perGroup = total / groups;
        for (int grp = 0; grp < groups; ++grp)
        {
            g.setColour (accentBright.withAlpha (0.08f + 0.62f * (float) (grp + 1) / (float) groups));
            for (int k = 0; k < perGroup; ++k)
            {
                const auto& pt = points[(size_t) ((writePoint + grp * perGroup + k) % total)];
                g.fillRect (juce::Rectangle<float> (1.6f, 1.6f).withCentre ({ c.x + juce::jlimit (-1.0f, 1.0f, pt.x) * rad, c.y - juce::jlimit (-1.0f, 1.0f, pt.y) * rad }));
            }
        }
        drawChartHeader (g, scope, "VECTORSCOPE : " + mixLabel (processor));
        g.setColour (outlineStrong);
        g.drawRect (scope, 1.0f);

        // --- Corrélation ---
        const auto snap = processor.analyzer.getSnapshot();
        auto corr = r.removeFromTop (76.0f);
        g.setColour (panelLight);
        g.fillRect (corr);
        drawChartHeader (g, corr.reduced (8.0f, 4.0f), "CORRELATION DE PHASE DE " + mixLabel (processor) + " : " + juce::String (snap.correlation, 2)
                                                          + "  (MIN " + juce::String (snap.correlationMin, 2) + ")",
                         { { highlight, "MINIMUM" } });
        auto bar = juce::Rectangle<float> (corr.getX() + 16.0f, corr.getY() + 32.0f, corr.getWidth() - 32.0f, 16.0f);
        g.setColour (background);
        g.fillRect (bar);
        const float x0 = bar.getCentreX();
        smoother.nextFrame();
        shownCorrelation += (snap.correlation - shownCorrelation) * smoother.coefficient (0.08f);
        const float xs = bar.getX() + (shownCorrelation + 1.0f) * 0.5f * bar.getWidth();
        g.setColour (shownCorrelation < 0.0f ? severityColour (Severity::problem) : accent);
        g.fillRect (juce::Rectangle<float> (juce::jmin (x0, xs), bar.getY(), std::abs (xs - x0), bar.getHeight()));
        const float xm = bar.getX() + (snap.correlationMin + 1.0f) * 0.5f * bar.getWidth();
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (xm - 1.0f, bar.getY() - 3.0f, 2.0f, bar.getHeight() + 6.0f));
        {
            auto scale = juce::Rectangle<float> (bar.getX(), bar.getBottom() + 4.0f, bar.getWidth(), 12.0f);
            g.setColour (textDim);
            g.setFont (monoFont (9.0f));
            g.drawText ("-1 OPPOSITION DE PHASE", scale, juce::Justification::centredLeft);
            g.drawText ("0 TRES LARGE", scale, juce::Justification::centred);
            g.drawText ("+1 MONO", scale, juce::Justification::centredRight);
        }
        r.removeFromTop (12.0f);

        // --- Largeur et compatibilité mono par bande ---
        auto widthArea = r;
        g.setColour (panelLight);
        g.fillRect (widthArea);
        g.setColour (textDim);
        {
            const auto tgt = processor.getTarget();
            std::vector<LegendItem> legend { { accent, mixLabel (processor) } };
            if (tgt.valid)
                legend.push_back ({ highlight, targetLabel (processor) });
            drawChartHeader (g, widthArea.reduced (8.0f, 4.0f), "LARGEUR STEREO PAR BANDE ET PERTE EN MONO", legend);
        }
        auto rows = widthArea.reduced (16.0f, 34.0f);
        const float rowH = rows.getHeight() / (float) numBands;
        const auto target = processor.getTarget();
        for (int b = 0; b < numBands; ++b)
        {
            auto row = rows.removeFromTop (rowH).reduced (0.0f, 4.0f);
            const float side = snap.average.valid ? snap.average.sideRatioDb[(size_t) b] : -60.0f;
            const float width = juce::jlimit (0.0f, 1.0f, (side + 30.0f) / 30.0f); // -30 dB = mono, 0 dB = très large
            const float monoLoss = -10.0f * std::log10 (1.0f + std::pow (10.0f, side / 10.0f));
            g.setColour (text);
            g.setFont (monoFont (11.0f, true));
            g.drawText (bands()[(size_t) b].name, row.removeFromLeft (130.0f), juce::Justification::centredLeft);
            auto meter = row.removeFromLeft (row.getWidth() - 220.0f);
            g.setColour (background);
            g.fillRect (meter);
            const bool wideBass = b <= 1 && side > -12.0f;
            g.setColour (wideBass ? severityColour (Severity::problem) : accent);
            g.fillRect (meter.withWidth (meter.getWidth() * width));
            if (target.valid)
            {
                const float tw = juce::jlimit (0.0f, 1.0f, (target.sideRatioDb[(size_t) b] + 30.0f) / 30.0f);
                g.setColour (highlight);
                g.fillRect (juce::Rectangle<float> (meter.getX() + tw * meter.getWidth() - 1.0f, meter.getY() - 2.0f, 2.0f, meter.getHeight() + 4.0f));
            }
            g.setColour (monoLoss < -3.0f ? severityColour (Severity::warning) : textDim);
            g.setFont (monoFont (11.0f));
            g.drawText (snap.average.valid ? "MONO : " + juce::String (monoLoss, 1) + " DB" : juce::String ("--"), row.withTrimmedLeft (12.0f),
                        juce::Justification::centredLeft);
        }
        g.setColour (textDim);
        g.setFont (monoFont (9.0f));
        g.drawText ("EN CLUB, LE GRAVE EST SOUVENT EN MONO : SUB ET BASSES DOIVENT RESTER ETROITS.",
                    widthArea.reduced (16.0f, 6.0f), juce::Justification::bottomLeft);
    }

private:
    std::array<juce::Point<float>, 2048> points {};
    int writePoint = 0;
    DisplaySmoother smoother;
    float shownCorrelation = 1.0f;
};

//==============================================================================
class SystemsPage : public Page
{
public:
    explicit SystemsPage (VerdictAudioProcessor& p) : Page (p, 15.0) {}

    void paint (juce::Graphics& g) override
    {
        const int selected = (int) processor.apvts.getRawParameterValue ("system")->load();
        auto r = getLocalBounds().reduced (16).toFloat();
        auto note = r.removeFromBottom (54.0f);

        const float w = r.getWidth() / 3.0f, h = r.getHeight() / 3.0f;
        for (int i = 0; i < 9; ++i)
        {
            auto tile = juce::Rectangle<float> (r.getX() + (float) (i % 3) * w, r.getY() + (float) (i / 3) * h, w, h).reduced (5.0f);
            tiles[(size_t) i] = tile;
            const bool on = i == selected;
            g.setColour (on ? accent : panelLight);
            g.fillRect (tile);
            g.setColour (on ? accentBright : outlineStrong);
            g.drawRect (tile, on ? 2.0f : 1.0f);
            auto inner = tile.reduced (14.0f, 10.0f);
            const auto& s = systems()[(size_t) i];
            g.setColour (on ? highlight : text);
            g.setFont (monoFont (17.0f, true));
            g.drawText (s.name, inner.removeFromTop (26.0f), juce::Justification::centredLeft);
            g.setFont (monoFont (11.0f));
            g.setColour (on ? highlight : textDim);
            g.drawFittedText (juce::String (s.simulates).toUpperCase(), inner.removeFromTop (34.0f).toNearestInt(), juce::Justification::topLeft, 2);
            if (i > 0)
            {
                g.setColour (on ? highlight : accentBright);
                g.setFont (monoFont (11.0f, true));
                g.drawFittedText ("> " + juce::String (s.reveals).toUpperCase(), inner.removeFromTop (30.0f).toNearestInt(), juce::Justification::topLeft, 2);
            }
            // Sur quoi se concentrer dans le mix avec ce système
            g.setColour (on ? highlight : text);
            g.setFont (monoFont (11.0f));
            g.drawFittedText (s.focus, inner.toNearestInt(), juce::Justification::topLeft, 4, 1.0f);
        }
        g.setColour (textDim);
        g.setFont (monoFont (10.0f));
        g.drawMultiLineText ("Ces simulations sont des approximations faites avec des filtres : utiles pour reperer les gros problemes,\n"
                             "elles ne remplacent pas une vraie ecoute en voiture ou sur une vraie sono. Elles ne s'appliquent qu'a l'ecoute :\n"
                             "pendant un export Ableton, VERDICT se coupe tout seul (aucun risque d'exporter une track filtree).",
                             (int) note.getX(), (int) note.getY() + 12, (int) note.getWidth());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 9; ++i)
            if (tiles[(size_t) i].contains (e.position))
            {
                auto* p = processor.apvts.getParameter ("system");
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
                p->endChangeGesture();
            }
    }

private:
    std::array<juce::Rectangle<float>, 9> tiles;
};

//==============================================================================
/** La fiche de synthèse (dessinée telle quelle dans l'image exportée). */
class ReportCard : public juce::Component
{
public:
    explicit ReportCard (VerdictAudioProcessor& p) : processor (p) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.fillAll (background);
        drawPanel (g, r, "REPORT");
        auto inner = r.reduced (30.0f, 26.0f);

        // En-tête
        auto head = inner.removeFromTop (48.0f);
        g.setColour (accent);
        g.setFont (monoFont (28.0f, true));
        g.drawText ("VERDICT", head.removeFromLeft (180.0f), juce::Justification::centredLeft);
        g.setColour (highlight);
        g.setFont (monoFont (18.0f, true));
        g.drawText (processor.trackName.toUpperCase(), head.removeFromLeft (head.getWidth() - 260.0f), juce::Justification::centredLeft);
        g.setColour (textDim);
        g.setFont (monoFont (11.0f));
        g.drawText (juce::Time::getCurrentTime().formatted ("%d/%m/%Y %H:%M"), head, juce::Justification::centredRight);
        drawHazardStripes (g, inner.removeFromTop (5.0f), accent.withAlpha (0.55f));
        inner.removeFromTop (14.0f);

        // Chiffres clés
        const float integ = processor.integrated.load(), tp = processor.truePeak.load();
        const auto plats = processor.getPlatforms();
        const float spotifyDown = plats.empty() ? 0.0f : integ - plats[0].target;
        const auto snap = processor.analyzer.getSnapshot();
        struct Stat { const char* name; juce::String value; Severity sev; };
        const Stat stats[] = {
            { "LOUDNESS INTEGREE", fmt (integ, 1, " LUFS"), integ > -6.0f ? Severity::warning : Severity::ok },
            { "TRUE PEAK", fmt (tp, 1, " DBTP"), tp > -1.0f ? Severity::problem : Severity::ok },
            { "LRA / PLR", fmt (processor.lra.load(), 1, " LU") + " / " + fmt (tp - integ, 1, " DB"), (tp - integ) < 6.0f && integ > -70 ? Severity::warning : Severity::ok },
            { "SPOTIFY", integ <= -70.0f ? juce::String ("--") : (spotifyDown > 0 ? "-" + juce::String (spotifyDown, 1) + " DB" : juce::String ("PAS BAISSEE")),
              spotifyDown > 4.0f ? Severity::warning : Severity::ok },
            { "MONO / CORRELATION", "MIN " + juce::String (snap.correlationMin, 2), snap.correlationMin < -0.2f ? Severity::problem : Severity::ok },
        };
        auto statsRow = inner.removeFromTop (78.0f);
        const float sw = statsRow.getWidth() / 5.0f;
        for (int i = 0; i < 5; ++i)
        {
            auto cell = juce::Rectangle<float> (statsRow.getX() + (float) i * sw, statsRow.getY(), sw, statsRow.getHeight()).reduced (4.0f);
            g.setColour (panelLight);
            g.fillRect (cell);
            g.setColour (severityColour (stats[i].sev));
            g.fillRect (cell.removeFromLeft (4.0f));
            g.setColour (textDim);
            g.setFont (monoFont (10.0f, true));
            g.drawText (stats[i].name, cell.reduced (10.0f, 8.0f).removeFromTop (14.0f), juce::Justification::topLeft);
            g.setColour (highlight);
            g.setFont (monoFont (20.0f, true));
            g.drawText (stats[i].value, cell.reduced (10.0f, 8.0f).withTrimmedTop (18.0f), juce::Justification::centredLeft);
        }
        inner.removeFromTop (16.0f);

        // Équilibre tonal + alertes
        const auto target = processor.getTarget();
        auto left = inner.removeFromLeft (inner.getWidth() * 0.5f - 8.0f);
        inner.removeFromLeft (16.0f);
        g.setColour (accentBright);
        g.setFont (monoFont (12.0f, true));
        g.drawText ("EQUILIBRE TONAL vs " + juce::String (processor.apvts.getRawParameterValue ("target")->load() > 0.5f ? "PROFIL " + processor.getProfileName() : "REFERENCE"),
                    left.removeFromTop (20.0f), juce::Justification::centredLeft);
        drawRemarks (g, left, target.valid ? spectralRemarks (snap.average, target) : std::vector<Remark> { { Severity::info, "Pas de cible chargee" } });
        g.setColour (accentBright);
        g.drawText ("ALERTES", inner.removeFromTop (20.0f), juce::Justification::centredLeft);
        drawRemarks (g, inner, alerts (snap, integ, tp, processor.maxShortTerm.load()));
    }

private:
    VerdictAudioProcessor& processor;
};

//==============================================================================
/**
    KICK / BASS : masquage entre la piste où est VERDICT et celle envoyée dans son entrée sidechain.
    Les deux spectres du grave sont superposés ; les barres rouges montrent où ils se marchent dessus.
*/
class MaskingPage : public Page
{
public:
    explicit MaskingPage (VerdictAudioProcessor& p) : Page (p, 30.0) {}

    void paint (juce::Graphics& g) override
    {
        using M = MaskingAnalyzer;
        auto& m = processor.masking;
        smoother.nextFrame();
        const float k = smoother.coefficient (0.25f);
        for (int b = 0; b < M::numBands; ++b)
        {
            const auto bi = (size_t) b;
            shownT[bi] += k * (juce::jmax (-80.0f, m.trackDb[bi].load()) - shownT[bi]);
            shownS[bi] += k * (juce::jmax (-80.0f, m.sideDb[bi].load()) - shownS[bi]);
            shownC[bi] += k * (m.conflict[bi].load() - shownC[bi]);
        }
        const bool side = m.hasSide.load();

        auto r = getLocalBounds().reduced (16).toFloat();
        auto advice = r.removeFromBottom (150.0f);
        r.removeFromBottom (12.0f);

        // --- Graphique : niveaux par bande (lignes) et conflit (barres) ---
        g.setColour (background);
        g.fillRect (r);
        const juce::Colour trackCol (0xffffb020), sideCol (0xff40c8ff), clashCol (0xffff4060);
        drawChartHeader (g, r, "KICK / BASSE : CETTE PISTE CONTRE LE SIDECHAIN",
                         { { trackCol, "CETTE PISTE" }, { sideCol, "SIDECHAIN" }, { clashCol, "CONFLIT" } });
        auto plot = r.reduced (40.0f, 0.0f).withTrimmedTop (34.0f).withTrimmedBottom (34.0f);
        const float colW = plot.getWidth() / (float) M::numBands;
        auto yForDb = [&] (float db) { return juce::jmap (juce::jlimit (-70.0f, 0.0f, db), -70.0f, 0.0f, plot.getBottom(), plot.getY()); };

        g.setFont (monoFont (9.0f));
        for (float db : { 0.0f, -20.0f, -40.0f, -60.0f })
        {
            const float y = yForDb (db);
            g.setColour (outline);
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (textDim);
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (plot.getX() - 38.0f, y - 6.0f, 32.0f, 12.0f), juce::Justification::centredRight);
        }
        for (int b = 0; b < M::numBands; ++b)
        {
            const auto bi = (size_t) b;
            auto col = juce::Rectangle<float> (plot.getX() + colW * (float) b, plot.getY(), colW, plot.getHeight());
            const float c = side ? shownC[bi] : 0.0f;
            if (c > 0.02f)
            {
                g.setColour (clashCol.withAlpha (0.25f + 0.6f * c));
                g.fillRect (col.reduced (colW * 0.18f, 0.0f).withTop (plot.getBottom() - plot.getHeight() * c));
            }
            g.setColour (textDim);
            const float hz = M::bandHz (b);
            g.drawText (juce::String (juce::roundToInt (hz)), juce::Rectangle<float> (col.getX(), plot.getBottom() + 4.0f, colW, 12.0f), juce::Justification::centred);
            if (side && c > 0.02f)
            {
                g.setColour (c > 0.6f ? clashCol : text);
                g.drawText (juce::String (juce::roundToInt (c * 100.0f)) + "%", juce::Rectangle<float> (col.getX(), plot.getBottom() + 17.0f, colW, 12.0f), juce::Justification::centred);
            }
        }
        g.setColour (textDim);
        g.drawText ("HZ", juce::Rectangle<float> (plot.getRight() + 4.0f, plot.getBottom() + 4.0f, 30.0f, 12.0f), juce::Justification::centredLeft);

        auto drawCurve = [&] (const std::array<float, M::numBands>& v, juce::Colour colour)
        {
            juce::Path p;
            for (int b = 0; b < M::numBands; ++b)
            {
                const juce::Point<float> pt { plot.getX() + colW * ((float) b + 0.5f), yForDb (v[(size_t) b]) };
                if (b == 0)
                    p.startNewSubPath (pt);
                else
                    p.lineTo (pt);
            }
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
        };
        drawCurve (shownT, trackCol);
        if (side)
            drawCurve (shownS, sideCol);
        g.setColour (outlineStrong);
        g.drawRect (r, 1.0f);

        // --- Verdict en mots ---
        g.setColour (panelLight);
        g.fillRect (advice);
        auto a = advice.reduced (14.0f, 10.0f);
        g.setFont (monoFont (13.0f, true));
        if (! side)
        {
            g.setColour (accentBright);
            g.drawText ("RIEN N'ARRIVE DANS L'ENTREE SIDECHAIN", a.removeFromTop (22.0f), juce::Justification::centredLeft);
            g.setFont (monoFont (11.0f));
            g.setColour (text);
            g.drawFittedText ("1. Mets VERDICT sur la piste de la basse.\n"
                              "2. Dans Ableton, ouvre la fleche du plug-in (Sidechain) et choisis la piste du kick comme entree.\n"
                              "3. Lance la lecture : VERDICT montre ou les deux se marchent dessus dans le grave (30-320 Hz).",
                              a.toNearestInt(), juce::Justification::topLeft, 5);
            return;
        }

        int worst = 0;
        for (int b = 1; b < M::numBands; ++b)
            if (shownC[(size_t) b] > shownC[(size_t) worst])
                worst = b;
        const float wc = shownC[(size_t) worst];
        const int hz = juce::roundToInt (M::bandHz (worst));
        // Qui domine dans la bande du conflit
        const float diff = shownT[(size_t) worst] - shownS[(size_t) worst];

        Severity sev = Severity::ok;
        juce::String title, body;
        if (wc < 0.35f)
        {
            title = "CHACUN A SA PLACE";
            body = "Le kick et la basse ne jouent presque jamais au meme moment dans les memes frequences. Rien a corriger.";
        }
        else
        {
            sev = wc > 0.6f ? Severity::problem : Severity::warning;
            title = juce::String (wc > 0.6f ? "CONFLIT FORT" : "CONFLIT") + " VERS " + juce::String (hz) + " HZ (" + juce::String (juce::roundToInt (wc * 100.0f)) + " %)";
            body = "Les deux pistes occupent " + juce::String (hz) + " Hz en meme temps et presque aussi fort";
            if (std::abs (diff) > 3.0f)
                body << " (" << (diff > 0.0f ? "cette piste" : "le sidechain") << " domine de " << juce::roundToInt (std::abs (diff)) << " dB)";
            body << ". Solutions : baisse la basse quand le kick tape (PUMP en sidechain sur le kick), "
                 << "ou creuse " << hz << " Hz de 3 a 6 dB sur l'une des deux, ou decale la basse d'une octave pour laisser ce grave au kick.";
        }
        g.setColour (severityColour (sev));
        g.fillRect (a.removeFromLeft (5.0f));
        a.removeFromLeft (10.0f);
        g.drawText (title, a.removeFromTop (22.0f), juce::Justification::centredLeft);
        g.setFont (monoFont (11.0f));
        g.setColour (text);
        g.drawFittedText (body, a.removeFromTop (54.0f).toNearestInt(), juce::Justification::topLeft, 3);
        g.setColour (textDim);
        g.drawFittedText ("Le conflit compte la part du temps ou les deux pistes remplissent la meme bande au meme niveau (moyenne sur ~3 s). "
                          "Sous 35 % : tout va bien. Au-dessus de 60 % : le kick perd son impact.",
                          a.toNearestInt(), juce::Justification::topLeft, 3);
    }

private:
    DisplaySmoother smoother;
    std::array<float, MaskingAnalyzer::numBands> shownT {}, shownS {}, shownC {};
};

class ReportPage : public Page
{
public:
    explicit ReportPage (VerdictAudioProcessor& p) : Page (p, 10.0), card (p)
    {
        addAndMakeVisible (card);
        nameEditor.setText (processor.trackName, juce::dontSendNotification);
        nameEditor.setFont (monoFont (13.0f, true));
        nameEditor.onTextChange = [this] { processor.trackName = nameEditor.getText(); };
        nameEditor.setColour (juce::TextEditor::backgroundColourId, panelLight);
        nameEditor.setColour (juce::TextEditor::outlineColourId, outlineStrong);
        nameEditor.setColour (juce::TextEditor::textColourId, highlight);
        addAndMakeVisible (nameEditor);
        exportButton.onClick = [this] { exportImage(); };
        addAndMakeVisible (exportButton);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        auto top = r.removeFromTop (30);
        nameLabel = top.removeFromLeft (110);
        nameEditor.setBounds (top.removeFromLeft (320));
        top.removeFromLeft (12);
        exportButton.setBounds (top.removeFromLeft (220));
        r.removeFromTop (10);
        card.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (textDim);
        g.setFont (monoFont (11.0f, true));
        g.drawText ("NOM DU MIX", nameLabel, juce::Justification::centredLeft);
    }

private:
    void refresh() override { card.repaint(); }

    void exportImage()
    {
        const auto image = card.createComponentSnapshot (card.getLocalBounds(), true, 2.0f);
        auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Verdict Reports");
        folder.createDirectory();
        const auto name = juce::File::createLegalFileName (processor.trackName + juce::Time::getCurrentTime().formatted (" %Y-%m-%d %H-%M")) + ".png";
        chooser = std::make_unique<juce::FileChooser> ("Exporter le rapport", folder.getChildFile (name), "*.png");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [image] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file == juce::File())
                return;
            file = file.withFileExtension ("png");
            file.deleteFile();
            juce::FileOutputStream os (file);
            if (os.openedOk())
                juce::PNGImageFormat().writeImageToStream (image, os);
        });
    }

    ReportCard card;
    juce::TextEditor nameEditor;
    juce::TextButton exportButton { "EXPORTER EN IMAGE (PNG)" };
    juce::Rectangle<int> nameLabel;
    std::unique_ptr<juce::FileChooser> chooser;

public:
    ReportCard& getCard() { return card; }
};
} // namespace verdict::ui

//==============================================================================
namespace
{
/**
    Fenêtre flottante : une vraie fenêtre Windows, indépendante de celle qu'Ableton gère pour le plug-in.
    Quand on sélectionne une autre piste, Ableton cache la fenêtre du plug-in (option "Auto-Hide Plug-In Windows"),
    mais pas celle-ci. Elle contient une interface VERDICT complète (barre de presets, zoom compris).
*/
class FloatingVerdictWindow : public juce::DocumentWindow
{
public:
    explicit FloatingVerdictWindow (VerdictAudioProcessor& p)
        : juce::DocumentWindow ("RAVIE VERDICT", ravie::ui::colours::background, juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton),
          processor (p)
    {
        auto* shell = new ravie::ui::EditorShell<VerdictAudioProcessorEditor> (p);
        shell->getInner().setFloating (true);
        setUsingNativeTitleBar (true);
        setContentOwned (shell, true); // la fenêtre suit la taille de l'interface (coin de zoom compris)
        setResizable (false, false);
        setAlwaysOnTop (true);         // sinon Ableton la recouvre dès qu'on clique dans le Live Set
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }

    void closeButtonPressed() override { VerdictAudioProcessorEditor::closeFloatingWindow (processor); }

private:
    VerdictAudioProcessor& processor;
};
} // namespace

void VerdictAudioProcessorEditor::openFloatingWindow (VerdictAudioProcessor& p)
{
    if (auto* w = p.floatingWindow.get())
    {
        w->toFront (true);
        return;
    }
    p.floatingWindow = std::make_unique<FloatingVerdictWindow> (p);
}

void VerdictAudioProcessorEditor::closeFloatingWindow (VerdictAudioProcessor& p)
{
    // Détruite au prochain passage de la boucle : on peut être appelé depuis un bouton de la fenêtre elle-même
    auto* window = p.floatingWindow.release();
    if (window == nullptr)
        return;
    window->setVisible (false);
    juce::MessageManager::callAsync ([window] { delete window; });
}

//==============================================================================
VerdictAudioProcessorEditor::VerdictAudioProcessorEditor (VerdictAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), listenSelector (*p.apvts.getParameter ("listen"), 2)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    addAndMakeVisible (listenSelector);
    matchToggle.attach (*this, s, "match", "MATCH");
    monoToggle.attach (*this, s, "mono", "MONO");
    syncToggle.attach (*this, s, "sync", "SYNC");
    syncToggle.button.setTooltip ("La reference suit le transport d'Ableton : elle repart du debut de la region a chaque lecture ou boucle");
    matchToggle.button.setTooltip ("Ecoute la reference au meme volume que ton mix (comparaison honnete)");
    monoToggle.button.setTooltip ("Ecoute en mono : ce qui disparait est en opposition de phase");
    systemChoice.attach (*this, s, "system", "ECOUTE SUR");
    soloChoice.attach (*this, s, "solo", "SOLO BANDE");
    resetButton.onClick = [this] { processor.resetAnalysis(); };
    addAndMakeVisible (resetButton);

    floatButton.setTooltip ("Ouvre VERDICT dans sa propre fenetre, toujours au premier plan : elle reste affichee "
                            "quand tu selectionnes une autre piste dans Ableton");
    floatButton.onClick = [this]
    {
        if (isFloating)
            closeFloatingWindow (processor);
        else
            openFloatingWindow (processor);
    };
    addAndMakeVisible (floatButton);
    bringBackButton.onClick = [this] { closeFloatingWindow (processor); };
    addChildComponent (bringBackButton);

    const char* names[] = { "COMPARE", "SPECTRUM", "LOUDNESS", "STEREO", "SYSTEMS", "REPORT", "KICK / BASS" };
    for (int i = 0; i < 7; ++i)
    {
        auto* b = tabs.add (new juce::TextButton (names[i]));
        b->setClickingTogglesState (false);
        b->onClick = [this, i] { showPage (i); };
        addAndMakeVisible (b);
    }
    pages.add (new verdict::ui::ComparePage (p));
    pages.add (new verdict::ui::SpectrumPage (p));
    pages.add (new verdict::ui::LoudnessPage (p));
    pages.add (new verdict::ui::StereoPage (p));
    pages.add (new verdict::ui::SystemsPage (p));
    pages.add (new verdict::ui::ReportPage (p));
    pages.add (new verdict::ui::MaskingPage (p));
    for (auto* page : pages)
        addChildComponent (page);

    setSize (1240, 820);
    showPage (0);
    updateDetachedState();
    startTimerHz (4);
}

void VerdictAudioProcessorEditor::setFloating (bool shouldBeFloating)
{
    isFloating = shouldBeFloating;
    floatButton.setButtonText (isFloating ? "FERMER LA FENETRE" : "FENETRE FLOTTANTE");
    floatButton.setTooltip (isFloating ? "Ferme cette fenetre : VERDICT revient dans la fenetre du plug-in d'Ableton"
                                       : floatButton.getTooltip());
    updateDetachedState();
}

void VerdictAudioProcessorEditor::updateDetachedState()
{
    // La vue d'Ableton se met en veille quand la fenêtre flottante est ouverte (une seule vue lit le vectorscope).
    const bool shouldDetach = ! isFloating && processor.floatingWindow != nullptr;
    if (shouldDetach == detached && bringBackButton.isVisible() == detached)
        return;
    detached = shouldDetach;
    for (auto* c : getChildren())
        if (c != &bringBackButton)
            c->setVisible (! detached);
    if (! detached)
        showPage (currentPage);
    bringBackButton.setVisible (detached);
    repaint();
}

VerdictAudioProcessorEditor::~VerdictAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void VerdictAudioProcessorEditor::showPage (int index)
{
    currentPage = index;
    for (int i = 0; i < pages.size(); ++i)
        pages[i]->setVisible (i == index);
    for (int i = 0; i < tabs.size(); ++i)
        tabs[i]->setColour (juce::TextButton::buttonColourId, i == index ? ravie::ui::colours::accent : ravie::ui::colours::panelLight);
    repaint();
}

void VerdictAudioProcessorEditor::timerCallback()
{
    updateDetachedState();
    if (isFloating || ! detached)
    {
        // la ligne "ce que montrent les graphiques" suit le bouton MIX / REF
        const bool ref = processor.apvts.getRawParameterValue ("listen")->load() > 0.5f;
        if (ref != listeningRefShown)
        {
            listeningRefShown = ref;
            repaint();
        }
    }
    const bool exp = processor.exporting.load();
    if (exp != exportingShown)
    {
        exportingShown = exp;
        repaint();
    }
}

void VerdictAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui::colours;
    g.fillAll (background);
    drawPluginHeader (g, getWidth(), "VERDICT", "MIX ANALYSIS // REFERENCE // TRANSLATION");
    if (detached)
    {
        auto r = getLocalBounds().reduced (40).withTrimmedTop (60).toFloat();
        drawPanel (g, r, "");
        auto t = r.reduced (40.0f).withTrimmedTop (r.getHeight() * 0.22f);
        g.setColour (accent);
        g.setFont (monoFont (22.0f, true));
        g.drawText ("VERDICT EST OUVERT DANS SA FENETRE FLOTTANTE", t.removeFromTop (34.0f), juce::Justification::centred);
        g.setColour (text);
        g.setFont (monoFont (12.0f));
        g.drawText ("Elle reste affichee meme quand tu selectionnes une autre piste dans Ableton.", t.removeFromTop (22.0f), juce::Justification::centred);
        g.drawText ("Ferme-la ou clique ci-dessous pour retrouver VERDICT ici.", t.removeFromTop (22.0f), juce::Justification::centred);
        t.removeFromTop (110.0f);
        g.setColour (textDim);
        g.setFont (monoFont (10.0f));
        g.drawText ("Astuce Ableton : Options > Settings > Plug-Ins, desactive \"Auto-Hide Plug-In Windows\"", t.removeFromTop (18.0f), juce::Justification::centred);
        g.drawText ("pour que toutes les fenetres de plug-ins restent ouvertes quand tu changes de piste.", t.removeFromTop (18.0f), juce::Justification::centred);
        drawSerialPlate (g, getLocalBounds(), "RVE-VD01 / V" + juce::String (JucePlugin_VersionString));
        return;
    }
    drawPanel (g, monitorBar.toFloat(), "MONITOR");
    {
        // Ce que montrent les graphiques, rappelé à droite des onglets
        g.setFont (monoFont (10.0f, true));
        g.setColour (listeningRefShown ? accentBright : textDim);
        g.drawFittedText (listeningRefShown ? "TU ECOUTES LA REF\nGRAPHIQUES = TON MIX"
                                            : "GRAPHIQUES = TON MIX\n(LA PISTE OU EST VERDICT)",
                          sourceArea, juce::Justification::centredRight, 2);
    }
    drawPanel (g, contentArea.toFloat().expanded (0.0f, 0.0f), "");
    if (exportingShown)
    {
        g.setColour (accent);
        g.setFont (monoFont (12.0f, true));
        g.drawText ("EXPORT EN COURS : ECOUTE COUPEE", getLocalBounds().removeFromTop (56).withTrimmedRight (24 + 200), juce::Justification::centredRight);
    }
    drawSerialPlate (g, getLocalBounds(), "RVE-VD01 / V" + juce::String (JucePlugin_VersionString));
}

void VerdictAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    floatButton.setBounds (area.getRight() - 190, area.getY() + 6, 190, 28);
    bringBackButton.setBounds (getLocalBounds().withSizeKeepingCentre (260, 36).translated (0, 80));
    area.removeFromTop (56);

    monitorBar = area.removeFromTop (78);
    {
        auto r = monitorBar.reduced (22, 8).withTrimmedTop (16);
        listenSelector.setBounds (r.removeFromLeft (180).withSizeKeepingCentre (180, 36));
        r.removeFromLeft (12);
        matchToggle.button.setBounds (r.removeFromLeft (110).withSizeKeepingCentre (110, 30));
        r.removeFromLeft (8);
        monoToggle.button.setBounds (r.removeFromLeft (100).withSizeKeepingCentre (100, 30));
        r.removeFromLeft (8);
        syncToggle.button.setBounds (r.removeFromLeft (100).withSizeKeepingCentre (100, 30));
        r.removeFromLeft (16);
        systemChoice.setBounds (r.removeFromLeft (190));
        r.removeFromLeft (12);
        soloChoice.setBounds (r.removeFromLeft (200));
        r.removeFromLeft (12);
        resetButton.setBounds (r.removeFromRight (130).withSizeKeepingCentre (130, 30));
    }
    area.removeFromTop (10);

    auto tabRow = area.removeFromTop (32);
    for (auto* t : tabs)
        t->setBounds (tabRow.removeFromLeft (140).reduced (2, 0));
    sourceArea = tabRow.withTrimmedLeft (8).withTrimmedRight (4);
    area.removeFromTop (6);
    contentArea = area;
    for (auto* page : pages)
        page->setBounds (contentArea);
}
