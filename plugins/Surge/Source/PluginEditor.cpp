#include "PluginEditor.h"

using namespace ravie::ui;

void RiseDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto area = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (area);
    auto& s = processor.apvts;
    auto get = [&s] (const char* id) { return s.getRawParameterValue (id)->load(); };

    const int length = SurgeAudioProcessor::lengthBars ((int) get ("length"));
    const float curve = get ("curve");
    auto r = area.reduced (12.0f, 20.0f).withTrimmedRight (90.0f);

    // Grille : une ligne par temps, plus marquée à chaque mesure ; coups du roulement en bas
    const int beats = length * 4;
    for (int b = 0; b <= beats; ++b)
    {
        const float x = r.getX() + r.getWidth() * (float) b / (float) beats;
        g.setColour (b % 4 == 0 ? outlineStrong : outline);
        g.fillRect (juce::Rectangle<float> (x, r.getY(), 1.0f, r.getHeight()));
    }
    if (get ("rlevel") > 0.001f)
    {
        g.setColour (highlight.withAlpha (0.7f));
        for (double t = 0.0; t < beats - 1.0e-6;)
        {
            const float p = (float) (t / beats);
            const float x = r.getX() + r.getWidth() * p;
            g.fillRect (juce::Rectangle<float> (x - 1.0f, r.getBottom() - 10.0f, 2.0f, 10.0f));
            t += surge::rollDivision (p);
        }
    }

    // Courbes : volume (aire), filtre du souffle, hauteur
    const float from = get ("nfrom"), to = get ("nto"), range = get ("trange");
    juce::Path volume, cutoff, pitch;
    const int steps = (int) r.getWidth();
    for (int i = 0; i <= steps; ++i)
    {
        const float p = (float) i / (float) steps;
        const float sp = surge::shapeProgress (p, curve);
        const float x = r.getX() + (float) i;
        const float vol = 0.06f + 0.94f * sp;
        const float cut = from * std::pow (to / from, sp);
        const float cutNorm = std::log (cut / 50.0f) / std::log (20000.0f / 50.0f);
        const float pitchNorm = range * sp / 48.0f;
        if (i == 0)
        {
            volume.startNewSubPath (x, r.getBottom());
            cutoff.startNewSubPath (x, r.getBottom() - r.getHeight() * cutNorm);
            pitch.startNewSubPath (x, r.getBottom() - r.getHeight() * pitchNorm);
        }
        volume.lineTo (x, r.getBottom() - r.getHeight() * vol);
        cutoff.lineTo (x, r.getBottom() - r.getHeight() * cutNorm);
        pitch.lineTo (x, r.getBottom() - r.getHeight() * pitchNorm);
    }
    volume.lineTo (r.getRight(), r.getBottom());
    volume.closeSubPath();
    g.setColour (accentDim.withAlpha (0.8f));
    g.fillPath (volume);
    g.setColour (accentBright);
    g.strokePath (cutoff, juce::PathStrokeType (2.0f));
    g.setColour (highlight);
    g.strokePath (pitch, juce::PathStrokeType (1.5f));

    // Tête de lecture
    const float progress = processor.progress.load();
    if (progress >= 0.0f)
    {
        const float x = r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, progress);
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (x - 1.0f, r.getY(), 2.0f, r.getHeight()));
    }

    // Case IMPACT (s'allume au drop)
    auto impact = area.reduced (12.0f, 20.0f).removeFromRight (78.0f);
    g.setColour (accent.withAlpha (0.15f + 0.85f * flash));
    g.fillRect (impact);
    g.setColour (outlineStrong);
    g.drawRect (impact, 1.0f);
    g.setFont (monoFont (11.0f, true));
    g.setColour (flash > 0.3f ? background : text);
    g.drawText ("DROP", impact, juce::Justification::centred);

    g.setColour (outlineStrong);
    g.drawRect (area, 1.0f);
    g.setFont (monoFont (10.0f, true));
    g.setColour (text);
    auto top = area.reduced (12.0f, 4.0f).removeFromTop (13.0f);
    const bool autoMode = get ("trigger") > 0.5f;
    const int phrase = SurgeAudioProcessor::phraseBars ((int) get ("phrase"));
    juce::String status;
    const float pos = processor.phrasePosition.load();
    if (progress >= 0.0f && ! autoMode)
        status = "MONTEE AU CLAVIER : " + juce::String (juce::roundToInt (progress * 100.0f)) + " %";
    else if (autoMode && pos >= 0.0f)
    {
        const int bar = (int) pos + 1;
        const float toDrop = (float) phrase - pos;
        status = "AUTO : MESURE " + juce::String (bar) + " / " + juce::String (phrase) + "   DROP DANS " + juce::String (toDrop, 1) + " MESURES";
    }
    else
        status = autoMode ? "AUTO : LANCE LA LECTURE DANS ABLETON" : "MIDI : JOUE UNE NOTE (ELLE DONNE LA HAUTEUR DE DEPART)";
    g.drawText (status, top, juce::Justification::centredLeft);
    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    g.drawText ("[] VOLUME   / FILTRE   / HAUTEUR   | ROULEMENT", top.withTrimmedRight (90.0f), juce::Justification::centredRight);
    g.drawText (juce::String (length) + (length > 1 ? " MESURES" : " MESURE"), area.reduced (12.0f, 4.0f).removeFromBottom (12.0f), juce::Justification::centredRight);
}

//==============================================================================
SurgeAudioProcessorEditor::SurgeAudioProcessorEditor (SurgeAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (SurgeAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    triggerChoice.attach (*this, s, "trigger", "TRIGGER");
    triggerChoice.box.setTooltip ("AUTO : la montee remplit la fin de chaque phrase pendant la lecture, l'impact tombe sur le drop.  "
                                  "MIDI : une note lance la montee (et donne sa hauteur), la relacher la coupe.");
    lengthChoice.attach (*this, s, "length", "LENGTH");
    lengthChoice.box.setTooltip ("Duree de la montee, en mesures");
    phraseChoice.attach (*this, s, "phrase", "PHRASE");
    phraseChoice.box.setTooltip ("Mode AUTO : longueur d'une phrase. La montee occupe ses dernieres mesures, le drop tombe sur la mesure 1 de la suivante.");
    keyChoice.attach (*this, s, "key", "KEY");
    keyChoice.box.setTooltip ("Mode AUTO : note de depart de la supersaw");
    linkToggle.attach (*this, s, "link", "KEY LINK");
    linkToggle.button.setTooltip ("Mode AUTO : prend la tonalite envoyee par Anthem au lieu de KEY");
    curveKnob.attach (*this, s, "curve", "CURVE");
    impactKnobs[0].attach (*this, s, "ilevel", "LEVEL");
    impactKnobs[1].attach (*this, s, "idecay", "DECAY");
    noiseKnobs[0].attach (*this, s, "nlevel", "LEVEL");
    noiseKnobs[1].attach (*this, s, "nfrom", "FROM");
    noiseKnobs[2].attach (*this, s, "nto", "TO");
    noiseKnobs[3].attach (*this, s, "nreso", "RESO");
    toneKnobs[0].attach (*this, s, "tlevel", "LEVEL");
    toneKnobs[1].attach (*this, s, "trange", "RISE");
    toneKnobs[2].attach (*this, s, "tdetune", "DETUNE");
    motionKnobs[0].attach (*this, s, "rlevel", "ROLL");
    motionKnobs[1].attach (*this, s, "accel", "ACCEL");
    motionKnobs[2].attach (*this, s, "width", "WIDTH");
    outputKnob.attach (*this, s, "output", "OUTPUT");

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    setSize (1100, 610);
    startTimerHz (6);
}

SurgeAudioProcessorEditor::~SurgeAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SurgeAudioProcessorEditor::timerCallback()
{
    const bool autoMode = processor.apvts.getRawParameterValue ("trigger")->load() > 0.5f;
    phraseChoice.box.setEnabled (autoMode);
    keyChoice.box.setEnabled (autoMode);
    linkToggle.button.setEnabled (autoMode);
}

void SurgeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "SURGE", "TEMPO-SYNCED RISER // IMPACT");
    drawPanel (g, displayPanel.toFloat(), "RISE");
    drawPanel (g, triggerPanel.toFloat(), "TRIGGER");
    drawPanel (g, impactPanel.toFloat(), "IMPACT");
    drawPanel (g, noisePanel.toFloat(), "NOISE");
    drawPanel (g, tonePanel.toFloat(), "SUPERSAW");
    drawPanel (g, motionPanel.toFloat(), "MOTION");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawSerialPlate (g, getLocalBounds(), "RVE-SG01 / V" + juce::String (JucePlugin_VersionString));
}

void SurgeAudioProcessorEditor::resized()
{
    constexpr int kw = 74;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (190);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (16));
    area.removeFromTop (10);

    auto row = area.removeFromTop (146);
    triggerPanel = row.removeFromLeft (44 + 4 * 116 + 10 + 110 + 10 + kw);
    {
        auto r = panelInner (triggerPanel).withTrimmedTop (10);
        for (auto* c : { &triggerChoice, &lengthChoice, &phraseChoice, &keyChoice })
        {
            c->setBounds (r.removeFromLeft (110));
            r.removeFromLeft (6);
        }
        r.removeFromLeft (10);
        linkToggle.button.setBounds (r.removeFromLeft (110).withTrimmedTop (16).withHeight (28));
        r.removeFromLeft (10);
        curveKnob.setBounds (r.removeFromLeft (kw).withTrimmedTop (-10));
    }
    row.removeFromLeft (10);
    impactPanel = row;
    layoutKnobs (panelInner (impactPanel), impactKnobs, kw);
    area.removeFromTop (10);

    row = area;
    noisePanel = row.removeFromLeft (44 + 4 * kw);
    layoutKnobs (panelInner (noisePanel), noiseKnobs, kw);
    row.removeFromLeft (10);
    tonePanel = row.removeFromLeft (44 + 3 * kw);
    layoutKnobs (panelInner (tonePanel), toneKnobs, kw);
    row.removeFromLeft (10);
    motionPanel = row.removeFromLeft (44 + 3 * kw);
    layoutKnobs (panelInner (motionPanel), motionKnobs, kw);
    row.removeFromLeft (10);
    outPanel = row;
    outputKnob.setBounds (panelInner (outPanel).withSizeKeepingCentre (kw, panelInner (outPanel).getHeight()));
}
