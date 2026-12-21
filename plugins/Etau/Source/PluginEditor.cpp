#include "PluginEditor.h"

#include <ravie/ui/ParamHelpers.h>

using namespace ravie::ui;

namespace
{
constexpr float spectrumTop = 6.0f, spectrumBottom = -72.0f; // échelle du spectre (dB)
constexpr float gainRange = 26.0f;                           // échelle de la réduction (dB sous la ligne 0)
constexpr float zeroLine = 0.24f;                            // hauteur de la ligne « rien ne bouge »

juce::String bandTitle (int b) { return b == 0 ? "GRAVES"_fr : (b == 1 ? "MÉDIUMS"_fr : "AIGUS"_fr); }
} // namespace

//==============================================================================
EtauDisplay::EtauDisplay (EtauAudioProcessor& p) : processor (p)
{
    setTooltip ("Glisse une coupure pour la deplacer, double-clic = valeur par defaut. En violet : ce qu'Etau baisse en ce moment");
    startTimerHz (30);
}

void EtauDisplay::timerCallback()
{
    inSpectrum.update (processor.inTap);
    outSpectrum.update (processor.outTap);
    repaint();
}

float EtauDisplay::crossoverHz (int which) const { return which == 0 ? processor.crossLowShown.load() : processor.crossHighShown.load(); }

int EtauDisplay::crossoverAt (float x) const
{
    int best = -1;
    float dist = 9.0f;
    for (int c = 0; c < 2; ++c)
        if (const float d = std::abs (axis.toX (crossoverHz (c)) - x); d < dist)
        {
            best = c;
            dist = d;
        }
    return best;
}

void EtauDisplay::setHovered (int c)
{
    hovered = c;
    setMouseCursor (c >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void EtauDisplay::setCrossover (int which, float hz)
{
    // La coupure qu'on tire s'arrête à une demi-octave de l'autre
    const float other = processor.apvts.getRawParameterValue (which == 0 ? "x2" : "x1")->load();
    hz = which == 0 ? EtauAudioProcessor::limitLowCrossover (hz, other) : juce::jmax (hz, other * juce::MathConstants<float>::sqrt2);
    auto* p = crossoverParam (which);
    p->setValueNotifyingHost (p->convertTo0to1 (hz));
}

void EtauDisplay::mouseMove (const juce::MouseEvent& e) { setHovered (crossoverAt (e.position.x)); }

void EtauDisplay::mouseDown (const juce::MouseEvent& e)
{
    dragging = crossoverAt (e.position.x);
    if (dragging >= 0)
        crossoverParam (dragging)->beginChangeGesture();
}

void EtauDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging >= 0)
        setCrossover (dragging, axis.toHz (e.position.x));
}

void EtauDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
        crossoverParam (dragging)->endChangeGesture();
    dragging = -1;
}

void EtauDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int c = crossoverAt (e.position.x);
    if (c < 0)
        return;
    auto* p = crossoverParam (c);
    p->beginChangeGesture();
    setCrossover (c, p->convertFrom0to1 (p->getDefaultValue()));
    p->endChangeGesture();
}

void EtauDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto box = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (box);
    axis.area = box.reduced (10.0f, 0.0f);
    const auto plot = axis.area.withTrimmedTop (34.0f).withTrimmedBottom (16.0f);
    const float x1 = axis.toX (crossoverHz (0)), x2 = axis.toX (crossoverHz (1));
    const float zeroY = plot.getY() + plot.getHeight() * zeroLine;
    auto gainY = [&] (float dB) { return juce::jlimit (plot.getY(), plot.getBottom(), zeroY - dB / gainRange * plot.getHeight() * (1.0f - zeroLine)); };

    // Grille
    g.setFont (monoFont (9.0f));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = axis.toX (hz);
        g.setColour (outline);
        g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());
        g.setColour (textDim);
        g.drawText (hz >= 1000.0f ? juce::String (juce::roundToInt (hz / 1000.0f)) + "k" : juce::String (juce::roundToInt (hz)),
                    juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 12.0f), juce::Justification::centred);
    }

    // Spectres : entrée en gris plein, sortie en trait clair
    const double sr = processor.shownSampleRate();
    auto spectrumPath = [&] (const SpectrumAnalyser& s, bool closed)
    {
        juce::Path p;
        for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
        {
            const float level = s.levelAt (axis.toHz (x), sr);
            const float y = plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (level - spectrumBottom) / (spectrumTop - spectrumBottom));
            if (x <= plot.getX())
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        if (closed)
        {
            p.lineTo (plot.getBottomRight());
            p.lineTo (plot.getBottomLeft());
            p.closeSubPath();
        }
        return p;
    };
    g.setColour (outline.brighter (0.15f));
    g.fillPath (spectrumPath (inSpectrum, true));
    g.setColour (textDim);
    g.strokePath (spectrumPath (outSpectrum, false), juce::PathStrokeType (1.2f));

    // Ce qu'Étau fait au son, fréquence par fréquence, en #9000ff
    auto value = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    std::array<float, 3> bandGain {};
    for (int b = 0; b < 3; ++b)
    {
        const bool off = value (EtauAudioProcessor::bandParam (b, "bypass").toRawUTF8()) > 0.5f;
        const float gain = off ? 0.0f : value (EtauAudioProcessor::bandParam (b, "gain").toRawUTF8());
        bandGain[(size_t) b] = juce::Decibels::decibelsToGain (gain - processor.reductionShown[(size_t) b].load());
    }
    const float mix = value ("mix");
    juce::Path curve;
    for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
    {
        const auto w = ravie::dsp::ThreeBandSplitter::weightsAt (axis.toHz (x), crossoverHz (0), crossoverHz (1));
        const float total = 1.0f - mix + mix * (w[0] * bandGain[0] + w[1] * bandGain[1] + w[2] * bandGain[2]);
        const float y = gainY (juce::Decibels::gainToDecibels (total, -60.0f));
        if (x <= plot.getX())
            curve.startNewSubPath (x, y);
        else
            curve.lineTo (x, y);
    }
    juce::Path fill (curve);
    fill.lineTo (plot.getRight(), zeroY);
    fill.lineTo (plot.getX(), zeroY);
    fill.closeSubPath();
    g.setColour (accent.withAlpha (0.45f));
    g.fillPath (fill);
    g.setColour (accentBright);
    g.strokePath (curve, juce::PathStrokeType (1.8f));

    // Coupures
    for (int c = 0; c < 2; ++c)
    {
        const float x = c == 0 ? x1 : x2;
        const bool hot = hovered == c || dragging == c;
        g.setColour (hot ? accentBright : highlight.withAlpha (0.75f));
        g.fillRect (x - (hot ? 1.0f : 0.5f), 18.0f, hot ? 2.0f : 1.0f, plot.getBottom() - 18.0f);
        g.fillRect (juce::Rectangle<float> (8.0f, 14.0f).withCentre ({ x, zeroY }));
        g.setFont (monoFont (10.0f, true));
        g.drawText (param::hzText (crossoverHz (c)), juce::Rectangle<float> (70.0f, 13.0f).withCentre ({ juce::jlimit (box.getX() + 37.0f, box.getRight() - 37.0f, x), 26.0f }).translated (c == 0 ? -38.0f : 38.0f, 0.0f),
                    c == 0 ? juce::Justification::centredRight : juce::Justification::centredLeft);
    }

    // Réduction de chaque bande
    const float edges[] = { plot.getX(), x1, x2, plot.getRight() };
    for (int b = 0; b < 3; ++b)
    {
        const float red = processor.reductionShown[(size_t) b].load();
        const auto zone = juce::Rectangle<float> (edges[b], 2.0f, edges[b + 1] - edges[b], 16.0f);
        g.setFont (monoFont (12.0f, true));
        g.setColour (red > 0.1f ? accentBright : textDim);
        g.drawText (red > 0.05f ? "-" + juce::String (red, 1) + " dB" : juce::String ("0 dB"), zone.withSizeKeepingCentre (juce::jmax (70.0f, zone.getWidth()), 16.0f), juce::Justification::centred);
    }

    // Une bande attend le sidechain, mais rien n'arrive
    bool waiting = false;
    for (int b = 0; b < 3; ++b)
        waiting = waiting || processor.bandWaitsForSidechain (b);
    if (waiting && processor.sidechainSilent.load())
    {
        auto r = juce::Rectangle<float> (300.0f, 26.0f).withCentre ({ plot.getCentreX(), plot.getBottom() - 24.0f });
        g.setColour (background.withAlpha (0.9f));
        g.fillRect (r);
        g.setColour (accentBright);
        g.drawRect (r, 1.0f);
        g.setColour (highlight);
        g.setFont (monoFont (12.0f, true));
        g.drawText ("Pas de signal en sidechain"_fr, r, juce::Justification::centred);
    }
    g.setColour (outlineStrong);
    g.drawRect (box, 1.0f);
}

//==============================================================================
TriggerSelector::TriggerSelector (juce::RangedAudioParameter& param, std::vector<Option> list, int numColumns)
    : options (std::move (list)),
      columns (numColumns),
      attachment (param, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

juce::Rectangle<float> TriggerSelector::cell (int i) const
{
    const int rows = ((int) options.size() + columns - 1) / columns;
    const int row = i / columns, inRow = juce::jmin (columns, (int) options.size() - row * columns);
    const float w = (float) getWidth() / (float) inRow, h = (float) getHeight() / (float) rows;
    return { (float) (i % columns) * w, (float) row * h, w, h };
}

void TriggerSelector::paint (juce::Graphics& g)
{
    using namespace colours;
    for (int i = 0; i < (int) options.size(); ++i)
    {
        const bool on = options[(size_t) i].value == selected;
        const auto r = cell (i).reduced (1.0f);
        g.setColour (on ? accent : panelLight);
        g.fillRect (r);
        g.setColour (on ? accentBright : outlineStrong);
        g.drawRect (r, 1.0f);
        g.setColour (on ? highlight : textDim);
        g.setFont (monoFont (12.0f, true));
        g.drawText (options[(size_t) i].text, r, juce::Justification::centred);
    }
}

void TriggerSelector::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) options.size(); ++i)
        if (cell (i).contains (e.position))
            attachment.setValueAsCompleteGesture ((float) options[(size_t) i].value);
}

//==============================================================================
EtauAudioProcessorEditor::EtauAudioProcessorEditor (EtauAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (EtauAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p),
      meters ({ { "IN", &p.inMeter, colours::textDim }, { "SIDE", &p.sidechainMeter, colours::highlight }, { "OUT", &p.outMeter, colours::accent } })
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;

    bypassToggle.attach (*this, s, "bypass", "BYPASS");
    bypassToggle.button.setTooltip ("Compare avec le son d'origine, remis au meme volume percu : la version la plus forte ne triche plus");
    diffToggle.attach (*this, s, "diff", "DIFFÉRENCE"_fr);
    diffToggle.button.setTooltip ("Fait entendre seulement ce qu'Etau retire, pour verifier qu'il creuse au bon endroit");
    autoButton.setTooltip ("Ecoute 10 secondes de ce qui declenche, puis place le seuil de chaque bande active pour que les passages forts "
                           "atteignent la reduction max. Lance la lecture sur un passage fort. Un second clic annule");
    autoButton.onClick = [this]
    {
        if (processor.autoThreshold.isListening())
            processor.cancelAutoThreshold();
        else
            processor.startAutoThreshold();
        timerCallback();
    };
    addAndMakeVisible (autoButton);

    for (int b = 0; b < EtauAudioProcessor::numBands; ++b)
    {
        auto& c = columns[(size_t) b];
        auto id = [b] (const char* n) { return EtauAudioProcessor::bandParam (b, n); };
        c.trigger = std::make_unique<TriggerSelector> (*s.getParameter (id ("trig")),
                                                       std::vector<TriggerSelector::Option> { { EtauAudioProcessor::trigBand, "BANDE" }, { EtauAudioProcessor::trigSidechain, "SIDECHAIN" } }, 2);
        c.trigger->setTooltip ("Ce qui fait baisser la bande. BANDE : son propre signal. SIDECHAIN : la piste choisie dans Ableton (petit triangle a gauche du titre du plugin, section Sidechain)");
        addAndMakeVisible (*c.trigger);
        c.knobs[0].attach (*this, s, id ("thresh"), "SEUIL");
        c.knobs[1].attach (*this, s, id ("ratio"), "RATIO");
        c.knobs[2].attach (*this, s, id ("max"), "RÉDUC. MAX"_fr);
        c.knobs[3].attach (*this, s, id ("attack"), "ATTAQUE");
        c.knobs[4].attach (*this, s, id ("release"), "RETOUR");
        c.knobs[5].attach (*this, s, id ("gain"), "GAIN");
        const char* tips[] = { "Niveau a partir duquel la bande baisse", "Force de la compression", "La bande ne baisse jamais plus que ca, quel que soit le declencheur",
                               "Vitesse de descente", "Temps pour remonter (utilise si RETOUR SUR est regle sur MS)", "Niveau de la bande apres compression" };
        for (int k = 0; k < 6; ++k)
            c.knobs[(size_t) k].slider.setTooltip (tips[k]);
        c.sync.attach (*this, s, id ("sync"), "RETOUR SUR");
        c.sync.box.setTooltip ("MS : le potard RETOUR. 1/32 a 1/4 : la remontee dure cette note, au tempo d'Ableton");
        c.solo.attach (*this, s, id ("solo"), "SOLO");
        c.solo.button.setTooltip ("N'entendre que cette bande");
        c.bypass.attach (*this, s, id ("bypass"), "BYPASS");
        c.bypass.button.setTooltip ("La bande passe sans etre touchee");
    }

    listenKnobs[0].attach (*this, s, "sclow", "BAS");
    listenKnobs[1].attach (*this, s, "schigh", "HAUT");
    listenKnobs[0].slider.setTooltip ("Ecoute : ignore le sidechain sous cette frequence");
    listenKnobs[1].slider.setTooltip ("Ecoute : ignore le sidechain au-dessus de cette frequence, par exemple 150 Hz pour garder le corps du kick sans son clic");
    outKnobs[0].attach (*this, s, "mix", "MIX");
    outKnobs[1].attach (*this, s, "output", "SORTIE");
    outKnobs[0].slider.setTooltip ("Dosage entre son d'origine et son traite");
    outKnobs[1].slider.setTooltip ("Niveau final");
    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    addAndMakeVisible (meters);

    setSize (1180, 700);
    timerCallback();
    startTimerHz (8);
}

EtauAudioProcessorEditor::~EtauAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void EtauAudioProcessorEditor::timerCallback()
{
    const bool listening = processor.autoThreshold.isListening();
    autoButton.setColour (juce::TextButton::buttonColourId, listening ? colours::accent : colours::panelLight);
    autoButton.setButtonText (listening ? "ÉCOUTE... "_fr + juce::String (juce::roundToInt (std::ceil (processor.autoThreshold.secondsLeft()))) + " S" : juce::String ("SEUIL AUTO"));
    bool sidechainUsed = false;
    for (int b = 0; b < EtauAudioProcessor::numBands; ++b)
    {
        auto& c = columns[(size_t) b];
        auto value = [this, b] (const char* n) { return processor.apvts.getRawParameterValue (EtauAudioProcessor::bandParam (b, n))->load(); };
        const bool on = value ("bypass") < 0.5f;
        for (auto& k : c.knobs)
            k.setActive (on);
        c.knobs[4].setActive (on && value ("sync") < 0.5f);
        c.trigger->setAlpha (on ? 1.0f : 0.35f);
        sidechainUsed = sidechainUsed || processor.bandWaitsForSidechain (b);
    }
    for (auto& k : listenKnobs)
        k.setActive (sidechainUsed);
}

void EtauAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "ÉTAU"_fr, "MULTIBAND // COMPRESSOR");
    drawPanel (g, displayPanel.toFloat(), "SPECTRE");
    for (int b = 0; b < EtauAudioProcessor::numBands; ++b)
        drawPanel (g, columns[(size_t) b].panel.toFloat(), bandTitle (b));
    drawPanel (g, rightPanel.toFloat(), "SORTIE");
    g.setColour (colours::textDim);
    g.setFont (monoFont (10.0f, true));
    g.drawText ("ÉCOUTE DU SIDECHAIN"_fr, listenKnobs[0].label.getBounds().withWidth (200).translated (0, -18), juce::Justification::centredLeft);
    drawSerialPlate (g, getLocalBounds(), "RVE-ET01 / V" + juce::String (JucePlugin_VersionString));
}

void EtauAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    header.removeFromRight (10);
    bypassToggle.button.setBounds (header.removeFromRight (110).reduced (0, 7));
    area.removeFromTop (16);

    rightPanel = area.removeFromRight (212);
    area.removeFromRight (10);
    {
        auto r = panelInner (rightPanel);
        autoButton.setBounds (r.removeFromTop (32));
        r.removeFromTop (6);
        diffToggle.button.setBounds (r.removeFromTop (28));
        r.removeFromTop (28);
        layoutKnobs (r.removeFromTop (96), listenKnobs, r.getWidth() / 2);
        r.removeFromTop (8);
        layoutKnobs (r.removeFromTop (96), outKnobs, r.getWidth() / 2);
        r.removeFromTop (8);
        meters.setBounds (r.withTrimmedBottom (12));
    }

    displayPanel = area.removeFromTop (266);
    display.setBounds (displayPanel.reduced (12, 8).withTrimmedTop (14));
    area.removeFromTop (10);

    const int w = (area.getWidth() - 20) / 3;
    for (int b = 0; b < EtauAudioProcessor::numBands; ++b)
    {
        auto& c = columns[(size_t) b];
        c.panel = b == 2 ? area : area.removeFromLeft (w);
        area.removeFromLeft (10);
        auto r = panelInner (c.panel);
        c.trigger->setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        const int kw = r.getWidth() / 3, kh = 94;
        auto row = r.removeFromTop (kh);
        for (int k = 0; k < 6; ++k)
        {
            if (k == 3)
            {
                r.removeFromTop (4);
                row = r.removeFromTop (kh);
            }
            c.knobs[(size_t) k].setBounds (row.removeFromLeft (kw));
        }
        r.removeFromTop (6);
        auto bottom = r.removeFromTop (42);
        c.sync.setBounds (bottom.removeFromLeft (84));
        bottom.removeFromTop (16);
        bottom.removeFromLeft (6);
        c.solo.button.setBounds (bottom.removeFromLeft (76));
        bottom.removeFromLeft (4);
        c.bypass.button.setBounds (bottom);
    }
}
