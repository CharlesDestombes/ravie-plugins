#include "PluginEditor.h"
#include <ravie/ui/Tooltips.h>

#include <random>

namespace
{
constexpr int editorWidth = 1080;
constexpr int editorHeight = 626;
} // namespace

RiftAudioProcessorEditor::RiftAudioProcessorEditor (RiftAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), cloud (p)
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<const char*, const char*> grainParams[] = {
        { "size", "SIZE" },     { "density", "DENSITY" }, { "spray", "SPRAY" }, { "pitch", "PITCH" },
        { "spread", "SPREAD" }, { "reverse", "REVERSE" }, { "width", "WIDTH" }, { "shape", "SHAPE" },
        { "cloud", "CLOUD" },   { "feedback", "FEEDBACK" },
    };
    for (size_t i = 0; i < grainKnobs.size(); ++i)
        setupKnob (grainKnobs[i], grainParams[i].first, grainParams[i].second);

    setupKnob (glitchKnobs[0], "stutter", "STUTTER");
    setupKnob (glitchKnobs[1], "chaos", "CHAOS");

    setupKnob (spaceKnobs[0], "dfb", "D.FEEDBK");
    setupKnob (spaceKnobs[1], "dmix", "D.LEVEL");
    setupKnob (spaceKnobs[2], "rsize", "R.SIZE");
    setupKnob (spaceKnobs[3], "rmix", "R.LEVEL");

    setupKnob (masterKnobs[0], "tone", "TONE");
    setupKnob (masterKnobs[1], "mix", "MIX");
    setupKnob (masterKnobs[2], "output", "OUTPUT");

    rateBox.addItemList (RiftAudioProcessor::rateChoices, 1);
    delayBox.addItemList (RiftAudioProcessor::delayChoices, 1);
    addAndMakeVisible (rateBox);
    addAndMakeVisible (delayBox);
    rateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "rate", rateBox);
    delayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "dtime", delayBox);
    setupLabel (rateLabel, "RATE");
    setupLabel (delayLabel, "DELAY");

    for (auto* b : { &syncButton, &freezeButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "sync", syncButton);
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "freeze", freezeButton);

    diceButton.onClick = [this] { rollDice(); };
    initButton.onClick = [this] { initialise(); };
    addAndMakeVisible (diceButton);
    addAndMakeVisible (initButton);

    addAndMakeVisible (cloud);

    setSize (editorWidth, editorHeight);
}

RiftAudioProcessorEditor::~RiftAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void RiftAudioProcessorEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& name)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxTextColourId, ravie::ui::colours::text);
    k.slider.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramId, k.slider);
    k.slider.setTooltip (ravie::ui::tooltipFor (processor.getName(), paramId));
    if (auto* param = processor.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    setupLabel (k.label, name);
    k.label.setJustificationType (juce::Justification::centred);
}

void RiftAudioProcessorEditor::setupLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (ravie::ui::monoFont (11.0f, true));
    label.setColour (juce::Label::textColourId, ravie::ui::colours::textDim);
    label.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (label);
}

void RiftAudioProcessorEditor::rollDice()
{
    // Tire au sort les réglages de texture (pas le mix, le volume ni le freeze),
    // dans des plages choisies pour rester musicales.
    struct Range { const char* id; float lo, hi; };
    static constexpr Range ranges[] = {
        { "size", 0.15f, 0.85f },  { "density", 0.2f, 0.8f }, { "spray", 0.0f, 0.9f },   { "spread", 0.0f, 0.8f },
        { "reverse", 0.0f, 0.8f }, { "width", 0.4f, 1.0f },   { "shape", 0.0f, 1.0f },   { "stutter", 0.0f, 0.55f },
        { "chaos", 0.1f, 0.8f },   { "dfb", 0.15f, 0.8f },    { "dmix", 0.1f, 0.6f },    { "rsize", 0.4f, 1.0f },
        { "rmix", 0.2f, 0.8f },    { "tone", 0.3f, 0.7f },    { "feedback", 0.0f, 0.5f }, { "rate", 0.0f, 1.0f },
        { "dtime", 0.0f, 1.0f },
    };

    std::mt19937 rng (std::random_device {}());
    std::uniform_real_distribution<float> uni (0.0f, 1.0f);
    for (const auto& r : ranges)
    {
        if (auto* param = processor.apvts.getParameter (r.id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (r.lo + (r.hi - r.lo) * uni (rng));
            param->endChangeGesture();
        }
    }

    // Pitch : surtout des intervalles consonants
    static constexpr float pitches[] = { 0.0f, 0.0f, 0.0f, 12.0f, -12.0f, 7.0f, -5.0f, 5.0f };
    if (auto* pitch = processor.apvts.getParameter ("pitch"))
    {
        pitch->beginChangeGesture();
        pitch->setValueNotifyingHost (pitch->convertTo0to1 (pitches[rng() % 8]));
        pitch->endChangeGesture();
    }
}

void RiftAudioProcessorEditor::initialise()
{
    for (auto* param : processor.getParameters())
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }
}

void RiftAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    g.fillAll (colours::background);

    drawPluginHeader (g, getWidth(), "RIFT", "GRANULAR // GLITCH // SPACE");

    drawPanel (g, cloudPanel.toFloat(), "CLOUD");
    drawPanel (g, grainPanel.toFloat(), "GRAIN");
    drawPanel (g, glitchPanel.toFloat(), "GLITCH");
    drawPanel (g, spacePanel.toFloat(), "SPACE");
    drawPanel (g, masterPanel.toFloat(), "MASTER");
    drawGroupDivider (g, grainDividerX, (float) grainPanel.getY() + 26.0f, (float) grainPanel.getBottom() - 12.0f);

    drawSerialPlate (g, getLocalBounds(), "RVE-RF01 / V" + juce::String (JucePlugin_VersionString));
}

void RiftAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (40);
    auto buttons = header.removeFromRight (370).reduced (0, 5);
    freezeButton.setBounds (buttons.removeFromRight (140).reduced (3, 0));
    initButton.setBounds (buttons.removeFromRight (110).reduced (3, 0));
    diceButton.setBounds (buttons.removeFromRight (110).reduced (3, 0));
    area.removeFromTop (16);

    // Nuage
    cloudPanel = area.removeFromTop (220);
    cloud.setBounds (cloudPanel.reduced (22, 10).withTrimmedTop (14));
    area.removeFromTop (10);

    // Grains : 8 potards de grain | 2 potards de nuage
    grainPanel = area.removeFromTop (146);
    {
        auto r = grainPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        const int w = r.getWidth() / (int) grainKnobs.size();
        for (size_t i = 0; i < grainKnobs.size(); ++i)
        {
            if (i == 8)
                grainDividerX = (float) r.getX();
            auto cell = r.removeFromLeft (w);
            grainKnobs[i].label.setBounds (cell.removeFromTop (16));
            grainKnobs[i].slider.setBounds (cell.reduced (6, 0));
        }
    }
    area.removeFromTop (10);

    // Rangée du bas : GLITCH | SPACE | MASTER
    auto bottom = area;
    constexpr int knobW = 78;

    auto layoutKnobs = [] (juce::Rectangle<int> r, auto& knobs)
    {
        for (auto& k : knobs)
        {
            auto cell = r.removeFromLeft (knobW);
            k.label.setBounds (cell.removeFromTop (16));
            k.slider.setBounds (cell.reduced (4, 0));
        }
    };

    glitchPanel = bottom.removeFromLeft (44 + 104 + 2 * knobW);
    {
        auto r = glitchPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        auto col = r.removeFromLeft (96);
        rateLabel.setBounds (col.removeFromTop (16));
        rateBox.setBounds (col.removeFromTop (26));
        col.removeFromTop (10);
        syncButton.setBounds (col.removeFromTop (28));
        r.removeFromLeft (6);
        layoutKnobs (r, glitchKnobs);
    }
    bottom.removeFromLeft (10);

    spacePanel = bottom.removeFromLeft (44 + 104 + 4 * knobW);
    {
        auto r = spacePanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        auto col = r.removeFromLeft (96);
        delayLabel.setBounds (col.removeFromTop (16));
        delayBox.setBounds (col.removeFromTop (26));
        r.removeFromLeft (6);
        layoutKnobs (r, spaceKnobs);
    }
    bottom.removeFromLeft (10);

    masterPanel = bottom;
    {
        auto r = masterPanel.reduced (22, 0).withTrimmedTop (26).withTrimmedBottom (6);
        r = r.withSizeKeepingCentre (3 * knobW, r.getHeight());
        layoutKnobs (r, masterKnobs);
    }
}
