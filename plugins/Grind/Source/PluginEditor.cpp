#include "PluginEditor.h"

using namespace ravie::ui;

namespace
{
const char* bandTitles[] = { "LOW", "MID", "HIGH" };
}

void GrindDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto area = getLocalBounds().toFloat();
    const float gap = 12.0f;
    const float w = (area.getWidth() - 2.0f * gap) / 3.0f;
    auto& s = processor.apvts;
    const int listen = (int) s.getRawParameterValue ("listen")->load();
    const float lowX = s.getRawParameterValue ("lowx")->load(), highX = s.getRawParameterValue ("highx")->load();
    auto hzText = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + "K" : juce::String (juce::roundToInt (v)); };
    const juce::String ranges[] = { "< " + hzText (lowX) + " HZ", hzText (lowX) + " - " + hzText (highX) + " HZ", "> " + hzText (highX) + " HZ" };

    for (int b = 0; b < GrindAudioProcessor::numBands; ++b)
    {
        auto box = juce::Rectangle<float> (area.getX() + (float) b * (w + gap), area.getY(), w, area.getHeight());
        const bool on = s.getRawParameterValue (GrindAudioProcessor::bandParam (b, "on"))->load() > 0.5f;
        const bool muted = listen != 0 && listen != b + 1;
        const int type = (int) s.getRawParameterValue (GrindAudioProcessor::bandParam (b, "type"))->load();
        const int modBand = (int) s.getRawParameterValue ("modband")->load();
        const float modDb = (modBand == 0 || modBand == b + 1) ? processor.modShown.load() : 0.0f;
        const float driveDb = juce::jlimit (0.0f, 48.0f, s.getRawParameterValue (GrindAudioProcessor::bandParam (b, "drive"))->load() + modDb);

        g.setColour (background);
        g.fillRect (box);
        g.setColour (muted ? outline : outlineStrong);
        g.drawRect (box, 1.0f);

        auto inner = box.reduced (8.0f);
        auto top = inner.removeFromTop (14.0f);
        g.setFont (monoFont (11.0f, true));
        g.setColour (muted ? textDim : highlight);
        g.drawText (bandTitles[b], top, juce::Justification::centredLeft);
        g.setFont (monoFont (9.0f));
        g.setColour (textDim);
        g.drawText (ranges[b], top, juce::Justification::centred);
        g.setColour (on ? accentBright : textDim);
        g.drawText (on ? juce::String (grind::typeName (type)) + " " + juce::String (driveDb, 0) + " DB" : juce::String ("CLEAN"), top, juce::Justification::centredRight);

        // Barres de niveau à droite : avant (gris) et après (violet) distorsion
        auto meters = inner.removeFromRight (22.0f);
        inner.removeFromRight (6.0f);
        auto bar = [&] (juce::Rectangle<float> r, float level, juce::Colour c)
        {
            g.setColour (panelLight);
            g.fillRect (r);
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            const float h = r.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (c);
            g.fillRect (r.withTop (r.getBottom() - h));
        };
        bar (meters.removeFromLeft (10.0f), shownIn[(size_t) b], outlineStrong.brighter (0.4f));
        meters.removeFromLeft (2.0f);
        bar (meters, shownOut[(size_t) b], accent);

        // Courbe de transfert : entrée de -1 à 1 (avant drive), sortie de -range à range
        auto plot = inner.withSizeKeepingCentre (juce::jmin (inner.getWidth(), inner.getHeight() * 1.6f), inner.getHeight());
        g.setColour (outline);
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
        g.drawVerticalLine ((int) plot.getCentreX(), plot.getY(), plot.getBottom());
        const float gain = juce::Decibels::decibelsToGain (driveDb);
        const float bits = grind::crushBits (driveDb);
        juce::Path curve;
        const int steps = (int) plot.getWidth();
        auto output = [&] (float x) { return on ? grind::shape (type, x * gain, bits) : x; };
        float range = 1.2f; // TUBE dépasse vers le bas : l'échelle s'élargit pour montrer toute la courbe
        for (int i = 0; i <= 32; ++i)
            range = juce::jmax (range, std::abs (output (-1.0f + (float) i / 16.0f)) * 1.06f);
        for (int i = 0; i <= steps; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / (float) steps; // entrée -1..1
            const float px = plot.getX() + plot.getWidth() * (float) i / (float) steps;
            const float py = plot.getCentreY() - juce::jlimit (-range, range, output (x)) / range * plot.getHeight() * 0.5f;
            if (i == 0)
                curve.startNewSubPath (px, py);
            else
                curve.lineTo (px, py);
        }
        g.setColour ((muted ? textDim : accentBright).withAlpha (on ? 1.0f : 0.5f));
        g.strokePath (curve, juce::PathStrokeType (2.0f));
    }
}

//==============================================================================
GrindAudioProcessorEditor::GrindAudioProcessorEditor (GrindAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (GrindAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    for (int b = 0; b < GrindAudioProcessor::numBands; ++b)
    {
        auto& bc = bands[(size_t) b];
        bc.on.attach (*this, s, GrindAudioProcessor::bandParam (b, "on"), "DRIVE ON");
        bc.type.attach (*this, s, GrindAudioProcessor::bandParam (b, "type"), "TYPE");
        bc.knobs[0].attach (*this, s, GrindAudioProcessor::bandParam (b, "drive"), "DRIVE");
        bc.knobs[1].attach (*this, s, GrindAudioProcessor::bandParam (b, "level"), "LEVEL");
        bc.type.box.setTooltip ("TUBE : chaud, asymetrique.  CLIP : ecretage dur (gabber).  FOLD : repli metallique.  "
                                "RECT : octave au-dessus, grain rawstyle.  CRUSH : reduction de bits.");
        bc.on.button.setTooltip ("Eteint : la bande passe sans distorsion");
    }
    globalKnobs[0].attach (*this, s, "lowx", "LOW X");
    globalKnobs[1].attach (*this, s, "highx", "HIGH X");
    globalKnobs[2].attach (*this, s, "tone", "TONE");
    globalKnobs[3].attach (*this, s, "mix", "MIX");
    globalKnobs[4].attach (*this, s, "output", "OUTPUT");
    listenChoice.attach (*this, s, "listen", "LISTEN");
    listenChoice.box.setTooltip ("Ecouter une seule bande (pour regler sa distorsion), ALL = tout");
    autoGainToggle.attach (*this, s, "autogain", "AUTO GAIN");
    autoGainToggle.button.setTooltip ("Chaque bande ressort au meme volume qu'elle est entree : tu juges le grain, pas le volume");
    monoBassToggle.attach (*this, s, "monobass", "MONO BASS");
    monoBassToggle.button.setTooltip ("La bande LOW est passee en mono : kick et sub restent centres et solides en club");

    modSrcChoice.attach (*this, s, "modsrc", "MOD");
    modSrcChoice.box.setTooltip ("Le drive bouge tout seul. ENV : suit le volume d'entree (DEPTH negatif = le kick reste propre, la queue "
                                 "grogne). LFO : monte et descend en rythme, cale sur le tempo");
    modRateChoice.attach (*this, s, "modrate", "RATE");
    modRateChoice.box.setTooltip ("Vitesse du LFO (un aller-retour), calee sur le tempo d'Ableton");
    modDepthKnob.attach (*this, s, "moddepth", "DEPTH");
    modBandChoice.attach (*this, s, "modband", "BAND");
    modBandChoice.box.setTooltip ("Quelle bande la modulation fait bouger");

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    setSize (1300, 600);
}

GrindAudioProcessorEditor::~GrindAudioProcessorEditor() { setLookAndFeel (nullptr); }

void GrindAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "GRIND", "MULTIBAND HARDCORE DISTORTION");
    drawPanel (g, displayPanel.toFloat(), "BANDS");
    for (int b = 0; b < GrindAudioProcessor::numBands; ++b)
        drawPanel (g, bandPanels[(size_t) b].toFloat(), bandTitles[b]);
    drawPanel (g, globalPanel.toFloat(), "SPLIT / OUT");
    drawPanel (g, modPanel.toFloat(), "DRIVE MOD");
    drawSerialPlate (g, getLocalBounds(), "RVE-GR01 / V" + juce::String (JucePlugin_VersionString));
}

void GrindAudioProcessorEditor::resized()
{
    constexpr int kw = 78;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (196);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (16));
    area.removeFromTop (10);

    auto row = area.removeFromTop (146);
    const int bw = (row.getWidth() - 20) / 3;
    for (int b = 0; b < GrindAudioProcessor::numBands; ++b)
    {
        bandPanels[(size_t) b] = row.removeFromLeft (bw);
        row.removeFromLeft (10);
        auto r = panelInner (bandPanels[(size_t) b]);
        auto& bc = bands[(size_t) b];
        auto left = r.removeFromLeft (110);
        bc.type.setBounds (left.removeFromTop (44));
        left.removeFromTop (8);
        bc.on.button.setBounds (left.removeFromTop (28));
        r.removeFromLeft (16);
        layoutKnobs (r, bc.knobs, kw);
    }
    area.removeFromTop (10);

    modPanel = area.removeFromRight (44 + 3 * 92 + kw);
    area.removeFromRight (10);
    {
        auto m = panelInner (modPanel);
        modSrcChoice.setBounds (m.removeFromLeft (84).withTrimmedTop (10).withHeight (44));
        m.removeFromLeft (8);
        modRateChoice.setBounds (m.removeFromLeft (84).withTrimmedTop (10).withHeight (44));
        m.removeFromLeft (8);
        modBandChoice.setBounds (m.removeFromLeft (84).withTrimmedTop (10).withHeight (44));
        m.removeFromLeft (8);
        modDepthKnob.setBounds (m.removeFromLeft (kw));
    }
    globalPanel = area;
    auto r = panelInner (globalPanel);
    layoutKnobs (r.removeFromLeft (5 * kw), globalKnobs, kw);
    r.removeFromLeft (30);
    listenChoice.setBounds (r.removeFromLeft (120).withTrimmedTop (10));
    r.removeFromLeft (20);
    auto toggles = r.removeFromLeft (140).withTrimmedTop (14);
    autoGainToggle.button.setBounds (toggles.removeFromTop (28));
    toggles.removeFromTop (8);
    monoBassToggle.button.setBounds (toggles.removeFromTop (28));
}
