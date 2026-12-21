// PRISM LIVE : Prism en appli autonome (Windows et Mac), pour les DJ sets et le VJing.
//
// Même code que le VST3 : le processeur et l'interface sont ceux du plugin. Ce fichier
// n'est compilé que dans la cible Standalone (voir CMakeLists.txt) et remplace la fenêtre
// standalone de JUCE par la nôtre :
// - on écoute une entrée audio (sortie de la table DJ via la carte son) ; rien n'est renvoyé
//   vers les enceintes, et l'entrée n'est jamais coupée (pas de risque de larsen) ;
// - une barre LIVE en haut : entrée audio, vu-mètre, et le tempo : à la main (BPM, TAP, pad MIDI),
//   détecté dans le son (AUTO), ou Ableton Link (rekordbox, Ableton, Traktor) ;
// - LUMIERES... : sortie DMX vers un boîtier Enttec DMX USB Pro (page Lumières, simulateur) ;
// - l'interface du plugin est mise à l'échelle pour tenir dans la fenêtre (écran de portable) ;
// - F11 (Mac : Cmd+Ctrl+F) : fenêtre de contrôle en plein écran. Les visuels sur le vidéoprojecteur passent
//   toujours par le bouton PLEIN ECRAN du plugin (choix de l'écran).
// - réglages, looks et périphériques audio sont sauvegardés tout seuls (toutes les 20 s
//   et à la fermeture) : un plantage en soirée ne fait pas tout perdre.

#include <deque>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include <ravie/ui/EditorShell.h>
#include <ravie/ui/RavieLookAndFeel.h>

#include "DmxOutput.h"
#include "LaunchpadS.h"
#include "LightsWindow.h"
#include "LinkClock.h"
#include "LiveStage.h"
#include "MacWindow.h"
#include "RemoteControl.h"
#include "SpoutOutput.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace prism::live
{
using namespace ravie::ui;

/** Onglets de la fenêtre RÉGLAGES. */
enum SettingsTab
{
    settingsSound,
    settingsMidi,
    settingsDrops,
    settingsSetlist,
    settingsPhone,
    settingsLights,
    settingsAbout,
    numSettingsTabs
};

/** Style RΛVIE pour toute l'appli (barre LIVE, fenêtres de réglage, boîtes de dialogue), pas seulement
    pour l'interface du plugin : une seule police, des boutons carrés, pas de gris-bleu de JUCE. */
class LiveLookAndFeel : public PrismLookAndFeel
{
public:
    // Fenêtres de l'appli : la taille choisie par setFont est gardée (titres, code de la télécommande...).
    // Seul un Label laissé à la police par défaut de JUCE prend la police RΛVIE 12.
    juce::Font getLabelFont (juce::Label& label) override
    {
        const auto f = label.getFont();
        if (std::abs (f.getHeight() - juce::Font (juce::FontOptions()).getHeight()) < 0.01f
            && f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
            return monoFont (12.0f);
        return f;
    }

    LiveLookAndFeel()
    {
        using namespace colours;
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, colours::text);
        setColour (juce::AlertWindow::outlineColourId, accent);
        setColour (juce::DocumentWindow::backgroundColourId, panel);
        setColour (juce::TooltipWindow::backgroundColourId, panelLight);
        setColour (juce::TooltipWindow::textColourId, colours::text);
        setColour (juce::TooltipWindow::outlineColourId, outlineStrong);
        setColour (juce::TextEditor::backgroundColourId, panelLight);
        setColour (juce::TextEditor::outlineColourId, outlineStrong);
        setColour (juce::TextEditor::focusedOutlineColourId, accent);
        setColour (juce::TextEditor::textColourId, colours::text);
        setColour (juce::ListBox::backgroundColourId, background);
        setColour (juce::ScrollBar::thumbColourId, outlineStrong);
        auto scheme = getCurrentColourScheme();
        scheme.setUIColour (ColourScheme::windowBackground, panel);
        scheme.setUIColour (ColourScheme::widgetBackground, panelLight);
        scheme.setUIColour (ColourScheme::menuBackground, panel);
        scheme.setUIColour (ColourScheme::outline, outlineStrong);
        scheme.setUIColour (ColourScheme::defaultText, colours::text);
        scheme.setUIColour (ColourScheme::defaultFill, accent);
        scheme.setUIColour (ColourScheme::highlightedText, highlight);
        scheme.setUIColour (ColourScheme::highlightedFill, accent);
        scheme.setUIColour (ColourScheme::menuText, colours::text);
        setColourScheme (scheme);
    }

    /** Boîte de dialogue : panneau sombre, liseré violet à gauche, sans la grande icône de JUCE. */
    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert, const juce::Rectangle<int>& textArea, juce::TextLayout& layout) override
    {
        using namespace colours;
        auto r = alert.getLocalBounds().toFloat();
        g.setColour (panel);
        g.fillRect (r);
        g.setColour (alert.getAlertType() == juce::MessageBoxIconType::WarningIcon ? juce::Colour (0xffffb020) : accent);
        g.fillRect (r.removeFromLeft (5.0f));
        g.setColour (outlineStrong);
        g.drawRect (alert.getLocalBounds().toFloat(), 1.0f);
        g.setColour (colours::text);
        layout.draw (g, juce::Rectangle<float> (28.0f, (float) textArea.getY(), (float) alert.getWidth() - 56.0f, (float) textArea.getHeight()));
    }
    int getAlertBoxWindowFlags() override { return juce::ComponentPeer::windowAppearsOnTaskbar | juce::ComponentPeer::windowHasDropShadow; }
};

/** Carte son débranchée pendant le set (faux contact, câble tiré).
    JUCE passe alors tout seul sur l'appareil par défaut (souvent le micro du PC) et n'en revient
    jamais, même quand la carte est rebranchée. Ici : on coupe l'appareil de secours (le micro fausserait
    le tempo et les drops), on affiche « CARTE SON PERDUE », et on rouvre la carte choisie dès qu'elle revient.
    La carte choisie est celle que JUCE garde comme « dernier choix » (createStateXml), donc aussi celle
    qui est sauvegardée : un débranchement ne change jamais la sauvegarde. */
class AudioDeviceGuard : private juce::Timer
{
public:
    AudioDeviceGuard (juce::AudioDeviceManager& dm, int ins, int outs) : deviceManager (dm), numIns (ins), numOuts (outs)
    {
        startTimer (1000);
    }
    ~AudioDeviceGuard() override
    {
        stopTimer();
        lostName().clear();
    }

    /** Nom de la carte choisie mais absente (vide si tout va bien). Fil de l'interface seulement. */
    static juce::String& lostName()
    {
        static juce::String name;
        return name;
    }

private:
    void timerCallback() override
    {
        const auto wanted = deviceManager.createStateXml();
        if (wanted == nullptr)
        {
            lostName().clear();
            return;
        }
        const auto typeName = wanted->getStringAttribute ("deviceType");
        auto input = wanted->getStringAttribute ("audioInputDeviceName");
        if (wanted->hasAttribute ("audioDeviceName"))
            input = wanted->getStringAttribute ("audioDeviceName");
        if (input.isEmpty())
        {
            lostName().clear(); // aucune entrée choisie : rien à surveiller
            return;
        }
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device != nullptr && deviceManager.getCurrentAudioDeviceType() == typeName
            && deviceManager.getAudioDeviceSetup().inputDeviceName == input)
        {
            lostName().clear();
            retryMs = 3000.0;
            return;
        }

        // La carte choisie ne tourne pas : plutôt rien que le micro du PC
        if (device != nullptr)
            deviceManager.closeAudioDevice();
        lostName() = input;

        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastTry < retryMs)
            return;
        lastTry = now;
        // Windows Audio, DirectSound et CoreAudio tiennent leur liste à jour tout seuls (Windows et macOS
        // préviennent JUCE) : on la lit, c'est instantané. ASIO et les autres ne préviennent pas : il faut
        // relancer une recherche, qui peut figer l'interface un instant ; on l'espace donc de plus en plus
        // (3 s, 6 s, 12 s, puis toutes les 20 s).
        const bool listKeptUpToDate = typeName.startsWith ("Windows Audio") || typeName == "DirectSound" || typeName == "CoreAudio";
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            if (type->getTypeName() != typeName)
                continue;
            if (! listKeptUpToDate)
            {
                type->scanForDevices();
                retryMs = juce::jmin (20000.0, retryMs * 2.0);
            }
            if (type->getDeviceNames (type->hasSeparateInputsAndOutputs()).contains (input))
            {
                deviceManager.initialise (numIns, numOuts, wanted.get(), false); // revenue : on la rouvre telle quelle
                retryMs = 3000.0;
            }
        }
    }

    juce::AudioDeviceManager& deviceManager;
    const int numIns, numOuts;
    double lastTry = -1.0e9, retryMs = 3000.0;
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

/** Carte son, en français : pilote, appareil d'entrée, paire d'entrées, et le vu-mètre pour vérifier.
    (La fenêtre de JUCE, en anglais, reste accessible derrière AVANCE.) */
class SoundCardPanel : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    SoundCardPanel (juce::AudioDeviceManager& dm, PrismAudioProcessor* p) : deviceManager (dm), processor (p)
    {
        for (auto* l : { &driverLabel, &inputLabel, &channelLabel })
        {
            l->setFont (monoFont (11.0f, true));
            l->setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (*l);
        }
        status.setFont (monoFont (11.0f));
        status.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (status);
        for (auto* b : { &driverBox, &inputBox, &channelBox })
            addAndMakeVisible (*b);
        driverBox.setTooltip ("Windows : Windows Audio convient presque toujours ; ASIO pour une carte son pro. Mac : CoreAudio.");
        inputBox.setTooltip ("La carte son qui reçoit la sortie de la table de mixage (REC OUT, BOOTH ou sortie master)."_fr);
        channelBox.setTooltip ("Les entrées où arrive le câble de la table (souvent 1 + 2)."_fr);
        driverBox.onChange = [this]
        {
            const auto name = driverBox.getText();
            if (name.isNotEmpty() && name != deviceManager.getCurrentAudioDeviceType())
                deviceManager.setCurrentAudioDeviceType (name, true);
            scan();
            refresh();
        };
        inputBox.onChange = [this] { chooseInput (inputBox.getText()); };
        channelBox.onChange = [this] { chooseChannels (channelBox.getSelectedId() - 1); };
        addAndMakeVisible (meter);
        deviceManager.addChangeListener (this);
        scan();
        refresh();
        if (processor != nullptr)
            startTimerHz (30);
    }
    ~SoundCardPanel() override
    {
        stopTimer();
        deviceManager.removeChangeListener (this);
    }

    /** Une entrée est ouverte et le son arrive. */
    bool hasSignal() const noexcept { return processor != nullptr && ! meter.isSilent(); }

    void resized() override
    {
        auto r = getLocalBounds();
        auto line = [&] (juce::Label& l, juce::Component& c)
        {
            auto row = r.removeFromTop (30);
            l.setBounds (row.removeFromLeft (150));
            c.setBounds (row.reduced (0, 2));
            r.removeFromTop (4);
        };
        driverLabel.setVisible (driverBox.getNumItems() > 1);
        driverBox.setVisible (driverBox.getNumItems() > 1);
        if (driverBox.isVisible())
            line (driverLabel, driverBox);
        line (inputLabel, inputBox);
        line (channelLabel, channelBox);
        r.removeFromTop (4);
        if (processor != nullptr)
        {
            auto row = r.removeFromTop (24);
            row.removeFromLeft (150);
            meter.setBounds (row);
            r.removeFromTop (6);
        }
        meter.setVisible (processor != nullptr);
        status.setBounds (r);
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override
    {
        // Le vu-mètre de la barre LIVE remet la crête à zéro : on lit sans l'effacer
        meter.update (processor->inputPeak.load(), juce::Time::getMillisecondCounterHiRes() / 1000.0);
    }

    void scan()
    {
        if (auto* type = deviceManager.getCurrentDeviceTypeObject())
            type->scanForDevices();
    }

    void refresh()
    {
        driverBox.clear (juce::dontSendNotification);
        int id = 1;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            driverBox.addItem (type->getTypeName(), id);
            if (type->getTypeName() == deviceManager.getCurrentAudioDeviceType())
                driverBox.setSelectedId (id, juce::dontSendNotification);
            ++id;
        }

        const auto setup = deviceManager.getAudioDeviceSetup();
        auto* type = deviceManager.getCurrentDeviceTypeObject();
        inputBox.clear (juce::dontSendNotification);
        if (type != nullptr)
        {
            const bool separate = type->hasSeparateInputsAndOutputs();
            const auto names = type->getDeviceNames (separate);
            const auto current = separate ? setup.inputDeviceName : setup.outputDeviceName;
            for (int i = 0; i < names.size(); ++i)
            {
                inputBox.addItem (names[i], i + 1);
                if (names[i] == current)
                    inputBox.setSelectedId (i + 1, juce::dontSendNotification);
            }
        }
        inputBox.setTextWhenNothingSelected (inputBox.getNumItems() == 0 ? "AUCUNE CARTE SON TROUVÉE"_fr : "CHOISIS LA CARTE SON...");

        channelBox.clear (juce::dontSendNotification);
        auto* device = deviceManager.getCurrentAudioDevice();
        juce::String text;
        bool ok = false;
        if (device != nullptr)
        {
            const auto names = device->getInputChannelNames();
            const auto active = device->getActiveInputChannels();
            for (int i = 0; i < names.size(); i += 2)
            {
                juce::String label = "ENTRÉE "_fr + juce::String (i + 1);
                if (i + 1 < names.size())
                    label = "ENTRÉES "_fr + juce::String (i + 1) + " + " + juce::String (i + 2);
                if (names[i].isNotEmpty() && ! names[i].containsOnly ("0123456789 "))
                    label << "  (" << names[i] << ")";
                channelBox.addItem (label, i / 2 + 1);
                if (active[i] || (i + 1 < names.size() && active[i + 1]))
                    if (channelBox.getSelectedId() == 0)
                        channelBox.setSelectedId (i / 2 + 1, juce::dontSendNotification);
            }
            ok = ! active.isZero();
            if (names.isEmpty())
                text = "Cette carte son n'a pas d'entrée : choisis celle qui reçoit la table de mixage."_fr;
            else if (! ok)
                text = "Aucune entrée ouverte : choisis les entrées où arrive le câble de la table."_fr;
            else
                text = "OK : " + device->getName() + ", " + juce::String (juce::roundToInt (device->getCurrentSampleRate())) + " Hz. "
                       "Lance un morceau : la barre doit bouger. PRISM n'envoie aucun son vers les enceintes.";
        }
        else if (AudioDeviceGuard::lostName().isNotEmpty())
            text = "Carte son débranchée : "_fr + AudioDeviceGuard::lostName() + ". Rebranche-la : PRISM la reprend tout seul. "
                   "Ou choisis-en une autre ci-dessus.";
        else
            text = error.isNotEmpty() ? "La carte son ne s'ouvre pas : " + error : juce::String ("Choisis la carte son qui reçoit la table de mixage."_fr);
        channelBox.setTextWhenNothingSelected (device == nullptr ? "-" : "CHOISIS LES ENTRÉES..."_fr);
        status.setText (text, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, ok ? colours::text : juce::Colour (0xffffb020));
        resized();
    }

    void chooseInput (const juce::String& name)
    {
        auto* type = deviceManager.getCurrentDeviceTypeObject();
        if (type == nullptr || name.isEmpty())
            return;
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.inputDeviceName = name;
        if (! type->hasSeparateInputsAndOutputs())
            setup.outputDeviceName = name; // ASIO : entrée et sortie sur le même appareil
        setup.useDefaultInputChannels = true;
        error = deviceManager.setAudioDeviceSetup (setup, true);
        refresh();
    }

    void chooseChannels (int pair)
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr || pair < 0)
            return;
        const int n = device->getInputChannelNames().size();
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange (pair * 2, juce::jmin (2, n - pair * 2), true);
        error = deviceManager.setAudioDeviceSetup (setup, true);
        refresh();
    }

    juce::AudioDeviceManager& deviceManager;
    PrismAudioProcessor* processor;
    juce::Label driverLabel { {}, "PILOTE" }, inputLabel { {}, "CARTE SON" }, channelLabel { {}, "ENTRÉES"_fr }, status;
    juce::ComboBox driverBox, inputBox, channelBox;
    InputMeter meter;
    juce::String error;
};

/** Ce que PRISM entend : niveau d'entrée, kicks reconnus par minute, tempo détecté, filet de sécurité ;
    et ENREGISTRER 30 S, pour envoyer un vrai extrait si la détection se trompe. */
class AnalysisCheckPanel : public juce::Component, private juce::Timer
{
public:
    explicit AnalysisCheckPanel (PrismAudioProcessor& p) : processor (p)
    {
        info.setFont (monoFont (11.0f));
        info.setJustificationType (juce::Justification::topLeft);
        info.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (info);
        record.setTooltip ("Enregistre 30 s de ce qui arrive dans PRISM (WAV, dans Documents > RAVIE Prism Live > Enregistrements). "
                           "Si les kicks sont mal reconnus, envoie ce fichier : il sert à régler la détection."_fr);
        record.onClick = [this]
        {
            if (processor.inputCaptureProgress() >= 0.0f && ! processor.inputCaptureFinished())
                processor.stopInputCapture();
            else if (processor.startInputCapture (30.0))
                saved = juce::File();
        };
        addAndMakeVisible (record);
        reveal.onClick = [this]
        {
            if (saved.existsAsFile())
                saved.revealToUser();
        };
        addChildComponent (reveal);
        calibrate.setTooltip ("Lance un morceau typique avec un kick régulier, puis clique : Prism écoute 10 s et règle SENS tout seul. "
                              "Il compte les kicks sur les temps et ceux à côté, pour chaque réglage, et garde le meilleur."_fr);
        calibrate.onClick = [this]
        {
            if (processor.startKickCalibration())
                calibrationShown = false;
        };
        addAndMakeVisible (calibrate);
        startTimerHz (4);
        timerCallback();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto buttons = r.removeFromBottom (28);
        record.setBounds (buttons.removeFromLeft (220));
        buttons.removeFromLeft (8);
        reveal.setBounds (buttons.removeFromLeft (200));
        r.removeFromBottom (6);
        calibrate.setBounds (r.removeFromBottom (28).removeFromLeft (220));
        r.removeFromBottom (6);
        info.setBounds (r);
    }

private:
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        // Kicks par minute sur les 15 dernières secondes
        const auto kicks = processor.features.kickCount.load();
        history.push_back ({ now, kicks });
        while (history.size() > 2 && now - history.front().first > 15.0)
            history.pop_front();
        const double span = now - history.front().first;
        const double perMinute = span > 2.0 ? (double) (kicks - history.front().second) * 60.0 / span : 0.0;
        peak = juce::jmax (processor.inputPeak.load(), peak * 0.7f);
        const float db = juce::Decibels::gainToDecibels (peak, -90.0f);
        const double bpm = processor.detectedBpm.load(), conf = processor.detectedConfidence.load();
        const bool fallback = processor.beatFallback.load();
        juce::String t;
        t << "ENTRÉE "_fr << (db <= -89.0f ? juce::String ("-") : juce::String (db, 0) + " dB")
          << "   KICKS " << juce::roundToInt (perMinute) << " / MIN"
          << "   TEMPO DÉTECTÉ "_fr << (bpm > 0.0 ? juce::String (bpm, 1) : juce::String ("-"))
          << (conf >= 0.12 ? " (SÛR)"_fr : " (INCERTAIN)") << "\n";
        if (db < -50.0f)
            t << "Pas de son : vérifie la carte son et les entrées ci-dessus."_fr;
        else if (fallback)
            t << "Aucun kick reconnu alors que la musique joue : les lumières battent sur le tempo (secours). "
                 "Enregistre 30 s et envoie le fichier."_fr;
        else if (db > -1.0f)
            t << "Entrée trop forte (saturée) : baisse le gain de la carte son."_fr;
        else
            t << "Kicks reconnus normalement. Le bouton SENS règle la sensibilité (50 % conseillé)."_fr;
        // CALIBRER : écoute, calcul, puis le résultat (gardé jusqu'au prochain essai)
        const int calib = processor.calibrationState();
        bool calibProblem = false;
        if (calib == PrismAudioProcessor::calibrationListening)
        {
            const float p = juce::jmax (0.0f, processor.inputCaptureProgress());
            calibrate.setButtonText ("ÉCOUTE... ("_fr + juce::String (juce::roundToInt (10.0f * (1.0f - p))) + " S)");
            calibrationText = "CALIBRER : laisse jouer un morceau avec un kick régulier."_fr;
        }
        else if (calib == PrismAudioProcessor::calibrationComputing)
        {
            calibrate.setButtonText ("CALCUL...");
        }
        else
        {
            calibrate.setButtonText ("CALIBRER (10 S)");
            if (calib == PrismAudioProcessor::calibrationDone && ! calibrationShown)
            {
                calibrationShown = true;
                const auto c = processor.lastCalibration();
                const auto sensText = juce::String (juce::roundToInt (100.0f * c.sensitivity)) + " %";
                switch (c.outcome)
                {
                    case prism::KickCalibration::calibrated:
                        calibrationText = "CALIBRER : SENS réglé à "_fr + sensText + " ("
                                          + juce::String (juce::jmin (c.onBeat, c.expected)) + " kicks sur " + juce::String (c.expected) + " temps"
                                          + (c.offBeat > 0 ? ", " + juce::String (c.offBeat) + " à côté" : juce::String())
                                          + ")."_fr;
                        break;
                    case prism::KickCalibration::noTempo:
                        calibrationText = "CALIBRER : le tempo n'est pas encore sûr. Attends « CALÉ » (ou règle le tempo à la main), "
                                          "puis recommence. SENS reste à "_fr + sensText + ".";
                        break;
                    case prism::KickCalibration::tooQuiet:
                        calibrationText = "CALIBRER : pas de son pendant l'écoute. SENS reste à "_fr + sensText + ".";
                        break;
                    case prism::KickCalibration::irregular:
                        calibrationText = "CALIBRER : pas un kick par temps sur ces 10 s (break, breakbeat ?). "
                                          "Recommence sur un passage plus régulier. SENS reste à "_fr + sensText + ".";
                        break;
                }
                calibrationOk = c.outcome == prism::KickCalibration::calibrated;
            }
        }
        calibProblem = calibrationText.isNotEmpty() && ! calibrationOk && calib == PrismAudioProcessor::calibrationDone;
        calibrate.setEnabled (calib != PrismAudioProcessor::calibrationListening && calib != PrismAudioProcessor::calibrationComputing
                              && processor.inputCaptureProgress() < 0.0f);
        if (calibrationText.isNotEmpty())
            t << "\n" << calibrationText;
        info.setText (t, juce::dontSendNotification);
        info.setColour (juce::Label::textColourId, fallback || db > -1.0f || calibProblem ? juce::Colour (0xffffb020) : colours::text);

        // Pendant CALIBRER, le tampon d'enregistrement est à lui : pas de WAV, bouton ENREGISTRER grisé
        const bool calibrating = calib == PrismAudioProcessor::calibrationListening || calib == PrismAudioProcessor::calibrationComputing;
        record.setEnabled (! calibrating);
        if (calibrating)
            return;
        const float progress = processor.inputCaptureProgress();
        if (processor.inputCaptureFinished())
        {
            saved = processor.saveInputCapture();
            reveal.setVisible (saved.existsAsFile());
            record.setButtonText (saved.existsAsFile() ? "ENREGISTRÉ : RECOMMENCER"_fr : "ÉCHEC : RECOMMENCER"_fr);
        }
        else if (progress >= 0.0f)
            record.setButtonText ("ARRÊTER ("_fr + juce::String (juce::roundToInt (30.0f * (1.0f - progress))) + " S)");
        else if (! saved.existsAsFile())
            record.setButtonText ("ENREGISTRER 30 S");
    }

    PrismAudioProcessor& processor;
    juce::Label info;
    juce::TextButton record { "ENREGISTRER 30 S" }, reveal { "OUVRIR LE DOSSIER" }, calibrate { "CALIBRER (10 S)" };
    juce::String calibrationText;
    bool calibrationShown = true, calibrationOk = true;
    std::deque<std::pair<double, uint32_t>> history;
    juce::File saved;
    float peak = 0.0f;
};

/** AVANCE IMAGE / AVANCE LUMIÈRES : rattrape le retard du son (carte son, reconnaissance du kick) et de
    l'image (carte graphique, vidéoprojecteur). Voir PrismAudioProcessor::runKickLead. */
class SyncPanel : public juce::Component
{
public:
    explicit SyncPanel (PrismAudioProcessor& p) : processor (p)
    {
        title.setText ("SYNCHRO : AVANCE SUR LE SON"_fr, juce::dontSendNotification);
        title.setFont (monoFont (11.0f, true));
        title.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (title);
        setup (image, imageLabel, "AVANCE IMAGE"_fr, processor.advanceImageMs);
        setup (lights, lightsLabel, "AVANCE LUMIÈRES"_fr, processor.advanceLightsMs);
        help.setText ("Si l'image ou les lumières tombent juste après le kick, monte l'avance par pas de 10 ms jusqu'à ce que "
                      "le flash tombe pile avec le son dans la salle (pour commencer : image 60 ms, lumières 30 ms). "
                      "L'avance ne joue que quand le kick tombe pile sur les temps depuis 4 temps ; dans un break, "
                      "un seul coup de trop au plus. 0 ms = comme avant."_fr,
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        title.setBounds (r.removeFromTop (20));
        for (auto [label, slider] : { std::pair<juce::Label*, juce::Slider*> { &imageLabel, &image }, { &lightsLabel, &lights } })
        {
            auto row = r.removeFromTop (28);
            label->setBounds (row.removeFromLeft (150));
            slider->setBounds (row.removeFromLeft (260).reduced (0, 2));
            r.removeFromTop (4);
        }
        help.setBounds (r);
    }

private:
    void setup (juce::Slider& sl, juce::Label& label, const juce::String& name, std::atomic<float>& target)
    {
        label.setText (name, juce::dontSendNotification);
        label.setFont (monoFont (11.0f, true));
        label.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (label);
        sl.setSliderStyle (juce::Slider::LinearBar);
        sl.setColour (juce::Slider::trackColourId, colours::accentDim);
        sl.setColour (juce::Slider::textBoxTextColourId, colours::highlight);
        sl.setColour (juce::Slider::textBoxOutlineColourId, colours::outlineStrong);
        sl.setRange (0.0, PrismAudioProcessor::maxAdvanceMs, 5.0);
        sl.setTextValueSuffix (" ms");
        sl.setValue (target.load(), juce::dontSendNotification);
        sl.setTooltip ("Montre les kicks réguliers et les temps en avance de ce temps-là (0 = dès qu'ils sont entendus)."_fr);
        sl.onValueChange = [&sl, &target] { target.store ((float) sl.getValue()); };
        addAndMakeVisible (sl);
    }

    PrismAudioProcessor& processor;
    juce::Label title, imageLabel, lightsLabel, help;
    juce::Slider image, lights;
};

/** Fenêtre « Entrée audio » : la carte son en français ; AVANCE ouvre les réglages complets de JUCE (en anglais). */
class AudioSettings : public juce::Component
{
public:
    AudioSettings (juce::AudioDeviceManager& dm, PrismAudioProcessor* p) : card (dm, p), selector (dm, 1, 2, 0, 2, true, false, true, false)
    {
        if (p != nullptr)
        {
            check = std::make_unique<AnalysisCheckPanel> (*p);
            addAndMakeVisible (*check);
            sync = std::make_unique<SyncPanel> (*p);
            addAndMakeVisible (*sync);
        }
        help.setText ("Choisis la carte son qui reçoit la sortie de la table (REC OUT / BOOTH / sortie master), "
                      "puis les entrées où arrive le câble. PRISM n'envoie aucun son."_fr,
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
        addAndMakeVisible (card);
        advanced.setClickingTogglesState (true);
        advanced.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        advanced.setColour (juce::TextButton::buttonOnColourId, colours::accent);
        advanced.setColour (juce::TextButton::textColourOffId, colours::text);
        advanced.setTooltip ("Fréquence d'échantillonnage, taille du tampon, sortie... (fenêtre de JUCE, en anglais)"_fr);
        advanced.onClick = [this]
        {
            selector.setVisible (advanced.getToggleState());
            setSize (580, (advanced.getToggleState() ? 760 : 330) + extraHeight());
        };
        addAndMakeVisible (advanced);
        addChildComponent (selector);
        setSize (580, 330 + extraHeight());
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        help.setBounds (r.removeFromTop (40));
        card.setBounds (r.removeFromTop (230));
        if (check != nullptr)
        {
            check->setBounds (r.removeFromTop (160 - 8));
            r.removeFromTop (8);
            sync->setBounds (r.removeFromTop (syncHeight - 8));
            r.removeFromTop (8);
        }
        advanced.setBounds (r.removeFromTop (26).removeFromLeft (260));
        r.removeFromTop (8);
        selector.setBounds (r);
    }

private:
    static constexpr int syncHeight = 150;
    int extraHeight() const noexcept { return check != nullptr ? 160 + syncHeight : 0; }

    juce::Label help;
    SoundCardPanel card;
    std::unique_ptr<AnalysisCheckPanel> check;
    std::unique_ptr<SyncPanel> sync;
    juce::TextButton advanced { "AVANCÉ (EN ANGLAIS)..."_fr };
    juce::AudioDeviceSelectorComponent selector;
};

/** Premier lancement : un assistant en français, étape par étape (carte son, tempo, écran, lumières). */
class FirstRunWizard : public juce::Component, private juce::Timer
{
public:
    FirstRunWizard (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, prism::lights::DmxOutput* d, LiveActions a,
                    std::function<void()> finished)
        : processor (p), deviceManager (dm), dmx (d), card (dm, &p), actions (std::move (a)), onFinished (std::move (finished))
    {
        title.setFont (monoFont (18.0f, true));
        title.setColour (juce::Label::textColourId, colours::highlight);
        body.setFont (monoFont (12.0f));
        body.setColour (juce::Label::textColourId, colours::text);
        body.setJustificationType (juce::Justification::topLeft);
        stepLabel.setFont (monoFont (11.0f, true));
        stepLabel.setColour (juce::Label::textColourId, colours::textDim);
        for (auto* l : { &title, &body, &stepLabel })
            addAndMakeVisible (*l);
        addChildComponent (card);
        for (auto* b : { &backButton, &nextButton, &manualButton, &autoButton, &linkButton, &lightsButton })
        {
            b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
            b->setColour (juce::TextButton::buttonOnColourId, colours::accent);
            b->setColour (juce::TextButton::textColourOffId, colours::text);
            b->setColour (juce::TextButton::textColourOnId, colours::highlight);
            b->setWantsKeyboardFocus (false);
            addChildComponent (*b);
        }
        nextButton.setColour (juce::TextButton::buttonColourId, colours::accent);
        backButton.onClick = [this] { show (step - 1); };
        nextButton.onClick = [this]
        {
            if (step == numSteps - 1)
                finish();
            else
                show (step + 1);
        };
        manualButton.onClick = [this] { processor.liveSource.store (PrismAudioProcessor::sourceManual); updateTempo(); };
        autoButton.onClick = [this] { processor.liveSource.store (PrismAudioProcessor::sourceAudio); updateTempo(); };
        linkButton.onClick = [this] { processor.liveSource.store (PrismAudioProcessor::sourceLink); updateTempo(); };
        lightsButton.onClick = [this] { if (actions.openLights) actions.openLights(); };
        setSize (640, 460);
        show (0);
        startTimerHz (4);
    }
    ~FirstRunWizard() override
    {
        stopTimer();
        if (! done && onFinished)
            onFinished(); // fermé par la croix : on ne le remontre pas au prochain lancement
    }

    static constexpr int numSteps = 6;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        // Points des étapes
        auto dots = getLocalBounds().reduced (20).removeFromTop (12).removeFromRight (numSteps * 18);
        for (int i = 0; i < numSteps; ++i)
        {
            g.setColour (i == step ? colours::accentBright : (i < step ? colours::accent : colours::outlineStrong));
            g.fillEllipse (dots.removeFromLeft (18).toFloat().withSizeKeepingCentre (9.0f, 9.0f));
        }
        if (step == numSteps - 1)
        {
            auto r = summaryArea;
            for (const auto& line : summary)
            {
                auto row = r.removeFromTop (30);
                const auto c = line.level == 0 ? juce::Colour (0xff3ce08a) : (line.level == 1 ? juce::Colour (0xffffb020) : juce::Colour (0xffff2d55));
                g.setColour (c);
                g.fillEllipse (row.removeFromLeft (20).toFloat().withSizeKeepingCentre (11.0f, 11.0f));
                row.removeFromLeft (6);
                g.setColour (colours::text);
                g.setFont (monoFont (11.5f, true));
                g.drawText (line.name, row.removeFromLeft (150), juce::Justification::centredLeft);
                g.setColour (line.level == 0 ? colours::highlight : c);
                g.setFont (monoFont (11.0f));
                g.drawFittedText (line.value, row, juce::Justification::centredLeft, 2, 0.7f);
            }
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        stepLabel.setBounds (r.removeFromTop (14));
        title.setBounds (r.removeFromTop (34));
        r.removeFromTop (4);
        auto bottom = r.removeFromBottom (32);
        backButton.setBounds (bottom.removeFromLeft (140));
        nextButton.setBounds (bottom.removeFromRight (200));
        r.removeFromBottom (12);
        if (step == 1)
        {
            body.setBounds (r.removeFromTop (60));
            card.setBounds (r);
        }
        else if (step == 2)
        {
            body.setBounds (r.removeFromTop (190));
            auto row = r.removeFromTop (40);
            const int w = (row.getWidth() - 20) / 3;
            manualButton.setBounds (row.removeFromLeft (w));
            row.removeFromLeft (10);
            autoButton.setBounds (row.removeFromLeft (w));
            row.removeFromLeft (10);
            linkButton.setBounds (row);
        }
        else if (step == 4)
        {
            body.setBounds (r.withTrimmedBottom (50));
            lightsButton.setBounds (r.removeFromBottom (36).removeFromLeft (220));
        }
        else if (step == numSteps - 1)
        {
            body.setBounds (r.removeFromBottom (44));
            summaryArea = r;
        }
        else
            body.setBounds (r);
    }

private:
    void show (int s)
    {
        step = juce::jlimit (0, numSteps - 1, s);
        static const juce::String titles[] = { "BIENVENUE DANS PRISM LIVE", "1. LE SON DE LA TABLE", "2. LE TEMPO", "3. LE VIDÉOPROJECTEUR"_fr,
                                        "4. LUMIÈRES ET CONTRÔLEUR"_fr, "C'EST PRÊT !"_fr };
        title.setText (titles[step], juce::dontSendNotification);
        stepLabel.setText (step == 0 ? juce::String ("PREMIER LANCEMENT") : "ÉTAPE "_fr + juce::String (step) + " SUR " + juce::String (numSteps - 2),
                           juce::dontSendNotification);
        if (step == numSteps - 1)
            stepLabel.setText ("TERMINÉ"_fr, juce::dontSendNotification);
        card.setVisible (step == 1);
        for (auto* b : { &manualButton, &autoButton, &linkButton })
            b->setVisible (step == 2);
        lightsButton.setVisible (step == 4);
        backButton.setVisible (step > 0);
        nextButton.setVisible (true);
        nextButton.setButtonText (step == 0 ? "COMMENCER" : (step == numSteps - 1 ? "C'EST PARTI !" : "SUIVANT"));
        updateText();
        resized();
        repaint();
    }

    void updateTempo()
    {
        const int src = processor.liveSource.load();
        manualButton.setToggleState (src == PrismAudioProcessor::sourceManual, juce::dontSendNotification);
        autoButton.setToggleState (src == PrismAudioProcessor::sourceAudio, juce::dontSendNotification);
        linkButton.setToggleState (src == PrismAudioProcessor::sourceLink, juce::dontSendNotification);
    }

    void updateText()
    {
        juce::String t;
        switch (step)
        {
            case 0:
                t = "PRISM écoute la musique de la table de mixage et fait danser l'image du vidéoprojecteur "
                    "(et les lumières, si tu as un boîtier DMX) en rythme.\n\n"
                    "En 4 étapes, on vérifie que tout est branché :\n"
                    "  1. le son de la table\n  2. le tempo\n  3. le vidéoprojecteur\n  4. les lumières et le contrôleur\n\n"
                    "Tu pourras tout changer plus tard (bouton VÉRIF de la barre du haut)."_fr;
                break;
            case 1:
                t = "Branche la sortie de la table (REC OUT, BOOTH ou master) sur l'entrée de la carte son. "
                    "Choisis-la ci-dessous, puis lance un morceau : la barre doit bouger."_fr;
                break;
            case 2:
            {
                updateTempo();
                const int src = processor.liveSource.load();
                t = "D'où vient le tempo (pour caler les images et les lumières sur les temps) ?\n\n"
                    "MANUEL : tu tapes le tempo sur TAP (ou la barre d'espace), ou tu le règles à la main.\n"
                    "AUTO : PRISM le trouve tout seul dans le son. Idéal avec des vinyles.\n"
                    "LINK : Ableton Link (rekordbox, Ableton, Traktor sur le même réseau) donne le tempo exact.\n\n"_fr;
                t << "CHOIX ACTUEL : " << (src == PrismAudioProcessor::sourceAudio ? "AUTO" : (src == PrismAudioProcessor::sourceLink ? "LINK" : "MANUEL"));
                break;
            }
            case 3:
            {
                const int screens = juce::Desktop::getInstance().getDisplays().displays.size();
                t = screens > 1 ? "Vidéoprojecteur détecté : "_fr + juce::String (screens) + " écrans.\n\n"_fr
                                : juce::String ("Un seul écran pour l'instant : branche le vidéoprojecteur (HDMI) et "
                                                "règle l'ordinateur en écran ÉTENDU (pas en duplication).\n\n"_fr);
                t << "Pour envoyer l'image : bouton PLEIN ÉCRAN de PRISM, puis choisis l'écran du projecteur. "
                     "Échap pour en sortir.\n\n"
                     "Le projecteur est de biais ou l'image déborde ? Touche M en plein écran : tu tires les 4 coins "
                     "pour la caler sur le mur."_fr;
                break;
            }
            case 4:
            {
                t = "LUMIÈRES : avec un boîtier Enttec DMX USB Pro, ouvre LUMIÈRES, choisis le port et ajoute tes projecteurs, "
                    "lyres, lasers et machine à fumée. Sans boîtier, un simulateur montre ce qu'elles feraient.\n\n"
                    "CONTRÔLEUR : "_fr;
                auto* lp = prism::live::LaunchpadS::instance();
                if (lp != nullptr && lp->isConnected())
                    t << lp->getDeviceName() << " branché : il est prêt, sans rien régler (rangées du haut = LOOKS)."_fr;
                else
                    t << "un Launchpad S se configure tout seul dès qu'il est branché. Un autre contrôleur : bouton MIDI... de la barre du haut, puis APPRENDRE."_fr;
                t << "\n\nTÉLÉPHONE : RÉGLAGES... > TÉLÉPHONE, puis scanne le QR code (même wifi)."_fr;
                break;
            }
            default:
            {
                // Résumé avec les mêmes pastilles que VÉRIF (dessinées dans paint), titre selon le résultat
                summary = runChecks (processor, &deviceManager, dmx);
                int problems = 0, toCheck = 0;
                for (auto& line : summary)
                {
                    if (line.level == 2)
                        ++problems;
                    else if (line.level == 1)
                        ++toCheck;
                }
                if (problems > 0)
                    title.setText ("PRESQUE PRÊT : "_fr + juce::String (problems) + (problems > 1 ? " PROBLÈMES"_fr : " PROBLÈME"_fr), juce::dontSendNotification);
                else if (toCheck > 0)
                    title.setText ("C'EST PRÊT ("_fr + juce::String (toCheck) + " POINT" + (toCheck > 1 ? "S" : "") + " À VOIR)"_fr, juce::dontSendNotification);
                else
                    title.setText ("C'EST PRÊT !"_fr, juce::dontSendNotification);
                t = problems > 0 ? "Le rouge empêche PRISM de suivre la musique : règle-le avant la soirée (bouton VÉRIF de la barre du haut). "
                                   "L'orange est facultatif."_fr
                                 : "L'orange est facultatif : tout fonctionne déjà. Tu retrouves cette liste avec le bouton VÉRIF."_fr;
                break;
            }
        }
        body.setText (t, juce::dontSendNotification);
    }

    void timerCallback() override
    {
        if (step == 2 || step == 3 || step == 4)
            updateText();
    }

    void finish()
    {
        done = true;
        if (onFinished)
            onFinished();
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>())
            w->exitModalState (0);
    }

    PrismAudioProcessor& processor;
    juce::AudioDeviceManager& deviceManager;
    prism::lights::DmxOutput* dmx;
    SoundCardPanel card;
    LiveActions actions;
    std::function<void()> onFinished;
    juce::Label title, body, stepLabel;
    std::vector<CheckLine> summary;
    juce::Rectangle<int> summaryArea;
    juce::TextButton backButton { "PRÉCÉDENT"_fr }, nextButton { "SUIVANT" }, manualButton { "MANUEL / TAP" }, autoButton { "AUTO (DANS LE SON)" },
        linkButton { "LINK" }, lightsButton { "OUVRIR LUMIÈRES..."_fr };
    int step = 0;
    bool done = false;
};

/** Pads MIDI : une ligne par action (TAP, LOOKS, STROBE, BLACKOUT...), avec apprentissage. */
class MidiMapPage : public juce::Component, private juce::Timer
{
public:
    static constexpr int rowH = 26;

    explicit MidiMapPage (PrismAudioProcessor& p) : processor (p)
    {
        help.setText ("Clique APPRENDRE puis appuie sur un pad (note) ou un bouton (CC) du contrôleur. "
                      "X : oublier. STROBE agit tant que le pad est tenu (limité par FLASH SAFE). "
                      "Un look vide est ignoré."_fr,
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (help);

        notesButton.setClickingTogglesState (true);
        notesButton.setToggleState (processor.midiNotesScenes.load(), juce::dontSendNotification);
        notesButton.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        notesButton.setColour (juce::TextButton::buttonOnColourId, colours::accent);
        notesButton.setColour (juce::TextButton::textColourOffId, colours::text);
        notesButton.setColour (juce::TextButton::textColourOnId, colours::highlight);
        notesButton.setWantsKeyboardFocus (false);
        notesButton.setTooltip ("Allume : une note non apprise choisit la scène (C a G, A = RÉTRO, A# = TEXT, B = FRACTAL, G# = retour). "
                                "Laisse éteint avec un contrôleur DJ : ses boutons envoient aussi des notes."_fr);
        notesButton.onClick = [this] { processor.midiNotesScenes.store (notesButton.getToggleState()); };
        addAndMakeVisible (notesButton);

        // Mode Launchpad S : le Launchpad devient la console de Prism, sans rien apprendre
        launchpadButton.setClickingTogglesState (true);
        launchpadButton.setColour (juce::TextButton::buttonColourId, colours::panelLight);
        launchpadButton.setColour (juce::TextButton::buttonOnColourId, colours::accent);
        launchpadButton.setColour (juce::TextButton::textColourOffId, colours::text);
        launchpadButton.setColour (juce::TextButton::textColourOnId, colours::highlight);
        launchpadButton.setWantsKeyboardFocus (false);
        launchpadButton.setTooltip ("Novation Launchpad S (ou Launchpad / Mini 1re et 2e génération) : rangées 1-2 LOOKS 1 a 16, rangée 3 OFF / "
                                    "look précédent / suivant / LYRES SUR LA BOULE (tenu) / LASER coupé / setlist, rangées 4-5 SCÈNES, 6 PALETTES + TEXTE, "
                                    "7 TRANSITIONS + CALQUE (+ témoin FLASH SAFE), 8 BLACKOUT, STROBE, FUMÉE, DROP, TAP, TEMPS 1, FLASH GAUCHE, FLASH DROITE. Ronds du haut : les temps et "
                                    "DROP PRÊT. Ronds de droite : INTENSITY. Éteint : le Launchpad redevient un contrôleur ordinaire (APPRENDRE)."_fr);
        launchpadButton.onClick = [this]
        {
            if (auto* lp = LaunchpadS::instance())
                lp->setEnabled (launchpadButton.getToggleState());
            timerCallback();
        };
        addAndMakeVisible (launchpadButton);

        // Ordre d'affichage : TAP, les 16 looks, puis le reste (l'ordre de la sauvegarde, lui, ne change jamais)
        order.add (-1);
        for (int look = 1; look <= PrismAudioProcessor::numLooks; ++look)
            order.add (PrismAudioProcessor::actionForLook (look));
        for (int a = 0; a < PrismAudioProcessor::numMidiActions; ++a)
            if (PrismAudioProcessor::lookForAction (a) == 0)
                order.add (a);
        for (int i = 0; i < order.size(); ++i)
        {
            auto* row = rows.add (new Row());
            const int action = order[i]; // -1 = TAP
            row->name.setText (action < 0 ? juce::String ("TAP (TEMPO)") : PrismAudioProcessor::midiActionName (action), juce::dontSendNotification);
            for (auto* l : { &row->name, &row->code })
            {
                l->setFont (monoFont (12.0f, true));
                l->setColour (juce::Label::textColourId, colours::text);
                addAndMakeVisible (*l);
            }
            for (auto* b : { &row->learn, &row->clear })
            {
                b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
                b->setColour (juce::TextButton::buttonOnColourId, colours::accent);
                b->setColour (juce::TextButton::textColourOffId, colours::text);
                b->setColour (juce::TextButton::textColourOnId, colours::highlight);
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            row->learn.onClick = [this, action]
            {
                const bool wasLearning = action < 0 ? processor.learnTapMidi.load() : processor.learnMidiAction.load() == action;
                processor.learnTapMidi.store (false);
                processor.learnMidiAction.store (-1);
                if (! wasLearning)
                {
                    if (action < 0)
                        processor.learnTapMidi.store (true);
                    else
                        processor.learnMidiAction.store (action);
                }
                timerCallback();
            };
            row->clear.onClick = [this, action]
            {
                if (action < 0)
                    processor.tapMidi.store (0);
                else
                    processor.midiActions[(size_t) action].store (0);
                timerCallback();
            };
        }
        setSize (880, 64 + (juce::jmax (1 + PrismAudioProcessor::numLooks, (rows.size() + 1) / 2) + 1) * rowH);
        seenCount = processor.midiActionCount.load();
        startTimerHz (15);
        timerCallback();
    }
    ~MidiMapPage() override
    {
        stopTimer();
        processor.learnTapMidi.store (false);
        processor.learnMidiAction.store (-1);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        if (flashRow >= 0 && flashRow < rows.size())
        {
            g.setColour (colours::accent.withAlpha (0.35f));
            g.fillRect (rows[flashRow]->name.getBounds().getUnion (rows[flashRow]->code.getBounds()).expanded (4, 1));
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        help.setBounds (r.removeFromTop (44));
        {
            auto line = r.removeFromTop (rowH).reduced (0, 2);
            notesButton.setBounds (line.removeFromLeft (r.getWidth() / 2 - 10));
            line.removeFromLeft (20);
            launchpadButton.setBounds (line);
        }
        // Deux colonnes : TAP et les looks à gauche, les autres actions à droite
        const int perColumn = juce::jmax (1 + PrismAudioProcessor::numLooks, (rows.size() + 1) / 2);
        auto left = r.removeFromLeft (r.getWidth() / 2 - 10);
        r.removeFromLeft (20);
        auto right = r;
        for (int i = 0; i < rows.size(); ++i)
        {
            auto* row = rows[i];
            auto line = (i < perColumn ? left : right).removeFromTop (rowH).reduced (0, 2);
            row->clear.setBounds (line.removeFromRight (28));
            line.removeFromRight (4);
            row->learn.setBounds (line.removeFromRight (100));
            line.removeFromRight (6);
            row->name.setBounds (line.removeFromLeft (170));
            row->code.setBounds (line);
        }
    }

private:
    struct Row
    {
        juce::Label name, code;
        juce::TextButton learn { "APPRENDRE" }, clear { "X" };
    };
    juce::TextButton launchpadButton;

    void timerCallback() override
    {
        {
            auto* lp = LaunchpadS::instance();
            const bool on = lp != nullptr && lp->isEnabled();
            launchpadButton.setToggleState (on, juce::dontSendNotification);
            launchpadButton.setEnabled (lp != nullptr);
            const auto text = ! on ? juce::String ("MODE LAUNCHPAD : ÉTEINT"_fr)
                                   : (lp->isConnected() ? "MODE LAUNCHPAD : " + lp->getDeviceName().toUpperCase() + " PRÊT"_fr
                                                        : juce::String ("MODE LAUNCHPAD : EN ATTENTE (BRANCHE-LE)"));
            if (launchpadButton.getButtonText() != text)
                launchpadButton.setButtonText (text);
        }
        for (int i = 0; i < rows.size(); ++i)
        {
            auto* row = rows[i];
            const int action = order[i];
            const bool learning = action < 0 ? processor.learnTapMidi.load() : processor.learnMidiAction.load() == action;
            const int code = action < 0 ? processor.tapMidi.load() : processor.midiActions[(size_t) action].load();
            const auto text = learning ? juce::String ("FRAPPE UN PAD...") : (code == 0 ? juce::String ("-") : PrismAudioProcessor::midiCodeName (code));
            if (row->code.getText() != text)
                row->code.setText (text, juce::dontSendNotification);
            row->code.setColour (juce::Label::textColourId, learning ? colours::highlight : (code == 0 ? colours::textDim : colours::accentBright));
            row->learn.setToggleState (learning, juce::dontSendNotification);
            row->clear.setEnabled (code != 0);
        }
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (const int count = processor.midiActionCount.load(); count != seenCount)
        {
            seenCount = count;
            flashUntil = now + 0.4;
            flashRow = order.indexOf (processor.lastMidiAction.load());
            repaint();
        }
        else if (flashRow >= 0 && now > flashUntil)
        {
            flashRow = -1;
            repaint();
        }
    }

    PrismAudioProcessor& processor;
    juce::Label help;
    juce::TextButton notesButton { "NOTES NON APPRISES = SCÈNES"_fr };
    juce::OwnedArray<Row> rows;
    juce::Array<int> order; // action de chaque ligne (-1 = TAP)
    int seenCount = -1, flashRow = -1;
    double flashUntil = 0.0;
};

/** Drop cues : break repéré, puis au retour du kick, look du drop, éclair et rafale des lumières. */
class DropPage : public juce::Component, private juce::Timer
{
public:
    explicit DropPage (PrismAudioProcessor& p) : processor (p)
    {
        help.setText ("Un break : plus de kick pendant quelques mesures, mais de la musique. Au retour du kick (le drop), "
                      "Prism lance le look du drop pendant quelques mesures puis revient au look d'avant, "
                      "avec un éclair et une rafale des lumières (FLASH SAFE respecté)."_fr,
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);

        for (auto* b : { &enabledButton, &flashButton, &realignButton, &dropNowButton })
        {
            b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
            b->setColour (juce::TextButton::buttonOnColourId, colours::accent);
            b->setColour (juce::TextButton::textColourOffId, colours::text);
            b->setColour (juce::TextButton::textColourOnId, colours::highlight);
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        for (auto* b : { &enabledButton, &flashButton, &realignButton })
            b->setClickingTogglesState (true);
        enabledButton.setToggleState (processor.dropEnabled.load(), juce::dontSendNotification);
        flashButton.setToggleState (processor.dropFlash.load(), juce::dontSendNotification);
        realignButton.setToggleState (processor.dropRealign.load(), juce::dontSendNotification);
        enabledButton.onClick = [this] { processor.dropEnabled.store (enabledButton.getToggleState()); };
        flashButton.onClick = [this] { processor.dropFlash.store (flashButton.getToggleState()); };
        realignButton.onClick = [this] { processor.dropRealign.store (realignButton.getToggleState()); };
        enabledButton.setTooltip ("Détecter les drops tout seul (sinon : seulement le bouton ou le pad MIDI DROP)"_fr);
        flashButton.setTooltip ("Éclair des visuels et rafale STROBE DROP des lumières pendant une mesure"_fr);
        realignButton.setTooltip ("Le drop tombe sur un « 1 » : on recale les mesures dessus (pas en LINK, qui donne déjà les mesures)"_fr);
        dropNowButton.setTooltip ("Lancer le drop maintenant (aussi au pad MIDI : DROP (À LA MAIN))"_fr);
        dropNowButton.onClick = [this] { processor.triggerDrop(); };

        breakBox.addItemList ({ "1 MESURE", "2 MESURES", "4 MESURES", "8 MESURES" }, 1);
        breakBox.setSelectedId (indexOf (breakChoices, processor.dropBreakBars.load()) + 1, juce::dontSendNotification);
        breakBox.onChange = [this] { processor.dropBreakBars.store (breakChoices[(size_t) breakBox.getSelectedId() - 1]); };
        breakBox.setTooltip ("Combien de temps sans kick avant d'attendre un drop (un simple trou de 1 temps ne compte pas)");
        lookBox.addItem ("GARDER LE LOOK", 1);
        for (int i = 1; i <= PrismAudioProcessor::numLooks; ++i)
            lookBox.addItem ("LOOK " + juce::String (i) + (processor.hasLook (i) ? "" : "  (VIDE)"), i + 1);
        lookBox.setSelectedId (processor.dropLook.load() + 1, juce::dontSendNotification);
        lookBox.onChange = [this] { processor.dropLook.store (lookBox.getSelectedId() - 1); };
        lookBox.setTooltip ("Le look a lancer sur le drop (mémorise-le d'abord dans LOOKS : un look vide est ignoré)"_fr);
        barsBox.addItemList ({ "4 MESURES", "8 MESURES", "16 MESURES", "32 MESURES" }, 1);
        barsBox.setSelectedId (indexOf (barsChoices, processor.dropBars.load()) + 1, juce::dontSendNotification);
        barsBox.onChange = [this] { processor.dropBars.store (barsChoices[(size_t) barsBox.getSelectedId() - 1]); };
        barsBox.setTooltip ("Durée du look du drop, puis retour au look d'avant (sauf si tu en as choisi un autre entre-temps)"_fr);
        for (auto* c : { &breakBox, &lookBox, &barsBox })
        {
            c->setWantsKeyboardFocus (false);
            addAndMakeVisible (*c);
        }
        for (auto* l : { &breakLabel, &lookLabel, &barsLabel, &stateLabel })
        {
            l->setFont (monoFont (11.0f, true));
            l->setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (*l);
        }
        breakLabel.setText ("BREAK", juce::dontSendNotification);
        lookLabel.setText ("LOOK DU DROP", juce::dontSendNotification);
        barsLabel.setText ("PENDANT", juce::dontSendNotification);
        stateLabel.setFont (monoFont (13.0f, true));
        stateLabel.setJustificationType (juce::Justification::centred);

        seenDrops = processor.dropCount.load();
        setSize (480, 292);
        startTimerHz (15);
        timerCallback();
    }
    ~DropPage() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        g.setColour (colours::outline);
        g.drawRect (stateLabel.getBounds());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        help.setBounds (r.removeFromTop (58));
        r.removeFromTop (6);
        auto line = [&r] { auto l = r.removeFromTop (28); r.removeFromTop (6); return l; };
        auto l1 = line();
        enabledButton.setBounds (l1.removeFromLeft (l1.getWidth() / 2 - 3));
        l1.removeFromLeft (6);
        dropNowButton.setBounds (l1);
        auto l2 = line();
        breakLabel.setBounds (l2.removeFromLeft (120));
        breakBox.setBounds (l2);
        auto l3 = line();
        lookLabel.setBounds (l3.removeFromLeft (120));
        lookBox.setBounds (l3);
        auto l4 = line();
        barsLabel.setBounds (l4.removeFromLeft (120));
        barsBox.setBounds (l4);
        auto l5 = line();
        flashButton.setBounds (l5.removeFromLeft (l5.getWidth() / 2 - 3));
        l5.removeFromLeft (6);
        realignButton.setBounds (l5);
        r.removeFromTop (4);
        stateLabel.setBounds (r.removeFromTop (32));
    }

private:
    static constexpr std::array<int, 4> breakChoices { 1, 2, 4, 8 }, barsChoices { 4, 8, 16, 32 };
    static int indexOf (const std::array<int, 4>& a, int v)
    {
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] == v)
                return (int) i;
        return 1;
    }

    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (const int d = processor.dropCount.load(); d != seenDrops)
        {
            seenDrops = d;
            dropShownUntil = now + 2.0;
        }
        juce::String text;
        auto colour = colours::textDim;
        if (now < dropShownUntil)
        {
            text = "DROP !";
            colour = colours::highlight;
        }
        else if (! processor.dropEnabled.load())
            text = "DÉTECTION COUPEE (BOUTON / PAD SEULEMENT)"_fr;
        else
            switch ((prism::DropDetector::State) processor.dropState.load())
            {
                case prism::DropDetector::State::armed:
                    text = "BREAK : LE PROCHAIN KICK EST LE DROP";
                    colour = colours::accentBright;
                    break;
                case prism::DropDetector::State::waiting: text = "PLUS DE KICK..."; break;
                case prism::DropDetector::State::playing: text = "À L'ÉCOUTE"_fr; break;
            }
        if (text != stateLabel.getText())
            stateLabel.setText (text, juce::dontSendNotification);
        stateLabel.setColour (juce::Label::textColourId, colour);
        stateLabel.setColour (juce::Label::backgroundColourId, now < dropShownUntil ? colours::accent : juce::Colours::transparentBlack);
    }

    PrismAudioProcessor& processor;
    juce::Label help, breakLabel, lookLabel, barsLabel, stateLabel;
    juce::TextButton enabledButton { "DÉTECTION AUTO"_fr }, flashButton { "ÉCLAIR + RAFALE"_fr }, realignButton { "DROP = TEMPS 1" },
        dropNowButton { "DROP MAINTENANT" };
    juce::ComboBox breakBox, lookBox, barsBox;
    int seenDrops = 0;
    double dropShownUntil = 0.0;
};

/** À propos : version, d'où viennent les morceaux de l'appli, où sont les fichiers. */
/** Disposition de l'interface (RÉGLAGES > AFFICHAGE, sauvegardée sous « uiLayout »).
    AUTO : PAYSAGE quand l'écran est assez large pour que tout soit nettement plus grand. */
enum class UiLayout { automatic = 0, wide = 1, classic = 2 };
static UiLayout uiLayout = UiLayout::automatic;
static std::function<void()> uiLayoutChanged; // la fenêtre principale se remet en page

class AboutPage : public juce::Component
{
public:
    explicit AboutPage (PrismAudioProcessor& p) : processor (p)
    {
        text.setText (versionText() + "\n\n"
                      "Prism Live écoute la table de mixage et fait danser le vidéoprojecteur et les lumières en rythme.\n\n"
                      "Construit avec :\n"
                      "  JUCE (interface, audio, OpenGL)\n"
                      "  Ableton Link (tempo partagé) - licence GPL v2 ou plus\n"
                      "  Spout (sortie vidéo vers OBS, Resolume...) - licence BSD\n"
                      "  QR Code generator (Nayuki) - licence MIT\n"
                      "  Police JetBrains Mono - licence SIL Open Font\n\n"
                      "Réglages, looks et lumières sont sauvegardés toutes les 20 s dans le dossier ci-dessous. "
                      "Pour un autre ordinateur, utilise plutôt SAUVEGARDER LE SHOW (la carte son n'y est pas) :\n"_fr
                      + settingsFolder().getFullPathName(),
                      juce::dontSendNotification);
        text.setFont (monoFont (13.0f));
        text.setColour (juce::Label::textColourId, colours::text);
        text.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (text);
        folderButton.onClick = [] { settingsFolder().revealToUser(); };
        addAndMakeVisible (folderButton);

        // Fichier de show : tout le travail de préparation dans un seul fichier, à garder ou à envoyer
        showLabel.setText ("FICHIER DE SHOW", juce::dontSendNotification);
        showLabel.setFont (monoFont (13.0f, true));
        showLabel.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (showLabel);
        showStatus.setText ("Looks, setlist, pads MIDI, drops, lumières, figures et chorés laser dans un seul fichier "
                            "(pas la carte son). Pour garder une copie avant une soirée, ou pour tout envoyer sur un autre ordinateur."_fr,
                            juce::dontSendNotification);
        showStatus.setFont (monoFont (12.0f));
        showStatus.setColour (juce::Label::textColourId, colours::textDim);
        showStatus.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (showStatus);
        saveShowButton.onClick = [this] { saveShow(); };
        loadShowButton.onClick = [this] { chooseShow(); };
        addAndMakeVisible (saveShowButton);
        addAndMakeVisible (loadShowButton);

        layoutLabel.setText ("DISPOSITION DE L'INTERFACE"_fr, juce::dontSendNotification);
        layoutLabel.setFont (monoFont (13.0f, true));
        layoutLabel.setColour (juce::Label::textColourId, colours::textDim);
        addAndMakeVisible (layoutLabel);
        layoutHelp.setText ("AUTO : PAYSAGE sur un écran large (portable), où tout est plus grand. "
                            "PAYSAGE : 3 rangées larges. CLASSIQUE : comme le plug-in dans Ableton."_fr,
                            juce::dontSendNotification);
        layoutHelp.setFont (monoFont (12.0f));
        layoutHelp.setColour (juce::Label::textColourId, colours::textDim);
        layoutHelp.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (layoutHelp);
        for (int i = 0; i < 3; ++i)
        {
            auto& b = layoutButtons[(size_t) i];
            b.setClickingTogglesState (false);
            b.onClick = [this, i]
            {
                uiLayout = (UiLayout) i;
                refreshLayoutButtons();
                if (uiLayoutChanged)
                    uiLayoutChanged();
            };
            addAndMakeVisible (b);
        }
        refreshLayoutButtons();
        setSize (760, 600);
    }

    void refreshLayoutButtons()
    {
        for (int i = 0; i < 3; ++i)
            layoutButtons[(size_t) i].setColour (juce::TextButton::buttonColourId,
                                                 i == (int) uiLayout ? colours::accent : colours::panelLight);
    }

    /** « Version du 8 décembre 2026 (abc1234) » : la date du dernier changement fusionné, qui avance à chaque
        fusion, et le numéro du commit pour savoir exactement quelle version tourne. */
    static juce::String versionText()
    {
       #if defined (RAVIE_GIT_DATE) && defined (RAVIE_GIT_HASH)
        const auto parts = juce::StringArray::fromTokens (RAVIE_GIT_DATE, "-", "");
        static const char* const months[] = { "JANVIER", "FÉVRIER", "MARS", "AVRIL", "MAI", "JUIN", "JUILLET",
                                               "AOÛT", "SEPTEMBRE", "OCTOBRE", "NOVEMBRE", "DÉCEMBRE" };
        if (parts.size() == 3)
        {
            const int m = juce::jlimit (1, 12, parts[1].getIntValue());
            return "VERSION DU "_fr + juce::String (parts[2].getIntValue()) + " "
                   + juce::String (juce::CharPointer_UTF8 (months[m - 1])) + " " + parts[0]
                   + "  (" RAVIE_GIT_HASH ", " JucePlugin_VersionString ")";
        }
       #endif
        return "VERSION " JucePlugin_VersionString "  (compilée le " __DATE__ ")"_fr;
    }

    static juce::File settingsFolder()
    {
       #if JUCE_MAC
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/RAVIE");
       #elif JUCE_WINDOWS
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("RAVIE");
       #else
        return juce::File ("~/.config/RAVIE");
       #endif
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        g.setColour (colours::highlight);
        g.setFont (monoFont (24.0f, true));
        g.drawText (brandName() + " PRISM", 20, 16, 400, 34, juce::Justification::centredLeft);
        g.setColour (colours::accentBright);
        g.drawText ("LIVE", 20 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (monoFont (24.0f, true), brandName() + " PRISM ")), 16, 100, 34,
                    juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        r.removeFromTop (50);
        layoutLabel.setBounds (r.removeFromTop (20));
        {
            auto row = r.removeFromTop (34);
            for (auto& b : layoutButtons)
            {
                b.setBounds (row.removeFromLeft (150));
                row.removeFromLeft (8);
            }
        }
        r.removeFromTop (4);
        layoutHelp.setBounds (r.removeFromTop (36));
        r.removeFromTop (14);
        showLabel.setBounds (r.removeFromTop (20));
        {
            auto row = r.removeFromTop (34);
            saveShowButton.setBounds (row.removeFromLeft (260));
            row.removeFromLeft (8);
            loadShowButton.setBounds (row.removeFromLeft (260));
        }
        r.removeFromTop (4);
        showStatus.setBounds (r.removeFromTop (36));
        r.removeFromTop (14);
        folderButton.setBounds (r.removeFromBottom (30).removeFromLeft (300));
        r.removeFromBottom (10);
        text.setBounds (r);
    }

private:
    static juce::File showsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE Prism Live").getChildFile ("Shows");
    }
    static juce::String stamp() { return juce::Time::getCurrentTime().formatted ("%Y-%m-%d %Hh%M"); }

    void setStatus (const juce::String& message, bool problem)
    {
        showStatus.setText (message, juce::dontSendNotification);
        showStatus.setColour (juce::Label::textColourId, problem ? juce::Colour (0xffffb020) : colours::accentBright);
    }

    void saveShow()
    {
        showsFolder().createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Sauvegarder le show", showsFolder().getChildFile ("Show " + stamp() + ".prismshow"), "*.prismshow");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe = juce::Component::SafePointer<AboutPage> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || fc.getResult() == juce::File())
                                      return;
                                  const auto file = fc.getResult().withFileExtension ("prismshow");
                                  if (safe->processor.saveShowFile (file, versionText()))
                                      safe->setStatus ("Show sauvegardé : "_fr + file.getFullPathName(), false);
                                  else
                                      safe->setStatus ("Impossible d'écrire "_fr + file.getFullPathName() + " (dossier protégé ?)"_fr, true);
                              });
    }

    void chooseShow()
    {
        showsFolder().createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Charger un show", showsFolder(), "*.prismshow");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<AboutPage> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe != nullptr && fc.getResult().existsAsFile())
                                      safe->confirmLoad (fc.getResult());
                              });
    }

    /** Charger remplace tout : on demande, et le show en cours est d'abord sauvegardé à côté. */
    void confirmLoad (const juce::File& file)
    {
        auto options = juce::MessageBoxOptions()
                           .withIconType (juce::MessageBoxIconType::QuestionIcon)
                           .withTitle ("Charger « "_fr + file.getFileNameWithoutExtension() + " » ?"_fr)
                           .withMessage ("Tes looks, ta setlist, tes pads MIDI, tes lumières et tes figures / chorés laser actuels "
                                         "seront remplacés. Une copie de ce que tu as maintenant est d'abord gardée dans "
                                         "Documents > RAVIE Prism Live > Shows (« Avant chargement... »)."_fr)
                           .withButton ("CHARGER")
                           .withButton ("ANNULER")
                           .withAssociatedComponent (this);
        juce::AlertWindow::showAsync (options, [safe = juce::Component::SafePointer<AboutPage> (this), file] (int result)
        {
            if (safe == nullptr || result != 1)
                return;
            const auto backup = showsFolder().getChildFile ("Avant chargement " + stamp() + ".prismshow");
            if (! safe->processor.saveShowFile (backup, versionText()))
            {
                safe->setStatus ("Copie de sécurité impossible : rien n'a été chargé."_fr, true);
                return;
            }
            juce::String error;
            if (safe->processor.loadShowFile (file, error))
                safe->setStatus ("Show chargé : "_fr + file.getFileName() + ". L'ancien est gardé dans « "_fr + backup.getFileName() + " ».", false);
            else
                safe->setStatus (error, true);
        });
    }

    PrismAudioProcessor& processor;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label text, layoutLabel, layoutHelp, showLabel, showStatus;
    juce::TextButton saveShowButton { "SAUVEGARDER LE SHOW..." }, loadShowButton { "CHARGER UN SHOW..." };
    juce::TextButton folderButton { "OUVRIR LE DOSSIER DES RÉGLAGES"_fr };
    std::array<juce::TextButton, 3> layoutButtons { juce::TextButton ("AUTO"), juce::TextButton ("PAYSAGE"), juce::TextButton ("CLASSIQUE") };
};

/** Page LUMIÈRES de la fenêtre RÉGLAGES : la page Lumières a sa propre grande fenêtre. */
class LightsTab : public juce::Component
{
public:
    explicit LightsTab (std::function<void()> open)
    {
        text.setText ("Les lumières DMX (boîtier Enttec DMX USB Pro, appareils, ambiances, lyres, fumée) ont leur propre "
                      "fenêtre, plus grande, avec le simulateur. Touche B : BLACKOUT, depuis n'importe quelle fenêtre."_fr,
                      juce::dontSendNotification);
        text.setFont (monoFont (13.0f));
        text.setColour (juce::Label::textColourId, colours::text);
        text.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (text);
        openButton.onClick = std::move (open);
        addAndMakeVisible (openButton);
        setSize (640, 200);
    }
    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        text.setBounds (r.removeFromTop (70));
        r.removeFromTop (10);
        openButton.setBounds (r.removeFromTop (34).removeFromLeft (300));
    }

private:
    juce::Label text;
    juce::TextButton openButton { "OUVRIR LA PAGE LUMIÈRES"_fr };
};

/** Fenêtre RÉGLAGES : tout ce qui se prépare avant le set, dans une seule fenêtre à onglets
    (au lieu de 6 petites fenêtres qui s'empilent). */
class SettingsPage : public juce::Component
{
public:
    SettingsPage (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, RemoteServer* r, std::function<void()> lights)
        : processor (p), deviceManager (dm), remote (r), openLights (std::move (lights))
    {
        static const char* names[] = { "SON", "PADS MIDI", "DROPS", "SETLIST", "TÉLÉPHONE", "LUMIÈRES", "AFFICHAGE, INFOS" };
        for (int i = 0; i < numSettingsTabs; ++i)
        {
            auto* b = tabs.add (new juce::TextButton (juce::String (juce::CharPointer_UTF8 (names[i]))));
            b->setClickingTogglesState (false);
            b->setWantsKeyboardFocus (false);
            b->onClick = [this, i] { show (i); };
            addAndMakeVisible (b);
        }
        viewport.setScrollBarsShown (true, true);
        viewport.setScrollBarThickness (10);
        addAndMakeVisible (viewport);
        setSize (1060, 660);
    }

    void show (int tab)
    {
        if (tab < 0)
            tab = current;
        current = juce::jlimit (0, numSettingsTabs - 1, tab);
        std::unique_ptr<juce::Component> page;
        switch (current)
        {
            case settingsSound: page = std::make_unique<AudioSettings> (deviceManager, &processor); break;
            case settingsMidi: page = std::make_unique<MidiMapPage> (processor); break;
            case settingsDrops: page = std::make_unique<DropPage> (processor); break;
            case settingsSetlist: page = createSetlistPage (processor); break;
            case settingsPhone:
                if (remote != nullptr)
                    page = createRemotePage (processor, *remote);
                break;
            case settingsLights: page = std::make_unique<LightsTab> (openLights); break;
            default: page = std::make_unique<AboutPage> (processor); break;
        }
        viewport.setViewedComponent (page.release(), true);
        for (int i = 0; i < tabs.size(); ++i)
            tabs[i]->setColour (juce::TextButton::buttonColourId, i == current ? colours::accent : colours::panelLight);
        repaint();
    }

    /** La page en cours est détruite quand la fenêtre se cache (MIDI : fin de l'apprentissage). */
    void clear() { viewport.setViewedComponent (nullptr, true); }

    void paint (juce::Graphics& g) override
    {
        // onglets sur le fond sombre, page sur le gris des panneaux (les pages plus petites s'y fondent)
        g.fillAll (colours::panel);
        g.setColour (colours::background);
        g.fillRect (tabArea);
        g.setColour (colours::outline);
        g.drawVerticalLine (tabArea.getRight(), 0.0f, (float) getHeight());
    }
    void resized() override
    {
        auto r = getLocalBounds();
        tabArea = r.removeFromLeft (200);
        auto t = tabArea.reduced (12, 16);
        for (auto* b : tabs)
        {
            b->setBounds (t.removeFromTop (36));
            t.removeFromTop (6);
        }
        viewport.setBounds (r);
    }

private:
    PrismAudioProcessor& processor;
    juce::AudioDeviceManager& deviceManager;
    RemoteServer* remote;
    std::function<void()> openLights;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::Viewport viewport;
    juce::Rectangle<int> tabArea;
    int current = settingsSound;
};

/** Barre LIVE : entrée audio et vu-mètre (1re ligne), tempo (2e ligne). */
class LiveBar : public juce::Component, private juce::Timer
{
public:
    static constexpr int rowHeight = 38;
    static constexpr int height = 2 * rowHeight + 4;

    LiveBar (PrismAudioProcessor& p, juce::AudioDeviceManager& dm) : processor (p), deviceManager (dm)
    {
        for (auto* b : { &settingsButton, &lightsButton, &dropButton, &stageButton, &checkButton, &spoutButton, &minusButton, &plusButton, &downbeatButton, &tapButton, &halfButton, &doubleButton, &learnButton,
                         &manualButton, &autoButton, &linkButton, &lockButton, &viewButton })
        {
            b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
            b->setColour (juce::TextButton::buttonOnColourId, colours::accent);
            b->setColour (juce::TextButton::textColourOffId, colours::text);
            b->setColour (juce::TextButton::textColourOnId, colours::highlight);
            b->setWantsKeyboardFocus (false); // la barre d'espace reste au TAP
            addAndMakeVisible (*b);
        }
        settingsButton.setTooltip ("Tous les réglages : son, pads MIDI, drops, setlist, téléphone, à propos"_fr);
        settingsButton.onClick = [this] { if (onSettings) onSettings (-1); };
        // Clic sur le nom de la carte son ou le vu-mètre : réglages du son
        for (auto* c : std::initializer_list<juce::Component*> { &deviceLabel, &meter })
        {
            c->setInterceptsMouseClicks (false, false);
            c->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }
        lightsButton.setTooltip ("Lumières DMX : boîtier Enttec, appareils, ambiance, visualiseur (simulateur sans boîtier)"_fr);
        lightsButton.onClick = [this] { if (onLights) onLights(); };
        viewButton.setTooltip ("VUE LIVE : sans les réglages de préparation (images, effets, texte). L'interface est moins "
                               "haute, donc plus grande et lisible sur un portable. Recliquer pour tout revoir."_fr);
        viewButton.onClick = [this] { if (onCompactView) onCompactView(); };

        // D'où vient le tempo
        const std::pair<juce::TextButton*, int> sources[] = { { &manualButton, PrismAudioProcessor::sourceManual },
                                                              { &autoButton, PrismAudioProcessor::sourceAudio },
                                                              { &linkButton, PrismAudioProcessor::sourceLink } };
        for (auto [b, src] : sources)
        {
            b->setClickingTogglesState (false);
            b->onClick = [this, src = src] { setSource (src); };
        }
        manualButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        autoButton.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        linkButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
        manualButton.setTooltip ("Tempo réglé à la main : BPM, TAP (barre d'espace ou pad MIDI) et TEMPS 1"_fr);
        autoButton.setTooltip ("Tempo détecté dans le son (vinyles, table sans Link). Les temps se recalent tout seuls ; "
                               "TEMPS 1 dit où commence la mesure."_fr);
        linkButton.setTooltip ("Ableton Link : suit le tempo et les mesures de rekordbox (mode Performance, Link activé), "
                               "Ableton, Traktor... sur le même réseau (wifi ou câble)"_fr);

        for (auto* l : { &deviceLabel, &statusLabel, &tempoLabel })
        {
            l->setFont (monoFont (11.0f, true));
            l->setColour (juce::Label::textColourId, colours::textDim);
            l->setMinimumHorizontalScale (0.6f);
            addAndMakeVisible (*l);
        }
        tempoLabel.setText ("TEMPO", juce::dontSendNotification);
        addAndMakeVisible (meter);

        bpm.setSliderStyle (juce::Slider::LinearBar);
        bpm.setRange (40.0, 250.0, 0.1);
        bpm.setTextValueSuffix (" BPM");
        bpm.setNumDecimalPlacesToDisplay (1);
        bpm.setColour (juce::Slider::trackColourId, colours::accentDim);
        bpm.setColour (juce::Slider::textBoxTextColourId, colours::highlight);
        bpm.setColour (juce::Slider::textBoxOutlineColourId, colours::outlineStrong);
        bpm.setValue (processor.liveBpm.load(), juce::dontSendNotification);
        bpm.setWantsKeyboardFocus (false);
        bpm.setTooltip ("Tempo du set (glisser, double-clic pour taper une valeur). Les changements de scène, d'image "
                        "et les mouvements calés sur le tempo le suivent."_fr);
        bpm.onValueChange = [this] { setManualBpm (bpm.getValue()); };
        addAndMakeVisible (bpm);
        minusButton.onClick = [this] { setManualBpm (processor.liveBpm.load() - 1.0); };
        plusButton.onClick = [this] { setManualBpm (processor.liveBpm.load() + 1.0); };
        minusButton.setTooltip ("-1 BPM");
        plusButton.setTooltip ("+1 BPM");
        downbeatButton.setTooltip ("Recaler : clique sur le premier temps d'une mesure, le « 1 » (touche Entrée)"_fr);
        downbeatButton.onClick = [this] { processor.liveDownbeat.store (true); };
        tapButton.setTooltip ("Tape sur chaque temps (barre d'espace, ou un pad MIDI : bouton PAD). 2 appuis ou plus "
                              "donnent le tempo, chaque appui recale le temps.");
        tapButton.setTriggeredOnMouseDown (true);
        tapButton.onClick = [this] { processor.tap(); };
        halfButton.setTooltip ("Le tempo détecté est le double du vrai : on divise par 2 (plage de détection plus basse)"_fr);
        doubleButton.setTooltip ("Le tempo détecté est la moitié du vrai : on multiplie par 2 (plage plus haute, ex. gabber)"_fr);
        halfButton.onClick = [this] { shiftRange (0.5); };
        doubleButton.onClick = [this] { shiftRange (2.0); };
        learnButton.setTooltip ("Pads MIDI : TAP, LOOKS 1-8, look suivant / précédent, STROBE (tenu), BLACKOUT, TEMPS 1, DROP, "
                                "SETLIST suivant / précédent. "
                                "Clique APPRENDRE puis appuie sur le pad du contrôleur."_fr);
        learnButton.onClick = [this] { if (onSettings) onSettings (settingsMidi); };
        dropButton.setTooltip ("Drops : au retour du kick après un break, look du drop, éclair et rafale des lumières"_fr);
        dropButton.onClick = [this] { if (onSettings) onSettings (settingsDrops); };
        stageButton.setTooltip ("Mode SCÈNE : gros boutons lisibles dans le noir, look en cours et suivant (F2)"_fr);
        stageButton.onClick = [this] { if (onStageMode) onStageMode(); };
        checkButton.setTooltip ("Vérification : entrée audio, tempo, boîtier DMX, contrôleur MIDI, projecteur, looks"_fr);
        checkButton.onClick = [this] { if (onCheck) onCheck(); };
       #if JUCE_MAC
        lockButton.setTooltip ("Verrouillé le clavier pendant le set (Cmd+L) : seuls ESPACE (TAP), ENTRÉE (TEMPS 1) et B (BLACKOUT) "
                               "agissent. Une touche effleurée ne change plus la scène et ne ferme plus le plein écran."_fr);
       #else
        lockButton.setTooltip ("Verrouillé le clavier pendant le set (Ctrl+L) : seuls ESPACE (TAP), ENTRÉE (TEMPS 1) et B (BLACKOUT) "
                               "agissent. Une touche effleurée ne change plus la scène et ne ferme plus le plein écran."_fr);
       #endif
        lockButton.onClick = [this] { processor.keysLocked.store (! processor.keysLocked.load()); };
        spoutButton.setTooltip ("Sortie SPOUT : l'image de Prism envoyée a OBS, Resolume, TouchDesigner, MadMapper... "
                                "(source Spout « Prism Live », à la taille de la fenêtre ou du plein écran)"_fr);
        spoutButton.onClick = [this] { processor.spoutOut.store (! processor.spoutOut.load()); updateSpout(); };
        spoutButton.setVisible (prism::live::spoutAvailable());

        startTimerHz (30);
        applySource();
    }
    ~LiveBar() override { stopTimer(); }

    /** Ouvre la page Lumières, bascule le mode SCENE, ouvre la vérification (fournis par l'appli). */
    std::function<void()> onLights, onStageMode, onCheck;
    /** Bascule VUE LIVE / vue complète. */
    std::function<void()> onCompactView;
    void setCompactShown (bool on) { viewButton.setToggleState (on, juce::dontSendNotification); }
    /** Ouvre la fenêtre RÉGLAGES sur un onglet (-1 : le dernier ouvert). */
    std::function<void (int)> onSettings;

    void mouseUp (const juce::MouseEvent& e) override
    {
        if ((deviceLabel.getBounds().contains (e.getPosition()) || meter.getBounds().contains (e.getPosition())) && onSettings)
            onSettings (settingsSound);
    }
    void setStageMode (bool on) { stageButton.setToggleState (on, juce::dontSendNotification); }

    /** Branche Link selon la source (à l'ouverture et à chaque changement). */
    void applySource()
    {
        const int src = processor.liveSource.load();
        if (auto* ext = processor.externalClock.load())
            ext->setEnabled (src == PrismAudioProcessor::sourceLink);
        manualButton.setToggleState (src == PrismAudioProcessor::sourceManual, juce::dontSendNotification);
        autoButton.setToggleState (src == PrismAudioProcessor::sourceAudio, juce::dontSendNotification);
        linkButton.setToggleState (src == PrismAudioProcessor::sourceLink, juce::dontSendNotification);
        shownSource = src;
        resized();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        g.setColour (colours::outline);
        g.drawHorizontalLine (rowHeight + 1, 10.0f, (float) getWidth() - 10.0f);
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
        const int beat = (int) std::floor (std::fmod (ppq, 4.0) + (ppq < 0.0 ? 4.0 : 0.0)) % 4;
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
        auto all = getLocalBounds().reduced (10, 0);
        // 1re ligne : titre, la carte son (prend la place qui reste) et son vu-mètre ; à droite : jouer et régler
        auto r = all.removeFromTop (rowHeight).reduced (0, 6);
        titleArea = r.removeFromLeft (r.getWidth() > 1250 ? 190 : 0);
        const bool narrow = r.getWidth() < 1150;
        settingsButton.setBounds (r.removeFromRight (narrow ? 110 : 130));
        r.removeFromRight (6);
        checkButton.setBounds (r.removeFromRight (narrow ? 70 : 80));
        r.removeFromRight (6);
        stageButton.setBounds (r.removeFromRight (narrow ? 110 : 130));
        r.removeFromRight (6);
        if (spoutButton.isVisible())
        {
            spoutButton.setBounds (r.removeFromRight (narrow ? 90 : 110));
            r.removeFromRight (6);
        }
        lightsButton.setBounds (r.removeFromRight (narrow ? 110 : 130));
        r.removeFromRight (6);
        viewButton.setBounds (r.removeFromRight (narrow ? 90 : 110));
        r.removeFromRight (16);
        meter.setBounds (r.removeFromRight (narrow ? 120 : 180).reduced (0, 3));
        r.removeFromRight (10);
        deviceLabel.setBounds (r);

        // 2e ligne : source du tempo, BPM, TAP, TEMPS 1, temps de la mesure, état
        all.removeFromTop (4);
        r = all.removeFromTop (rowHeight).reduced (0, 6);
        tempoLabel.setBounds (r.removeFromLeft (r.getWidth() > 900 ? 52 : 0));
        manualButton.setBounds (r.removeFromLeft (70));
        autoButton.setBounds (r.removeFromLeft (64));
        linkButton.setBounds (r.removeFromLeft (56));
        r.removeFromLeft (12);
        minusButton.setBounds (r.removeFromLeft (26));
        r.removeFromLeft (3);
        bpm.setBounds (r.removeFromLeft (112));
        r.removeFromLeft (3);
        plusButton.setBounds (r.removeFromLeft (26));
        r.removeFromLeft (8);
        tapButton.setBounds (r.removeFromLeft (52));
        r.removeFromLeft (6);
        downbeatButton.setBounds (r.removeFromLeft (70));
        r.removeFromLeft (8);
        beatArea = r.removeFromLeft (64);
        r.removeFromLeft (8);
        lockButton.setBounds (r.removeFromRight (r.getWidth() > 300 ? 130 : 84));
        r.removeFromRight (6);
        learnButton.setBounds (r.removeFromRight (r.getWidth() > 300 ? 130 : 70));
        r.removeFromRight (6);
        dropButton.setBounds (r.removeFromRight (r.getWidth() > 300 ? 110 : 70));
        r.removeFromRight (6);
        const bool audio = shownSource == PrismAudioProcessor::sourceAudio;
        halfButton.setVisible (audio);
        doubleButton.setVisible (audio);
        if (audio)
        {
            doubleButton.setBounds (r.removeFromRight (34));
            r.removeFromRight (3);
            halfButton.setBounds (r.removeFromRight (34));
            r.removeFromRight (6);
        }
        statusLabel.setBounds (r);
    }

private:
    void setSource (int src)
    {
        processor.liveSource.store (src);
        applySource();
    }

    /** BPM tapé ou glissé : le tempo reprend la main (on quitte la détection automatique). */
    void setManualBpm (double v)
    {
        if (processor.liveSource.load() == PrismAudioProcessor::sourceLink && processor.linkActive.load())
            return; // c'est la session Link qui décide
        if (processor.liveSource.load() == PrismAudioProcessor::sourceAudio)
            setSource (PrismAudioProcessor::sourceManual);
        processor.liveBpm.store (juce::jlimit (40.0, 250.0, v));
    }

    void shiftRange (double factor)
    {
        auto& lo = processor.tempoDetector.minBpm;
        const double next = juce::jlimit (60.0, 125.0, lo.load() * factor);
        lo.store (next);
        // Le tempo actuel suit tout de suite (sans attendre la prochaine estimation)
        processor.liveBpm.store (prism::TempoDetector::fold (processor.liveBpm.load() * factor, next));
    }

    static double nowSecForBlink() { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }

    void updateSpout()
    {
        const bool on = processor.spoutOut.load();
        const int status = prism::VisualView::frameSinkStatus().load();
        const juce::String text = ! on ? "SPOUT" : status == 2 ? "SPOUT : ERREUR" : status == 3 ? "SPOUT : PAUSE" : "SPOUT ON";
        if (spoutButton.getButtonText() != text)
            spoutButton.setButtonText (text);
        spoutButton.setToggleState (on && status != 2, juce::dontSendNotification);
    }

    void timerCallback() override
    {
        meter.update (processor.inputPeak.exchange (0.0f), juce::Time::getMillisecondCounterHiRes() / 1000.0);
        updateSpout();
        if (processor.liveSource.load() != shownSource)
            applySource(); // TAP pendant la détection : repasse en MANUEL
        const bool linkLocked = processor.liveSource.load() == PrismAudioProcessor::sourceLink && processor.linkActive.load();
        bpm.setEnabled (! linkLocked);
        minusButton.setEnabled (! linkLocked);
        plusButton.setEnabled (! linkLocked);
        tapButton.setEnabled (! linkLocked);
        downbeatButton.setEnabled (! linkLocked);
        if (! bpm.isMouseButtonDown() && std::abs (bpm.getValue() - processor.liveBpm.load()) > 0.04)
            bpm.setValue (processor.liveBpm.load(), juce::dontSendNotification);

        // Verrou du clavier
        {
            const bool locked = processor.keysLocked.load();
            const juce::String lockText = locked ? "VERROUILLÉ"_fr : "VERROU";
            if (lockButton.getButtonText() != lockText)
                lockButton.setButtonText (lockText);
            lockButton.setToggleState (locked, juce::dontSendNotification);
        }

        // Entrée audio utilisée (ou carte débranchée)
        juce::String text = "AUCUNE ENTRÉE"_fr;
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
        const bool lost = AudioDeviceGuard::lostName().isNotEmpty();
        if (lost)
            text = "CARTE SON PERDUE : " + AudioDeviceGuard::lostName() + " (REBRANCHE-LA)";
        if (text.toUpperCase() != deviceLabel.getText())
            deviceLabel.setText (text.toUpperCase(), juce::dontSendNotification);
        deviceLabel.setColour (juce::Label::textColourId, lost && (int) (nowSecForBlink() * 2.0) % 2 == 0 ? juce::Colour (0xffff3b5c)
                                                                    : (lost ? juce::Colour (0xffff8099) : colours::textDim));

        // État du tempo
        juce::String status;
        auto colour = colours::textDim;
        switch (processor.liveSource.load())
        {
            case PrismAudioProcessor::sourceAudio:
            {
                const double d = processor.detectedBpm.load();
                const double lo = processor.tempoDetector.minBpm.load();
                if (d <= 0.0 || meter.isSilent())
                    status = "ÉCOUTE... ("_fr + juce::String (juce::roundToInt (lo)) + "-" + juce::String (juce::roundToInt (2 * lo)) + ")";
                else
                {
                    status = "SON " + juce::String (d, 1) + "  " + (processor.detectedLocked.load() ? "CALÉ"_fr : "INCERTAIN")
                             + "  (" + juce::String (juce::roundToInt (lo)) + "-" + juce::String (juce::roundToInt (2 * lo)) + ")";
                    colour = processor.detectedLocked.load() ? colours::accentBright : colours::textDim;
                }
                break;
            }
            case PrismAudioProcessor::sourceLink:
            {
                const int peers = processor.externalClock.load() != nullptr ? processor.externalClock.load()->numPeers() : 0;
                if (peers > 0 && processor.linkActive.load())
                {
                    status = "LINK : " + juce::String (peers) + (peers > 1 ? " APPLIS" : " APPLI");
                    colour = colours::accentBright;
                }
                else
                    status = "LINK : PERSONNE (active Link dans rekordbox, même réseau)"_fr;
                break;
            }
            default:
            {
                const int taps = processor.tapCount.load();
                status = taps >= 2 ? "TAP x" + juce::String (taps) : "ESPACE = TAP  ENTRÉE = TEMPS 1"_fr;
                break;
            }
        }
        if (status != statusLabel.getText())
            statusLabel.setText (status, juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId, colour);

        // Pads MIDI : apprentissage en cours, ou dernière action reçue (1,5 s)
        const double nowSec = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (const int count = processor.midiActionCount.load(); count != seenMidiCount)
        {
            seenMidiCount = count;
            midiShownUntil = nowSec + 1.5;
        }
        const bool learning = processor.learnTapMidi.load() || processor.learnMidiAction.load() >= 0;
        juce::String padText = "MIDI...";
        if (learning)
            padText = "APPUIE SUR UN PAD";
        else if (nowSec < midiShownUntil)
            padText = PrismAudioProcessor::midiActionName (processor.lastMidiAction.load());
        if (learnButton.getButtonText() != padText)
            learnButton.setButtonText (padText);
        learnButton.setToggleState (learning || nowSec < midiShownUntil, juce::dontSendNotification);

        // Drops : prêt (break en cours), ou drop qui vient de tomber
        if (const int drops = processor.dropCount.load(); drops != seenDrops)
        {
            seenDrops = drops;
            dropShownUntil = nowSec + 2.0;
        }
        const bool armed = processor.dropEnabled.load() && processor.dropState.load() == (int) prism::DropDetector::State::armed;
        const juce::String dropText = nowSec < dropShownUntil ? "DROP !" : (armed ? "DROP PRÊT"_fr : "DROPS...");
        if (dropButton.getButtonText() != dropText)
            dropButton.setButtonText (dropText);
        dropButton.setToggleState (nowSec < dropShownUntil || armed, juce::dontSendNotification);

        repaint (beatArea);
    }

    PrismAudioProcessor& processor;
    juce::AudioDeviceManager& deviceManager;
    juce::TextButton settingsButton { "RÉGLAGES..."_fr }, lightsButton { "LUMIÈRES..."_fr }, dropButton { "DROPS..." },
        stageButton { "MODE SCÈNE"_fr }, checkButton { "VÉRIF"_fr }, spoutButton { "SPOUT" }, minusButton { "-" }, plusButton { "+" }, downbeatButton { "TEMPS 1" },
        tapButton { "TAP" }, halfButton { "/2" }, doubleButton { "x2" }, learnButton { "MIDI..." },
        manualButton { "MANUEL" }, autoButton { "AUTO" }, linkButton { "LINK" }, lockButton { "VERROU" }, viewButton { "VUE LIVE" };
    juce::Label deviceLabel, statusLabel, tempoLabel;
    InputMeter meter;
    juce::Slider bpm { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::Rectangle<int> titleArea, beatArea;
    int shownSource = -1, seenMidiCount = 0, seenDrops = 0;
    double midiShownUntil = 0.0, dropShownUntil = 0.0;
};

/** Contenu de la fenêtre : barre LIVE + interface du plugin mise à l'échelle. */
class LiveContent : public juce::Component, private juce::ComponentListener
{
public:
    LiveContent (PrismAudioProcessor& p, juce::AudioDeviceManager& dm)
        : processor (p), bar (p, dm), editor (p.createEditorAndMakeActive())
    {
        addAndMakeVisible (bar);
        if (auto* shell = dynamic_cast<ravie::ui::EditorShell<PrismAudioProcessorEditor>*> (editor.get()))
            shell->hidePresetStrip(); // PRESET / HISTORY / SIZE : pour Ableton, pas pour un set
        if (editor != nullptr)
        {
            editorSize = editor->getBounds();
            addAndMakeVisible (*editor);
            editor->addComponentListener (this);
            prismEditor = findPrismEditor (*editor);
            // Les boutons et listes du plugin ne gardent pas le clavier : sinon Entrée (TEMPS 1)
            // recliquerait le dernier bouton et les flèches changeraient la dernière liste.
            noKeyboardFocus (*editor);
        }
        bar.onCompactView = [this] { setCompactView (! isCompactView()); };
        uiLayoutChanged = [this] { resized(); };
    }

    /** VUE LIVE : l'interface sans les lignes de préparation, moins haute, donc moins réduite sur un portable. */
    void setCompactView (bool on)
    {
        bar.setCompactShown (on);
        if (prismEditor == nullptr || prismEditor->isCompact() == on)
            return;
        prismEditor->setCompact (on);
        // L'enveloppe du plugin reprend la taille de l'interface (PAYSAGE ou non) ; resized remet à l'échelle
        if (auto* shell = dynamic_cast<ravie::ui::EditorShell<PrismAudioProcessorEditor>*> (editor.get()))
            shell->followInner();
        resized();
    }
    bool isCompactView() const { return prismEditor != nullptr && prismEditor->isCompact(); }
    ~LiveContent() override
    {
        uiLayoutChanged = nullptr;
        if (editor != nullptr)
            editor->removeComponentListener (this);
        if (editor != nullptr)
            if (auto* p = editor->getAudioProcessor())
                p->editorBeingDeleted (editor.get());
        editor.reset();
    }

    LiveBar& getBar() { return bar; }

    /** Mode SCENE : gros boutons à la place de l'interface du plugin. */
    void setStageMode (bool on, std::function<std::unique_ptr<juce::Component>()> make = {})
    {
        if (on == (stage != nullptr))
            return;
        if (on && make)
        {
            stage = make();
            addAndMakeVisible (*stage);
        }
        else
            stage.reset();
        // L'interface du plugin est masquée (sa vue OpenGL, fenêtre native, passerait par-dessus le
        // panneau). Le clavier passe alors par la fenêtre (MainWindow::keyPressed). Sa vue s'arrête :
        // la sortie Spout se met en pause, sauf depuis le plein écran du projecteur.
        if (editor != nullptr)
            editor->setVisible (stage == nullptr);
        bar.setStageMode (stage != nullptr);
        resized();
    }
    bool isStageMode() const { return stage != nullptr; }

    static constexpr int barHeight = LiveBar::height;

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override
    {
        auto r = getLocalBounds();
        bar.setBounds (r.removeFromTop (barHeight));
        if (stage != nullptr)
            stage->setBounds (r);
        if (editor == nullptr || r.isEmpty())
            return;
        chooseLayout (r); // peut changer la taille de l'interface (componentMovedOrResized revient ici)
        if (editorSize.isEmpty())
            return;
        // L'interface du plugin (1280 x 1078, ou PAYSAGE) est réduite (ou agrandie) pour tenir dans la fenêtre
        const float scale = juce::jmin ((float) r.getWidth() / (float) editorSize.getWidth(),
                                        (float) r.getHeight() / (float) editorSize.getHeight());
        const float x = (float) r.getX() + ((float) r.getWidth() - editorSize.getWidth() * scale) * 0.5f;
        const float y = (float) r.getY() + ((float) r.getHeight() - editorSize.getHeight() * scale) * 0.5f;
        editor->setBounds (editorSize.withPosition (0, 0));
        editor->setTransform (juce::AffineTransform::scale (scale).translated (x, y));
    }

    /** Taille de l'interface affichée : CLASSIQUE (1280 de large) ou PAYSAGE (3 rangées larges). En PAYSAGE,
        l'interface prend exactement la forme de la place libre (plus de bandes noires) : le surplus agrandit
        l'image VISUEL et la bande des clips. */
    void chooseLayout (juce::Rectangle<int> area)
    {
        if (prismEditor == nullptr || choosingLayout)
            return;
        const juce::ScopedValueSetter<bool> guard (choosingLayout, true);
        using E = PrismAudioProcessorEditor;
        const float aw = (float) area.getWidth(), ah = (float) area.getHeight();
        const float classicScale = juce::jmin (aw / (float) E::classicWidth, ah / (float) E::fullHeight);
        const float wideScale = juce::jmin (aw / (float) E::wideWidth, ah / (float) E::wideHeight);
        // AUTO : seulement si le gain est net (sinon un écran presque carré basculerait pour rien)
        const bool wide = ! prismEditor->isCompact()
                          && (uiLayout == UiLayout::wide || (uiLayout == UiLayout::automatic && wideScale > classicScale * 1.08f));
        if (! wide)
        {
            prismEditor->setWideLayout (false);
        }
        else
        {
            // jusqu'à 4K logique : au-delà l'interface grandirait sans fin sur un écran d'exposition
            const int w = juce::jlimit (E::wideWidth, 3000, (int) std::floor (aw / wideScale));
            const int h = juce::jlimit (E::wideHeight, 1600, (int) std::floor (ah / wideScale));
            prismEditor->setWideLayout (true, w, h);
        }
        if (auto* shell = dynamic_cast<ravie::ui::EditorShell<PrismAudioProcessorEditor>*> (editor.get()))
            shell->followInner();
        editorSize = editor->getBounds().withZeroOrigin();
    }

    /** Touche reçue par la fenêtre elle-même (aucun composant n'a le clavier) : touches de l'appli
        puis raccourcis du plugin (TAP, TEMPS 1, BLACKOUT, scènes...). */
    bool handleWindowKey (const juce::KeyPress& key)
    {
        if (keyPressed (key))
            return true;
        // (si le plugin a le clavier, il a déjà vu la touche avant qu'elle ne remonte jusqu'ici)
        return prismEditor != nullptr && ! prismEditor->hasKeyboardFocus (true) && prismEditor->keyPressed (key);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        // Ctrl+L (Cmd+L sur Mac) : verrou du clavier
        if (key == juce::KeyPress ('l', juce::ModifierKeys::commandModifier, 0))
        {
            processor.keysLocked.store (! processor.keysLocked.load());
            return true;
        }
        if (key == juce::KeyPress::F2Key)
        {
            if (bar.onStageMode)
                bar.onStageMode();
            return true;
        }
        // F11, ou Cmd+Ctrl+F sur Mac (F11 y affiche le bureau)
        if (key == juce::KeyPress::F11Key
            || key == juce::KeyPress ('f', juce::ModifierKeys::commandModifier | juce::ModifierKeys::ctrlModifier, 0))
        {
            if (auto* w = findParentComponentOfClass<juce::ResizableWindow>())
            {
               #if JUCE_MAC
                w->setFullScreen (! w->isFullScreen()); // plein écran de macOS (son propre bureau)
               #else
                // Windows : setFullScreen ne fait qu'agrandir la fenêtre (barre de titre et barre des tâches
                // restent). Le mode kiosque enlève la bordure et couvre tout l'écran. Il se quitte avec F11,
                // ou tout seul quand on passe à une autre appli (Alt+Tab).
                auto& desktop = juce::Desktop::getInstance();
                desktop.setKioskModeComponent (desktop.getKioskModeComponent() == w ? nullptr : w, false);
                useSoftwareRenderer (*w);
               #endif
            }
            return true;
        }
        return false;
    }

    /** Taille naturelle : barre + interface en taille réelle. */
    juce::Rectangle<int> naturalSize() const { return { editorSize.getWidth(), editorSize.getHeight() + barHeight }; }

private:
    template <typename T>
    static T* findChild (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* t = dynamic_cast<T*> (child))
                return t;
            if (auto* t = findChild<T> (*child))
                return t;
        }
        return nullptr;
    }

    static PrismAudioProcessorEditor* findPrismEditor (juce::Component& c)
    {
        if (auto* e = dynamic_cast<PrismAudioProcessorEditor*> (&c))
            return e;
        for (auto* child : c.getChildren())
            if (auto* e = findPrismEditor (*child))
                return e;
        return nullptr;
    }

    static void noKeyboardFocus (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (dynamic_cast<juce::TextEditor*> (child) == nullptr && dynamic_cast<PrismAudioProcessorEditor*> (child) == nullptr)
            {
                child->setWantsKeyboardFocus (false);
                child->setMouseClickGrabsKeyboardFocus (false);
            }
            noKeyboardFocus (*child);
        }
    }

    // Menu SIZE du plugin : l'interface change de taille, on la remet à l'échelle de la fenêtre
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized && editor != nullptr && editor->getWidth() > 0 && editor->getBounds().withZeroOrigin() != editorSize.withZeroOrigin())
        {
            editorSize = editor->getBounds().withZeroOrigin();
            resized();
        }
    }

    PrismAudioProcessor& processor;
    LiveBar bar;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    PrismAudioProcessorEditor* prismEditor = nullptr; // dans editor (le plugin est enveloppé)
    std::unique_ptr<juce::Component> stage;
    juce::Rectangle<int> editorSize;
    bool choosingLayout = false;
};

class MainWindow : public juce::DocumentWindow
{
public:
    /** compact : VUE LIVE ; savedState : taille et place de la dernière fois (getWindowStateAsString). */
    MainWindow (const juce::String& name, PrismAudioProcessor& p, juce::AudioDeviceManager& dm, bool compact, const juce::String& savedState)
        : juce::DocumentWindow (name, juce::Colours::black, juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* content = new LiveContent (p, dm);
        content->setCompactView (compact);
        const auto natural = content->naturalSize();
        setContentOwned (content, false);
        setResizable (true, false);
        setResizeLimits (640, 480, 10000, 10000);

        // La taille et la place de la dernière fois (JUCE la ramène sur un écran si celui d'avant a disparu)
        const bool restored = savedState.isNotEmpty() && restoreWindowStateFromString (savedState);
        bool fillScreen = false;
        if (! restored)
        {
            // Tient sur l'écran principal (portable 1080p avec la barre des tâches)
            auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                            ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt()
                            : juce::Rectangle<int> (0, 0, 1280, 800);
            const auto full = area;
            area = area.reduced (20);
            const float scale = juce::jmin (1.0f, (float) area.getWidth() / natural.getWidth(), (float) area.getHeight() / natural.getHeight());
            centreWithSize (juce::roundToInt (natural.getWidth() * scale), juce::roundToInt (natural.getHeight() * scale));
            // Trop petit pour la taille réelle (portable) : toute la place, pour que l'interface soit la plus grande possible
            if (scale < 0.999f)
            {
               #if JUCE_MAC
                setBounds (full); // (le plein écran de macOS ouvrirait un autre bureau)
               #else
                fillScreen = true;
               #endif
            }
        }
        setVisible (true);
        if (fillScreen)
            setFullScreen (true); // Windows : fenêtre agrandie (barre de titre et barre des tâches restent)
        useSoftwareRenderer (*this); // Windows : pas de Direct2D sous les vues OpenGL (écran noir au survol)
    }

    LiveContent* getContent() { return dynamic_cast<LiveContent*> (getContentComponent()); }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); } // demande confirmation

    // La fenêtre a le clavier (au démarrage, en mode SCENE) : les touches vont quand même à Prism
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (auto* content = getContent())
            return content->handleWindowKey (key);
        return false;
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};

/** Plantage : la pile d'appels est écrite dans « RAVIE Prism Live crash.txt », dans le dossier
    temporaire (Windows) ou sur le Bureau (Mac : le dossier temporaire y est introuvable à la main). */
static juce::File crashReportFile()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("RAVIE Prism Live crash.txt");
   #else
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RAVIE Prism Live crash.txt");
   #endif
}

static void writeCrashReport (void*)
{
    crashReportFile()
        .replaceWithText (juce::Time::getCurrentTime().toString (true, true) + "\n" + juce::SystemStats::getStackBacktrace());
}

/** Fenêtre RÉGLAGES (se cache sans quitter l'appli). */
class SettingsWindow : public juce::DocumentWindow
{
public:
    SettingsWindow (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, RemoteServer* r, std::function<void()> lights)
        : juce::DocumentWindow ("PRISM LIVE - Réglages"_fr, colours::panel, juce::DocumentWindow::closeButton), processor (p)
    {
        setUsingNativeTitleBar (true);
        page = new SettingsPage (p, dm, r, std::move (lights));
        setContentOwned (page, true);
        setResizable (true, false);
        setResizeLimits (820, 520, 10000, 10000);
        centreWithSize (getWidth(), getHeight());
    }
    void showTab (int tab)
    {
        page->show (tab);
        setVisible (true);
        toFront (true);
    }
    void closeButtonPressed() override
    {
        page->clear();
        setVisible (false);
    }
    // B : BLACKOUT aussi depuis cette fenêtre (les champs de texte gardent leurs lettres)
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            closeButtonPressed();
            return true;
        }
        if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'B' && ! key.getModifiers().isAnyModifierKeyDown())
        {
            processor.lightsBlackout.store (! processor.lightsBlackout.load());
            return true;
        }
        return false;
    }

private:
    PrismAudioProcessor& processor;
    SettingsPage* page = nullptr;
};

/** Fenêtre de la page Lumières (se ferme sans quitter l'appli). */
class LightsWindow : public juce::DocumentWindow
{
public:
    LightsWindow (prism::lights::DmxOutput& dmx, PrismAudioProcessor& p)
        : juce::DocumentWindow ("PRISM LIVE - Lumières DMX"_fr, juce::Colours::black, juce::DocumentWindow::allButtons), processor (p)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (prism::lights::createLightsPage (dmx, p).release(), true);
        setResizable (true, false);
        setResizeLimits (700, 480, 10000, 10000); // plus petit que la page : elle défile (portable 125 %)
        auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                        ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt().reduced (20)
                        : juce::Rectangle<int> (0, 0, 1220, 800);
        centreWithSize (juce::jmin (getWidth(), area.getWidth()), juce::jmin (getHeight(), area.getHeight()));
    }
    void closeButtonPressed() override { setVisible (false); }

    // B : BLACKOUT aussi depuis cette fenêtre (les champs de texte gardent leurs lettres)
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (juce::CharacterFunctions::toUpperCase (key.getTextCharacter()) == 'B' && ! key.getModifiers().isAnyModifierKeyDown())
        {
            processor.lightsBlackout.store (! processor.lightsBlackout.load());
            return true;
        }
        return false;
    }

private:
    PrismAudioProcessor& processor;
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
        prismUseEmbeddedFont();
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        juce::SystemStats::setApplicationCrashHandler (writeCrashReport);
        // Ouvre la carte son (réglages de la dernière fois) et tous les appareils MIDI branchés
        holder = std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(), false, juce::String(), nullptr,
                                                                 juce::Array<juce::StandalonePluginHolder::PluginInOuts>(), true);
        // On écoute l'entrée : jamais coupée (la sortie, elle, est silencieuse)
        holder->getMuteInputValue().setValue (false);
        holder->muteInput = false;
        audioGuard = std::make_unique<AudioDeviceGuard> (holder->deviceManager, holder->getNumInputChannels(), holder->getNumOutputChannels());

        // Sortie anormale la dernière fois (plantage, appli tuée, coupure de courant) ? « running » est
        // mis à vrai ici et remis à faux seulement en quittant normalement.
        auto* settings = appProperties.getUserSettings();
        const bool endedBadly = settings->getBoolValue ("running", false);
        settings->setValue ("running", true);
        settings->saveIfNeeded();

        auto* processor = dynamic_cast<PrismAudioProcessor*> (holder->processor.get());
        if (processor == nullptr)
        {
            quit();
            return;
        }
        link = createLinkClock();
        processor->externalClock.store (link.get());
        dmx = std::make_unique<prism::lights::DmxOutput> (*processor);
        remote = std::make_unique<RemoteServer> (*processor);
        launchpad = std::make_unique<LaunchpadS> (*processor, &holder->deviceManager);
        launchpad->setEnabled (appProperties.getUserSettings()->getBoolValue ("launchpad", true));
        processor->keysLocked.store (appProperties.getUserSettings()->getBoolValue ("keysLocked", false));
        uiLayout = (UiLayout) juce::jlimit (0, 2, appProperties.getUserSettings()->getIntValue ("uiLayout", 0));
        if (prism::live::spoutAvailable())
            prism::VisualView::frameSinkFactory() = [] { return prism::live::makeSpoutSink(); };
        if (processor->remoteEnabled.load() && ! remote->start (processor->remotePort.load()))
            remote->start (0);
        // VUE LIVE par défaut sur un petit écran (portable 1366 x 768, 1440 x 900) ; ensuite, le choix de la dernière fois
        const auto* primary = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const bool smallScreen = primary != nullptr && primary->userBounds.getHeight() < 900.0;
        window = std::make_unique<MainWindow> (getApplicationName(), *processor, holder->deviceManager,
                                               settings->getBoolValue ("compactView", smallScreen), settings->getValue ("windowState"));
        if (auto* content = window->getContent())
        {
            auto& bar = content->getBar();
            bar.onLights = [this] { openLights(); };
            bar.onStageMode = [this] { toggleStage(); };
            bar.onCheck = [this] { showCheck(); };
            bar.onSettings = [this] (int tab) { showSettings (tab); };
        }

        // Écran de vérification au démarrage (désactivable) ; sans entrée audio, il s'affiche toujours.
        // Après une sortie anormale, le message d'explication passe d'abord (sinon il serait caché derrière).
        auto* device = holder->deviceManager.getCurrentAudioDevice();
        const bool noInput = device == nullptr || device->getActiveInputChannels().isZero();
        std::function<void()> startupDialog;
        if (! appProperties.getUserSettings()->getBoolValue ("wizardDone", false))
            startupDialog = [this] { showWizard(); }; // premier lancement : l'assistant
        else if (noInput || appProperties.getUserSettings()->getBoolValue ("checkAtStartup", true))
            startupDialog = [this] { showCheck(); };
        if (endedBadly)
            juce::MessageManager::callAsync ([this, startupDialog] { showEndedBadly (startupDialog); });
        else if (startupDialog)
            juce::MessageManager::callAsync (startupDialog);

        // Pas d'économiseur d'écran ni de mise en veille de l'écran pendant le set
        juce::Desktop::setScreenSaverEnabled (false);
        prism::keepFullSpeedDuringShow (true); // ni bridage quand la fenêtre est cachée, ni veille
        startTimer (20000);
    }

    void shutdown() override
    {
        stopTimer();
        juce::Desktop::setScreenSaverEnabled (true);
        prism::keepFullSpeedDuringShow (false);
        save();
        // Fenêtres de réglage encore ouvertes (MIDI, DROPS, SETLIST...) : fermées maintenant, tant que
        // le processeur qu'elles utilisent existe encore (sinon JUCE les détruirait après lui)
        for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;)
            if (auto* dialog = dynamic_cast<juce::DialogWindow*> (juce::Desktop::getInstance().getComponent (i)))
                delete dialog;
        lights.reset();
        settings.reset();
        window.reset();
        remote.reset();
        launchpad.reset(); // Launchpad éteint et rendu à l'entrée MIDI
        dmx.reset(); // trame d'extinction (lumières éteintes), puis le port est fermé
        audioGuard.reset();
        holder.reset(); // sauvegarde aussi les réglages audio
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        appProperties.getUserSettings()->setValue ("running", false); // sortie normale
        appProperties.saveIfNeeded();
    }

    /** Croix de la fenêtre, Alt+F4, Cmd+Q : on demande d'abord (un clic de travers en plein set
        couperait le projecteur, les lumières et la télécommande). */
    void systemRequestedQuit() override
    {
        if (quitAsked)
            return;
        quitAsked = true;
        auto options = juce::MessageBoxOptions()
                           .withIconType (juce::MessageBoxIconType::QuestionIcon)
                           .withTitle ("Quitter PRISM LIVE ?")
                           .withMessage ("Les visuels du projecteur, les lumières et la télécommande vont s'arrêter."_fr)
                           .withButton ("QUITTER")
                           .withButton ("ANNULER")
                           .withAssociatedComponent (window.get());
        juce::AlertWindow::showAsync (options, [this] (int result)
        {
            quitAsked = false;
            if (result == 1)
                quit();
        });
    }

private:
    void save()
    {
        if (holder == nullptr)
            return;
        holder->savePluginState();
        holder->saveAudioDeviceState();
        if (launchpad != nullptr)
            appProperties.getUserSettings()->setValue ("launchpad", launchpad->isEnabled());
        if (auto* p = proc())
            appProperties.getUserSettings()->setValue ("keysLocked", p->keysLocked.load());
        appProperties.getUserSettings()->setValue ("uiLayout", (int) uiLayout);
        if (window != nullptr)
        {
            if (auto* content = window->getContent())
                appProperties.getUserSettings()->setValue ("compactView", content->isCompactView());
            // Taille et place de la fenêtre (pas en plein écran F11 : ce n'est pas une taille de fenêtre)
            if (juce::Desktop::getInstance().getKioskModeComponent() != window.get() && ! window->isMinimised())
                appProperties.getUserSettings()->setValue ("windowState", window->getWindowStateAsString());
        }
        appProperties.saveIfNeeded();
    }
    void timerCallback() override { save(); }

    PrismAudioProcessor* proc() const { return holder != nullptr ? dynamic_cast<PrismAudioProcessor*> (holder->processor.get()) : nullptr; }

    LiveActions actions()
    {
        LiveActions a;
        a.openAudio = [this] { showSettings (settingsSound); };
        a.openLights = [this] { openLights(); };
        a.openSetlist = [this] { showSettings (settingsSetlist); };
        a.openWizard = [this] { juce::MessageManager::callAsync ([this] { showWizard(); }); };
        a.leaveStage = [this] { juce::MessageManager::callAsync ([this] { toggleStage(); }); };
        return a;
    }

    void showSettings (int tab)
    {
        auto* p = proc();
        if (p == nullptr || holder == nullptr)
            return;
        if (settings == nullptr)
            settings = std::make_unique<SettingsWindow> (*p, holder->deviceManager, remote.get(), [this] { openLights(); });
        settings->showTab (tab);
    }

    void openLights()
    {
        auto* p = proc();
        if (p == nullptr || dmx == nullptr)
            return;
        if (lights == nullptr)
            lights = std::make_unique<LightsWindow> (*dmx, *p);
        lights->setVisible (true);
        lights->toFront (true);
    }

    void toggleStage()
    {
        auto* p = proc();
        auto* content = window != nullptr ? window->getContent() : nullptr;
        if (p == nullptr || content == nullptr || dmx == nullptr)
            return;
        content->setStageMode (! content->isStageMode(), [this, p] { return createStagePanel (*p, holder->deviceManager, *dmx, actions()); });
    }

    void showWizard()
    {
        auto* p = proc();
        if (p == nullptr || holder == nullptr)
            return;
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new FirstRunWizard (*p, holder->deviceManager, dmx.get(), actions(), [this]
        {
            appProperties.getUserSettings()->setValue ("wizardDone", true);
            appProperties.saveIfNeeded();
        }));
        o.dialogTitle = "PRISM LIVE - Bienvenue";
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    /** Message au lancement qui suit un plantage : rassurer, et donner le rapport à envoyer. */
    void showEndedBadly (std::function<void()> then)
    {
        const auto report = crashReportFile();
        const bool fresh = report.existsAsFile() && juce::Time::getCurrentTime() - report.getLastModificationTime() < juce::RelativeTime::days (2);
        juce::String message = "La dernière fois, PRISM LIVE ne s'est pas fermé normalement (plantage, appli forcée à quitter "
                               "ou coupure de courant).\n\nTes réglages, looks et lumières ont été rechargés : ils sont "
                               "sauvegardés toutes les 20 secondes."_fr;
        if (fresh)
            message << "\n\n"_fr << "Le rapport de plantage peut aider à trouver la cause : envoie-le."_fr;
        // Fenêtre faite à la main : Entrée et Échap = OK (le rapport ne s'ouvre que sur demande)
        auto* alert = new juce::AlertWindow ("PRISM LIVE s'est fermé brutalement"_fr, message, juce::MessageBoxIconType::WarningIcon, window.get());
        alert->addButton ("OK", 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
        if (fresh)
            alert->addButton ("VOIR LE RAPPORT", 1);
        for (auto* c : alert->getChildren()) // Entrée ne doit jamais ouvrir le rapport
            if (auto* b = dynamic_cast<juce::Button*> (c))
                b->setWantsKeyboardFocus (false);
        alert->enterModalState (true, juce::ModalCallbackFunction::create ([report, then] (int result)
        {
            if (result == 1)
                report.revealToUser();
            if (then)
                then();
        }), true);
    }

    void showCheck()
    {
        auto* p = proc();
        if (p == nullptr || dmx == nullptr)
            return;
        showCheckPage (*p, holder->deviceManager, *dmx, actions(), appProperties.getUserSettings()->getBoolValue ("checkAtStartup", true),
                       [this] (bool on) { appProperties.getUserSettings()->setValue ("checkAtStartup", on); });
    }

    LiveLookAndFeel lookAndFeel; // construit avant toutes les fenêtres, détruit après
    juce::ApplicationProperties appProperties;
    std::unique_ptr<PrismAudioProcessor::ExternalClock> link; // détruit après le processeur
    std::unique_ptr<juce::StandalonePluginHolder> holder;
    std::unique_ptr<AudioDeviceGuard> audioGuard; // détruit avant holder (qui possède la carte son)
    bool quitAsked = false;
    std::unique_ptr<prism::lights::DmxOutput> dmx;
    std::unique_ptr<RemoteServer> remote;
    std::unique_ptr<LaunchpadS> launchpad;
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<LightsWindow> lights;
    std::unique_ptr<SettingsWindow> settings;
};
} // namespace prism::live

JUCE_CREATE_APPLICATION_DEFINE (prism::live::PrismLiveApp)
