#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/SegmentedChoice.h>

#include "PluginProcessor.h"

namespace verdict::ui
{
/** Base des pages : rafraîchie régulièrement. */
class Page : public juce::Component, private juce::Timer
{
public:
    explicit Page (VerdictAudioProcessor& p) : processor (p) { startTimerHz (15); }
    ~Page() override { stopTimer(); }

protected:
    virtual void refresh() { repaint(); }
    VerdictAudioProcessor& processor;

private:
    void timerCallback() override
    {
        if (isShowing())
            refresh();
    }
};

class ComparePage;
class SpectrumPage;
class LoudnessPage;
class StereoPage;
class SystemsPage;
class ReportPage;
} // namespace verdict::ui

class VerdictAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VerdictAudioProcessorEditor (VerdictAudioProcessor&);
    ~VerdictAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void showPage (int index);

private:
    void timerCallback() override;

    VerdictAudioProcessor& processor;
    ravie::ui::RavieLookAndFeel lookAndFeel;

    ravie::ui::SegmentedChoice listenSelector;
    ravie::ui::Toggle matchToggle, monoToggle, syncToggle;
    ravie::ui::Choice systemChoice, soloChoice;
    juce::TextButton resetButton { "RESET" };
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<juce::Component> pages;
    int currentPage = 0;
    juce::Rectangle<int> monitorBar, contentArea;
    bool exportingShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerdictAudioProcessorEditor)
};
