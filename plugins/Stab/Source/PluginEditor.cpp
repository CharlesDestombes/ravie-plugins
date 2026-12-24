#include "PluginEditor.h"

using namespace ravie::ui;

void SampleDisplay::rebuildPeaks()
{
    peaks.clear();
    const int w = juce::jmax (1, getWidth());
    if (shown == nullptr || shown->length() == 0)
        return;
    peaks.resize ((size_t) w);
    const int len = shown->length();
    for (int x = 0; x < w; ++x)
    {
        const int a = (int) ((int64_t) len * x / w), b = juce::jmax (a + 1, (int) ((int64_t) len * (x + 1) / w));
        float lo = 0.0f, hi = 0.0f;
        for (int i = a; i < b && i < len; ++i)
        {
            const float v = 0.5f * (shown->data.getSample (0, i) + shown->data.getSample (1, i));
            lo = juce::jmin (lo, v);
            hi = juce::jmax (hi, v);
        }
        peaks[(size_t) x] = { lo, hi };
    }
}

void SampleDisplay::timerCallback()
{
    const int source = (int) processor.apvts.getRawParameterValue ("source")->load();
    const uint32_t uv = processor.userVersion.load();
    if (source != shownSource || (source == stab::user && uv != shownUserVersion))
    {
        shownSource = source;
        shownUserVersion = uv;
        shown = processor.getSourceSample (source);
        rebuildPeaks();
    }
    repaint();
}

void SampleDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (r);
    auto& s = processor.apvts;
    const float start = s.getRawParameterValue ("start")->load();
    const float end = start + (1.0f - start) * s.getRawParameterValue ("length")->load();
    const bool reverse = s.getRawParameterValue ("reverse")->load() > 0.5f;
    const bool stretch = s.getRawParameterValue ("mode")->load() > 0.5f;

    // Zone jouée
    const float x0 = r.getX() + r.getWidth() * start, x1 = r.getX() + r.getWidth() * end;
    g.setColour (accentDim.withAlpha (0.6f));
    g.fillRect (juce::Rectangle<float> (x0, r.getY(), x1 - x0, r.getHeight()));

    const float cy = r.getCentreY(), halfH = r.getHeight() * 0.42f;
    for (int x = 0; x < (int) peaks.size(); ++x)
    {
        const float px = r.getX() + (float) x;
        const bool in = px >= x0 && px <= x1;
        g.setColour (in ? accentBright : outlineStrong);
        const float top = cy - peaks[(size_t) x].second * halfH, bottom = cy - peaks[(size_t) x].first * halfH;
        g.fillRect (px, top, 1.0f, juce::jmax (1.0f, bottom - top));
    }
    g.setColour (highlight);
    g.fillRect (juce::Rectangle<float> (reverse ? x1 - 2.0f : x0, r.getY(), 2.0f, r.getHeight()));

    for (auto& v : processor.voicePositions)
    {
        const float pos = v.load (std::memory_order_relaxed);
        if (pos < 0.0f)
            continue;
        g.setColour (highlight.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (r.getX() + r.getWidth() * pos - 0.5f, r.getY(), 1.0f, r.getHeight()));
    }

    g.setColour (outlineStrong);
    g.drawRect (r, 1.0f);
    g.setFont (monoFont (10.0f, true));
    g.setColour (text);
    auto label = r.reduced (8.0f, 5.0f).removeFromTop (12.0f);
    const juce::String name = shown != nullptr ? shown->name : juce::String ("AUCUN SAMPLE : GLISSE UN WAV ICI");
    const juce::String length = shown != nullptr ? juce::String (shown->length() / shown->sampleRate, 2) + " S" : juce::String();
    g.drawText (name + "   " + length + (reverse ? "   REVERSE" : "") + (stretch ? "   STRETCH" : "   REPITCH"), label, juce::Justification::centredLeft);
    const int note = processor.lastNote.load();
    g.drawText ("VOIX " + juce::String (processor.activeVoices.load()) + (note >= 0 ? "   NOTE " + juce::MidiMessage::getMidiNoteName (note, true, true, 3) : juce::String()),
                label, juce::Justification::centredRight);

    // ENV positif avec le filtre déjà grand ouvert : l'enveloppe n'a plus de place pour monter
    const float cutoff = processor.apvts.getRawParameterValue ("cutoff")->load();
    const float fenv = processor.apvts.getRawParameterValue ("fenv")->load();
    juce::String hint;
    if (fenv > 0.01f && cutoff * std::exp2 (fenv * 6.0f) > 19000.0f && cutoff > 12000.0f)
        hint = "ENV + : BAISSE CUTOFF POUR L'ENTENDRE";
    if (hint.isNotEmpty())
    {
        g.setColour (highlight);
        g.drawText (hint, r.reduced (8.0f, 5.0f).removeFromBottom (12.0f), juce::Justification::centredRight);
    }
}

//==============================================================================
StabAudioProcessorEditor::StabAudioProcessorEditor (StabAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (StabAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    sourceChoice.attach (*this, s, "source", "SOURCE");
    sourceChoice.box.setTooltip ("9 sons rave fabriques par synthese, ou ton WAV (bouton LOAD WAV ou glisser-deposer)");
    sourceKnobs[0].attach (*this, s, "root", "ROOT");
    sourceKnobs[1].attach (*this, s, "tune", "TUNE");
    sourceKnobs[2].attach (*this, s, "fine", "FINE");
    modeChoice.attach (*this, s, "mode", "MODE");
    modeChoice.box.setTooltip ("REPITCH : la vitesse fait la hauteur (aigu = plus court), comme un vieil Akai.  "
                               "STRETCH : hauteur et duree separees, avec le grain metallique des time-stretch 90s.");
    playKnobs[0].attach (*this, s, "speed", "SPEED");
    playKnobs[1].attach (*this, s, "grain", "GRAIN");
    playKnobs[2].attach (*this, s, "start", "START");
    playKnobs[3].attach (*this, s, "length", "LENGTH");
    reverseToggle.attach (*this, s, "reverse", "REVERSE");
    oneShotToggle.attach (*this, s, "oneshot", "ONE SHOT");
    oneShotToggle.button.setTooltip ("Le sample est joue jusqu'au bout meme si tu relaches la touche (le stab classique)");
    chordChoice.attach (*this, s, "chord", "CHORD");
    chordChoice.box.setTooltip ("Memoire d'accord : chaque touche joue l'accord entier, transpose (le stab rave par excellence). "
                                "LEARNED : l'accord joue avec LEARN.  IN KEY : l'accord de la gamme sur chaque note (reste dans la tonalite)");
    learnButton.setTooltip ("Clique, puis joue un accord au clavier et relache-le : il est memorise et CHORD passe sur LEARNED");
    learnButton.setClickingTogglesState (false);
    learnButton.onClick = [this]
    {
        if (processor.learning.load())
            processor.cancelLearn();
        else
            processor.startLearn();
    };
    addAndMakeVisible (learnButton);
    keyChoice.attach (*this, s, "skey", "KEY");
    keyChoice.box.setTooltip ("Tonalite des accords IN KEY");
    scaleChoice.attach (*this, s, "sscale", "SCALE");
    scaleChoice.box.setTooltip ("Gamme des accords IN KEY");
    linkToggle.attach (*this, s, "slink", "KEY LINK");
    linkToggle.button.setTooltip ("Prend la tonalite envoyee par Anthem au lieu de KEY / SCALE");
    chordKnobs[0].attach (*this, s, "spread", "SPREAD");
    chordKnobs[1].attach (*this, s, "vel", "VELOCITY");
    ampKnobs[0].attach (*this, s, "attack", "ATTACK");
    ampKnobs[1].attach (*this, s, "decay", "DECAY");
    ampKnobs[2].attach (*this, s, "sustain", "SUSTAIN");
    ampKnobs[3].attach (*this, s, "release", "RELEASE");
    filterKnobs[0].attach (*this, s, "cutoff", "CUTOFF");
    filterKnobs[1].attach (*this, s, "reso", "RESO");
    filterKnobs[2].attach (*this, s, "fenv", "ENV");
    filterKnobs[3].attach (*this, s, "fdecay", "F DECAY");
    vintageChoice.attach (*this, s, "vintage", "VINTAGE");
    vintageChoice.box.setTooltip ("Couleur des echantillonneurs d'epoque : 12 bits a 32 kHz, facon SP a 26 kHz, 8 bits, lo-fi 11 kHz");
    outputKnob.attach (*this, s, "output", "OUTPUT");

    loadButton.setTooltip ("Charge ton WAV, AIFF ou FLAC (10 s max). Il voyage avec la session et les presets.");
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Sample", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().existsAsFile())
                                      processor.loadUserFile (fc.getResult());
                              });
    };
    clearButton.setTooltip ("Oublie ton sample");
    clearButton.onClick = [this] { processor.clearUser(); };
    styleLabel (userLabel, "AUCUN WAV", juce::Justification::centredLeft);
    for (auto* c : std::initializer_list<juce::Component*> { &loadButton, &clearButton, &userLabel, &presetPicker, &display })
        addAndMakeVisible (c);

    setSize (1340, 640);
    startTimerHz (8);
}

StabAudioProcessorEditor::~StabAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void StabAudioProcessorEditor::timerCallback()
{
    const auto name = processor.getUserName();
    userLabel.setText (name.isEmpty() ? juce::String ("AUCUN WAV") : name, juce::dontSendNotification);
    updateActive();
}

void StabAudioProcessorEditor::updateActive()
{
    const bool stretch = processor.apvts.getRawParameterValue ("mode")->load() > 0.5f;
    playKnobs[0].setActive (stretch);
    playKnobs[1].setActive (stretch);
    const int chord = (int) processor.apvts.getRawParameterValue ("chord")->load();
    chordKnobs[0].setActive (chord > 0);
    const bool inKey = chord >= 10;
    keyChoice.box.setEnabled (inKey);
    scaleChoice.box.setEnabled (inKey);
    linkToggle.button.setEnabled (inKey);
    // LEARN : le bouton clignote pendant l'écoute ; à la fin, CHORD passe sur LEARNED
    const bool learning = processor.learning.load() || processor.learnRequestPending();
    learnButton.setButtonText (learning ? "PLAY..." : "LEARN");
    learnButton.setToggleState (learning, juce::dontSendNotification);
    learnButton.setTooltip ("Clique, puis joue un accord au clavier et relache-le : il est memorise et CHORD passe sur LEARNED.  Accord appris : "
                            + processor.learnedText());
    if (processor.learnDone.exchange (false))
        if (auto* p = processor.apvts.getParameter ("chord"))
            p->setValueNotifyingHost (p->convertTo0to1 (9.0f));
}

bool StabAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff") || f.endsWithIgnoreCase (".flac"))
            return true;
    return false;
}

void StabAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files)
        if (isInterestedInFileDrag (juce::StringArray (f)) && processor.loadUserFile (juce::File (f)))
            break;
    repaint();
}

void StabAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "STAB", "90S RAVE STAB & VOX SAMPLER");
    drawPanel (g, displayPanel.toFloat(), "SAMPLE");
    drawPanel (g, sourcePanel.toFloat(), "SOURCE");
    drawPanel (g, playPanel.toFloat(), "PLAY / TIME-STRETCH");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawPanel (g, chordPanel.toFloat(), "CHORD MEMORY");
    drawPanel (g, ampPanel.toFloat(), "AMP");
    drawPanel (g, filterPanel.toFloat(), "FILTER");
    if (dragOver)
    {
        g.setColour (colours::accent);
        g.drawRect (displayPanel.toFloat(), 3.0f);
    }
    drawSerialPlate (g, getLocalBounds(), "RVE-ST01 / V" + juce::String (JucePlugin_VersionString));
}

void StabAudioProcessorEditor::resized()
{
    constexpr int kw = 74;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (180);
    {
        auto r = displayPanel.reduced (22, 10).withTrimmedTop (16);
        auto side = r.removeFromRight (150);
        r.removeFromRight (12);
        display.setBounds (r);
        loadButton.setBounds (side.removeFromTop (30));
        side.removeFromTop (6);
        clearButton.setBounds (side.removeFromTop (30));
        side.removeFromTop (6);
        userLabel.setBounds (side.removeFromTop (20));
    }
    area.removeFromTop (10);

    auto row = area.removeFromTop (150);
    sourcePanel = row.removeFromLeft (44 + 140 + 10 + 3 * kw);
    {
        auto r = panelInner (sourcePanel);
        sourceChoice.setBounds (r.removeFromLeft (140).withTrimmedTop (10));
        r.removeFromLeft (10);
        layoutKnobs (r, sourceKnobs, kw);
    }
    row.removeFromLeft (10);
    playPanel = row.removeFromLeft (44 + 120 + 10 + 4 * kw);
    {
        auto r = panelInner (playPanel);
        auto left = r.removeFromLeft (120);
        modeChoice.setBounds (left.removeFromTop (44));
        left.removeFromTop (6);
        reverseToggle.button.setBounds (left.removeFromTop (26));
        left.removeFromTop (4);
        oneShotToggle.button.setBounds (left.removeFromTop (26));
        r.removeFromLeft (10);
        layoutKnobs (r, playKnobs, kw);
    }
    row.removeFromLeft (10);
    outPanel = row;
    {
        auto r = panelInner (outPanel);
        vintageChoice.setBounds (r.removeFromLeft (130).withTrimmedTop (10));
        r.removeFromLeft (10);
        outputKnob.setBounds (r.removeFromLeft (kw));
    }
    area.removeFromTop (10);

    row = area;
    chordPanel = row.removeFromLeft (44 + 120 + 10 + 112 + 10 + 2 * kw);
    {
        auto r = panelInner (chordPanel);
        auto col = r.removeFromLeft (120).withTrimmedTop (4);
        chordChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (6);
        learnButton.setBounds (col.removeFromTop (26));
        r.removeFromLeft (10);
        col = r.removeFromLeft (112).withTrimmedTop (4);
        keyChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (2);
        scaleChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (2);
        linkToggle.button.setBounds (col.removeFromTop (24));
        r.removeFromLeft (10);
        layoutKnobs (r, chordKnobs, kw);
    }
    row.removeFromLeft (10);
    ampPanel = row.removeFromLeft (44 + 4 * kw);
    layoutKnobs (panelInner (ampPanel), ampKnobs, kw);
    row.removeFromLeft (10);
    filterPanel = row;
    layoutKnobs (panelInner (filterPanel), filterKnobs, kw);
}
