#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <ravie/dsp/Biquad.h>
#include <ravie/dsp/Random.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/dsp/PingPongDelay.h>

#include "HooverEngine.h"
#include <ravie/KeyLink.h>

#include <array>
#include <atomic>

class HooverAudioProcessor : public juce::AudioProcessor
{
public:
    HooverAudioProcessor();
    ~HooverAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Hoover"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 60.0; } // delay + réverbe : à fond, ~1 dB/s de décroissance
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState; // clavier de l'interface (pour écouter sans MIDI)

    // Sons d'usine / dé
    void loadFactoryPreset (int index);
    void diceStyle (int style);
    juce::String getPresetName() const { const juce::ScopedLock sl (nameLock); return presetName; }
    int getPresetIndex() const noexcept { return presetIndex.load(); }

    // Affichage : oscilloscope (sortie mono), voix actives, LFO
    static constexpr int scopeSize = 2048;
    std::array<float, scopeSize> scope {};
    std::atomic<int> scopeWrite { 0 };
    std::atomic<int> voicesActive { 0 };
    std::atomic<float> lfoDisplay { 0.0f }, outputPeak { 0.0f };

private:
    void readParams (hoover::Params& p, int& distType, float& drive, float& dmix, float& tone, float& chorusAmt, float& outDb);
    void handleMidi (const juce::MidiMessage& m);

    hoover::Engine engine;
    hoover::Distortion distortion;
    hoover::Chorus chorus;
    ravie::dsp::PingPongDelay delay;
    juce::Reverb reverb;
    std::vector<float> fxL, fxR;
    bool delayWasOn = false, reverbWasOn = false;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    ravie::dsp::Biquad toneL, toneR;
    ravie::dsp::SafetyLimiter limiter;
    ravie::dsp::FastRandom diceRng { 0xD1CE5u };
    juce::SmoothedValue<float> outGain;
    double sampleRate = 44100.0;
    int maxBlock = 512;
    float lastTone = -1.0f;
    int scopeDecimate = 0;
    ravie::keylink::Key linkKey;
    std::array<int, 128> playedToSounding = [] { std::array<int, 128> a {}; a.fill (-1); return a; }();
    double trillFreePos = 0.0;

    juce::CriticalSection nameLock;
    juce::String presetName { "INIT" };
    std::atomic<int> presetIndex { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HooverAudioProcessor)
};
