#include "PluginEditor.h"

using namespace ravie::ui;

namespace
{
constexpr int kw = 70;
const char* sceneNames[] = { "TUNNEL", "PARTICLES", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH" };
} // namespace

//==============================================================================
void MeterView::timerCallback()
{
    const auto k = processor.features.kickCount.load(), h = processor.features.hatCount.load();
    if (k != seenKicks)
    {
        seenKicks = k;
        kickLed = 1.0f;
    }
    if (h != seenHats)
    {
        seenHats = h;
        hatLed = 1.0f;
    }
    kickLed *= 0.75f;
    hatLed *= 0.7f;
    repaint();
}

void MeterView::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    auto leds = r.removeFromLeft (52.0f);
    auto drawLed = [&] (juce::Rectangle<float> area, const juce::String& name, float v)
    {
        auto led = area.removeFromTop (area.getHeight() * 0.6f).withSizeKeepingCentre (26.0f, 26.0f);
        if (v > 0.05f)
        {
            g.setColour (accent.withAlpha (0.3f * v));
            g.fillRect (led.expanded (5.0f));
        }
        g.setColour (v > 0.05f ? accentBright.interpolatedWith (highlight, v * 0.5f) : outline);
        g.fillRect (led);
        g.setColour (background);
        g.drawRect (led, 1.0f);
        g.setColour (textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText (name, area, juce::Justification::centredTop);
    };
    drawLed (leds.removeFromTop (leds.getHeight() * 0.5f), "KICK", kickLed);
    drawLed (leds, "HATS", hatLed);

    r.removeFromLeft (10.0f);
    static const char* names[] = { "SUB", "LOW", "MID", "HI", "AIR" };
    const float bw = r.getWidth() / (float) prism::numBands;
    for (int b = 0; b < prism::numBands; ++b)
    {
        auto col = juce::Rectangle<float> (r.getX() + (float) b * bw, r.getY(), bw, r.getHeight()).reduced (5.0f, 0.0f);
        auto label = col.removeFromBottom (16.0f);
        g.setColour (panelLight);
        g.fillRect (col);
        const float v = juce::jlimit (0.0f, 1.0f, processor.features.bands[b].load());
        g.setColour (accent);
        g.fillRect (col.withTop (col.getBottom() - col.getHeight() * v));
        g.setColour (outlineStrong);
        g.drawRect (col, 1.0f);
        g.setColour (textDim);
        g.setFont (monoFont (10.0f, true));
        g.drawText (names[b], label, juce::Justification::centred);
    }
}

//==============================================================================
StageWindow::StageWindow (PrismAudioProcessor& p, juce::Rectangle<int> screenArea, std::function<void()> onClose)
    : view (p), closeCallback (std::move (onClose))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    addAndMakeVisible (view);
    view.onDoubleClick = [this] { if (closeCallback) closeCallback(); };
    setBounds (screenArea);
    addToDesktop (0);
    setAlwaysOnTop (true);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

StageWindow::~StageWindow() { removeFromDesktop(); }

bool StageWindow::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && closeCallback)
    {
        closeCallback();
        return true;
    }
    return false;
}

//==============================================================================
PrismAudioProcessorEditor::PrismAudioProcessorEditor (PrismAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), view (p), meters (p),
      sceneSelector (*p.apvts.getParameter ("scene"), 4)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;
    addAndMakeVisible (view);
    addAndMakeVisible (meters);
    addAndMakeVisible (sceneSelector);
    view.onDoubleClick = [this] { openStage(); };

    autoChoice.attach (*this, s, "autobars", "AUTO EVERY");
    paletteChoice.attach (*this, s, "palette", "PALETTE");
    sensKnob.attach (*this, s, "sens", "SENS");
    speedKnob.attach (*this, s, "speed", "SPEED");
    trailsKnob.attach (*this, s, "trails", "TRAILS");
    intensityKnob.attach (*this, s, "intensity", "INTENSITY");
    safeToggle.attach (*this, s, "safe", "FLASH SAFE");
    sensKnob.slider.setTooltip ("Sensibilite de la detection : plus haut = des coups plus faibles font reagir les visuels");
    speedKnob.slider.setTooltip ("Vitesse generale des animations");
    trailsKnob.slider.setTooltip ("Remanence : les images precedentes laissent une trainee");
    intensityKnob.slider.setTooltip ("Luminosite generale");
    safeToggle.button.setTooltip ("Allume (conseille) : au plus 3 flashs de lumiere par seconde. Des flashs plus rapides "
                                  "peuvent declencher des crises chez les personnes epileptiques photosensibles.");

    styleLabel (screenLabel, "SCREEN", juce::Justification::centredLeft);
    addAndMakeVisible (screenLabel);
    addAndMakeVisible (screenBox);
    screenBox.setTooltip ("Ecran ou s'affiche le plein ecran (un videoprojecteur branche apparait ici)");
    stageButton.setTooltip ("Affiche les visuels en plein ecran sur l'ecran choisi. Echap ou double-clic pour revenir. "
                            "Double-clic sur la vue = raccourci.");
    stageButton.onClick = [this] { stage != nullptr ? closeStage() : openStage(); };
    addAndMakeVisible (stageButton);
    nowLabel.setFont (monoFont (11.0f, true));
    nowLabel.setColour (juce::Label::textColourId, colours::accentBright);
    nowLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (nowLabel);
    refreshScreens();

    startTimerHz (8);
    setSize (1280, 728);
}

PrismAudioProcessorEditor::~PrismAudioProcessorEditor()
{
    stopTimer();
    stage.reset();
    setLookAndFeel (nullptr);
}

void PrismAudioProcessorEditor::refreshScreens()
{
    const auto& displays = juce::Desktop::getInstance().getDisplays().displays;
    const int previous = screenBox.getSelectedId();
    screenBox.clear (juce::dontSendNotification);
    for (int i = 0; i < displays.size(); ++i)
    {
        const auto area = displays.getReference (i).logicalBounds.toNearestInt();
        screenBox.addItem (juce::String (i + 1) + " : " + juce::String (area.getWidth()) + "x" + juce::String (area.getHeight())
                               + (displays.getReference (i).isMain ? " PRINC." : ""),
                           i + 1);
    }
    // Par défaut : le dernier écran (souvent le vidéoprojecteur / l'écran externe)
    screenBox.setSelectedId (previous > 0 && previous <= displays.size() ? previous : juce::jmax (1, displays.size()),
                             juce::dontSendNotification);
}

void PrismAudioProcessorEditor::openStage()
{
    if (stage != nullptr)
        return;
    const auto& displays = juce::Desktop::getInstance().getDisplays().displays;
    if (displays.isEmpty())
        return;
    const int index = juce::jlimit (0, displays.size() - 1, screenBox.getSelectedId() - 1);
    view.setPaused (true);
    stage = std::make_unique<StageWindow> (processor, displays.getReference (index).logicalBounds.toNearestInt(),
                                           [safe = juce::Component::SafePointer<PrismAudioProcessorEditor> (this)]
                                           {
                                               // fermeture différée : on ne détruit pas la fenêtre pendant son propre événement
                                               juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeStage(); });
                                           });
    stageButton.setButtonText ("FERMER");
}

void PrismAudioProcessorEditor::closeStage()
{
    stage.reset();
    view.setPaused (false);
    stageButton.setButtonText ("PLEIN ECRAN");
}

void PrismAudioProcessorEditor::timerCallback()
{
    const bool autoMode = (int) processor.apvts.getRawParameterValue ("scene")->load() == PrismAudioProcessor::autoScene;
    autoChoice.box.setEnabled (autoMode);
    autoChoice.box.setAlpha (autoMode ? 1.0f : 0.4f);
    const int shown = juce::jlimit (0, prism::numScenes - 1, (stage != nullptr ? stage->view : view).shownScene.load());
    nowLabel.setText ((autoMode ? "AUTO > " : "") + juce::String (sceneNames[shown]), juce::dontSendNotification);
    if (screenBox.getNumItems() != juce::Desktop::getInstance().getDisplays().displays.size())
        refreshScreens();
}

void PrismAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "PRISM", "AUDIO-REACTIVE VISUALS // 7 SCENES");
    drawPanel (g, viewPanel.toFloat(), "VISUAL");
    drawPanel (g, scenePanel.toFloat(), "SCENE");
    drawPanel (g, reactPanel.toFloat(), "REACT");
    drawPanel (g, stagePanel.toFloat(), "STAGE");
    drawPanel (g, meterPanel.toFloat(), "LISTEN");
    drawSerialPlate (g, getLocalBounds(), "RVE-PR01 / V" + juce::String (JucePlugin_VersionString));
}

void PrismAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (56);
    viewPanel = area.removeFromTop (460);
    {
        auto r = viewPanel.reduced (12, 8).withTrimmedTop (18);
        nowLabel.setBounds (viewPanel.getRight() - 230, viewPanel.getY() + 4, 210, 18);
        view.setBounds (r);
    }
    area.removeFromTop (10);

    scenePanel = area.removeFromLeft (410);
    {
        auto r = scenePanel.reduced (22, 8).withTrimmedTop (18);
        sceneSelector.setBounds (r.removeFromTop (62));
        r.removeFromTop (12);
        autoChoice.setBounds (r.removeFromLeft (170));
        r.removeFromLeft (16);
        paletteChoice.setBounds (r.removeFromLeft (170));
    }
    area.removeFromLeft (10);
    reactPanel = area.removeFromLeft (44 + 4 * kw);
    {
        auto r = panelInner (reactPanel);
        for (auto* k : { &sensKnob, &speedKnob, &trailsKnob, &intensityKnob })
            k->setBounds (r.removeFromLeft (kw));
    }
    area.removeFromLeft (10);
    stagePanel = area.removeFromLeft (230);
    {
        auto r = stagePanel.reduced (22, 8).withTrimmedTop (18);
        safeToggle.button.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        screenLabel.setBounds (r.removeFromTop (16));
        screenBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        stageButton.setBounds (r.removeFromTop (28));
    }
    area.removeFromLeft (10);
    meterPanel = area;
    meters.setBounds (meterPanel.reduced (18, 8).withTrimmedTop (20));
}
