// PRISM LIVE : Prism en appli autonome (Windows), pour les DJ sets et le VJing.
//
// Même code que le VST3 : le processeur et l'interface sont ceux du plugin. Ce fichier
// n'est compilé que dans la cible Standalone (voir CMakeLists.txt) et remplace la fenêtre
// standalone de JUCE par la nôtre :
// - on écoute une entrée audio (sortie de la table DJ via la carte son) ; rien n'est renvoyé
//   vers les enceintes, et l'entrée n'est jamais coupée (pas de risque de larsen) ;
// - une barre LIVE en haut : entrée audio, vu-mètre, tempo de l'horloge interne ;
// - l'interface du plugin est mise à l'échelle pour tenir dans la fenêtre (écran de portable) ;
// - F11 : fenêtre de contrôle en plein écran. Les visuels sur le vidéoprojecteur passent
//   toujours par le bouton PLEIN ECRAN du plugin (choix de l'écran).
// - réglages, looks et périphériques audio sont sauvegardés tout seuls (toutes les 20 s
//   et à la fermeture) : un plantage en soirée ne fait pas tout perdre.

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include <ravie/ui/RavieLookAndFeel.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace prism::live
{
using namespace ravie::ui;

/** Réglages audio : entrée (1 ou 2 canaux), sortie facultative, MIDI (pads, contrôleurs). */
class AudioSettings : public juce::Component
{
public:
    explicit AudioSettings (juce::AudioDeviceManager& dm)
        : selector (dm, 1, 2, 0, 2, true, false, true, false)
    {
        help.setText ("Choisis la carte son qui recoit la sortie de la table (REC OUT / BOOTH / sortie master), "
                      "puis les canaux d'entree. La sortie peut rester sur <aucune> : PRISM n'envoie aucun son.",
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
        addAndMakeVisible (selector);
        setSize (560, 560);
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        help.setBounds (r.removeFromTop (48));
        selector.setBounds (r);
    }

private:
    juce::Label help;
    juce::AudioDeviceSelectorComponent selector;
};

/** Petit vu-mètre de l'entrée, avec « PAS DE SIGNAL » si rien n'arrive depuis 3 s. */
class InputMeter : public juce::Component
{
public:
    void update (float peak, double now)
    {
        level = juce::jmax (peak, level * 0.82f);
        if (peak > 0.003f) // environ -50 dB
            lastSignal = now;
        silent = now - lastSignal > 3.0;
        repaint();
    }
    bool isSilent() const noexcept { return silent; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::background);
        g.fillRoundedRectangle (r, 3.0f);
        if (silent)
        {
            g.setColour (juce::Colour (0xffff3b5c));
            g.setFont (monoFont (11.0f, true));
            g.drawText ("PAS DE SIGNAL", r, juce::Justification::centred);
        }
        else
        {
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            auto bar = r.reduced (3.0f).withWidth ((r.getWidth() - 6.0f) * frac);
            g.setColour (db > -1.0f ? juce::Colour (0xffff3b5c) : (db > -12.0f ? colours::accentBright : colours::accent));
            g.fillRoundedRectangle (bar, 2.0f);
        }
        g.setColour (colours::outlineStrong);
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    }

private:
    float level = 0.0f;
    double lastSignal = -100.0;
    bool silent = false;
};

/** Barre LIVE : entrée audio, vu-mètre, tempo. */
class LiveBar : public juce::Component, private juce::Timer
{
public:
    LiveBar (PrismAudioProcessor& p, juce::AudioDeviceManager& dm) : processor (p), deviceManager (dm)
    {
        for (auto* b : { &audioButton, &minusButton, &plusButton, &downbeatButton })
        {
            b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
            b->setColour (juce::TextButton::textColourOffId, colours::text);
            addAndMakeVisible (*b);
        }
        audioButton.setTooltip ("Carte son, canaux d'entree et appareils MIDI");
        audioButton.onClick = [this] { showAudioSettings(); };

        deviceLabel.setFont (monoFont (11.0f, true));
        deviceLabel.setColour (juce::Label::textColourId, colours::textDim);
        deviceLabel.setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (deviceLabel);
        addAndMakeVisible (meter);

        bpm.setSliderStyle (juce::Slider::LinearBar);
        bpm.setRange (40.0, 250.0, 0.1);
        bpm.setTextValueSuffix (" BPM");
        bpm.setNumDecimalPlacesToDisplay (1);
        bpm.setColour (juce::Slider::trackColourId, colours::accentDim);
        bpm.setColour (juce::Slider::textBoxTextColourId, colours::highlight);
        bpm.setColour (juce::Slider::textBoxOutlineColourId, colours::outlineStrong);
        bpm.setValue (processor.liveBpm.load(), juce::dontSendNotification);
        bpm.setTooltip ("Tempo du set (glisser, double-clic pour taper une valeur). Les changements de scene, d'image "
                        "et les mouvements calés sur le tempo le suivent.");
        bpm.onValueChange = [this] { processor.liveBpm.store (bpm.getValue()); };
        addAndMakeVisible (bpm);
        minusButton.onClick = [this] { bpm.setValue (bpm.getValue() - 1.0); };
        plusButton.onClick = [this] { bpm.setValue (bpm.getValue() + 1.0); };
        minusButton.setTooltip ("-1 BPM");
        plusButton.setTooltip ("+1 BPM");
        downbeatButton.setTooltip ("Recaler : clique sur le premier temps d'une mesure (le « 1 »)");
        downbeatButton.onClick = [this] { processor.liveDownbeat.store (true); };

        startTimerHz (30);
    }
    ~LiveBar() override { stopTimer(); }

    void showAudioSettings()
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new AudioSettings (deviceManager));
        o.dialogTitle = "PRISM LIVE - Entree audio";
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        g.setColour (colours::outline);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        if (! titleArea.isEmpty())
        {
            g.setColour (colours::highlight);
            g.setFont (monoFont (15.0f, true));
            g.drawText (brandName() + " PRISM", titleArea, juce::Justification::centredLeft);
            g.setColour (colours::accentBright);
            g.drawText ("LIVE", titleArea.withTrimmedLeft (titleArea.getWidth() - 48), juce::Justification::centredLeft);
        }

        // Les 4 temps de la mesure
        const double ppq = processor.livePpq.load();
        const int beat = (int) std::floor (std::fmod (ppq, 4.0));
        const float pulse = 1.0f - (float) (ppq - std::floor (ppq));
        for (int i = 0; i < 4; ++i)
        {
            auto dot = beatArea.toFloat().withWidth (beatArea.getWidth() / 4.0f).translated (i * beatArea.getWidth() / 4.0f, 0.0f)
                           .withSizeKeepingCentre (12.0f, 12.0f);
            g.setColour (colours::outlineStrong);
            g.fillEllipse (dot);
            if (i == beat)
            {
                g.setColour ((i == 0 ? colours::highlight : colours::accentBright).withAlpha (0.35f + 0.65f * pulse));
                g.fillEllipse (dot);
            }
        }
    }

    void resized() override
    {
        // De gauche à droite : titre, entrée audio, nom de la carte (prend la place qui reste),
        // vu-mètre, tempo, recalage, temps de la mesure
        auto r = getLocalBounds().reduced (10, 7);
        titleArea = r.removeFromLeft (r.getWidth() > 1000 ? 175 : 0);
        audioButton.setBounds (r.removeFromLeft (125));
        r.removeFromLeft (8);
        beatArea = r.removeFromRight (64);
        r.removeFromRight (8);
        downbeatButton.setBounds (r.removeFromRight (70));
        r.removeFromRight (8);
        plusButton.setBounds (r.removeFromRight (28));
        r.removeFromRight (3);
        bpm.setBounds (r.removeFromRight (120));
        r.removeFromRight (3);
        minusButton.setBounds (r.removeFromRight (28));
        r.removeFromRight (14);
        meter.setBounds (r.removeFromRight (120).reduced (0, 4));
        r.removeFromRight (8);
        deviceLabel.setBounds (r);
        deviceLabel.setVisible (r.getWidth() > 60);
    }

private:
    void timerCallback() override
    {
        meter.update (processor.inputPeak.exchange (0.0f), juce::Time::getMillisecondCounterHiRes() / 1000.0);
        if (! bpm.isMouseButtonDown() && std::abs (bpm.getValue() - processor.liveBpm.load()) > 0.001)
            bpm.setValue (processor.liveBpm.load(), juce::dontSendNotification);

        juce::String text = "AUCUNE ENTREE";
        if (auto* device = deviceManager.getCurrentAudioDevice())
        {
            const auto names = device->getInputChannelNames();
            const auto active = device->getActiveInputChannels();
            juce::StringArray used;
            for (int i = 0; i < names.size(); ++i)
                if (active[i])
                    used.add (names[i]);
            if (! used.isEmpty())
                text = device->getName() + "  /  " + used.joinIntoString (" + ");
        }
        if (text != deviceLabel.getText())
            deviceLabel.setText (text.toUpperCase(), juce::dontSendNotification);
        repaint (beatArea);
    }

    PrismAudioProcessor& processor;
    juce::AudioDeviceManager& deviceManager;
    juce::TextButton audioButton { "ENTREE AUDIO..." }, minusButton { "-" }, plusButton { "+" }, downbeatButton { "TEMPS 1" };
    juce::Label deviceLabel;
    InputMeter meter;
    juce::Slider bpm { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::Rectangle<int> titleArea, beatArea;
};

/** Contenu de la fenêtre : barre LIVE + interface du plugin mise à l'échelle. */
class LiveContent : public juce::Component, private juce::ComponentListener
{
public:
    LiveContent (PrismAudioProcessor& p, juce::AudioDeviceManager& dm)
        : bar (p, dm), editor (p.createEditorAndMakeActive())
    {
        addAndMakeVisible (bar);
        if (editor != nullptr)
        {
            editorSize = editor->getBounds();
            addAndMakeVisible (*editor);
            editor->addComponentListener (this);
        }
    }
    ~LiveContent() override
    {
        if (editor != nullptr)
            editor->removeComponentListener (this);
        if (editor != nullptr)
            if (auto* p = editor->getAudioProcessor())
                p->editorBeingDeleted (editor.get());
        editor.reset();
    }

    LiveBar& getBar() { return bar; }

    static constexpr int barHeight = 44;

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override
    {
        auto r = getLocalBounds();
        bar.setBounds (r.removeFromTop (barHeight));
        if (editor == nullptr || editorSize.isEmpty())
            return;
        // L'interface du plugin fait 1280 x 1012 : on la réduit (ou l'agrandit) pour qu'elle tienne
        const float scale = juce::jmin ((float) r.getWidth() / (float) editorSize.getWidth(),
                                        (float) r.getHeight() / (float) editorSize.getHeight());
        const float x = (float) r.getX() + ((float) r.getWidth() - editorSize.getWidth() * scale) * 0.5f;
        const float y = (float) r.getY() + ((float) r.getHeight() - editorSize.getHeight() * scale) * 0.5f;
        editor->setBounds (editorSize.withPosition (0, 0));
        editor->setTransform (juce::AffineTransform::scale (scale).translated (x, y));
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::F11Key)
        {
            if (auto* w = findParentComponentOfClass<juce::ResizableWindow>())
                w->setFullScreen (! w->isFullScreen());
            return true;
        }
        return false;
    }

    /** Taille naturelle : barre + interface en taille réelle. */
    juce::Rectangle<int> naturalSize() const { return { editorSize.getWidth(), editorSize.getHeight() + barHeight }; }

private:
    // Menu SIZE du plugin : l'interface change de taille, on la remet à l'échelle de la fenêtre
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized && editor != nullptr && editor->getWidth() > 0 && editor->getBounds().withZeroOrigin() != editorSize.withZeroOrigin())
        {
            editorSize = editor->getBounds().withZeroOrigin();
            resized();
        }
    }

    LiveBar bar;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::Rectangle<int> editorSize;
};

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (const juce::String& name, PrismAudioProcessor& p, juce::AudioDeviceManager& dm)
        : juce::DocumentWindow (name, juce::Colours::black, juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* content = new LiveContent (p, dm);
        const auto natural = content->naturalSize();
        setContentOwned (content, false);
        setResizable (true, false);
        setResizeLimits (640, 480, 10000, 10000);

        // Tient sur l'écran principal (portable 1080p avec la barre des tâches)
        auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                        ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt()
                        : juce::Rectangle<int> (0, 0, 1280, 800);
        area = area.reduced (20);
        const float scale = juce::jmin (1.0f, (float) area.getWidth() / natural.getWidth(), (float) area.getHeight() / natural.getHeight());
        centreWithSize (juce::roundToInt (natural.getWidth() * scale), juce::roundToInt (natural.getHeight() * scale));
        setVisible (true);
    }

    LiveContent* getContent() { return dynamic_cast<LiveContent*> (getContentComponent()); }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};

class PrismLiveApp : public juce::JUCEApplication, private juce::Timer
{
public:
    PrismLiveApp()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "RAVIE Prism Live";
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
       #if JUCE_LINUX || JUCE_BSD
        options.folderName = "~/.config/RAVIE";
       #else
        options.folderName = "RAVIE";
       #endif
        appProperties.setStorageParameters (options);
    }

    const juce::String getApplicationName() override { return "RAVIE Prism Live"; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return false; } // un seul PRISM écoute la carte son (et plus tard le boîtier DMX)
    void anotherInstanceStarted (const juce::String&) override
    {
        if (window != nullptr)
            window->toFront (true);
    }

    void initialise (const juce::String&) override
    {
        // Ouvre la carte son (réglages de la dernière fois) et tous les appareils MIDI branchés
        holder = std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(), false, juce::String(), nullptr,
                                                                 juce::Array<juce::StandalonePluginHolder::PluginInOuts>(), true);
        // On écoute l'entrée : jamais coupée (la sortie, elle, est silencieuse)
        holder->getMuteInputValue().setValue (false);
        holder->muteInput = false;

        auto* processor = dynamic_cast<PrismAudioProcessor*> (holder->processor.get());
        if (processor == nullptr)
        {
            quit();
            return;
        }
        window = std::make_unique<MainWindow> (getApplicationName(), *processor, holder->deviceManager);

        // Premier lancement, ou carte son débranchée : on ouvre directement le choix de l'entrée
        auto* device = holder->deviceManager.getCurrentAudioDevice();
        if (device == nullptr || device->getActiveInputChannels().isZero())
            juce::MessageManager::callAsync ([this] {
                if (window != nullptr)
                    if (auto* content = window->getContent())
                        content->getBar().showAudioSettings();
            });

        // Pas d'économiseur d'écran ni de mise en veille de l'écran pendant le set
        juce::Desktop::setScreenSaverEnabled (false);
        startTimer (20000);
    }

    void shutdown() override
    {
        stopTimer();
        juce::Desktop::setScreenSaverEnabled (true);
        save();
        window.reset();
        holder.reset(); // sauvegarde aussi les réglages audio
        appProperties.saveIfNeeded();
    }

    void systemRequestedQuit() override { quit(); }

private:
    void save()
    {
        if (holder == nullptr)
            return;
        holder->savePluginState();
        holder->saveAudioDeviceState();
        appProperties.saveIfNeeded();
    }
    void timerCallback() override { save(); }

    juce::ApplicationProperties appProperties;
    std::unique_ptr<juce::StandalonePluginHolder> holder;
    std::unique_ptr<MainWindow> window;
};
} // namespace prism::live

JUCE_CREATE_APPLICATION_DEFINE (prism::live::PrismLiveApp)
