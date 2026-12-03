#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/SegmentedChoice.h>

#include "PluginProcessor.h"

namespace verdict::ui
{
/** Base des pages : rafraîchie au rythme de l'écran (limité à "fps"), seulement quand elle est visible. */
class Page : public juce::Component
{
public:
    explicit Page (VerdictAudioProcessor& p, double fps = 60.0)
        : processor (p), frameIntervalMs (1000.0 / fps), vblank (this, [this] (double) { tick(); })
    {
    }

protected:
    virtual void refresh() { repaint(); }
    VerdictAudioProcessor& processor;

private:
    void tick()
    {
        if (! isShowing())
            return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastFrameMs < frameIntervalMs - 2.0)
            return;
        lastFrameMs = now;
        refresh();
    }

    double frameIntervalMs, lastFrameMs = 0.0;
    juce::VBlankAttachment vblank;
};

/**
    Lissage d'affichage : les mesures arrivent par à-coups (une trame d'analyse toutes les ~40 ms),
    l'écran les rejoint en douceur. Si rien n'a été dessiné depuis longtemps, on saute directement à la valeur.
*/
struct DisplaySmoother
{
    /** Coefficient de rapprochement pour cette image, avec la constante de temps donnée (s). */
    float coefficient (float tauSeconds) const { return dt > 0.25 ? 1.0f : 1.0f - (float) std::exp (-dt / tauSeconds); }
    void nextFrame()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        dt = last <= 0.0 ? 1.0 : (now - last) / 1000.0;
        last = now;
    }
    double dt = 1.0, last = 0.0;
};

class ComparePage;
class SpectrumPage;
class LoudnessPage;
class StereoPage;
class SystemsPage;
class ReportPage;
class MaskingPage;
} // namespace verdict::ui

class VerdictAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VerdictAudioProcessorEditor (VerdictAudioProcessor&);
    ~VerdictAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void showPage (int index);

    /** Cette vue est celle de la fenêtre flottante (et non celle qu'Ableton affiche). */
    void setFloating (bool shouldBeFloating);

    /** Fenêtre flottante : indépendante de la fenêtre du plug-in, elle reste affichée
        quand Ableton cache les plug-ins des autres pistes. */
    static void openFloatingWindow (VerdictAudioProcessor&);
    static void closeFloatingWindow (VerdictAudioProcessor&);

private:
    void timerCallback() override;
    void updateDetachedState();

    VerdictAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::SegmentedChoice listenSelector;
    ravie::ui::Toggle matchToggle, monoToggle, syncToggle;
    ravie::ui::Choice systemChoice, soloChoice;
    juce::TextButton resetButton { "RESET" };
    juce::TextButton floatButton { "FENETRE FLOTTANTE" }, bringBackButton { "RAMENER VERDICT ICI" };
    bool isFloating = false, detached = false;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<juce::Component> pages;
    int currentPage = 0;
    juce::Rectangle<int> monitorBar, contentArea, sourceArea;
    bool listeningRefShown = false;
    bool exportingShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerdictAudioProcessorEditor)
};
