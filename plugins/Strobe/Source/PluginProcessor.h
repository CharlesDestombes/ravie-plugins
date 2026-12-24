#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Declick.h>
#include <ravie/dsp/DuckFollower.h>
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

    juce::AudioProcessorValueTreeState apvts;
    float depthS = 1.0f, pumpDepthS = 0.0f, mixS = 1.0f, outGainS = 1.0f;
    bool smoothersReady = false;
    static constexpr int numBanks = 8;
    std::array<strobe::GatePattern, numBanks> banks;
    strobe::GatePattern& gate = banks[0]; // banque A (compatibilité des anciens réglages et des outils de test)
    std::atomic<int> playingBank { 0 };
    /** Le motif affiché et édité : celui de la banque en cours. */
    strobe::GatePattern& currentGate() noexcept { return banks[(size_t) juce::jlimit (0, numBanks - 1, playingBank.load())]; }
    strobe::PumpCurve pump;

    // Affichage
    std::atomic<int> playingStep { -1 };
    std::atomic<float> pumpPhase { -1.0f }, gainL { 1.0f }, gainR { 1.0f };

    int getPatternLength() const noexcept { return (int) apvts.getRawParameterValue ("length")->load(); }
    bool isStereoMode() const noexcept { return apvts.getRawParameterValue ("stereo")->load() > 0.5f; }

private:
    double sampleRate = 44100.0;
    float envL = 1.0f, envR = 1.0f;
    float bypassL = 1.0f, bypassR = 1.0f, pumpNow = 1.0f;
    ravie::dsp::DuckFollower scFollower;
    ravie::dsp::SoftGain pumpSoft;
    juce::dsp::LinkwitzRileyFilter<float> crossover;
    ravie::dsp::FastRandom rng { 0x5770BEu };
    long long lastStep = -1;
    bool stepPlays = true;
    int midiBank = -1, lastBankParam = -1, currentBank = -1;
    static constexpr int bankNoteBase = 12; // C-1..G-1 = banques A..H

    // Mode FILTER : le gate ouvre / ferme un filtre au lieu du volume
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        void reset() noexcept { ic1 = ic2 = 0.0f; }
        float process (float x, float g, float k, bool highpass) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return highpass ? x - k * v1 - v2 : v2;
        }
    };
    std::array<Svf, 2> svf;
    float panPos = 0.0f, crushPhase = 0.0f, crushHeldL = 0.0f, crushHeldR = 0.0f; // modes PAN et CRUSH

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StrobeAudioProcessor)
};
