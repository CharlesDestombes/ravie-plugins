#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/EtauLink.h>
#include <ravie/dsp/CompareStage.h>
#include <ravie/dsp/Compressor.h>
#include <ravie/dsp/Svf.h>
#include <ravie/dsp/ThreeBandSplitter.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/ui/Spectrum.h>

#include "AutoThreshold.h"
#include "PeakFollower.h"
#include "PumpCurve.h"

#include <array>
#include <atomic>

/*
    ETAU : compresseur à trois bandes pour les instrus.
    - Graves / médiums / aigus séparés sans creux ni bosse (Linkwitz-Riley + compensation de phase).
    - Chaque bande choisit ce qui la déclenche : elle-même, la piste branchée en sidechain (ou seulement
      son côté gauche ou droit), ou la pompe interne calée au tempo.
    - SUIVEUR 303 : la bande du milieu suit la résonance d'une ligne acid.
    - Réduction max par bande, retour en ms ou calé au tempo, seuil auto, écoute de la différence,
      bypass à volume égal. Aucune latence.
*/
class EtauAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int numBands = 3;

    EtauAudioProcessor();
    ~EtauAudioProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Etau"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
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

    /** Identifiant d'un paramètre de bande : bandParam (0, "thresh") = "lothresh". */
    static juce::String bandParam (int band, const char* name);

    // L'ordre ne doit pas changer : l'automation d'Ableton retient la position dans la liste.
    enum Trigger { trigBand = 0, trigSidechain, trigSideLeft, trigSideRight, trigPump, numTriggers };

    /** La Coupure 1 reste toujours au moins une demi-octave sous la Coupure 2. */
    static float limitLowCrossover (float x1, float x2) noexcept { return juce::jmin (x1, x2 / juce::MathConstants<float>::sqrt2); }

    // --- SEUIL AUTO (fil de l'interface) ---
    void startAutoThreshold() noexcept { autoThreshold.start(); }
    void cancelAutoThreshold() noexcept { autoThreshold.cancel(); }
    /** Applique le résultat si l'écoute est finie. Appelé par une minuterie ; public pour les tests. */
    bool applyAutoThresholdIfReady();
    etau::AutoThreshold autoThreshold;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> presetIndex { -1 };

    // --- Affichage ---
    std::array<std::atomic<float>, numBands> reductionShown {}; // dB, >= 0
    std::atomic<float> crossLowShown { 200.0f }, crossHighShown { 4000.0f };
    ravie::dsp::PeakMeter inMeter, outMeter, sidechainMeter;
    std::atomic<bool> sidechainSilent { true };
    ravie::ui::SpectrumTap inTap, outTap;
    double shownSampleRate() const noexcept { return sampleRate; }
    bool bandWaitsForSidechain (int band) const noexcept;
    /** La bande attend le sidechain et rien n'arrive (SIDECHAIN G : rien à gauche). */
    bool bandMissesSidechain (int band) const noexcept;
    int triggerOf (int band) const noexcept { return juce::jlimit (0, numTriggers - 1, (int) bands[(size_t) band].trigger->load()); }
    std::atomic<float> pumpPhaseShown { -1.0f }; // 0..1, -1 à l'arrêt
    etau::PumpCurve readPumpCurve() const noexcept;

private:
    using Smoothed = juce::SmoothedValue<float>;

    struct Band
    {
        // Réglages lus sans allocation (pointeurs pris une fois pour toutes)
        std::atomic<float>*trigger, *threshold, *ratio, *attack, *release, *sync, *maxReduction, *gain, *solo, *bypass;
        ravie::dsp::Compressor comp;
        Smoothed thresholdS, ratioS, maxS, gainS, activeS, audibleS;
        std::array<Smoothed, numTriggers> source; // part de chaque déclencheur (fondu de 10 ms quand on change)
    };

    void timerCallback() override;
    void resetAudio();
    bool anySolo() const noexcept;

    double sampleRate = 44100.0;
    std::array<Band, numBands> bands;
    std::atomic<float>*x1Param, *x2Param, *listenLow, *listenHigh, *mixParam, *outputParam, *bypassParam, *diffParam;
    ravie::dsp::ThreeBandSplitter splitter;
    float x1Log = 0.0f, x2Log = 0.0f, listenLowLog = 0.0f, listenHighLog = 0.0f, freqCoef = 0.0f;
    std::array<ravie::dsp::Svf, 2> scHighpass, scLowpass;
    ravie::dsp::CompareStage compare;
    Smoothed mixS, outS;
    int scSilentSamples = 0;
    std::array<int, 2> sideSilentSamples {};
    std::array<std::atomic<bool>, 2> sideSilent { true, true };
    std::atomic<float>*pumpRate, *followParam;
    std::array<std::atomic<float>*, etau::PumpCurve::numPoints> pumpX, pumpY;
    float pumpLevel = 0.0f, pumpCoef = 0.0f;
    etau::PeakFollower follower;
    bool following = false, peakFound = false;
    float peakLog = 0.0f, followCoef = 0.0f;
    std::atomic<double> lastBpm { 120.0 };
    // Lien avec Larynx : le fil audio note la plus forte baisse des 2-4 kHz, la minuterie la publie
    std::atomic<float> voiceZoneCut { 0.0f };
    ravie::etaulink::Publisher larynxLink;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EtauAudioProcessor)
};
