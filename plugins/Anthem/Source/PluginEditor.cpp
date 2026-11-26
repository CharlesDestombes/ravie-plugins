#include "PluginEditor.h"

using namespace ravie::ui;

void ProgressionView::paint (juce::Graphics& g)
{
    using namespace colours;
    std::array<int, 8> degrees {};
    const int count = processor.getProgression (degrees);
    const int key = processor.getKey(), scale = processor.getScale(), type = processor.getChordType();
    const int current = processor.currentChord.load();
    const bool custom = (int) processor.apvts.getRawParameterValue ("prog")->load() == anthem::customProgressionIndex();

    auto r = getLocalBounds().toFloat();
    const float w = r.getWidth() / (float) count;
    for (int i = 0; i < count; ++i)
    {
        auto cell = juce::Rectangle<float> (r.getX() + (float) i * w, r.getY(), w, r.getHeight()).reduced (4.0f, 2.0f);
        const bool on = i == current;
        g.setColour (on ? accent : panelLight);
        g.fillRect (cell);
        g.setColour (on ? accentBright : outlineStrong);
        g.drawRect (cell, on ? 2.0f : 1.0f);

        auto inner = cell.reduced (6.0f);
        g.setColour (on ? highlight : textDim);
        g.setFont (monoFont (11.0f, true));
        g.drawText (juce::String (i + 1).paddedLeft ('0', 2), inner.removeFromTop (14.0f), juce::Justification::topLeft);
        g.setColour (on ? highlight : text);
        g.setFont (monoFont (juce::jmin (30.0f, w * 0.22f), true));
        g.drawText (anthem::chordName (key, scale, degrees[(size_t) i], type), inner.withTrimmedBottom (18.0f), juce::Justification::centred);
        g.setColour (on ? highlight : accentBright);
        g.setFont (monoFont (13.0f, true));
        g.drawText (anthem::romanNumeral (scale, degrees[(size_t) i]), inner.removeFromBottom (18.0f), juce::Justification::centred);

        if (custom)
        {
            g.setColour (on ? highlight : textDim);
            g.setFont (monoFont (9.0f));
            g.drawText ("+/-", cell.reduced (5.0f), juce::Justification::topRight);
        }
    }
}

void ProgressionView::mouseDown (const juce::MouseEvent& e)
{
    if ((int) processor.apvts.getRawParameterValue ("prog")->load() != anthem::customProgressionIndex())
        return;
    std::array<int, 8> degrees {};
    const int count = processor.getProgression (degrees);
    const int i = juce::jlimit (0, count - 1, (int) (e.position.x / ((float) getWidth() / (float) count)));
    auto& d = processor.customDegrees[(size_t) i];
    const int step = e.mods.isRightButtonDown() ? -1 : 1;
    d.store (((d.load() - 1 + step + 7) % 7) + 1);
    processor.customVersion.fetch_add (1);
    repaint();
}

void KeyboardView::paint (juce::Graphics& g)
{
    using namespace colours;
    constexpr int lowNote = 24, highNote = 96; // C0 .. C6 (noms Ableton)
    const uint64_t lo = processor.soundingNotes[0].load(), hi = processor.soundingNotes[1].load();
    const int arp = processor.lastArpNote.load();
    auto sounding = [&] (int n) { return ((n < 64 ? lo : hi) >> (n % 64)) & 1ull; };
    auto isBlack = [] (int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; };

    auto r = getLocalBounds().toFloat();
    int whiteCount = 0;
    for (int n = lowNote; n <= highNote; ++n)
        whiteCount += isBlack (n) ? 0 : 1;
    const float ww = r.getWidth() / (float) whiteCount;

    // Touches blanches
    int wi = 0;
    for (int n = lowNote; n <= highNote; ++n)
    {
        if (isBlack (n))
            continue;
        auto key = juce::Rectangle<float> (r.getX() + (float) wi * ww, r.getY(), ww, r.getHeight()).reduced (0.5f, 0.0f);
        g.setColour (sounding (n) ? (n == arp ? highlight : accent) : juce::Colour (0xffcfcfd4));
        g.fillRect (key);
        g.setColour (background);
        g.drawRect (key, 1.0f);
        if (n % 12 == 0)
        {
            g.setColour (sounding (n) ? highlight : outlineStrong);
            g.setFont (monoFont (9.0f, true));
            g.drawText ("C" + juce::String (n / 12 - 2), key.removeFromBottom (14.0f), juce::Justification::centred);
        }
        ++wi;
    }

    // Touches noires
    wi = 0;
    for (int n = lowNote; n <= highNote; ++n)
    {
        if (! isBlack (n))
        {
            ++wi;
            continue;
        }
        auto key = juce::Rectangle<float> (r.getX() + (float) wi * ww - ww * 0.32f, r.getY(), ww * 0.64f, r.getHeight() * 0.6f);
        g.setColour (sounding (n) ? (n == arp ? highlight : accentBright) : background);
        g.fillRect (key);
    }
}

//==============================================================================
AnthemAudioProcessorEditor::AnthemAudioProcessorEditor (AnthemAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), progression (p), keyboard (p), dragTile (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    keyChoice.attach (*this, s, "key", "KEY");
    scaleChoice.attach (*this, s, "scale", "SCALE");
    progChoice.attach (*this, s, "prog", "PROGRESSION");
    lengthChoice.attach (*this, s, "clen", "CHORD LENGTH");
    customLenChoice.attach (*this, s, "customlen", "CUSTOM");
    typeChoice.attach (*this, s, "ctype", "TYPE");
    rhythmChoice.attach (*this, s, "rhythm", "RHYTHM");
    arpModeChoice.attach (*this, s, "arpmode", "MODE");
    arpRateChoice.attach (*this, s, "arprate", "RATE");
    outChoice.attach (*this, s, "outmode", "OUTPUT");
    octaveKnob.attach (*this, s, "octave", "OCTAVE");
    arpOctKnob.attach (*this, s, "arpoct", "OCTAVES");
    arpGateKnob.attach (*this, s, "arpgate", "GATE");
    swingKnob.attach (*this, s, "swing", "SWING");
    liftKnob.attach (*this, s, "lift", "LIFT");
    strumKnob.attach (*this, s, "strum", "STRUM");
    humanKnob.attach (*this, s, "human", "HUMAN");
    synthKnobs[3].attach (*this, s, "detune", "DETUNE");
    swingKnob.slider.setTooltip ("Swing des doubles-croches (accords et arpege). 50 % = droit, 66 % = ternaire");
    liftKnob.slider.setTooltip ("Monte toute la grille de 1 a 4 demi-tons : le changement de tonalite du dernier refrain. Automatise-le !");
    strumKnob.slider.setTooltip ("Les notes de l'accord partent l'une apres l'autre, comme une guitare");
    humanKnob.slider.setTooltip ("Petits ecarts de timing et de velocite, pour un jeu moins machine");
    synthKnobs[3].slider.setTooltip ("Ecart entre les 7 scies du supersaw : plus haut = plus large et plus trance");
    synthKnobs[0].attach (*this, s, "synth", "SYNTH");
    synthKnobs[1].attach (*this, s, "tone", "TONE");
    synthKnobs[2].attach (*this, s, "shape", "SHAPE");
    voiceLeadToggle.attach (*this, s, "voicelead", "VOICE LEAD");
    spreadToggle.attach (*this, s, "spread", "OPEN");
    bassToggle.attach (*this, s, "bass", "BASS");
    midiKeyToggle.attach (*this, s, "midikey", "MIDI KEY");
    fenvKnob.attach (*this, s, "fenv", "FLT ENV");
    fdecayKnob.attach (*this, s, "fdecay", "FLT DECAY");
    pumpKnob.attach (*this, s, "pump", "PUMP");
    layerChoice.attach (*this, s, "layer", "LAYER");
    captureToggle.attach (*this, s, "capture", "CAPTURE");
    keySendToggle.attach (*this, s, "keysend", "KEY LINK");
    fenvKnob.slider.setTooltip ("Enveloppe de filtre du supersaw : le filtre s'ouvre fort au debut de chaque note puis se referme (pluck qui claque)");
    fdecayKnob.slider.setTooltip ("Duree de l'enveloppe de filtre");
    pumpKnob.slider.setTooltip ("Pump cale sur les noires : le supersaw se creuse sur chaque temps, comme sous un sidechain de kick");
    layerChoice.box.setTooltip ("Ajoute une couche une octave au-dessus et/ou en dessous dans le supersaw (le MIDI de sortie ne change pas)");
    captureToggle.button.setTooltip ("Joue un accord (3 notes ou plus) au clavier : il est reconnu dans la tonalite et ecrit a la case suivante de la grille CUSTOM");
    keySendToggle.button.setTooltip ("Envoie la tonalite et la gamme aux autres plugins RAVIE qui ont LINK active (Acid303, Hoover, Rift, Hammer, AcidFilter)");

    addAndMakeVisible (progression);
    addAndMakeVisible (keyboard);
    addAndMakeVisible (dragTile);
    setSize (1414, 734);
}

AnthemAudioProcessorEditor::~AnthemAudioProcessorEditor() { setLookAndFeel (nullptr); }

void AnthemAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "ANTHEM", "EURODANCE CHORDS // ARPEGGIATOR");
    drawPanel (g, progPanel.toFloat(), "PROGRESSION");
    drawPanel (g, keysPanel.toFloat(), "NOTES");
    drawPanel (g, chordPanel.toFloat(), "CHORDS");
    drawPanel (g, arpPanel.toFloat(), "ARP");
    drawPanel (g, synthPanel.toFloat(), "SUPERSAW");
    drawPanel (g, morePanel.toFloat(), "SUPERSAW+ // PERFORM");
    drawSerialPlate (g, getLocalBounds(), "RVE-AN01 / V" + juce::String (JucePlugin_VersionString));
}

void AnthemAudioProcessorEditor::resized()
{
    constexpr int kw = 76;
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (56);

    progPanel = area.removeFromTop (196);
    {
        auto r = progPanel.reduced (22, 10).withTrimmedTop (16);
        auto top = r.removeFromTop (44);
        progChoice.setBounds (top.removeFromLeft (300));
        top.removeFromLeft (10);
        for (auto* c : { &keyChoice, &scaleChoice, &lengthChoice, &customLenChoice })
        {
            c->setBounds (top.removeFromLeft (c == &scaleChoice ? 170 : 110));
            top.removeFromLeft (10);
        }
        midiKeyToggle.button.setBounds (top.removeFromLeft (120).withTrimmedTop (16).withHeight (26));
        top.removeFromLeft (10);
        outChoice.setBounds (top.removeFromLeft (150));
        r.removeFromTop (8);
        progression.setBounds (r);
    }
    area.removeFromTop (10);

    keysPanel = area.removeFromTop (110);
    {
        auto r = keysPanel.reduced (22, 10).withTrimmedTop (14);
        dragTile.setBounds (r.removeFromRight (170));
        r.removeFromRight (12);
        keyboard.setBounds (r);
    }
    area.removeFromTop (10);

    morePanel = area.removeFromBottom (120);
    {
        auto r = panelInner (morePanel);
        for (auto* k : { &fenvKnob, &fdecayKnob, &pumpKnob })
            k->setBounds (r.removeFromLeft (kw + 10));
        r.removeFromLeft (16);
        layerChoice.setBounds (r.removeFromLeft (140).withTrimmedTop (12));
        r.removeFromLeft (24);
        captureToggle.button.setBounds (r.removeFromLeft (130).withTrimmedTop (28).withHeight (28));
        r.removeFromLeft (10);
        keySendToggle.button.setBounds (r.removeFromLeft (130).withTrimmedTop (28).withHeight (28));
    }
    area.removeFromBottom (10);

    chordPanel = area.removeFromLeft (44 + 120 + 8 + 4 * kw + 8 + 130);
    {
        auto r = panelInner (chordPanel);
        auto col = r.removeFromLeft (120);
        typeChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (8);
        rhythmChoice.setBounds (col.removeFromTop (44));
        r.removeFromLeft (8);
        for (auto* k : { &octaveKnob, &liftKnob, &strumKnob, &humanKnob })
            k->setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (8);
        for (auto* t : { &voiceLeadToggle, &spreadToggle, &bassToggle })
        {
            t->button.setBounds (r.removeFromTop (28).withWidth (130));
            r.removeFromTop (6);
        }
    }
    area.removeFromLeft (10);

    arpPanel = area.removeFromLeft (44 + 120 + 3 * kw + 8);
    {
        auto r = panelInner (arpPanel);
        auto col = r.removeFromLeft (120);
        arpModeChoice.setBounds (col.removeFromTop (44));
        col.removeFromTop (8);
        arpRateChoice.setBounds (col.removeFromTop (44));
        r.removeFromLeft (8);
        arpOctKnob.setBounds (r.removeFromLeft (kw));
        arpGateKnob.setBounds (r.removeFromLeft (kw));
        swingKnob.setBounds (r.removeFromLeft (kw));
    }
    area.removeFromLeft (10);

    synthPanel = area;
    {
        auto r = panelInner (synthPanel);
        layoutKnobs (r, synthKnobs, kw);
    }
}

//==============================================================================
void MidiDragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (isMouseOverOrDragging() ? colours::accent : colours::accentDim);
    g.fillRect (r);
    g.setColour (colours::accentBright);
    g.drawRect (r, 1.0f);
    const float dash[] = { 3.0f, 3.0f };
    g.setColour (colours::highlight.withAlpha (0.5f));
    auto inner = r.reduced (6.0f);
    g.drawDashedLine ({ inner.getX(), inner.getY(), inner.getRight(), inner.getY() }, dash, 2);
    g.drawDashedLine ({ inner.getX(), inner.getBottom(), inner.getRight(), inner.getBottom() }, dash, 2);
    g.setColour (colours::highlight);
    g.setFont (monoFont (13.0f, true));
    g.drawText ("DRAG MIDI", r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centredBottom);
    g.setFont (monoFont (9.0f, true));
    g.drawText (lastFile.isEmpty() ? "GLISSE VERS ABLETON" : lastFile, r.withTrimmedTop (r.getHeight() * 0.58f).reduced (8, 0),
                juce::Justification::centredTop, true);
}

void MidiDragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;
    dragging = true;
    const auto file = processor.exportMidiClip();
    if (file.existsAsFile())
    {
        lastFile = file.getFileNameWithoutExtension().toUpperCase();
        repaint();
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                   [safe = juce::Component::SafePointer<MidiDragTile> (this)]
                                                                   { if (safe != nullptr) safe->dragging = false; });
    }
    else
        dragging = false;
}

void MidiDragTile::mouseUp (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() >= 6)
    {
        dragging = false;
        return;
    }
    const auto file = processor.exportMidiClip();
    if (file.existsAsFile())
    {
        lastFile = file.getFileNameWithoutExtension().toUpperCase();
        repaint();
        file.revealToUser();
    }
}
