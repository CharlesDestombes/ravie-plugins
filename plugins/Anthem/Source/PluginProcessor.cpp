#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>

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
    note = juce::jlimit (0, 127, note);
    stopNote (out, sample, note);
    out.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity), sample);
    synth.noteOn (note, (float) velocity / 127.0f);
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

void AnthemAudioProcessor::allNotesOff (juce::MidiBuffer& out, int sample)
{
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

//==============================================================================
void AnthemAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();

    // Entrée MIDI : une note jouée fixe la tonalité (si l'option est active)
    for (const auto meta : midi)
        if (meta.getMessage().isNoteOn())
            keyFromMidi.store (meta.getMessage().getNoteNumber() % 12);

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
                    startNote (out, i, bassNote, 100, endQ);
                if (playChords && sustainRhythm)
                    for (int note : chordNotes)
                        startNote (out, i, note, 96, endQ);
            }

            // Rythme des accords (doubles-croches)
            const auto sixteenth = (long long) std::floor (q * 4.0);
            if (sixteenth != lastSixteenth)
            {
                lastSixteenth = sixteenth;
                if (playChords && ! sustainRhythm)
                {
                    const int pos = (int) (sixteenth % 16);
                    for (const auto& h : hits)
                        if (h.step == pos)
                            for (int note : chordNotes)
                                startNote (out, i, note, pos % 4 == 0 ? 104 : 92, q + h.length * 0.25 * 0.92);
                }
            }

            // Arpège
            const auto arpStep = (long long) std::floor (q * arpSpq);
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
                const bool downbeat = std::fmod (q, 1.0) < 1.0 / arpSpq - 1.0e-6;
                startNote (out, i, note, downbeat ? 112 : 90, q + arpGate / arpSpq);
                lastArpNote.store (note);
            }
        }

        if (level > 0.001f)
        {
            float l, r;
            synth.render (l, r);
            left[i] = l * level;
            if (right != nullptr)
                right[i] = r * level;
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
}

juce::AudioProcessorEditor* AnthemAudioProcessor::createEditor() { return new AnthemAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AnthemAudioProcessor(); }
