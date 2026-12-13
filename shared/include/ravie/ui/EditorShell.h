#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "RavieLookAndFeel.h"

#include <deque>
#include <memory>

/*
    Coque commune à tous les éditeurs RΛVIE.

    - Bandeau du haut : presets en fichiers (à échanger entre potes), comparaison A/B,
      annuler / rétablir, taille de la fenêtre.
    - Fenêtre redimensionnable : l'éditeur d'origine est dessiné à sa taille de
      conception puis mis à l'échelle (de 60 % à 200 %).

    Tout passe par get/setStateInformation : la coque marche avec n'importe quel
    plugin sans rien savoir de ses paramètres, et capture aussi les motifs, courbes, etc.
*/
namespace ravie::ui
{
/** Réglages globaux de l'utilisateur (taille de fenêtre par plugin...). */
inline juce::PropertiesFile& userSettings()
{
    static juce::PropertiesFile file = []
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "settings";
        o.folderName = "RAVIE";
        o.filenameSuffix = ".xml";
        o.osxLibrarySubFolder = "Application Support";
        return juce::PropertiesFile (o);
    }();
    return file;
}

inline juce::File presetFolder (const juce::String& pluginName)
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("RAVIE").getChildFile ("Presets").getChildFile (pluginName);
}

inline constexpr const char* presetExtension = ".ravie";

//==============================================================================
class PresetStrip : public juce::Component, private juce::Timer
{
public:
    static constexpr int height = 34;

    PresetStrip (juce::AudioProcessor& p, std::function<void (float)> onScale)
        : processor (p), scaleChanged (std::move (onScale))
    {
        for (auto* b : { &prevButton, &nextButton, &saveButton, &aButton, &bButton, &copyButton, &undoButton, &redoButton })
            addAndMakeVisible (b);

        prevButton.setTooltip ("Preset précédent du dossier");
        nextButton.setTooltip ("Preset suivant du dossier");
        saveButton.setTooltip ("Enregistrer les réglages dans un fichier .ravie (à envoyer à tes potes)");
        nameButton.setTooltip ("Choisir un preset, importer un fichier ou ouvrir le dossier");
        aButton.setTooltip ("Mémoire A : clique pour comparer deux réglages");
        bButton.setTooltip ("Mémoire B : clique pour comparer deux réglages");
        copyButton.setTooltip ("Copier la mémoire active dans l'autre");
        undoButton.setTooltip ("Annuler la dernière modification");
        redoButton.setTooltip ("Rétablir");
        scaleBox.setTooltip ("Taille de la fenêtre (tu peux aussi tirer le coin)");

        addAndMakeVisible (nameButton);
        nameButton.onClick = [this] { showPresetMenu(); };
        prevButton.onClick = [this] { stepPreset (-1); };
        nextButton.onClick = [this] { stepPreset (1); };
        saveButton.onClick = [this] { savePreset(); };
        aButton.onClick = [this] { selectSlot (0); };
        bButton.onClick = [this] { selectSlot (1); };
        copyButton.onClick = [this] { slots[(size_t) (1 - activeSlot)] = snapshot(); refreshButtons(); };
        undoButton.onClick = [this] { undo(); };
        redoButton.onClick = [this] { redo(); };

        addAndMakeVisible (scaleBox);
        for (int i = 0; i < numScales; ++i)
            scaleBox.addItem (juce::String (juce::roundToInt (scales[i] * 100)) + " %", i + 1);
        scaleBox.onChange = [this]
        {
            const int i = scaleBox.getSelectedItemIndex();
            if (i >= 0 && scaleChanged)
                scaleChanged (scales[i]);
        };

        current = snapshot();
        stable = current;
        refreshButtons();
        startTimer (350);
        // On écoute la souris sur toute la fenêtre du plug-in : un changement d'état qui arrive
        // sans geste de l'utilisateur (automation d'Ableton) n'entre pas dans l'historique.
        juce::Desktop::getInstance().addGlobalMouseListener (this);
    }

    ~PresetStrip() override
    {
        juce::Desktop::getInstance().removeGlobalMouseListener (this);
        stopTimer();
    }

    void showScale (float s)
    {
        int best = 0;
        for (int i = 0; i < numScales; ++i)
            if (std::abs (scales[i] - s) < std::abs (scales[best] - s))
                best = i;
        scaleBox.setSelectedItemIndex (best, juce::dontSendNotification);
        if (std::abs (scales[best] - s) > 0.01f)
            scaleBox.setText (juce::String (juce::roundToInt (s * 100)) + " %", juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace colours;
        g.fillAll (panel);
        g.setColour (outline);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        g.setFont (monoFont (10.0f, true));
        g.setColour (textDim);
        g.drawText ("PRESET", 16, 0, 60, getHeight(), juce::Justification::centredLeft);
        if (compareVisible)
            g.drawText ("COMPARE", compareLabelX, 0, 70, getHeight(), juce::Justification::centredLeft);
        g.drawText ("HISTORY", historyLabelX, 0, 70, getHeight(), juce::Justification::centredLeft);
        if (sizeLabelX > redoButton.getRight() + 6)
            g.drawText ("SIZE", sizeLabelX, 0, 40, getHeight(), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (0, 5);
        r.removeFromLeft (70);
        prevButton.setBounds (r.removeFromLeft (28));
        // le nom du preset prend la place qui reste (fenêtres étroites : ACIDFILTER, SHRED...)
        const int nameW = juce::jlimit (110, 230, getWidth() - 800);
        nameButton.setBounds (r.removeFromLeft (nameW).reduced (3, 0));
        nextButton.setBounds (r.removeFromLeft (28));
        r.removeFromLeft (4);
        saveButton.setBounds (r.removeFromLeft (64));
        r.removeFromLeft (24);
        if (compareVisible)
        {
            compareLabelX = r.getX();
            r.removeFromLeft (70);
            aButton.setBounds (r.removeFromLeft (30));
            bButton.setBounds (r.removeFromLeft (30).translated (2, 0));
            r.removeFromLeft (6);
            copyButton.setBounds (r.removeFromLeft (70));
            r.removeFromLeft (24);
        }
        historyLabelX = r.getX();
        r.removeFromLeft (70);
        undoButton.setBounds (r.removeFromLeft (64));
        r.removeFromLeft (4);
        redoButton.setBounds (r.removeFromLeft (64));

        auto right = getLocalBounds().reduced (16, 5);
        scaleBox.setBounds (right.removeFromRight (92));
        sizeLabelX = scaleBox.getX() - 42;
    }

    /** Masque la comparaison A / B (Prism Live : sans intérêt pendant un set). Visible par défaut. */
    void setCompareVisible (bool shouldShow)
    {
        compareVisible = shouldShow;
        for (auto* b : { &aButton, &bButton, &copyButton })
            b->setVisible (shouldShow);
        resized();
        repaint();
    }

    /** Appelé par la coque juste après un chargement d'état venu d'ailleurs. */
    void resync() { resyncPending = true; }

    /** Signale un geste de l'utilisateur fait hors souris (tests, raccourcis) : le prochain changement entre dans UNDO. */
    void noteUserEdit() noexcept { lastGestureMs = juce::Time::getMillisecondCounter(); }

private:
    juce::MemoryBlock snapshot() const
    {
        juce::MemoryBlock mb;
        processor.getStateInformation (mb);
        return mb;
    }

    void restore (const juce::MemoryBlock& mb)
    {
        if (mb.getSize() == 0)
            return;
        processor.setStateInformation (mb.getData(), (int) mb.getSize());
        resyncPending = true;
        current = mb;
        stable = mb;
    }

    void noteUserGesture (const juce::MouseEvent& e)
    {
        if (auto* top = getTopLevelComponent())
            if (e.eventComponent != nullptr && (e.eventComponent == top || top->isParentOf (e.eventComponent)))
                lastGestureMs = juce::Time::getMillisecondCounter();
    }
    void mouseDown (const juce::MouseEvent& e) override { noteUserGesture (e); }
    void mouseDrag (const juce::MouseEvent& e) override { noteUserGesture (e); }
    void mouseUp (const juce::MouseEvent& e) override { noteUserGesture (e); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails&) override { noteUserGesture (e); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { noteUserGesture (e); }

    bool userTouchedRecently() const
    {
        return juce::Time::getMillisecondCounter() - lastGestureMs < 1500u;
    }

    /** L'historique garde au plus ~48 Mo (états avec samples) et 60 pas. */
    void trimHistory()
    {
        auto total = [] (const std::deque<juce::MemoryBlock>& d)
        {
            size_t n = 0;
            for (auto& b : d)
                n += b.getSize();
            return n;
        };
        while (undoStack.size() > 60 || (undoStack.size() > 1 && total (undoStack) + total (redoStack) > (size_t) 48 * 1024 * 1024))
            undoStack.pop_front();
    }

    // Historique : on enregistre un pas quand l'état a changé puis est resté stable un instant,
    // pour qu'un geste de potard complet ne compte que pour un seul "annuler".
    void timerCallback() override
    {
        auto now = snapshot();
        if (resyncPending)
        {
            resyncPending = false;
            current = now;
            stable = now;
            return;
        }
        if (now != stable)
        {
            stable = std::move (now);
            if (userTouchedRecently())
                changedByUser = true;
            return;
        }
        if (stable != current)
        {
            // Changement venu d'ailleurs (automation, contrôleur MIDI mappé) : on suit sans l'empiler
            if (changedByUser || userTouchedRecently())
            {
                undoStack.push_back (current);
                trimHistory();
                redoStack.clear();
                dirty = true;
            }
            changedByUser = false;
            current = stable;
            refreshButtons();
        }
    }

    void undo()
    {
        if (undoStack.empty())
            return;
        redoStack.push_back (current);
        trimHistory();
        auto prev = undoStack.back();
        undoStack.pop_back();
        restore (prev);
        refreshButtons();
    }

    void redo()
    {
        if (redoStack.empty())
            return;
        undoStack.push_back (current);
        trimHistory();
        auto next = redoStack.back();
        redoStack.pop_back();
        restore (next);
        refreshButtons();
    }

    void selectSlot (int slot)
    {
        if (slot == activeSlot)
        {
            refreshButtons();
            return;
        }
        slots[(size_t) activeSlot] = snapshot();
        activeSlot = slot;
        if (slots[(size_t) slot].getSize() > 0)
            restore (slots[(size_t) slot]);
        else
            slots[(size_t) slot] = snapshot(); // première visite : B part de A
        refreshButtons();
    }

    juce::Array<juce::File> presetFiles() const
    {
        auto files = presetFolder (processor.getName()).findChildFiles (juce::File::findFiles, false, juce::String ("*") + presetExtension);
        files.sort();
        return files;
    }

    bool loadPresetFile (const juce::File& f)
    {
        juce::MemoryBlock mb;
        if (! f.loadFileAsData (mb) || mb.getSize() == 0)
            return false;
        // Les presets sont des états de plugin normaux : on vérifie juste qu'ils viennent du bon plugin.
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
            if (xml->hasAttribute ("ravieplugin") && xml->getStringAttribute ("ravieplugin") != processor.getName())
                return false;
        undoStack.push_back (snapshot());
        redoStack.clear();
        trimHistory();
        restore (mb);
        currentFile = f;
        dirty = false;
        refreshButtons();
        return true;
    }

    void stepPreset (int dir)
    {
        auto files = presetFiles();
        if (files.isEmpty())
        {
            showPresetMenu();
            return;
        }
        int idx = files.indexOf (currentFile);
        idx = idx < 0 ? (dir > 0 ? 0 : files.size() - 1) : (idx + dir + files.size()) % files.size();
        loadPresetFile (files[idx]);
    }

    void savePreset()
    {
        auto folder = presetFolder (processor.getName());
        folder.createDirectory();
        const auto suggestion = currentFile.existsAsFile() ? currentFile : folder.getChildFile (juce::String ("Mon preset") + presetExtension);
        chooser = std::make_unique<juce::FileChooser> ("Enregistrer le preset", suggestion, juce::String ("*") + presetExtension);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, safe = juce::Component::SafePointer<PresetStrip> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr)
                                      return;
                                  auto f = fc.getResult();
                                  if (f == juce::File())
                                      return;
                                  f = f.withFileExtension (presetExtension);
                                  writePreset (f);
                              });
    }

    void writePreset (const juce::File& f)
    {
        auto mb = snapshot();
        // On marque le fichier avec le nom du plugin pour refuser un preset HAMMER chargé dans STROBE.
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
        {
            xml->setAttribute ("ravieplugin", processor.getName());
            mb.reset();
            juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        }
        if (f.replaceWithData (mb.getData(), mb.getSize()))
        {
            currentFile = f;
            dirty = false;
            refreshButtons();
        }
    }

    void showPresetMenu()
    {
        juce::PopupMenu menu;
        const auto files = presetFiles();
        if (files.isEmpty())
            menu.addItem (-1, "(aucun preset enregistré)", false);
        for (int i = 0; i < files.size(); ++i)
            menu.addItem (i + 1, files[i].getFileNameWithoutExtension(), true, files[i] == currentFile);
        menu.addSeparator();
        menu.addItem (1000, "Importer un fichier .ravie...");
        menu.addItem (1001, "Ouvrir le dossier des presets");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nameButton),
                            [this, files, safe = juce::Component::SafePointer<PresetStrip> (this)] (int result)
                            {
                                if (safe == nullptr || result <= 0)
                                    return;
                                if (result <= files.size())
                                    loadPresetFile (files[result - 1]);
                                else if (result == 1000)
                                    importPreset();
                                else if (result == 1001)
                                {
                                    auto folder = presetFolder (processor.getName());
                                    folder.createDirectory();
                                    folder.startAsProcess();
                                }
                            });
    }

    void importPreset()
    {
        chooser = std::make_unique<juce::FileChooser> ("Importer un preset", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"),
                                                       juce::String ("*") + presetExtension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, safe = juce::Component::SafePointer<PresetStrip> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || fc.getResult() == juce::File())
                                      return;
                                  const auto src = fc.getResult();
                                  auto folder = presetFolder (processor.getName());
                                  folder.createDirectory();
                                  auto dst = folder.getChildFile (src.getFileName());
                                  if (src != dst)
                                      src.copyFileTo (dst);
                                  if (! loadPresetFile (dst))
                                  {
                                      dst.deleteFile();
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset refusé",
                                                                              "Ce fichier vient d'un autre plugin RAVIE.");
                                  }
                              });
    }

    void refreshButtons()
    {
        undoButton.setEnabled (! undoStack.empty());
        redoButton.setEnabled (! redoStack.empty());
        const auto on = colours::accent, off = colours::panelLight;
        aButton.setColour (juce::TextButton::buttonColourId, activeSlot == 0 ? on : off);
        bButton.setColour (juce::TextButton::buttonColourId, activeSlot == 1 ? on : off);
        copyButton.setButtonText (activeSlot == 0 ? "A > B" : "B > A");
        juce::String name = currentFile.existsAsFile() ? currentFile.getFileNameWithoutExtension() : juce::String ("INIT / SESSION");
        if (dirty && currentFile.existsAsFile())
            name << " *";
        nameButton.setButtonText (name);
    }

    juce::AudioProcessor& processor;
    std::function<void (float)> scaleChanged;

    juce::TextButton prevButton { "<" }, nextButton { ">" }, nameButton, saveButton { "SAVE" },
        aButton { "A" }, bButton { "B" }, copyButton { "A > B" }, undoButton { "UNDO" }, redoButton { "REDO" };
    juce::ComboBox scaleBox;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::MemoryBlock current, stable;
    std::deque<juce::MemoryBlock> undoStack, redoStack;
    std::array<juce::MemoryBlock, 2> slots;
    int activeSlot = 0;
    bool resyncPending = false, dirty = false, compareVisible = true, changedByUser = false;
    juce::uint32 lastGestureMs = 0;
    juce::File currentFile;
    int compareLabelX = 0, historyLabelX = 0, sizeLabelX = 0;

    static constexpr int numScales = 6;
    static constexpr float scales[numScales] = { 0.75f, 0.9f, 1.0f, 1.25f, 1.5f, 2.0f };
};

//==============================================================================
/** Éditeur hôte : bandeau de presets + éditeur d'origine mis à l'échelle. */
template <typename Inner>
class EditorShell : public juce::AudioProcessorEditor
{
public:
    template <typename Proc>
    explicit EditorShell (Proc& p)
        : juce::AudioProcessorEditor (p),
          inner (std::make_unique<Inner> (p)),
          strip (p, [this] (float s) { applyScale (s, true); })
    {
        setLookAndFeel (&lnf);
        designW = inner->getWidth();
        designH = inner->getHeight() + PresetStrip::height;

        content.addAndMakeVisible (strip);
        content.addAndMakeVisible (*inner);
        strip.setBounds (0, 0, designW, PresetStrip::height);
        inner->setTopLeftPosition (0, PresetStrip::height);
        content.setSize (designW, designH);
        addAndMakeVisible (content);

        const float saved = (float) userSettings().getDoubleValue (scaleKey(), 1.0);
        const float s = juce::jlimit (minScale, maxScale, saved);
        setResizable (true, true);
        setResizeLimits (juce::roundToInt (designW * minScale), juce::roundToInt (designH * minScale),
                         juce::roundToInt (designW * maxScale), juce::roundToInt (designH * maxScale));
        if (auto* c = getConstrainer())
            c->setFixedAspectRatio ((double) designW / (double) designH);
        setSize (juce::roundToInt (designW * s), juce::roundToInt (designH * s));
        strip.showScale (s);
    }

    ~EditorShell() override { setLookAndFeel (nullptr); }

    Inner& getInner() { return *inner; }

    /** Sans le bandeau de presets (Prism Live : les LOOKS et la sauvegarde automatique le remplacent,
        et la fenêtre de l'appli se met déjà à l'échelle). La coque reste alors à 100 % (l'appli met
        à l'échelle elle-même) et ne touche plus à la taille enregistrée du plug-in dans Ableton. */
    void hidePresetStrip()
    {
        strip.setVisible (false);
        inner->setTopLeftPosition (0, 0);
        appScaled = true;
        followInner();
    }

    /** L'éditeur a changé de taille (VUE LIVE, disposition PAYSAGE de Prism Live) : la coque suit. */
    void followInner()
    {
        designW = inner->getWidth();
        designH = inner->getHeight() + (strip.isVisible() ? PresetStrip::height : 0);
        content.setSize (designW, designH);
        if (auto* c = getConstrainer())
            c->setFixedAspectRatio ((double) designW / (double) designH);
        setResizeLimits (juce::roundToInt (designW * minScale), juce::roundToInt (designH * minScale),
                         juce::roundToInt (designW * maxScale), juce::roundToInt (designH * maxScale));
        if (appScaled)
            setSize (designW, designH);
        else
            setSize (getWidth(), juce::roundToInt (getWidth() * (double) designH / (double) designW));
    }

    void paint (juce::Graphics& g) override { g.fillAll (colours::background); }

    void resized() override
    {
        const float s = (float) getWidth() / (float) designW;
        content.setTransform (juce::AffineTransform::scale (s));
        strip.showScale (s);
        if (! appScaled && std::abs (s - lastSaved) > 0.005f)
        {
            lastSaved = s;
            userSettings().setValue (scaleKey(), (double) s);
            userSettings().saveIfNeeded();
        }
    }

private:
    void applyScale (float s, bool)
    {
        s = juce::jlimit (minScale, maxScale, s);
        setSize (juce::roundToInt (designW * s), juce::roundToInt (designH * s));
    }

    juce::String scaleKey() const { return "scale_" + processor.getName().removeCharacters (" "); }

    static constexpr float minScale = 0.6f, maxScale = 2.0f;

    RavieLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    juce::Component content;
    std::unique_ptr<Inner> inner;
    PresetStrip strip;
    int designW = 800, designH = 600;
    float lastSaved = -1.0f;
    bool appScaled = false; // Prism Live : toujours 100 %, l'appli met à l'échelle
};
} // namespace ravie::ui
