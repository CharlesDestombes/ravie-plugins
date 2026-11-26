#include "TriggerRow.h"

#include <ravie/ui/RavieLookAndFeel.h>

using acidfilter::StepState;

TriggerRow::TriggerRow (std::function<acidfilter::TriggerPattern&()> p, std::atomic<int>& ps, std::function<int()> len)
    : getPattern (std::move (p)), playingStep (ps), getLength (std::move (len))
{
    startTimerHz (30);
}

void TriggerRow::timerCallback()
{
    const int ps = playingStep.load (std::memory_order_relaxed);
    const auto v = getPattern().getVersion();
    const int len = getLength();
    if (ps != lastPlaying || v != lastVersion || len != lastLength || &getPattern() != lastPattern)
    {
        lastPattern = &getPattern();
        lastPlaying = ps;
        lastVersion = v;
        lastLength = len;
        repaint();
    }
}

juce::Rectangle<float> TriggerRow::cellArea (int step) const
{
    const float colW = ((float) getWidth() - labelWidth) / (float) acidfilter::maxSteps;
    return { labelWidth + (float) step * colW, headerHeight, colW, (float) getHeight() - headerHeight };
}

int TriggerRow::stepAt (float x) const
{
    if (x < labelWidth)
        return -1;
    const float colW = ((float) getWidth() - labelWidth) / (float) acidfilter::maxSteps;
    return juce::jlimit (0, acidfilter::maxSteps - 1, (int) ((x - labelWidth) / colW));
}

void TriggerRow::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;

    const int length = getLength();
    const int playing = playingStep.load (std::memory_order_relaxed);
    const float dim = isEnabled() ? 1.0f : 0.35f;

    g.setFont (monoFont (10.0f, true));
    g.setColour (textDim.withMultipliedAlpha (dim));
    g.drawText ("TRIG", juce::Rectangle<float> (0.0f, headerHeight, labelWidth - 10.0f, (float) getHeight() - headerHeight),
                juce::Justification::centredRight);

    for (int i = 0; i < acidfilter::maxSteps; ++i)
    {
        const auto col = cellArea (i);
        const bool active = i < length;
        const float alpha = (active ? 1.0f : 0.22f) * dim;

        // Numéro de pas
        auto num = juce::Rectangle<float> (col.getX(), 0.0f, col.getWidth(), headerHeight - 3.0f).reduced (1.0f, 0.0f);
        if (i == playing)
        {
            g.setColour (accent);
            g.fillRect (num);
        }
        g.setColour (i == playing ? highlight : (active ? (i % 4 == 0 ? text : textDim) : outline).withMultipliedAlpha (dim));
        g.drawText (juce::String (i + 1).paddedLeft ('0', 2), num, juce::Justification::centred);

        // Case
        auto cell = col.reduced (3.0f, 3.0f).withTrimmedLeft (i % 4 == 0 ? 1.0f : 0.0f);
        switch (getPattern().get (i))
        {
            case StepState::trigger:
                g.setColour (accent.withAlpha (alpha));
                g.fillRect (cell);
                break;
            case StepState::accent:
            {
                g.setColour (accent.withAlpha (alpha));
                g.fillRect (cell);
                const auto top = cell.withHeight (cell.getHeight() * 0.45f);
                g.setColour (highlight.withAlpha (alpha));
                g.fillRect (top);
                g.setColour (background.withAlpha (alpha));
                g.drawText ("ACC", top, juce::Justification::centred);
                break;
            }
            case StepState::off:
                g.setColour (panelLight);
                g.fillRect (cell);
                g.setColour (outline);
                g.drawRect (cell, 1.0f);
                break;
        }

        if (i == playing)
        {
            g.setColour (highlight);
            g.drawRect (cell.expanded (1.5f), 1.0f);
        }

        if (i % 4 == 0)
        {
            g.setColour (outlineStrong);
            g.fillRect (juce::Rectangle<float> (col.getX(), headerHeight, 2.0f, col.getHeight()));
        }
    }
}

void TriggerRow::mouseDown (const juce::MouseEvent& e)
{
    const int step = stepAt (e.position.x);
    if (step < 0 || e.position.y < headerHeight)
        return;

    const auto s = getPattern().get (step);
    paintState = s == StepState::off ? StepState::trigger : (s == StepState::trigger ? StepState::accent : StepState::off);
    getPattern().set (step, paintState);
    lastStep = step;
}

void TriggerRow::mouseDrag (const juce::MouseEvent& e)
{
    const int step = stepAt (e.position.x);
    if (step < 0 || step == lastStep)
        return;
    lastStep = step;
    if (getPattern().get (step) != paintState)
        getPattern().set (step, paintState);
}
