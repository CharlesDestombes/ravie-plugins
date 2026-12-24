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
        if (get ("rollmode") > 0.5f)
        {
            // GRID : les coups dessinés dans chacun des 16 pas
            const float stepW = r.getWidth() / (float) surge::numRollSteps;
            for (int st = 0; st < surge::numRollSteps; ++st)
            {
                const int hits = surge::hitsForState (processor.getRollStep (st));
                const float h = 6.0f + 3.0f * (float) std::log2 ((float) juce::jmax (1, hits));
                for (int k = 0; k < hits; ++k)
                {
                    const float x = r.getX() + stepW * ((float) st + (float) k / (float) hits);
                    g.fillRect (juce::Rectangle<float> (x - 0.5f, r.getBottom() - h, hits > 4 ? 1.0f : 2.0f, h));
                }
            }
        }
        else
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
        status = "AUTO : MESURE " + juce::String (bar) + " / " + juce::String (phrase)
                 + (processor.phraseArmed.load() ? "   DROP DANS " + juce::String (toDrop, 1) + " MESURES" : juce::String ("   PAS DE MONTEE SUR CETTE PHRASE"));
    }
    else
        status = autoMode ? "AUTO : LANCE LA LECTURE DANS ABLETON" : "MIDI : JOUE UNE NOTE (ELLE DONNE LA HAUTEUR DE DEPART)";
    g.drawText (status, top, juce::Justification::centredLeft);
    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    g.drawText ("[] VOLUME   / FILTRE DU SOUFFLE   / HAUTEUR   | COUPS DU ROULEMENT", top.withTrimmedRight (90.0f), juce::Justification::centredRight);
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
                                  "MIDI NOTE : une note lance la montee (et donne sa hauteur), la relacher la coupe.");
    lengthChoice.attach (*this, s, "length", "RISE LENGTH");
    lengthChoice.box.setTooltip ("Duree de la montee, en mesures. La grille du roulement s'etale sur cette duree.");
    phraseChoice.attach (*this, s, "phrase", "DROP EVERY");
    phraseChoice.box.setTooltip ("Mode AUTO : un drop toutes les 8, 16 ou 32 mesures. La montee occupe les dernieres mesures, l'impact tombe sur la mesure 1 suivante.");
    keyChoice.attach (*this, s, "key", "START NOTE");
    keyChoice.box.setTooltip ("Mode AUTO : note de depart de la supersaw");
    linkToggle.attach (*this, s, "link", "KEY LINK");
    linkToggle.button.setTooltip ("Mode AUTO : prend la tonalite envoyee par Anthem au lieu de START NOTE");
    curveKnob.attach (*this, s, "curve", "BUILD CURVE");
    impactKnobs[0].attach (*this, s, "ilevel", "LEVEL");
    impactKnobs[1].attach (*this, s, "idecay", "LENGTH");
    noiseKnobs[0].attach (*this, s, "nlevel", "LEVEL");
    noiseKnobs[1].attach (*this, s, "nfrom", "START HZ");
    noiseKnobs[2].attach (*this, s, "nto", "END HZ");
    noiseKnobs[3].attach (*this, s, "nreso", "RESO");
    toneKnobs[0].attach (*this, s, "tlevel", "LEVEL");
    toneKnobs[1].attach (*this, s, "trange", "PITCH UP");
    toneKnobs[2].attach (*this, s, "tdetune", "DETUNE");
    detuneTypeChoice.attach (*this, s, "tdtype", "DETUNE TYPE");
    detuneTypeChoice.box.setTooltip ("CLASSIC : dents de scie regulierement espacees (son d'origine).  JP : ecarts irreguliers du Roland JP-8000, "
                                     "la nappe trance dense qui ne tourne pas en rond");
    motionKnobs[0].attach (*this, s, "accel", "TREMOLO");
    motionKnobs[1].attach (*this, s, "width", "WIDTH");
    rollKnobs[0].attach (*this, s, "rlevel", "LEVEL");
    rollKnobs[1].attach (*this, s, "rpitch", "PITCH");
    rollKnobs[2].attach (*this, s, "rdecay", "DECAY");
    rollKnobs[3].attach (*this, s, "rbuild", "BUILD");
    outputKnob.attach (*this, s, "output", "OUTPUT");
    fallKnob.attach (*this, s, "flevel", "FALL");
    fallLengthChoice.attach (*this, s, "flength", "FALL LENGTH");
    fallLengthChoice.box.setTooltip ("Duree de la descente apres l'impact (souffle qui se referme + grave qui plonge)");
    skipKnob.attach (*this, s, "skip", "SKIP");
    everyChoice.attach (*this, s, "everyn", "RISE");
    everyChoice.box.setTooltip ("Mode AUTO : une montee a chaque phrase, une phrase sur 2 ou une sur 4 (comptees apres SKIP)");
    armedToggle.attach (*this, s, "armed", "ARMED");
    armedToggle.button.setTooltip ("Mode AUTO : eteint, aucune montee ne demarre. A automatiser dans Ableton pour choisir les drops a la main.");

    // Roulement : mode, grille, motifs
    rollMode = std::make_unique<SegmentedChoice> (*s.getParameter ("rollmode"), 2);
    addAndMakeVisible (*rollMode);
    styleLabel (rollModeLabel, "ROLL MODE", juce::Justification::centredLeft);
    rollModeLabel.setTooltip ("RAMP : le roulement accelere tout seul.  GRID : tu dessines ou tombent les coups, pas par pas.");
    addAndMakeVisible (rollModeLabel);

    StepStateRow::Model m;
    m.getState = [&p] (int i) { return p.getRollStep (i); };
    m.setState = [&p] (int i, int st) { p.setRollStep (i, st); };
    m.getVersion = [&p]
    {
        uint32_t v = p.apvts.getRawParameterValue ("rollmode")->load() > 0.5f ? 1u : 0u;
        for (int i = 0; i < surge::numRollSteps; ++i)
            v = v * 7u + (uint32_t) p.getRollStep (i);
        return v;
    };
    m.getLength = [] { return surge::numRollSteps; };
    m.playingStep = &p.rollStep;
    m.numSteps = surge::numRollSteps;
    m.stateNames = { "", "x1", "x2", "x4", "x8", "x16" };
    m.rowLabel = "STEPS";
    rollGrid = std::make_unique<StepStateRow> (std::move (m));
    addAndMakeVisible (*rollGrid);

    patternBox.setTextWhenNothingSelected ("PATTERNS...");
    patternBox.setTooltip ("Motifs tout faits pour la grille du roulement (passe en GRID)");
    const auto& patterns = SurgeAudioProcessor::rollPatterns();
    for (int i = 0; i < (int) patterns.size(); ++i)
        patternBox.addItem (patterns[(size_t) i].name, i + 1);
    patternBox.onChange = [this]
    {
        const int id = patternBox.getSelectedId();
        if (id > 0)
            processor.applyRollPattern (id - 1);
        patternBox.setSelectedId (0, juce::dontSendNotification);
    };
    addAndMakeVisible (patternBox);

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    setSize (1340, 790);
    timerCallback();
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
    everyChoice.box.setEnabled (autoMode);
    armedToggle.button.setEnabled (autoMode);
    skipKnob.setActive (autoMode);
    fallLengthChoice.box.setEnabled (processor.apvts.getRawParameterValue ("flevel")->load() > 0.001f);

    // Grille : pleine en GRID, estompée en RAMP (un clic dessus passe en GRID)
    const bool grid = processor.apvts.getRawParameterValue ("rollmode")->load() > 0.5f;
    rollGrid->setAlpha (grid ? 1.0f : 0.4f);
    const int length = SurgeAudioProcessor::lengthBars ((int) processor.apvts.getRawParameterValue ("length")->load());
    static const char* stepNames[] = { "1 DOUBLE-CROCHE", "1 CROCHE", "1 TEMPS", "2 TEMPS", "1 MESURE" };
    const int li = length <= 1 ? 0 : length == 2 ? 1 : length == 4 ? 2 : length == 8 ? 3 : 4;
    const auto help = grid ? juce::String ("1 PAS = ") + stepNames[li] + "  |  CLIC : x1 > x2 > x4 > x8 > x16 > OFF  |  GLISSER : RECOPIER"
                           : juce::String ("RAMP : LE ROULEMENT ACCELERE TOUT SEUL  |  CLIQUE UN PAS OU CHOISIS UN MOTIF POUR LE DESSINER");
    if (help != rollHelp)
    {
        rollHelp = help;
        repaint (rollHelpArea);
    }
}

void SurgeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "SURGE", "TEMPO-SYNCED RISER // IMPACT");
    drawPanel (g, displayPanel.toFloat(), "RISE");
    drawPanel (g, triggerPanel.toFloat(), "TRIGGER");
    drawPanel (g, impactPanel.toFloat(), "IMPACT ON THE DROP");
    drawPanel (g, noisePanel.toFloat(), "NOISE SWEEP");
    drawPanel (g, tonePanel.toFloat(), "SUPERSAW RISE");
    drawPanel (g, motionPanel.toFloat(), "MOTION");
    drawPanel (g, rollPanel.toFloat(), "SNARE ROLL");
    g.setFont (monoFont (10.0f));
    g.setColour (colours::textDim);
    g.drawText (rollHelp, rollHelpArea, juce::Justification::centredLeft);
    drawPanel (g, dropsPanel.toFloat(), "WHICH DROPS");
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

    // Roulement : [RAMP|GRID] + motifs | grille de 16 pas + aide | 4 potards
    rollPanel = area.removeFromTop (170);
    {
        auto r = panelInner (rollPanel).withTrimmedTop (4);
        auto knobs = r.removeFromRight (4 * kw);
        layoutKnobs (knobs.withTrimmedTop (6), rollKnobs, kw);
        r.removeFromRight (16);
        auto left = r.removeFromLeft (150);
        rollModeLabel.setBounds (left.removeFromTop (16));
        rollMode->setBounds (left.removeFromTop (34));
        left.removeFromTop (14);
        patternBox.setBounds (left.removeFromTop (28));
        r.removeFromLeft (14);
        rollHelpArea = r.removeFromBottom (18);
        rollGrid->setBounds (r.withTrimmedBottom (4));
    }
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
    {
        auto r = panelInner (impactPanel);
        layoutKnobs (r.removeFromLeft (2 * kw), impactKnobs, kw);
        r.removeFromLeft (10);
        fallKnob.setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (10);
        fallLengthChoice.setBounds (r.removeFromLeft (110).withTrimmedTop (10));
    }
    area.removeFromTop (10);

    row = area;
    noisePanel = row.removeFromLeft (44 + 4 * kw);
    layoutKnobs (panelInner (noisePanel), noiseKnobs, kw);
    row.removeFromLeft (10);
    tonePanel = row.removeFromLeft (44 + 3 * kw + 10 + 100);
    layoutKnobs (panelInner (tonePanel), toneKnobs, kw);
    detuneTypeChoice.setBounds (panelInner (tonePanel).removeFromRight (100).withTrimmedTop (10));
    row.removeFromLeft (10);
    motionPanel = row.removeFromLeft (44 + 2 * kw);
    layoutKnobs (panelInner (motionPanel), motionKnobs, kw);
    row.removeFromLeft (10);
    dropsPanel = row.removeFromLeft (44 + kw + 10 + 110);
    {
        auto r = panelInner (dropsPanel);
        skipKnob.setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (10);
        auto col = r.removeFromLeft (110).withTrimmedTop (10);
        everyChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (10);
        armedToggle.button.setBounds (col.removeFromTop (28));
    }
    row.removeFromLeft (10);
    outPanel = row;
    outputKnob.setBounds (panelInner (outPanel).withSizeKeepingCentre (kw, panelInner (outPanel).getHeight()));
}
