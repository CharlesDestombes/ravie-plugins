#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Advice.h"
#include "Analyzer.h"
#include "Loudness.h"
#include "Masking.h"
#include "Monitor.h"

/** Une piste de référence chargée en mémoire (déjà rééchantillonnée au taux de l'hôte). */
struct ReferenceTrack
{
    juce::String name;
    juce::File file;
    juce::AudioBuffer<float> audio;
    double sampleRate = 48000.0;
    std::vector<float> overview; // crêtes pour l'affichage (1000 cases)
};

struct Platform
{
    juce::String name;
    float target;
};

class VerdictAudioProcessor : public juce::AudioProcessor
{
public:
    VerdictAudioProcessor();
    ~VerdictAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Verdict"; }
    bool acceptsMidi() const override { return false; }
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

    // --- Mesures (écrites par l'audio, lues par l'interface) ---
    std::atomic<float> momentary { -120.0f }, shortTerm { -120.0f }, integrated { -120.0f }, lra { 0.0f };
    std::atomic<float> maxMomentary { -120.0f }, maxShortTerm { -120.0f }, truePeak { -120.0f }, samplePeak { -120.0f };
    std::atomic<float> psr { -120.0f }; // PUNCH : crête des 3 dernières secondes - short term (dB)
    std::atomic<bool> exporting { false };
    std::array<std::atomic<float>, 600> shortTermHistory {}; // 60 s à 10 Hz
    std::atomic<int> historyWrite { 0 };
    std::array<std::atomic<float>, 1200> songMap {}; // short term par seconde de morceau (20 min)
    std::atomic<int> songLength { 0 };

    // Vectorscope : FIFO d'échantillons (décimés) lue par l'interface
    juce::AbstractFifo scopeFifo { 4096 };
    std::array<std::array<float, 4096>, 2> scopeData {};

    verdict::Analyzer analyzer;
    verdict::MaskingAnalyzer masking; // kick / basse : cette piste contre l'entrée sidechain
    void resetAnalysis() { resetRequested.store (true); analyzer.requestReset(); }

    // --- Références (4 emplacements, une seule écoutée / analysée à la fois) ---
    static constexpr int numRefSlots = 4;
    /** Charge un fichier dans un emplacement (-1 = l'emplacement actif). */
    void loadReference (const juce::File& file, int slot = -1);
    void selectReference (int slot);
    int getActiveSlot() const noexcept { return activeSlot.load(); }
    juce::String getSlotName (int slot) const { const juce::ScopedLock sl (dataLock); return slotNames[(size_t) slot]; }
    ReferenceTrack* getReference() const noexcept { return currentRef.load(); }
    std::atomic<float> regionStart { 0.0f }, regionEnd { 1.0f };
    std::atomic<double> refPosition { 0.0 };
    void analyseRegion();
    verdict::TonalProfile getReferenceProfile() const { const juce::ScopedLock sl (dataLock); return refProfile; }
    std::atomic<float> refGainDb { 0.0f }, refLufs { -120.0f };
    std::atomic<int> refVersion { 0 }, busyJobs { 0 };
    juce::String getStatus() const { const juce::ScopedLock sl (dataLock); return status; }

    // --- Profils de genre ---
    void buildProfile (const juce::Array<juce::File>& files, const juce::File& saveTo);
    bool loadProfile (const juce::File& file);
    verdict::TonalProfile getGenreProfile() const { const juce::ScopedLock sl (dataLock); return genreProfile; }
    juce::String getProfileName() const { const juce::ScopedLock sl (dataLock); return profileName; }
    static juce::File profileFolder();
    /** Photo du mix actuel, enregistrée comme profil pour comparer les versions. */
    juce::File snapshotMix();

    /** La cible de comparaison choisie (référence ou profil). */
    verdict::TonalProfile getTarget() const;

    // --- Plateformes (valeurs réglables) ---
    std::vector<Platform> getPlatforms() const { const juce::ScopedLock sl (dataLock); return platforms; }
    void setPlatformTarget (int index, float lufs);

    juce::String trackName { "MA TRACK" };

    /** Fenêtre flottante de VERDICT (créée par l'interface, thread de l'interface uniquement).
        Elle appartient au processeur pour survivre à la fermeture de la fenêtre du plug-in par Ableton. */
    std::unique_ptr<juce::Component> floatingWindow;

private:
    void setStatus (const juce::String& s) { const juce::ScopedLock sl (dataLock); status = s; }
    static void writeProfile (const verdict::TonalProfile& profile, const juce::File& file);
    static std::unique_ptr<ReferenceTrack> readFile (const juce::File& file, double targetRate);

    double sampleRate = 48000.0;
    int maxBlock = 512;
    verdict::LoudnessMeter meter;
    verdict::Monitor monitor;
    std::unique_ptr<juce::dsp::Oversampling<float>> tpOversampler;
    juce::AudioBuffer<float> tpBuffer;
    std::atomic<bool> resetRequested { false };
    float refGainSmooth = 1.0f, listenMix = 0.0f;
    int scopeDecimate = 0;
    bool wasPlaying = false, hostKnowsTransport = false;
    double lastHostSec = 0.0, syncAnchorSec = 0.0;

    std::atomic<ReferenceTrack*> currentRef { nullptr };
    std::vector<std::unique_ptr<ReferenceTrack>> refStore; // garde les anciennes références en vie
    std::array<ReferenceTrack*, numRefSlots> slotTracks {}; // thread de l'interface
    std::array<juce::File, numRefSlots> slotFiles;
    std::array<juce::String, numRefSlots> slotNames;
    std::array<float, numRefSlots> slotStart {}, slotEnd { 1.0f, 1.0f, 1.0f, 1.0f };
    std::atomic<int> activeSlot { 0 };
    std::array<float, 30> punchPeaks {}; // crêtes par 100 ms
    int punchWrite = 0;
    float punchAcc = 0.0f;
    juce::ThreadPool jobs { 1 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true); // pour les callAsync

    mutable juce::CriticalSection dataLock;
    verdict::TonalProfile refProfile, genreProfile;
    juce::String profileName { "AUCUN" }, status;
    juce::File profileFile;
    std::vector<Platform> platforms;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerdictAudioProcessor)
};
