#include "PluginEditor.h"

using namespace ravie::ui;

void OrbitDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto area = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (area);
    auto& s = processor.apvts;
    auto get = [&s] (const char* id) { return s.getRawParameterValue (id)->load(); };

    auto meters = area.removeFromRight (70.0f);
    auto r = area.reduced (10.0f, 18.0f);
    const double windowBeats = 8.0; // 2 mesures
    const float bpm = processor.bpmShown.load();
    const float windowSeconds = (float) (windowBeats * 60.0 / bpm);

    // Grille : un trait par temps, plus marqué à chaque mesure
    for (int b = 0; b <= (int) windowBeats; ++b)
    {
        const float x = r.getX() + r.getWidth() * (float) b / (float) windowBeats;
        g.setColour (b % 4 == 0 ? outlineStrong : outline);
        g.fillRect (juce::Rectangle<float> (x, r.getY(), 1.0f, r.getHeight()));
    }

    // Queue de réverbe : -60 dB au bout de DECAY secondes
    const bool freeze = processor.frozenShown.load();
    const bool waiting = (get ("freeze") > 0.5f) != freeze; // BEAT / BAR : la bascule attend le prochain temps ou la mesure
    const float decay = get ("decay"), vLevel = get ("vlevel");
    juce::Path tail;
    const float predelay = get ("predelay") * 0.001f;
    for (int px = 0; px <= (int) r.getWidth(); ++px)
    {
        const float t = windowSeconds * (float) px / r.getWidth();
        float level = t < predelay ? 0.0f : (freeze ? 1.0f : std::pow (10.0f, -3.0f * (t - predelay) / decay)) * vLevel;
        const float y = r.getBottom() - r.getHeight() * 0.8f * level;
        if (px == 0)
            tail.startNewSubPath (r.getX(), r.getBottom());
        tail.lineTo (r.getX() + (float) px, y);
    }
    tail.lineTo (r.getRight(), r.getBottom());
    tail.closeSubPath();
    g.setColour (accentDim.withAlpha (0.8f));
    g.fillPath (tail);

    // Échos : un trait par répétition, gauche (violet) / droite (blanc) en ping-pong
    const double echoBeats = OrbitAudioProcessor::delayBeats ((int) get ("dtime"));
    const float fb = freeze ? 1.0f : get ("dfeed"), dLevel = get ("dlevel");
    const bool pong = get ("dpong") > 0.5f;
    float level = dLevel;
    int k = 0;
    for (double b = echoBeats; b <= windowBeats + 1.0e-6; b += echoBeats, ++k)
    {
        const float x = r.getX() + r.getWidth() * (float) (b / windowBeats);
        const float h = r.getHeight() * 0.95f * juce::jlimit (0.0f, 1.0f, level);
        const bool right = pong && (k % 2 == 1);
        g.setColour (right ? highlight : accentBright);
        g.fillRect (juce::Rectangle<float> (x - 2.0f, r.getBottom() - h, 4.0f, h));
        level *= fb;
        if (level < 0.003f)
            break;
    }
    g.setColour (outlineStrong);
    g.drawRect (getLocalBounds().toFloat().withTrimmedRight (70.0f), 1.0f);

    g.setFont (monoFont (10.0f, true));
    g.setColour (text);
    const juce::String shift = s.getParameter ("dshift")->getCurrentValueAsText();
    g.drawText ("ECHOS " + s.getParameter ("dtime")->getCurrentValueAsText() + (pong ? "  PING-PONG" : "") + (shift != "OFF" ? "  SHIFT " + shift : juce::String())
                    + "     QUEUE " + (freeze ? juce::String ("FREEZE") : juce::String (decay, 1) + " S")
                    + (waiting ? (get ("fsync") > 1.5f ? "     FREEZE A LA MESURE..." : "     FREEZE AU TEMPS...") : ""),
                getLocalBounds().toFloat().withTrimmedRight (70.0f).reduced (8.0f, 4.0f).removeFromTop (12.0f), juce::Justification::centredLeft);
    g.setColour (textDim);
    g.drawText ("2 MESURES A " + juce::String (juce::roundToInt (bpm)) + " BPM", getLocalBounds().toFloat().withTrimmedRight (70.0f).reduced (8.0f, 4.0f).removeFromBottom (12.0f),
                juce::Justification::centredRight);

    // Mètres : niveau de l'effet, gain du ducking, position du phaser
    meters.removeFromLeft (10.0f);
    auto bar = [&] (juce::Rectangle<float> b, float v, juce::Colour c, const char* label)
    {
        auto lab = b.removeFromBottom (12.0f);
        g.setColour (panelLight);
        g.fillRect (b);
        g.setColour (c);
        const float h = b.getHeight() * juce::jlimit (0.0f, 1.0f, v);
        g.fillRect (b.withTop (b.getBottom() - h));
        g.setColour (textDim);
        g.setFont (monoFont (8.0f));
        g.drawText (label, lab.expanded (4.0f, 0.0f), juce::Justification::centred);
    };
    const float w = (meters.getWidth() - 8.0f) / 3.0f;
    const float wetDb = juce::Decibels::gainToDecibels (processor.wetLevel.load(), -60.0f);
    bar (meters.removeFromLeft (w), (wetDb + 60.0f) / 60.0f, accent, "FX");
    meters.removeFromLeft (4.0f);
    bar (meters.removeFromLeft (w), processor.duckGain.load(), highlight, "DCK");
    meters.removeFromLeft (4.0f);
    bar (meters, get ("phaser") > 0.001f ? processor.phaserPos.load() : 0.0f, accentBright, "PHS");
}

//==============================================================================
OrbitAudioProcessorEditor::OrbitAudioProcessorEditor (OrbitAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (OrbitAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    timeChoice.attach (*this, s, "dtime", "TIME");
    timeChoice.box.setTooltip ("Duree d'un echo, calee sur le tempo d'Ableton. 1/8D (croche pointee) = l'echo trance classique");
    shiftChoice.attach (*this, s, "dshift", "SHIFT");
    shiftChoice.box.setTooltip ("Chaque echo est transpose : les repetitions montent (+) ou descendent (-) en spirale");
    pongToggle.attach (*this, s, "dpong", "PING-PONG");
    delayKnobs[0].attach (*this, s, "dfeed", "FEEDBACK");
    delayKnobs[1].attach (*this, s, "dlow", "LOW CUT");
    delayKnobs[2].attach (*this, s, "dhigh", "HIGH CUT");
    delayKnobs[3].attach (*this, s, "dwow", "WOW");
    delayKnobs[4].attach (*this, s, "dlevel", "LEVEL");
    delayKnobs[5].attach (*this, s, "dms", "TIME MS");
    delayKnobs[6].attach (*this, s, "doffset", "L/R OFFSET");
    modeChoice.attach (*this, s, "dmode", "MODE");
    modeChoice.box.setTooltip ("SYNC : TIME en notes, cale sur le tempo.  MS : temps libre en millisecondes (slapback, effet Haas)");

    routingChoice.attach (*this, s, "routing", "ROUTING");
    routingChoice.box.setTooltip ("PARALLEL : echos et reverbe separes.  DELAY > VERB : les echos passent aussi dans la reverbe (plus large, plus lointain)");
    freezeToggle.attach (*this, s, "freeze", "FREEZE");
    freezeToggle.button.setTooltip ("Fige la queue et les echos (le son entrant n'y entre plus) : un tapis infini pour le break");
    freezeSyncChoice.attach (*this, s, "fsync", "FREEZE SYNC");
    freezeSyncChoice.box.setTooltip ("FREE : FREEZE agit tout de suite.  BEAT / BAR : il se met (et s'enleve) pile sur le prochain temps ou la "
                                     "prochaine mesure, meme si tu cliques en avance");
    verbKnobs[0].attach (*this, s, "size", "SIZE");
    verbKnobs[1].attach (*this, s, "decay", "DECAY");
    verbKnobs[2].attach (*this, s, "damp", "DAMP");
    verbKnobs[3].attach (*this, s, "shimmer", "SHIMMER");
    verbKnobs[4].attach (*this, s, "predelay", "PRE-DELAY");
    verbKnobs[5].attach (*this, s, "vmod", "MOD");
    verbKnobs[6].attach (*this, s, "vlowcut", "LOW CUT");
    verbKnobs[7].attach (*this, s, "vlevel", "LEVEL");

    rateChoice.attach (*this, s, "prate", "RATE");
    rateChoice.box.setTooltip ("Duree d'un aller-retour du phaser, calee sur les mesures");
    psycheKnobs[0].attach (*this, s, "phaser", "PHASER");
    psycheKnobs[1].attach (*this, s, "duck", "DUCK");
    duckSrcChoice.attach (*this, s, "ducksrc", "DUCK BY");
    duckSrcChoice.box.setTooltip ("INPUT : l'effet baisse quand le son de la piste joue.  SIDECHAIN : il baisse sur le kick d'une autre piste "
                                  "(dans Ableton, choisis la piste du kick dans le menu Sidechain d'Orbit)");
    outKnobs[0].attach (*this, s, "width", "WIDTH");
    outKnobs[1].attach (*this, s, "mix", "MIX");
    outKnobs[2].attach (*this, s, "output", "OUTPUT");

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    setSize (1440, 610);
    startTimerHz (6);
}

OrbitAudioProcessorEditor::~OrbitAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void OrbitAudioProcessorEditor::timerCallback()
{
    rateChoice.box.setEnabled (processor.apvts.getRawParameterValue ("phaser")->load() > 0.001f);
    const bool ms = processor.apvts.getRawParameterValue ("dmode")->load() > 0.5f;
    timeChoice.box.setEnabled (! ms);
    delayKnobs[5].setActive (ms);
}

void OrbitAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "ORBIT", "PSYCHEDELIC DELAY // REVERB");
    drawPanel (g, displayPanel.toFloat(), "SPACE");
    drawPanel (g, delayPanel.toFloat(), "DELAY");
    drawPanel (g, psychePanel.toFloat(), "PSYCHE");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawPanel (g, verbPanel.toFloat(), "REVERB");
    drawSerialPlate (g, getLocalBounds(), "RVE-OR01 / V" + juce::String (JucePlugin_VersionString));
}

void OrbitAudioProcessorEditor::resized()
{
    constexpr int kw = 74;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (170);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (16));
    area.removeFromTop (10);

    auto row = area.removeFromTop (160);
    delayPanel = row.removeFromLeft (44 + 120 + 10 + 100 + 10 + 7 * kw);
    {
        auto r = panelInner (delayPanel);
        auto left = r.removeFromLeft (120);
        timeChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (4);
        shiftChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (4);
        pongToggle.button.setBounds (left.removeFromTop (26));
        r.removeFromLeft (10);
        modeChoice.setBounds (r.removeFromLeft (100).removeFromTop (44));
        r.removeFromLeft (10);
        layoutKnobs (r.withTrimmedTop (10), delayKnobs, kw);
    }
    row.removeFromLeft (10);
    psychePanel = row.removeFromLeft (44 + 110 + 10 + 2 * kw);
    {
        auto r = panelInner (psychePanel);
        auto left = r.removeFromLeft (110);
        rateChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (8);
        duckSrcChoice.setBounds (left.removeFromTop (44));
        r.removeFromLeft (10);
        layoutKnobs (r.withTrimmedTop (10), psycheKnobs, kw);
    }
    row.removeFromLeft (10);
    outPanel = row;
    layoutKnobs (panelInner (outPanel).withTrimmedTop (10).withSizeKeepingCentre (3 * kw, panelInner (outPanel).getHeight() - 10), outKnobs, kw);
    area.removeFromTop (10);

    verbPanel = area;
    auto r = panelInner (verbPanel);
    auto left = r.removeFromLeft (140);
    routingChoice.setBounds (left.removeFromTop (44));
    left.removeFromTop (8);
    freezeToggle.button.setBounds (left.removeFromTop (28));
    left.removeFromTop (4);
    freezeSyncChoice.setBounds (left.removeFromTop (44));
    r.removeFromLeft (20);
    layoutKnobs (r, verbKnobs, kw + 8);
}
