#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "HammerEngine.h"

class HammerAudioProcessor : public juce::AudioProcessor
{
public:
    HammerAudioProcessor();
    ~HammerAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RAVIE Hammer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 15.0; } // RUMBLE (réverbe) + TAIL longs, drive à fond

    int getNumPrograms() override;
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static const juce::StringArray typeChoices, bassChoices;

    /** Lit tous les paramètres dans une structure (utilisable depuis n'importe quel thread). */
    hammer::KickParams readParams() const noexcept;

    /** Déclenche un kick depuis l'interface (pad HIT). */
    void hitFromUI() noexcept { pendingHits.fetch_add (1, std::memory_order_relaxed); }

    void setPresetName (const juce::String& name) { const juce::ScopedLock sl (nameLock); presetName = name; }
    juce::String getPresetName() const { const juce::ScopedLock sl (nameLock); return presetName; }
    void loadFactoryPreset (int index);

    /** Couche de transitoire : WAV/AIFF importé (2 s max), joué à chaque coup. */
    bool loadLayerFile (const juce::File& file);
    void clearLayer();
    juce::String getLayerName() const;

    /** Rend un coup en WAV 24 bits (Documents/RAVIE/Hammer Kicks) pour le glisser dans Ableton. */
    juce::File renderKickToFile();

    /** Tire un kick au hasard dans le style choisi (0 gabber, 1 hardstyle, 2 frenchcore, 3 industrial). */
    void randomizeStyle (int style);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> triggerCount { 0 };  // pour l'animation de l'écran
    std::atomic<int> lastNote { 36 };

private:
    void render (float* out, int start, int end);

    hammer::HammerEngine engine;
    int maxBlockSize = 512;
    int currentProgram = 0;
    std::atomic<int> pendingHits { 0 };

    juce::CriticalSection nameLock;
    juce::String presetName { "INIT" };

    bool loadLayerData (const juce::MemoryBlock& fileData, const juce::String& name);

    juce::CriticalSection layerLock;
    juce::MemoryBlock layerFileData;
    juce::String layerBase64;
    juce::String layerName;

    std::atomic<float>* raw[32] {};
    std::atomic<float>* pBass = nullptr;
    std::atomic<float>* pBassLevel = nullptr;
    std::atomic<float>* pBassTune = nullptr;
    std::atomic<float>* pBassDecay = nullptr;
    std::atomic<float>* pBassPunch = nullptr;
    std::atomic<float>* pRumbleDuck = nullptr;
    std::atomic<float>* pLink = nullptr;
    float bendSt = 0.0f, modWheel = 0.0f;
    double lastKickQ = -1.0e9;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HammerAudioProcessor)
};
