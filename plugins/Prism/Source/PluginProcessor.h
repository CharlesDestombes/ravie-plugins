#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Analyzer.h"

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

/** Une image du dossier : décodée et réduite (pour l'affichage), et sa vignette. */
struct PrismImage
{
    juce::String id; // chemin + date de modification
    juce::Image image, thumbnail;
    juce::String name;
};

/**
    PRISM : visuels qui réagissent au son. Le son traverse le plugin sans aucune modification ;
    le processeur ne fait qu'analyser (kick, hats, bandes) et noter la position d'Ableton.
*/
class PrismAudioProcessor : public juce::AudioProcessor, private juce::Thread
{
public:
    PrismAudioProcessor();
    ~PrismAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Prism"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    prism::Features features;

    // Position d'Ableton : noire au début du dernier bloc, et instant (ms) où on l'a lue
    std::atomic<double> hostPpq { 0.0 }, hostBpm { 120.0 }, hostStampMs { 0.0 };
    std::atomic<bool> hostPlaying { false };

    /** Position estimée maintenant (en noires), extrapolée entre deux blocs audio. */
    double currentPpq() const noexcept;

    /** Derniers échantillons (gauche / droite) pour l'oscilloscope et le spectre. */
    static constexpr int ringSize = 8192;
    std::array<float, ringSize> ringL {}, ringR {};
    std::atomic<int> ringWrite { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    /** Copie les n derniers échantillons (n <= ringSize), du plus ancien au plus récent. */
    void copyRecent (float* left, float* right, int n) const noexcept;

    static constexpr int imageScene = 7, retroScene = 8, textScene = 9, autoScene = 10; // index dans le paramètre "scene"
    static constexpr int numPalettes = 7;
    /** Scène imposée par une note MIDI (C = TUNNEL ... G = IMAGE, G# = retour au réglage, A = RETRO, A# = TEXT) ; -1 = aucune. */
    std::atomic<int> midiScene { -1 };

    // --- Images : un dossier, chargé en tâche de fond. La session ne garde que son chemin. ---
    static constexpr int maxImages = 64, maxImageSide = 1280;
    /** Change de dossier (chaîne vide = aucun) et lance le chargement. */
    void setImageFolder (const juce::String& path);
    juce::String getImageFolder() const;
    /** Recharge le dossier (pour prendre en compte des images ajoutées). */
    void reloadImages();
    std::vector<std::shared_ptr<const PrismImage>> getImages() const;
    std::atomic<int> imageVersion { 0 };
    std::atomic<int> jumpToImage { -1 }; // clic sur une vignette : afficher cette image tout de suite
    enum class FolderStatus { none, loading, ready, missing, empty };
    std::atomic<FolderStatus> folderStatus { FolderStatus::none };
    static bool isImageFile (const juce::File& f);

    // --- Texte libre : affiché comme le logo RΛVIE (scène TEXT, ou par-dessus les autres scènes) ---
    static constexpr int maxTextLength = 40;
    void setText (const juce::String& text);
    juce::String getText() const;
    std::atomic<int> textVersion { 0 }; // change à chaque nouveau texte (la vue redessine sa texture)

private:
    void run() override; // chargement des images
    static std::shared_ptr<PrismImage> loadImageFile (const juce::File& f);

    prism::Analyzer analyzer;
    juce::CriticalSection imageLock;
    std::vector<std::shared_ptr<const PrismImage>> images;
    std::map<juce::String, std::shared_ptr<const PrismImage>> imageCache; // évite de redécoder au rechargement
    juce::String loadingFolder;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismAudioProcessor)
};
