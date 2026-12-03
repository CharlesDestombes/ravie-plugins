#include "PluginEditor.h"

using namespace ravie::ui;

void BuildDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto area = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (area);
    auto& s = processor.apvts;
    auto get = [&s] (const char* id) { return s.getRawParameterValue (id)->load(); };

    const int phrase = SurgeFxAudioProcessor::phraseBars ((int) get ("phrase"));
    const int length = juce::jmin (phrase, SurgeFxAudioProcessor::lengthBars ((int) get ("length")));
    const double gap = juce::jmin (SurgeFxAudioProcessor::gapBeats ((int) get ("gap")), length * 2.0);
    const float curve = get ("curve"), hpTo = get ("hpto"), wash = get ("wash");
    auto r = area.reduced (12.0f, 20.0f).withTrimmedRight (90.0f);

    const int beats = length * 4;
    for (int b = 0; b <= beats; ++b)
    {
        const float x = r.getX() + r.getWidth() * (float) b / (float) beats;
        g.setColour (b % 4 == 0 ? outlineStrong : outline);
        g.fillRect (juce::Rectangle<float> (x, r.getY(), 1.0f, r.getHeight()));
    }
    // Trou avant le drop
    if (gap > 0.0)
    {
        const float gx = r.getX() + r.getWidth() * (float) (1.0 - gap / beats);
        g.setColour (highlight.withAlpha (0.15f));
        g.fillRect (juce::Rectangle<float> (gx, r.getY(), r.getRight() - gx, r.getHeight()));
        g.setFont (monoFont (9.0f, true));
        g.setColour (highlight);
        g.drawText ("GAP", juce::Rectangle<float> (gx, r.getY(), r.getRight() - gx, 12.0f), juce::Justification::centred);
    }
    // Courbes : grave coupé (aire sous la fréquence du passe-haut), réverbe
    juce::Path cut, verb;
    const int steps = (int) r.getWidth();
    for (int i = 0; i <= steps; ++i)
    {
        const float p = (float) i / (float) steps;
        const float sp = surge::shapeProgress (p, curve);
        const float hz = 20.0f * std::pow (hpTo / 20.0f, sp);
        const float norm = std::log (hz / 20.0f) / std::log (5000.0f / 20.0f);
        const float x = r.getX() + (float) i;
        if (i == 0)
        {
            cut.startNewSubPath (x, r.getBottom());
            verb.startNewSubPath (x, r.getBottom());
        }
        cut.lineTo (x, r.getBottom() - r.getHeight() * norm);
        verb.lineTo (x, r.getBottom() - r.getHeight() * wash * sp);
    }
    cut.lineTo (r.getRight(), r.getBottom());
    cut.closeSubPath();
    g.setColour (accentDim.withAlpha (0.8f));
    g.fillPath (cut);
    g.setColour (highlight);
    g.strokePath (verb, juce::PathStrokeType (1.5f));

    const float progress = processor.progress.load();
    if (progress >= 0.0f)
    {
        const float x = r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, progress);
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (x - 1.0f, r.getY(), 2.0f, r.getHeight()));
    }

    auto drop = area.reduced (12.0f, 20.0f).removeFromRight (78.0f);
    g.setColour (accent.withAlpha (0.15f + 0.85f * flash));
    g.fillRect (drop);
    g.setColour (outlineStrong);
    g.drawRect (drop, 1.0f);
    g.setFont (monoFont (11.0f, true));
    g.setColour (flash > 0.3f ? background : text);
    g.drawText ("DROP", drop, juce::Justification::centred);

    g.setColour (outlineStrong);
    g.drawRect (area, 1.0f);
    g.setFont (monoFont (10.0f, true));
    g.setColour (text);
    auto top = area.reduced (12.0f, 4.0f).removeFromTop (13.0f);
    const bool autoMode = get ("trigger") > 0.5f;
    const float pos = processor.phrasePosition.load();
    juce::String status;
    if (progress >= 0.0f && ! autoMode)
        status = "MONTEE AU CLAVIER : " + juce::String (juce::roundToInt (progress * 100.0f)) + " %";
    else if (autoMode && pos >= 0.0f)
        status = "AUTO : MESURE " + juce::String ((int) pos + 1) + " / " + juce::String (phrase)
                 + (processor.phraseArmed.load() ? "   DROP DANS " + juce::String ((float) phrase - pos, 1) + " MESURES"
                                                 : juce::String ("   PAS DE MONTEE SUR CETTE PHRASE"));
    else
        status = autoMode ? "AUTO : LANCE LA LECTURE DANS ABLETON" : "MIDI : UNE NOTE LANCE LA MONTEE, LE DROP TOMBE A LA FIN";
    if (progress >= 0.0f)
        status += "   HP " + juce::String (juce::roundToInt (processor.cutoffShown.load())) + " HZ";
    g.drawText (status, top, juce::Justification::centredLeft);
    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    g.drawText ("[] GRAVE COUPE (PASSE-HAUT)   / REVERBE", top.withTrimmedRight (90.0f), juce::Justification::centredRight);
    g.drawText (juce::String (length) + (length > 1 ? " MESURES" : " MESURE"), area.reduced (12.0f, 4.0f).removeFromBottom (12.0f), juce::Justification::centredRight);
}

//==============================================================================
SurgeFxAudioProcessorEditor::SurgeFxAudioProcessorEditor (SurgeFxAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (SurgeFxAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    triggerChoice.attach (*this, s, "trigger", "TRIGGER");
    triggerChoice.box.setTooltip ("AUTO : la montee occupe la fin de chaque phrase pendant la lecture, tout revient sur le drop.  "
                                  "MIDI NOTE : une note lance la montee, le drop tombe LENGTH mesures plus tard (la relacher annule).");
    lengthChoice.attach (*this, s, "length", "RISE LENGTH");
    lengthChoice.box.setTooltip ("Duree de la montee, en mesures");
    phraseChoice.attach (*this, s, "phrase", "DROP EVERY");
    phraseChoice.box.setTooltip ("Mode AUTO : un drop toutes les 8, 16 ou 32 mesures");
    curveKnob.attach (*this, s, "curve", "BUILD CURVE");
    skipKnob.attach (*this, s, "skip", "SKIP");
    everyChoice.attach (*this, s, "everyn", "RISE");
    everyChoice.box.setTooltip ("Mode AUTO : une montee a chaque phrase, une sur 2 ou une sur 4 (comptees apres SKIP)");
    armedToggle.attach (*this, s, "armed", "ARMED");
    armedToggle.button.setTooltip ("Mode AUTO : eteint, aucune montee ne demarre. A automatiser pour choisir les drops a la main.");
    filterKnobs[0].attach (*this, s, "hpto", "HP END");
    filterKnobs[1].attach (*this, s, "hpreso", "RESO");
    washKnobs[0].attach (*this, s, "wash", "WASH");
    washKnobs[1].attach (*this, s, "washsize", "SIZE");
    chopKnob.attach (*this, s, "chop", "CHOP");
    gapChoice.attach (*this, s, "gap", "GAP");
    gapChoice.box.setTooltip ("Silence juste avant le drop (la reverbe continue de sonner) : le drop frappe plus fort");
    outKnobs[0].attach (*this, s, "mix", "MIX");
    outKnobs[1].attach (*this, s, "output", "OUTPUT");

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    setSize (1180, 560);
    timerCallback();
    startTimerHz (6);
}

SurgeFxAudioProcessorEditor::~SurgeFxAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SurgeFxAudioProcessorEditor::timerCallback()
{
    const bool autoMode = processor.apvts.getRawParameterValue ("trigger")->load() > 0.5f;
    phraseChoice.box.setEnabled (autoMode);
    everyChoice.box.setEnabled (autoMode);
    armedToggle.button.setEnabled (autoMode);
    skipKnob.setActive (autoMode);
}

void SurgeFxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "SURGE FX", "TEMPO-SYNCED BUILD-UP // DROP");
    drawPanel (g, displayPanel.toFloat(), "BUILD-UP");
    drawPanel (g, triggerPanel.toFloat(), "TRIGGER");
    drawPanel (g, dropsPanel.toFloat(), "WHICH DROPS");
    drawPanel (g, filterPanel.toFloat(), "HIGH-PASS RISE");
    drawPanel (g, washPanel.toFloat(), "REVERB WASH");
    drawPanel (g, motionPanel.toFloat(), "CHOP / GAP");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawSerialPlate (g, getLocalBounds(), "RVE-SF01 / V" + juce::String (JucePlugin_VersionString));
}

void SurgeFxAudioProcessorEditor::resized()
{
    constexpr int kw = 74;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (190);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (16));
    area.removeFromTop (10);

    auto row = area.removeFromTop (130);
    triggerPanel = row.removeFromLeft (44 + 3 * 116 + kw);
    {
        auto r = panelInner (triggerPanel).withTrimmedTop (10);
        for (auto* c : { &triggerChoice, &lengthChoice, &phraseChoice })
        {
            c->setBounds (r.removeFromLeft (110));
            r.removeFromLeft (6);
        }
        curveKnob.setBounds (r.removeFromLeft (kw).withTrimmedTop (-10));
    }
    row.removeFromLeft (10);
    dropsPanel = row.removeFromLeft (44 + kw + 10 + 110 + 10 + 90);
    {
        auto r = panelInner (dropsPanel);
        skipKnob.setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (10);
        everyChoice.setBounds (r.removeFromLeft (110).withTrimmedTop (10));
        r.removeFromLeft (10);
        armedToggle.button.setBounds (r.removeFromLeft (90).withTrimmedTop (26).withHeight (28));
    }
    row.removeFromLeft (10);
    outPanel = row;
    layoutKnobs (panelInner (outPanel).withSizeKeepingCentre (2 * kw, panelInner (outPanel).getHeight()), outKnobs, kw);
    area.removeFromTop (10);

    row = area;
    filterPanel = row.removeFromLeft (44 + 2 * kw);
    layoutKnobs (panelInner (filterPanel), filterKnobs, kw);
    row.removeFromLeft (10);
    washPanel = row.removeFromLeft (44 + 2 * kw);
    layoutKnobs (panelInner (washPanel), washKnobs, kw);
    row.removeFromLeft (10);
    motionPanel = row;
    {
        auto r = panelInner (motionPanel);
        chopKnob.setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (16);
        gapChoice.setBounds (r.removeFromLeft (120).withTrimmedTop (10));
    }
}
