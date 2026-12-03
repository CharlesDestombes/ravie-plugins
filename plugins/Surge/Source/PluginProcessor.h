#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/ui/FactoryPresets.h>

#include "SurgeEngine.h"

#include <atomic>

/*
    SURGE : riser automatique calé sur le tempo.
    AUTO : pendant la lecture, la montée remplit les LENGTH dernières mesures de chaque phrase
    (8, 16 ou 32 mesures) et l'impact tombe pile sur le 1er temps de la phrase suivante (le drop).
    MIDI : une note lance une montée de LENGTH mesures à partir de cette note ; la relâcher la coupe.
*/
class SurgeAudioProcessor : public juce::AudioProcessor
{
public:
    SurgeAudioProcessor();
    ~SurgeAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Surge"; }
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

    // --- Grille du roulement (mode GRID) : 16 pas répartis sur la montée ---
    static const char* stepParamId (int step) noexcept;
    struct RollPattern
    {
        const char* name;
        std::array<int, surge::numRollSteps> steps;
    };
    static const std::vector<RollPattern>& rollPatterns();
    void applyRollPattern (int index);       // remplit la grille et passe en GRID
    void setRollStep (int step, int state);  // depuis l'interface (passe en GRID)
    int getRollStep (int step) const;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> presetIndex { -1 };

    // --- Affichage ---
    std::atomic<float> progress { -1.0f }, phrasePosition { -1.0f }; // -1 = pas de montée / transport arrêté
    std::atomic<int> impacts { 0 }, baseNote { 57 }, rollStep { -1 };
    std::atomic<bool> phraseArmed { true }; // mode AUTO : la phrase en cours a-t-elle sa montée

private:
    void handleMidi (const juce::MidiMessage& m);
    int autoBaseNote() const;

    surge::Engine engine;
    double sampleRate = 44100.0;

    // MIDI
    int midiNote = -1;
    double midiElapsed = 0.0; // en temps (noires)
    // AUTO
    double lastInPhrase = -1.0;
    bool autoRising = false;
    float heldP = 0.0f;
    double heldBeats = 0.0;

    juce::SmoothedValue<float> outSmooth;
    ravie::dsp::SafetyLimiter limiter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SurgeAudioProcessor)
};
