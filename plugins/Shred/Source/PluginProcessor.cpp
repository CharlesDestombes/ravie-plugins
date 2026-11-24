#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>

#include <ravie/ui/Controls.h>

namespace
{
const juce::StringArray rateChoices { "1/4", "1/8", "1/16", "1/32" };
const double rateSteps[] = { 1.0, 2.0, 4.0, 8.0 };                       // pas par noire
const juce::StringArray burstChoices { "1/16", "1/32", "1/64", "1/16T", "1/32T" };
const double burstPerQuarter[] = { 4.0, 8.0, 16.0, 6.0, 12.0 };          // répétitions par noire
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ShredAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };

    floatParam ("sens", "Sensitivity", { 0.0f, 1.0f }, 0.6f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Step Rate", rateChoices, 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "burst", 1 }, "Burst Rate", burstChoices, 1));
    floatParam ("gate", "Gate", { 0.05f, 1.0f }, 0.85f, percent);
    floatParam ("ramp", "Pitch Ramp", { -24.0f, 24.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " st"; });
    floatParam ("decay", "Decay", { 0.0f, 0.6f }, 0.1f, percent);
    floatParam ("reverse", "Reverse", { 0.0f, 1.0f }, 0.15f, percent);
    floatParam ("chance", "Chance", { 0.0f, 1.0f }, 1.0f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lock", 1 }, "Lock Slice", false));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "length", 1 }, "Length", 1, shred::maxSteps, 16));
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });
    return layout;
}

ShredAudioProcessor::ShredAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (auto& b : bins) b.store (0.0f);
    for (auto& o : visOnsets) o.store (-1);
}

bool ShredAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void ShredAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    engine.prepare (sr);
    binSize = juce::jmax (1, (int) (sr * 8.0 / numBins));
    visBinSize.store (binSize);
    lastBin = -1;
    currentStep = LLONG_MIN;
    wetGain = 0.0f;
    fadeCoef = 1.0f - std::exp (-1.0f / (0.002f * (float) sr));
}

void ShredAudioProcessor::runSequencer (double stepPos, double stepSamples)
{
    const auto step = (long long) std::floor (stepPos);
    if (step == currentStep)
        return;
    currentStep = step;

    const int length = juce::jlimit (1, shred::maxSteps, getPatternLength());
    const int index = (int) (((step % length) + length) % length);
    playingStep.store (index, std::memory_order_relaxed);
    if (index == 0)
        engine.forgetLock(); // en mode LOCK, une nouvelle tranche est capturée à chaque tour

    const int mode = pattern.get (index);
    if (mode == shred::stepOff || ! rng.chance (apvts.getRawParameterValue ("chance")->load()))
        return;

    auto s = pending;
    s.mode = mode;
    s.stepSamples = stepSamples;
    s.reverse = rng.chance (apvts.getRawParameterValue ("reverse")->load());
    engine.startEvent (s);
    visEventCount.fetch_add (1, std::memory_order_relaxed);
}

void ShredAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    // Jeu au clavier, par note (toutes octaves) : C = CHOP, C# = ROLL, D = ROLL x2, D# = TAPE STOP, E = CHOP inversé.
    // La note tenue prolonge l'effet (jusqu'à une mesure), la relâcher le coupe.
    if (m.isNoteOn())
    {
        const int pc = m.getNoteNumber() % 12;
        if (pc > 4)
            return;
        auto s = pending;
        s.mode = pc == 0 || pc == 4 ? shred::stepChop : (pc == 3 ? shred::stepStop : shred::stepRoll);
        if (pc == 2)
            s.burstSamples *= 0.5;
        s.stepSamples = midiEventSamples;
        s.reverse = pc == 4;
        s.lock = false;
        engine.startEvent (s);
        midiNote = m.getNoteNumber();
        midiGain = (float) m.getVelocity() / 127.0f;
        visEventCount.fetch_add (1, std::memory_order_relaxed);
    }
    else if (m.isNoteOff() && m.getNoteNumber() == midiNote)
    {
        engine.releaseEvent();
        midiNote = -1;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        engine.releaseEvent();
        midiNote = -1;
    }
}

void ShredAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || numCh == 0)
        return;

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    engine.setSensitivity (get ("sens"));

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const double stepsPerQuarter = rateSteps[juce::jlimit (0, 3, (int) get ("rate"))];
    const double samplesPerQuarter = 60.0 / host.bpm * sampleRate;
    const double stepSamples = samplesPerQuarter / stepsPerQuarter;

    pending.burstSamples = samplesPerQuarter / burstPerQuarter[juce::jlimit (0, 4, (int) get ("burst"))];
    pending.gate = get ("gate");
    pending.rampSt = get ("ramp");
    pending.decay = get ("decay");
    pending.lock = get ("lock") > 0.5f;
    midiEventSamples = samplesPerQuarter * 4.0;
    auto midiIt = midi.cbegin();

    if (! host.playing && wasPlaying)
    {
        currentStep = LLONG_MIN;
        playingStep.store (-1);
    }
    wasPlaying = host.playing;

    const float mix = get ("mix");
    const float outGain = juce::Decibels::decibelsToGain (get ("output"));
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);

    for (int i = 0; i < n; ++i)
    {
        const float inL = left[i], inR = right[i];
        engine.push (inL, inR);
        for (; midiIt != midi.cend() && (*midiIt).samplePosition <= i; ++midiIt)
            handleMidi ((*midiIt).getMessage());

        // Forme d'onde pour l'affichage (crête par case de ~4 ms)
        const int64_t bin = engine.getTotal() / binSize;
        if (bin != lastBin)
        {
            if (lastBin >= 0)
                bins[(size_t) (lastBin % numBins)].store (binPeak, std::memory_order_relaxed);
            lastBin = bin;
            binPeak = 0.0f;
        }
        binPeak = juce::jmax (binPeak, std::abs (inL), std::abs (inR));

        if (host.playing && midiNote < 0) // une note MIDI tenue a la priorité sur le séquenceur
            runSequencer ((host.ppq + i * host.bpm / 60.0 / sampleRate) * stepsPerQuarter, stepSamples);

        float wL = 0.0f, wR = 0.0f;
        const bool active = engine.isEventActive();
        if (active)
            engine.renderEvent (wL, wR);
        wetGain += ((active ? mix * (midiNote >= 0 ? midiGain : 1.0f) : 0.0f) - wetGain) * fadeCoef;

        left[i] = (inL + (wL - inL) * wetGain) * outGain;
        if (numCh > 1)
            right[i] = (inR + (wR - inR) * wetGain) * outGain;
    }

    midi.clear();
    engine.copyOnsets (visOnsets);
    visTotal.store (engine.getTotal(), std::memory_order_relaxed);
    visSliceStart.store (engine.getSliceStart(), std::memory_order_relaxed);
    visSliceLen.store (engine.getSliceLen(), std::memory_order_relaxed);
}

void ShredAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::String steps;
    for (int i = 0; i < shred::maxSteps; ++i)
        steps << pattern.get (i);
    state.setProperty ("pattern", steps, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ShredAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    const auto steps = state.getProperty ("pattern").toString();
    for (int i = 0; i < juce::jmin (shred::maxSteps, steps.length()); ++i)
        pattern.set (i, juce::jlimit (0, shred::numStepModes - 1, (int) steps[i] - (int) '0'));
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* ShredAudioProcessor::createEditor() { return new ravie::ui::EditorShell<ShredAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShredAudioProcessor(); }
