#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/DiodeLadderFilter.h>

#include "AccentEnvelope.h"
#include "TriggerPattern.h"

#include <climits>

class AcidFilterAudioProcessor : public juce::AudioProcessor
{
public:
    enum Source { sourceSeq = 0, sourceMidi = 1, sourceInput = 2 };

    AcidFilterAudioProcessor();
    ~AcidFilterAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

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

    // --- Modèle du filtre, partagé avec l'affichage de la courbe ---
    static float resonanceToK (float reso) noexcept { return 17.3f * reso; }
    static float cutoffCompensation (float k) noexcept { return 1.0f + 0.42f * k / 17.0f; }
    static float makeupGain (float k) noexcept { return std::pow (1.0f + k, 0.75f); }

    juce::AudioProcessorValueTreeState apvts;
    acidfilter::TriggerPattern pattern;

    // Valeurs exposées à l'interface (lecture seule côté UI)
    std::atomic<int> playingStep { -1 };
    std::atomic<float> displayCutoff { 500.0f }; // fréquence interne réellement appliquée
    std::atomic<float> displayK { 0.0f };
    std::atomic<float> displayEnv { 0.0f };

    int getPatternLength() const noexcept { return (int) pLength->load(); }
    int getSource() const noexcept { return (int) pSource->load(); }

private:
    void handleMidi (const juce::MidiMessage&);
    void runSequencer (double stepPos);
    void stopSequencer();

    std::array<ravie::dsp::DiodeLadderFilter, 2> filters;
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
