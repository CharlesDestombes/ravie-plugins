// Prism Live, pour jouer : mode SCENE, SETLIST et VERIFICATION (voir LiveStage.h).

#include "LiveStage.h"

#include <ravie/ui/RavieLookAndFeel.h>

#include "LaunchpadS.h"
#include "DmxOutput.h"
#include "Visuals.h"
#include "PluginProcessor.h"
#include "RemoteControl.h"

#include <qrcodegen.hpp>

namespace prism::live
{
using namespace ravie::ui;

namespace
{
const juce::Colour stageBg { 0xff000000 }, stageText { 0xffffffff }, stageDim { 0xff8c8c99 }, stageRed { 0xffff2d55 },
    stageGreen { 0xff3ce08a }, stageAmber { 0xffffb020 };

/** Gros bouton du mode SCENE : texte lisible de loin, appui / relâchement (pour le STROBE tenu). */
class BigButton : public juce::Component
{
public:
    explicit BigButton (juce::String t, juce::Colour c = colours::accent) : text (std::move (t)), onColour (c) {}

    std::function<void()> onPress, onRelease;
    juce::String text, subText;
    juce::Colour onColour;
    bool on = false, dim = false;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        const bool down = isMouseButtonDown();
        g.setColour (on ? onColour : (down ? juce::Colour (0xff2a2a33) : juce::Colour (0xff141418)));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (on ? onColour.brighter (0.4f) : (dim ? juce::Colour (0xff2a2a30) : juce::Colour (0xff4a4a55)));
        g.drawRoundedRectangle (r, 8.0f, on ? 3.0f : 1.5f);
        const float h = r.getHeight();
        auto textArea = r.reduced (8.0f, 4.0f);
        g.setColour (on ? juce::Colours::white : (dim ? stageDim.withAlpha (0.5f) : stageText));
        const float byWidth = textArea.getWidth() / (0.66f * (float) juce::jmax (3, text.length()));
        g.setFont (monoFont (juce::jlimit (12.0f, 40.0f, juce::jmin (byWidth, h * (subText.isEmpty() ? 0.34f : 0.3f))), true));
        if (subText.isEmpty())
            g.drawFittedText (text, textArea.toNearestInt(), juce::Justification::centred, 2, 0.6f);
        else
        {
            g.drawFittedText (text, textArea.removeFromTop (textArea.getHeight() * 0.62f).toNearestInt(), juce::Justification::centredBottom, 1, 0.6f);
            g.setColour (on ? juce::Colours::white.withAlpha (0.85f) : stageDim);
            g.setFont (monoFont (juce::jlimit (10.0f, 20.0f, h * 0.15f), true));
            g.drawFittedText (subText, textArea.toNearestInt(), juce::Justification::centredTop, 1, 0.6f);
        }
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        repaint();
        if (onPress)
            onPress();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        repaint();
        if (onRelease)
            onRelease();
    }
};

juce::String lookName (int look) { return look >= 1 ? "LOOK " + juce::String (look) : juce::String ("LOOK OFF"); }

juce::String stepText (PrismAudioProcessor& p, int index)
{
    if (index < 0 || index >= p.setlistLength.load())
        return {};
    auto t = lookName (p.setlist[(size_t) index].load());
    if (index < p.setlistNames.size() && p.setlistNames[index].isNotEmpty())
        t << "  " << p.setlistNames[index];
    return t;
}

//==============================================================================
class StagePanel : public juce::Component, private juce::Timer
{
public:
    StagePanel (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, lights::DmxOutput& d, LiveActions a)
        : processor (p), deviceManager (dm), dmx (d), actions (std::move (a))
    {
        setOpaque (true);
        for (int i = 1; i <= PrismAudioProcessor::numLooks; ++i)
        {
            auto* b = looks.add (new BigButton (juce::String (i)));
            b->onPress = [this, i] { if (processor.hasLook (i)) processor.selectLook (i); };
            addAndMakeVisible (b);
        }
        offButton.onPress = [this] { processor.selectLook (0); };
        prevButton.onPress = [this] { processor.setlistStep (-1); };
        nextButton.onPress = [this] { processor.setlistStep (1); };
        blackoutButton.onPress = [this] { processor.lightsBlackout.store (! processor.lightsBlackout.load()); };
        strobeButton.onPress = [this] { processor.holdStrobe (true); };
        strobeButton.onRelease = [this] { processor.holdStrobe (false); };
        fogButton.onPress = [this] { processor.fogHeld.store (true); };
        fogButton.onRelease = [this] { processor.fogHeld.store (false); };
        dropButton.onPress = [this] { processor.triggerDrop(); };
        tapButton.onPress = [this] { processor.tap(); };
        downbeatButton.onPress = [this] { processor.liveDownbeat.store (true); };
        setlistButton.onPress = [this] { if (actions.openSetlist) actions.openSetlist(); };
        leaveButton.onPress = [this] { if (actions.leaveStage) actions.leaveStage(); };
        for (auto* b : { &offButton, &prevButton, &nextButton, &blackoutButton, &strobeButton, &fogButton, &dropButton, &tapButton, &downbeatButton,
                         &setlistButton, &leaveButton })
            addAndMakeVisible (b);
        // Aperçu du look suivant (la vue du plugin est masquée en mode SCENE : on ne voit rien d'autre ici)
        preview = std::make_unique<prism::VisualView> (processor, true);
        addAndMakeVisible (*preview);
        setWantsKeyboardFocus (false);
        startTimerHz (20);
        timerCallback();
    }
    ~StagePanel() override
    {
        stopTimer();
        processor.holdStrobe (false);
        processor.fogHeld.store (false);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (stageBg);
        // En-tête : look en cours (énorme), tempo et temps de la mesure
        g.setColour (stageDim);
        g.setFont (monoFont (14.0f, true));
        g.drawText ("EN COURS", header.withHeight (20), juce::Justification::topLeft);
        g.setColour (stageText);
        g.setFont (monoFont (juce::jmin (72.0f, (float) header.getHeight() * 0.62f), true));
        g.drawText (currentText, header.withTrimmedTop (18).withTrimmedRight (tempoArea.getWidth()), juce::Justification::centredLeft, true);

        g.setColour (stageDim);
        g.setFont (monoFont (14.0f, true));
        g.drawText (sourceText, tempoArea.withHeight (20), juce::Justification::topRight);
        g.setColour (stageText);
        g.setFont (monoFont (juce::jmin (56.0f, (float) tempoArea.getHeight() * 0.45f), true));
        g.drawText (bpmText, tempoArea.withTrimmedTop (16).withTrimmedBottom (tempoArea.getHeight() / 4), juce::Justification::centredRight);
        auto dots = tempoArea.removeFromBottom (tempoArea.getHeight() / 4).removeFromRight (4 * 34);
        for (int i = 0; i < 4; ++i)
        {
            auto d = dots.removeFromLeft (34).toFloat().withSizeKeepingCentre (22.0f, 22.0f);
            g.setColour (i == beatInBar ? (i == 0 ? stageRed : stageText) : juce::Colour (0xff2a2a30));
            g.fillEllipse (d);
        }

        // Setlist : étape en cours, et la suivante
        g.setColour (juce::Colour (0xff101014));
        g.fillRoundedRectangle (setlistArea.toFloat(), 8.0f);
        auto s = setlistArea.reduced (14, 8);
        g.setColour (stageDim);
        g.setFont (monoFont (14.0f, true));
        g.drawText (setlistTitle, s.removeFromTop (20), juce::Justification::topLeft);
        g.setColour (stageText);
        g.setFont (monoFont (juce::jmin (30.0f, (float) s.getHeight() * 0.42f), true));
        g.drawFittedText (setlistNow, s.removeFromTop (s.getHeight() / 2), juce::Justification::centredLeft, 1, 0.6f);
        g.setColour (stageAmber);
        g.drawFittedText (setlistNext, s, juce::Justification::centredLeft, 1, 0.6f);

        // Aperçu du look suivant : son nom au-dessus
        if (! previewArea.isEmpty())
        {
            g.setColour (stageDim);
            g.setFont (monoFont (14.0f, true));
            g.drawText (previewText, previewArea.withHeight (20), juce::Justification::topLeft, true);
        }

        // Bas : état (son, DMX, drops)
        g.setFont (monoFont (14.0f, true));
        auto st = statusArea;
        for (const auto& [text, colour] : status)
        {
            g.setColour (colour);
            const int w = juce::jmax (120, st.getWidth() / juce::jmax (1, (int) status.size()));
            g.drawText (text, st.removeFromLeft (w), juce::Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        header = r.removeFromTop (juce::jlimit (80, 130, r.getHeight() / 6));
        tempoArea = header.withLeft (header.getRight() - juce::jmin (320, header.getWidth() / 3));
        r.removeFromTop (8);
        statusArea = r.removeFromBottom (24);
        r.removeFromBottom (8);
        auto top = r.removeFromTop (juce::jlimit (90, 150, r.getHeight() / 4));
        leaveButton.setBounds (top.removeFromRight (130).reduced (0, 4));
        setlistButton.setBounds (top.removeFromRight (130).reduced (6, 4));
        nextButton.setBounds (top.removeFromRight (juce::jmin (300, top.getWidth() / 3)).reduced (6, 0));
        prevButton.setBounds (top.removeFromRight (150).reduced (6, 0));
        setlistArea = top.reduced (0, 0).withTrimmedRight (6);
        r.removeFromTop (10);
        auto bottom = r.removeFromBottom (juce::jlimit (70, 120, r.getHeight() / 3));
        const int bw = bottom.getWidth() / 6;
        for (auto* b : { &blackoutButton, &strobeButton, &fogButton, &dropButton, &tapButton, &downbeatButton })
            b->setBounds (bottom.removeFromLeft (bw).reduced (4));
        r.removeFromBottom (10);
        // Aperçu du look suivant à droite, OFF dessous ; les 16 looks en 2 rangées de 8 (banque A, banque B)
        auto side = r.removeFromRight (juce::jlimit (160, 420, r.getWidth() / 4));
        offButton.setBounds (side.removeFromBottom (juce::jmax (50, side.getHeight() / 4)).reduced (4));
        previewArea = side.reduced (4);
        layoutPreview();
        const int lw = r.getWidth() / 8, lh = r.getHeight() / 2;
        for (int i = 0; i < looks.size(); ++i)
            looks[i]->setBounds (r.getX() + (i % 8) * lw, r.getY() + (i / 8) * lh, lw, lh);
        for (auto* b : looks)
            b->setBounds (b->getBounds().reduced (4));
    }

private:
    void layoutPreview()
    {
        if (preview == nullptr)
            return;
        auto a = previewArea.withTrimmedTop (22);
        preview->setBounds (a.withSizeKeepingCentre (a.getWidth(), juce::jmin (a.getHeight(), a.getWidth() * 9 / 16)).withY (a.getY()));
    }

    void timerCallback() override
    {
        const int active = processor.activeLook();
        if (preview != nullptr)
        {
            const int next = preview->previewShown.load();
            const auto text = next > 0 ? "ENSUITE : LOOK " + juce::String (next) : juce::String ("ENSUITE : -");
            if (text != previewText)
            {
                previewText = text;
                repaint (previewArea);
            }
        }
        for (int i = 0; i < looks.size(); ++i)
        {
            auto* b = looks[i];
            const bool used = processor.hasLook (i + 1);
            const bool on = active == i + 1;
            const juce::String sub = used ? juce::String() : juce::String ("VIDE");
            if (b->on != on || b->dim != ! used || b->subText != sub)
            {
                b->on = on;
                b->dim = ! used;
                b->subText = sub;
                b->repaint();
            }
        }
        setToggle (offButton, active == 0);
        setToggle (blackoutButton, processor.lightsBlackout.load());
        setToggle (strobeButton, processor.lightsStrobe.load());
        setToggle (fogButton, processor.fogManual());
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (const int d = processor.dropCount.load(); d != seenDrops)
        {
            seenDrops = d;
            dropUntilMs = nowMs + 2000.0;
        }
        const bool armed = processor.dropEnabled.load() && processor.dropState.load() == (int) prism::DropDetector::State::armed;
        setToggle (dropButton, nowMs < dropUntilMs || armed);
        const juce::String dropSub = nowMs < dropUntilMs ? "DROP !" : (armed ? "PRÊT"_fr : "");
        if (dropButton.subText != dropSub)
        {
            dropButton.subText = dropSub;
            dropButton.repaint();
        }

        const int length = processor.setlistLength.load(), pos = processor.setlistPos.load();
        const bool hasSetlist = length > 0;
        // Sans setlist, PRÉC / SUIVANT passent d'un look mémorisé à l'autre
        const int nextMemo = hasSetlist ? 0 : processor.nextLook();
        prevButton.dim = nextButton.dim = ! hasSetlist && nextMemo == 0;
        const auto title = hasSetlist ? "SETLIST  " + juce::String (pos + 1) + " / " + juce::String (length)
                                      : juce::String (processor.autoLooks.load() ? "LOOKS AUTO" : "PAS DE SETLIST : LOOKS MÉMORISÉS"_fr);
        const auto now = hasSetlist ? (pos >= 0 ? stepText (processor, pos) : juce::String ("PAS COMMENCÉE"_fr))
                                    : juce::String ("PRÉC / SUIVANT : LOOK PRÉCÉDENT / SUIVANT"_fr);
        const auto next = hasSetlist ? (pos + 1 < length ? "ENSUITE : " + stepText (processor, pos + 1) : juce::String ("FIN DE LA SETLIST"))
                                     : (nextMemo > 0 ? "ENSUITE : " + lookName (nextMemo) : juce::String ("AUCUN LOOK MÉMORISÉ"_fr));
        nextButton.subText = hasSetlist ? (pos + 1 < length ? lookName (processor.setlist[(size_t) pos + 1].load()) : juce::String())
                                        : (nextMemo > 0 ? lookName (nextMemo) : juce::String());

        const juce::String cur = lookName (active);
        const auto bpm = juce::String (processor.liveBpm.load(), 1);
        const int beat = (int) std::floor (std::fmod (juce::jmax (0.0, processor.livePpq.load()), 4.0));
        juce::String source = "MANUEL";
        if (processor.liveSource.load() == PrismAudioProcessor::sourceAudio)
            source = "AUTO";
        else if (processor.liveSource.load() == PrismAudioProcessor::sourceLink)
            source = processor.linkActive.load() ? "LINK" : "LINK (PERSONNE)";

        // État : son, lumières, drops
        std::vector<std::pair<juce::String, juce::Colour>> st;
        const float level = processor.features.level.load();
        st.push_back ({ level > 2.0e-3f ? "SON OK" : "PAS DE SON", level > 2.0e-3f ? stageGreen : stageRed });
        const auto snap = dmx.snapshot();
        using S = lights::DmxOutput::Status;
        st.push_back ({ snap.status == S::sending ? "DMX OK" : (snap.status == S::simulator ? "DMX : SIMULATEUR" : "DMX : " + snap.message.toUpperCase()),
                        snap.status == S::sending ? stageGreen : (snap.status == S::simulator ? stageAmber : stageRed) });
        st.push_back ({ juce::String ("FLASH SAFE ") + (processor.value ("safe") > 0.5f ? "ON" : "OFF"),
                        processor.value ("safe") > 0.5f ? stageGreen : stageAmber });
        st.push_back ({ processor.dropEnabled.load() ? (armed ? "BREAK : DROP PRÊT"_fr : "DROPS AUTO") : "DROPS À LA MAIN"_fr, armed ? stageAmber : stageDim });
        if (processor.autoLooks.load())
            st.push_back ({ processor.autoLooksBars.load() > 0 ? "LOOKS AUTO : " + juce::String (processor.autoLooksBars.load()) + " MES. (L)"
                                                               : juce::String ("LOOKS AUTO : AU DROP (L)"), stageGreen });
        // Spout : l'aperçu est arrêté en mode SCENE, l'image ne part que depuis le plein écran
        if (processor.spoutOut.load() && prism::VisualView::frameSinkStatus().load() == 3)
            st.push_back ({ "SPOUT EN PAUSE (PLEIN ÉCRAN : F)"_fr, stageAmber });

        if (cur != currentText || bpm != bpmText || beat != beatInBar || source != sourceText || title != setlistTitle || now != setlistNow
            || next != setlistNext || st != status)
        {
            currentText = cur;
            bpmText = bpm;
            beatInBar = beat;
            sourceText = source;
            setlistTitle = title;
            setlistNow = now;
            setlistNext = next;
            status = st;
            repaint();
            prevButton.repaint();
            nextButton.repaint();
        }
    }

    static void setToggle (BigButton& b, bool on)
    {
        if (b.on != on)
        {
            b.on = on;
            b.repaint();
        }
    }

    PrismAudioProcessor& processor;
    juce::AudioDeviceManager& deviceManager;
    lights::DmxOutput& dmx;
    LiveActions actions;
    juce::OwnedArray<BigButton> looks;
    BigButton offButton { "OFF" }, prevButton { "< PRÉC"_fr }, nextButton { "SUIVANT >", stageGreen.darker (0.3f) },
        blackoutButton { "BLACKOUT", stageRed }, strobeButton { "STROBE", juce::Colours::white.darker (0.2f) },
        fogButton { "FUMÉE"_fr, juce::Colour (0xff9fb6c8) },
        dropButton { "DROP", stageAmber.darker (0.2f) }, tapButton { "TAP" }, downbeatButton { "TEMPS 1" }, setlistButton { "SETLIST" },
        leaveButton { "QUITTER" };
    juce::Rectangle<int> header, tempoArea, setlistArea, statusArea, previewArea;
    std::unique_ptr<prism::VisualView> preview;
    juce::String previewText;
    juce::String currentText, bpmText, sourceText, setlistTitle, setlistNow, setlistNext;
    int beatInBar = -1, seenDrops = 0;
    double dropUntilMs = 0.0;
    std::vector<std::pair<juce::String, juce::Colour>> status;
};

//==============================================================================
class SetlistPage : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit SetlistPage (PrismAudioProcessor& p) : processor (p)
    {
        for (int i = 0; i < processor.setlistLength.load(); ++i)
            steps.push_back ({ processor.setlist[(size_t) i].load(), i < processor.setlistNames.size() ? processor.setlistNames[i] : juce::String() });

        help.setText ("L'enchaînement des looks de ton set. Pendant le set : SUIVANT (touche N, pad MIDI SETLIST SUIVANT, "
                      "mode SCÈNE) lance l'étape suivante. MAJ+N : étape précédente. Double-clic sur une étape : y aller."_fr,
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);

        list.setModel (this);
        list.setRowHeight (26);
        list.setColour (juce::ListBox::backgroundColourId, colours::background);
        list.setColour (juce::ListBox::outlineColourId, colours::outline);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);

        for (int i = 1; i <= PrismAudioProcessor::numLooks; ++i)
            lookBox.addItem (lookName (i) + (processor.hasLook (i) ? "" : "  (VIDE)"), i);
        lookBox.setSelectedId (1, juce::dontSendNotification);
        lookBox.onChange = [this] { if (auto* s = selected()) { s->look = lookBox.getSelectedId(); commit(); } };
        addAndMakeVisible (lookBox);
        nameBox.setFont (monoFont (13.0f, true));
        nameBox.setTextToShowWhenEmpty ("NOM DE L'ÉTAPE (INTRO, DROP 1...)"_fr, colours::textDim);
        nameBox.onTextChange = [this] { if (auto* s = selected()) { s->name = nameBox.getText().substring (0, 30).toUpperCase(); commit(); } };
        addAndMakeVisible (nameBox);

        for (auto* b : { &addButton, &removeButton, &upButton, &downButton, &goButton, &clearButton })
        {
            b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
            b->setColour (juce::TextButton::textColourOffId, colours::text);
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        addButton.onClick = [this]
        {
            if ((int) steps.size() >= PrismAudioProcessor::maxSetlist)
                return;
            const int at = list.getSelectedRow() >= 0 ? list.getSelectedRow() + 1 : (int) steps.size();
            const int look = selected() != nullptr ? selected()->look % PrismAudioProcessor::numLooks + 1 : 1;
            steps.insert (steps.begin() + at, { look, {} });
            commit();
            list.selectRow (at);
        };
        removeButton.onClick = [this]
        {
            const int row = list.getSelectedRow();
            if (row < 0 || row >= (int) steps.size())
                return;
            steps.erase (steps.begin() + row);
            commit();
            list.selectRow (juce::jmin (row, (int) steps.size() - 1));
        };
        upButton.onClick = [this] { move (-1); };
        downButton.onClick = [this] { move (1); };
        goButton.onClick = [this] { processor.setlistGo (list.getSelectedRow()); };
        clearButton.onClick = [this]
        {
            steps.clear();
            commit();
        };
        setSize (640, 520);
        startTimerHz (8);
        if (! steps.empty())
            list.selectRow (juce::jmax (0, processor.setlistPos.load()));
        refreshEditor();
    }
    ~SetlistPage() override { stopTimer(); }

    void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        help.setBounds (r.removeFromTop (46));
        auto buttons = r.removeFromBottom (28);
        const int bw = buttons.getWidth() / 6;
        for (auto* b : { &addButton, &removeButton, &upButton, &downButton, &goButton, &clearButton })
            b->setBounds (buttons.removeFromLeft (bw).reduced (2, 0));
        r.removeFromBottom (8);
        auto edit = r.removeFromBottom (28);
        lookBox.setBounds (edit.removeFromLeft (150));
        edit.removeFromLeft (6);
        nameBox.setBounds (edit);
        r.removeFromBottom (8);
        list.setBounds (r);
    }

private:
    struct Step
    {
        int look = 1;
        juce::String name;
    };

    Step* selected()
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < (int) steps.size() ? &steps[(size_t) row] : nullptr;
    }

    void move (int dir)
    {
        const int row = list.getSelectedRow(), to = row + dir;
        if (row < 0 || to < 0 || to >= (int) steps.size())
            return;
        std::swap (steps[(size_t) row], steps[(size_t) to]);
        commit();
        list.selectRow (to);
    }

    void commit()
    {
        const int n = (int) steps.size();
        if (n < processor.setlistLength.load())
            processor.setlistLength.store (n);
        juce::StringArray names;
        for (int i = 0; i < n; ++i)
        {
            processor.setlist[(size_t) i].store (steps[(size_t) i].look);
            names.add (steps[(size_t) i].name);
        }
        processor.setSetlistNames (names);
        processor.setlistLength.store (n);
        if (processor.setlistPos.load() >= n)
            processor.setlistPos.store (n - 1);
        list.updateContent();
        list.repaint();
    }

    void refreshEditor()
    {
        auto* s = selected();
        lookBox.setEnabled (s != nullptr);
        nameBox.setEnabled (s != nullptr);
        if (s == nullptr)
            return;
        lookBox.setSelectedId (s->look, juce::dontSendNotification);
        nameBox.setText (s->name, juce::dontSendNotification);
    }

    int getNumRows() override { return (int) steps.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected) override
    {
        if (row < 0 || row >= (int) steps.size())
            return;
        const bool current = row == processor.setlistPos.load();
        if (isSelected)
            g.fillAll (colours::accentDim);
        g.setFont (monoFont (12.0f, true));
        g.setColour (current ? colours::accentBright : colours::textDim);
        g.drawText ((current ? "> " : "  ") + juce::String (row + 1), 6, 0, 46, height, juce::Justification::centredLeft);
        const int look = steps[(size_t) row].look;
        g.setColour (processor.hasLook (look) ? colours::highlight : juce::Colour (0xffff3b5c));
        g.drawText (lookName (look) + (processor.hasLook (look) ? "" : " (VIDE)"), 56, 0, 150, height, juce::Justification::centredLeft);
        g.setColour (colours::text);
        g.drawText (steps[(size_t) row].name, 210, 0, width - 214, height, juce::Justification::centredLeft, true);
    }
    void selectedRowsChanged (int) override { refreshEditor(); }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { processor.setlistGo (row); }

    void timerCallback() override
    {
        if (const int pos = processor.setlistPos.load(); pos != shownPos)
        {
            shownPos = pos;
            list.repaint();
        }
    }

    PrismAudioProcessor& processor;
    std::vector<Step> steps;
    juce::Label help;
    juce::ListBox list;
    juce::ComboBox lookBox;
    juce::TextEditor nameBox;
    juce::TextButton addButton { "AJOUTER" }, removeButton { "RETIRER" }, upButton { "MONTER" }, downButton { "DESCENDRE" },
        goButton { "Y ALLER" }, clearButton { "VIDER" };
    int shownPos = -2;
};

//==============================================================================
class CheckPage : public juce::Component, private juce::Timer
{
public:
    CheckPage (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, lights::DmxOutput& d, LiveActions a, bool atStart,
               std::function<void (bool)> setAtStart)
        : processor (p), deviceManager (dm), dmx (d), actions (std::move (a)), setShowAtStart (std::move (setAtStart))
    {
        for (auto* b : { &audioButton, &lightsButton, &wizardButton, &goButton })
        {
            b->setColour (juce::TextButton::buttonColourId, colours::panelLight);
            b->setColour (juce::TextButton::textColourOffId, colours::text);
            addAndMakeVisible (*b);
        }
        goButton.setColour (juce::TextButton::buttonColourId, colours::accent);
        audioButton.onClick = [this] { if (actions.openAudio) actions.openAudio(); };
        lightsButton.onClick = [this] { if (actions.openLights) actions.openLights(); };
        wizardButton.onClick = [this] { if (actions.openWizard) actions.openWizard(); };
        wizardButton.setVisible (actions.openWizard != nullptr);
        goButton.onClick = [this]
        {
            if (auto* w = findParentComponentOfClass<juce::DialogWindow>())
                w->exitModalState (0);
        };
        startButton.setToggleState (atStart, juce::dontSendNotification);
        startButton.setColour (juce::ToggleButton::textColourId, colours::text);
        startButton.onClick = [this] { if (setShowAtStart) setShowAtStart (startButton.getToggleState()); };
        addAndMakeVisible (startButton);
        setSize (620, 400);
        startTimerHz (4);
        timerCallback();
    }
    ~CheckPage() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        auto r = getLocalBounds().reduced (16).withTrimmedBottom (80);
        g.setFont (monoFont (11.0f, true));
        g.setColour (colours::textDim);
        g.drawText ("AVANT DE JOUER : TOUT EST BRANCHÉ ?"_fr, r.removeFromTop (24), juce::Justification::centredLeft);
        for (const auto& line : lines)
        {
            auto row = r.removeFromTop (34);
            const auto c = line.level == 0 ? stageGreen : (line.level == 1 ? stageAmber : stageRed);
            g.setColour (c);
            g.fillEllipse (row.removeFromLeft (20).toFloat().withSizeKeepingCentre (12.0f, 12.0f));
            row.removeFromLeft (6);
            g.setColour (colours::text);
            g.setFont (monoFont (12.0f, true));
            g.drawText (line.name, row.removeFromLeft (120), juce::Justification::centredLeft);
            g.setColour (line.level == 0 ? colours::highlight : c);
            g.drawFittedText (line.value, row, juce::Justification::centredLeft, 2, 0.7f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        auto bottom = r.removeFromBottom (30);
        audioButton.setBounds (bottom.removeFromLeft (150));
        bottom.removeFromLeft (8);
        lightsButton.setBounds (bottom.removeFromLeft (130));
        bottom.removeFromLeft (8);
        wizardButton.setBounds (bottom.removeFromLeft (110));
        goButton.setBounds (bottom.removeFromRight (160));
        r.removeFromBottom (10);
        startButton.setBounds (r.removeFromBottom (26));
    }

private:
    void timerCallback() override
    {
        auto now = runChecks (processor, &deviceManager, &dmx);
        bool same = now.size() == lines.size();
        for (size_t i = 0; same && i < now.size(); ++i)
            same = now[i].value == lines[i].value && now[i].level == lines[i].level;
        if (! same)
        {
            lines = std::move (now);
            repaint();
        }
    }

    PrismAudioProcessor& processor;
    juce::AudioDeviceManager& deviceManager;
    lights::DmxOutput& dmx;
    LiveActions actions;
    std::function<void (bool)> setShowAtStart;
    std::vector<CheckLine> lines;
    juce::TextButton audioButton { "ENTRÉE AUDIO..."_fr }, lightsButton { "LUMIÈRES..."_fr }, wizardButton { "ASSISTANT..." }, goButton { "C'EST PARTI" };
    juce::ToggleButton startButton { "AFFICHER À CHAQUE DÉMARRAGE"_fr };
};

//==============================================================================
/** Le QR code de l'adresse : se scanne avec l'appareil photo du téléphone. */
class QrView : public juce::Component
{
public:
    void setText (const juce::String& t)
    {
        if (t == text)
            return;
        text = t;
        modules = text.isEmpty() ? std::vector<bool>() : makeQr (text, size);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        if (modules.empty() || size <= 0)
        {
            g.setColour (colours::panelLight);
            g.fillRect (getLocalBounds());
            return;
        }
        const int quiet = 4; // marge blanche obligatoire autour du code
        const int side = juce::jmin (getWidth(), getHeight());
        const float cell = (float) side / (float) (size + 2 * quiet);
        const auto area = juce::Rectangle<float> ((float) side, (float) side).withCentre (getLocalBounds().toFloat().getCentre());
        g.setColour (juce::Colours::white);
        g.fillRect (area);
        g.setColour (juce::Colours::black);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                if (modules[(size_t) (y * size + x)])
                    g.fillRect (juce::Rectangle<float> (area.getX() + (float) (x + quiet) * cell, area.getY() + (float) (y + quiet) * cell,
                                                        cell + 0.5f, cell + 0.5f));
    }

private:
    juce::String text;
    std::vector<bool> modules;
    int size = 0;
};

class RemotePage : public juce::Component, private juce::Timer
{
public:
    RemotePage (PrismAudioProcessor& p, RemoteServer& r) : processor (p), server (r)
    {
        steps.setText ("1.  Le téléphone et ce PC sur le même wifi.\n"
                       "2.  ACTIVER LA TÉLÉCOMMANDE.\n"
                       "3.  Scanne le QR code avec l'appareil photo du téléphone.\n\n"
                       "Sur le téléphone : LOOKS, setlist, BLACKOUT, STROBE, FUMÉE, DROP, TAP et un message à l'écran."_fr,
                       juce::dontSendNotification);
        steps.setFont (monoFont (14.0f));
        steps.setColour (juce::Label::textColourId, colours::text);
        steps.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (steps);
        help.setText ("Rien ne s'ouvre ? Vérifie le wifi, puis ADRESSE SUIVANTE : celle de ta box commence en général par 192.168. "
                      "Au premier lancement, Windows demande d'autoriser Prism Live sur le réseau : accepte (réseau privé). "
                      "Le code évite qu'un autre téléphone du wifi prenne la main."_fr,
                      juce::dontSendNotification);
        help.setFont (monoFont (11.0f));
        help.setColour (juce::Label::textColourId, colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
        nextAddressButton.setTooltip ("Le QR code passe à l'adresse suivante de ce PC (si le PC a plusieurs cartes réseau)"_fr);
        nextAddressButton.onClick = [this]
        {
            ++urlIndex;
            refresh();
        };
        for (auto* b : { &enableButton, &newCodeButton, &nextAddressButton })
            addAndMakeVisible (*b);
        enableButton.setClickingTogglesState (true);
        enableButton.setToggleState (server.isRunning(), juce::dontSendNotification);
        enableButton.onClick = [this]
        {
            const bool on = enableButton.getToggleState();
            processor.remoteEnabled.store (on);
            if (on)
            {
                if (! server.start (processor.remotePort.load()) && ! server.start (0))
                    error = "IMPOSSIBLE D'OUVRIR LE PORT " + juce::String (processor.remotePort.load());
                else
                    error = {};
            }
            else
                server.stop();
            refresh();
        };
        newCodeButton.onClick = [this]
        {
            processor.remoteCode.store (juce::Random::getSystemRandom().nextInt (juce::Range<int> (1000, 10000)));
            refresh();
        };
        urlLabel.setFont (monoFont (15.0f, true));
        urlLabel.setColour (juce::Label::textColourId, colours::text);
        urlLabel.setJustificationType (juce::Justification::topLeft);
        urlLabel.setMinimumHorizontalScale (0.5f);
        addAndMakeVisible (urlLabel);
        codeLabel.setFont (monoFont (40.0f, true));
        codeLabel.setColour (juce::Label::textColourId, colours::highlight);
        codeLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (codeLabel);
        stateLabel.setFont (monoFont (12.0f, true));
        stateLabel.setColour (juce::Label::textColourId, colours::textDim);
        stateLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (stateLabel);
        addChildComponent (qr);
        setSize (640, 470);
        refresh();
        startTimerHz (2);
    }
    ~RemotePage() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        if (! qrArea.isEmpty())
        {
            g.setColour (colours::outlineStrong);
            g.drawRect (qrArea.expanded (1));
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        help.setBounds (r.removeFromBottom (52));
        r.removeFromBottom (12);
        const bool on = server.isRunning();
        if (! on)
        {
            qrArea = {};
            auto top = r.removeFromTop (40);
            enableButton.setBounds (top.removeFromLeft (300));
            r.removeFromTop (20);
            steps.setBounds (r.removeFromTop (130));
            r.removeFromTop (6);
            urlLabel.setBounds (r.removeFromTop (24)); // erreur éventuelle
            codeLabel.setBounds (r.removeFromTop (50));
            stateLabel.setBounds (r.removeFromTop (22));
            return;
        }
        // Activée : le QR code à gauche, le code et les réglages à droite
        auto qrSide = juce::jmin (r.getHeight(), r.getWidth() / 2);
        qrArea = r.removeFromLeft (qrSide).withSizeKeepingCentre (qrSide, qrSide);
        qr.setBounds (qrArea);
        r.removeFromLeft (20);
        codeLabel.setBounds (r.removeFromTop (50));
        stateLabel.setBounds (r.removeFromTop (22));
        r.removeFromTop (10);
        urlLabel.setBounds (r.removeFromTop (60));
        r.removeFromTop (10);
        auto line = [&r] { auto l = r.removeFromTop (30); r.removeFromTop (8); return l; };
        if (nextAddressButton.isVisible())
            nextAddressButton.setBounds (line());
        newCodeButton.setBounds (line());
        enableButton.setBounds (line());
    }

private:
    void refresh()
    {
        const bool on = server.isRunning();
        enableButton.setButtonText (on ? "ARRÊTER LA TÉLÉCOMMANDE"_fr : "ACTIVER LA TÉLÉCOMMANDE"_fr);
        enableButton.setToggleState (on, juce::dontSendNotification);
        steps.setVisible (! on);
        codeLabel.setText ("CODE " + juce::String (processor.remoteCode.load()), juce::dontSendNotification);
        if (on)
        {
            // La plus probable d'abord (box wifi : 192.168...) ; ADRESSE SUIVANTE fait tourner la liste
            auto urls = server.urls();
            if (! urls.isEmpty())
            {
                const int first = urlIndex % urls.size();
                juce::StringArray rotated;
                for (int i = 0; i < urls.size(); ++i)
                    rotated.add (urls[(first + i) % urls.size()]);
                urls = rotated;
            }
            urlLabel.setText (urls.isEmpty() ? "AUCUN RÉSEAU (wifi connecté ?)"_fr : urls[0], juce::dontSendNotification);
            urlLabel.setColour (juce::Label::textColourId, urls.isEmpty() ? juce::Colour (0xffffb020) : colours::text);
            qr.setText (urls.isEmpty() ? juce::String() : urls[0]);
            qr.setVisible (! urls.isEmpty());
            nextAddressButton.setVisible (urls.size() > 1);
            newCodeButton.setVisible (true);
        }
        else
        {
            qr.setText ({});
            qr.setVisible (false);
            nextAddressButton.setVisible (false);
            newCodeButton.setVisible (false);
            urlLabel.setText (error, juce::dontSendNotification);
            urlLabel.setColour (juce::Label::textColourId, juce::Colour (0xffff3b5c));
        }
        resized();
        repaint();
        timerCallback();
    }
    void timerCallback() override
    {
        const auto text = server.isRunning() ? "ACTIVÉE  -  "_fr + juce::String (server.requests.load()) + " REQUÊTES REÇUES"_fr
                                             : juce::String ("ARRÊTÉE"_fr);
        if (text != stateLabel.getText())
            stateLabel.setText (text, juce::dontSendNotification);
        stateLabel.setColour (juce::Label::textColourId, server.isRunning() ? colours::accentBright : colours::textDim);
    }

    PrismAudioProcessor& processor;
    RemoteServer& server;
    juce::Label steps, help, urlLabel, codeLabel, stateLabel;
    QrView qr;
    juce::Rectangle<int> qrArea;
    juce::TextButton enableButton, newCodeButton { "NOUVEAU CODE" }, nextAddressButton { "ADRESSE SUIVANTE" };
    juce::String error;
    int urlIndex = 0;
};

void launch (juce::Component* content, const juce::String& title)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = title;
    o.dialogBackgroundColour = colours::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}
} // namespace

//==============================================================================
std::vector<bool> makeQr (const juce::String& text, int& size)
{
    size = 0;
    try
    {
        const auto code = qrcodegen::QrCode::encodeText (text.toRawUTF8(), qrcodegen::QrCode::Ecc::MEDIUM);
        size = code.getSize();
        std::vector<bool> out ((size_t) (size * size));
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                out[(size_t) (y * size + x)] = code.getModule (x, y);
        return out;
    }
    catch (...)
    {
        return {};
    }
}

std::vector<CheckLine> runChecks (PrismAudioProcessor& p, juce::AudioDeviceManager* dm, lights::DmxOutput* dmx)
{
    std::vector<CheckLine> out;
    // Son
    {
        CheckLine l { "ENTRÉE AUDIO"_fr, {}, 2 };
        auto* device = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
        if (device == nullptr || device->getActiveInputChannels().isZero())
            l.value = "AUCUNE ENTRÉE CHOISIE"_fr;
        else
        {
            const bool signal = p.features.level.load() > 2.0e-3f;
            l.value = device->getName() + (signal ? "  -  SON REÇU"_fr : "  -  PAS DE SON (la table joue ?)");
            l.level = signal ? 0 : 1;
        }
        out.push_back (l);
    }
    // Tempo
    {
        CheckLine l { "TEMPO", {}, 0 };
        const int src = p.liveSource.load();
        if (src == PrismAudioProcessor::sourceLink)
        {
            const int peers = p.externalClock.load() != nullptr ? p.externalClock.load()->numPeers() : 0;
            l.value = peers > 0 ? "LINK : " + juce::String (peers) + " APPLI(S), " + juce::String (p.liveBpm.load(), 1) + " BPM"
                                : juce::String ("LINK : PERSONNE (Link activé dans rekordbox ? même réseau ?)"_fr);
            l.level = peers > 0 ? 0 : 1;
        }
        else if (src == PrismAudioProcessor::sourceAudio)
        {
            l.value = "AUTO : " + (p.detectedLocked.load() ? juce::String (p.liveBpm.load(), 1) + " BPM CALÉ"_fr : juce::String ("EN ÉCOUTE"_fr));
            l.level = p.detectedLocked.load() ? 0 : 1;
        }
        else
            l.value = "MANUEL : " + juce::String (p.liveBpm.load(), 1) + " BPM (TAP : barre d'espace)";
        out.push_back (l);
    }
    // Lumières
    if (dmx != nullptr)
    {
        CheckLine l { "LUMIÈRES DMX"_fr, {}, 0 };
        const auto snap = dmx->snapshot();
        const auto rig = dmx->getRig();
        using S = lights::DmxOutput::Status;
        const auto count = juce::String ((int) rig.fixtures.size()) + " APPAREIL(S)";
        if (snap.status == S::sending)
            l.value = snap.message.replace (" : ENVOI DMX", " : OK") + ", " + count; // (dit aussi si le boîtier a changé de port)
        else if (snap.status == S::simulator)
        {
            l.value = "SIMULATEUR (aucun boîtier choisi), "_fr + count;
            l.level = 1;
        }
        else
        {
            l.value = snap.message.isNotEmpty() ? snap.message : "BOÎTIER INTROUVABLE"_fr;
            l.level = 2;
        }
        bool overlap = false;
        for (const auto& v : snap.views)
            overlap = overlap || v.overlaps;
        if (overlap)
        {
            l.value << "  -  ADRESSES QUI SE CHEVAUCHENT";
            l.level = juce::jmax (l.level, 1);
        }
        out.push_back (l);
    }
    // MIDI
    {
        CheckLine l { "CONTRÔLEUR MIDI"_fr, {}, 1 };
        juce::StringArray enabled;
        if (dm != nullptr)
            for (const auto& d : juce::MidiInput::getAvailableDevices())
                if (dm->isMidiInputDeviceEnabled (d.identifier))
                    enabled.add (d.name);
        int pads = p.tapMidi.load() != 0 ? 1 : 0;
        for (const auto& a : p.midiActions)
            pads += a.load() != 0 ? 1 : 0;
        if (auto* lp = LaunchpadS::instance(); lp != nullptr && lp->isConnected())
            enabled.add (lp->getDeviceName() + " (MODE LAUNCHPAD)");
        l.value = (enabled.isEmpty() ? juce::String ("AUCUN ACTIVÉ"_fr) : enabled.joinIntoString (", ")) + "  -  " + juce::String (pads)
                  + " PAD(S) APPRIS";
        l.level = enabled.isEmpty() ? 1 : 0;
        out.push_back (l);
    }
    // Écrans
    {
        CheckLine l { "PROJECTEUR", {}, 0 };
        const int screens = juce::Desktop::getInstance().getDisplays().displays.size();
       #if JUCE_MAC
        const juce::String extend = "Réglages Système > Moniteurs"_fr;
       #else
        const juce::String extend = "Windows+P > Étendre"_fr;
       #endif
        l.value = screens > 1 ? juce::String (screens) + " ÉCRANS (PLEIN ÉCRAN : touche F)"_fr : "UN SEUL ÉCRAN (projecteur branché ? "_fr + extend + ")";
        l.level = screens > 1 ? 0 : 1;
        if (p.mappingActive())
            l.value << "  -  MAPPING RÉGLÉ"_fr;
        out.push_back (l);
    }
    // Looks, setlist, sécurité
    {
        int stored = 0;
        for (int i = 1; i <= PrismAudioProcessor::numLooks; ++i)
            stored += p.hasLook (i) ? 1 : 0;
        CheckLine l { "LOOKS", juce::String (stored) + " LOOK(S) MÉMORISÉ(S)"_fr, stored > 0 ? 0 : 1 };
        const int length = p.setlistLength.load();
        if (length > 0)
        {
            int missing = 0;
            for (int i = 0; i < length; ++i)
                missing += p.hasLook (p.setlist[(size_t) i].load()) ? 0 : 1;
            l.value << "  -  SETLIST DE " << length << " ÉTAPE(S)"_fr;
            if (missing > 0)
            {
                l.value << ", " << missing << " SUR UN LOOK VIDE";
                l.level = 1;
            }
        }
        out.push_back (l);
        const bool safe = p.value ("safe") > 0.5f;
        out.push_back ({ "FLASH SAFE", safe ? "ACTIVÉ (3 flashs/s au plus)"_fr : "COUPE : attention au public", safe ? 0 : 1 });
    }
    return out;
}

std::unique_ptr<juce::Component> createStagePanel (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, lights::DmxOutput& d, LiveActions a)
{
    return std::make_unique<StagePanel> (p, dm, d, std::move (a));
}

void showRemotePage (PrismAudioProcessor& p, RemoteServer& r) { launch (new RemotePage (p, r), "PRISM LIVE - Télécommande"_fr); }
std::unique_ptr<juce::Component> createRemotePage (PrismAudioProcessor& p, RemoteServer& r) { return std::make_unique<RemotePage> (p, r); }

void showSetlistEditor (PrismAudioProcessor& p) { launch (new SetlistPage (p), "PRISM LIVE - Setlist"); }
std::unique_ptr<juce::Component> createSetlistPage (PrismAudioProcessor& p) { return std::make_unique<SetlistPage> (p); }

void showCheckPage (PrismAudioProcessor& p, juce::AudioDeviceManager& dm, lights::DmxOutput& d, LiveActions a, bool atStart,
                    std::function<void (bool)> setAtStart)
{
    launch (new CheckPage (p, dm, d, std::move (a), atStart, std::move (setAtStart)), "PRISM LIVE - Vérification"_fr);
}
} // namespace prism::live
