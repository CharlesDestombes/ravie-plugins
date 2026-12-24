#include "PluginEditor.h"

using namespace ravie::ui;

//==============================================================================
void StepLevelEditor::timerCallback()
{
    const int ps = processor.playingStep.load();
    const auto v = processor.currentGate().getVersion();
    const int len = processor.getPatternLength();
    const bool st = processor.isStereoMode();
    if (ps != lastPlaying || v != lastVersion || len != lastLength || st != lastStereo)
    {
        lastPlaying = ps;
        lastVersion = v;
        lastLength = len;
        lastStereo = st;
        repaint();
    }
}

void StepLevelEditor::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto area = barsArea();
    const int length = processor.getPatternLength();
    const int playing = processor.playingStep.load();
    const bool stereo = processor.isStereoMode();
    const float w = area.getWidth() / (float) strobe::maxSteps;

    g.setColour (background);
    g.fillRect (area);
    for (float level : { 0.25f, 0.5f, 0.75f })
    {
        g.setColour (outline);
        g.drawHorizontalLine ((int) (area.getBottom() - level * area.getHeight()), area.getX(), area.getRight());
    }

    g.setFont (monoFont (9.0f, true));
    for (int i = 0; i < strobe::maxSteps; ++i)
    {
        const auto col = juce::Rectangle<float> (area.getX() + (float) i * w, area.getY(), w, area.getHeight());
        const bool active = i < length;
        const float v = processor.currentGate().get (i);

        if (i % 4 == 0 && i > 0)
        {
            g.setColour (outlineStrong);
            g.fillRect (juce::Rectangle<float> (col.getX() - 1.0f, area.getY(), 2.0f, area.getHeight()));
        }
        if (i == playing)
        {
            g.setColour (accent.withAlpha (0.15f));
            g.fillRect (col);
        }

        auto bar = col.reduced (2.0f, 0.0f);
        bar = bar.withTop (bar.getBottom() - v * bar.getHeight());
        const auto c = (stereo && i % 2 == 1) ? accentBright : accent;
        g.setColour (c.withAlpha (active ? 1.0f : 0.2f));
        g.fillRect (bar);
        if (v > 0.0f)
        {
            g.setColour (highlight.withAlpha (active ? 0.9f : 0.2f));
            g.fillRect (bar.withHeight (2.0f));
        }

        // Numéro + côté en mode stéréo
        auto num = juce::Rectangle<float> (col.getX(), 0.0f, w, 14.0f);
        if (i == playing)
        {
            g.setColour (accent);
            g.fillRect (num.reduced (1.0f, 0.0f));
        }
        g.setColour (i == playing ? highlight : (active ? (i % 4 == 0 ? text : textDim) : outline));
        g.drawText (stereo ? juce::String (i % 2 == 0 ? "L" : "R") : juce::String (i + 1), num, juce::Justification::centred);
    }

    g.setColour (outlineStrong);
    g.drawRect (area, 1.0f);

    // Libellés des rangées
    g.setFont (monoFont (10.0f, true));
    g.setColour (textDim);
    g.drawText ("LEVEL", juce::Rectangle<float> (0.0f, area.getY(), labelW - 10.0f, area.getHeight()), juce::Justification::centredRight);
    g.drawText ("RATCHET", ratchetRow().withX (0.0f).withWidth (labelW - 10.0f), juce::Justification::centredRight);
    g.drawText ("CHANCE", chanceRow().withX (0.0f).withWidth (labelW - 10.0f), juce::Justification::centredRight);

    // Ratchets et probabilités
    g.setFont (monoFont (9.0f, true));
    for (int i = 0; i < strobe::maxSteps; ++i)
    {
        const bool active = i < length;
        for (int row = 0; row < 2; ++row)
        {
            const auto r = row == 0 ? ratchetRow() : chanceRow();
            auto cell = juce::Rectangle<float> (r.getX() + (float) i * w, r.getY(), w, r.getHeight()).reduced (1.5f, 1.0f);
            const int ratchet = processor.currentGate().getRatchet (i);
            const float chance = processor.currentGate().getChance (i);
            const bool modified = row == 0 ? ratchet > 1 : chance < 0.999f;
            g.setColour (modified ? (row == 0 ? accent : accentDim.brighter (0.4f)) : panelLight);
            g.fillRect (cell);
            if (row == 1 && modified) // jauge de probabilité
            {
                g.setColour (accent);
                g.fillRect (cell.withWidth (cell.getWidth() * chance));
            }
            g.setColour ((modified ? highlight : textDim).withAlpha (active ? 1.0f : 0.3f));
            const auto label = row == 0 ? (ratchet > 1 ? "x" + juce::String (ratchet) : juce::String ("-"))
                                        : (modified ? juce::String (juce::roundToInt (chance * 100.0f)) : juce::String ("-"));
            g.drawText (label, cell, juce::Justification::centred);
        }
    }
}

int StepLevelEditor::stepAt (float x) const
{
    const auto area = columns();
    return juce::jlimit (0, strobe::maxSteps - 1, (int) ((x - area.getX()) / (area.getWidth() / (float) strobe::maxSteps)));
}

void StepLevelEditor::paintAt (juce::Point<float> p, bool toggle)
{
    const auto area = barsArea();
    const int i = stepAt (p.x);
    if (toggle)
    {
        if (i != lastToggled)
            processor.currentGate().set (i, processor.currentGate().get (i) > 0.0f ? 0.0f : 1.0f);
        lastToggled = i;
        return;
    }
    const float v = juce::jlimit (0.0f, 1.0f, (area.getBottom() - p.y) / area.getHeight());
    processor.currentGate().set (i, v < 0.04f ? 0.0f : v);
}

void StepLevelEditor::mouseDown (const juce::MouseEvent& e)
{
    lastToggled = -1;
    dragRow = 0;
    if (e.position.x < labelW)
        return;
    const int i = stepAt (e.position.x);
    const int dir = e.mods.isRightButtonDown() ? -1 : 1;
    if (ratchetRow().expanded (0.0f, 2.0f).contains (e.position))
    {
        // clic : x1 -> x2 -> x3 -> x4 -> x1 (clic droit : à l'envers)
        dragRow = 1;
        dragValue = (processor.currentGate().getRatchet (i) - 1 + dir + 4) % 4 + 1;
        processor.currentGate().setRatchet (i, dragValue);
        lastToggled = i;
        return;
    }
    if (chanceRow().expanded (0.0f, 2.0f).contains (e.position))
    {
        // clic : 100 -> 75 -> 50 -> 25 -> 100 %
        dragRow = 2;
        const int idx = juce::jlimit (0, 3, juce::roundToInt ((1.0f - processor.currentGate().getChance (i)) * 4.0f));
        dragValue = (idx + dir + 4) % 4;
        processor.currentGate().setChance (i, 1.0f - 0.25f * (float) dragValue);
        lastToggled = i;
        return;
    }
    paintAt (e.position, e.mods.isRightButtonDown());
}

void StepLevelEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragRow == 0)
    {
        if (e.mouseDownPosition.x >= labelW)
            paintAt (e.position, e.mods.isRightButtonDown());
        return;
    }
    // glisser sur une rangée : recopie la valeur choisie
    const int i = stepAt (e.position.x);
    if (i == lastToggled)
        return;
    lastToggled = i;
    if (dragRow == 1)
        processor.currentGate().setRatchet (i, dragValue);
    else
        processor.currentGate().setChance (i, 1.0f - 0.25f * (float) dragValue);
}

//==============================================================================
juce::Point<float> CurveEditor::toScreen (strobe::PumpCurve::Point p) const
{
    const auto r = plot();
    return { r.getX() + p.x * r.getWidth(), r.getBottom() - p.y * r.getHeight() };
}

strobe::PumpCurve::Point CurveEditor::fromScreen (juce::Point<float> s) const
{
    const auto r = plot();
    return { (s.x - r.getX()) / r.getWidth(), (r.getBottom() - s.y) / r.getHeight() };
}

int CurveEditor::hitPoint (juce::Point<float> s) const
{
    const auto& pts = processor.pump.getPoints();
    for (int i = 0; i < (int) pts.size(); ++i)
        if (toScreen (pts[(size_t) i]).getDistanceFrom (s) < 9.0f)
            return i;
    return -1;
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    dragging = hitPoint (e.position);
    if (dragging < 0 && plot().expanded (4.0f).contains (e.position))
        dragging = processor.pump.addPoint (fromScreen (e.position));
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging >= 0)
        processor.pump.movePoint (dragging, fromScreen (e.position));
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = hitPoint (e.position);
    if (i > 0)
        processor.pump.removePoint (i);
    dragging = -1;
}

void CurveEditor::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto r = plot();
    g.setColour (background);
    g.fillRect (getLocalBounds().toFloat());

    // Grille : 4 subdivisions
    for (int i = 1; i < 4; ++i)
    {
        g.setColour (outline);
        g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
    }

    // Courbe
    juce::Path path, fill;
    for (int px = 0; px <= (int) r.getWidth(); ++px)
    {
        const float x = (float) px / r.getWidth();
        const auto s = toScreen ({ x, processor.pump.evaluate (x) });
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

    // Points
    for (auto& p : processor.pump.getPoints())
    {
        const auto s = toScreen (p);
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre (s));
        g.setColour (background);
        g.drawRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre (s), 1.0f);
    }

    // Tête de lecture
    const float phase = processor.pumpPhase.load();
    if (phase >= 0.0f)
    {
        const auto s = toScreen ({ phase, processor.pump.evaluate (phase) });
        g.setColour (highlight.withAlpha (0.4f));
        g.drawVerticalLine ((int) s.x, r.getY(), r.getBottom());
        g.setColour (accent);
        g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (s));
    }

    g.setColour (outlineStrong);
    g.drawRect (getLocalBounds().toFloat(), 1.0f);
    g.setColour (textDim);
    g.setFont (monoFont (9.0f));
    g.drawText ("CLIC = AJOUTER  /  GLISSER = DEPLACER  /  DOUBLE-CLIC = SUPPRIMER", r.reduced (4.0f).removeFromBottom (12.0f), // en bas à droite : la courbe n'y passe presque jamais
                juce::Justification::bottomRight);
}

//==============================================================================
StrobeAudioProcessorEditor::StrobeAudioProcessorEditor (StrobeAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), steps (p), curve (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    gateKnobs[0].attach (*this, s, "length", "LENGTH");
    gateKnobs[1].attach (*this, s, "swing", "SWING");
    gateKnobs[2].attach (*this, s, "smooth", "SMOOTH");
    gateKnobs[3].attach (*this, s, "duty", "DUTY");
    gateKnobs[4].attach (*this, s, "depth", "DEPTH");
    gateKnobs[5].attach (*this, s, "split", "SPLIT");
    gateKnobs[5].slider.setTooltip ("Le gate ne hache que les frequences au-dessus de SPLIT : le bas du pad reste continu. FULL = tout le signal");
    pumpSourceChoice.attach (*this, s, "psource", "PUMP SOURCE");
    pumpSourceChoice.box.setTooltip ("SIDECHAIN : le pump suit le kick envoye dans l'entree sidechain du plugin (menu Sidechain d'Ableton)");
    steps.setTooltip ("Barres : clic/glisser = niveau, clic droit = on/off. RATCHET : clic = x1..x4. CHANCE : clic = 100/75/50/25 %");
    pumpKnobs[0].attach (*this, s, "pdepth", "PUMP");
    pumpKnobs[1].attach (*this, s, "mix", "MIX");
    pumpKnobs[2].attach (*this, s, "output", "OUTPUT");
    rateChoice.attach (*this, s, "rate", "GATE RATE");
    pumpRateChoice.attach (*this, s, "prate", "PUMP RATE");
    stereoToggle.attach (*this, s, "stereo", "L / R");
    gateModeChoice.attach (*this, s, "gmode", "GATE MODE");
    gateModeChoice.box.setTooltip ("VOLUME = le gate coupe le son. FILTER LP / HP = le gate ouvre et ferme un filtre (le son reste, il se transforme). "
                                   "PAN = les pas ouverts partent a droite, les fermes a gauche (DEPTH = largeur). CRUSH = les pas fermes perdent des bits");
    resoKnob.attach (*this, s, "greso", "RESO");
    resoKnob.slider.setTooltip ("Resonance du filtre en mode FILTER");
    for (int b = 0; b < StrobeAudioProcessor::numBanks; ++b)
    {
        auto& btn = bankButtons[(size_t) b];
        btn.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + b)));
        btn.setTooltip ("Motif " + btn.getButtonText() + " (change au debut du motif suivant). En MIDI : notes C-1 a G-1. Maj+clic : copie le motif affiche ici.");
        btn.onClick = [this, b]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown())
            {
                auto& src = processor.currentGate();
                auto& dst = processor.banks[(size_t) b];
                if (&src != &dst)
                {
                    dst.fromString (src.toString());
                    dst.modifiersFromString (src.modifiersToString());
                }
            }
            auto* prm = processor.apvts.getParameter ("bank");
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (b + 1)));
        };
        addAndMakeVisible (btn);
    }
    startTimerHz (10);

    const auto gateNames = strobe::GatePattern::presetNames();
    for (int i = 0; i < gateNames.size(); ++i)
    {
        auto* b = gatePresetButtons.add (new juce::TextButton (gateNames[i]));
        b->onClick = [this, i] { processor.currentGate().loadPreset (i); };
        addAndMakeVisible (b);
    }
    const auto curveNames = strobe::PumpCurve::presetNames();
    for (int i = 0; i < curveNames.size(); ++i)
    {
        auto* b = curvePresetButtons.add (new juce::TextButton (curveNames[i]));
        b->onClick = [this, i] { processor.pump.loadPreset (i); };
        addAndMakeVisible (b);
    }

    addAndMakeVisible (steps);
    addAndMakeVisible (curve);
    setSize (1220, 726);
}

StrobeAudioProcessorEditor::~StrobeAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void StrobeAudioProcessorEditor::timerCallback()
{
    const int playingB = processor.playingBank.load();
    const int selectedB = juce::jlimit (1, StrobeAudioProcessor::numBanks, (int) processor.apvts.getRawParameterValue ("bank")->load()) - 1;
    const int gateMode = (int) processor.apvts.getRawParameterValue ("gmode")->load();
    resoKnob.setActive (gateMode == 1 || gateMode == 2);
    if (playingB == shownBank && selectedB == shownSelected)
        return;
    shownBank = playingB;
    shownSelected = selectedB;
    for (int b = 0; b < StrobeAudioProcessor::numBanks; ++b)
        bankButtons[(size_t) b].setColour (juce::TextButton::buttonColourId,
                                           b == playingB ? colours::accent : (b == selectedB ? colours::accentDim : colours::panelLight));
    steps.repaint();
}

void StrobeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "STROBE", "TRANCE GATE // HAND-DRAWN PUMP");
    drawPanel (g, gatePanel.toFloat(), "GATE");
    drawPanel (g, pumpPanel.toFloat(), "PUMP CURVE");
    drawPanel (g, controlPanel.toFloat(), "CONTROLS");
    drawSerialPlate (g, getLocalBounds(), "RVE-ST01 / V" + juce::String (JucePlugin_VersionString));
}

void StrobeAudioProcessorEditor::resized()
{
    constexpr int kw = 76;
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (56);

    gatePanel = area.removeFromTop (280);
    {
        auto r = gatePanel.reduced (22, 10).withTrimmedTop (16);
        auto buttons = r.removeFromTop (26);
        for (auto* b : gatePresetButtons)
            b->setBounds (buttons.removeFromLeft (92).reduced (2, 0));
        for (int b = StrobeAudioProcessor::numBanks; --b >= 0;)
            bankButtons[(size_t) b].setBounds (buttons.removeFromRight (34).reduced (2, 0));
        r.removeFromTop (6);
        steps.setBounds (r);
    }
    area.removeFromTop (10);

    pumpPanel = area.removeFromLeft (470);
    {
        auto r = pumpPanel.reduced (22, 10).withTrimmedTop (16);
        auto buttons = r.removeFromBottom (26);
        for (auto* b : curvePresetButtons)
            b->setBounds (buttons.removeFromLeft (84).reduced (2, 0));
        r.removeFromBottom (6);
        curve.setBounds (r);
    }
    area.removeFromLeft (10);

    controlPanel = area;
    auto r = controlPanel.reduced (22, 8).withTrimmedTop (18);
    auto top = r.removeFromTop (r.getHeight() / 2);
    {
        auto col = top.removeFromLeft (100);
        rateChoice.setBounds (col.withTrimmedTop (16));
        top.removeFromLeft (6);
        layoutKnobs (top, gateKnobs, kw);
    }
    {
        auto col = r.removeFromLeft (100);
        col.removeFromTop (16);
        pumpRateChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (8);
        pumpSourceChoice.setBounds (col.removeFromTop (44));
        r.removeFromLeft (6);
        layoutKnobs (r.removeFromLeft (3 * kw), pumpKnobs, kw);
        r.removeFromLeft (10);
        stereoToggle.button.setBounds (r.removeFromLeft (100).withTrimmedTop (26).withHeight (28));
        r.removeFromLeft (10);
        gateModeChoice.setBounds (r.removeFromLeft (110).withTrimmedTop (16));
        resoKnob.setBounds (r.removeFromLeft (kw));
    }
}
