#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/SegmentedChoice.h>

#include "PluginProcessor.h"
#include "Visuals.h"

/** Look & feel RΛVIE + barres de valeur compactes (réglages du calque). */
class PrismLookAndFeel : public ravie::ui::RavieLookAndFeel
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                           float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

/** Vignettes des images du dossier ; clic = afficher cette image tout de suite. */
class ImageStrip : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    ImageStrip (PrismAudioProcessor& p, std::function<int()> shown) : processor (p), shownIndex (std::move (shown)) { startTimerHz (10); }
    ~ImageStrip() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Défilement (pixels) : la bande glisse à gauche et à droite quand toutes les vignettes ne tiennent pas. */
    float getScroll() const noexcept { return scroll; }
    void scrollTo (float x);
    float maxScroll() const;

private:
    void timerCallback() override;
    juce::Rectangle<float> cellBounds (int index) const; // position dans la bande entière (avant défilement)
    juce::Rectangle<float> arrowBounds (bool right) const;
    int cellAt (juce::Point<float> p) const;
    void revealCell (int index);
    PrismAudioProcessor& processor;
    std::function<int()> shownIndex;
    std::vector<std::shared_ptr<const PrismImage>> images;
    int seenVersion = -1, lastShown = -2, hovered = -1, seenFolder = 0;
    float scroll = 0.0f, dragStartScroll = 0.0f;
    bool dragging = false;
};

/** Les 8 looks de la banque affichée (A : 1 à 8, B : 9 à 16) : clic = rappeler (ou mémoriser si l'emplacement
    est vide), clic droit = menu, survol = aperçu (Prism Live). */
class LookStrip : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit LookStrip (PrismAudioProcessor& p) : processor (p) { startTimerHz (10); }
    ~LookStrip() override { stopTimer(); processor.hoverLook.store (0); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** Banque affichée (0 = A, 1 = B) ; suit la banque du look actif quand il change. */
    int shownBank = 0;
    void showBank (int bank) { shownBank = juce::jlimit (0, 1, bank); lastSignature.clear(); repaint(); }
    /** Prism Live : les 16 looks d'un coup (banque A en haut, B en bas), comme le mode SCÈNE et le Launchpad. */
    bool bothBanks = false;

private:
    void timerCallback() override;
    juce::Rectangle<float> cellBounds (int cell) const;
    int slotAt (juce::Point<float> p) const;
    int numCells() const { return bothBanks ? PrismAudioProcessor::numLooks : PrismAudioProcessor::looksPerBank; }
    int slotForCell (int cell) const { return bothBanks ? cell : shownBank * PrismAudioProcessor::looksPerBank + cell; }
    PrismAudioProcessor& processor;
    juce::String lastSignature;
    int seenActive = -1;
};

/** Voyants KICK / HATS et énergie des 5 bandes (ce que PRISM entend). */
class MeterView : public juce::Component, private juce::Timer
{
public:
    explicit MeterView (PrismAudioProcessor& p) : processor (p) { startTimerHz (30); }
    ~MeterView() override { stopTimer(); }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    PrismAudioProcessor& processor;
    uint32_t seenKicks = 0, seenHats = 0;
    float kickLed = 0.0f, hatLed = 0.0f;
};

/**
    Raccourcis clavier pour jouer en live (fenêtre du plugin et plein écran).
    Renvoie vrai si la touche a servi ; feedback = ce qui a changé (ex. « SPEED 55 % »).
*/
bool handlePrismShortcut (PrismAudioProcessor& p, const juce::KeyPress& key, juce::String& feedback);
/** Appli autonome, clavier verrouillé : vrai si la touche doit être ignorée (tout sauf espace, Entrée, B,
    les touches F1-F12 et les raccourcis avec Ctrl / Cmd / Alt). */
bool prismKeyLocked (const PrismAudioProcessor& p, const juce::KeyPress& key);
/** Police intégrée (JetBrains Mono) pour tout Prism : à appeler avant de créer l'interface. */
void prismUseEmbeddedFont();
/** Message affiché quand une touche est bloquée par le verrou. */
juce::String prismKeyLockedMessage();
/** Aide des raccourcis, affichée dans l'interface. */
extern const juce::String prismShortcutHelp;

/** Windows : fenêtre dessinée par le rendu logiciel (GDI) au lieu de Direct2D, pour les fenêtres de
    Prism Live qui contiennent une vue OpenGL (sans effet ailleurs). */
void useSoftwareRenderer (juce::Component& window);

/** Fenêtre sans bordure qui couvre tout un écran (vidéoprojecteur, 2e écran). Échap ou double-clic = fermer. */
class StageWindow : public juce::Component
{
public:
    StageWindow (PrismAudioProcessor& p, juce::Rectangle<int> screenArea, std::function<void()> onClose);
    ~StageWindow() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    prism::VisualView view;

private:
    PrismAudioProcessor& processor;
    std::function<void()> closeCallback;
};

class PrismAudioProcessorEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit PrismAudioProcessorEditor (PrismAudioProcessor&);
    ~PrismAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    prism::VisualView& getView() { return view; }

    /** Prism Live, VUE LIVE : sans les lignes de préparation (IMAGES / CLIPS, EFFETS, TEXTE, RACCOURCIS).
        L'interface est moins haute : sur un portable, elle est moins réduite et les textes restent lisibles. */
    void setCompact (bool shouldBeCompact);
    bool isCompact() const noexcept { return compact; }
    static constexpr int fullHeight = 1078, compactHeight = 1078 - 338;

    /** Prism Live, disposition PAYSAGE : les mêmes cadres sur trois rangées larges au lieu de cinq
        (l'image en haut à gauche, IMAGES / CLIPS à côté...). Sur un écran large (portable 16:9), l'interface
        est bien moins réduite. Taille au moins wideWidth x wideHeight : la place en plus agrandit l'image.
        La VUE LIVE garde sa disposition (elle n'a déjà que trois rangées). */
    void setWideLayout (bool shouldBeWide, int width = wideWidth, int height = wideHeight);
    bool isWideLayout() const noexcept { return wide; }
    static constexpr int classicWidth = 1280, wideWidth = 1650, wideHeight = 786;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }

private:
    void timerCallback() override;
    void openStage();
    void closeStage();
    void refreshScreens();
    /** Projecteur débranché pendant le plein écran : l'image est retirée (sinon Windows la ramène sur
        l'écran du portable, par-dessus tout) ; elle repart sur le projecteur quand il revient. */
    void watchStageScreen();

    void chooseFolder();
    void showFeedback (const juce::String& text);
    void showStageOptions();
    void updateStageOptionsButton();
    void toggleRecording();
    void chooseVideoFile();
    void updateVideoPanel();

    PrismAudioProcessor& processor;
    PrismLookAndFeel lookAndFeel;
    prism::VisualView view;
    MeterView meters;
    ravie::ui::SegmentedChoice sceneSelector;
    ravie::ui::Choice autoChoice, paletteChoice;
    ravie::ui::Knob sensKnob, speedKnob, trailsKnob, intensityKnob, hueKnob, bandsKnob;
    ravie::ui::Toggle safeToggle;
    juce::ComboBox screenBox;
    juce::Label screenLabel, nowLabel;
    juce::TextButton stageButton { "PLEIN ECRAN" };
    juce::TextButton stageOptionsButton { "AUTO" }; // qualité et fenêtre du plein écran
    std::unique_ptr<StageWindow> stage;
    bool compact = false;
    bool wide = false; // disposition PAYSAGE (Prism Live)
    int wideW = wideWidth, wideH = wideHeight;
    void applyLayoutSize();
    juce::Array<juce::Component::SafePointer<juce::Component>> compactHidden; // cachés par la VUE LIVE
    juce::Rectangle<int> stageArea; // écran du plein écran
    bool stageLost = false;          // plein écran retiré parce que son écran a disparu

    // Images
    ImageStrip strip;
    juce::TextButton folderButton { "DOSSIER..." }, reloadButton { "RECHARGER" }, clearButton { "RETIRER" };
    juce::Label folderLabel;
    ravie::ui::Toggle cameraToggle; // CAMERA : le flux en direct à la place des images
    struct CameraBox : juce::ComboBox
    {
        std::function<void()> onOpen; // la liste des caméras est relue quand on ouvre le menu
        void showPopup() override
        {
            if (onOpen)
                onOpen();
            juce::ComboBox::showPopup();
        }
    };
    CameraBox cameraBox;
    juce::StringArray shownCameraNames;
    int cameraBoxTicks = 0;
    void refreshCameraBox (bool rescan);
    ravie::ui::Choice fxChoice, changeChoice, fitChoice, imageChoice;
    ravie::ui::Choice folderChoice; // SOUS-DOSSIER : menu rempli avec les noms des sous-dossiers chargés
    juce::StringArray shownFolderNames;
    bool folderChoiceFilled = false;
    void refreshFolderChoice();
    ravie::ui::Toggle overlayToggle;
    ravie::ui::Choice mosGridChoice, mosMoveChoice; // MOSAIC : réglages de la grille
    ravie::ui::Toggle mosMirrorToggle;
    juce::Label mosaicLabel;
    ravie::ui::Choice clipSpeedChoice, clipCutChoice, blendChoice; // CLIPS : vitesse, coupes ; mélange du calque
    juce::Label clipsLabel;
    juce::Slider tintBar { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tintAttachment;
    // COULEUR : effet (N&B, SEPIA, NEGATIF, DUOTONE), saturation et contraste des images et clips
    juce::Label colourLabel;
    ravie::ui::Choice colourFxChoice;
    juce::Slider satBar { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, contrastBar { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> satAttachment, contrastAttachment;
    // BLUR : flou des images et clips (MOTION, KICK, BASS)
    juce::Label blurLabel;
    ravie::ui::Choice blurModeChoice;
    juce::Slider blurBar { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> blurAttachment;
    juce::Slider overlaySize { juce::Slider::LinearBar, juce::Slider::TextBoxLeft }, overlayOpacity { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    juce::Slider fadeBar { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sizeAttachment, opacityAttachment, fadeAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;

    // Texte libre + aide des raccourcis
    juce::TextEditor textBox;
    ravie::ui::Toggle textOverToggle;
    juce::ComboBox lineBox;
    ravie::ui::Choice bounceChoice; // BOUNCE : logo, texte ou image qui rebondit
    ravie::ui::Choice laserFigChoice; // LASERS : figure choisie ou AUTO
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> lineAttachment;

    // Looks (+ banque affichée) et aperçu du look suivant (Prism Live)
    LookStrip looks;
    juce::TextButton bankA { "A" }, bankB { "B" };
    std::unique_ptr<prism::VisualView> preview;
    juce::Label previewLabel;
    ravie::ui::Choice transitionChoice;
    juce::TextButton lookOffButton { "OFF" }, lookEditButton { "EDITER" };
    // LOOKS AUTO (Prism Live) : les looks s'enchaînent tout seuls toutes les N mesures et au drop
    juce::TextButton autoLooksButton { "LOOKS AUTO" };
    juce::ComboBox autoLooksBox;
    int seenAutoLooksStops = 0;
    juce::Label lookHelp;

    // Vidéo
    juce::TextButton recButton { "REC" }, exportButton { "EXPORTER MP4..." };
    juce::Label videoStatus;
    juce::ComboBox formatBox, fpsBox;
    std::unique_ptr<juce::FileChooser> videoChooser;
    juce::Label keysLabel;
    juce::String feedbackText;
    double feedbackUntil = 0.0;
    // Prism Live : images par seconde affichées (dans nowLabel)
    const StageWindow* fpsStage = nullptr;
    int fpsFrames = 0, fpsShown = -1;
    double fpsTime = 0.0;
    bool focusTaken = false;

    juce::Rectangle<int> viewPanel, scenePanel, reactPanel, stagePanel, meterPanel, imagesPanel, imageFxPanel, textPanel, keysPanel, looksPanel, videoPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismAudioProcessorEditor)
};
