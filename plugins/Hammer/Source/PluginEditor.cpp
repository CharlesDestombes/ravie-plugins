#include "PluginEditor.h"
#include "Presets.h"

namespace
{
constexpr int editorWidth = 1080;
constexpr int editorHeight = 636;
constexpr int knobW = 76;
} // namespace

HammerAudioProcessorEditor::HammerAudioProcessorEditor (HammerAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      typeSelector (*p.apvts.getParameter ("dtype"), 2),
      display (p)
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> pitchParams[] = {
        { "tune", "TUNE" }, { "pstart", "START" }, { "ptime", "TIME" }, { "pcurve", "CURVE" }, { "tdrop", "DROP" } };
    for (size_t i = 0; i < pitchKnobs.size(); ++i)
        setupKnob (pitchKnobs[i], pitchParams[i].first, pitchParams[i].second);

    const std::pair<const char*, const char*> ampParams[] = {
        { "wave", "WAVE" }, { "attack", "ATTACK" }, { "hold", "HOLD" }, { "tail", "TAIL" }, { "tshape", "SHAPE" }, { "velsens", "VELO" } };
    for (size_t i = 0; i < ampKnobs.size(); ++i)
        setupKnob (ampKnobs[i], ampParams[i].first, ampParams[i].second);

    setupKnob (clickKnobs[0], "click", "LEVEL");
    setupKnob (clickKnobs[1], "ctone", "TONE");

    const std::pair<const char*, const char*> distParams[] = {
        { "drive", "DRIVE" }, { "bite", "BITE" }, { "bfreq", "FREQ" }, { "amount", "AMOUNT" }, { "tone", "TONE" }, { "crush", "CRUSH" } };
    for (size_t i = 0; i < distKnobs.size(); ++i)
        setupKnob (distKnobs[i], distParams[i].first, distParams[i].second);

    setupKnob (outputKnob, "output", "OUTPUT");

    for (auto* b : { &keyTrackButton, &clipButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    keyTrackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "keytrack", keyTrackButton);
    clipAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "clip", clipButton);

    addAndMakeVisible (typeSelector);
    setupLabel (typeLabel, "TYPE");

    // Barre de presets
    addAndMakeVisible (presetBox);
    presetBox.onChange = [this] { presetChosen(); };
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this] { savePreset(); };
    for (auto* b : { &prevButton, &nextButton, &saveButton })
        addAndMakeVisible (b);
    refreshPresetList();

    hitPad.onHit = [this] { processor.hitFromUI(); };
    addAndMakeVisible (display);
    addAndMakeVisible (hitPad);

    setSize (editorWidth, editorHeight);
    startTimerHz (5);
}

HammerAudioProcessorEditor::~HammerAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void HammerAudioProcessorEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxTextColourId, ravie::ui::colours::text);
    k.slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);
    if (auto* param = processor.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    setupLabel (k.label, name);
    k.label.setJustificationType (juce::Justification::centred);
}

void HammerAudioProcessorEditor::setupLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (ravie::ui::monoFont (11.0f, true));
    label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

//==============================================================================
void HammerAudioProcessorEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    const auto& factory = hammer::factoryPresets();
    presetBox.addSectionHeading ("FACTORY");
    for (size_t i = 0; i < factory.size(); ++i)
        presetBox.addItem (factory[i].name, (int) i + 1);

    userPresets = hammer::listUserPresets();
    if (! userPresets.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("USER");
        for (int i = 0; i < userPresets.size(); ++i)
            presetBox.addItem (userPresets[i].getFileNameWithoutExtension().toUpperCase(), userIdOffset + i);
    }

    shownPresetName.clear();
    timerCallback();
}

void HammerAudioProcessorEditor::presetChosen()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0)
        return;

    if (id >= userIdOffset)
    {
        const auto file = userPresets[id - userIdOffset];
        if (hammer::loadUserPreset (processor.apvts, file))
            processor.setPresetName (file.getFileNameWithoutExtension().toUpperCase());
    }
    else
    {
        processor.loadFactoryPreset (id - 1);
    }
}

void HammerAudioProcessorEditor::stepPreset (int delta)
{
    juce::Array<int> ids;
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        ids.add (presetBox.getItemId (i));
    if (ids.isEmpty())
        return;

    const int index = ids.indexOf (presetBox.getSelectedId());
    const int next = ((index < 0 ? 0 : index + delta) % ids.size() + ids.size()) % ids.size();
    presetBox.setSelectedId (ids[next], juce::sendNotificationSync);
}

void HammerAudioProcessorEditor::savePreset()
{
    const auto folder = hammer::userPresetFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Enregistrer le preset", folder.getChildFile ("MON KICK.hammer"), "*.hammer");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();
                              if (file == juce::File())
                                  return;
                              file = file.withFileExtension ("hammer");
                              if (hammer::saveUserPreset (processor.apvts, file))
                              {
                                  processor.setPresetName (file.getFileNameWithoutExtension().toUpperCase());
                                  refreshPresetList();
                              }
                          });
}

void HammerAudioProcessorEditor::timerCallback()
{
    // Affiche le nom du preset courant (il peut changer depuis l'hôte)
    const auto name = processor.getPresetName();
    if (name == shownPresetName)
        return;
    shownPresetName = name;

    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == name)
        {
            presetBox.setSelectedId (presetBox.getItemId (i), juce::dontSendNotification);
            return;
        }
    presetBox.setText (name, juce::dontSendNotification);
}

//==============================================================================
void HammerAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    g.fillAll (colours::background);

    drawPluginHeader (g, getWidth(), "HAMMER", "HARDCORE KICK FORGE");

    drawPanel (g, displayPanel.toFloat(), "KICK");
    drawPanel (g, pitchPanel.toFloat(), "PITCH ENVELOPE");
    drawPanel (g, ampPanel.toFloat(), "BODY / TAIL");
    drawPanel (g, clickPanel.toFloat(), "CLICK");
    drawPanel (g, distPanel.toFloat(), "DISTORTION CHAIN");
    drawPanel (g, outPanel.toFloat(), "OUT");

    // Flèches de la chaîne de distorsion : DRIVE > BITE > TYPE/AMOUNT > TONE > CRUSH
    g.setColour (colours::accent);
    for (size_t i : { (size_t) 0, (size_t) 2, (size_t) 3, (size_t) 4 })
    {
        const auto b = distKnobs[i].label.getBounds().toFloat();
        const float x = b.getRight(), y = b.getCentreY();
        juce::Path arrow;
        arrow.addTriangle (x - 3.0f, y - 4.0f, x - 3.0f, y + 4.0f, x + 3.0f, y);
        g.fillPath (arrow);
    }

    drawSerialPlate (g, getLocalBounds(), "RVE-HM01 / V" + juce::String (JucePlugin_VersionString));
}

void HammerAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    // En-tête : barre de presets
    auto header = area.removeFromTop (40);
    auto bar = header.removeFromRight (500).reduced (0, 5);
    saveButton.setBounds (bar.removeFromRight (90).reduced (3, 0));
    nextButton.setBounds (bar.removeFromRight (36).reduced (3, 0));
    prevButton.setBounds (bar.removeFromLeft (36).reduced (3, 0));
    presetBox.setBounds (bar.reduced (3, 0));
    area.removeFromTop (16);

    // Écran + pad
    displayPanel = area.removeFromTop (214);
    {
        auto r = displayPanel.reduced (22, 10).withTrimmedTop (14);
        hitPad.setBounds (r.removeFromRight (r.getHeight()).reduced (0, 4));
        r.removeFromRight (14);
        display.setBounds (r);
    }
    area.removeFromTop (10);

    auto layoutKnobs = [] (juce::Rectangle<int> r, auto& knobs)
    {
        for (auto& k : knobs)
        {
            auto cell = r.removeFromLeft (knobW);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (3, 0));
        }
    };
    auto inner = [] (juce::Rectangle<int> panel) { return panel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6); };

    // Rangée 2 : PITCH | BODY/TAIL
    auto row = area.removeFromTop (146);
    pitchPanel = row.removeFromLeft (44 + 5 * knobW + 96);
    {
        auto r = inner (pitchPanel);
        layoutKnobs (r.removeFromLeft (5 * knobW), pitchKnobs);
        r.removeFromLeft (10);
        keyTrackButton.setBounds (r.removeFromTop (44).withTrimmedTop (16).withHeight (28));
    }
    row.removeFromLeft (10);
    ampPanel = row;
    layoutKnobs (inner (ampPanel).withSizeKeepingCentre (6 * knobW, inner (ampPanel).getHeight()), ampKnobs);
    area.removeFromTop (10);

    // Rangée 3 : CLICK | DISTORTION | OUT
    row = area.removeFromTop (146);
    clickPanel = row.removeFromLeft (44 + 2 * knobW);
    layoutKnobs (inner (clickPanel), clickKnobs);
    row.removeFromLeft (10);

    distPanel = row.removeFromLeft (44 + 6 * knobW + 124);
    {
        auto r = inner (distPanel);
        // DRIVE, BITE, FREQ | TYPE | AMOUNT, TONE, CRUSH
        for (size_t i = 0; i < 2; ++i)
        {
            auto cell = r.removeFromLeft (knobW);
            distKnobs[i].label.setBounds (cell.removeFromTop (16));
            distKnobs[i].slider.setBounds (cell.reduced (3, 0));
        }
        auto freqCell = r.removeFromLeft (knobW);
        distKnobs[2].label.setBounds (freqCell.removeFromTop (16));
        distKnobs[2].slider.setBounds (freqCell.reduced (3, 0));

        auto typeCol = r.removeFromLeft (124).reduced (6, 0);
        typeLabel.setBounds (typeCol.removeFromTop (16));
        typeSelector.setBounds (typeCol.removeFromTop (64));

        for (size_t i = 3; i < 6; ++i)
        {
            auto cell = r.removeFromLeft (knobW);
            distKnobs[i].label.setBounds (cell.removeFromTop (16));
            distKnobs[i].slider.setBounds (cell.reduced (3, 0));
        }
    }
    row.removeFromLeft (10);

    outPanel = row;
    {
        auto r = inner (outPanel);
        auto cell = r.removeFromLeft (knobW);
        outputKnob.label.setBounds (cell.removeFromTop (16));
        outputKnob.slider.setBounds (cell.reduced (3, 0));
        r.removeFromLeft (8);
        clipButton.setBounds (r.removeFromTop (44).withTrimmedTop (16).withHeight (28));
    }
}
