#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/Declick.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/ui/FactoryPresets.h>

#include "StabVoice.h"

#include <array>
#include <atomic>

/*
    STAB : échantillonneur de stabs et de voix rave années 90.
    9 sons intégrés (fabriqués par synthèse) ou ton WAV, joués au clavier en REPITCH (comme un vieil
    Akai : plus aigu = plus court) ou en STRETCH (hauteur et durée séparées, grain métallique d'époque),
    mémoire d'accord (une touche = un accord), couleur 12 / 8 bits.
*/
class StabAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int maxVoices = 24;
    static constexpr int numShownVoices = 8;

    StabAudioProcessor();
    ~StabAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Stab"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return (int) factoryPresets().size(); }
    int getCurrentProgram() override { return juce::jmax (0, presetIndex.load()); }
    void setCurrentProgram (int index) override { loadFactoryPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static const std::vector<ravie::ui::FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);

    /** Ton sample (WAV, AIFF, FLAC ; 10 s max, ramené à -1 dBFS). Choisit aussi la source USER WAV. */
    bool loadUserFile (const juce::File& file);
    bool loadUserData (const juce::MemoryBlock& fileData, const juce::String& name);
    void clearUser();
    juce::String getUserName() const;

    /** Sample de la source choisie (pour l'affichage ; nullptr si USER sans fichier). */
    stab::SamplePtr getSourceSample (int source) const;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> presetIndex { -1 };

    // --- Affichage ---
    std::array<std::atomic<float>, numShownVoices> voicePositions {}; // -1 = voix libre
    std::atomic<int> lastSlice { -1 }; // dernière tranche jouée (SLICE)
    std::atomic<int> activeVoices { 0 }, lastNote { -1 };
    std::atomic<uint32_t> userVersion { 0 };

    // --- LEARN : joue un accord au clavier, il devient le choix LEARNED du menu CHORD ---
    static constexpr int maxLearnNotes = 7;
    void startLearn() noexcept { learnRequest.store (true); }
    void cancelLearn() noexcept { learnRequest.store (false); learning.store (false); }
    bool learnRequestPending() const noexcept { return learnRequest.load(); }
    std::atomic<bool> learning { false }, learnDone { false };
    std::atomic<uint64_t> learned { 0 }; // octet 0 = nombre de notes, puis un octet par intervalle (demi-tons au-dessus de la plus grave)
    juce::String learnedText() const;

private:
    void handleMidi (const juce::MidiMessage& m, const stab::SamplePtr& sample);
    void noteOn (int key, float velocity, const stab::SamplePtr& sample);
    void noteOff (int key);
    stab::VoiceSettings readSettings() const;
    double voiceSemitones (const stab::Voice& v) const;
    struct ChordNotes
    {
        std::array<int, 8> v {};
        int n = 0;
        void push_back (int x) noexcept { if (n < 8) v[(size_t) n++] = x; }
        size_t size() const noexcept { return (size_t) n; }
        bool empty() const noexcept { return n == 0; }
        int operator[] (size_t i) const noexcept { return v[i]; }
    };
    ChordNotes chordFor (int chord, int key) const; // sans allocation (thread audio)
    std::atomic<bool> learnRequest { false };
    std::array<int, maxLearnNotes> learnNotes {};
    int learnCount = 0, learnHeld = 0;

    std::array<stab::SamplePtr, stab::numSources> builtIns;
    mutable juce::SpinLock userLock;
    stab::SamplePtr userSample, audioUser, retiredUser;
    juce::MemoryBlock userFileData;
    juce::String userName;

    std::array<stab::Voice, maxVoices> voices;
    ravie::dsp::DeclickTail stolen; // fin des voix volées
    uint64_t voiceCounter = 0;
    int64_t clock = 0, lastSliceTime = 0; // en échantillons : CUT ne coupe pas les tranches jouées ensemble
    uint64_t sliceGroup = 0;              // première voix du groupe de tranches jouées ensemble
    double sampleRate = 44100.0, bend = 0.0;
    stab::VoiceSettings current;

    // Couleur 12 / 8 bits : échantillonneur-bloqueur à la fréquence d'époque + quantification
    double holdPhase = 0.0;
    float heldL = 0.0f, heldR = 0.0f;
    juce::SmoothedValue<float> outSmooth;
    ravie::dsp::SafetyLimiter limiter; // empilement d'accords : la sortie ne dépasse jamais 0 dBFS

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StabAudioProcessor)
};
