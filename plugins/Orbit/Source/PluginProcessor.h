#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/Biquad.h>
#include <ravie/dsp/DuckFollower.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/ui/FactoryPresets.h>

#include "OrbitDsp.h"

#include <array>
#include <atomic>

/*
    ORBIT : délai + réverbe psychédéliques pour les breaks trance.
    Délai calé sur le tempo (ping-pong, filtres et transposition dans la boucle, wow de bande),
    réverbe FDN (shimmer à l'octave, freeze), phaser calé sur les mesures, ducking par le son sec.
*/
class OrbitAudioProcessor : public juce::AudioProcessor
{
public:
    OrbitAudioProcessor();
    ~OrbitAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Orbit"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 30.0; }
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

    /** Durée d'un écho en noires pour chaque choix de TIME. */
    static double delayBeats (int index) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    float wowSmooth = 0.0f, wowSlew = 0.001f;
    std::atomic<int> presetIndex { -1 };

    // --- Affichage ---
    std::atomic<float> duckGain { 1.0f }, wetLevel { 0.0f }, phaserPos { 0.0f }, bpmShown { 120.0f };
    std::atomic<bool> frozenShown { false }; // FREEZE vraiment en place (en BEAT / BAR il attend son temps)

private:
    double sampleRate = 44100.0;
    std::array<orbit::DelayLine, 2> delayLines;
    std::array<orbit::PitchShifter, 2> delayShifters;
    std::array<orbit::OnePole, 2> delayLow, delayHigh;
    double delaySamples = 0.0, delayTarget = 0.0, delaySlew = 0.001;
    double offsetL = -1.0, offsetR = -1.0; // décalage L / R du délai (négatif = pas encore réglé)
    float wowPhase = 0.0f;
    ravie::dsp::FreezeFade freezeFade;
    bool frozen = false;

    orbit::DelayLine predelayLine[2];
    orbit::Fdn fdn;
    orbit::PitchShifter shimmerShifter;
    orbit::OnePole shimmerTone;
    float shimmerFeedback = 0.0f;

    std::array<orbit::Phaser, 2> phasers;
    double freePhase = 0.0;
    ravie::dsp::DuckFollower duckFollower;
    juce::SmoothedValue<float> mixSmooth, outSmooth, dLevelSmooth, vLevelSmooth, feedbackSmooth;
    ravie::dsp::SafetyLimiter limiter;
    std::array<ravie::dsp::Biquad, 2> verbLowCut;
    float lastLowCut = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrbitAudioProcessor)
};
