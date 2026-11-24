#include "StepGrid.h"

#include <ravie/ui/RavieLookAndFeel.h>

namespace
{
const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C'" };
const char* controlNames[] = { "OCT", "GATE", "ACC", "SLD", "RATCH", "CHANCE" };

bool isBlackKey (int note) { const int n = note % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
} // namespace

StepGrid::StepGrid (std::function<acid::Pattern&()> p, std::atomic<int>& ps, std::function<int()> len)
    : getPattern (std::move (p)), playingStep (ps), getLength (std::move (len))
{
    startTimerHz (30);
}

float StepGrid::columnWidth() const { return ((float) getWidth() - labelWidth) / (float) acid::maxSteps; }

juce::Rectangle<float> StepGrid::noteArea() const
{
    const float h = (float) getHeight() - headerHeight - (float) numControlRows * controlRowHeight - gap;
    return { labelWidth, headerHeight, (float) getWidth() - labelWidth, h };
}

juce::Rectangle<float> StepGrid::controlRowArea (int rowIndex) const
{
    const float top = noteArea().getBottom() + gap + (float) rowIndex * controlRowHeight;
    return { labelWidth, top, (float) getWidth() - labelWidth, controlRowHeight };
}

void StepGrid::timerCallback()
{
    const int ps = playingStep.load (std::memory_order_relaxed);
    const auto v = pat().getVersion();
    const int len = getLength();
    if (ps != lastPlayingStep || v != lastVersion || len != lastLength || &pat() != lastPattern)
    {
        lastPattern = &pat();
        lastPlayingStep = ps;
        lastVersion = v;
        lastLength = len;
        repaint();
    }
}

void StepGrid::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    using namespace ravie::ui::colours;

    const float colW = columnWidth();
    const auto notes = noteArea();
    const float rowH = notes.getHeight() / (float) numNoteRows;
    const int length = getLength();
    const int playing = playingStep.load (std::memory_order_relaxed);
    const float right = (float) getWidth();

    // --- Fond général de la grille ---
    g.setColour (background);
    g.fillRect (juce::Rectangle<float> (labelWidth, 0.0f, right - labelWidth, (float) getHeight()));

    // --- Libellés à gauche ---
    g.setFont (monoFont (10.0f, true));
    for (int r = 0; r < numNoteRows; ++r)
    {
        const int note = numNoteRows - 1 - r;
        g.setColour (isBlackKey (note) ? outlineStrong : textDim);
        g.drawText (noteNames[note], juce::Rectangle<float> (0.0f, notes.getY() + r * rowH, labelWidth - 10.0f, rowH),
                    juce::Justification::centredRight);
    }
    for (int r = 0; r < numControlRows; ++r)
    {
        g.setColour (textDim);
        g.drawText (controlNames[r], controlRowArea (r).withX (0.0f).withWidth (labelWidth - 10.0f),
                    juce::Justification::centredRight);
    }

    // --- Lignes de notes : touches noires plus sombres ---
    for (int r = 0; r < numNoteRows; ++r)
    {
        const int note = numNoteRows - 1 - r;
        auto row = juce::Rectangle<float> (notes.getX(), notes.getY() + r * rowH, notes.getWidth(), rowH);
        g.setColour (isBlackKey (note) ? background : panel);
        g.fillRect (row);
        g.setColour (outline.withAlpha (0.5f));
        g.drawHorizontalLine ((int) row.getBottom(), row.getX(), row.getRight());
    }

    for (int i = 0; i < acid::maxSteps; ++i)
    {
        const float x = labelWidth + (float) i * colW;
        const auto s = pat().get (i);
        const bool active = i < length;
        const float alpha = active ? 1.0f : 0.22f;

        // Numéro de pas
        auto numCell = juce::Rectangle<float> (x, 0.0f, colW, headerHeight - 3.0f).reduced (1.0f, 0.0f);
        if (i == playing)
        {
            g.setColour (accent);
            g.fillRect (numCell);
        }
        g.setColour (i == playing ? highlight : (active ? (i % 4 == 0 ? text : textDim) : outline));
        g.drawText (juce::String (i + 1).paddedLeft ('0', 2), numCell, juce::Justification::centred);

        // Tête de lecture
        if (i == playing)
        {
            g.setColour (accent.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (x, headerHeight, colW, (float) getHeight() - headerHeight));
        }

        // Séparateurs : trait fort tous les 4 pas
        g.setColour (i % 4 == 0 ? outlineStrong : outline);
        g.fillRect (juce::Rectangle<float> (x, headerHeight, i % 4 == 0 ? 2.0f : 1.0f, (float) getHeight() - headerHeight));

        // Note
        if (s.gate)
        {
            const int r = numNoteRows - 1 - s.note;
            auto cell = juce::Rectangle<float> (x, notes.getY() + r * rowH, colW, rowH).reduced (3.0f, 1.5f);
            g.setColour (accent.withAlpha (alpha));
            g.fillRect (cell);
            if (s.accent)
            {
                g.setColour (highlight.withAlpha (alpha));
                g.fillRect (cell.removeFromTop (3.0f));
            }

            if (s.slide && i + 1 < acid::maxSteps)
            {
                g.setColour (accentBright.withAlpha (alpha));
                g.fillRect (juce::Rectangle<float> (cell.getRight(), cell.getCentreY() - 1.0f, colW * 0.5f + 3.0f, 2.0f));
            }
        }

        // Lignes de contrôle
        auto cellIn = [&] (int row) { return juce::Rectangle<float> (x, controlRowArea (row).getY(), colW, controlRowHeight).reduced (3.0f, 3.0f); };

        // OCT
        {
            auto c = cellIn (0);
            g.setColour (panelLight);
            g.fillRect (c);
            if (s.octave != 0)
            {
                g.setColour ((s.octave > 0 ? accentBright : text).withAlpha (alpha));
                g.drawText (s.octave > 0 ? "+1" : "-1", c, juce::Justification::centred);
            }
        }

        // GATE / ACC / SLIDE
        const bool stepFlags[] = { s.gate, s.accent, s.slide };
        const juce::Colour flagColours[] = { accent, highlight, accentBright };
        for (int f = 0; f < 3; ++f)
        {
            auto c = cellIn (f + 1);
            if (stepFlags[f])
            {
                g.setColour (flagColours[f].withAlpha (alpha));
                g.fillRect (c);
            }
            else
            {
                g.setColour (panelLight);
                g.fillRect (c);
                g.setColour (outline);
                g.drawRect (c, 1.0f);
            }
        }

        // RATCHET / CHANCE
        {
            auto c = cellIn (4);
            g.setColour (s.ratchet > 1 ? accent.withAlpha (alpha) : panelLight);
            g.fillRect (c);
            if (s.ratchet > 1)
            {
                g.setColour (highlight.withAlpha (alpha));
                g.drawText ("x" + juce::String (s.ratchet), c, juce::Justification::centred);
            }
            c = cellIn (5);
            g.setColour (panelLight);
            g.fillRect (c);
            if (s.chance > 0)
            {
                g.setColour (accentDim.withAlpha (alpha));
                g.fillRect (c.withWidth (c.getWidth() * s.chanceValue()));
                g.setColour (highlight.withAlpha (alpha));
                g.drawText (juce::String (juce::roundToInt (s.chanceValue() * 100.0f)), c, juce::Justification::centred);
            }
        }
    }

    // Cadre
    g.setColour (outlineStrong);
    g.drawRect (juce::Rectangle<float> (labelWidth, headerHeight, right - labelWidth, (float) getHeight() - headerHeight), 1.0f);
}

StepGrid::Hit StepGrid::hitTest (juce::Point<float> p) const
{
    Hit h;
    if (p.x < labelWidth)
        return h;

    h.step = juce::jlimit (0, acid::maxSteps - 1, (int) ((p.x - labelWidth) / columnWidth()));

    const auto notes = noteArea();
    if (p.y < notes.getY())
        return h;

    if (p.y < notes.getBottom())
    {
        const float rowH = notes.getHeight() / (float) numNoteRows;
        const int r = juce::jlimit (0, numNoteRows - 1, (int) ((p.y - notes.getY()) / rowH));
        h.row = Row::note;
        h.note = numNoteRows - 1 - r;
        return h;
    }

    for (int r = 0; r < numControlRows; ++r)
        if (controlRowArea (r).contains (controlRowArea (r).getX(), p.y))
            h.row = (Row) (r + 1);

    return h;
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    const auto h = hitTest (e.position);
    if (h.step < 0 || h.row == Row::none)
        return;

    auto s = pat().get (h.step);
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
        case Row::ratchet: s.ratchet = dragInt = (s.ratchet - 1 + (e.mods.isRightButtonDown() ? 3 : 1)) % 4 + 1; break;
        case Row::chance: s.chance = dragInt = (s.chance + (e.mods.isRightButtonDown() ? 3 : 1)) % 4; break;
        case Row::none: break;
    }

    pat().set (h.step, s);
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

    auto s = pat().get (h.step);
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
        case Row::ratchet: s.ratchet = dragInt; break;
        case Row::chance: s.chance = dragInt; break;
        case Row::octave:
        case Row::none: return;
    }

    if (s.pack() != pat().get (h.step).pack())
        pat().set (h.step, s);
}
