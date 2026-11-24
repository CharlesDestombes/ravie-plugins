#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Random.h>

#include "StrobeModel.h"

class StrobeAudioProcessor : public juce::AudioProcessor
{
public:
    StrobeAudioProcessor();
    ~StrobeAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Strobe"; }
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
    strobe::GatePattern gate;
    strobe::PumpCurve pump;

    // Affichage
    std::atomic<int> playingStep { -1 };
    std::atomic<float> pumpPhase { -1.0f }, gainL { 1.0f }, gainR { 1.0f };

    int getPatternLength() const noexcept { return (int) apvts.getRawParameterValue ("length")->load(); }
    bool isStereoMode() const noexcept { return apvts.getRawParameterValue ("stereo")->load() > 0.5f; }

private:
    double sampleRate = 44100.0;
    float envL = 1.0f, envR = 1.0f;
    float bypassL = 1.0f, bypassR = 1.0f, pumpNow = 1.0f, scEnv = 0.0f;
    juce::dsp::LinkwitzRileyFilter<float> crossover;
    ravie::dsp::FastRandom rng { 0x5770BEu };
    long long lastStep = -1;
    bool stepPlays = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StrobeAudioProcessor)
};
