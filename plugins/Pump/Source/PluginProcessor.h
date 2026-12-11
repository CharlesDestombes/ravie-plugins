#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/BypassDelay.h>
#include <ravie/dsp/SafetyLimiter.h>
#include <ravie/dsp/Biquad.h>
#include <ravie/dsp/KickDetector.h>
#include <ravie/ui/FactoryPresets.h>

#include "PumpModel.h"

#include <array>
#include <atomic>
#include <vector>

/*
    PUMP : compresseur sidechain complet.
    - Compresseur : seuil, ratio, knee, attaque, relâchement, crête / RMS, lookahead, makeup.
    - Détection : le son de la piste ou l'entrée sidechain (kick d'une autre piste), filtrée (HPF / LPF), avec écoute.
    - Ducking dessiné : une courbe de volume rejouée au tempo, à chaque note MIDI ou à chaque kick détecté.
    - Multibande : 3 bandes, chacune prend une part réglable de la réduction (ex. ne creuser que le grave).
    - Mix parallèle, affichage défilant de la réduction de gain, courbe de transfert.
*/
class PumpAudioProcessor : public juce::AudioProcessor
{
public:
    PumpAudioProcessor();
    ~PumpAudioProcessor() override = default;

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
    const juce::String getName() const override { return "RAVIE Pump"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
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

    /** Réduction de gain statique (dB, <= 0) pour un niveau de détection donné : sert à l'audio et au dessin. */
    static float gainComputer (float levelDb, float threshold, float ratio, float knee) noexcept;
    /** Durée de la courbe de ducking (en noires) pour chaque choix de RATE. */
    static double rateBeats (int index) noexcept;

    enum Source { sourceAuto = 0, sourceInput, sourceSidechain };
    enum Trigger { trigOff = 0, trigTempo, trigMidi, trigKick };

    juce::AudioProcessorValueTreeState apvts;
    float mbFade = 0.0f, mbSlew = 0.01f;
    pump::DuckCurve curve;
    pump::History history;
    std::atomic<int> presetIndex { -1 }, curvePreset { 0 };

    // --- Affichage ---
    std::atomic<float> grNow { 0.0f }, inLevel { 0.0f }, outLevel { 0.0f }, detLevelDb { -100.0f }, duckPhase { -1.0f };
    std::atomic<bool> usingSidechain { false }, sidechainSilent { true };

private:
    ravie::BypassDelay bypassDelay;
    ravie::dsp::SafetyLimiter limiter;
    void updateLatency (int samples);

    double sampleRate = 44100.0;
    std::array<ravie::dsp::Biquad, 2> detHp, detLp;
    float rmsState = 0.0f, rmsCoef = 0.0f;
    float grHold = 0.0f, grSmooth = 0.0f; // détecteur « lissé découplé » (dB de réduction, positif)

    std::vector<float> delayBuf[2];
    int delayWrite = 0, latency = 0;

    pump::LR4 xLow[2], xHigh[2], xHighAllpass[2];
    float lastXLow = -1.0f, lastXHigh = -1.0f;

    double phase = 1.0, freePhase = 0.0;
    float duckGainSmooth = 1.0f, duckSlew = 0.0f;
    ravie::dsp::KickDetector kickDetector;
    std::array<ravie::dsp::Biquad, 2> kickLp; // grave du signal de détection quand LPF est sur OFF
    float scHeard = 0.0f; // crête récente du sidechain (pour le mode AUTO)
    int scSilentSamples = 0;

    float histIn = 0.0f, histOut = 0.0f, histGr = 0.0f;
    int histCount = 0, histInterval = 240;
    juce::SmoothedValue<float> mixSmooth, outSmooth, makeupSmooth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PumpAudioProcessor)
};
