#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Random.h>
#include <ravie/dsp/SafetyLimiter.h>

#include "DrumKit.h"
#include "Kits.h"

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
    };
    TrackState readTrack (int t) const noexcept;

    // Affichage
    std::array<std::atomic<int>, euclide::numTracks> playStep {};
    std::array<std::atomic<uint32_t>, euclide::numTracks> hitCount {};
    std::atomic<bool> transportPlaying { false };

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

    std::array<std::array<euclide::DrumVoice, 2>, euclide::numTracks> voices;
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

    juce::CriticalSection nameLock;
    juce::String kitName;
    std::atomic<int> kitIndex { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EuclideAudioProcessor)
};
