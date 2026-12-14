#pragma once

#include <ravie/ParamCache.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/BypassDelay.h>
#include <ravie/dsp/GainGlide.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Biquad.h>
#include <ravie/ui/FactoryPresets.h>

#include "Shapers.h"

#include <array>
#include <atomic>

/*
    GRIND : distorsion hardcore multibande.
    Le son est coupé en 3 bandes (LOW / MID / HIGH, filtres de Linkwitz-Riley), chaque bande a sa
    propre distorsion suréchantillonnée 4x, puis les bandes sont recollées.
*/
class GrindAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numBands = 3;

    GrindAudioProcessor();
    ~GrindAudioProcessor() override = default;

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
    const juce::String getName() const override { return "RAVIE Grind"; }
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

    /** Identifiant d'un paramètre de bande : bandParam (0, "drive") = "lodrive". */
    static juce::String bandParam (int band, const char* name);
    static const juce::StringArray& modRateChoices();

    juce::AudioProcessorValueTreeState apvts;
    // Lecture des réglages sans allocation sur le fil audio
    ravie::ParamCache params { apvts };
    struct BandRaw { std::atomic<float>* on = nullptr; std::atomic<float>* type = nullptr; std::atomic<float>* drive = nullptr; std::atomic<float>* level = nullptr; };
    std::array<BandRaw, 3> bandRaw {};
    std::atomic<int> presetIndex { -1 };

    // --- Affichage (niveaux RMS en gain linéaire) ---
    std::array<std::atomic<float>, numBands> bandIn {}, bandOut {};
    std::atomic<float> outPeak { 0.0f };
    std::atomic<float> modShown { 0.0f }; // dB ajoutes au drive par MOD en ce moment

private:
    ravie::BypassDelay bypassDelay;
    void processChunk (float* const* channels, int numCh, int n, const std::array<float, numBands>& modDb);

    double sampleRate = 44100.0;
    int maxBlock = 512;

    // Séparation en bandes : LOW = passe-bas à LOW X (+ passe-tout à HIGH X pour rester en phase),
    // le reste est coupé à HIGH X en MID et HIGH.
    juce::dsp::LinkwitzRileyFilter<float> splitLow, splitHigh, lowAllpass;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, numBands> oversamplers;
    std::array<juce::AudioBuffer<float>, numBands> bandBuffers;
    juce::AudioBuffer<float> dryBuffer;

    // Retard du son sec (pour MIX) : même latence que le suréchantillonnage
    std::array<std::vector<float>, 2> dryDelay;
    int dryWrite = 0, latency = 0;

    std::array<std::array<float, 2>, numBands> dcX {}, dcY {};
    float dcCoef = 0.999f;
    std::array<float, numBands> envIn {}, envOut {}, makeup {}, gainTarget {};
    std::array<int, numBands> estimateCounter {};
    std::vector<float> targets;
    float envCoef = 0.999f, makeupCoef = 0.001f, makeupFall = 0.01f;
    // Drive lissé en échelle logarithmique ; niveaux et sortie « descendent vite, montent lentement » :
    // quand tout change d'un coup (preset), pas de bosse de volume pendant la transition.
    using LogSmooth = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>;
    std::array<LogSmooth, numBands> driveSmooth;
    std::array<ravie::dsp::GainGlide, numBands> levelSmooth;
    std::array<juce::SmoothedValue<float>, numBands> onSmooth, audibleSmooth;
    juce::SmoothedValue<float> mixSmooth;
    ravie::dsp::GainGlide outSmooth;
    std::array<ravie::dsp::Biquad, 2> toneFilters;
    float lastTone = -1.0f, lastLowX = -1.0f, lastHighX = -1.0f;
    float modEnv = 0.0f, modAttack = 0.01f, modRelease = 0.001f;
    double lfoFree = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrindAudioProcessor)
};
