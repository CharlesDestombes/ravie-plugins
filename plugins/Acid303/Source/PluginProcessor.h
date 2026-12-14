#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/FactoryPresets.h>
#include <juce_dsp/juce_dsp.h>

#include "AcidVoice.h"
#include "Pattern.h"
#include <ravie/dsp/PingPongDelay.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/dsp/Random.h>

#include <climits>

class Acid303AudioProcessor : public juce::AudioProcessor
{
public:
    Acid303AudioProcessor();
    ~Acid303AudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RAVIE Acid303"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 40.0; } // delay ping-pong réinjecté (fuzz : encore -71 dBFS à 32 s, tout au maximum)

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static const juce::StringArray rateChoices;
    static const juce::StringArray& sweepRateChoices();

    // Réglages d'usine (menu de l'interface) : son + ligne écrite dans la banque affichée
    static const std::vector<ravie::ui::FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    std::atomic<int> presetIndex { -1 };
    std::atomic<float> sweepShown { 1.0f }; // facteur de cutoff du SWEEP en ce moment

    juce::AudioProcessorValueTreeState apvts;
    std::array<acid::Pattern, acid::numBanks> banks;
    std::atomic<int> playingBank { 0 };      // banque jouée (ou choisie, à l'arrêt)
    /** Le pattern affiché et édité : celui de la banque en cours. */
    acid::Pattern& currentPattern() noexcept { return banks[(size_t) juce::jlimit (0, acid::numBanks - 1, playingBank.load())]; }
    std::atomic<float>* pBankLen = nullptr;
    /** Écrit les patterns (banque + chaîne) en clip MIDI, pour les glisser dans Ableton. */
    juce::File exportMidiClip();
    std::atomic<int> playingStep { -1 }; // pour l'affichage de la tête de lecture

    /** Longueur affichée : celle du pattern en cours si BANK LEN est actif, sinon le réglage LENGTH. */
    int getPatternLength() const noexcept
    {
        return pBankLen->load() > 0.5f ? currentPattern().getLength() : (int) pLength->load();
    }
    const acid::Pattern& currentPattern() const noexcept
    {
        return banks[(size_t) juce::jlimit (0, acid::numBanks - 1, playingBank.load())];
    }

    std::atomic<int> genScale { 0 };      // gamme de RANDOM / MUTATE / EVOLVE (choisie dans l'interface ou par KEY LINK)
    std::atomic<int> linkedScale { -1 };  // gamme imposée par KEY LINK (-1 = aucune)
    std::atomic<int> linkedRoot { -1 };   // fondamentale imposée par KEY LINK (-1 = aucune)

private:
    ravie::dsp::SafetyLimiter limiter;
    void renderChunk (float* oversampled, int startSample, int numSamples,
                      juce::MidiBufferIterator& midiIt, const juce::MidiBufferIterator& midiEnd);
    void handleMidi (const juce::MidiMessage&);
    void runSequencer (double stepPos);
    void stopSequencer();
    int noteForStep (const acid::Step&) const noexcept;
    void seqNoteOn (int note, bool accent, bool legato);
    void seqNoteOff();
    void evolve (acid::Pattern&, int length);
    int bankLength (int bank) const noexcept;

    acid::AcidVoice voice;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int maxBlockSize = 512;
    double sampleRate = 44100.0;

    // Paramètres (pointeurs vers les valeurs atomiques de l'APVTS)
    std::atomic<float>* pTune = nullptr;
    std::atomic<float>* pWave = nullptr;
    std::atomic<float>* pCutoff = nullptr;
    std::atomic<float>* pReso = nullptr;
    std::atomic<float>* pEnvMod = nullptr;
    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pAccent = nullptr;
    std::atomic<float>* pSlide = nullptr;
    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pVolume = nullptr;
    std::atomic<float>* pSeqOn = nullptr;
    std::atomic<float>* pRate = nullptr;
    std::atomic<float>* pLength = nullptr;
    std::atomic<float>* pSwing = nullptr;
    std::atomic<float>* pTranspose = nullptr;
    std::atomic<float>* pBank = nullptr;
    std::atomic<float>* pChain = nullptr;
    std::atomic<float>* pSub = nullptr;
    std::atomic<float>* pFfm = nullptr;
    std::atomic<float>* pDelayTime = nullptr;
    std::atomic<float>* pDelayFb = nullptr;
    std::atomic<float>* pDelayMix = nullptr;
    std::atomic<float>* pDistType = nullptr;
    std::atomic<float>* pSweep = nullptr;
    std::atomic<float>* pSweepRate = nullptr;
    std::atomic<float>* pSweepShape = nullptr;
    bool hostPlaying = false;
    double blockPpq = 0.0, ppqPerSample = 0.0;
    std::atomic<float>* pMidiOut = nullptr;
    std::atomic<float>* pEvolve = nullptr;
    std::atomic<float>* pLink = nullptr;

    // Sortie MIDI en direct + contrôleurs
    juce::MidiBuffer midiOut;
    int outNote = -1, curSample = 0, linkTranspose = 0;
    float bend = 0.0f, modWheel = 0.0f, pressure = 0.0f;
    ravie::dsp::PingPongDelay delay;
    ravie::dsp::FastRandom rng { 0x303u };
    bool delayWasActive = false;
    int cycleBase = -1;
    int lastBankParam = -1, midiBank = -1, baseBank = 0, chainLength = 1, currentBank = -1;
    int ratchetCount = 1, lastSub = 0, ratchetNote = 36;
    bool ratchetAccent = false;
    static constexpr int bankNoteBase = 12; // C-1 dans Ableton

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmooth;
    juce::SmoothedValue<float> resoSmooth, envModSmooth, driveSmooth, waveSmooth, volumeSmooth;

    // État du séquenceur (thread audio uniquement)
    long long currentAbsStep = LLONG_MIN;
    bool stepTriggered = false;
    bool seqGate = false;
    bool currentSlide = false;
    bool seqWasActive = false;
    bool lastSeqOn = true;
    int midiTranspose = 0;
    double blockStepPos = 0.0, stepsPerSample = 0.0, swingShift = 0.0;
    int blockLength = 16;
    bool seqActive = false;

    // Mode clavier (séquenceur désactivé) : pile de notes monophonique
    struct HeldNote { int note; bool accent; };
    std::array<HeldNote, 32> held {};
    int numHeld = 0;
    bool midiGate = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Acid303AudioProcessor)
};
