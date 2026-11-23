#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

class RiftAudioProcessor;

/**
    Visualisation en direct :
    - en fond, la forme d'onde des 6 dernières secondes capturées (à droite = maintenant) ;
    - par-dessus, chaque grain actif : position dans le passé (x), hauteur (y),
      traînée dans le sens de lecture, blanc = grain à l'envers ;
    - flash du cadre à chaque stutter, mention FROZEN en mode freeze.
*/
class CloudDisplay : public juce::Component, private juce::Timer
{
public:
    explicit CloudDisplay (RiftAudioProcessor&);
    ~CloudDisplay() override { stopTimer(); }

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    // Rémanence : chaque grain laisse une trace qui s'estompe
    struct Particle
    {
        float age = 0.0f, pitch = 0.0f, life = 0.0f;
        bool reverse = false;
    };
    std::array<Particle, 768> particles {};
    size_t nextParticle = 0;

    RiftAudioProcessor& processor;
    int lastStutterCount = 0;
    float stutterFlash = 0.0f;
};
