#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/BypassDelay.h>
#include <ravie/ui/FactoryPresets.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/DiodeLadderFilter.h>

#include "AccentEnvelope.h"
#include "TriggerPattern.h"

#include <climits>

class AcidFilterAudioProcessor : public juce::AudioProcessor
{
public:
    enum Source { sourceSeq = 0, sourceMidi = 1, sourceInput = 2, sourceSidechain = 3 };
    enum Mode { modeLP = 0, modeHP = 1, modeBP = 2 };

    AcidFilterAudioProcessor();
    ~AcidFilterAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        bypassDelay.process (buffer, getMainBusNumInputChannels(), getLatencySamples()); // même retard que l'effet
    }
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RAVIE AcidFilter"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static const juce::StringArray rateChoices, sourceChoices;
    static const juce::StringArray modeChoices, lfoRateChoices;

    // Réglages d'usine (menu de l'interface, le son seulement)
    static const std::vector<ravie::ui::FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    std::atomic<int> presetIndex { -1 };

    // --- Modèle du filtre, partagé avec l'affichage de la courbe ---
    static float resonanceToK (float reso) noexcept { return 17.3f * reso; }
    /** Modes HP et BP : surtension du filtre à variable d'état, et gain de sa sortie passe-bande. */
    static float svfQ (float reso) noexcept { return 0.6f + reso * reso * 14.0f; }
    static float svfBandGain (float reso) noexcept { return 1.0f + 0.5f / svfQ (reso); }
    static float cutoffCompensation (float k) noexcept { return 1.0f + 0.42f * k / 17.0f; }
    /** Compensation de la résonance : la contre-réaction du diode ladder divise le gain
        dans la bande passante par (1 + k). On le remultiplie d'autant pour que le niveau
        reste le même quand la résonance monte (avant : (1 + k)^0.75, soit -5,5 dB à 70 %). */
    static float makeupGain (float k) noexcept { return 1.0f + k; }

    juce::AudioProcessorValueTreeState apvts;
    static constexpr int numBanks = 8;
    std::array<acidfilter::TriggerPattern, numBanks> banks;
    std::atomic<int> playingBank { 0 }; // banque jouée (ou choisie, à l'arrêt)
    /** Le motif affiché et édité : celui de la banque en cours. */
    acidfilter::TriggerPattern& currentPattern() noexcept { return banks[(size_t) juce::jlimit (0, numBanks - 1, playingBank.load())]; }

    // Valeurs exposées à l'interface (lecture seule côté UI)
    std::atomic<int> playingStep { -1 };
    std::atomic<float> displayCutoff { 500.0f }; // fréquence interne réellement appliquée
    std::atomic<float> displayK { 0.0f };
    std::atomic<float> displayEnv { 0.0f };

    int getPatternLength() const noexcept { return (int) pLength->load(); }
    int getSource() const noexcept { return (int) pSource->load(); }

private:
    ravie::BypassDelay bypassDelay;
    void handleMidi (const juce::MidiMessage&);
    int midiBank = -1, lastBankParam = -1, currentBank = -1;
    float noteOctaves = 0.0f, noteOctavesSmoothed = 0.0f;
    std::atomic<float>* pBank = nullptr;
    std::atomic<float>* pKeyTrack = nullptr;
    static constexpr int bankNoteBase = 12; // C-1 dans Ableton : C-1..G-1 = banques A..H
    void runSequencer (double stepPos);
    void stopSequencer();

    /** Filtre à variable d'état (topologie TPT) pour les modes HP et BP. */
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f;
        void reset() noexcept { ic1 = ic2 = 0.0f; }
        void set (float fc, float fs, float q) noexcept
        {
            const float g = std::tan (juce::MathConstants<float>::pi * juce::jmin (fc, 0.45f * fs) / fs);
            k = 1.0f / q;
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }
        void tick (float v0, float& lp, float& bp, float& hp) noexcept
        {
            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2;
            bp = v1;
            hp = v0 - k * v1 - v2;
        }
    };
    std::array<ravie::dsp::DiodeLadderFilter, 2> filters;
    std::array<Svf, 2> svfs;
    double lfoPhase = 0.0;
    acidfilter::AccentEnvelope envelope;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int maxBlockSize = 512;
    double sampleRate = 44100.0;

    std::atomic<float>* pCutoff = nullptr;
    std::atomic<float>* pReso = nullptr;
    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pEnvMod = nullptr;
    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pAccent = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pSource = nullptr;
    std::atomic<float>* pRate = nullptr;
    std::atomic<float>* pLength = nullptr;
    std::atomic<float>* pSens = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pLfoRate = nullptr;
    std::atomic<float>* pLfoAmt = nullptr;
    std::atomic<float>* pSpread = nullptr;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmooth;
    juce::SmoothedValue<float> resoSmooth, driveSmooth, envModSmooth, mixSmooth, outputSmooth;

    // Séquenceur
    long long currentAbsStep = LLONG_MIN;
    bool stepTriggered = false;
    bool seqWasActive = false;
    double stepsPerSample = 0.0, blockStepPos = 0.0;
    int blockLength = 16;
    int currentSource = sourceSeq;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidFilterAudioProcessor)
};
