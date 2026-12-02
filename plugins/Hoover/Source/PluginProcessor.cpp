#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/KeyLink.h>

namespace
{
const float ratioValues[] = { 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 7.0f };
// cycles du LFO par noire (0 = FREE)
const double lfoCyclesPerQuarter[] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 1.5, 3.0, 6.0 };
// temps du delay en noires : 1/16, 1/8T, 1/8, 1/8D, 1/4, 1/4D, 1/2
const double delayQuarters[] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };

juce::String msText (float v, int)
{
    if (v >= 1000.0f)
        return juce::String (v / 1000.0f, 2) + " s";
    return juce::String (juce::roundToInt (v)) + " ms";
}
juce::String pctText (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
juce::String bipolarPct (float v, int)
{
    const int i = juce::roundToInt (v * 100.0f);
    return (i > 0 ? "+" : "") + juce::String (i) + " %";
}
juce::String stText (float v, int)
{
    const float r = std::round (v * 10.0f) / 10.0f;
    return (r > 0.0f ? "+" : "") + juce::String (r, std::abs (r - std::round (r)) < 0.05f ? 0 : 1) + " st";
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout HooverAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto choice = [&] (const char* id, const char* name, const StringArray& items, int def)
    { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto number = [&] (const char* id, const char* name, float lo, float hi, float def, float skewCentre,
                       std::function<String (float, int)> fmt)
    {
        NormalisableRange<float> range { lo, hi };
        if (skewCentre > lo && skewCentre < hi)
            range.setSkewForCentre (skewCentre);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (fmt)));
    };
    auto intParam = [&] (const char* id, const char* name, int lo, int hi, int def)
    { layout.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };

    // Voix
    choice ("mode", "Voice Mode", { "POLY", "MONO", "LEGATO" }, 0);
    number ("glide", "Glide", 0.0f, 1000.0f, 0.0f, 120.0f, [] (float v, int) { return v < 0.5f ? String ("OFF") : msText (v, 0); });
    intParam ("bend", "Bend Range", 1, 24, 12);

    // Oscillateurs
    number ("shape", "Shape", 0.0f, 1.0f, 0.5f, -1.0f, [] (float v, int) {
        if (v < 0.04f) return String ("SAW");
        if (std::abs (v - 0.5f) < 0.04f) return String ("HOOVER");
        if (v > 0.96f) return String ("PULSE");
        return String (roundToInt (v * 100.0f)) + " %"; });
    number ("pw", "Pulse Width", 0.05f, 0.5f, 0.3f, -1.0f, pctText);
    number ("pwm", "PWM", 0.0f, 1.0f, 0.4f, -1.0f, pctText);
    intParam ("unison", "Unison", 1, 7, 5);
    number ("detune", "Detune", 0.0f, 1.0f, 0.45f, -1.0f, pctText);
    number ("width", "Width", 0.0f, 1.0f, 0.8f, -1.0f, pctText);
    number ("sub", "Sub", 0.0f, 1.0f, 0.35f, -1.0f, [] (float v, int) { return v < 0.01f ? String ("OFF") : pctText (v, 0); });
    choice ("suboct", "Sub Octave", { "-1 OCT", "-2 OCT" }, 0);
    number ("fm", "FM", 0.0f, 1.0f, 0.0f, -1.0f, [] (float v, int) { return v < 0.005f ? String ("OFF") : pctText (v, 0); });
    choice ("ratio", "FM Ratio", { "x0.5", "x1", "x1.5", "x2", "x3", "x4", "x5", "x7" }, 3);
    number ("sync", "Sync", 0.0f, 1.0f, 0.0f, -1.0f, [] (float v, int) {
        return v < 0.005f ? String ("OFF") : "x" + String (1.0f + 7.0f * v, 1); });
    number ("noise", "Noise", 0.0f, 1.0f, 0.0f, -1.0f, [] (float v, int) { return v < 0.005f ? String ("OFF") : pctText (v, 0); });

    // Hauteur
    number ("pstart", "Pitch Start", -36.0f, 36.0f, 0.0f, -100.0f, [] (float v, int) { return std::abs (v) < 0.05f ? String ("OFF") : stText (v, 0); });
    number ("ptime", "Pitch Time", 5.0f, 1500.0f, 150.0f, 150.0f, msText);
    number ("fall", "Fall", 0.0f, 36.0f, 0.0f, -1.0f, [] (float v, int) { return v < 0.05f ? String ("OFF") : "-" + String (roundToInt (v)) + " st"; });

    // LFO
    choice ("lfowave", "LFO Wave", { "SINE", "TRI", "SAW DN", "SQUARE", "S&H" }, 0);
    choice ("lforate", "LFO Sync", { "FREE", "1/1", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T", "1/16T" }, 0);
    number ("lfohz", "LFO Rate", 0.05f, 30.0f, 5.0f, 3.0f, [] (float v, int) { return String (v, v < 10.0f ? 2 : 1) + " Hz"; });
    number ("lfopitch", "LFO > Pitch", 0.0f, 12.0f, 0.0f, 1.5f, [] (float v, int) { return v < 0.01f ? String ("OFF") : String (v, v < 1.0f ? 2 : 1) + " st"; });
    number ("lfocut", "LFO > Cutoff", 0.0f, 1.0f, 0.0f, -1.0f, pctText);
    number ("lfopw", "LFO > Width", 0.0f, 1.0f, 0.0f, -1.0f, pctText);
    number ("lfosyn", "LFO > Sync", 0.0f, 1.0f, 0.0f, -1.0f, pctText);
    number ("lfofade", "LFO Fade In", 0.0f, 3000.0f, 0.0f, 400.0f, [] (float v, int) { return v < 1.0f ? String ("OFF") : msText (v, 0); });

    // Filtre + enveloppe de modulation
    choice ("ftype", "Filter Type", { "LP24", "LP12", "BP", "HP", "NOTCH", "BP24" }, 0);
    number ("cutoff", "Cutoff", 30.0f, 20000.0f, 7000.0f, 1200.0f, [] (float v, int) {
        return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });
    number ("reso", "Resonance", 0.0f, 1.0f, 0.2f, -1.0f, pctText);
    number ("keytrack", "Key Track", 0.0f, 1.0f, 0.3f, -1.0f, pctText);
    number ("envamt", "Env > Cutoff", -1.0f, 1.0f, 0.25f, -100.0f, bipolarPct);
    number ("syncenv", "Env > Sync", -1.0f, 1.0f, 0.0f, -100.0f, bipolarPct);
    number ("fmenv", "Env > FM", -1.0f, 1.0f, 0.0f, -100.0f, bipolarPct);
    number ("mattack", "Mod Attack", 0.0f, 2000.0f, 2.0f, 150.0f, msText);
    number ("mdecay", "Mod Decay", 5.0f, 5000.0f, 400.0f, 400.0f, msText);
    number ("msustain", "Mod Sustain", 0.0f, 1.0f, 0.3f, -1.0f, pctText);
    number ("mrelease", "Mod Release", 5.0f, 5000.0f, 300.0f, 400.0f, msText);

    // Amplitude
    number ("attack", "Attack", 0.0f, 3000.0f, 3.0f, 150.0f, msText);
    number ("decay", "Decay", 5.0f, 5000.0f, 600.0f, 400.0f, msText);
    number ("sustain", "Sustain", 0.0f, 1.0f, 0.85f, -1.0f, pctText);
    number ("release", "Release", 5.0f, 5000.0f, 250.0f, 400.0f, msText);
    number ("velsens", "Velocity", 0.0f, 1.0f, 0.4f, -1.0f, pctText);
    number ("level", "Level", -18.0f, 12.0f, 0.0f, -100.0f, [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });

    // Distorsion, chorus, sortie
    choice ("dtype", "Drive Type", { "SOFT", "HARD", "FOLD", "RECT", "CRUSH" }, 0);
    number ("drive", "Drive", 0.0f, 1.0f, 0.0f, -1.0f, [] (float v, int) { return v < 0.005f ? String ("OFF") : pctText (v, 0); });
    number ("dtone", "Drive Tone", 500.0f, 20000.0f, 16000.0f, 5000.0f, [] (float v, int) {
        return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });
    number ("dmix", "Drive Mix", 0.0f, 1.0f, 1.0f, -1.0f, pctText);
    number ("chorus", "Chorus", 0.0f, 1.0f, 0.5f, -1.0f, [] (float v, int) { return v < 0.005f ? String ("OFF") : pctText (v, 0); });
    number ("output", "Output", -24.0f, 6.0f, -6.0f, -100.0f, [] (float v, int) { return String (v, 1) + " dB"; });

    // Matrice de modulation, LFO 2, contrôleurs, TRILL, KEY LINK
    number ("lfofm", "LFO > FM", 0.0f, 1.0f, 0.0f, -1.0f, pctText);
    number ("pwenv", "Env > Width", -1.0f, 1.0f, 0.0f, -100.0f, bipolarPct);
    choice ("lfo2wave", "LFO2 Wave", { "SINE", "TRI", "SQUARE", "S&H" }, 0);
    choice ("lfo2rate", "LFO2 Sync", { "FREE", "1/1", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T", "1/16T" }, 0);
    number ("lfo2hz", "LFO2 Rate", 0.05f, 30.0f, 0.5f, 3.0f, [] (float v, int) { return String (v, v < 10.0f ? 2 : 1) + " Hz"; });
    choice ("lfo2dst", "LFO2 Dest", { "PITCH", "CUTOFF", "WIDTH", "SYNC", "FM" }, 1);
    number ("lfo2amt", "LFO2 Amount", -1.0f, 1.0f, 0.0f, -100.0f, bipolarPct);
    choice ("wheeldst", "Wheel Dest", { "VIBRATO", "CUTOFF", "SYNC", "FM" }, 0);
    choice ("pressdst", "Aftertouch Dest", { "VIBRATO", "CUTOFF", "SYNC", "FM" }, 1);
    choice ("trill", "Trill", { "OFF", "1/4", "1/8", "1/16", "1/8T", "1/16T" }, 0);
    intParam ("trillst", "Trill Interval", -12, 12, 5);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Key Link", false));

    // OSC 2 (couche), CHORD, filtre, ENV > PITCH, LFO relancé, delay, reverb
    auto offOr = [] (std::function<String (float, int)> f) { return [f] (float v, int i) { return v < 0.005f ? String ("OFF") : f (v, i); }; };
    number ("osc2lvl", "Osc2 Level", 0.0f, 1.0f, 0.0f, -1.0f, offOr (pctText));
    choice ("osc2wave", "Osc2 Wave", { "SAW", "HOOVER", "PULSE", "SQUARE" }, 0);
    intParam ("osc2oct", "Osc2 Octave", -2, 2, -1);
    intParam ("osc2semi", "Osc2 Semitones", -12, 12, 0);
    number ("osc2fine", "Osc2 Fine", -50.0f, 50.0f, 0.0f, -100.0f, [] (float v, int) {
        const int c = roundToInt (v); return (c > 0 ? "+" : "") + String (c) + " ct"; });
    choice ("chord", "Chord", { "OFF", "OCT", "-OCT", "5TH", "5TH+OCT", "MIN", "MAJ", "MIN7", "SUS4", "MIN+OCT" }, 0);
    number ("fdrive", "Filter Drive", 0.0f, 1.0f, 0.0f, -1.0f, offOr (pctText));
    number ("velcut", "Velocity > Cutoff", 0.0f, 1.0f, 0.0f, -1.0f, offOr (pctText));
    number ("penv", "Env > Pitch", -24.0f, 24.0f, 0.0f, -100.0f, [] (float v, int) { return std::abs (v) < 0.05f ? String ("OFF") : stText (v, 0); });
    choice ("lfotrig", "LFO Trigger", { "FREE", "KEY" }, 0);
    choice ("dlytime", "Delay Time", { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, 3);
    number ("dlyfb", "Delay Feedback", 0.0f, 0.9f, 0.35f, -1.0f, pctText);
    number ("dlymix", "Delay Mix", 0.0f, 1.0f, 0.0f, -1.0f, offOr (pctText));
    number ("revsize", "Reverb Size", 0.0f, 1.0f, 0.6f, -1.0f, pctText);
    number ("revmix", "Reverb Mix", 0.0f, 1.0f, 0.0f, -1.0f, offOr (pctText));
    return layout;
}

HooverAudioProcessor::HooverAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool HooverAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void HooverAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = juce::jmax (32, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing ((size_t) maxBlock);
    engine.prepare (sr * 2.0);
    distortion.prepare (sr * 2.0);
    chorus.prepare (sr);
    delay.prepare (sr, 4.0);
    delay.setDamping (5000.0f);
    reverb.setSampleRate (sr);
    reverb.reset();
    fxL.assign ((size_t) maxBlock, 0.0f);
    fxR.assign ((size_t) maxBlock, 0.0f);
    limiter.prepare (sr, 0.97f, 120.0f);
    toneL.reset();
    toneR.reset();
    lastTone = -1.0f;
    outGain.reset (sr, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()
                                                                      + apvts.getRawParameterValue ("level")->load()));
}

void HooverAudioProcessor::readParams (hoover::Params& p, int& distType, float& drive, float& dmix, float& tone, float& chorusAmt, float& outDb)
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    p.voiceMode = (int) get ("mode");
    p.glideMs = get ("glide");
    p.bendRange = get ("bend");
    p.shape = get ("shape");
    p.pw = get ("pw");
    p.pwm = get ("pwm");
    p.unison = (int) get ("unison");
    p.detune = get ("detune");
    p.width = get ("width");
    p.sub = get ("sub");
    p.subOct = (int) get ("suboct") + 1;
    p.fm = get ("fm");
    p.ratio = ratioValues[juce::jlimit (0, 7, (int) get ("ratio"))];
    p.sync = get ("sync");
    p.noise = get ("noise");
    p.pStart = get ("pstart");
    p.pTimeMs = get ("ptime");
    p.fall = get ("fall");
    p.lfoWave = (int) get ("lfowave");
    p.lfoPitch = get ("lfopitch");
    p.lfoCut = get ("lfocut");
    p.lfoPw = get ("lfopw");
    p.lfoSync = get ("lfosyn");
    p.lfoFadeMs = get ("lfofade");
    p.fType = (int) get ("ftype");
    p.cutoff = get ("cutoff");
    p.reso = get ("reso");
    p.keytrack = get ("keytrack");
    p.envAmt = get ("envamt");
    p.syncEnv = get ("syncenv");
    p.fmEnv = get ("fmenv");
    p.mA = get ("mattack") * 0.001f;
    p.mD = get ("mdecay") * 0.001f;
    p.mS = get ("msustain");
    p.mR = get ("mrelease") * 0.001f;
    p.aA = get ("attack") * 0.001f;
    p.aD = get ("decay") * 0.001f;
    p.aS = get ("sustain");
    p.aR = get ("release") * 0.001f;
    p.velSens = get ("velsens");
    p.lfoFm = get ("lfofm");
    p.pwEnv = get ("pwenv");
    p.lfo2Wave = (int) get ("lfo2wave");
    p.lfo2Dest = (int) get ("lfo2dst");
    p.lfo2Amt = get ("lfo2amt");
    p.lfo2Hz = get ("lfo2hz");
    p.wheelDest = (int) get ("wheeldst");
    p.pressDest = (int) get ("pressdst");
    p.osc2Level = get ("osc2lvl");
    p.osc2Wave = (int) get ("osc2wave");
    p.osc2Semis = 12.0f * get ("osc2oct") + get ("osc2semi") + get ("osc2fine") * 0.01f;
    p.chord = (int) get ("chord");
    p.filterDrive = get ("fdrive");
    p.velCut = get ("velcut");
    p.pitchEnv = get ("penv");
    p.lfoKeyTrig = (int) get ("lfotrig") == 1 && (int) get ("lforate") == 0; // calé sur le tempo : la phase suit la mesure
    distType = (int) get ("dtype");
    drive = get ("drive");
    dmix = get ("dmix");
    tone = get ("dtone");
    chorusAmt = get ("chorus");
    outDb = get ("output");
}

void HooverAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        // KEY LINK : les notes jouées sont ramenées dans la gamme d'Anthem (plus de fausse note en live)
        const int played = m.getNoteNumber();
        const int note = juce::jlimit (0, 127, linkKey.valid ? ravie::keylink::snapToScale (played, linkKey) : played);
        playedToSounding[(size_t) played] = note;
        engine.noteOn (note, m.getFloatVelocity());
    }
    else if (m.isNoteOff())
    {
        const int played = m.getNoteNumber();
        engine.noteOff (playedToSounding[(size_t) played] >= 0 ? playedToSounding[(size_t) played] : played);
        playedToSounding[(size_t) played] = -1;
    }
    else if (m.isChannelPressure())
        engine.channelPressure ((float) m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch())
        engine.channelPressure ((float) m.getAfterTouchValue() / 127.0f);
    else if (m.isPitchWheel())
        engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isControllerOfType (1))
        engine.modulationWheel ((float) m.getControllerValue() / 127.0f);
    else if (m.isAllNotesOff())
        engine.allNotesOff();
    else if (m.isAllSoundOff())
        engine.killAll();
}

void HooverAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, n, true);

    hoover::Params p;
    int distType = 0;
    float drive = 0.0f, dmix = 1.0f, tone = 16000.0f, chorusAmt = 0.0f, outDb = -6.0f;
    readParams (p, distType, drive, dmix, tone, chorusAmt, outDb);

    // LFO calé sur le tempo : vitesse dérivée du BPM, phase recalée sur la position de lecture
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const int lfoRate = (int) apvts.getRawParameterValue ("lforate")->load();
    if (lfoRate > 0)
    {
        const double cpq = lfoCyclesPerQuarter[juce::jlimit (1, 8, lfoRate)];
        p.lfoHz = (float) (host.bpm / 60.0 * cpq);
        if (host.playing)
            engine.setLfoPhase ((float) (host.ppq * cpq - std::floor (host.ppq * cpq)));
    }
    else
        p.lfoHz = apvts.getRawParameterValue ("lfohz")->load();
    const int lfo2Rate = (int) apvts.getRawParameterValue ("lfo2rate")->load();
    if (lfo2Rate > 0)
    {
        const double cpq = lfoCyclesPerQuarter[juce::jlimit (1, 8, lfo2Rate)];
        p.lfo2Hz = (float) (host.bpm / 60.0 * cpq);
        if (host.playing)
            engine.setLfo2Phase ((float) (host.ppq * cpq - std::floor (host.ppq * cpq)));
    }

    linkKey = apvts.getRawParameterValue ("link")->load() > 0.5f ? ravie::keylink::current() : ravie::keylink::Key {};

    // TRILL : la hauteur alterne entre la note et la note + intervalle, calé sur le tempo (alarmes gabber, sirènes)
    static constexpr double trillStepsPerQuarter[] = { 0.0, 1.0, 2.0, 4.0, 3.0, 6.0 };
    const int trillRate = juce::jlimit (0, 5, (int) apvts.getRawParameterValue ("trill")->load());
    const float trillSemis = apvts.getRawParameterValue ("trillst")->load();
    const double trillSpq = trillStepsPerQuarter[trillRate];
    double trillPos = host.ppq * trillSpq;
    const double trillInc = trillSpq * host.bpm / 60.0 / sampleRate;
    if (! host.playing && trillRate > 0)
    {
        trillPos = trillFreePos; // à l'arrêt : le trill tourne quand même, au tempo du projet
        trillFreePos += trillInc * n;
    }

    engine.setParams (p);
    distortion.set (distType, drive, dmix);
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outDb + apvts.getRawParameterValue ("level")->load()));
    if (std::abs (tone - lastTone) > 1.0f)
    {
        lastTone = tone;
        toneL.setLowpass (sampleRate, tone, 0.707);
        toneR.setLowpass (sampleRate, tone, 0.707);
    }

    auto midiIt = midi.cbegin();
    juce::dsp::AudioBlock<float> whole (buffer);
    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        auto block = whole.getSubBlock ((size_t) start, (size_t) len);
        auto up = oversampling->processSamplesUp (block);
        float* ul = up.getChannelPointer (0);
        float* ur = up.getChannelPointer (1);
        for (int j = 0; j < len * 2; ++j)
        {
            const int at = start + j / 2;
            if (trillRate > 0)
                engine.setTrill (((long long) std::floor (trillPos + trillInc * at) & 1) ? trillSemis : 0.0f);
            else
                engine.setTrill (0.0f);
            while (midiIt != midi.cend() && (*midiIt).samplePosition <= at)
            {
                handleMidi ((*midiIt).getMessage());
                ++midiIt;
            }
            float l, r;
            engine.render (l, r);
            distortion.process (l, r);
            ul[j] = l;
            ur[j] = r;
        }
        oversampling->processSamplesDown (block);
    }
    for (; midiIt != midi.cend(); ++midiIt)
        handleMidi ((*midiIt).getMessage());

    // Tonalité de la distorsion, chorus, volume, limiteur de sécurité, oscilloscope
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    const bool useTone = drive > 0.005f;
    const float dlyMix = apvts.getRawParameterValue ("dlymix")->load();
    const float revMix = apvts.getRawParameterValue ("revmix")->load();
    if (dlyMix > 0.001f)
    {
        const int t = juce::jlimit (0, 6, (int) apvts.getRawParameterValue ("dlytime")->load());
        delay.setDelaySamples ((float) (delayQuarters[t] * 60.0 / juce::jmax (30.0, host.bpm) * sampleRate));
        delay.setFeedback (apvts.getRawParameterValue ("dlyfb")->load());
    }
    else if (delayWasOn)
        delay.reset();
    delayWasOn = dlyMix > 0.001f;
    if (revMix > 0.001f)
    {
        juce::Reverb::Parameters rp;
        const float size = apvts.getRawParameterValue ("revsize")->load();
        rp.roomSize = 0.45f + 0.53f * size;
        rp.damping = 0.55f - 0.3f * size;
        rp.wetLevel = 1.0f;
        rp.dryLevel = 0.0f;
        rp.width = 1.0f;
        reverb.setParameters (rp);
    }
    else if (reverbWasOn)
        reverb.reset();
    reverbWasOn = revMix > 0.001f;

    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        for (int i = start; i < start + len; ++i)
        {
            float l = left[i], r = right[i];
            if (useTone)
            {
                l = toneL.process (l);
                r = toneR.process (r);
            }
            chorus.process (l, r, chorusAmt);
            if (delayWasOn) // delay ping-pong en envoi : le son sec reste entier
            {
                float dl, dr;
                delay.process (l, r, dl, dr);
                l += dl * dlyMix * 0.8f;
                r += dr * dlyMix * 0.8f;
            }
            left[i] = l;
            right[i] = r;
        }
        if (reverbWasOn) // réverbération en envoi
        {
            std::copy (left + start, left + start + len, fxL.begin());
            std::copy (right + start, right + start + len, fxR.begin());
            reverb.processStereo (fxL.data(), fxR.data(), len);
            const float wet = revMix * revMix * 0.9f;
            for (int i = 0; i < len; ++i)
            {
                left[start + i] += fxL[(size_t) i] * wet;
                right[start + i] += fxR[(size_t) i] * wet;
            }
        }
    }

    float peak = 0.0f;
    int w = scopeWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        float l = left[i], r = right[i];
        const float g = outGain.getNextValue();
        l *= g;
        r *= g;
        limiter.process (l, r);
        left[i] = l;
        right[i] = r;
        peak = juce::jmax (peak, std::abs (l), std::abs (r));
        if (++scopeDecimate >= 2)
        {
            scopeDecimate = 0;
            scope[(size_t) w] = 0.5f * (l + r);
            w = (w + 1) % scopeSize;
        }
    }
    scopeWrite.store (w, std::memory_order_relaxed);
    voicesActive.store (engine.activeVoiceCount());
    lfoDisplay.store (engine.lfoValue());
    outputPeak.store (juce::jmax (peak, outputPeak.load() * 0.9f));
    midi.clear();
}

//==============================================================================
void HooverAudioProcessor::loadFactoryPreset (int index)
{
    const auto& presets = hoover::factoryPresets();
    if (index < 0 || index >= (int) presets.size())
        return;
    hoover::applyFactoryPreset (apvts, index);
    presetIndex.store (index);
    const juce::ScopedLock sl (nameLock);
    presetName = presets[(size_t) index].name;
}

void HooverAudioProcessor::diceStyle (int style)
{
    const auto name = hoover::randomizeStyle (apvts, style, diceRng);
    presetIndex.store (-1);
    const juce::ScopedLock sl (nameLock);
    presetName = name;
}

void HooverAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", getPresetName(), nullptr);
    state.setProperty ("presetIndex", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void HooverAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    {
        const juce::ScopedLock sl (nameLock);
        presetName = state.getProperty ("presetName", "INIT").toString();
    }
    presetIndex.store ((int) state.getProperty ("presetIndex", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* HooverAudioProcessor::createEditor() { return new ravie::ui::EditorShell<HooverAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HooverAudioProcessor(); }
