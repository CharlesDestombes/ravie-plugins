#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <ravie/dsp/DiodeLadderFilter.h>

#include <functional>

/**
    Affiche en direct la courbe de réponse du filtre (cutoff modulé par l'enveloppe),
    calculée en passant une impulsion dans une copie linéaire du diode ladder.
    Un vu-mètre vertical montre le niveau de l'enveloppe.
*/
class ResponseDisplay : public juce::Component, private juce::Timer
{
public:
    struct State
    {
        float cutoffHz;   // fréquence interne réellement appliquée
        float k;          // résonance
        float makeup;     // gain de compensation
        float baseCutoff; // valeur du potard
        float envelope;   // 0..1
        int mode;         // 0 LP (diode ladder), 1 HP, 2 BP (filtre à variable d'état)
        float svfHz, svfQ, svfBandGain;
    };

    explicit ResponseDisplay (std::function<State()> getState);
    ~ResponseDisplay() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void computeResponse (const State&);
    float xForFrequency (float hz) const;
    float yForDecibels (float db) const;
    juce::Rectangle<float> plotArea() const;

    std::function<State()> getState;
    State current {};

    static constexpr int fftOrder = 12;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr float displaySampleRate = 48000.0f;
    static constexpr float minDb = -36.0f, maxDb = 30.0f;

    juce::dsp::FFT fft { fftOrder };
    std::vector<float> fftData;
    std::vector<float> magnitudesDb;
    ravie::dsp::DiodeLadderFilter filter;
    juce::Path curve;
};
