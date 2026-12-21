#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/BypassDelay.h>
#include <ravie/dsp/CompareStage.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/ui/Spectrum.h>

#include "Calibrator.h"
#include "ClearanceLight.h"
#include "ThrowDelay.h"
#include "VoiceChain.h"

#include <array>
#include <atomic>

/*
    LARYNX : poser une voix dans un morceau chargé, en cinq boutons.
    Clean > De-ess > Level > Dirt > Air, puis Mix et Sortie. À 0 %, un module ne change rien.
    CALIBRER ajuste le niveau d'entrée (et le compense en sortie) pour que les presets réagissent
    pareil sur toutes les voix.
    THROW envoie la voix dans un delay sale tant qu'il est enfoncé. Le rappel « Instru dégagée à 2-4 kHz ? »
    est un voyant qui regarde ce que fait Étau.
*/
class LarynxAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LarynxAudioProcessor();
    ~LarynxAudioProcessor() override { stopTimer(); }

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
    const juce::String getName() const override { return "RAVIE Larynx"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; } // les répétitions de THROW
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

    // --- CALIBRER (fil de l'interface) ---
    void startCalibration() noexcept { calibrator.start(); }
    void cancelCalibration() noexcept { calibrator.cancel(); }
    /** Applique le résultat si l'écoute est finie. Appelé par une minuterie ; public pour les tests. */
    bool applyCalibrationIfReady();
    larynx::Calibrator calibrator;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> presetIndex { -1 };

    // --- Affichage ---
    larynx::ClearanceLight light; // voyant du rappel (fil de l'interface)
    std::atomic<float> essShown { 0.0f }, levelShown { 0.0f }; // réductions, dB >= 0
    ravie::dsp::PeakMeter inMeter, outMeter;
    ravie::ui::SpectrumTap inTap, outTap;
    double shownSampleRate() const noexcept { return sampleRate; }

private:
    void timerCallback() override;
    larynx::VoiceChain::Settings readSettings() const noexcept;
    void processChunk (float* left, float* right, int numCh, int n);

    double sampleRate = 44100.0;
    int maxBlock = 512, latency = 0, dryPos = 0;
    larynx::VoiceChain chain;
    std::array<std::vector<float>, 2> wet, dryLine;
    ravie::dsp::CompareStage compare;
    ravie::BypassDelay bypassDelay;
    larynx::ThrowDelay throwDelay;
    larynx::ThrowDelay::Settings throwSettings;
    std::atomic<float> voicePeak { 0.0f }; // depuis le dernier passage de la minuterie
    juce::SmoothedValue<float> mixS, outS;
    std::atomic<float>*cleanParam, *deessParam, *levelParam, *dirtParam, *airParam, *grainParam, *trimParam, *mixParam, *outputParam, *bypassParam, *diffParam;
    std::atomic<float>*throwParam, *throwTime, *throwFeedback, *throwLevel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LarynxAudioProcessor)
};
