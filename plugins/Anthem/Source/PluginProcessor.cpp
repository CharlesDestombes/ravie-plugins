#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

#include <ravie/ui/Controls.h>
#include <ravie/KeyLink.h>

namespace
{
const juce::StringArray lengthChoices { "1/2 BAR", "1 BAR", "2 BARS" };
const double lengthQuarters[] = { 2.0, 4.0, 8.0 };
const juce::StringArray arpRateChoices { "1/8", "1/16", "1/32", "1/16T" };
const double arpStepsPerQuarter[] = { 2.0, 4.0, 8.0, 6.0 };
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout AnthemAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto choice = [&] (const char* id, const char* name, const StringArray& items, int def)
    { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto boolean = [&] (const char* id, const char* name, bool def)
    { layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto percent = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };

    StringArray progNames;
    for (auto& p : anthem::progressions())
        progNames.add (p.name);

    choice ("key", "Key", anthem::keyNames(), 9); // La mineur
    choice ("scale", "Scale", { "MINOR", "MAJOR", "HARMONIC MINOR" }, 0);
    choice ("prog", "Progression", progNames, 0);
    choice ("clen", "Chord Length", lengthChoices, 1);
    choice ("customlen", "Custom Length", { "4 CHORDS", "8 CHORDS" }, 1);
    choice ("ctype", "Chord Type", { "TRIAD", "7TH", "ADD9", "SUS2", "SUS4", "POWER" }, 0);
    choice ("rhythm", "Rhythm", anthem::rhythmNames(), 1);
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "octave", 1 }, "Octave", 1, 5, 3));
    boolean ("voicelead", "Voice Leading", true);
    boolean ("spread", "Open Voicing", false);
    boolean ("bass", "Bass Note", true);
    choice ("arpmode", "Arp Mode", { "UP", "DOWN", "UP/DOWN", "RANDOM", "CHORD ORDER" }, 0);
    choice ("arprate", "Arp Rate", arpRateChoices, 1);
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "arpoct", 1 }, "Arp Octaves", 1, 3, 2));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "arpgate", 1 }, "Arp Gate", NormalisableRange<float> { 0.1f, 1.0f }, 0.6f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (percent)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing", NormalisableRange<float> { 0.0f, 0.7f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.005f ? String ("OFF") : String (roundToInt (50.0f + v * 50.0f)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "strum", 1 }, "Strum", NormalisableRange<float> { 0.0f, 80.0f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.5f ? String ("OFF") : String (roundToInt (v)) + " ms"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "human", 1 }, "Humanize", NormalisableRange<float> { 0.0f, 1.0f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (percent)));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "lift", 1 }, "Key Lift", 0, 4, 0,
                                                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
                                                         return v == 0 ? String ("OFF") : "+" + String (v) + " ST"; })));
    choice ("outmode", "Output", { "CHORDS", "ARP", "CHORDS + ARP" }, 2);
    boolean ("midikey", "MIDI Sets Key", true);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "synth", 1 }, "Synth Level", NormalisableRange<float> { 0.0f, 1.0f }, 0.7f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.01f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone", NormalisableRange<float> { 0.0f, 1.0f }, 0.65f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (percent)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "shape", 1 }, "Shape", NormalisableRange<float> { 0.0f, 1.0f }, 0.15f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.1f ? String ("PLUCK") : (v > 0.9f ? String ("PAD") : String (roundToInt (v * 100.0f)) + " %"); })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "detune", 1 }, "Detune", NormalisableRange<float> { 0.0f, 1.0f }, 0.44f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (percent)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "fenv", 1 }, "Filter Env", NormalisableRange<float> { 0.0f, 1.0f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.01f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "fdecay", 1 }, "Filter Decay", NormalisableRange<float> { 0.02f, 2.0f, 0.0f, 0.4f }, 0.25f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return String (roundToInt (v * 1000.0f)) + " ms"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pump", 1 }, "Pump", NormalisableRange<float> { 0.0f, 1.0f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.01f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; })));
    choice ("layer", "Octave Layer", { "OFF", "+1 OCT", "-1 OCT", "+1 & -1" }, 0);
    boolean ("capture", "Chord Capture", false);
    boolean ("keysend", "Key Link Send", true);
    return layout;
}

AnthemAudioProcessor::AnthemAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    const auto& custom = anthem::progressions()[(size_t) anthem::customProgressionIndex()];
    for (int i = 0; i < 8; ++i)
        customDegrees[(size_t) i].store (custom.degrees[i]);
    active.reserve (64);
}

bool AnthemAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void AnthemAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    synth.prepare (sr);
    active.clear();
    pending.clear();
    chordIndex = -1;
    lastSixteenth = lastArpStep = -1;
    lastQ = -1.0;
}

int AnthemAudioProcessor::getKey() const noexcept
{
    const int fromMidi = keyFromMidi.load();
    if (fromMidi >= 0 && apvts.getRawParameterValue ("midikey")->load() > 0.5f)
        return fromMidi;
    return (int) apvts.getRawParameterValue ("key")->load();
}

int AnthemAudioProcessor::getProgression (std::array<int, 8>& degrees) const noexcept
{
    const int index = juce::jlimit (0, anthem::customProgressionIndex(), (int) apvts.getRawParameterValue ("prog")->load());
    if (index == anthem::customProgressionIndex())
    {
        for (int i = 0; i < 8; ++i)
            degrees[(size_t) i] = customDegrees[(size_t) i].load();
        return apvts.getRawParameterValue ("customlen")->load() > 0.5f ? 8 : 4;
    }
    const auto& p = anthem::progressions()[(size_t) index];
    for (int i = 0; i < 8; ++i)
        degrees[(size_t) i] = p.degrees[i % p.count];
    return p.count;
}

//==============================================================================
void AnthemAudioProcessor::startNote (juce::MidiBuffer& out, int sample, int note, int velocity, double endQ)
{
    note = juce::jlimit (0, 127, note + lift);
    velocity = juce::jlimit (1, 127, velocity);
    stopNote (out, sample, note);
    out.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity), sample);
    const float vel = (float) velocity / 127.0f;
    synth.noteOn (note, note, vel);
    // Couches d'octave : seulement dans le supersaw intégré, le MIDI de sortie reste propre.
    if ((layer == 1 || layer == 3) && note + 12 <= 127)
        synth.noteOn (note, note + 12, vel * 0.55f);
    if ((layer == 2 || layer == 3) && note - 12 >= 0)
        synth.noteOn (note, note - 12, vel * 0.7f);
    active.push_back ({ note, endQ });
}

void AnthemAudioProcessor::stopNote (juce::MidiBuffer& out, int sample, int note)
{
    for (auto it = active.begin(); it != active.end();)
        if (it->note == note)
        {
            out.addEvent (juce::MidiMessage::noteOff (1, note), sample);
            synth.noteOff (note);
            it = active.erase (it);
        }
        else
            ++it;
}

void AnthemAudioProcessor::queueNote (juce::MidiBuffer& out, int sample, double q, int order, int note, int velocity, double endQ)
{
    // Strum : chaque note de l'accord part un peu après la précédente.
    // Humanize : léger retard et vélocité aléatoires (jamais en avance : on ne peut pas jouer dans le passé).
    double delay = (double) order * strumQ;
    if (human > 0.0f)
    {
        delay += (double) rng.next01() * human * humanMaxQ;
        velocity += juce::roundToInt ((rng.next01() * 2.0f - 1.0f) * human * 18.0f);
    }
    if (delay <= 1.0e-9)
        startNote (out, sample, note, velocity, endQ);
    else
        pending.push_back ({ q + delay, note, velocity, endQ + delay });
}

double AnthemAudioProcessor::swingWarp (double q, double swing) noexcept
{
    // Swing sur la grille des doubles-croches : la 2e double de chaque paire arrive en retard.
    if (swing <= 0.0)
        return q;
    constexpr double s = 0.25, pair = 0.5;
    const double base = std::floor (q / pair) * pair, t = q - base, split = s * (1.0 + swing);
    return base + (t < split ? t / (1.0 + swing) : s + (t - split) / (1.0 - swing));
}

void AnthemAudioProcessor::allNotesOff (juce::MidiBuffer& out, int sample)
{
    pending.clear();
    for (auto& a : active)
        out.addEvent (juce::MidiMessage::noteOff (1, a.note), sample);
    active.clear();
    synth.allNotesOff();
}

void AnthemAudioProcessor::rebuildChord (int index)
{
    std::array<int, 8> degrees {};
    const int count = getProgression (degrees);
    const int degree = degrees[(size_t) (index % count)];
    const int key = getKey(), scale = getScale();
    const int centre = 60 + ((int) apvts.getRawParameterValue ("octave")->load() - 3) * 12;

    const auto intervals = anthem::chordIntervals (scale, degree, getChordType());
    chordNotes = anthem::voiceChord (key, intervals, centre, apvts.getRawParameterValue ("voicelead")->load() > 0.5f,
                                     apvts.getRawParameterValue ("spread")->load() > 0.5f, previousVoicing);
    previousVoicing = chordNotes;

    // Basse : fondamentale deux octaves sous le centre
    const int root = (key + anthem::scaleNote (scale, degree, 0)) % 12;
    bassNote = centre - 24 + ((root - (centre - 24) % 12) + 12) % 12;
    if (bassNote > centre - 18)
        bassNote -= 12;

    // Séquence d'arpège
    const int octaves = (int) apvts.getRawParameterValue ("arpoct")->load();
    std::vector<int> up;
    for (int o = 0; o < octaves; ++o)
        for (int n : chordNotes)
            up.push_back (n + 12 * o);
    std::sort (up.begin(), up.end());

    arpSequence.clear();
    switch ((int) apvts.getRawParameterValue ("arpmode")->load())
    {
        case 1: arpSequence.assign (up.rbegin(), up.rend()); break;
        case 2:
            arpSequence = up;
            for (int i = (int) up.size() - 2; i >= 1; --i)
                arpSequence.push_back (up[(size_t) i]);
            break;
        case 4: // ordre de l'accord : grave, aigu, médium... (motif "trance")
            for (int o = 0; o < octaves; ++o)
                for (size_t k = 0; k < chordNotes.size(); ++k)
                    arpSequence.push_back (chordNotes[(k * 2) % chordNotes.size()] + 12 * o);
            break;
        default: arpSequence = up; break;
    }
}

void AnthemAudioProcessor::publishNotes()
{
    uint64_t lo = 0, hi = 0;
    for (auto& a : active)
        (a.note < 64 ? lo : hi) |= 1ull << (a.note % 64);
    soundingNotes[0].store (lo, std::memory_order_relaxed);
    soundingNotes[1].store (hi, std::memory_order_relaxed);
}

void AnthemAudioProcessor::captureChord()
{
    // Un accord de 3 notes (ou plus) tenues d'un coup est reconnu dans la tonalité, puis écrit
    // à la case suivante de la grille CUSTOM. Une seule capture par accord : il faut tout relâcher.
    if (! captureArmed || held.count() < 3)
        return;

    int pcs = 0, lowest = -1;
    for (int n = 0; n < 128; ++n)
        if (held[(size_t) n])
        {
            pcs |= 1 << (n % 12);
            if (lowest < 0)
                lowest = n % 12;
        }

    const int key = getKey(), scale = getScale();
    int best = 1, bestScore = -100;
    for (int degree = 1; degree <= 7; ++degree)
    {
        int chord = 0;
        for (int k : { 0, 2, 4 })
            chord |= 1 << ((key + anthem::scaleNote (scale, degree, k)) % 12);
        const int match = std::popcount ((unsigned) (pcs & chord)), extra = std::popcount ((unsigned) (pcs & ~chord & 0xFFF));
        int score = match * 4 - extra * 2;
        if ((key + anthem::scaleNote (scale, degree, 0)) % 12 == lowest)
            score += 1; // à égalité, la basse jouée désigne la fondamentale
        if (score > bestScore)
        {
            bestScore = score;
            best = degree;
        }
    }

    const int length = apvts.getRawParameterValue ("customlen")->load() > 0.5f ? 8 : 4;
    const int slot = captureSlot.load() % length;
    customDegrees[(size_t) slot].store (best);
    captureSlot.store ((slot + 1) % length);
    customVersion.fetch_add (1);
    captureArmed = false;
    if ((int) apvts.getRawParameterValue ("prog")->load() != anthem::customProgressionIndex())
        triggerAsyncUpdate(); // passer la grille en CUSTOM depuis le thread des messages
}

void AnthemAudioProcessor::handleAsyncUpdate()
{
    if (auto* p = apvts.getParameter ("prog"))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) anthem::customProgressionIndex()));
}

//==============================================================================
void AnthemAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();

    // Entrée MIDI : une note jouée fixe la tonalité (si l'option est active), ou un accord joué
    // est capturé dans la grille CUSTOM ; pitch bend, molette et aftertouch vont au supersaw.
    const bool capture = apvts.getRawParameterValue ("capture")->load() > 0.5f;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            held[(size_t) m.getNoteNumber()] = true;
            if (capture)
                captureChord();
            else
                keyFromMidi.store (m.getNoteNumber() % 12);
        }
        else if (m.isNoteOff())
        {
            held[(size_t) m.getNoteNumber()] = false;
            if (held.none())
                captureArmed = true;
        }
        else if (m.isPitchWheel())
            bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
        else if (m.isControllerOfType (1))
            modWheel = (float) m.getControllerValue() / 127.0f;
        else if (m.isChannelPressure())
            pressure = (float) m.getChannelPressureValue() / 127.0f;
        else if (m.isAftertouch())
            pressure = (float) m.getAfterTouchValue() / 127.0f;
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            held.reset();
            captureArmed = true;
        }
    }

    juce::MidiBuffer out;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    synth.setParams (get ("tone"), get ("shape"));

    const int outMode = (int) get ("outmode");
    const bool playChords = outMode != 1, playArp = outMode != 0, playBass = get ("bass") > 0.5f;
    const double chordQ = lengthQuarters[juce::jlimit (0, 2, (int) get ("clen"))];
    const double arpSpq = arpStepsPerQuarter[juce::jlimit (0, 3, (int) get ("arprate"))];
    const float arpGate = get ("arpgate");
    const auto hits = anthem::rhythmHits ((int) get ("rhythm"));
    const bool sustainRhythm = hits.size() == 1 && hits[0].length == 0;
    std::array<int, 8> degrees {};
    const int count = getProgression (degrees);
    const double swing = (int) get ("arprate") == 3 ? 0.0 : (double) get ("swing");
    const double quartersPerMs = host.bpm / 60000.0;
    strumQ = (double) get ("strum") * quartersPerMs;
    humanMaxQ = 15.0 * quartersPerMs;
    human = get ("human");
    lift = (int) get ("lift");
    synth.setDetune (get ("detune"));
    synth.setFilterEnv (get ("fenv"), get ("fdecay"));
    synth.setBend (bend);
    synth.setBrightness (std::max (modWheel, pressure));
    layer = (int) get ("layer");
    const float pump = get ("pump");

    // KEY LINK : les autres plugins RAVIE peuvent suivre cette tonalité (LIFT compris).
    if (get ("keysend") > 0.5f)
    {
        static constexpr int toLink[] = { ravie::keylink::minor, ravie::keylink::major, ravie::keylink::harmonicMinor };
        ravie::keylink::publish (getKey() + lift, toLink[juce::jlimit (0, 2, getScale())]);
    }

    if (! host.playing)
    {
        if (wasPlaying)
        {
            allNotesOff (out, 0);
            chordIndex = -1;
            lastSixteenth = lastArpStep = -1;
            currentChord.store (-1);
            lastArpNote.store (-1);
        }
    }
    wasPlaying = host.playing;

    const double qps = host.bpm / 60.0 / sampleRate;
    const float level = get ("synth");
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < n; ++i)
    {
        if (host.playing)
        {
            const double q = host.ppq + i * qps;
            if (q + 1.0e-6 < lastQ) // retour en arrière (boucle) : on repart proprement
            {
                allNotesOff (out, i);
                chordIndex = -1;
                lastSixteenth = lastArpStep = -1;
            }
            lastQ = q;
            const double qs = swingWarp (q, swing);

            // Notes en attente (strum / humanize)
            for (size_t k = 0; k < pending.size();)
                if (pending[k].atQ <= q)
                {
                    const auto pn = pending[k];
                    pending.erase (pending.begin() + (long) k);
                    startNote (out, i, pn.note, pn.velocity, pn.endQ);
                }
                else
                    ++k;

            // Fins de notes
            for (size_t k = 0; k < active.size();)
                if (active[k].endQ <= q)
                {
                    out.addEvent (juce::MidiMessage::noteOff (1, active[k].note), i);
                    synth.noteOff (active[k].note);
                    active.erase (active.begin() + (long) k);
                }
                else
                    ++k;

            // Changement d'accord
            const auto chordStep = (long long) std::floor (q / chordQ);
            const int index = (int) (((chordStep % count) + count) % count);
            if (index != chordIndex)
            {
                chordIndex = index;
                rebuildChord (index);
                currentChord.store (index);
                const double endQ = (double) (chordStep + 1) * chordQ - 0.02;
                if (playBass)
                    queueNote (out, i, q, 0, bassNote, 100, endQ);
                if (playChords && sustainRhythm)
                    for (size_t k = 0; k < chordNotes.size(); ++k)
                        queueNote (out, i, q, (int) k + 1, chordNotes[k], 96, endQ);
            }

            // Rythme des accords (doubles-croches)
            const auto sixteenth = (long long) std::floor (qs * 4.0);
            if (sixteenth != lastSixteenth)
            {
                lastSixteenth = sixteenth;
                if (playChords && ! sustainRhythm)
                {
                    const int pos = (int) (sixteenth % 16);
                    for (const auto& h : hits)
                        if (h.step == pos)
                            for (size_t k = 0; k < chordNotes.size(); ++k)
                                queueNote (out, i, q, (int) k, chordNotes[k], pos % 4 == 0 ? 104 : 92, q + h.length * 0.25 * 0.92);
                }
            }

            // Arpège
            const auto arpStep = (long long) std::floor (qs * arpSpq);
            if (playArp && arpStep != lastArpStep && ! arpSequence.empty())
            {
                lastArpStep = arpStep;
                int note = 0;
                if ((int) get ("arpmode") == 3)
                    note = arpSequence[(size_t) (rng.nextInt() % arpSequence.size())];
                else
                    note = arpSequence[(size_t) (arpStep % (long long) arpSequence.size())];
                if (playChords)
                    note += 12; // en mode CHORDS + ARP, l'arpège passe au-dessus des accords
                const bool downbeat = std::fmod (qs, 1.0) < 1.0 / arpSpq - 1.0e-6;
                queueNote (out, i, q, 0, note, downbeat ? 112 : 90, q + arpGate / arpSpq);
                lastArpNote.store (note);
            }
        }

        if (level > 0.001f)
        {
            float l, r;
            synth.render (l, r);
            float g = level;
            if (pump > 0.0f && host.playing)
            {
                // Pump à la noire : le son se creuse sur chaque temps puis remonte (comme un sidechain de kick).
                const double q = host.ppq + i * qps;
                const float ph = (float) (q - std::floor (q));
                const float rise = juce::jmin (1.0f, ph / 0.55f);
                g *= 1.0f - pump * (1.0f - rise * rise * (3.0f - 2.0f * rise));
            }
            left[i] = l * g;
            if (right != nullptr)
                right[i] = r * g;
        }
    }

    publishNotes();
    midi.swapWith (out);
}

//==============================================================================
void AnthemAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::String custom;
    for (auto& d : customDegrees)
        custom << d.load();
    state.setProperty ("custom", custom, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AnthemAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    const auto custom = state.getProperty ("custom").toString();
    for (int i = 0; i < juce::jmin (8, custom.length()); ++i)
        customDegrees[(size_t) i].store (juce::jlimit (1, 7, (int) custom[i] - (int) '0'));
    customVersion.fetch_add (1);
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* AnthemAudioProcessor::createEditor() { return new ravie::ui::EditorShell<AnthemAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AnthemAudioProcessor(); }

//==============================================================================
juce::File AnthemAudioProcessor::exportMidiClip()
{
    // On rejoue la grille hors temps réel dans une copie du plugin et on enregistre son MIDI :
    // le clip contient exactement ce que le plugin joue (swing, strum, humanize, arpège...).
    AnthemAudioProcessor copy;
    juce::MemoryBlock state;
    getStateInformation (state);
    copy.setStateInformation (state.getData(), (int) state.getSize());
    copy.keyFromMidi.store (keyFromMidi.load());

    struct ClipHead : juce::AudioPlayHead
    {
        double ppq = 0.0;
        bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (120.0);
            info.setPpqPosition (ppq);
            info.setIsPlaying (playing);
            return info;
        }
    } head;

    constexpr double rate = 48000.0, samplesPerQuarter = rate * 60.0 / 120.0;
    constexpr int clipBlock = 480, ticks = 960;
    copy.setPlayHead (&head);
    copy.setPlayConfigDetails (0, 2, rate, clipBlock);
    copy.prepareToPlay (rate, clipBlock);

    std::array<int, 8> degrees {};
    const int count = copy.getProgression (degrees);
    const double chordQ = lengthQuarters[juce::jlimit (0, 2, (int) copy.apvts.getRawParameterValue ("clen")->load())];
    const double totalQ = juce::jmax (16.0, std::ceil (count * chordQ / 4.0) * 4.0);

    juce::MidiMessageSequence seq;
    juce::AudioBuffer<float> buffer (2, clipBlock);
    juce::MidiBuffer midi;
    auto run = [&] (double startSample)
    {
        head.ppq = startSample / samplesPerQuarter;
        buffer.clear();
        midi.clear();
        copy.processBlock (buffer, midi);
        for (const auto meta : midi)
        {
            auto m = meta.getMessage();
            m.setTimeStamp (juce::jmin (totalQ, (startSample + meta.samplePosition) / samplesPerQuarter) * ticks);
            seq.addEvent (m);
        }
    };
    const auto totalSamples = (juce::int64) (totalQ * samplesPerQuarter);
    for (juce::int64 pos = 0; pos < totalSamples; pos += clipBlock)
        run ((double) pos);
    head.playing = false;
    run ((double) totalSamples); // l'arrêt coupe toutes les notes encore tenues
    seq.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticks);
    file.addTrack (seq);

    auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Anthem MIDI");
    folder.createDirectory();
    const auto progName = anthem::progressions()[(size_t) juce::jlimit (0, anthem::customProgressionIndex(),
                                                                         (int) apvts.getRawParameterValue ("prog")->load())].name;
    const auto name = juce::File::createLegalFileName ("ANTHEM " + anthem::keyNames()[getKey()] + (getScale() == 1 ? "" : "m") + " "
                                                       + juce::String (progName).replaceCharacters ("/", "-"));
    auto out = folder.getChildFile (name + ".mid");
    out.deleteFile();
    juce::FileOutputStream stream (out);
    if (! stream.openedOk() || ! file.writeTo (stream))
        return {};
    return out;
}
