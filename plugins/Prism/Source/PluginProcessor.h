#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Analyzer.h"

#include <array>
#include <atomic>

/**
    PRISM : visuels qui réagissent au son. Le son traverse le plugin sans aucune modification ;
    le processeur ne fait qu'analyser (kick, hats, bandes) et noter la position d'Ableton.
*/
class PrismAudioProcessor : public juce::AudioProcessor
{
public:
    PrismAudioProcessor();
    ~PrismAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Prism"; }
    bool acceptsMidi() const override { return false; }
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
    juce::AudioProcessorValueTreeState apvts;

    prism::Features features;

    // Position d'Ableton : noire au début du dernier bloc, et instant (ms) où on l'a lue
    std::atomic<double> hostPpq { 0.0 }, hostBpm { 120.0 }, hostStampMs { 0.0 };
    std::atomic<bool> hostPlaying { false };

    /** Position estimée maintenant (en noires), extrapolée entre deux blocs audio. */
    double currentPpq() const noexcept;

    /** Derniers échantillons (gauche / droite) pour l'oscilloscope et le spectre. */
    static constexpr int ringSize = 8192;
    std::array<float, ringSize> ringL {}, ringR {};
    std::atomic<int> ringWrite { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    /** Copie les n derniers échantillons (n <= ringSize), du plus ancien au plus récent. */
    void copyRecent (float* left, float* right, int n) const noexcept;

    static constexpr int autoScene = 7; // index du mode AUTO dans le paramètre "scene"

private:
    prism::Analyzer analyzer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismAudioProcessor)
};
