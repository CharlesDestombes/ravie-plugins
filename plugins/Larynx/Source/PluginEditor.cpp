#include "PluginEditor.h"

#include <ravie/ui/ParamHelpers.h>

using namespace ravie::ui;

namespace
{
constexpr float spectrumTop = 0.0f, spectrumBottom = -78.0f;
} // namespace

//==============================================================================
void LarynxDisplay::timerCallback()
{
    inSpectrum.update (processor.inTap);
    outSpectrum.update (processor.outTap);
    repaint();
}

void LarynxDisplay::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto box = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (box);
    axis.area = box.reduced (10.0f, 0.0f);
    const auto plot = axis.area.withTrimmedTop (22.0f).withTrimmedBottom (16.0f);

    // La zone à dégager dans l'instru
    g.setColour (accentDim.withAlpha (0.5f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (axis.toX (2000.0f), plot.getY(), axis.toX (4000.0f), plot.getBottom()));

    g.setFont (monoFont (9.0f));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = axis.toX (hz);
        g.setColour (outline);
        g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());
        g.setColour (textDim);
        g.drawText (hz >= 1000.0f ? juce::String (juce::roundToInt (hz / 1000.0f)) + "k" : juce::String (juce::roundToInt (hz)),
                    juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 12.0f), juce::Justification::centred);
    }

    const double sr = processor.shownSampleRate();
    juce::Path inFill, outLine, between;
    std::vector<juce::Point<float>> outPoints;
    auto yOf = [&plot] (float level) { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (level - spectrumBottom) / (spectrumTop - spectrumBottom)); };
    inFill.startNewSubPath (plot.getBottomLeft());
    for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
    {
        const float hz = axis.toHz (x);
        const juce::Point<float> a (x, yOf (inSpectrum.levelAt (hz, sr))), b (x, yOf (outSpectrum.levelAt (hz, sr)));
        inFill.lineTo (a);
        if (outPoints.empty())
        {
            between.startNewSubPath (a);
            outLine.startNewSubPath (b);
        }
        else
        {
            between.lineTo (a);
            outLine.lineTo (b);
        }
        outPoints.push_back (b);
    }
    inFill.lineTo (plot.getBottomRight());
    inFill.closeSubPath();
    for (auto it = outPoints.rbegin(); it != outPoints.rend(); ++it)
        between.lineTo (*it);
    between.closeSubPath();
    between.setUsingNonZeroWinding (true);
    g.setColour (outline.brighter (0.15f));
    g.fillPath (inFill);
    g.setColour (accent.withAlpha (0.7f));
    g.fillPath (between);
    g.setColour (accentBright);
    g.strokePath (outLine, juce::PathStrokeType (1.4f));

    g.setFont (monoFont (10.0f, true));
    auto legend = box.reduced (12.0f, 5.0f).removeFromTop (12.0f);
    g.setColour (textDim);
    g.drawText ("GRIS : LA VOIX", legend.removeFromLeft (120.0f), juce::Justification::centredLeft);
    g.setColour (accentBright);
    g.drawText ("VIOLET : CE QUE LARYNX RETIRE OU AJOUTE", legend, juce::Justification::centredLeft);
    g.setColour (outlineStrong);
    g.drawRect (box, 1.0f);
}

//==============================================================================
void ReductionBar::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    const float v = value.load();
    auto text = r.removeFromRight (52.0f);
    r = r.withSizeKeepingCentre (r.getWidth(), 8.0f);
    g.setColour (background);
    g.fillRect (r);
    g.setColour (accent);
    g.fillRect (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, v / maximum)));
    g.setColour (outlineStrong);
    g.drawRect (r, 1.0f);
    g.setColour (v > 0.1f ? accentBright : textDim);
    g.setFont (monoFont (10.0f, true));
    g.drawText (v > 0.05f ? "-" + juce::String (v, 1) + " dB" : juce::String ("0 dB"), text, juce::Justification::centredRight);
}

void ReminderBar::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    g.setColour (open ? accentDim : panel);
    g.fillRect (r);
    g.setColour (isMouseOver() || open ? accentBright : outlineStrong);
    g.drawRect (r, 1.0f);
    r.reduce (14.0f, 0.0f);
    juce::String status;
    if (light != larynx::ClearanceLight::unavailable)
    {
        const bool grey = light == larynx::ClearanceLight::noEtau, green = light == larynx::ClearanceLight::cleared;
        status = grey ? "AUCUN ÉTAU TROUVÉ"_fr : (green ? "ÉTAU BAISSE LES 2-4 KHZ"_fr : "ÉTAU NE BAISSE PAS LES 2-4 KHZ"_fr);
        const auto lamp = r.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f);
        const auto colour = grey ? textDim : (green ? juce::Colour (0xff35d07f) : juce::Colour (0xffff9a1f));
        g.setColour (colour.withAlpha (grey ? 0.0f : 0.3f));
        g.fillEllipse (lamp);
        g.setColour (colour);
        g.fillEllipse (lamp.reduced (3.0f));
        r.removeFromLeft (10.0f);
    }
    g.setColour (highlight);
    g.setFont (monoFont (13.0f, true));
    g.drawText ("Instru dégagée à 2-4 kHz ?"_fr, r, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (monoFont (10.0f));
    if (status.isEmpty())
        status = "CLIC : RÉGLAGES CONSEILLÉS"_fr;
    g.drawText (open ? "CLIC : FERMER"_fr : status, r, juce::Justification::centredRight);
}

//==============================================================================
ThrowButton::ThrowButton (juce::RangedAudioParameter& param)
    : attachment (param, [this] (float v) { on = v > 0.5f; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void ThrowButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onSettings)
            onSettings();
        return;
    }
    held = true;
    attachment.beginGesture();
    attachment.setValueAsPartOfGesture (1.0f);
}

void ThrowButton::mouseUp (const juce::MouseEvent&)
{
    if (! held)
        return;
    held = false;
    attachment.setValueAsPartOfGesture (0.0f);
    attachment.endGesture();
}

void ThrowButton::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto r = getLocalBounds().toFloat();
    g.setColour (on ? accent : panelLight);
    g.fillRect (r);
    g.setColour (on || isMouseOver() ? accentBright : outlineStrong);
    g.drawRect (r, 1.0f);
    g.setColour (on ? highlight : text);
    g.setFont (monoFont (14.0f, true));
    g.drawText ("THROW", r, juce::Justification::centred);
}

ThrowPanel::ThrowPanel (juce::AudioProcessorValueTreeState& s)
{
    time.attach (*this, s, "throwtime", "TEMPS");
    knobs[0].attach (*this, s, "throwfb", "RÉPÉTITIONS"_fr);
    knobs[1].attach (*this, s, "throwlevel", "NIVEAU");
    time.box.setTooltip ("Temps entre deux repetitions, au tempo d'Ableton");
    knobs[0].slider.setTooltip ("Plus c'est haut, plus il y a de repetitions");
    knobs[1].slider.setTooltip ("Niveau des repetitions par rapport a la voix");
}

void ThrowPanel::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto r = getLocalBounds().toFloat();
    g.setColour (background.withAlpha (0.97f));
    g.fillRect (r);
    g.setColour (accent);
    g.drawRect (r, 1.5f);
    auto title = r.reduced (12.0f, 8.0f).removeFromTop (16.0f);
    g.setColour (accentBright);
    g.setFont (monoFont (12.0f, true));
    g.drawText ("RÉGLAGES DE THROW"_fr, title, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (monoFont (10.0f));
    g.drawText ("CLIC : FERMER", title, juce::Justification::centredRight);
}

void ThrowPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (22);
    time.setBounds (r.removeFromLeft (128).withSizeKeepingCentre (120, 42));
    layoutKnobs (r.withHeight (96), knobs, r.getWidth() / 2);
}

void AdvicePanel::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    g.setColour (background.withAlpha (0.96f));
    g.fillRect (r);
    g.setColour (accent);
    g.drawRect (r, 1.5f);
    r.reduce (20.0f, 14.0f);
    g.setColour (accentBright);
    g.setFont (monoFont (14.0f, true));
    g.drawText ("DÉGAGER L'INSTRU POUR LA VOIX"_fr, r.removeFromTop (22.0f), juce::Justification::centredLeft);
    g.setColour (text);
    g.setFont (monoFont (11.5f));
    g.drawFittedText ("Mets Étau sur le bus instru, preset PLACE A LA VOIX (ou Multiband Dynamics d'Ableton) :"_fr, r.removeFromTop (30.0f).toNearestInt(), juce::Justification::centredLeft, 2);
    const juce::String rows[5][2] = {
        { "BANDE"_fr, "2-4 kHz seulement"_fr },
        { "DÉCLENCHEUR"_fr, "la piste voix, en sidechain"_fr },
        { "RÉDUCTION"_fr, "environ 3 dB pour commencer"_fr },
        { "RETOUR"_fr, "environ 150 ms, pour que l'instru remonte entre les phrases"_fr },
        { "KICK"_fr, "hors du bus instru, pour garder son impact"_fr },
    };
    r.removeFromTop (6.0f);
    const float h = juce::jmin (26.0f, r.getHeight() / 5.0f);
    for (auto& row : rows)
    {
        auto line = r.removeFromTop (h);
        g.setColour (textDim);
        g.setFont (monoFont (11.0f, true));
        g.drawText (row[0], line.removeFromLeft (110.0f), juce::Justification::centredLeft);
        g.setColour (highlight);
        g.setFont (monoFont (12.0f));
        g.drawText (row[1], line, juce::Justification::centredLeft);
    }
}

//==============================================================================
LarynxAudioProcessorEditor::LarynxAudioProcessorEditor (LarynxAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      presetPicker (LarynxAudioProcessor::factoryPresets(), [&p] (int i) { p.loadFactoryPreset (i); }, [&p] { return p.presetIndex.load(); }),
      display (p),
      grainChoice (*p.apvts.getParameter ("grain"), 3),
      essBar (p.essShown, 10.0f),
      levelBar (p.levelShown, 12.0f),
      meters ({ { "IN", &p.inMeter, colours::textDim }, { "OUT", &p.outMeter, colours::accent } }),
      throwButton (*p.apvts.getParameter ("throw")),
      throwPanel (p.apvts)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    bypassToggle.attach (*this, s, "bypass", "BYPASS");
    bypassToggle.button.setTooltip ("Compare avec la voix d'origine, remise au meme volume percu : la version la plus forte ne triche plus");
    diffToggle.attach (*this, s, "diff", "DIFFÉRENCE"_fr);
    diffToggle.button.setTooltip ("Fait entendre seulement ce que Larynx change, pour reperer un De-ess ou un Clean trop fort");
    calibrateButton.setTooltip ("Ecoute 10 secondes de voix, puis ajuste le niveau d'entree et le compense en sortie : le volume ne change pas, mais les "
                                "presets reagissent pareil sur une voix faible ou forte. Un second clic annule");
    calibrateButton.onClick = [this]
    {
        if (processor.calibrator.isListening())
            processor.cancelCalibration();
        else
            processor.startCalibration();
        timerCallback();
    };
    addAndMakeVisible (calibrateButton);

    const char* ids[] = { "clean", "deess", "level", "dirt", "air" };
    const char* names[] = { "CLEAN", "DE-ESS", "LEVEL", "DIRT", "AIR" };
    const char* tips[] = { "Retire le grave inutile (coupe-bas de 20 a 200 Hz) et creuse le boueux autour de 300 Hz quand il ressort",
                           "Adoucit les s entre 5 et 9 kHz, en deux passages : avant Level et apres Air",
                           "Tient la voix au meme niveau : un compresseur rapide pour les pics, un lent pour lisser",
                           "Saturation, de douce a tres ecrasee, a volume compense. Le grain se choisit dessous",
                           "Presence a 3 kHz et brillance au-dessus de 10 kHz" };
    for (size_t k = 0; k < moduleKnobs.size(); ++k)
    {
        moduleKnobs[k].attach (*this, s, ids[k], names[k]);
        moduleKnobs[k].slider.setTooltip (tips[k]);
    }
    addAndMakeVisible (grainChoice);
    addAndMakeVisible (essBar);
    addAndMakeVisible (levelBar);
    outKnobs[0].attach (*this, s, "mix", "MIX");
    outKnobs[1].attach (*this, s, "output", "SORTIE");
    outKnobs[0].slider.setTooltip ("Dosage entre voix d'origine et voix traitee");
    outKnobs[1].slider.setTooltip ("Niveau final");
    reminder.setTooltip ("Si l'instru occupe les 2-4 kHz, la voix reste masquee meme bien traitee");
    reminder.onClick = [this] { showAdvice (! advice.isVisible()); };
    advice.onClose = [this] { showAdvice (false); };
    throwButton.setTooltip ("Tant qu'il est enfonce, la voix part dans un delay sale ; relache, les repetitions finissent seules. Automatisable. Clic droit : temps, repetitions et niveau");
    throwButton.onSettings = [this] { showThrowSettings (! throwPanel.isVisible()); };
    throwPanel.onClose = [this] { showThrowSettings (false); };

    addAndMakeVisible (presetPicker);
    addAndMakeVisible (display);
    addAndMakeVisible (meters);
    addAndMakeVisible (reminder);
    addChildComponent (advice);
    addAndMakeVisible (throwButton);
    addChildComponent (throwPanel);
    setSize (1040, 640);
    timerCallback();
    startTimerHz (8);
}

LarynxAudioProcessorEditor::~LarynxAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void LarynxAudioProcessorEditor::showAdvice (bool shouldShow)
{
    advice.setVisible (shouldShow);
    if (shouldShow)
        advice.toFront (false);
    reminder.open = shouldShow;
    reminder.repaint();
}

void LarynxAudioProcessorEditor::showThrowSettings (bool shouldShow)
{
    throwPanel.setVisible (shouldShow);
    if (shouldShow)
        throwPanel.toFront (false);
}

void LarynxAudioProcessorEditor::timerCallback()
{
    if (const auto light = processor.light.get(); light != reminder.light)
    {
        reminder.light = light;
        reminder.repaint();
    }
    const bool listening = processor.calibrator.isListening();
    calibrateButton.setColour (juce::TextButton::buttonColourId, listening ? colours::accent : colours::panelLight);
    calibrateButton.setButtonText (listening ? "ÉCOUTE... "_fr + juce::String (juce::roundToInt (std::ceil (processor.calibrator.secondsLeft()))) + " S" : juce::String ("CALIBRER"));
    grainChoice.setAlpha (processor.apvts.getRawParameterValue ("dirt")->load() > 0.0f ? 1.0f : 0.4f);
    repaint (rightPanel.withHeight (110)); // valeur du calibrage
}

void LarynxAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "LARYNX", "VOCAL // CHANNEL");
    drawPanel (g, displayPanel.toFloat(), "SPECTRE");
    drawPanel (g, modulePanel.toFloat(), "VOIX");
    drawPanel (g, rightPanel.toFloat(), "SORTIE");

    // Le sens du signal, entre les boutons
    g.setColour (colours::outlineStrong);
    g.setFont (monoFont (14.0f, true));
    for (size_t k = 1; k < moduleKnobs.size(); ++k)
    {
        const auto r = moduleKnobs[k].slider.getBounds();
        const int x = (moduleKnobs[k - 1].slider.getBounds().getCentreX() + r.getCentreX()) / 2;
        g.drawText (">", x - 10, r.getY() + 30, 20, 20, juce::Justification::centred);
    }
    const float trim = processor.apvts.getRawParameterValue ("calib")->load();
    g.setColour (colours::textDim);
    g.setFont (monoFont (10.0f));
    g.drawText (std::abs (trim) < 0.05f ? "PAS ENCORE CALIBRÉ"_fr : "ENTRÉE "_fr + param::dbText (trim),
                calibrateButton.getBounds().translated (0, calibrateButton.getHeight() + 2).withHeight (14), juce::Justification::centred);
    drawSerialPlate (g, getLocalBounds(), "RVE-LX01 / V" + juce::String (JucePlugin_VersionString));
}

void LarynxAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    auto header = area.removeFromTop (40);
    presetPicker.setBounds (header.removeFromRight (280).reduced (0, 7));
    header.removeFromRight (10);
    bypassToggle.button.setBounds (header.removeFromRight (110).reduced (0, 7));
    area.removeFromTop (16);

    rightPanel = area.removeFromRight (200);
    area.removeFromRight (10);
    {
        auto r = panelInner (rightPanel);
        calibrateButton.setBounds (r.removeFromTop (32));
        r.removeFromTop (20);
        diffToggle.button.setBounds (r.removeFromTop (28));
        r.removeFromTop (12);
        layoutKnobs (r.removeFromTop (96), outKnobs, r.getWidth() / 2);
        r.removeFromTop (10);
        meters.setBounds (r.withTrimmedBottom (12).withSizeKeepingCentre (110, r.getHeight() - 12));
    }

    auto strip = area.removeFromBottom (36);
    throwButton.setBounds (strip.removeFromRight (140));
    strip.removeFromRight (10);
    reminder.setBounds (strip);
    area.removeFromBottom (10);
    modulePanel = area.removeFromBottom (204);
    area.removeFromBottom (10);
    displayPanel = area;
    display.setBounds (displayPanel.reduced (12, 8).withTrimmedTop (14));
    advice.setBounds (display.getBounds().reduced (40, 6));
    throwPanel.setBounds (juce::Rectangle<int> (340, 146).withBottomY (throwButton.getY() - 6).withX (throwButton.getRight() - 340));

    auto r = panelInner (modulePanel);
    const int w = r.getWidth() / 5;
    for (size_t k = 0; k < moduleKnobs.size(); ++k)
    {
        auto cell = r.removeFromLeft (w);
        moduleKnobs[k].setBounds (cell.removeFromTop (128).reduced (6, 0));
        cell.removeFromTop (8);
        auto below = cell.removeFromTop (26);
        if (k == 1)
            essBar.setBounds (below.withTrimmedRight (24));
        if (k == 2)
            levelBar.setBounds (below.withTrimmedRight (24));
        if (k == 3)
            grainChoice.setBounds (below.withSizeKeepingCentre (w + 34, 26));
    }
}
