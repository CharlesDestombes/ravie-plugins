#include "StepGrid.h"

#include <ravie/ui/RavieLookAndFeel.h>

namespace
{
const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C'" };
const char* controlNames[] = { "OCT", "GATE", "ACC", "SLIDE" };

bool isBlackKey (int note) { const int n = note % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
} // namespace

StepGrid::StepGrid (acid::Pattern& p, std::atomic<int>& ps, std::function<int()> len)
    : pattern (p), playingStep (ps), getLength (std::move (len))
{
    startTimerHz (30);
}

float StepGrid::columnWidth() const { return ((float) getWidth() - labelWidth) / (float) acid::maxSteps; }

juce::Rectangle<float> StepGrid::noteArea() const
{
    const float h = (float) getHeight() - 4.0f * controlRowHeight - gap;
    return { labelWidth, 0.0f, (float) getWidth() - labelWidth, h };
}

juce::Rectangle<float> StepGrid::controlRowArea (int rowIndex) const
{
    const float top = noteArea().getBottom() + gap + (float) rowIndex * controlRowHeight;
    return { labelWidth, top, (float) getWidth() - labelWidth, controlRowHeight };
}

void StepGrid::timerCallback()
{
    const int ps = playingStep.load (std::memory_order_relaxed);
    const auto v = pattern.getVersion();
    const int len = getLength();
    if (ps != lastPlayingStep || v != lastVersion || len != lastLength)
    {
        lastPlayingStep = ps;
        lastVersion = v;
        lastLength = len;
        repaint();
    }
}

void StepGrid::paint (juce::Graphics& g)
{
    using namespace ravie::ui::colours;

    const float colW = columnWidth();
    const auto notes = noteArea();
    const float rowH = notes.getHeight() / (float) numNoteRows;
    const int length = getLength();
    const int playing = playingStep.load (std::memory_order_relaxed);

    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));

    // --- Libellés à gauche ---
    for (int r = 0; r < numNoteRows; ++r)
    {
        const int note = numNoteRows - 1 - r;
        g.setColour (isBlackKey (note) ? textDim.darker (0.3f) : textDim);
        g.drawText (noteNames[note], juce::Rectangle<float> (0.0f, notes.getY() + r * rowH, labelWidth - 8.0f, rowH),
                    juce::Justification::centredRight);
    }
    for (int r = 0; r < 4; ++r)
    {
        g.setColour (textDim);
        g.drawText (controlNames[r], controlRowArea (r).withX (0.0f).withWidth (labelWidth - 8.0f),
                    juce::Justification::centredRight);
    }

    // --- Fond des lignes de notes (touches noires plus sombres) ---
    for (int r = 0; r < numNoteRows; ++r)
    {
        const int note = numNoteRows - 1 - r;
        g.setColour (isBlackKey (note) ? background : panel);
        g.fillRect (juce::Rectangle<float> (notes.getX(), notes.getY() + r * rowH, notes.getWidth(), rowH));
    }

    for (int i = 0; i < acid::maxSteps; ++i)
    {
        const float x = labelWidth + (float) i * colW;
        const auto s = pattern.get (i);
        const bool active = i < length;
        const float alpha = active ? 1.0f : 0.25f;

        // Repère tous les 4 pas
        if (i % 4 == 0)
        {
            g.setColour (outline.brighter (0.25f));
            g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
        }
        else
        {
            g.setColour (outline);
            g.drawVerticalLine ((int) x, notes.getY(), notes.getBottom());
        }

        // Tête de lecture
        if (i == playing)
        {
            g.setColour (accent.withAlpha (0.12f));
            g.fillRect (juce::Rectangle<float> (x, 0.0f, colW, (float) getHeight()));
        }

        // Note
        if (s.gate)
        {
            const int r = numNoteRows - 1 - s.note;
            auto cell = juce::Rectangle<float> (x, notes.getY() + r * rowH, colW, rowH).reduced (2.0f, 1.5f);
            g.setColour ((s.accent ? accent2 : accent).withAlpha (alpha));
            g.fillRoundedRectangle (cell, 3.0f);

            if (s.slide && i + 1 < acid::maxSteps)
            {
                g.setColour (accent3.withAlpha (alpha));
                g.fillRect (juce::Rectangle<float> (cell.getRight(), cell.getCentreY() - 1.5f, colW * 0.5f, 3.0f));
            }
        }

        // Lignes de contrôle
        auto cellIn = [&] (int row) { return juce::Rectangle<float> (x, controlRowArea (row).getY(), colW, controlRowHeight).reduced (3.0f, 3.0f); };

        // OCT
        {
            auto c = cellIn (0);
            g.setColour (panel.brighter (0.05f));
            g.fillRoundedRectangle (c, 3.0f);
            if (s.octave != 0)
            {
                g.setColour (text.withAlpha (alpha));
                g.drawText (s.octave > 0 ? "UP" : "DN", c, juce::Justification::centred);
            }
        }

        const bool stepFlags[] = { s.gate, s.accent, s.slide };
        const juce::Colour flagColours[] = { accent, accent2, accent3 };
        for (int f = 0; f < 3; ++f)
        {
            auto c = cellIn (f + 1);
            g.setColour (stepFlags[f] ? flagColours[f].withAlpha (alpha) : panel.brighter (0.05f));
            g.fillRoundedRectangle (c, 3.0f);
        }

        // Numéro de pas
        if (i == playing)
        {
            g.setColour (accent);
            g.fillRect (juce::Rectangle<float> (x, (float) getHeight() - 2.0f, colW, 2.0f));
        }
    }

    g.setColour (outline.brighter (0.25f));
    g.drawRect (getLocalBounds().toFloat().withLeft (labelWidth), 1.0f);
}

StepGrid::Hit StepGrid::hitTest (juce::Point<float> p) const
{
    Hit h;
    if (p.x < labelWidth)
        return h;

    h.step = juce::jlimit (0, acid::maxSteps - 1, (int) ((p.x - labelWidth) / columnWidth()));

    const auto notes = noteArea();
    if (p.y < notes.getBottom())
    {
        const float rowH = notes.getHeight() / (float) numNoteRows;
        const int r = juce::jlimit (0, numNoteRows - 1, (int) ((p.y - notes.getY()) / rowH));
        h.row = Row::note;
        h.note = numNoteRows - 1 - r;
        return h;
    }

    for (int r = 0; r < 4; ++r)
        if (controlRowArea (r).contains (controlRowArea (r).getX(), p.y))
            h.row = (Row) (r + 1);

    return h;
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    const auto h = hitTest (e.position);
    if (h.step < 0 || h.row == Row::none)
        return;

    auto s = pattern.get (h.step);
    dragRow = h.row;
    lastDragStep = h.step;

    switch (h.row)
    {
        case Row::note:
            dragErase = s.gate && s.note == h.note;
            if (dragErase)
                s.gate = false;
            else
            {
                s.gate = true;
                s.note = h.note;
            }
            break;
        case Row::octave: s.octave = s.octave == 0 ? 1 : (s.octave == 1 ? -1 : 0); break;
        case Row::gate: s.gate = dragValue = ! s.gate; break;
        case Row::accent: s.accent = dragValue = ! s.accent; break;
        case Row::slide: s.slide = dragValue = ! s.slide; break;
        case Row::none: break;
    }

    pattern.set (h.step, s);
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    auto h = hitTest (e.position);
    if (h.step < 0)
        return;
    applyDrag (h);
}

void StepGrid::applyDrag (const Hit& h)
{
    if (dragRow == Row::none || dragRow == Row::octave)
        return;

    // En mode notes, on autorise de changer de note sur le même pas en glissant verticalement
    if (h.step == lastDragStep && dragRow != Row::note)
        return;
    lastDragStep = h.step;

    auto s = pattern.get (h.step);
    switch (dragRow)
    {
        case Row::note:
            if (h.row != Row::note)
                return;
            if (dragErase)
                s.gate = false;
            else
            {
                s.gate = true;
                s.note = h.note;
            }
            break;
        case Row::gate: s.gate = dragValue; break;
        case Row::accent: s.accent = dragValue; break;
        case Row::slide: s.slide = dragValue; break;
        case Row::octave:
        case Row::none: return;
    }

    if (s.pack() != pattern.get (h.step).pack())
        pattern.set (h.step, s);
}
