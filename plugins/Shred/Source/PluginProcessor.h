#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/FactoryPresets.h>

#include "ShredEngine.h"

#include <climits>

class ShredAudioProcessor : public juce::AudioProcessor
{
public:
    ShredAudioProcessor();
    ~ShredAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Shred"; }
    bool acceptsMidi() const override { return true; }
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
    static const std::vector<ravie::ui::FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    std::atomic<int> presetIndex { -1 };

    /** Boutons GESTURE de l'interface : 1 = UP, 2 = DOWN ; release coupe le geste. */
    void pressGesture (bool up) noexcept { gestureRequest.store (up ? 1 : 2); }
    void releaseGesture() noexcept { gestureRelease.store (true); }

    juce::AudioProcessorValueTreeState apvts;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outSmooth { 1.0f };
    std::array<shred::Pattern, shred::numBanks> banks;
    shred::Pattern& pattern = banks[0];
    std::atomic<int> playingBank { 0 }; // pattern joué (ou choisi, à l'arrêt)
    shred::Pattern& currentPattern() noexcept { return banks[(size_t) juce::jlimit (0, shred::numBanks - 1, playingBank.load())]; }
    ravie::dsp::FastRandom uiRandom { 0x5EEDu };

    // --- Affichage ---
    static constexpr int numBins = 2048;         // 8 s de forme d'onde, ~4 ms par case
    std::array<std::atomic<float>, numBins> bins {};
    std::array<std::atomic<int64_t>, shred::maxOnsets> visOnsets {};
    std::atomic<int64_t> visTotal { 0 }, visSliceStart { 0 }, visSliceLen { 0 };
    std::atomic<int> visEventCount { 0 }, playingStep { -1 };
    std::atomic<int> visBinSize { 1 };

    int getPatternLength() const noexcept { return (int) apvts.getRawParameterValue ("length")->load(); }

private:
    void handleMidi (const juce::MidiMessage& m);
    int midiNote = -1, heldNotes = 0;
    float midiGain = 1.0f;
    double midiEventSamples = 96000.0;

    void runSequencer (double stepPos, double stepSamples);
    void startGesture (bool up);
    std::atomic<int> gestureRequest { 0 };
    std::atomic<bool> gestureRelease { false };
    double gestureSamples = 96000.0, samplesPerQuarterNow = 24000.0;

    shred::Engine engine;
    ravie::dsp::FastRandom rng { 0xC0DEu };
    double sampleRate = 44100.0;
    long long currentStep = LLONG_MIN;
    bool wasPlaying = false;
    float wetGain = 0.0f, fadeCoef = 0.01f;
    int binSize = 192;
    int64_t lastBin = -1;
    float binPeak = 0.0f;

    shred::EventSettings pending;
    double burstSamples = 3000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShredAudioProcessor)
};
