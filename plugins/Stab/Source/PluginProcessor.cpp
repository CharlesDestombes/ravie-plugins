#include "PluginProcessor.h"
#include <ravie/KeyLink.h>

#include <algorithm>
#include "PluginEditor.h"

#include <ravie/ui/EditorShell.h>

namespace
{
// Les 9 premiers ne bougent pas (index enregistré dans les projets). LEARNED = accord joué au clavier (LEARN),
// IN KEY = accord de la gamme construit sur la note jouée (tonalité de STAB ou KEY LINK).
const juce::StringArray chordChoices { "OFF", "MINOR", "MAJOR", "MIN7", "MAJ7", "SUS4", "POWER", "OCTAVES", "MIN9", "LEARNED", "IN KEY", "IN KEY 7TH" };
constexpr int chordLearned = 9, chordInKey = 10, chordInKey7 = 11;
const juce::StringArray keyChoices { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const std::vector<std::vector<int>> chordIntervals {
    { 0 }, { 0, 3, 7 }, { 0, 4, 7 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 5, 7 }, { 0, 7, 12 }, { -12, 0, 12 }, { 0, 3, 7, 10, 14 },
};
const juce::StringArray vintageChoices { "CLEAN", "12-BIT 32K", "SP 26K", "8-BIT 22K", "LO-FI 11K" };
const double vintageRates[] = { 0.0, 32000.0, 26040.0, 22050.0, 11025.0 };
const float vintageBits[] = { 0.0f, 12.0f, 12.0f, 8.0f, 8.0f };
constexpr double bendRange = 2.0;
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout StabAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto ms = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (v, v < 10.0f ? 1 : 0) + " ms"; };
    auto skewed = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r { lo, hi };
        r.setSkewForCentre (centre);
        return r;
    };
    auto noteName = [] (int n) { return MidiMessage::getMidiNoteName (n, true, true, 3); };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "source", 1 }, "Source", stab::sourceNames(), 0));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "root", 1 }, "Root Key", 24, 96, 60,
        AudioParameterIntAttributes().withStringFromValueFunction ([noteName] (int v, int) { return noteName (v); })));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "tune", 1 }, "Tune", -24, 24, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " st"; })));
    floatParam ("fine", "Fine", { -100.0f, 100.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " ct"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "REPITCH", "STRETCH" }, 0));
    floatParam ("speed", "Stretch Speed", skewed (0.25f, 2.0f, 1.0f), 1.0f, [] (float v) { return String (v, 2) + "x"; });
    floatParam ("grain", "Grain", skewed (10.0f, 150.0f, 45.0f), 45.0f, ms);
    floatParam ("start", "Start", { 0.0f, 0.95f }, 0.0f, percent);
    floatParam ("length", "Length", { 0.05f, 1.0f }, 1.0f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "reverse", 1 }, "Reverse", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "oneshot", 1 }, "One Shot", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "chord", 1 }, "Chord", chordChoices, 0));
    floatParam ("spread", "Chord Spread", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("attack", "Attack", skewed (0.5f, 500.0f, 20.0f), 1.0f, ms);
    floatParam ("decay", "Decay", skewed (10.0f, 4000.0f, 500.0f), 600.0f, ms);
    floatParam ("sustain", "Sustain", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("release", "Release", skewed (5.0f, 2000.0f, 200.0f), 80.0f, ms);
    floatParam ("cutoff", "Cutoff", skewed (60.0f, 20000.0f, 1500.0f), 20000.0f,
                [] (float v) { return v >= 19500.0f ? String ("OPEN") : (v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"); });
    floatParam ("reso", "Resonance", { 0.0f, 1.0f }, 0.0f, percent);
    floatParam ("fenv", "Filter Env", { -1.0f, 1.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (roundToInt (v * 100.0f)) + " %"; });
    floatParam ("fdecay", "Filter Decay", skewed (10.0f, 2000.0f, 250.0f), 250.0f, ms);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "vintage", 1 }, "Vintage", vintageChoices, 0));
    floatParam ("vel", "Velocity", { 0.0f, 1.0f }, 0.6f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });
    // Tonalité des accords IN KEY (ou celle d'Anthem avec KEY LINK)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "skey", 1 }, "Chord Key", keyChoices, 9));
    StringArray scales;
    for (int i = 0; i < ravie::keylink::numScales; ++i)
        scales.add (ravie::keylink::scaleName (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "sscale", 1 }, "Chord Scale", scales, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "slink", 1 }, "Key Link", false));
    // SLICE : le sample découpé, une tranche par touche à partir de ROOT
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "slice", 1 }, "Slice", StringArray { "OFF", "4", "8", "16", "32", "HITS" }, 0));
    floatParam ("ssens", "Slice Sensitivity", { 0.0f, 1.0f }, 0.5f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "scut", 1 }, "Slice Cut", true));
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& StabAudioProcessor::factoryPresets()
{
    // source : 0 ORGAN, 1 RAVE CHORD, 2 PIANO, 3 BRASS, 4 ORCH HIT, 5 DUB CHORD, 6 VOX HEY, 7 VOX OH, 8 VOX YEAH, 9 USER
    // chord : 0 OFF, 1 MINOR, 2 MAJOR, 3 MIN7, 4 MAJ7, 5 SUS4, 6 POWER, 7 OCTAVES, 8 MIN9
    // vintage : 0 CLEAN, 1 12-BIT 32K, 2 SP 26K, 3 8-BIT 22K, 4 LO-FI 11K
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "HOUSE ORGAN", { { "source", 0 }, { "vintage", 1 }, { "decay", 450 }, { "sustain", 0 }, { "chord", 3 }, { "spread", 0.4f } } },
        { "RAVE STAB 91", { { "source", 1 }, { "vintage", 2 }, { "cutoff", 9000 }, { "fenv", 0.3f }, { "fdecay", 180 } } },
        { "PIANO 92", { { "source", 2 }, { "vintage", 1 }, { "oneshot", 0 }, { "release", 300 } } },
        { "ORCH HIT", { { "source", 4 }, { "vintage", 2 } } },
        { "HOOVER BRASS", { { "source", 3 }, { "chord", 6 }, { "spread", 0.8f }, { "reso", 0.35f }, { "cutoff", 3000 }, { "fenv", 0.5f }, { "fdecay", 300 } } },
        { "DUB TECHNO", { { "source", 5 }, { "cutoff", 1400 }, { "reso", 0.5f }, { "fenv", 0.35f }, { "fdecay", 120 }, { "decay", 300 }, { "sustain", 0 } } },
        { "HEY! TIMESTRETCH", { { "source", 6 }, { "mode", 1 }, { "grain", 28 }, { "speed", 1.0f }, { "vintage", 2 }, { "output", -3.0f } } },
        { "OH JUNGLE", { { "source", 7 }, { "mode", 1 }, { "grain", 18 }, { "speed", 0.5f }, { "vintage", 3 }, { "output", -7.0f } } },
        { "YEAH REVERSE", { { "source", 8 }, { "reverse", 1 }, { "vintage", 1 }, { "output", -4.0f } } },
        { "8-BIT GABBER STAB", { { "source", 1 }, { "chord", 7 }, { "vintage", 4 }, { "decay", 200 }, { "sustain", 0 } } },
        { "TRANCE PLUCK", { { "source", 3 }, { "chord", 1 }, { "cutoff", 900 }, { "reso", 0.4f }, { "fenv", 0.6f }, { "fdecay", 160 }, { "decay", 250 },
                            { "sustain", 0 }, { "spread", 0.9f } } },
        // Accords dans la tonalité : chaque touche blanche ou noire donne l'accord de la gamme (A mineur par défaut, ou KEY LINK)
        { "IN KEY RAVE STABS", { { "source", 1 }, { "chord", 10 }, { "vintage", 2 }, { "decay", 300 }, { "sustain", 0 }, { "spread", 0.6f } } },
        { "IN KEY 7TH ORGAN", { { "source", 0 }, { "chord", 11 }, { "vintage", 1 }, { "decay", 450 }, { "sustain", 0 }, { "spread", 0.5f } } },
        { "IN KEY DUB CHORDS", { { "source", 5 }, { "chord", 10 }, { "cutoff", 1600 }, { "reso", 0.45f }, { "fenv", 0.4f }, { "fdecay", 140 },
                                 { "decay", 280 }, { "sustain", 0 } } },
    };
    return presets;
}

const juce::String StabAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void StabAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPreset (apvts, p[(size_t) index]);
    presetIndex.store (index);
}

StabAudioProcessor::StabAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (int i = 0; i < stab::user; ++i)
        builtIns[(size_t) i] = stab::makeBuiltIn (i);
    for (auto& v : voicePositions)
        v.store (-1.0f);
}

bool StabAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void StabAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    for (auto& v : voices)
        v = stab::Voice();
    stolen.prepare (sr);
    holdPhase = 0.0;
    heldL = heldR = 0.0f;
    bend = 0.0;
    limiter.prepare (sr, 0.98f, 120.0f);
    outSmooth.reset (sr, 0.02);
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

stab::SamplePtr StabAudioProcessor::getSourceSample (int source) const
{
    if (source == stab::user)
    {
        const juce::SpinLock::ScopedLockType sl (userLock);
        return userSample;
    }
    return source >= 0 && source < stab::user ? builtIns[(size_t) source] : nullptr;
}

stab::VoiceSettings StabAudioProcessor::readSettings() const
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    stab::VoiceSettings s;
    s.stretch = get ("mode") > 0.5f;
    s.reverse = get ("reverse") > 0.5f;
    s.oneShot = get ("oneshot") > 0.5f;
    s.speed = get ("speed");
    s.grainSamples = get ("grain") * 0.001 * sampleRate;
    s.start = get ("start");
    s.end = s.start + (1.0 - s.start) * get ("length");
    s.attack = get ("attack") * 0.001f;
    s.decay = get ("decay") * 0.001f;
    s.sustain = get ("sustain");
    s.release = get ("release") * 0.001f;
    s.cutoff = get ("cutoff");
    s.reso = get ("reso");
    s.fenv = get ("fenv");
    s.fdecay = get ("fdecay") * 0.001f;
    return s;
}

double StabAudioProcessor::voiceSemitones (const stab::Voice& v) const
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const double key = v.isSliced() ? (double) (v.getNote() - v.getKey()) : v.getNote() - get ("root"); // tranche : seul l'accord transpose
    return key + get ("tune") + get ("fine") * 0.01 + bend * bendRange;
}

void StabAudioProcessor::noteOn (int key, float velocity, const stab::SamplePtr& sample)
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const int chord = learning.load() ? 0 : juce::jlimit (0, chordChoices.size() - 1, (int) get ("chord"));
    // SLICE : la touche choisit la tranche (ROOT = la première), qui sonne à sa hauteur d'origine
    auto zone = current;
    const int sliceMode = juce::jlimit (0, (int) stab::sliceHits, (int) get ("slice"));
    if (sliceMode != stab::sliceOff && ! learning.load())
    {
        if (sample == nullptr)
            return;
        double starts[stab::maxSlices];
        const int count = stab::sliceStarts (sample->hits, sliceMode, get ("ssens"), starts);
        const int index = key - (int) get ("root");
        if (index < 0 || index >= count)
            return;
        const double from = starts[index], length = (index + 1 < count ? starts[index + 1] : 1.0) - from;
        zone.sliced = true;
        zone.start = from + length * current.start; // START et LENGTH agissent à l'intérieur de chaque tranche
        zone.end = from + length * current.end;
        if (zone.oneShot)
            zone.release = juce::jmin (zone.release, 0.006f); // sinon le fondu de fin mangerait les tranches courtes
        lastSlice.store (index);
        // CUT : une nouvelle tranche coupe la précédente, sauf si elles sont jouées ensemble (moins de 10 ms)
        if (clock - lastSliceTime > (int64_t) (0.01 * sampleRate) || sliceGroup == 0)
            sliceGroup = voiceCounter + 1;
        lastSliceTime = clock;
        if (get ("scut") > 0.5f)
            for (auto& v : voices)
                if (v.isActive() && v.isSliced() && v.getAge() < sliceGroup)
                    v.kill();
    }
    const auto intervals = chordFor (chord, zone.sliced ? (int) get ("root") : key);
    const float spread = get ("spread");
    const float velSens = get ("vel");
    const float vel = (1.0f - velSens) + velSens * velocity;
    const float chordGain = 1.0f / std::sqrt ((float) intervals.size());
    const int n = (int) intervals.size();
    if (n == 0)
        return;
    lastNote.store (key);

    for (int i = 0; i < n; ++i)
    {
        // Voix libre, sinon la plus ancienne (relâchée en priorité)
        stab::Voice* target = nullptr;
        for (auto& v : voices)
            if (! v.isActive())
            {
                target = &v;
                break;
            }
        if (target == nullptr)
        {
            for (auto& v : voices)
                if (target == nullptr || (v.isReleased() && ! target->isReleased())
                    || (v.isReleased() == target->isReleased() && v.getAge() < target->getAge()))
                    target = &v;
            stolen.add (target->getLastLeft(), target->getLastRight());
        }
        const float pan = n > 1 ? spread * (2.0f * (float) i / (float) (n - 1) - 1.0f) : 0.0f;
        target->start (sample, key, key + intervals[(size_t) i], vel * chordGain, pan, zone, sampleRate, ++voiceCounter);
        target->setPitch (voiceSemitones (*target));
    }
}

void StabAudioProcessor::noteOff (int key)
{
    for (auto& v : voices)
        if (v.isActive() && v.getKey() == key)
            v.release();
}

StabAudioProcessor::ChordNotes StabAudioProcessor::chordFor (int chord, int key) const
{
    ChordNotes out;
    if (chord < chordLearned)
    {
        for (int x : chordIntervals[(size_t) juce::jlimit (0, (int) chordIntervals.size() - 1, chord)])
            out.push_back (x);
        return out;
    }
    if (chord == chordLearned)
    {
        const auto packed = learned.load();
        const int count = (int) (packed & 0xffu);
        for (int i = 0; i < count && i < maxLearnNotes; ++i)
            out.push_back ((int) ((packed >> (8 * (i + 1))) & 0xffu));
        if (out.empty())
            out.push_back (0);
        return out;
    }
    // IN KEY : la note jouée est ramenée dans la gamme, puis on empile une tierce sur deux de la gamme
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    ravie::keylink::Key k;
    k.valid = true;
    k.root = (int) get ("skey");
    k.scale = juce::jlimit (0, ravie::keylink::numScales - 1, (int) get ("sscale"));
    if (get ("slink") > 0.5f)
        if (const auto linked = ravie::keylink::current(); linked.valid)
            k = linked;
    const int mask = ravie::keylink::scaleMasks[(size_t) k.scale];
    auto inScale = [&] (int note) { return ((mask >> (((note - k.root) % 12 + 12) % 12)) & 1) != 0; };
    const int root = ravie::keylink::snapToScale (key, k);
    out.push_back (root - key);
    const int wanted = chord == chordInKey7 ? 4 : 3;
    int note = root, steps = 0;
    while ((int) out.size() < wanted && note < root + 24)
    {
        ++note;
        if (inScale (note) && (++steps % 2) == 0) // une note de la gamme sur deux : tierce, quinte, septième
            out.push_back (note - key);
    }
    return out;
}

void StabAudioProcessor::handleMidi (const juce::MidiMessage& m, const stab::SamplePtr& sample)
{
    // LEARN : on retient les notes jouées ensemble ; quand toutes sont relâchées, l'accord est rangé dans LEARNED
    if (learning.load() && m.isNoteOn())
    {
        if (learnCount < maxLearnNotes)
            learnNotes[(size_t) learnCount++] = m.getNoteNumber();
        ++learnHeld;
    }
    else if (learning.load() && m.isNoteOff() && learnHeld > 0 && --learnHeld == 0 && learnCount > 0)
    {
        std::sort (learnNotes.begin(), learnNotes.begin() + learnCount);
        uint64_t packed = 0;
        int count = 0;
        for (int i = 0; i < learnCount; ++i)
        {
            const int interval = learnNotes[(size_t) i] - learnNotes[0];
            if (interval > 60 || (i > 0 && learnNotes[(size_t) i] == learnNotes[(size_t) i - 1]))
                continue;
            packed |= (uint64_t) interval << (8 * (count + 1));
            ++count;
        }
        learned.store (packed | (uint64_t) count);
        learnCount = 0;
        learning.store (false);
        learnDone.store (true);
    }

    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getFloatVelocity(), sample);
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
        bend = (m.getPitchWheelValue() - 8192) / 8192.0;
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (auto& v : voices)
            if (v.isActive())
                v.kill();
}

void StabAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || numCh == 0)
        return;

    {
        const juce::SpinLock::ScopedTryLockType sl (userLock);
        if (sl.isLocked())
            audioUser = userSample;
    }
    if (learnRequest.exchange (false))
    {
        learnCount = learnHeld = 0;
        learning.store (true);
    }
    const int source = (int) apvts.getRawParameterValue ("source")->load();
    const auto sample = source == stab::user ? audioUser : builtIns[(size_t) juce::jlimit (0, stab::user - 1, source)];
    current = readSettings();

    const int vintage = juce::jlimit (0, 4, (int) apvts.getRawParameterValue ("vintage")->load());
    const double holdInc = vintage > 0 ? vintageRates[vintage] / sampleRate : 1.0;
    const float q = vintage > 0 ? std::exp2 (vintageBits[vintage] - 1.0f) : 0.0f;
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);
    auto midiIt = midi.cbegin();
    for (int i = 0; i < n; ++i)
    {
        for (; midiIt != midi.cend() && (*midiIt).samplePosition <= i; ++midiIt)
            handleMidi ((*midiIt).getMessage(), sample);
        if ((i & 31) == 0) // hauteur (pitch bend, TUNE) mise à jour toutes les 32 valeurs
            for (auto& v : voices)
                if (v.isActive())
                    v.setPitch (voiceSemitones (v));

        ++clock;
        float l = 0.0f, r = 0.0f;
        for (auto& v : voices)
            v.render (l, r);
        stolen.process (l, r);

        if (vintage > 0)
        {
            holdPhase += holdInc;
            if (holdPhase >= 1.0)
            {
                holdPhase -= 1.0;
                heldL = std::round (juce::jlimit (-1.0f, 1.0f, l) * q) / q;
                heldR = std::round (juce::jlimit (-1.0f, 1.0f, r) * q) / q;
            }
            l = heldL;
            r = heldR;
        }
        const float g = outSmooth.getNextValue();
        l *= g;
        r *= g;
        limiter.process (l, r);
        if (numCh > 1)
        {
            left[i] = l;
            right[i] = r;
        }
        else
            left[i] = 0.5f * (l + r);
    }
    midi.clear();

    int count = 0, shown = 0;
    for (auto& v : voices)
        if (v.isActive())
        {
            ++count;
            if (shown < numShownVoices)
                voicePositions[(size_t) shown++].store ((float) v.getPosition(), std::memory_order_relaxed);
        }
    for (; shown < numShownVoices; ++shown)
        voicePositions[(size_t) shown].store (-1.0f, std::memory_order_relaxed);
    activeVoices.store (count, std::memory_order_relaxed);
}

//==============================================================================
bool StabAudioProcessor::loadUserFile (const juce::File& file)
{
    juce::MemoryBlock mb;
    if (file.getSize() > 8 * 1024 * 1024 || ! file.loadFileAsData (mb))
        return false;
    if (! loadUserData (mb, file.getFileNameWithoutExtension()))
        return false;
    if (auto* p = apvts.getParameter ("source"))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) stab::user));
    return true;
}

bool StabAudioProcessor::loadUserData (const juce::MemoryBlock& fileData, const juce::String& name)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (fileData, false)));
    if (reader == nullptr || reader->lengthInSamples < 16 || reader->sampleRate <= 0.0)
        return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
    juce::AudioBuffer<float> raw ((int) juce::jmax (1u, reader->numChannels), len);
    reader->read (&raw, 0, len, 0, true, true);

    auto s = std::make_shared<stab::Sample>();
    s->name = name.toUpperCase();
    s->sampleRate = reader->sampleRate;
    s->data.setSize (2, len);
    for (int c = 0; c < 2; ++c)
        s->data.copyFrom (c, 0, raw, juce::jmin (c, raw.getNumChannels() - 1), 0, len);
    const float peak = s->data.getMagnitude (0, len);
    if (peak > 1.0e-5f)
        s->data.applyGain (0.89f / peak);
    s->hits = stab::findHits (s->data.getReadPointer (0), s->data.getReadPointer (1), len, s->sampleRate);

    const juce::SpinLock::ScopedLockType sl (userLock);
    retiredUser = userSample; // l'ancien reste en vie ici, pas libéré dans le thread audio
    userSample = s;
    userFileData = fileData;
    userName = s->name;
    userVersion.fetch_add (1);
    return true;
}

void StabAudioProcessor::clearUser()
{
    const juce::SpinLock::ScopedLockType sl (userLock);
    retiredUser = userSample;
    userSample = nullptr;
    userFileData.reset();
    userName = {};
    userVersion.fetch_add (1);
}

juce::String StabAudioProcessor::learnedText() const
{
    const auto packed = learned.load();
    const int count = (int) (packed & 0xffu);
    if (count == 0)
        return "AUCUN";
    juce::String t;
    for (int i = 0; i < count && i < maxLearnNotes; ++i)
        t << (i > 0 ? " " : "") << (int) ((packed >> (8 * (i + 1))) & 0xffu);
    return t;
}

juce::String StabAudioProcessor::getUserName() const
{
    const juce::SpinLock::ScopedLockType sl (userLock);
    return userName;
}

void StabAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    state.setProperty ("learned", juce::String::toHexString ((juce::int64) learned.load()), nullptr);
    {
        // Ton sample voyage avec la session et les presets .ravie
        const juce::SpinLock::ScopedLockType sl (userLock);
        state.setProperty ("userName", userName, nullptr);
        state.setProperty ("userData", userFileData.getSize() > 0 ? userFileData.toBase64Encoding() : juce::String(), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StabAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    if (state.hasProperty ("learned"))
        learned.store ((uint64_t) state.getProperty ("learned").toString().getHexValue64());
    state.removeProperty ("learned", nullptr);
    const auto b64 = state.getProperty ("userData").toString();
    juce::MemoryBlock mb;
    if (b64.isNotEmpty() && mb.fromBase64Encoding (b64))
    {
        bool same = false;
        {
            const juce::SpinLock::ScopedLockType sl (userLock);
            same = mb == userFileData;
        }
        if (! same) // undo / A-B : on ne redécode pas le même fichier
            loadUserData (mb, state.getProperty ("userName").toString());
    }
    else if (b64.isEmpty())
        clearUser();
    state.removeProperty ("userData", nullptr);
    state.removeProperty ("userName", nullptr);
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* StabAudioProcessor::createEditor() { return new ravie::ui::EditorShell<StabAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StabAudioProcessor(); }
