#include "PluginEditor.h"

using namespace ravie::ui;

namespace
{
constexpr float rangeDb = 48.0f; // échelle de l'affichage défilant
float dbOf (float g) { return juce::Decibels::gainToDecibels (g, -100.0f); }
} // namespace

//==============================================================================
void PumpDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto area = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (area);
    auto meters = area.removeFromRight (84.0f);
    auto transfer = area.removeFromRight (area.getHeight());
    area.removeFromRight (8.0f);
    paintHistory (g, area);
    paintTransfer (g, transfer);
    paintMeters (g, meters);
}

void PumpDisplay::paintHistory (juce::Graphics& g, juce::Rectangle<float> box)
{
    using namespace colours;
    auto r = box.reduced (8.0f, 18.0f);
    auto yOf = [&r] (float levelDb) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, -levelDb / rangeDb); };

    for (float d = 0.0f; d <= rangeDb; d += 12.0f)
    {
        g.setColour (d < 0.5f ? outlineStrong : outline);
        g.fillRect (juce::Rectangle<float> (r.getX(), yOf (-d), r.getWidth(), 1.0f));
        if (d < 0.5f)
            continue; // la ligne du haut est le 0 dB : son chiffre passerait sous « GR »
        g.setColour (textDim);
        g.setFont (monoFont (8.0f));
        g.drawText (juce::String (-(int) d), juce::Rectangle<float> (r.getRight() - 24.0f, yOf (-d) - 10.0f, 24.0f, 10.0f), juce::Justification::centredRight);
    }

    const int columns = juce::jmax (2, (int) r.getWidth());
    const int count = juce::jmin (pump::History::size - 1, columns);
    const int end = processor.history.writeIndex();
    juce::Path inPath, outPath, grPath;
    inPath.startNewSubPath (r.getX(), r.getBottom());
    outPath.startNewSubPath (r.getX(), r.getBottom());
    grPath.startNewSubPath (r.getX(), r.getY());
    for (int k = 0; k < count; ++k)
    {
        const int idx = end - count + k;
        const float x = r.getX() + r.getWidth() * (float) k / (float) (count - 1);
        // niveaux : 0 dB en haut, -48 dB en bas (remplis depuis le bas)
        inPath.lineTo (x, yOf (dbOf (processor.history.inAt (idx))));
        outPath.lineTo (x, yOf (dbOf (processor.history.outAt (idx))));
        // réduction de gain : descend depuis le haut
        grPath.lineTo (x, yOf (processor.history.grAt (idx)));
    }
    inPath.lineTo (r.getRight(), r.getBottom());
    inPath.closeSubPath();
    outPath.lineTo (r.getRight(), r.getBottom());
    outPath.closeSubPath();
    g.setColour (panelLight.brighter (0.25f));
    g.fillPath (inPath);
    g.setColour (accentDim.brighter (0.5f).withAlpha (0.9f));
    g.fillPath (outPath);
    juce::Path grFill (grPath);
    grFill.lineTo (r.getRight(), r.getY());
    grFill.closeSubPath();
    g.setColour (accent.withAlpha (0.25f));
    g.fillPath (grFill);
    g.setColour (accentBright);
    g.strokePath (grPath, juce::PathStrokeType (1.6f));

    // Seuil
    auto& s = processor.apvts;
    const float thr = s.getRawParameterValue ("thresh")->load();
    if (s.getRawParameterValue ("ratio")->load() > 1.01f)
    {
        g.setColour (highlight.withAlpha (0.5f));
        const float y = yOf (thr);
        for (float x = r.getX(); x < r.getRight(); x += 8.0f)
            g.fillRect (juce::Rectangle<float> (x, y, 4.0f, 1.0f));
    }

    g.setColour (outlineStrong);
    g.drawRect (box, 1.0f);
    g.setFont (monoFont (10.0f, true));
    g.setColour (text);
    juce::String status = "DETECTION ";
    const int source = (int) s.getRawParameterValue ("source")->load();
    if (processor.usingSidechain.load())
        status << "SIDECHAIN";
    else if (source == PumpAudioProcessor::sourceSidechain)
        status << "SIDECHAIN (AUCUN SIGNAL)";
    else
        status << "PISTE";
    if (s.getRawParameterValue ("listen")->load() > 0.5f)
        status << "  // ECOUTE DU DETECTEUR";
    g.drawText (status, box.reduced (8.0f, 3.0f).removeFromTop (12.0f), juce::Justification::centredLeft);
    g.setColour (textDim);
    g.drawText ("ENTREE  SORTIE  REDUCTION", box.reduced (8.0f, 3.0f).removeFromBottom (12.0f), juce::Justification::centredLeft);
    g.setColour (accentBright);
    g.drawText ("GR " + juce::String (processor.grNow.load(), 1) + " dB", box.reduced (8.0f, 3.0f).removeFromTop (12.0f), juce::Justification::centredRight);
}

void PumpDisplay::paintTransfer (juce::Graphics& g, juce::Rectangle<float> box)
{
    using namespace colours;
    auto r = box.reduced (14.0f, 18.0f);
    auto& s = processor.apvts;
    const float thr = s.getRawParameterValue ("thresh")->load(), ratio = s.getRawParameterValue ("ratio")->load(),
                knee = s.getRawParameterValue ("knee")->load(), makeup = s.getRawParameterValue ("makeup")->load();
    constexpr float lo = -60.0f;
    auto toX = [&] (float d) { return r.getX() + r.getWidth() * (d - lo) / -lo; };
    auto toY = [&] (float d) { return r.getBottom() - r.getHeight() * juce::jlimit (0.0f, 1.0f, (d - lo) / -lo); };

    g.setColour (panelLight);
    g.fillRect (r);
    for (float d = lo; d <= 0.0f; d += 12.0f)
    {
        g.setColour (outline);
        g.fillRect (juce::Rectangle<float> (toX (d), r.getY(), 1.0f, r.getHeight()));
        g.fillRect (juce::Rectangle<float> (r.getX(), toY (d), r.getWidth(), 1.0f));
    }
    g.setColour (outlineStrong);
    g.drawLine (toX (lo), toY (lo), toX (0.0f), toY (0.0f), 1.0f);

    juce::Path p;
    for (int px = 0; px <= (int) r.getWidth(); ++px)
    {
        const float in = lo + -lo * (float) px / r.getWidth();
        const float out = in + PumpAudioProcessor::gainComputer (in, thr, ratio, knee) + makeup;
        if (px == 0)
            p.startNewSubPath (toX (in), toY (out));
        else
            p.lineTo (toX (in), toY (out));
    }
    g.setColour (accentBright);
    g.strokePath (p, juce::PathStrokeType (2.0f));

    const float det = processor.detLevelDb.load();
    if (det > lo)
    {
        const float out = det + PumpAudioProcessor::gainComputer (det, thr, ratio, knee) + makeup;
        g.setColour (highlight);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ toX (det), toY (out) }));
    }
    g.setColour (outlineStrong);
    g.drawRect (r, 1.0f);
    g.setColour (textDim);
    g.setFont (monoFont (8.0f));
    g.drawText ("TRANSFERT", box.reduced (14.0f, 3.0f).removeFromTop (12.0f), juce::Justification::centredLeft);
    g.drawText (s.getParameter ("ratio")->getCurrentValueAsText(), box.reduced (14.0f, 3.0f).removeFromBottom (12.0f), juce::Justification::centredRight);
}

void PumpDisplay::paintMeters (juce::Graphics& g, juce::Rectangle<float> meters)
{
    using namespace colours;
    meters = meters.reduced (6.0f, 18.0f);
    const float w = (meters.getWidth() - 8.0f) / 3.0f;
    auto bar = [&] (juce::Rectangle<float> b, float v, bool fromTop, juce::Colour c, const char* label)
    {
        auto lab = b.removeFromBottom (12.0f);
        g.setColour (panelLight);
        g.fillRect (b);
        g.setColour (c);
        const float h = b.getHeight() * juce::jlimit (0.0f, 1.0f, v);
        g.fillRect (fromTop ? b.withHeight (h) : b.withTop (b.getBottom() - h));
        g.setColour (textDim);
        g.setFont (monoFont (8.0f));
        g.drawText (label, lab.expanded (4.0f, 0.0f), juce::Justification::centred);
    };
    bar (meters.removeFromLeft (w), (dbOf (processor.inLevel.load()) + 60.0f) / 60.0f, false, highlight.withAlpha (0.7f), "IN");
    meters.removeFromLeft (4.0f);
    bar (meters.removeFromLeft (w), -processor.grNow.load() / 30.0f, true, accentBright, "GR");
    meters.removeFromLeft (4.0f);
    bar (meters, (dbOf (processor.outLevel.load()) + 60.0f) / 60.0f, false, accent, "OUT");
}

//==============================================================================
juce::Point<float> DuckCurveEditor::toScreen (pump::DuckCurve::Point p) const
{
    const auto r = plot();
    return { r.getX() + p.x * r.getWidth(), r.getBottom() - p.y * r.getHeight() };
}

pump::DuckCurve::Point DuckCurveEditor::fromScreen (juce::Point<float> s) const
{
    const auto r = plot();
    return { (s.x - r.getX()) / r.getWidth(), (r.getBottom() - s.y) / r.getHeight() };
}

int DuckCurveEditor::hitPoint (juce::Point<float> s) const
{
    const auto& pts = processor.curve.getPoints();
    for (int i = 0; i < (int) pts.size(); ++i)
        if (toScreen (pts[(size_t) i]).getDistanceFrom (s) < 9.0f)
            return i;
    return -1;
}

void DuckCurveEditor::mouseDown (const juce::MouseEvent& e)
{
    dragging = hitPoint (e.position);
    if (dragging < 0 && plot().expanded (4.0f).contains (e.position))
    {
        dragging = processor.curve.addPoint (fromScreen (e.position));
        edited();
    }
}

void DuckCurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging >= 0)
    {
        processor.curve.movePoint (dragging, fromScreen (e.position));
        edited();
    }
}

void DuckCurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = hitPoint (e.position);
    if (i > 0)
    {
        processor.curve.removePoint (i);
        edited();
    }
    dragging = -1;
}

void DuckCurveEditor::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto r = plot();
    g.setColour (background);
    g.fillRect (getLocalBounds().toFloat());
    for (int i = 1; i < 4; ++i)
    {
        g.setColour (outline);
        g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
    }

    juce::Path path, fill;
    for (int px = 0; px <= (int) r.getWidth(); ++px)
    {
        const float x = (float) px / r.getWidth();
        const auto s = toScreen ({ x, processor.curve.evaluate (x) });
        if (px == 0)
        {
            path.startNewSubPath (s);
            fill.startNewSubPath (r.getX(), r.getBottom());
        }
        else
            path.lineTo (s);
        fill.lineTo (s);
    }
    fill.lineTo (r.getRight(), r.getBottom());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.35f), 0, r.getY(), accent.withAlpha (0.03f), 0, r.getBottom(), false));
    g.fillPath (fill);
    g.setColour (accentBright);
    g.strokePath (path, juce::PathStrokeType (2.0f));

    for (auto& p : processor.curve.getPoints())
    {
        const auto s = toScreen (p);
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre (s));
        g.setColour (background);
        g.drawRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre (s), 1.0f);
    }

    const float phase = processor.duckPhase.load();
    if (phase >= 0.0f)
    {
        const auto s = toScreen ({ phase, processor.curve.evaluate (phase) });
        g.setColour (highlight.withAlpha (0.4f));
        g.drawVerticalLine ((int) s.x, r.getY(), r.getBottom());
        g.setColour (accent);
        g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (s));
    }

    const bool active = processor.apvts.getRawParameterValue ("trig")->load() > 0.5f;
    if (! active)
    {
        g.setColour (background.withAlpha (0.55f));
        g.fillRect (getLocalBounds());
        g.setColour (textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText ("TRIGGER OFF", getLocalBounds(), juce::Justification::centred);
    }
    g.setColour (outlineStrong);
    g.drawRect (getLocalBounds().toFloat(), 1.0f);
}

//==============================================================================
PumpAudioProcessorEditor::PumpAudioProcessorEditor (PumpAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (PumpAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p),
      curveEditor (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    sourceChoice.attach (*this, s, "source", "SOURCE");
    sourceChoice.box.setTooltip ("Ce qui fait reagir le compresseur. AUTO : l'entree sidechain des qu'un son y arrive (kick d'une autre piste), sinon la piste "
                                 "elle-meme. Dans Ableton : menu Sidechain en haut du plugin");
    detectChoice.attach (*this, s, "detect", "DETECTION");
    detectChoice.box.setTooltip ("PEAK : reagit a chaque crete (kick, transitoires).  RMS : suit le volume moyen (plus doux, pour le bus)");
    compKnobs[0].attach (*this, s, "thresh", "THRESHOLD");
    compKnobs[1].attach (*this, s, "ratio", "RATIO");
    compKnobs[2].attach (*this, s, "attack", "ATTACK");
    compKnobs[3].attach (*this, s, "release", "RELEASE");
    compKnobs[4].attach (*this, s, "knee", "KNEE");
    compKnobs[5].attach (*this, s, "lookahead", "LOOKAHEAD");
    compKnobs[6].attach (*this, s, "makeup", "MAKEUP");

    detKnobs[0].attach (*this, s, "hpf", "HPF");
    detKnobs[1].attach (*this, s, "lpf", "LPF");
    listenToggle.attach (*this, s, "listen", "LISTEN");
    listenToggle.button.setTooltip ("Fait entendre le signal de detection filtre (pour regler HPF / LPF sur le kick)");

    trigChoice.attach (*this, s, "trig", "TRIGGER");
    trigChoice.box.setTooltip ("Ducking dessine. TEMPO : la courbe tourne en boucle calee sur Ableton.  MIDI : repart a chaque note recue.  "
                               "KICK : repart a chaque coup detecte (sidechain ou piste, voir KICK THR)");
    rateChoice.attach (*this, s, "rate", "RATE");
    rateChoice.box.setTooltip ("Duree de la courbe : 1/4 = une noire (un kick a chaque temps)");
    duckKnobs[0].attach (*this, s, "depth", "DEPTH");
    duckKnobs[1].attach (*this, s, "sens", "KICK THR");
    curveBox.addItemList (pump::DuckCurve::presetNames(), 1);
    curveBox.setTextWhenNothingSelected ("DESSINEE");
    curveBox.setTooltip ("Formes de courbe toutes pretes. Ensuite : glisser les points, clic = ajouter, double-clic = supprimer");
    curveBox.onChange = [this]
    {
        const int i = curveBox.getSelectedItemIndex();
        if (i >= 0 && i != processor.curvePreset.load())
        {
            processor.curve.loadPreset (i);
            processor.curvePreset.store (i);
        }
    };
    addAndMakeVisible (curveBox);
    styleLabel (curveLabel, "SHAPE", juce::Justification::centredLeft);
    addAndMakeVisible (curveLabel);

    mbandToggle.attach (*this, s, "mband", "MULTIBAND");
    mbandToggle.button.setTooltip ("Coupe le son en 3 bandes : chaque bande prend sa part de la reduction (ex. creuser seulement la basse sous le kick)");
    bandKnobs[0].attach (*this, s, "xlow", "LOW/MID");
    bandKnobs[1].attach (*this, s, "xhigh", "MID/HIGH");
    bandKnobs[2].attach (*this, s, "alow", "LOW");
    bandKnobs[3].attach (*this, s, "amid", "MID");
    bandKnobs[4].attach (*this, s, "ahigh", "HIGH");

    outKnobs[0].attach (*this, s, "mix", "MIX");
    outKnobs[1].attach (*this, s, "output", "OUTPUT");

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    addAndMakeVisible (curveEditor);
    setSize (1190, 660);
    timerCallback();
    startTimerHz (8);
}

PumpAudioProcessorEditor::~PumpAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PumpAudioProcessorEditor::timerCallback()
{
    auto get = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    const int trig = (int) get ("trig");
    duckKnobs[0].setActive (trig != 0);
    duckKnobs[1].setActive (trig == PumpAudioProcessor::trigKick);
    rateChoice.box.setEnabled (trig != 0);
    curveBox.setEnabled (trig != 0);
    const bool mb = get ("mband") > 0.5f;
    for (auto& k : bandKnobs)
        k.setActive (mb);
    const bool comp = get ("ratio") > 1.01f;
    for (int i : { 0, 2, 3, 4 })
        compKnobs[(size_t) i].setActive (comp);
    const int cp = processor.curvePreset.load();
    if (curveBox.getSelectedItemIndex() != cp)
        curveBox.setSelectedItemIndex (cp, juce::dontSendNotification);
}

void PumpAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "PUMP", "SIDECHAIN // COMPRESSOR");
    drawPanel (g, displayPanel.toFloat(), "PRESSURE");
    drawPanel (g, compPanel.toFloat(), "COMPRESSOR");
    drawPanel (g, detPanel.toFloat(), "DETECTOR");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawPanel (g, duckPanel.toFloat(), "DUCK");
    drawPanel (g, bandPanel.toFloat(), "MULTIBAND");
    drawSerialPlate (g, getLocalBounds(), "RVE-PM01 / V" + juce::String (JucePlugin_VersionString));
}

void PumpAudioProcessorEditor::resized()
{
    constexpr int kw = 70;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (190);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (16));
    area.removeFromTop (10);

    auto row = area.removeFromTop (160);
    compPanel = row.removeFromLeft (44 + 110 + 10 + 7 * kw);
    {
        auto r = panelInner (compPanel);
        auto left = r.removeFromLeft (110);
        sourceChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (6);
        detectChoice.setBounds (left.removeFromTop (44));
        r.removeFromLeft (10);
        layoutKnobs (r.withTrimmedTop (10), compKnobs, kw);
    }
    row.removeFromLeft (10);
    detPanel = row.removeFromLeft (44 + 100 + 10 + 2 * kw);
    {
        auto r = panelInner (detPanel);
        listenToggle.button.setBounds (r.removeFromLeft (100).withTrimmedTop (30).removeFromTop (28));
        r.removeFromLeft (10);
        layoutKnobs (r.withTrimmedTop (10), detKnobs, kw);
    }
    row.removeFromLeft (10);
    outPanel = row;
    {
        auto r = panelInner (outPanel).withTrimmedTop (10);
        layoutKnobs (r.withSizeKeepingCentre (2 * kw, r.getHeight()), outKnobs, kw);
    }
    area.removeFromTop (10);

    duckPanel = area.removeFromLeft (44 + 110 + 10 + 300 + 10 + 2 * kw);
    {
        auto r = panelInner (duckPanel);
        auto left = r.removeFromLeft (110);
        trigChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (4);
        rateChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (4);
        curveLabel.setBounds (left.removeFromTop (16));
        curveBox.setBounds (left.removeFromTop (26));
        r.removeFromLeft (10);
        curveEditor.setBounds (r.removeFromLeft (300).reduced (0, 4));
        r.removeFromLeft (10);
        layoutKnobs (r.withTrimmedTop (20), duckKnobs, kw);
    }
    area.removeFromLeft (10);
    bandPanel = area;
    {
        auto r = panelInner (bandPanel);
        mbandToggle.button.setBounds (r.removeFromLeft (110).withTrimmedTop (40).removeFromTop (28));
        r.removeFromLeft (10);
        layoutKnobs (r.withTrimmedTop (20), bandKnobs, kw);
    }
}
