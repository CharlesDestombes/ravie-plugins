#pragma once

#include <ravie/dsp/SafetyLimiter.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/dsp/Declick.h>
#include <ravie/dsp/PingPongDelay.h>
#include <ravie/dsp/Random.h>
#include <ravie/ui/FactoryPresets.h>

#include "SuperSaw.h"
#include "Theory.h"

#include <array>
#include <bit>
#include <bitset>

class AnthemAudioProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    AnthemAudioProcessor();
    ~AnthemAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RAVIE Anthem"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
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
    static const std::vector<ravie::ui::FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    std::atomic<int> presetIndex { -1 };

    juce::AudioProcessorValueTreeState apvts;
    ravie::dsp::SafetyLimiter limiter;

    // Grille CUSTOM (8 degrés modifiables dans l'interface)
    std::array<std::atomic<int>, 8> customDegrees {};
    std::atomic<uint32_t> customVersion { 0 };

    /** Degrés et nombre d'accords de la grille active. */
    int getProgression (std::array<int, 8>& degrees) const noexcept;
    int getKey() const noexcept;
    int getScale() const noexcept { return (int) apvts.getRawParameterValue ("scale")->load(); }
    int getChordType() const noexcept { return (int) apvts.getRawParameterValue ("ctype")->load(); }

    // Affichage
    std::atomic<int> currentChord { -1 };
    std::array<std::atomic<uint64_t>, 2> soundingNotes {}; // bits des notes 0..127
    std::atomic<int> lastArpNote { -1 };
    std::atomic<int> keyFromMidi { -1 };
    std::atomic<int> captureSlot { 0 }; // prochaine case de la grille CUSTOM remplie par CAPTURE

    /** Joue la grille hors temps réel et l'enregistre en fichier .mid (pour la glisser dans Ableton). */
    juce::File exportMidiClip();

private:
    juce::MidiBuffer midiOut;
    struct ActiveNote
    {
        int note;
        double endQ;
    };

    struct PendingNote
    {
        double atQ;
        int note, velocity;
        double endQ;
    };

    void startNote (juce::MidiBuffer& out, int sample, int note, int velocity, double endQ);
    void queueNote (juce::MidiBuffer& out, int sample, double q, int order, int note, int velocity, double endQ);
    static double swingWarp (double q, double swing) noexcept;
    void stopNote (juce::MidiBuffer& out, int sample, int note);
    void allNotesOff (juce::MidiBuffer& out, int sample);
    void rebuildChord (int chordIndex);
    void publishNotes();
    void captureChord();
    void handleAsyncUpdate() override;

    anthem::SuperSaw synth;
    ravie::dsp::SoftGain pumpSoft;
    ravie::dsp::PingPongDelay fxDelay;
    juce::Reverb reverb;
    std::vector<float> fxL, fxR;
    bool delayWasOn = false, reverbWasOn = false;
    float gateGain = 1.0f, gateCoef = 0.01f;
    ravie::dsp::FastRandom rng { 0xA17E5u };
    double sampleRate = 44100.0;

    std::vector<ActiveNote> active;
    std::vector<PendingNote> pending;
    double strumQ = 0.0, humanMaxQ = 0.0;
    float human = 0.0f;
    int lift = 0;
    std::vector<int> chordNotes, previousVoicing, arpSequence;
    int bassNote = -1;
    int chordIndex = -1;
    long long lastSixteenth = -1, lastArpStep = -1;
    double lastQ = -1.0;
    bool wasPlaying = false;

    std::bitset<128> held;
    bool captureArmed = true;
    float bend = 0.0f, modWheel = 0.0f, pressure = 0.0f;
    int layer = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnthemAudioProcessor)
};
