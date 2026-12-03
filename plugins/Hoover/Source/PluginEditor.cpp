#include "PluginEditor.h"
#include "Presets.h"

using namespace ravie::ui;

namespace
{
constexpr int kw = 70;
constexpr int rowH = 132;
} // namespace

void ScopeView::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (r);

    // Grille
    g.setColour (outline);
    for (int i = 1; i < 8; ++i)
        g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 8.0f), r.getY(), r.getBottom());
    for (int i = 1; i < 4; ++i)
        g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
    g.setColour (outlineStrong);
    g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());

    // Signal : on cherche un passage par zéro montant pour une image stable
    constexpr int window = 700, history = 1400;
    const int w = processor.scopeWrite.load();
    auto at = [&] (int back) { return processor.scope[(size_t) ((w - back + HooverAudioProcessor::scopeSize * 2) % HooverAudioProcessor::scopeSize)]; };
    int start = history;
    for (int k = history; k > window; --k)
        if (at (k) <= 0.0f && at (k - 1) > 0.0f)
        {
            start = k;
            break;
        }
    float maxAbs = 0.05f;
    for (int k = 0; k < window; ++k)
        maxAbs = juce::jmax (maxAbs, std::abs (at (start - k)));
    const float scale = 0.42f / juce::jmax (0.25f, maxAbs);

    juce::Path path;
    for (int k = 0; k < window; ++k)
    {
        const float x = r.getX() + r.getWidth() * (float) k / (float) (window - 1);
        const float y = r.getCentreY() - at (start - k) * scale * r.getHeight();
        if (k == 0)
            path.startNewSubPath (x, y);
        else
            path.lineTo (x, y);
    }
    g.setColour (accent.withAlpha (0.35f));
    g.strokePath (path, juce::PathStrokeType (5.0f));
    g.setColour (accentBright);
    g.strokePath (path, juce::PathStrokeType (1.6f));

    // Son en cours
    const int index = processor.getPresetIndex();
    const auto& presets = hoover::factoryPresets();
    juce::String style = "CUSTOM";
    if (index >= 0 && index < (int) presets.size())
        style = presets[(size_t) index].style < 0 ? juce::String ("INIT") : hoover::styleNames()[presets[(size_t) index].style];
    else if (processor.getPresetName().startsWith ("DICE"))
        style = "DICE";
    auto info = r.reduced (14.0f, 10.0f);
    g.setFont (monoFont (26.0f, true));
    const float nameW = juce::jmin (info.getWidth(), (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), processor.getPresetName()) + 16.0f);
    g.setColour (background.withAlpha (0.75f));
    g.fillRect (info.withSize (nameW, 50.0f).translated (-6.0f, -4.0f));
    g.setColour (highlight);
    g.setFont (monoFont (26.0f, true));
    g.drawText (processor.getPresetName(), info.removeFromTop (30.0f), juce::Justification::topLeft, true);
    g.setColour (accentBright);
    g.setFont (monoFont (12.0f, true));
    g.drawText (style, info.removeFromTop (18.0f), juce::Justification::topLeft);

    // Voix actives, LFO
    auto bottom = r.reduced (14.0f, 10.0f).removeFromBottom (14.0f);
    g.setColour (textDim);
    g.setFont (monoFont (10.0f, true));
    g.drawText ("VOICES " + juce::String (processor.voicesActive.load()), bottom.removeFromLeft (100.0f), juce::Justification::centredLeft);
    g.drawText ("LFO", bottom.removeFromLeft (34.0f), juce::Justification::centredLeft);
    auto bar = bottom.removeFromLeft (120.0f).reduced (0.0f, 3.0f);
    g.setColour (outline);
    g.fillRect (bar);
    const float lfo = juce::jlimit (-1.0f, 1.0f, processor.lfoDisplay.load());
    g.setColour (accent);
    const float cx = bar.getCentreX();
    g.fillRect (juce::Rectangle<float> (juce::jmin (cx, cx + lfo * bar.getWidth() * 0.5f), bar.getY(), std::abs (lfo) * bar.getWidth() * 0.5f, bar.getHeight()));

    g.setColour (outlineStrong);
    g.drawRect (r, 1.0f);
}

//==============================================================================
HooverAudioProcessorEditor::HooverAudioProcessorEditor (HooverAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), scopeView (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;

    auto attachAll = [&] (auto& knobs, std::initializer_list<std::pair<const char*, const char*>> specs)
    {
        size_t i = 0;
        for (auto& [id, name] : specs)
            knobs[i++].attach (*this, s, id, name);
    };
    attachAll (oscKnobs, { { "shape", "SHAPE" }, { "pw", "WIDTH" }, { "pwm", "PWM" }, { "unison", "UNISON" }, { "detune", "DETUNE" },
                           { "width", "STEREO" }, { "sub", "SUB" }, { "fm", "FM" }, { "sync", "SYNC" }, { "noise", "NOISE" } });
    attachAll (pitchKnobs, { { "glide", "GLIDE" }, { "bend", "BEND" }, { "pstart", "START" }, { "ptime", "TIME" }, { "fall", "FALL" } });
    attachAll (filterKnobs, { { "cutoff", "CUTOFF" }, { "reso", "RESO" }, { "keytrack", "KEY" }, { "envamt", "ENV" } });
    attachAll (modKnobs, { { "mattack", "ATTACK" }, { "mdecay", "DECAY" }, { "msustain", "SUSTAIN" }, { "mrelease", "RELEASE" },
                           { "syncenv", "> SYNC" }, { "fmenv", "> FM" } });
    attachAll (lfoKnobs, { { "lfohz", "RATE" }, { "lfopitch", "> PITCH" }, { "lfocut", "> CUT" }, { "lfopw", "> WIDTH" },
                           { "lfosyn", "> SYNC" }, { "lfofade", "FADE IN" } });
    attachAll (ampKnobs, { { "attack", "ATTACK" }, { "decay", "DECAY" }, { "sustain", "SUSTAIN" }, { "release", "RELEASE" }, { "velsens", "VELO" },
                           { "level", "LEVEL" } });
    attachAll (driveKnobs, { { "drive", "DRIVE" }, { "dtone", "TONE" }, { "dmix", "MIX" } });
    attachAll (outKnobs, { { "chorus", "CHORUS" }, { "output", "OUTPUT" } });

    modeChoice.attach (*this, s, "mode", "VOICE");
    subOctChoice.attach (*this, s, "suboct", "SUB OCT");
    ratioChoice.attach (*this, s, "ratio", "FM RATIO");
    lfoWaveChoice.attach (*this, s, "lfowave", "WAVE");
    lfoRateChoice.attach (*this, s, "lforate", "SYNC");
    filterChoice.attach (*this, s, "ftype", "TYPE");
    driveChoice.attach (*this, s, "dtype", "TYPE");
    lfo2WaveChoice.attach (*this, s, "lfo2wave", "WAVE");
    lfo2RateChoice.attach (*this, s, "lfo2rate", "SYNC");
    lfo2DestChoice.attach (*this, s, "lfo2dst", "DEST");
    wheelChoice.attach (*this, s, "wheeldst", "MOD WHEEL");
    pressChoice.attach (*this, s, "pressdst", "AFTERTOUCH");
    trillChoice.attach (*this, s, "trill", "TRILL");
    attachAll (moreKnobs, { { "lfo2hz", "RATE" }, { "lfo2amt", "AMOUNT" }, { "lfofm", "LFO>FM" }, { "pwenv", "ENV>WIDTH" }, { "trillst", "INTERVAL" } });
    linkToggle.attach (*this, s, "link", "KEY LINK");
    osc2WaveChoice.attach (*this, s, "osc2wave", "WAVE");
    chordChoice.attach (*this, s, "chord", "CHORD");
    lfoTrigChoice.attach (*this, s, "lfotrig", "LFO TRIG");
    delayTimeChoice.attach (*this, s, "dlytime", "DELAY");
    attachAll (osc2Knobs, { { "osc2lvl", "LEVEL" }, { "osc2oct", "OCTAVE" }, { "osc2semi", "SEMI" }, { "osc2fine", "FINE" } });
    attachAll (extraKnobs, { { "penv", "ENV>PITCH" }, { "fdrive", "FLT DRIVE" }, { "velcut", "VEL>CUT" } });
    attachAll (fxKnobs, { { "dlyfb", "FEEDBACK" }, { "dlymix", "DLY MIX" }, { "revsize", "SIZE" }, { "revmix", "REV MIX" } });
    osc2Knobs[0].slider.setTooltip ("Niveau de la 2e couche d'oscillateurs (OFF = son d'origine). Une octave dessous = le gros hoover");
    osc2WaveChoice.box.setTooltip ("Forme de l'OSC 2 : SAW, HOOVER, PULSE (suit WIDTH) ou SQUARE");
    chordChoice.box.setTooltip ("Une touche joue un accord : octave, quinte, mineur, majeur... (marche aussi en MONO / LEGATO, avec glide)");
    lfoTrigChoice.box.setTooltip ("KEY : le LFO repart du debut a chaque nouvelle note (LFO en FREE seulement)");
    extraKnobs[0].slider.setTooltip ("L'enveloppe de modulation tire la hauteur : + monte, - plonge (whoop, zap)");
    extraKnobs[1].slider.setTooltip ("Sature le son avant le filtre : la resonance crie plus, le bas grossit");
    extraKnobs[2].slider.setTooltip ("Velocite vers le filtre : jouer doucement assombrit, fort = la coupure reglee");
    delayTimeChoice.box.setTooltip ("Delay ping-pong cale sur le tempo (1/8D = le pointe classique)");
    lfo2DestChoice.box.setTooltip ("Ce que module le LFO 2 : hauteur, filtre, largeur d'impulsion, sync ou FM");
    wheelChoice.box.setTooltip ("Ce que fait la molette de modulation : vibrato, ouverture du filtre, sync ou FM");
    pressChoice.box.setTooltip ("Ce que fait l'aftertouch (pression sur les touches, Push) : vibrato, filtre, sync ou FM");
    trillChoice.box.setTooltip ("Alarme / sirene : la hauteur alterne entre la note et la note + INTERVAL, calee sur le tempo");
    moreKnobs[4].slider.setTooltip ("Intervalle du TRILL en demi-tons (5 = la quarte des alarmes gabber, -12 = octave en dessous)");
    moreKnobs[2].slider.setTooltip ("Le LFO principal module aussi la FM : grain metallique qui bouge");
    moreKnobs[3].slider.setTooltip ("L'enveloppe de modulation fait bouger la largeur d'impulsion (forme HOOVER et PULSE)");
    linkToggle.button.setTooltip ("Suit la gamme envoyee par Anthem : chaque note jouee est ramenee sur la note de la gamme la plus proche");

    // Sons d'usine, rangés par style
    addAndMakeVisible (presetBox);
    presetBox.setTooltip ("Sons d'usine ranges par style : hardcore, gabber, tekno");
    const auto& presets = hoover::factoryPresets();
    presetBox.addItem (presets[0].name, 1);
    for (int st = 0; st < hoover::numStyles; ++st)
    {
        presetBox.addSectionHeading (hoover::styleNames()[st]);
        for (int i = 0; i < (int) presets.size(); ++i)
            if (presets[(size_t) i].style == st)
                presetBox.addItem (presets[(size_t) i].name, i + 1);
    }
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
            processor.loadFactoryPreset (id - 1);
    };
    auto step = [this] (int dir)
    {
        const int count = (int) hoover::factoryPresets().size();
        const int cur = juce::jmax (0, processor.getPresetIndex());
        processor.loadFactoryPreset ((cur + dir + count) % count);
    };
    prevButton.onClick = [step] { step (-1); };
    nextButton.onClick = [step] { step (1); };
    prevButton.setTooltip ("Son d'usine precedent");
    nextButton.setTooltip ("Son d'usine suivant");
    for (auto* b : { &prevButton, &nextButton })
        addAndMakeVisible (b);

    styleLabel (presetLabel, "FACTORY SOUND", juce::Justification::centredLeft);
    styleLabel (diceLabel, "DICE", juce::Justification::centredLeft);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (diceLabel);
    for (int st = 0; st < 3; ++st)
    {
        auto& b = diceButtons[(size_t) st];
        b.setButtonText (hoover::styleNames()[st]);
        b.setTooltip ("Tire un son au hasard dans l'esprit " + hoover::styleNames()[st].toLowerCase() + " (a partir d'un son d'usine, puis mute)");
        b.onClick = [this, st] { processor.diceStyle (st); };
        addAndMakeVisible (b);
    }

    addAndMakeVisible (scopeView);

    keyboard.setLowestVisibleKey (48);
    keyboard.setKeyWidth (22.0f);
    keyboard.setWantsKeyboardFocus (false);
    keyboard.setScrollButtonsVisible (true);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffcfcfd4));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, colours::background);
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, colours::background);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, colours::accentBright.withAlpha (0.35f));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, colours::accent);
    keyboard.setColour (juce::MidiKeyboardComponent::textLabelColourId, colours::outlineStrong);
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, colours::panelLight);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, colours::accent);
    addAndMakeVisible (keyboard);

    refreshPresetBox();
    startTimerHz (10);
    setSize (1560, 948);
}

HooverAudioProcessorEditor::~HooverAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void HooverAudioProcessorEditor::refreshPresetBox()
{
    const int index = processor.getPresetIndex();
    const auto name = processor.getPresetName();
    if (index == shownIndex && name == shownName)
        return;
    shownIndex = index;
    shownName = name;
    if (index >= 0)
        presetBox.setSelectedId (index + 1, juce::dontSendNotification);
    else
        presetBox.setText (name, juce::dontSendNotification);
}

void HooverAudioProcessorEditor::timerCallback()
{
    refreshPresetBox();
    lfoKnobs[0].setActive ((int) processor.apvts.getRawParameterValue ("lforate")->load() == 0);
    moreKnobs[0].setActive ((int) processor.apvts.getRawParameterValue ("lfo2rate")->load() == 0);
    moreKnobs[4].setActive ((int) processor.apvts.getRawParameterValue ("trill")->load() > 0);
    const bool osc2On = processor.apvts.getRawParameterValue ("osc2lvl")->load() > 0.005f;
    for (int i = 1; i < 4; ++i)
        osc2Knobs[(size_t) i].setActive (osc2On);
    fxKnobs[0].setActive (processor.apvts.getRawParameterValue ("dlymix")->load() > 0.005f);
    fxKnobs[2].setActive (processor.apvts.getRawParameterValue ("revmix")->load() > 0.005f);
    oscKnobs[1].setActive (processor.apvts.getRawParameterValue ("shape")->load() > 0.02f);
    oscKnobs[2].setActive (processor.apvts.getRawParameterValue ("shape")->load() > 0.02f);
    driveKnobs[1].setActive (processor.apvts.getRawParameterValue ("drive")->load() > 0.005f);
    driveKnobs[2].setActive (processor.apvts.getRawParameterValue ("drive")->load() > 0.005f);
}

void HooverAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "HOOVER", "HARDCORE // GABBER // TEKNO LEADS");
    drawPanel (g, soundPanel.toFloat(), "SOUND");
    drawPanel (g, scopePanel.toFloat(), "SCOPE");
    drawPanel (g, oscPanel.toFloat(), "OSCILLATORS");
    drawPanel (g, pitchPanel.toFloat(), "VOICE / PITCH");
    drawPanel (g, filterPanel.toFloat(), "FILTER");
    drawPanel (g, modPanel.toFloat(), "MOD ENV");
    drawPanel (g, lfoPanel.toFloat(), "LFO");
    drawPanel (g, ampPanel.toFloat(), "AMP");
    drawPanel (g, drivePanel.toFloat(), "DRIVE");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawPanel (g, keysPanel.toFloat(), "PLAY");
    drawPanel (g, lfo2Panel.toFloat(), "LFO 2");
    drawPanel (g, matrixPanel.toFloat(), "MOD+");
    drawPanel (g, perfPanel.toFloat(), "PERFORM");
    drawPanel (g, osc2Panel.toFloat(), "OSC 2");
    drawPanel (g, extraPanel.toFloat(), "CHORD / MOD");
    drawPanel (g, fxPanel.toFloat(), "DELAY / REVERB");

    // Aide sous les dés
    auto hint = soundPanel.reduced (22, 10).removeFromBottom (18);
    g.setColour (colours::textDim);
    g.setFont (monoFont (10.0f));
    g.drawText ("CLAVIER : CLIQUE POUR ECOUTER   //   MOLETTE MOD = VIBRATO   //   PITCH BEND = +/- BEND", hint,
                juce::Justification::centredLeft);
    drawSerialPlate (g, getLocalBounds(), "RVE-HV01 / V" + juce::String (JucePlugin_VersionString));
}

void HooverAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (56);

    // --- Ligne du haut : sons + oscilloscope ---------------------------------
    auto top = area.removeFromTop (150);
    soundPanel = top.removeFromLeft (640);
    top.removeFromLeft (10);
    scopePanel = top;
    {
        auto r = soundPanel.reduced (22, 10).withTrimmedTop (18);
        presetLabel.setBounds (r.removeFromTop (16));
        auto line = r.removeFromTop (28);
        prevButton.setBounds (line.removeFromLeft (30));
        line.removeFromLeft (4);
        nextButton.setBounds (line.removeFromRight (30));
        line.removeFromRight (4);
        presetBox.setBounds (line);
        r.removeFromTop (8);
        diceLabel.setBounds (r.removeFromTop (16));
        auto dice = r.removeFromTop (28);
        const int bw = (dice.getWidth() - 16) / 3;
        for (auto& b : diceButtons)
        {
            b.setBounds (dice.removeFromLeft (bw));
            dice.removeFromLeft (8);
        }
    }
    scopeView.setBounds (scopePanel.reduced (14, 8).withTrimmedTop (18));
    area.removeFromTop (10);

    // --- Oscillateurs + voix ---------------------------------------------------
    auto rowA = area.removeFromTop (rowH);
    oscPanel = rowA.removeFromLeft (44 + 7 * kw + 110 + 3 * kw + 8);
    {
        auto r = panelInner (oscPanel);
        for (int i = 0; i < 7; ++i)
            oscKnobs[(size_t) i].setBounds (r.removeFromLeft (kw));
        auto col = r.removeFromLeft (110).reduced (4, 0);
        subOctChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (6);
        ratioChoice.setBounds (col.removeFromTop (44));
        r.removeFromLeft (8);
        for (int i = 7; i < 10; ++i)
            oscKnobs[(size_t) i].setBounds (r.removeFromLeft (kw));
    }
    rowA.removeFromLeft (10);
    pitchPanel = rowA;
    {
        auto r = panelInner (pitchPanel);
        auto col = r.removeFromLeft (120).reduced (0, 0);
        modeChoice.setBounds (col.removeFromTop (44));
        r.removeFromLeft (8);
        layoutKnobs (r, pitchKnobs, kw);
    }
    area.removeFromTop (10);

    // --- Filtre, enveloppe de modulation, LFO ---------------------------------
    auto rowB = area.removeFromTop (rowH);
    filterPanel = rowB.removeFromLeft (44 + 110 + 4 * kw);
    {
        auto r = panelInner (filterPanel);
        auto col = r.removeFromLeft (110).reduced (4, 0);
        filterChoice.setBounds (col.removeFromTop (44));
        layoutKnobs (r, filterKnobs, kw);
    }
    rowB.removeFromLeft (10);
    modPanel = rowB.removeFromLeft (44 + 6 * kw);
    layoutKnobs (panelInner (modPanel), modKnobs, kw);
    rowB.removeFromLeft (10);
    lfoPanel = rowB;
    {
        auto r = panelInner (lfoPanel);
        auto col = r.removeFromLeft (120).reduced (4, 0);
        lfoWaveChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (6);
        lfoRateChoice.setBounds (col.removeFromTop (44));
        r.removeFromLeft (8);
        layoutKnobs (r, lfoKnobs, kw);
    }
    area.removeFromTop (10);

    // --- Amplitude, distorsion, sortie, clavier -------------------------------
    auto rowC = area.removeFromTop (rowH);
    ampPanel = rowC.removeFromLeft (44 + 6 * kw);
    layoutKnobs (panelInner (ampPanel), ampKnobs, kw);
    rowC.removeFromLeft (10);
    drivePanel = rowC.removeFromLeft (44 + 110 + 3 * kw);
    {
        auto r = panelInner (drivePanel);
        auto col = r.removeFromLeft (110).reduced (4, 0);
        driveChoice.setBounds (col.removeFromTop (44));
        layoutKnobs (r, driveKnobs, kw);
    }
    rowC.removeFromLeft (10);
    outPanel = rowC.removeFromLeft (44 + 2 * kw);
    layoutKnobs (panelInner (outPanel), outKnobs, kw);
    rowC.removeFromLeft (10);
    keysPanel = rowC;
    keyboard.setBounds (keysPanel.reduced (14, 8).withTrimmedTop (18));
    area.removeFromTop (10);

    // --- LFO 2, matrice, performance ----------------------------------------------
    auto rowD = area.removeFromTop (rowH);
    lfo2Panel = rowD.removeFromLeft (44 + 3 * 120 + 2 * kw);
    {
        auto r = panelInner (lfo2Panel);
        for (auto* c : { &lfo2WaveChoice, &lfo2RateChoice })
            c->setBounds (r.removeFromLeft (120).reduced (4, 0).withTrimmedTop (20));
        moreKnobs[0].setBounds (r.removeFromLeft (kw));
        moreKnobs[1].setBounds (r.removeFromLeft (kw));
        lfo2DestChoice.setBounds (r.removeFromLeft (120).reduced (4, 0).withTrimmedTop (20));
    }
    rowD.removeFromLeft (10);
    matrixPanel = rowD.removeFromLeft (44 + 2 * kw);
    {
        auto r = panelInner (matrixPanel);
        moreKnobs[2].setBounds (r.removeFromLeft (kw));
        moreKnobs[3].setBounds (r.removeFromLeft (kw));
    }
    rowD.removeFromLeft (10);
    perfPanel = rowD;
    {
        auto r = panelInner (perfPanel);
        for (auto* c : { &wheelChoice, &pressChoice, &trillChoice })
            c->setBounds (r.removeFromLeft (130).reduced (4, 0).withTrimmedTop (20));
        moreKnobs[4].setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (16);
        linkToggle.button.setBounds (r.removeFromLeft (130).withSizeKeepingCentre (130, 28));
    }
    area.removeFromTop (10);

    // --- OSC 2, accords et modulations en plus, effets ------------------------------
    auto rowE = area.removeFromTop (rowH);
    osc2Panel = rowE.removeFromLeft (44 + 120 + 4 * kw);
    {
        auto r = panelInner (osc2Panel);
        osc2WaveChoice.setBounds (r.removeFromLeft (120).reduced (4, 0).withTrimmedTop (20));
        layoutKnobs (r, osc2Knobs, kw);
    }
    rowE.removeFromLeft (10);
    extraPanel = rowE.removeFromLeft (44 + 2 * 130 + 3 * kw);
    {
        auto r = panelInner (extraPanel);
        for (auto* c : { &chordChoice, &lfoTrigChoice })
            c->setBounds (r.removeFromLeft (130).reduced (4, 0).withTrimmedTop (20));
        layoutKnobs (r, extraKnobs, kw);
    }
    rowE.removeFromLeft (10);
    fxPanel = rowE;
    {
        auto r = panelInner (fxPanel);
        delayTimeChoice.setBounds (r.removeFromLeft (120).reduced (4, 0).withTrimmedTop (20));
        fxKnobs[0].setBounds (r.removeFromLeft (kw));
        fxKnobs[1].setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (24);
        fxKnobs[2].setBounds (r.removeFromLeft (kw));
        fxKnobs[3].setBounds (r.removeFromLeft (kw));
    }
}
