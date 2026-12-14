#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/ui/FactoryPresets.h>

#include "SurgeEngine.h"

#include <array>
#include <atomic>

/*
    SURGE FX : la montée appliquée au son de la piste (ou du groupe / du master).
    Pendant les LENGTH dernières mesures d'une phrase (AUTO) ou après une note MIDI :
    - un passe-haut résonant monte de 20 Hz à HP END : le grave disparaît peu à peu ;
    - une réverbe gonfle (WASH) et continue de sonner dans le trou avant le drop ;
    - un hachage de volume accélère (CHOP), de la noire à la triple-croche ;
    - GAP coupe le son sec juste avant le drop.
    Au drop, tout revient d'un coup : le kick retombe plein pot.
*/
class SurgeFxAudioProcessor : public juce::AudioProcessor
{
public:
    SurgeFxAudioProcessor();
    ~SurgeFxAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Surge FX"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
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

    static int lengthBars (int index) noexcept;
    static int phraseBars (int index) noexcept;
    static double gapBeats (int index) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    float resoS = -1.0f, washS = 0.0f, chopS = 0.0f; // -1 = à initialiser au premier bloc
    std::atomic<int> presetIndex { -1 };

    // --- Affichage ---
    std::atomic<float> progress { -1.0f }, phrasePosition { -1.0f }, cutoffShown { 20.0f };
    std::atomic<bool> phraseArmed { true }, gapNow { false };
    std::atomic<int> drops { 0 };

private:
    void handleMidi (const juce::MidiMessage&);

    double sampleRate = 44100.0;
    std::array<surge::Svf, 2> hp;
    juce::Reverb reverb;
    juce::AudioBuffer<float> sendBuffer, dryBuffer;
    ravie::dsp::SafetyLimiter limiter;

    int midiNote = -1;
    double midiElapsed = 0.0, lastInPhrase = -1.0, tremPhase = 0.0, lastBeats = 0.0;
    bool autoRising = false;
    float amount = 0.0f;  // 0 = effet absent, 1 = montée en cours
    float heldP = 0.0f;   // progression gardée pendant le relâchement
    float gapGain = 1.0f;
    int coefCountdown = 0;
    juce::SmoothedValue<float> mixSmooth, outSmooth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SurgeFxAudioProcessor)
};
