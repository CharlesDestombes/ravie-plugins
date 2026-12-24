#include "PluginEditor.h"

using namespace ravie::ui;
using namespace euclide;

namespace
{
struct Column
{
    const char* title;
    int width;
};
// # | ON | SOUND | PATTERN | STEPS HITS ROT ACC | RATE | CHANCE TUNE DECAY DRIVE LEVEL PAN NOTE
const Column columns[] = { { "#", 28 },     { "ON", 30 },     { "SOUND", 124 }, { "PATTERN", 196 }, { "STEPS", 46 }, { "HITS", 46 },
                           { "ROT", 46 },   { "ACC", 46 },    { "RATE", 64 },   { "CHANCE", 52 },   { "TUNE", 50 },  { "DECAY", 54 },
                           { "DRIVE", 46 }, { "LEVEL", 54 },  { "PAN", 46 },    { "NOTE", 54 } };
constexpr int numColumns = (int) (sizeof (columns) / sizeof (columns[0]));
constexpr int columnGap = 4;
constexpr int rowH = 40;
constexpr int kw = 72;

const char* barParams[] = { "steps", "hits", "rot", "acc", "chance", "tune", "decay", "drive", "level", "pan", "note" };
const char* barTips[] = {
    "STEPS : longueur du motif en pas. 16 = une mesure en 1/16, 12 ou 13 = polyrythmie qui tourne contre la mesure",
    "HITS : nombre de coups, repartis le plus regulierement possible sur les pas (l'algorithme euclidien)",
    "ROT : fait tourner le motif d'un pas (decale tous les coups)",
    "ACC : nombre de coups accentues (velocite 127), eux aussi repartis regulierement",
    "CHANCE : probabilite que chaque coup soit joue. En dessous de 100 %, le motif vit tout seul",
    "TUNE : hauteur du son, en demi-tons",
    "DECAY : longueur du son (x1 = reglage d'origine)",
    "DRIVE : saturation de la piste",
    "LEVEL : volume de la piste, en dB",
    "PAN : position stereo",
    "NOTE : note MIDI envoyee (et ecoutee en entree). Par defaut : General MIDI, compatible Drum Rack" };
} // namespace

//==============================================================================
void EuclideLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                                           float maxSliderPos, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearBar)
    {
        RavieLookAndFeel::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }
    using namespace colours;
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (0.5f);
    g.setColour (panelLight);
    g.fillRect (r);
    const bool bipolar = (bool) slider.getProperties()["bipolar"];
    const float from = bipolar ? r.getCentreX() : r.getX();
    const float to = juce::jlimit (r.getX(), r.getRight(), sliderPos);
    auto fill = juce::Rectangle<float> (juce::jmin (from, to), r.getY() + 1.0f, std::abs (to - from), r.getHeight() - 2.0f);
    g.setColour (slider.isEnabled() ? accentDim.brighter (0.25f) : outline);
    g.fillRect (fill);
    g.setColour (slider.isEnabled() ? accent : outlineStrong);
    g.fillRect (juce::Rectangle<float> (to - 1.0f, r.getY() + 1.0f, 2.0f, r.getHeight() - 2.0f));
    if (bipolar)
    {
        g.setColour (outlineStrong);
        g.drawVerticalLine ((int) r.getCentreX(), r.getY() + 2.0f, r.getBottom() - 2.0f);
    }
    g.setColour (slider.isMouseOverOrDragging() ? accent : outlineStrong);
    g.drawRect (r, 1.0f);
}

juce::Label* EuclideLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = RavieLookAndFeel::createSliderTextBox (s);
    if (s.getSliderStyle() == juce::Slider::LinearBar)
    {
        l->setFont (monoFont (11.0f, true));
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, colours::text);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    }
    return l;
}

void ValueBar::attach (juce::Component& parent, juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, bool bipolar,
                       const juce::String& tip)
{
    slider.setSliderSnapsToMousePosition (false);
    slider.setMouseDragSensitivity (180);
    slider.setTextBoxIsEditable (false);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    slider.setTooltip (tip);
    parent.addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
    if (auto* param = apvts.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

//==============================================================================
void RingView::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (int t = 0; t < numTracks; ++t)
    {
        const auto c = processor.hitCount[(size_t) t].load();
        if (c != seenHits[(size_t) t])
        {
            seenHits[(size_t) t] = c;
            flashUntil[(size_t) t] = now + 110.0;
        }
    }
    repaint();
}

RingView::RingView (EuclideAudioProcessor& p) : processor (p)
{
    setTooltip ("Clic sur un pas : ajoute ou retire un coup (glisse pour en peindre plusieurs). "
                "Centre : PLAY / PAUSE (sans lancer Ableton). Clic droit au centre : retour au debut. Clic droit sur un pas : sa velocite et sa chance.");
    startTimerHz (30);
}

RingView::Geometry RingView::geometry() const noexcept
{
    const auto r = getLocalBounds().toFloat();
    Geometry geo;
    geo.centre = r.getCentre();
    geo.outer = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f - 12.0f;
    geo.inner = geo.outer * 0.27f;
    geo.button = geo.inner * 0.72f;
    return geo;
}

bool RingView::overButton (juce::Point<float> p) const noexcept
{
    const auto geo = geometry();
    return p.getDistanceFrom (geo.centre) <= geo.button;
}

RingView::StepRef RingView::stepAt (juce::Point<float> p, int onlyTrack) const noexcept
{
    const auto geo = geometry();
    const float dist = p.getDistanceFrom (geo.centre);
    const float spacing = (geo.outer - geo.inner) / (float) (numTracks - 1);
    StepRef best;
    float bestErr = spacing * 0.5f;
    for (int t = 0; t < numTracks; ++t)
    {
        if (onlyTrack >= 0 && t != onlyTrack)
            continue;
        const float err = std::abs (dist - geo.radius (t));
        if (err < bestErr || (onlyTrack >= 0 && err < spacing * 1.5f))
        {
            bestErr = err;
            best.track = t;
        }
    }
    if (best.track < 0)
        return {};
    const int steps = processor.readTrack (best.track).steps;
    // 0 en haut, sens des aiguilles d'une montre (comme getPointOnCircumference)
    float a = std::atan2 (p.x - geo.centre.x, geo.centre.y - p.y);
    if (a < 0.0f)
        a += juce::MathConstants<float>::twoPi;
    best.pos = juce::roundToInt (a / juce::MathConstants<float>::twoPi * (float) steps) % steps;
    return best;
}

namespace
{
/** Menu d'un pas (clic droit) : vélocité, chance, groupe de coupure de la piste. Ids 100+ / 200+ / 300+. */
void addStepItems (juce::PopupMenu& m, EuclideAudioProcessor& p, int track, int pos)
{
    juce::PopupMenu vel, chance, choke;
    static const char* velNames[] = { "Auto (motif et accents)", "Douce", "Moyenne", "Forte" };
    static const char* chanceNames[] = { "100 % (celle de la piste)", "75 %", "50 %", "25 %" };
    static const char* chokeNames[] = { "Aucun", "A", "B", "C" };
    for (int i = 0; i < 4; ++i)
    {
        vel.addItem (100 + i, velNames[i], true, p.getStepVelocity (track, pos) == i);
        chance.addItem (200 + i, chanceNames[i], true, p.getStepChance (track, pos) == i);
        choke.addItem (300 + i, chokeNames[i], true, (int) p.apvts.getRawParameterValue (trackParam (track, "choke"))->load() == i);
    }
    m.addSectionHeader ("Pas " + juce::String (pos + 1));
    m.addSubMenu ("Velocite du pas", vel);
    m.addSubMenu ("Chance du pas", chance);
    m.addSeparator();
    m.addSubMenu ("Groupe de coupure de la piste", choke);
}

bool handleStepItem (int id, EuclideAudioProcessor& p, int track, int pos)
{
    if (id >= 100 && id < 104)
        p.setStepVelocity (track, pos, id - 100);
    else if (id >= 200 && id < 204)
        p.setStepChance (track, pos, id - 200);
    else if (id >= 300 && id < 304)
    {
        if (auto* param = p.apvts.getParameter (trackParam (track, "choke")))
            param->setValueNotifyingHost (param->convertTo0to1 ((float) (id - 300)));
    }
    else
        return false;
    return true;
}
} // namespace

void RingView::mouseDown (const juce::MouseEvent& e)
{
    lastPainted = {};
    paintTrack = -1;
    if (overButton (e.position))
    {
        if (e.mods.isPopupMenu())
            processor.rewind();
        else
            processor.togglePlay();
        return;
    }
    const auto ref = stepAt (e.position);
    if (ref.track < 0)
        return;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        addStepItems (m, processor, ref.track, ref.pos);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                         [safe = juce::Component::SafePointer<RingView> (this), ref] (int id)
                         {
                             if (safe != nullptr && handleStepItem (id, safe->processor, ref.track, ref.pos))
                                 safe->repaint();
                         });
        return;
    }
    paintTrack = ref.track;
    paintValue = ! processor.stepHit (ref.track, processor.readTrack (ref.track), ref.pos);
    processor.setStep (ref.track, ref.pos, paintValue);
    lastPainted = ref;
    repaint();
}

void RingView::mouseDrag (const juce::MouseEvent& e)
{
    if (paintTrack < 0)
        return;
    const auto ref = stepAt (e.position, paintTrack); // on reste sur l'anneau de départ
    if (ref.track < 0 || ref == lastPainted)
        return;
    processor.setStep (ref.track, ref.pos, paintValue);
    lastPainted = ref;
    hover = ref;
    repaint();
}

void RingView::mouseUp (const juce::MouseEvent&)
{
    paintTrack = -1;
}

void RingView::mouseMove (const juce::MouseEvent& e)
{
    hoverButton = overButton (e.position);
    hover = hoverButton ? StepRef {} : stepAt (e.position);
    setMouseCursor (hoverButton || hover.track >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void RingView::mouseExit (const juce::MouseEvent&)
{
    hover = {};
    hoverButton = false;
}

void RingView::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto geo = geometry();
    const auto centre = geo.centre;
    const float outer = geo.outer;
    const double now = juce::Time::getMillisecondCounterHiRes();
    const bool playing = processor.transportPlaying.load();
    const int state = processor.transportState.load();

    for (int t = 0; t < numTracks; ++t)
    {
        const auto ts = processor.readTrack (t);
        const float radius = geo.radius (t);
        const float alpha = ts.on ? 1.0f : 0.25f;
        const bool flash = now < flashUntil[(size_t) t];
        const int playingStep = playing ? processor.playStep[(size_t) t].load() : -1;

        g.setColour (outline.withMultipliedAlpha (alpha));
        g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre), 1.0f);

        // Polygone qui relie les coups : la « forme » du rythme
        juce::Path poly;
        int count = 0;
        for (int i = 0; i < ts.steps; ++i)
            if (processor.stepHit (t, ts, i))
            {
                const float a = juce::MathConstants<float>::twoPi * (float) i / (float) ts.steps;
                const auto p = centre.getPointOnCircumference (radius, a);
                if (count == 0)
                    poly.startNewSubPath (p);
                else
                    poly.lineTo (p);
                ++count;
            }
        if (count > 1)
        {
            poly.closeSubPath();
            g.setColour (accent.withAlpha ((flash ? 0.45f : 0.16f) * alpha));
            g.strokePath (poly, juce::PathStrokeType (1.0f));
        }

        const float dotR = juce::jlimit (2.0f, 6.0f, radius * 3.14159f / (float) juce::jmax (ts.steps, 8) * 0.42f);
        for (int i = 0; i < ts.steps; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) ts.steps;
            const auto p = centre.getPointOnCircumference (radius, a);
            const bool hit = processor.stepHit (t, ts, i);
            const bool acc = isAccent (ts.steps, ts.hits, ts.rot, ts.acc, i);
            auto dot = juce::Rectangle<float> (dotR * 2.0f, dotR * 2.0f).withCentre (p);
            if (hit)
            {
                const bool lit = i == playingStep && flash;
                g.setColour ((lit ? highlight : (acc ? accentBright : accent)).withMultipliedAlpha (alpha));
                g.fillEllipse (acc ? dot.expanded (1.2f) : dot);
            }
            else
            {
                g.setColour (panelLight.withMultipliedAlpha (alpha));
                g.fillEllipse (dot.reduced (dotR * 0.35f));
                g.setColour (outlineStrong.withMultipliedAlpha (alpha));
                g.drawEllipse (dot.reduced (dotR * 0.35f), 0.8f);
            }
            if (processor.isFlipped (t, i)) // pas retouché à la main : petit point clair au centre
            {
                g.setColour (highlight.withMultipliedAlpha (alpha));
                g.fillEllipse (juce::Rectangle<float> (2.0f, 2.0f).withCentre (p));
            }
            if (hover.track == t && hover.pos == i)
            {
                g.setColour (text.withAlpha (0.8f));
                g.drawEllipse (dot.expanded (3.0f), 1.0f);
            }
            if (i == playingStep)
            {
                g.setColour (highlight.withMultipliedAlpha (alpha));
                g.drawEllipse (dot.expanded (2.5f), 1.2f);
            }
        }
    }

    // Centre : bouton Play / Pause
    const auto button = juce::Rectangle<float> (geo.button * 2.0f, geo.button * 2.0f).withCentre (centre);
    const bool running = state == EuclideAudioProcessor::hostPlaying || state == EuclideAudioProcessor::internalPlaying;
    g.setColour (running ? accent.withAlpha (hoverButton ? 0.55f : 0.35f) : (hoverButton ? panelLight.brighter (0.15f) : panelLight));
    g.fillEllipse (button);
    g.setColour (running ? accentBright : (hoverButton ? text : outlineStrong));
    g.drawEllipse (button, running ? 1.6f : 1.0f);

    const float icon = geo.button * 0.42f;
    const auto iconCentre = centre.translated (0.0f, -geo.button * 0.18f);
    g.setColour (running ? highlight : text);
    if (running) // deux barres = Pause
    {
        const float w = icon * 0.32f;
        g.fillRect (juce::Rectangle<float> (w, icon * 1.1f).withCentre (iconCentre.translated (-w * 0.85f, 0.0f)));
        g.fillRect (juce::Rectangle<float> (w, icon * 1.1f).withCentre (iconCentre.translated (w * 0.85f, 0.0f)));
    }
    else // triangle = Play
    {
        juce::Path tri;
        tri.addTriangle (iconCentre.x - icon * 0.4f, iconCentre.y - icon * 0.55f, iconCentre.x - icon * 0.4f, iconCentre.y + icon * 0.55f,
                         iconCentre.x + icon * 0.6f, iconCentre.y);
        g.fillPath (tri);
    }

    juce::String caption;
    switch (state)
    {
        case EuclideAudioProcessor::hostPlaying: caption = "SYNC"; break;
        case EuclideAudioProcessor::internalPlaying: caption = "PLAY"; break;
        case EuclideAudioProcessor::hostPaused: caption = "MUTE"; break;
        case EuclideAudioProcessor::internalPaused: caption = "PAUSE"; break;
        default: caption = "PLAY"; break;
    }
    g.setColour (running ? accentBright : textDim);
    g.setFont (monoFont (11.0f, true));
    g.drawText (caption, juce::Rectangle<float> (geo.button * 2.0f, 14.0f).withCentre (centre.translated (0.0f, geo.button * 0.38f)),
                juce::Justification::centred);
    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    g.drawText (juce::String (juce::roundToInt (processor.displayBpm.load())) + " BPM",
                juce::Rectangle<float> (geo.button * 2.0f, 12.0f).withCentre (centre.translated (0.0f, geo.button * 0.68f)),
                juce::Justification::centred);

    // Repère du premier pas (en haut)
    g.setColour (accent);
    juce::Path tri;
    tri.addTriangle (centre.x - 5.0f, centre.y - outer - 11.0f, centre.x + 5.0f, centre.y - outer - 11.0f, centre.x, centre.y - outer - 4.0f);
    g.fillPath (tri);
}

//==============================================================================
StripView::StripView (EuclideAudioProcessor& p, int t) : processor (p), track (t)
{
    setTooltip ("Clic : ajoute ou retire un coup a la main (par-dessus le motif euclidien). Clic droit : velocite et chance du pas, groupe de coupure, sample, effacer les retouches. "
                "Glisse un fichier audio ici pour remplacer le son par ton sample.");
}

void StripView::mouseDown (const juce::MouseEvent& e)
{
    const auto ts = processor.readTrack (track);
    const int pos = (int) (e.position.x / ((float) getWidth() / (float) maxSteps));
    if (e.mods.isPopupMenu())
    {
        showMenu (pos >= 0 && pos < ts.steps ? pos : -1);
        return;
    }
    if (pos >= 0 && pos < ts.steps)
    {
        processor.toggleStep (track, pos);
        repaint();
    }
}

void StripView::showMenu (int pos)
{
    juce::PopupMenu m;
    if (pos >= 0)
    {
        addStepItems (m, processor, track, pos);
        m.addSeparator();
    }
    m.addItem (1, "Charger un sample...");
    m.addItem (2, "Retirer le sample (" + (processor.hasSample (track) ? processor.getSampleName (track) : juce::String ("aucun")) + ")",
               processor.hasSample (track));
    m.addItem (3, "Effacer les pas modifies a la main", processor.hasStepEdits (track));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<StripView> (this), pos] (int id)
    {
        if (safe == nullptr)
            return;
        if (pos >= 0 && handleStepItem (id, safe->processor, safe->track, pos))
        {
            safe->repaint();
            return;
        }
        if (id == 1)
        {
            safe->chooser = std::make_unique<juce::FileChooser> ("Sample de la piste " + juce::String (safe->track + 1),
                                                                 juce::File(), "*.wav;*.aif;*.aiff;*.flac");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                        [safe] (const juce::FileChooser& fc)
                                        {
                                            if (safe != nullptr && fc.getResult().existsAsFile())
                                                safe->processor.loadSampleFile (safe->track, fc.getResult());
                                        });
        }
        else if (id == 2)
            safe->processor.clearSample (safe->track);
        else if (id == 3)
            safe->processor.clearSteps (safe->track);
        safe->repaint();
    });
}

bool StripView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac"))
            return true;
    return false;
}

void StripView::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac") && processor.loadSampleFile (track, juce::File (f)))
            break;
    repaint();
}

void StripView::paint (juce::Graphics& g)
{
    using namespace colours;
    const auto ts = processor.readTrack (track);
    const int playing = processor.transportPlaying.load() ? processor.playStep[(size_t) track].load() : -1;
    auto r = getLocalBounds().toFloat();
    g.setColour (background);
    g.fillRect (r);
    const float w = r.getWidth() / (float) maxSteps;
    for (int i = 0; i < ts.steps; ++i)
    {
        auto cell = juce::Rectangle<float> (r.getX() + (float) i * w, r.getY(), w, r.getHeight()).reduced (0.75f, 3.0f);
        const bool hit = processor.stepHit (track, ts, i);
        const bool acc = hit && isAccent (ts.steps, ts.hits, ts.rot, ts.acc, i);
        const float alpha = ts.on ? 1.0f : 0.3f;
        // Fond de la case d'abord, le coup par-dessus
        g.setColour (panelLight.withMultipliedAlpha (alpha));
        g.fillRect (cell);
        if (hit)
        {
            const int sv = processor.getStepVelocity (track, i);
            const bool loud = sv == 3 || (sv == 0 && acc);
            const float trim = sv == 1 ? 0.6f : (loud ? 0.0f : 0.3f);
            const float chanceAlpha = 1.0f - 0.2f * (float) processor.getStepChance (track, i);
            g.setColour ((loud ? accentBright : accent).withMultipliedAlpha (alpha * chanceAlpha));
            g.fillRect (cell.withTrimmedTop (cell.getHeight() * trim));
        }
        if (processor.getStepChance (track, i) > 0) // pas au hasard : petit « ? »
        {
            g.setColour (text.withMultipliedAlpha (alpha));
            g.setFont (monoFont (8.0f, true));
            g.drawText ("?", cell.withHeight (10.0f), juce::Justification::centred);
        }
        if (i % 4 == 0)
        {
            g.setColour (outlineStrong);
            g.fillRect (juce::Rectangle<float> (cell.getX() - 0.75f, r.getBottom() - 2.0f, 1.0f, 2.0f));
        }
        if (processor.isFlipped (track, i)) // pas retouché à la main : petit repère
        {
            g.setColour (highlight.withMultipliedAlpha (alpha));
            g.fillRect (cell.withHeight (2.0f));
        }
        if (i == playing)
        {
            g.setColour (highlight);
            g.drawRect (cell.expanded (0.5f, 1.5f), 1.0f);
        }
    }
    if (processor.hasSample (track))
    {
        g.setFont (monoFont (9.0f, true));
        g.setColour (highlight.withAlpha (0.85f));
        g.drawText ("SMP " + processor.getSampleName (track).toUpperCase(), r.reduced (4.0f, 0.0f), juce::Justification::centredRight, true);
    }
    g.setColour (outline);
    g.drawRect (r, 1.0f);
}

//==============================================================================
MidiDragTile::MidiDragTile (EuclideAudioProcessor& p) : processor (p)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Glisse cette tuile sur une piste MIDI d'Ableton (un Drum Rack par exemple) : tu obtiens 4 mesures du motif. Clic : ouvre le dossier des clips.");
}

void MidiDragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (isMouseOverOrDragging() ? colours::accent : colours::accentDim);
    g.fillRect (r);
    g.setColour (colours::accentBright);
    g.drawRect (r, 1.0f);
    const float dash[] = { 3.0f, 3.0f };
    g.setColour (colours::highlight.withAlpha (0.5f));
    auto inner = r.reduced (6.0f);
    g.drawDashedLine ({ inner.getX(), inner.getY(), inner.getRight(), inner.getY() }, dash, 2);
    g.drawDashedLine ({ inner.getX(), inner.getBottom(), inner.getRight(), inner.getBottom() }, dash, 2);
    g.setColour (colours::highlight);
    g.setFont (monoFont (13.0f, true));
    g.drawText ("DRAG MIDI", r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centredBottom);
    g.setFont (monoFont (9.0f, true));
    g.drawText (lastFile.isEmpty() ? "4 MESURES VERS ABLETON" : lastFile, r.withTrimmedTop (r.getHeight() * 0.58f).reduced (8, 0),
                juce::Justification::centredTop, true);
}

void MidiDragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;
    dragging = true;
    const auto file = processor.exportMidiClip();
    if (file.existsAsFile())
    {
        lastFile = file.getFileNameWithoutExtension().toUpperCase();
        repaint();
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                   [safe = juce::Component::SafePointer<MidiDragTile> (this)]
                                                                   { if (safe != nullptr) safe->dragging = false; });
    }
    else
        dragging = false;
}

void MidiDragTile::mouseUp (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() >= 6)
    {
        dragging = false;
        return;
    }
    const auto file = processor.exportMidiClip();
    if (file.existsAsFile())
    {
        lastFile = file.getFileNameWithoutExtension().toUpperCase();
        repaint();
        file.revealToUser();
    }
}

//==============================================================================
EuclideAudioProcessorEditor::EuclideAudioProcessorEditor (EuclideAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), ring (p), dragTile (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& s = processor.apvts;

    for (int t = 0; t < numTracks; ++t)
    {
        auto& row = rows[(size_t) t];
        row.number.setButtonText (juce::String (t + 1));
        row.number.setTooltip ("Clique pour ecouter la piste " + juce::String (t + 1));
        row.number.onClick = [this, t] { processor.audition (t); };
        addAndMakeVisible (row.number);

        row.on.setTooltip ("Allume / coupe la piste (le motif continue de tourner)");
        addAndMakeVisible (row.on);
        row.onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, trackParam (t, "on"), row.on);

        row.sound.addItemList (soundNames(), 1);
        row.sound.setTooltip ("Son de la piste");
        addAndMakeVisible (row.sound);
        row.soundAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, trackParam (t, "sound"), row.sound);

        row.rate.addItemList (rateNames(), 1);
        row.rate.setTooltip ("Vitesse des pas : 1/16 = une mesure pour 16 pas. Les triolets (T) tournent contre la mesure");
        addAndMakeVisible (row.rate);
        row.rateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, trackParam (t, "rate"), row.rate);

        row.strip = std::make_unique<StripView> (processor, t);
        addAndMakeVisible (*row.strip);

        for (size_t b = 0; b < row.bars.size(); ++b)
        {
            const juce::String param (barParams[b]);
            row.bars[b].attach (*this, s, trackParam (t, barParams[b]), param == "tune" || param == "pan", barTips[b]);
        }
    }

    // Kits
    addAndMakeVisible (kitBox);
    kitBox.setTooltip ("Kits d'usine (sons + rythmes) ranges par style");
    const auto& list = kits();
    for (int st = -1; st < numStyles; ++st)
    {
        if (st >= 0)
            kitBox.addSectionHeading (styleNames()[st]);
        else
            kitBox.addSectionHeading ("LAB");
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].style == st)
                kitBox.addItem (list[(size_t) i].name, i + 1);
    }
    kitBox.onChange = [this]
    {
        if (const int id = kitBox.getSelectedId(); id > 0)
            processor.loadKit (id - 1);
    };
    auto step = [this] (int dir)
    {
        const int count = (int) kits().size();
        const int cur = juce::jmax (0, processor.getKitIndex());
        processor.loadKit ((cur + dir + count) % count);
    };
    prevButton.onClick = [step] { step (-1); };
    nextButton.onClick = [step] { step (1); };
    prevButton.setTooltip ("Kit precedent");
    nextButton.setTooltip ("Kit suivant");
    addAndMakeVisible (prevButton);
    addAndMakeVisible (nextButton);
    styleLabel (kitLabel, "KIT", juce::Justification::centredLeft);
    styleLabel (diceLabel, "DICE", juce::Justification::centredLeft);
    addAndMakeVisible (kitLabel);
    addAndMakeVisible (diceLabel);
    for (int st = 0; st < 3; ++st)
    {
        auto& b = diceButtons[(size_t) st];
        b.setButtonText (styleNames()[st]);
        b.setTooltip ("Nouveau groove " + styleNames()[st].toLowerCase()
                      + " au hasard : le kick et le contretemps restent, les autres pistes changent de son et de motif");
        b.onClick = [this, st] { processor.diceStyle (st); };
        addAndMakeVisible (b);
    }

    swingKnob.attach (*this, s, "swing", "SWING");
    humanKnob.attach (*this, s, "human", "HUMAN");
    driveKnob.attach (*this, s, "drive", "BUS DRIVE");
    outputKnob.attach (*this, s, "output", "OUTPUT");
    soundToggle.attach (*this, s, "sound", "DRUM SOUNDS");
    soundToggle.button.setTooltip ("Sons de batterie integres (kicks, snare, clap, hats...) : Euclide joue lui-meme, comme une boite a rythmes. "
                                   "Eteins-les pour ne piloter qu'un Drum Rack en MIDI");
    fillChoice.attach (*this, s, "fill", "FILL EVERY");
    fillLenChoice.attach (*this, s, "filllen", "LENGTH");
    fillChoice.box.setTooltip ("Fill automatique a la fin de chaque phrase : les pistes autres que les kicks jouent deux fois plus de coups, de plus en plus fort");
    fillLenChoice.box.setTooltip ("Duree du fill, a la fin de la derniere mesure de la phrase");
    multiOutToggle.attach (*this, s, "multiout", "MULTI OUT");
    multiOutToggle.button.setTooltip ("Chaque piste sort sur sa propre sortie (Track 1..8). Dans Ableton : sur une piste audio, Audio From = Euclide, puis la sortie de la piste voulue. "
                                      "Une piste dont la sortie n'est pas utilisee reste sur la sortie principale.");

    // Transport : jouer sans lancer Ableton
    playButton.setTooltip ("Play / Pause d'Euclide. Ableton a l'arret : Euclide joue tout seul (au tempo d'Ableton, ou TEMPO en Standalone). "
                           "Ableton en lecture : PAUSE rend Euclide muet sans arreter Ableton.");
    playButton.onClick = [this] { processor.togglePlay(); };
    addAndMakeVisible (playButton);
    tempoBar.attach (*this, s, "tempo", false, "Tempo de l'horloge interne quand l'hote n'en donne pas (version Standalone). Dans Ableton, Euclide suit le tempo d'Ableton.");

    addAndMakeVisible (ring);
    addAndMakeVisible (dragTile);
    refreshKitBox();
    startTimerHz (30);
    setSize (1548, 718);
}

EuclideAudioProcessorEditor::~EuclideAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void EuclideAudioProcessorEditor::refreshKitBox()
{
    const int index = processor.getKitIndex();
    const auto name = processor.getKitName();
    if (index == shownIndex && name == shownName)
        return;
    shownIndex = index;
    shownName = name;
    if (index >= 0)
        kitBox.setSelectedId (index + 1, juce::dontSendNotification);
    else
        kitBox.setText (name, juce::dontSendNotification);
}

void EuclideAudioProcessorEditor::timerCallback()
{
    refreshKitBox();
    const int ts = processor.transportState.load();
    if (ts != shownTransport)
    {
        shownTransport = ts;
        const bool running = ts == EuclideAudioProcessor::hostPlaying || ts == EuclideAudioProcessor::internalPlaying;
        playButton.setButtonText (running ? "PAUSE" : "PLAY");
        playButton.setColour (juce::TextButton::buttonColourId, running ? colours::accent : colours::panelLight);
        repaint (hintArea);
    }
    if (const bool free = ! processor.hostHasTempo.load(); tempoBar.slider.isEnabled() != free)
    {
        tempoBar.slider.setEnabled (free);
        repaint (hintArea);
    }
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (int t = 0; t < numTracks; ++t)
    {
        auto& row = rows[(size_t) t];
        const auto c = processor.hitCount[(size_t) t].load();
        if (c != row.seenHits)
        {
            row.seenHits = c;
            row.flashUntil = now + 90.0;
        }
        const bool lit = now < row.flashUntil;
        const auto colour = lit ? colours::accent : colours::panelLight;
        if (row.number.findColour (juce::TextButton::buttonColourId) != colour)
            row.number.setColour (juce::TextButton::buttonColourId, colour);
        row.strip->repaint();
    }
}

void EuclideAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawPluginHeader (g, getWidth(), "EUCLIDE", "EUCLIDEAN DRUM MACHINE // HARDCORE GABBER TEKNO");
    drawPanel (g, ringPanel.toFloat(), "RINGS");
    drawPanel (g, tablePanel.toFloat(), "TRACKS");
    drawPanel (g, kitPanel.toFloat(), "KIT");
    drawPanel (g, groovePanel.toFloat(), "GROOVE");
    drawPanel (g, masterPanel.toFloat(), "MASTER");
    drawPanel (g, midiPanel.toFloat(), "MIDI");
    drawPanel (g, fillPanel.toFloat(), "FILLS");
    drawPanel (g, outsPanel.toFloat(), "OUTPUTS");
    drawPanel (g, transportPanel.toFloat(), "TRANSPORT");

    g.setFont (monoFont (10.0f, true));
    g.setColour (colours::textDim);
    for (auto& [title, r] : headers)
        g.drawText (title, r, juce::Justification::centred);

    auto hint = kitPanel.reduced (22, 10).removeFromBottom (16);
    g.setFont (monoFont (10.0f));
    g.drawText ("CLIC SUR UN NUMERO = ECOUTER   //   MIDI EN ENTREE = JOUER LE KIT   //   GLISSER SUR UNE BARRE = REGLER", hint,
                juce::Justification::centredLeft);
    {
        g.setFont (monoFont (10.0f, true));
        g.setColour (colours::textDim);
        g.drawText ("TEMPO", tempoLabelArea, juce::Justification::centredLeft);
        g.setFont (monoFont (10.0f));
        juce::String transportHint;
        switch (processor.transportState.load())
        {
            case EuclideAudioProcessor::hostPlaying:
            case EuclideAudioProcessor::hostPaused: transportHint = "CALE SUR ABLETON // PAUSE = MUET"; break;
            case EuclideAudioProcessor::stopped: transportHint = "PLAY = EUCLIDE JOUE SANS LANCER ABLETON"; break;
            default: transportHint = "CLIC DROIT AU CENTRE DE LA ROUE = RETOUR AU DEBUT"; break;
        }
        if (processor.hostHasTempo.load())
            transportHint << " // TEMPO D'ABLETON";
        g.drawText (transportHint, hintArea, juce::Justification::centredLeft, true);
    }
    drawSerialPlate (g, getLocalBounds(), "RVE-EU01 / V" + juce::String (JucePlugin_VersionString));
}

void EuclideAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (56);

    auto top = area.removeFromTop (380);
    ringPanel = top.removeFromLeft (420);
    top.removeFromLeft (10);
    tablePanel = top;
    ring.setBounds (ringPanel.reduced (12, 8).withTrimmedTop (20));

    {
        auto r = tablePanel.reduced (22, 8).withTrimmedTop (22);
        auto header = r.removeFromTop (18);
        headers.clear();
        for (int c = 0; c < numColumns; ++c)
        {
            headers.emplace_back (columns[c].title, header.removeFromLeft (columns[c].width));
            header.removeFromLeft (columnGap);
        }
        r.removeFromTop (2);
        for (int t = 0; t < numTracks; ++t)
        {
            auto& row = rows[(size_t) t];
            auto line = r.removeFromTop (rowH).reduced (0, 7);
            auto take = [&] (int c) { auto cell = line.removeFromLeft (columns[c].width); line.removeFromLeft (columnGap); return cell; };
            row.number.setBounds (take (0));
            row.on.setBounds (take (1));
            row.sound.setBounds (take (2));
            row.strip->setBounds (take (3));
            for (int b = 0; b < 4; ++b)
                row.bars[(size_t) b].slider.setBounds (take (4 + b));
            row.rate.setBounds (take (8));
            for (int b = 4; b < 11; ++b)
                row.bars[(size_t) b].slider.setBounds (take (5 + b));
        }
    }
    area.removeFromTop (10);

    auto bottom = area.removeFromTop (130);
    kitPanel = bottom.removeFromLeft (690);
    {
        auto r = kitPanel.reduced (22, 8).withTrimmedTop (18);
        auto left = r.removeFromLeft (300);
        kitLabel.setBounds (left.removeFromTop (16));
        auto line = left.removeFromTop (28);
        prevButton.setBounds (line.removeFromLeft (30));
        nextButton.setBounds (line.removeFromRight (30));
        line.reduce (4, 0);
        kitBox.setBounds (line);
        r.removeFromLeft (16);
        diceLabel.setBounds (r.removeFromTop (16));
        auto dice = r.removeFromTop (28);
        const int bw = (dice.getWidth() - 16) / 3;
        for (auto& b : diceButtons)
        {
            b.setBounds (dice.removeFromLeft (bw));
            dice.removeFromLeft (8);
        }
    }
    bottom.removeFromLeft (10);
    groovePanel = bottom.removeFromLeft (44 + 2 * kw);
    {
        auto r = panelInner (groovePanel);
        swingKnob.setBounds (r.removeFromLeft (kw));
        humanKnob.setBounds (r.removeFromLeft (kw));
    }
    bottom.removeFromLeft (10);
    masterPanel = bottom.removeFromLeft (44 + 2 * kw + 130);
    {
        auto r = panelInner (masterPanel);
        driveKnob.setBounds (r.removeFromLeft (kw));
        outputKnob.setBounds (r.removeFromLeft (kw));
        r.removeFromLeft (10);
        soundToggle.button.setBounds (r.withSizeKeepingCentre (r.getWidth(), 28));
    }
    bottom.removeFromLeft (10);
    midiPanel = bottom;
    dragTile.setBounds (midiPanel.reduced (22, 10).withTrimmedTop (18));
    area.removeFromTop (10);

    auto third = area.removeFromTop (100);
    fillPanel = third.removeFromLeft (44 + 2 * 150 + 10);
    {
        auto r = panelInner (fillPanel).withTrimmedTop (4);
        fillChoice.setBounds (r.removeFromLeft (150));
        r.removeFromLeft (10);
        fillLenChoice.setBounds (r.removeFromLeft (150));
    }
    third.removeFromLeft (10);
    outsPanel = third.removeFromLeft (44 + 160);
    multiOutToggle.button.setBounds (panelInner (outsPanel).withSizeKeepingCentre (150, 28));
    third.removeFromLeft (10);
    transportPanel = third.removeFromLeft (44 + 110 + 12 + 380);
    {
        auto r = panelInner (transportPanel).withTrimmedTop (4);
        playButton.setBounds (r.removeFromLeft (110).withSizeKeepingCentre (110, 30));
        r.removeFromLeft (12);
        auto col = r;
        tempoLabelArea = col.removeFromTop (14);
        tempoBar.slider.setBounds (col.removeFromTop (22).removeFromLeft (160));
        col.removeFromTop (4);
        hintArea = col.removeFromTop (14);
    }
}
