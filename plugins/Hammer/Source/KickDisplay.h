#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "HammerEngine.h"

#include <vector>

class HammerAudioProcessor;

/**
    Dessine le kick tel qu'il sonnera : le moteur est rejoué hors-ligne à chaque
    changement de réglage (même code que le plugin, donc ce qu'on voit = ce qu'on entend).
    Superpose la courbe de pitch, les zones attaque / maintien / queue,
    et une tête de lecture à chaque frappe.
*/
class KickDisplay : public juce::Component, private juce::Timer
{
public:
    explicit KickDisplay (HammerAudioProcessor&);
    ~KickDisplay() override { stopTimer(); }

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void renderKick (const hammer::KickParams&);
    static uint64_t hashParams (const hammer::KickParams&);

    HammerAudioProcessor& processor;
    hammer::HammerEngine engine;
    hammer::KickParams shown;
    std::vector<float> samples;
    uint64_t lastHash = 0;
    float peakDb = -100.0f;

    static constexpr double renderRate = 48000.0;

    int lastTriggerCount = 0;
    double triggerTime = -10.0;
};
