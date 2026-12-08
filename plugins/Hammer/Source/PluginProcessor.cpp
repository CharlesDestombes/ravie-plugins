#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>
#include "Presets.h"
#include <ravie/KeyLink.h>
#include <ravie/ui/Controls.h>

namespace
{
// Ordre des pointeurs dans raw[]
enum ParamIndex
{
    pTune, pKeyTrack, pPitchStart, pPitchTime, pPitchCurve, pTailDrop,
    pAttack, pHold, pTail, pTailShape, pWave, pVelSens,
    pClick, pClickTone,
    pDrive, pBite, pBiteFreq, pType, pAmount, pTone, pCrush,
    pOutput, pClip, pFocus, pSmash, pSub,
    pTransLevel, pTransTune, pRumble, pRumbleSize, pRumbleTone, pRumbleDrive, numParams
};

const char* paramIds[] = { "tune", "keytrack", "pstart", "ptime", "pcurve", "tdrop",
                           "attack", "hold", "tail", "tshape", "wave", "velsens",
                           "click", "ctone",
                           "drive", "bite", "bfreq", "dtype", "amount", "tone", "crush",
                           "output", "clip", "focus", "smash", "sub",
                           "tlevel", "ttune", "rumble", "rsize", "rtone", "rdrive" };
static_assert (sizeof (paramIds) / sizeof (paramIds[0]) == numParams);
} // namespace

const juce::StringArray HammerAudioProcessor::typeChoices { "TUBE", "HARD", "FOLD", "RECT", "RAVE", "DIGI" };
const juce::StringArray HammerAudioProcessor::bassChoices { "OFF", "OFFBEAT", "ROLLING", "GALLOP", "TRIPLET" };

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout HammerAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> range, float def,
                           std::function<String (float)> toText)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([toText] (float v, int) { return toText (v); })));
    };
    auto skewed = [] (float lo, float hi, float centre) { NormalisableRange<float> r { lo, hi }; r.setSkewForCentre (centre); return r; };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto ms = [] (float v) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; };
    auto st = [] (float v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; };
    auto hz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };

    // Pitch
    floatParam ("tune", "Tune", { -24.0f, 24.0f, 1.0f }, 0.0f, st);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "keytrack", 1 }, "Key Track", true));
    floatParam ("pstart", "Pitch Start", { 0.0f, 72.0f }, 36.0f, st);
    floatParam ("ptime", "Pitch Time", skewed (2.0f, 300.0f, 35.0f), 35.0f, ms);
    floatParam ("pcurve", "Pitch Curve", { 0.0f, 1.0f }, 0.3f, [] (float v) {
        return v < 0.05f ? String ("EXPO") : (v > 0.95f ? String ("ZOOM") : String (roundToInt (v * 100.0f)) + " %");
    });
    floatParam ("tdrop", "Tail Drop", { 0.0f, 24.0f }, 2.0f, [] (float v) { return "-" + String (v, 1) + " st"; });

    // Amplitude
    floatParam ("attack", "Attack", skewed (0.0f, 20.0f, 3.0f), 0.5f, ms);
    floatParam ("hold", "Hold", skewed (0.0f, 400.0f, 80.0f), 60.0f, ms);
    floatParam ("tail", "Tail", skewed (20.0f, 2500.0f, 400.0f), 300.0f, ms); // 60 + 300 ms : le kick laisse un creux avant le suivant jusqu'à 160 BPM
    floatParam ("tshape", "Tail Shape", { 0.0f, 1.0f }, 0.5f, [] (float v) {
        return v < 0.1f ? String ("FAT") : (v > 0.9f ? String ("PUNCH") : String (roundToInt (v * 100.0f)) + " %");
    });
    floatParam ("wave", "Wave", { 0.0f, 1.0f }, 0.2f, [] (float v) { return v < 0.02f ? String ("SINE") : String (roundToInt (v * 100.0f)) + " %"; });
    floatParam ("velsens", "Velocity", { 0.0f, 1.0f }, 0.3f, percent);

    // Click
    floatParam ("click", "Click", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("ctone", "Click Tone", skewed (500.0f, 16000.0f, 4000.0f), 4000.0f, hz);

    // Distorsion
    floatParam ("drive", "Drive", { 0.0f, 1.0f }, 0.6f, [] (float v) { return "+" + String (roundToInt (v * 36.0f)) + " dB"; });
    floatParam ("focus", "Focus", skewed (20.0f, 1000.0f, 200.0f), 120.0f,
                [] (float v) { return v <= 25.0f ? String ("OFF") : String (roundToInt (v)) + " Hz"; });
    floatParam ("bite", "Bite", { 0.0f, 1.0f }, 0.6f, [] (float v) { return "+" + String (v * 18.0f, 1) + " dB"; });
    floatParam ("bfreq", "Bite Freq", skewed (100.0f, 4000.0f, 800.0f), 1000.0f, hz);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dtype", 1 }, "Dist Type", typeChoices, 1));
    floatParam ("amount", "Amount", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("smash", "Smash", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("tone", "Tone", skewed (200.0f, 20000.0f, 4000.0f), 9000.0f, hz);
    floatParam ("crush", "Crush", { 0.0f, 1.0f }, 0.0f, percent);

    // Sortie
    floatParam ("sub", "Sub", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("output", "Output", { -36.0f, 6.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "clip", 1 }, "Clipper", true));

    // Couche de transitoire et rumble
    floatParam ("tlevel", "Layer Level", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; });
    floatParam ("ttune", "Layer Tune", { -24.0f, 24.0f }, 0.0f, st);
    floatParam ("rumble", "Rumble", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; });
    floatParam ("rsize", "Rumble Size", { 0.0f, 1.0f }, 0.7f, percent);
    floatParam ("rtone", "Rumble Tone", skewed (50.0f, 600.0f, 160.0f), 160.0f, hz);
    floatParam ("rdrive", "Rumble Drive", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("rduck", "Rumble Duck", { 0.0f, 1.0f }, 1.0f, percent); // creusement du rumble sous le kick et la basse

    // Basse calée sur le tempo, KEY LINK
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "bass", 1 }, "Bass Pattern", bassChoices, 0));
    floatParam ("blevel", "Bass Level", { 0.0f, 1.0f }, 0.7f, percent);
    floatParam ("btune", "Bass Tune", { -12.0f, 12.0f, 1.0f }, 0.0f, st);
    floatParam ("bdecay", "Bass Decay", skewed (30.0f, 400.0f, 120.0f), 120.0f, ms);
    floatParam ("bpunch", "Bass Punch", { 0.0f, 1.0f }, 0.4f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Key Link", false));

    return layout;
}

//==============================================================================
HammerAudioProcessor::HammerAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (int i = 0; i < numParams; ++i)
        raw[i] = apvts.getRawParameterValue (paramIds[i]);
    pBass = apvts.getRawParameterValue ("bass");
    pBassLevel = apvts.getRawParameterValue ("blevel");
    pBassTune = apvts.getRawParameterValue ("btune");
    pBassDecay = apvts.getRawParameterValue ("bdecay");
    pBassPunch = apvts.getRawParameterValue ("bpunch");
    pRumbleDuck = apvts.getRawParameterValue ("rduck");
    pLink = apvts.getRawParameterValue ("link");
}

hammer::KickParams HammerAudioProcessor::readParams() const noexcept
{
    hammer::KickParams p;
    p.tuneSt = raw[pTune]->load();
    p.keyTrack = raw[pKeyTrack]->load() > 0.5f;
    p.pitchStartSt = raw[pPitchStart]->load();
    p.pitchTimeMs = raw[pPitchTime]->load();
    p.pitchCurve = raw[pPitchCurve]->load();
    p.tailDropSt = raw[pTailDrop]->load();
    p.attackMs = juce::jmax (0.05f, raw[pAttack]->load());
    p.holdMs = raw[pHold]->load();
    p.tailMs = raw[pTail]->load();
    p.tailShape = raw[pTailShape]->load();
    p.wave = raw[pWave]->load();
    p.velSens = raw[pVelSens]->load();
    p.click = raw[pClick]->load();
    p.clickTone = raw[pClickTone]->load();
    p.drive = raw[pDrive]->load();
    p.focusHz = raw[pFocus]->load();
    p.smash = raw[pSmash]->load();
    p.sub = raw[pSub]->load();
    p.bite = raw[pBite]->load();
    p.biteFreq = raw[pBiteFreq]->load();
    p.type = (hammer::DistType) juce::jlimit (0, 5, (int) raw[pType]->load());
    p.amount = raw[pAmount]->load();
    p.toneHz = raw[pTone]->load();
    p.crush = raw[pCrush]->load();
    p.outputDb = raw[pOutput]->load();
    p.clip = raw[pClip]->load() > 0.5f;
    p.transientLevel = raw[pTransLevel]->load();
    p.transientTuneSt = raw[pTransTune]->load();
    p.rumble = raw[pRumble]->load();
    p.rumbleSize = raw[pRumbleSize]->load();
    p.rumbleToneHz = raw[pRumbleTone]->load();
    p.rumbleDrive = raw[pRumbleDrive]->load();
    p.rumbleDuck = pRumbleDuck->load();
    p.bassLevel = pBassLevel->load();
    p.bassTuneSt = pBassTune->load();
    p.bassDecayMs = pBassDecay->load();
    p.bassPunch = pBassPunch->load();
    return p;
}

bool HammerAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void HammerAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlockSize = juce::jmax (1, samplesPerBlock);
    engine.prepare (sampleRate, maxBlockSize);
    engine.setParams (readParams());
    setLatencySamples ((int) std::round (engine.getLatencySamples()));
}

void HammerAudioProcessor::render (float* out, int start, int end)
{
    for (int pos = start; pos < end; pos += maxBlockSize)
        engine.process (out + pos, juce::jmin (maxBlockSize, end - pos));
}

void HammerAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0)
        return;

    // Contrôleurs : pitch bend (+/- 12 demi-tons, glissés de kick hardcore) et molette (plus de distorsion)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isPitchWheel())
            bendSt = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 12.0f;
        else if (m.isControllerOfType (1))
            modWheel = (float) m.getControllerValue() / 127.0f;
    }
    auto params = readParams();
    params.bendSt = bendSt;
    const bool linkOn = pLink->load() > 0.5f && ravie::keylink::current().valid;
    if (linkOn)
        params.keyTrack = true; // KEY LINK impose la note : elle doit être suivie même si KEY TRACK est sur OFF
    params.amount += (1.0f - params.amount) * modWheel;
    engine.setParams (params);
    float* out = buffer.getWritePointer (0);

    // KEY LINK : la fondamentale d'Anthem fixe la hauteur du kick (octave de C1), quelle que soit la note jouée
    int linkNote = -1;
    if (pLink->load() > 0.5f)
    {
        const auto k = ravie::keylink::current();
        if (k.valid)
            linkNote = k.root <= 6 ? 36 + k.root : 24 + k.root;
    }
    auto noteFor = [linkNote] (int midiNote) { return linkNote >= 0 ? linkNote : midiNote; };

    if (pendingHits.exchange (0, std::memory_order_relaxed) > 0)
    {
        engine.trigger (noteFor (lastNote.load()), 1.0f);
        triggerCount.fetch_add (1, std::memory_order_relaxed);
    }

    // Événements du bloc : kicks (notes MIDI) et coups de basse (grille du tempo), dans l'ordre
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const double qps = host.bpm / 60.0 / getSampleRate();
    struct Event { int at; int note; float vel; bool bass; };
    std::array<Event, 96> events;
    int numEvents = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn() && numEvents < (int) events.size())
            events[(size_t) numEvents++] = { juce::jlimit (0, numSamples, meta.samplePosition), msg.getNoteNumber(), msg.getFloatVelocity(), false };
    }

    const int bassPattern = juce::jlimit (0, 4, (int) pBass->load());
    if (bassPattern > 0 && host.playing && qps > 0.0)
    {
        // Positions dans le temps (en noires) : OFFBEAT, ROLLING, GALLOP, TRIPLET
        static const std::vector<double> offsets[] = { {}, { 0.5 }, { 0.25, 0.5, 0.75 }, { 0.5, 0.75 }, { 1.0 / 3.0, 2.0 / 3.0 } };
        const double q0 = host.ppq, q1 = host.ppq + numSamples * qps;
        for (double beat = std::floor (q0); beat < q1; beat += 1.0)
            for (double o : offsets[bassPattern])
            {
                const double t = beat + o;
                if (t >= q0 && t < q1 && numEvents < (int) events.size())
                    events[(size_t) numEvents++] = { juce::jlimit (0, numSamples - 1, (int) ((t - q0) / qps)), -1, 0.85f, true };
            }
    }
    std::sort (events.begin(), events.begin() + numEvents, [] (const Event& a, const Event& b) { return a.at < b.at || (a.at == b.at && ! a.bass && b.bass); });

    int pos = 0;
    for (int e = 0; e < numEvents; ++e)
    {
        const auto& ev = events[(size_t) e];
        const int at = juce::jlimit (pos, numSamples, ev.at);
        render (out, pos, at);
        pos = at;
        const double q = host.ppq + at * qps;
        if (! ev.bass)
        {
            engine.trigger (noteFor (ev.note), ev.vel);
            lastNote.store (ev.note, std::memory_order_relaxed);
            triggerCount.fetch_add (1, std::memory_order_relaxed);
            lastKickQ = host.playing ? q : -1.0e9;
        }
        else if (lastKickQ >= std::floor (q + 1.0e-6) - 0.02 && lastKickQ <= q)
            engine.triggerBass (noteFor (lastNote.load()), ev.vel); // la basse ne joue que dans les temps où un kick a tapé
    }
    render (out, pos, numSamples);

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}

//==============================================================================
// Les presets passent uniquement par l'interface du plugin : les exposer comme "programmes"
// VST3 permettait à l'hôte de réappliquer un preset par-dessus un état restauré.
int HammerAudioProcessor::getNumPrograms() { return 1; }
const juce::String HammerAudioProcessor::getProgramName (int) { return getPresetName(); }
void HammerAudioProcessor::setCurrentProgram (int) {}

void HammerAudioProcessor::loadFactoryPreset (int index)
{
    const auto& presets = hammer::factoryPresets();
    if (index < 0 || index >= (int) presets.size())
        return;
    currentProgram = index;
    hammer::applyFactoryPreset (apvts, index);
    setPresetName (presets[(size_t) index].name);
}

void HammerAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", getPresetName(), nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    {
        // Le sample de transitoire voyage avec la session et les presets (pratique pour les partager)
        const juce::ScopedLock sl (layerLock);
        state.setProperty ("layerName", layerName, nullptr);
        state.setProperty ("layerData", layerBase64, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void HammerAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    setPresetName (state.getProperty ("presetName", "INIT").toString());
    currentProgram = (int) state.getProperty ("program", 0);
    const auto layerB64 = state.getProperty ("layerData").toString();
    juce::MemoryBlock mb;
    if (layerB64.isNotEmpty() && mb.fromBase64Encoding (layerB64))
    {
        bool same = false;
        {
            const juce::ScopedLock sl (layerLock);
            same = mb == layerFileData;
        }
        if (! same) // undo / A-B : on ne redécode pas le même fichier
            loadLayerData (mb, state.getProperty ("layerName").toString());
    }
    else if (layerB64.isEmpty())
        clearLayer();
    state.removeProperty ("layerData", nullptr);
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

//==============================================================================
bool HammerAudioProcessor::loadLayerFile (const juce::File& file)
{
    juce::MemoryBlock mb;
    if (file.getSize() > 4 * 1024 * 1024 || ! file.loadFileAsData (mb))
        return false;
    return loadLayerData (mb, file.getFileNameWithoutExtension());
}

bool HammerAudioProcessor::loadLayerData (const juce::MemoryBlock& fileData, const juce::String& name)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    auto stream = std::make_unique<juce::MemoryInputStream> (fileData, false);
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (std::move (stream)));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 2.0)); // 2 s max
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), len);
    reader->read (&buf, 0, len, 0, true, true);
    std::vector<float> mono ((size_t) len + 1, 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] += buf.getSample (c, i) / (float) buf.getNumChannels();
    // normalisé à -1 dBFS pour que LAYER LEVEL ait le même sens quel que soit le fichier
    float peak = 0.0f;
    for (auto v : mono) peak = juce::jmax (peak, std::abs (v));
    if (peak > 1.0e-5f)
        for (auto& v : mono) v *= 0.89f / peak;
    engine.setTransientSample (std::move (mono), reader->sampleRate);
    const juce::ScopedLock sl (layerLock);
    layerFileData = fileData;
    layerBase64 = fileData.toBase64Encoding(); // calculé une fois : l'état est relu souvent (undo, A/B)
    layerName = name;
    return true;
}

void HammerAudioProcessor::clearLayer()
{
    engine.setTransientSample ({}, 44100.0);
    const juce::ScopedLock sl (layerLock);
    layerFileData.reset();
    layerBase64 = {};
    layerName = {};
}

juce::String HammerAudioProcessor::getLayerName() const
{
    const juce::ScopedLock sl (layerLock);
    return layerName;
}

//==============================================================================
juce::File HammerAudioProcessor::renderKickToFile()
{
    // Un coup rendu hors temps réel dans une copie du plugin, écrit en WAV 24 bits.
    HammerAudioProcessor copy;
    juce::MemoryBlock state;
    getStateInformation (state);
    copy.setStateInformation (state.getData(), (int) state.getSize());
    constexpr double rate = 48000.0;
    constexpr int kickBlock = 512;
    copy.setPlayConfigDetails (0, 2, rate, kickBlock);
    copy.prepareToPlay (rate, kickBlock);

    const auto p = copy.readParams();
    const double seconds = juce::jlimit (0.2, 8.0, p.totalLengthMs() / 1000.0 + 0.08 + (p.rumble > 0.001f ? 1.5 + 2.0 * p.rumbleSize : 0.0));
    const int latency = copy.getLatencySamples();
    const int total = (int) (seconds * rate) + latency;
    juce::AudioBuffer<float> out (2, total), block (2, kickBlock);
    for (int pos = 0; pos < total; pos += kickBlock)
    {
        const int n = juce::jmin (kickBlock, total - pos);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer midi;
        if (pos == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, lastNote.load(), (juce::uint8) 127), 0);
        copy.processBlock (block, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, block, c, 0, n);
    }
    const int length = total - latency;
    // court fondu de fin pour ne pas couper net la queue
    const int fade = juce::jmin (length, (int) (0.01 * rate));
    for (int c = 0; c < 2; ++c)
        out.applyGainRamp (c, total - fade, fade, 1.0f, 0.0f);

    auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Hammer Kicks");
    folder.createDirectory();
    auto file = folder.getChildFile (juce::File::createLegalFileName ("HAMMER " + getPresetName()) + ".wav");
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    if (stream == nullptr)
        return {};
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr)
        return {};
    writer->writeFromAudioSampleBuffer (out, latency, length);
    writer.reset();
    return file;
}

//==============================================================================
void HammerAudioProcessor::randomizeStyle (int style)
{
    // Tirage au hasard, mais dans les plages qui sonnent pour chaque genre.
    juce::Random r;
    auto range = [&] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    auto pick = [&] (std::initializer_list<float> v) { return *(v.begin() + r.nextInt ((int) v.size())); };
    std::vector<std::pair<juce::String, float>> v;
    switch (style)
    {
        case 0: // GABBER : attaque qui claque, queue moyenne, très saturé
            v = { { "pstart", range (34, 48) }, { "ptime", range (18, 45) }, { "pcurve", range (0.2f, 0.5f) }, { "tdrop", range (1, 4) },
                  { "hold", range (30, 90) }, { "tail", range (250, 480) }, { "tshape", range (0.4f, 0.7f) }, { "wave", range (0.1f, 0.4f) },
                  { "click", range (0.3f, 0.6f) }, { "drive", range (0.6f, 0.9f) }, { "focus", range (90, 180) }, { "bite", range (0.4f, 0.8f) },
                  { "bfreq", range (700, 1600) }, { "dtype", pick ({ 0, 1 }) }, { "amount", range (0.5f, 0.85f) }, { "smash", range (0.4f, 0.75f) },
                  { "tone", range (5000, 10000) }, { "sub", range (0.2f, 0.45f) } };
            break;
        case 1: // HARDSTYLE : longue queue qui descend, médiums chantants
            v = { { "pstart", range (30, 42) }, { "ptime", range (35, 80) }, { "pcurve", range (0.4f, 0.8f) }, { "tdrop", range (5, 12) },
                  { "hold", range (60, 160) }, { "tail", range (500, 900) }, { "tshape", range (0.2f, 0.5f) }, { "wave", range (0.2f, 0.5f) },
                  { "click", range (0.2f, 0.5f) }, { "drive", range (0.5f, 0.8f) }, { "focus", range (120, 220) }, { "bite", range (0.6f, 1.0f) },
                  { "bfreq", range (500, 1200) }, { "dtype", pick ({ 0, 2 }) }, { "amount", range (0.4f, 0.75f) }, { "smash", range (0.3f, 0.6f) },
                  { "tone", range (4000, 8000) }, { "sub", range (0.35f, 0.6f) } };
            break;
        case 2: // FRENCHCORE : court, rapide, écrasé
            v = { { "pstart", range (40, 60) }, { "ptime", range (8, 25) }, { "pcurve", range (0.1f, 0.4f) }, { "tdrop", range (0, 3) },
                  { "hold", range (15, 60) }, { "tail", range (140, 300) }, { "tshape", range (0.6f, 0.9f) }, { "wave", range (0.3f, 0.7f) },
                  { "click", range (0.4f, 0.8f) }, { "drive", range (0.75f, 1.0f) }, { "focus", range (100, 250) }, { "bite", range (0.5f, 0.9f) },
                  { "bfreq", range (1000, 2500) }, { "dtype", pick ({ 1, 3, 4 }) }, { "amount", range (0.6f, 0.95f) }, { "smash", range (0.6f, 0.9f) },
                  { "tone", range (6000, 12000) }, { "crush", range (0.0f, 0.2f) }, { "sub", range (0.15f, 0.35f) } };
            break;
        default: // INDUSTRIAL : métallique, abîmé, avec un peu de rumble
            v = { { "pstart", range (24, 48) }, { "ptime", range (20, 70) }, { "pcurve", range (0.2f, 0.7f) }, { "tdrop", range (2, 8) },
                  { "hold", range (40, 120) }, { "tail", range (200, 600) }, { "tshape", range (0.3f, 0.7f) }, { "wave", range (0.3f, 0.8f) },
                  { "click", range (0.5f, 0.9f) }, { "ctone", range (1500, 6000) }, { "drive", range (0.5f, 0.9f) }, { "focus", range (60, 160) },
                  { "bite", range (0.5f, 1.0f) }, { "bfreq", range (300, 3000) }, { "dtype", pick ({ 2, 4, 5 }) }, { "amount", range (0.4f, 0.9f) },
                  { "smash", range (0.3f, 0.7f) }, { "tone", range (2000, 6000) }, { "crush", range (0.15f, 0.5f) }, { "sub", range (0.2f, 0.5f) },
                  { "rumble", range (0.2f, 0.5f) }, { "rsize", range (0.5f, 0.9f) }, { "rtone", range (100, 250) }, { "rdrive", range (0.4f, 0.8f) } };
            break;
    }
    // on garde le réglage de sortie, le key track, la couche importée et le clipper
    for (auto id : { "output", "keytrack", "clip", "tlevel", "ttune", "tune", "velsens" })
        if (auto* prm = apvts.getParameter (id))
            v.emplace_back (id, prm->convertFrom0to1 (prm->getValue()));
    hammer::applyValues (apvts, v);
    static const char* names[] = { "GABBER", "HARDSTYLE", "FRENCHCORE", "INDUSTRIAL" };
    setPresetName (juce::String ("DICE ") + names[juce::jlimit (0, 3, style)] + " " + juce::String (r.nextInt (900) + 100));
}

juce::AudioProcessorEditor* HammerAudioProcessor::createEditor()
{
    return new ravie::ui::EditorShell<HammerAudioProcessorEditor> (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HammerAudioProcessor();
}
