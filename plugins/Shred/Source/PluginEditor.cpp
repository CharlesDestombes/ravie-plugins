#include "PluginEditor.h"

using namespace ravie::ui;

void SliceDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    auto area = getLocalBounds().toFloat();
    auto labels = area.removeFromBottom (14.0f);
    auto r = area;

    g.setColour (background);
    g.fillRect (r);

    const int64_t total = processor.visTotal.load();
    const int binSize = juce::jmax (1, processor.visBinSize.load());
    const int64_t curBin = total / binSize;
    const int binsShown = ShredAudioProcessor::numBins / 2; // 4 s
    const float cy = r.getCentreY(), halfH = r.getHeight() * 0.45f;
    const int64_t windowStart = total - (int64_t) binsShown * binSize;
    auto xFor = [&] (int64_t sample) { return r.getX() + r.getWidth() * (float) (sample - windowStart) / (float) ((int64_t) binsShown * binSize); };

    // Tranche en cours de lecture
    const int64_t s0 = processor.visSliceStart.load(), sl = processor.visSliceLen.load();
    if (sl > 0 && s0 + sl > windowStart)
    {
        const float x0 = juce::jmax (r.getX(), xFor (s0)), x1 = juce::jmin (r.getRight(), xFor (s0 + sl));
        g.setColour (accent.withAlpha (0.18f + 0.3f * flash));
        g.fillRect (juce::Rectangle<float> (x0, r.getY(), x1 - x0, r.getHeight()));
        g.setColour (accent);
        g.fillRect (juce::Rectangle<float> (x0, r.getY(), 2.0f, r.getHeight()));
    }

    // Forme d'onde
    for (int px = 0; px < (int) r.getWidth(); ++px)
    {
        const int64_t b = curBin - binsShown + (int64_t) ((float) px / r.getWidth() * (float) binsShown);
        if (b < 0)
            continue;
        const float peak = juce::jmin (1.0f, processor.bins[(size_t) (b % ShredAudioProcessor::numBins)].load (std::memory_order_relaxed));
        const float h = peak * halfH;
        g.setColour (outlineStrong.brighter (0.3f));
        g.fillRect (r.getX() + (float) px, cy - h, 1.0f, juce::jmax (1.0f, 2.0f * h));
    }

    // Transitoires détectés
    for (auto& o : processor.visOnsets)
    {
        const int64_t pos = o.load (std::memory_order_relaxed);
        if (pos < windowStart || pos > total)
            continue;
        const float x = xFor (pos);
        g.setColour (highlight);
        g.fillRect (juce::Rectangle<float> (x - 0.5f, r.getY(), 1.0f, r.getHeight()));
        juce::Path tri;
        tri.addTriangle (x - 4.0f, r.getY(), x + 4.0f, r.getY(), x, r.getY() + 6.0f);
        g.fillPath (tri);
    }

    g.setColour (accent);
    g.fillRect (juce::Rectangle<float> (r.getRight() - 2.0f, r.getY(), 2.0f, r.getHeight()));
    g.setColour (outlineStrong.interpolatedWith (highlight, flash));
    g.drawRect (r, 1.0f + 2.0f * flash);

    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    for (int s = 0; s <= 4; ++s)
    {
        const float x = r.getRight() - (float) s / 4.0f * r.getWidth();
        g.drawText (s == 0 ? juce::String ("NOW") : "-" + juce::String (s) + "S", juce::Rectangle<float> (x - 40.0f, labels.getY() + 1.0f, 40.0f, 12.0f),
                    s == 0 ? juce::Justification::centredRight : juce::Justification::centred);
    }
    g.setColour (text);
    g.drawText ("| TRANSITOIRE   [] TRANCHE REJOUEE", r.reduced (8.0f, 4.0f).removeFromTop (12.0f), juce::Justification::topLeft);
    const bool pitchKeys = processor.apvts.getRawParameterValue ("keys")->load() > 0.5f;
    g.drawText (pitchKeys ? "CLAVIER MIDI (PITCH) : LA SYLLABE TRANSPOSEE, C3 = HAUTEUR D'ORIGINE"
                          : "CLAVIER MIDI : C CHOP / C# ROLL / D ROLL X2 / D# TAPE STOP / E CHOP INVERSE", r.reduced (8.0f, 4.0f).removeFromTop (12.0f),
                juce::Justification::topRight);
}

//==============================================================================
ShredAudioProcessorEditor::ShredAudioProcessorEditor (ShredAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (ShredAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p),
      stepRow ({ [&p] (int i) { return p.currentPattern().get (i); }, [&p] (int i, int s) { p.currentPattern().set (i, s); },
                 [&p] { return p.currentPattern().getVersion() + (uint32_t) p.playingBank.load() * 0x10000u; }, [&p] { return p.getPatternLength(); }, &p.playingStep,
                 shred::maxSteps, { "", "CHOP", "ROLL", "STOP" }, "STEP" })
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    sliceKnobs[0].attach (*this, s, "sens", "SENS");
    sliceKnobs[1].attach (*this, s, "gate", "GATE");
    sliceKnobs[2].attach (*this, s, "chance", "CHANCE");
    sliceKnobs[3].attach (*this, s, "reverse", "REVERSE");
    rollKnobs[0].attach (*this, s, "ramp", "PITCH RAMP");
    rollKnobs[1].attach (*this, s, "decay", "DECAY");
    outKnobs[0].attach (*this, s, "mix", "MIX");
    outKnobs[1].attach (*this, s, "output", "OUTPUT");
    lengthKnob.attach (*this, s, "length", "LENGTH");
    rateChoice.attach (*this, s, "rate", "STEP");
    burstChoice.attach (*this, s, "burst", "BURST");
    lockToggle.attach (*this, s, "lock", "LOCK");
    chainChoice.attach (*this, s, "chain", "CHAIN");
    keysChoice.attach (*this, s, "keys", "KEYS");
    chainChoice.box.setTooltip ("Enchaine 2 ou 4 patterns a partir de celui choisi, un tour de sequenceur chacun.");
    keysChoice.box.setTooltip ("EFFECTS : les notes declenchent CHOP / ROLL / STOP.  PITCH : chaque note rejoue la derniere syllabe "
                               "a sa hauteur (C3 = origine), legato = meme syllabe.");

    for (int b = 0; b < shred::numBanks; ++b)
    {
        auto& btn = bankButtons[(size_t) b];
        btn.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + b)));
        btn.setClickingTogglesState (false);
        btn.setTooltip ("Pattern " + btn.getButtonText() + " (affiche et edite celui qui joue)");
        btn.onClick = [this, b]
        {
            if (auto* prm = processor.apvts.getParameter ("bank"))
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) b));
            processor.playingBank.store (b);
        };
        addAndMakeVisible (btn);
    }

    randomButton.onClick = [this] { processor.currentPattern().randomise (processor.uiRandom); };
    resetButton.onClick = [this] { processor.currentPattern().loadDefault(); };
    clearButton.onClick = [this] { processor.currentPattern().clear(); };
    for (auto* b : { &randomButton, &resetButton, &clearButton })
        addAndMakeVisible (b);

    // GESTE : appuyer = départ, relâcher = coupure (les notes F / F# font la même chose au clavier)
    gestureLenChoice.attach (*this, s, "glen", "LENGTH");
    gestureLenChoice.box.setTooltip ("Duree du geste (s'il est tenu jusqu'au bout)");
    gesturePitchKnob.attach (*this, s, "gpitch", "PITCH");
    gestureUpButton.setTooltip ("Maintiens : la derniere syllabe se repete de plus en plus vite, monte et s'amincit (montee facon Stutter Edit). "
                                "Au clavier : note F (toutes octaves), en mode KEYS EFFECTS.");
    gestureDownButton.setTooltip ("Maintiens : la syllabe ralentit, descend et s'assourdit. Au clavier : note F#.");
    auto hook = [this] (juce::TextButton& b, bool& wasDown, bool up)
    {
        b.onStateChange = [this, &b, &wasDown, up]
        {
            const bool down = b.isDown();
            if (down == wasDown)
                return;
            wasDown = down;
            if (down)
                processor.pressGesture (up);
            else
                processor.releaseGesture();
        };
        addAndMakeVisible (b);
    };
    hook (gestureUpButton, gestureUpDown, true);
    hook (gestureDownButton, gestureDownDown, false);

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    addAndMakeVisible (stepRow);
    setSize (1400, 624);
    startTimerHz (10);
}

ShredAudioProcessorEditor::~ShredAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ShredAudioProcessorEditor::timerCallback()
{
    const int b = processor.playingBank.load();
    if (b == shownBank)
        return;
    shownBank = b;
    for (int i = 0; i < shred::numBanks; ++i)
        bankButtons[(size_t) i].setToggleState (i == b, juce::dontSendNotification);
}

void ShredAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "SHRED", "ACAPELLA SLICER // STUTTER");
    drawPanel (g, displayPanel.toFloat(), "SLICES");
    drawPanel (g, slicePanel.toFloat(), "DETECT / SLICE");
    drawPanel (g, rollPanel.toFloat(), "ROLL");
    drawPanel (g, outPanel.toFloat(), "OUT");
    drawPanel (g, gesturePanel.toFloat(), "GESTURE");
    drawPanel (g, seqPanel.toFloat(), "SEQUENCER");
    drawSerialPlate (g, getLocalBounds(), "RVE-SH01 / V" + juce::String (JucePlugin_VersionString));
}

void ShredAudioProcessorEditor::resized()
{
    constexpr int kw = 78;
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    auto buttons = header.removeFromRight (330).reduced (0, 5);
    for (auto* b : { &randomButton, &resetButton, &clearButton })
        b->setBounds (buttons.removeFromLeft (110).reduced (3, 0));
    header.removeFromRight (10);
    presetPicker.setBounds (header.removeFromRight (300).reduced (0, 7));
    area.removeFromTop (16);

    displayPanel = area.removeFromTop (190);
    display.setBounds (displayPanel.reduced (22, 10).withTrimmedTop (14));
    area.removeFromTop (10);

    auto row = area.removeFromTop (146);
    slicePanel = row.removeFromLeft (44 + 4 * kw);
    layoutKnobs (panelInner (slicePanel), sliceKnobs, kw);
    row.removeFromLeft (10);
    rollPanel = row.removeFromLeft (44 + 110 + 2 * kw);
    {
        auto r = panelInner (rollPanel);
        burstChoice.setBounds (r.removeFromLeft (100).withTrimmedTop (16));
        r.removeFromLeft (10);
        layoutKnobs (r, rollKnobs, kw);
    }
    row.removeFromLeft (10);
    outPanel = row.removeFromLeft (44 + 2 * kw);
    layoutKnobs (panelInner (outPanel), outKnobs, kw);
    row.removeFromLeft (10);
    gesturePanel = row;
    {
        auto r = panelInner (gesturePanel);
        auto col = r.removeFromLeft (140).withTrimmedTop (6);
        gestureUpButton.setBounds (col.removeFromTop (40));
        col.removeFromTop (8);
        gestureDownButton.setBounds (col.removeFromTop (40));
        r.removeFromLeft (12);
        gestureLenChoice.setBounds (r.removeFromLeft (100).withTrimmedTop (10));
        r.removeFromLeft (10);
        gesturePitchKnob.setBounds (r.removeFromLeft (kw));
    }
    area.removeFromTop (10);

    seqPanel = area;
    auto r = seqPanel.reduced (22, 10).withTrimmedTop (16);
    auto left = r.removeFromLeft (110);
    rateChoice.setBounds (left.removeFromTop (44));
    left.removeFromTop (8);
    lockToggle.button.setBounds (left.removeFromTop (28));
    r.removeFromLeft (8);
    auto banksCol = r.removeFromLeft (110);
    {
        auto top = banksCol.removeFromTop (26);
        const int bw = top.getWidth() / shred::numBanks;
        for (auto& btn : bankButtons)
            btn.setBounds (top.removeFromLeft (bw).reduced (1, 0));
        banksCol.removeFromTop (4);
        chainChoice.setBounds (banksCol.removeFromTop (44));
        banksCol.removeFromTop (4);
        keysChoice.setBounds (banksCol.removeFromTop (44));
    }
    r.removeFromLeft (8);
    lengthKnob.setBounds (r.removeFromLeft (kw));
    r.removeFromLeft (8);
    stepRow.setBounds (r.withTrimmedTop (6).withTrimmedBottom (6));
}
