#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/BarRecorder.h>
#include <ravie/dsp/DuckFollower.h>
#include <ravie/dsp/FdnReverb.h>
#include <ravie/dsp/PingPongDelay.h>
#include <ravie/dsp/Random.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/ui/FactoryPresets.h>


#include "GrainEngine.h"

#include <climits>

class RiftAudioProcessor : public juce::AudioProcessor
{
public:
    RiftAudioProcessor();
    ~RiftAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RAVIE Rift"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 40.0; } // BLOOM : queues jusqu'à 40 s

    // Réglages d'usine (ambiances) : aussi visibles comme « programmes » dans l'hôte
    int getNumPrograms() override { return (int) factoryPresets().size(); }
    int getCurrentProgram() override { return juce::jmax (0, presetIndex.load()); }
    void setCurrentProgram (int index) override { loadFactoryPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    static const std::vector<ravie::ui::FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    std::atomic<int> presetIndex { -1 };

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static const juce::StringArray rateChoices, delayChoices, scaleChoices;

    juce::AudioProcessorValueTreeState apvts;
    bool bloomIdle = false;

    // --- Données pour l'affichage du nuage (écrites par l'audio, lues par l'UI) ---
    static constexpr int numPeakBins = 512;
    std::array<std::atomic<uint64_t>, rift::maxGrains> visGrains {};
    std::array<std::atomic<float>, numPeakBins> peaks {};
    std::atomic<int> visWritePos { 0 };
    std::atomic<int> visBufferSize { 1 };
    std::atomic<bool> visFrozen { false };
    std::atomic<int> visStutter { 0 }; // compteur incrémenté à chaque stutter

    // --- Snapshots A / B et MORPH ---
    static constexpr int numMorphParams = 21;
    static constexpr int numMorphParamsV1 = 18; // snapshots enregistrés avant BLOOM / HAZE / DRIFT
    static const char* const morphIds[numMorphParams];
    /** Mémorise les réglages actuels dans le snapshot 0 (A) ou 1 (B). */
    void storeSnapshot (int slot);
    bool hasSnapshot (int slot) const noexcept { return snapValid[(size_t) slot].load(); }
    // --- DRAG AUDIO : les dernières mesures de la sortie, à glisser dans Ableton ---
    ravie::dsp::BarRecorder recorder;
    int captureBars() const noexcept; // choix du menu : 1, 2, 4 ou 8 mesures
    /** Écrit les dernières mesures en WAV 24 bits dans Documents/RAVIE/Rift Audio (fichier vide s'il n'y a rien). */
    juce::File exportCapture (const juce::File& folder = {}) const;

    std::atomic<float> morphShown { -1.0f }; // position du MORPH en cours (-1 = inactif), pour l'affichage

private:
    void updatePeaks (float l, float r) noexcept;
    /** Valeur d'un paramètre, ou son mélange entre les snapshots A et B quand MORPH est actif. */
    float eff (const std::atomic<float>* p) const noexcept;

    std::array<std::array<std::atomic<float>, numMorphParams>, 2> snapshots {};
    std::array<std::atomic<bool>, 2> snapValid {};
    std::array<std::atomic<float>*, numMorphParams> morphPtrs {};
    std::atomic<float>* pMorph = nullptr;
    std::atomic<float>* pMorphOn = nullptr;
    std::atomic<float>* pMorphAuto = nullptr;
    bool morphing = false;
    float morphPos = 0.0f;

    rift::CaptureBuffer capture;
    rift::GrainEngine grains;
    rift::Stutter stutter;
    ravie::dsp::PingPongDelay delay;
    juce::Reverb reverb;
    ravie::dsp::Fdn bloomVerb;
    ravie::dsp::SafetyLimiter wetLimiter;
    ravie::dsp::FastRandom rng { 0xC0FFEEu };
    std::array<ravie::dsp::SmoothRandom, 4> drift;

    double sampleRate = 44100.0;

    // Paramètres
    std::atomic<float>* pSize = nullptr;
    std::atomic<float>* pDensity = nullptr;
    std::atomic<float>* pSpray = nullptr;
    std::atomic<float>* pPitch = nullptr;
    std::atomic<float>* pSpread = nullptr;
    std::atomic<float>* pReverse = nullptr;
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pShape = nullptr;
    std::atomic<float>* pStutter = nullptr;
    std::atomic<float>* pRate = nullptr;
    std::atomic<float>* pSync = nullptr;
    std::atomic<float>* pChaos = nullptr;
    std::atomic<float>* pDelayTime = nullptr;
    std::atomic<float>* pDelayFb = nullptr;
    std::atomic<float>* pDelayMix = nullptr;
    std::atomic<float>* pReverbSize = nullptr;
    std::atomic<float>* pReverbMix = nullptr;
    std::atomic<float>* pTone = nullptr;
    std::atomic<float>* pFeedback = nullptr;
    std::atomic<float>* pCloud = nullptr;
    std::atomic<float>* pFreeze = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pKeys = nullptr;
    std::atomic<float>* pScale = nullptr;
    std::atomic<float>* pFreezeSync = nullptr;
    std::atomic<float>* pMacroX = nullptr;
    std::atomic<float>* pMacroY = nullptr;
    std::atomic<float>* pDuck = nullptr;
    std::atomic<float>* pBloom = nullptr;
    std::atomic<float>* pHaze = nullptr;
    std::atomic<float>* pDrift = nullptr;

    void handleMidi (const juce::MidiMessage& m) noexcept;
    std::array<int, 8> held {};
    int numHeld = 0;
    bool pedalFreeze = false, frozen = false;
    double lastFreezeGrid = -1.0e9;
    ravie::dsp::DuckFollower duckFollower;

    juce::SmoothedValue<float> mixSmooth, outputSmooth, cloudSmooth, delayMixSmooth, reverbMixSmooth, feedbackSmooth, bloomSmooth;

    // État
    float grainCountdown = 0.0f;
    float grainNorm = 1.0f;
    long long lastTick = LLONG_MIN;
    float fbL = 0.0f, fbR = 0.0f;
    float stutterGain = 0.0f;
    float toneLpL = 0.0f, toneLpR = 0.0f, toneHpL = 0.0f, toneHpR = 0.0f;
    // ATMOSPHERE : filtre doux (HAZE, 2 pôles) et modulations lentes (DRIFT)
    float hazeL1 = 0.0f, hazeL2 = 0.0f, hazeR1 = 0.0f, hazeR2 = 0.0f;
    std::array<double, 3> driftPhase {};
    int peakBin = 0;
    float peakAccum = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiftAudioProcessor)
};
