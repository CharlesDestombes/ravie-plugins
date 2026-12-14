#pragma once

#include <ravie/ParamCache.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Random.h>
#include <ravie/dsp/SafetyLimiter.h>

#include "DrumKit.h"
#include "Kits.h"
#include "SamplePlayer.h"

#include <array>
#include <atomic>

class EuclideAudioProcessor : public juce::AudioProcessor
{
public:
    EuclideAudioProcessor();
    ~EuclideAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Euclide"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

    // Kits / dés
    void loadKit (int index);
    void diceStyle (int style);
    juce::String getKitName() const { const juce::ScopedLock sl (nameLock); return kitName; }
    int getKitIndex() const noexcept { return kitIndex.load(); }

    /** Fait sonner une piste depuis l'interface (clic sur son numéro). */
    void audition (int track) noexcept { auditionMask.fetch_or (1u << (uint32_t) track); }

    /** Lecture des réglages d'une piste (thread-safe, valeurs brutes). */
    struct TrackState
    {
        bool on;
        int sound, steps, hits, rot, acc, rate, note;
        float chance, tune, decay, drive, levelDb, pan;
        int choke = 0;
    };
    TrackState readTrack (int t) const noexcept;

    // Pas modifiés à la main par-dessus le motif euclidien (un bit par pas : coup ajouté ou retiré)
    std::array<std::atomic<uint32_t>, euclide::numTracks> flips {};
    bool stepHit (int t, const TrackState& ts, int pos) const noexcept
    {
        return euclide::euclidHit (ts.steps, ts.hits, ts.rot, pos) != (((flips[(size_t) t].load (std::memory_order_relaxed) >> pos) & 1u) != 0);
    }
    bool isFlipped (int t, int pos) const noexcept { return ((flips[(size_t) t].load() >> pos) & 1u) != 0; }
    void toggleStep (int t, int pos) noexcept { flips[(size_t) t].fetch_xor (1u << (uint32_t) pos); }
    void clearSteps (int t) noexcept
    {
        flips[(size_t) t].store (0);
        stepVel[(size_t) t].store (0);
        stepChance[(size_t) t].store (0);
    }

    // Vélocité et chance pas par pas (2 bits par pas). Vélocité : 0 auto (motif / accents), 1 douce, 2 moyenne, 3 forte.
    // Chance : 0 = celle de la piste, 1 = 75 %, 2 = 50 %, 3 = 25 % (multipliée par la chance de la piste).
    std::array<std::atomic<uint64_t>, euclide::numTracks> stepVel {}, stepChance {};
    static int get2Bits (const std::atomic<uint64_t>& a, int pos) noexcept { return (int) ((a.load (std::memory_order_relaxed) >> (2 * pos)) & 3u); }
    static void set2Bits (std::atomic<uint64_t>& a, int pos, int v) noexcept
    {
        auto cur = a.load();
        uint64_t next;
        do
            next = (cur & ~(uint64_t (3) << (2 * pos))) | (uint64_t (v & 3) << (2 * pos));
        while (! a.compare_exchange_weak (cur, next));
    }
    int getStepVelocity (int t, int pos) const noexcept { return get2Bits (stepVel[(size_t) t], pos); }
    int getStepChance (int t, int pos) const noexcept { return get2Bits (stepChance[(size_t) t], pos); }
    void setStepVelocity (int t, int pos, int v) noexcept { set2Bits (stepVel[(size_t) t], pos, v); }
    void setStepChance (int t, int pos, int v) noexcept { set2Bits (stepChance[(size_t) t], pos, v); }
    bool hasStepEdits (int t) const noexcept { return flips[(size_t) t].load() != 0 || stepVel[(size_t) t].load() != 0 || stepChance[(size_t) t].load() != 0; }

    // Samples importés par piste (WAV / AIFF / FLAC, 4 s max), enregistrés dans la session
    bool loadSampleFile (int track, const juce::File&);
    void clearSample (int track);
    juce::String getSampleName (int track) const;
    bool hasSample (int track) const;

    std::atomic<bool> fillActive { false };

    // Affichage
    std::array<std::atomic<int>, euclide::numTracks> playStep {};
    std::array<std::atomic<uint32_t>, euclide::numTracks> hitCount {};
    std::atomic<bool> transportPlaying { false }; // têtes de lecture à afficher (lecture ou pause)

    /**
        Transport propre au plug-in (bouton central de la roue) :
        - Ableton à l'arrêt : PLAY lance l'horloge interne (tempo d'Ableton, ou TEMPO en Standalone), PAUSE la fige ;
        - Ableton en lecture : le séquenceur suit Ableton, PAUSE le rend muet sans arrêter Ableton.
    */
    enum TransportState { stopped = 0, hostPlaying, internalPlaying, hostPaused, internalPaused };
    std::atomic<int> transportState { stopped };
    std::atomic<float> displayBpm { 120.0f };
    std::atomic<bool> hostHasTempo { false };
    void togglePlay() noexcept { playToggleRequest.store (true); }
    void rewind() noexcept { rewindRequest.store (true); }
    /** Pose ou retire un coup sur un pas (par-dessus le motif euclidien). */
    void setStep (int t, int pos, bool wantHit) noexcept
    {
        if (stepHit (t, readTrack (t), pos) != wantHit)
            toggleStep (t, pos);
    }

    /** Rejoue 4 mesures hors temps réel et les enregistre en fichier .mid (à glisser dans Ableton). */
    juce::File exportMidiClip (int bars = 4);

private:
    struct PendingHit
    {
        double atQ;
        int track, velocity;
    };
    struct PendingOff
    {
        double atQ;
        int note;
    };
    struct Trigger
    {
        int sample, track;
        float velocity;
    };

    void resetSequencer() noexcept;
    void fireHit (juce::MidiBuffer& out, int sample, double q, int track, int velocity);
    static double swingWarp (double q, double pairQ, double swing) noexcept;

    static BusesProperties makeBuses();
    bool loadSampleData (int track, const juce::MemoryBlock& fileData, const juce::String& name);
    void renderTracks (int dest, float* outL, float* outR, int numSamples, juce::dsp::Oversampling<float>& os,
                       bool applyBusDrive, int blockStart);

    std::array<std::array<euclide::DrumVoice, 2>, euclide::numTracks> voices;
    std::array<std::array<euclide::SampleVoice, 2>, euclide::numTracks> sampleVoices;
    struct SampleSlot
    {
        euclide::SampleData::Ptr current;
        juce::MemoryBlock fileData;
        juce::String base64, name;
    };
    std::array<SampleSlot, euclide::numTracks> samples;
    juce::ReferenceCountedArray<euclide::SampleData> retiredSamples;
    juce::SpinLock sampleLock;
    mutable juce::CriticalSection sampleInfoLock;
    std::array<euclide::SampleData::Ptr, euclide::numTracks> blockSamples;
    // Lecture des réglages sans allocation sur le fil audio
    static constexpr int numTrackFields = 15;
    std::array<std::array<std::atomic<float>*, numTrackFields>, euclide::numTracks> trackRaw {};
    ravie::ParamCache params { apvts };
    juce::MidiBuffer midiOut; // réservé dans prepareToPlay
    std::array<int, euclide::numTracks> trackDest {};
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, euclide::numTracks> auxOversampling;
    std::array<ravie::dsp::SafetyLimiter, euclide::numTracks> auxLimiters;
    std::array<float, euclide::numTracks> gainL {}, gainR {};
    float driveGain = 1.0f, driveComp = 1.0f, busDrive = 0.0f;
    bool soundOn = true;
    std::array<int, euclide::numTracks> nextSlot {};
    std::array<long long, euclide::numTracks> lastStep {};
    std::vector<PendingHit> pendingHits;
    std::vector<PendingOff> pendingOffs;
    std::vector<Trigger> triggers;
    std::array<TrackState, euclide::numTracks> blockTracks {};

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    ravie::dsp::SafetyLimiter limiter;
    ravie::dsp::FastRandom rng { 0xE0C11Du };
    ravie::dsp::FastRandom diceRng { 0xD1CEu };
    juce::SmoothedValue<float> outGain;
    double sampleRate = 44100.0, lastQ = -1.0;
    int maxBlock = 512;
    bool wasPlaying = false;
    uint32_t seedCounter = 1;
    std::atomic<uint32_t> auditionMask { 0 };
    std::atomic<bool> playToggleRequest { false }, rewindRequest { false };
    bool freeRun = false, hostMuted = false, wasRunning = false;
    double internalQ = 0.0;

    juce::CriticalSection nameLock;
    juce::String kitName;
    std::atomic<int> kitIndex { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EuclideAudioProcessor)
};
