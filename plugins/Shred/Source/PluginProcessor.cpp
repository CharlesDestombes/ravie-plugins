#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

#include <ravie/ui/Controls.h>

namespace
{
const juce::StringArray rateChoices { "1/4", "1/8", "1/16", "1/32" };
const double rateSteps[] = { 1.0, 2.0, 4.0, 8.0 };                       // pas par noire
const juce::StringArray burstChoices { "1/16", "1/32", "1/64", "1/16T", "1/32T" };
const double burstPerQuarter[] = { 4.0, 8.0, 16.0, 6.0, 12.0 };          // répétitions par noire
const juce::StringArray chainChoices { "OFF", "2 PATTERNS", "4 PATTERNS" };
const int chainLengths[] = { 1, 2, 4 };
const juce::StringArray gestureChoices { "1/2 BAR", "1 BAR", "2 BARS", "4 BARS" };
const double gestureBars[] = { 0.5, 1.0, 2.0, 4.0 };

// Réglages d'usine : le son et un motif écrit dans le pattern choisi (C = chop, R = roll, S = tape stop)
const char* const soundIds[] = { "sens", "rate", "burst", "gate", "ramp", "decay", "reverse", "chance", "lock", "mix", "glen", "gpitch" };
struct ShredPreset
{
    ravie::ui::FactoryPreset sound;
    const char* line; // nullptr = ne touche pas au pattern
};
// rate : 0 1/4, 1 1/8, 2 1/16, 3 1/32    burst : 0 1/16, 1 1/32, 2 1/64, 3 1/16T, 4 1/32T    glen : 0 1/2, 1 1, 2 2, 3 4 mesures
const std::vector<ShredPreset>& shredPresets()
{
    static const std::vector<ShredPreset> list {
        { { "INIT (SOUND ONLY)", {} }, nullptr },
        { { "VOCAL CHOPS 16TH", { { "rate", 2 }, { "gate", 0.7f }, { "reverse", 0.1f }, { "decay", 0.05f } } }, "C.C.C...C.CC..C." },
        { { "TRANCE STUTTER", { { "rate", 2 }, { "burst", 1 }, { "ramp", 7.0f }, { "decay", 0.05f }, { "reverse", 0.0f } } }, "....C.......RRRR" },
        { { "HARDCORE ROLLS", { { "rate", 3 }, { "burst", 2 }, { "gate", 0.6f }, { "ramp", 12.0f }, { "decay", 0.0f }, { "chance", 0.9f } } },
          "C...R...C.R.RRRR" },
        { { "TAPE STOP ENDINGS", { { "rate", 1 }, { "gate", 0.9f }, { "reverse", 0.0f } } }, "...C...S...C.R.S" },
        { { "REVERSE GHOSTS", { { "rate", 2 }, { "reverse", 0.8f }, { "gate", 0.5f }, { "mix", 0.7f }, { "decay", 0.25f } } }, "..C...C...C...C." },
        { { "GLITCH RANDOM 60%", { { "rate", 3 }, { "burst", 4 }, { "chance", 0.6f }, { "reverse", 0.3f }, { "ramp", -5.0f } } }, "CRCRCRCRCRCRCRCR" },
        { { "LOCKED SYLLABLE", { { "rate", 2 }, { "lock", 1 }, { "burst", 3 }, { "gate", 0.75f } } }, "C.C.R.C.C.C.R.RR" },
        { { "GESTURE 2 BARS +24", { { "glen", 2 }, { "gpitch", 24.0f }, { "gate", 0.8f } } }, nullptr },
    };
    return list;
}
} // namespace

const std::vector<ravie::ui::FactoryPreset>& ShredAudioProcessor::factoryPresets()
{
    static const std::vector<ravie::ui::FactoryPreset> names = []
    {
        std::vector<ravie::ui::FactoryPreset> v;
        for (const auto& p : shredPresets())
            v.push_back (p.sound);
        return v;
    }();
    return names;
}

void ShredAudioProcessor::loadFactoryPreset (int index)
{
    const auto& list = shredPresets();
    if (index < 0 || index >= (int) list.size())
        return;
    const auto& preset = list[(size_t) index];
    for (const char* id : soundIds)
        if (auto* param = apvts.getParameter (id))
        {
            float normalised = param->getDefaultValue();
            for (const auto& [pid, v] : preset.sound.values)
                if (juce::String (pid) == id)
                    normalised = param->convertTo0to1 (v);
            param->beginChangeGesture();
            param->setValueNotifyingHost (normalised);
            param->endChangeGesture();
        }
    if (preset.line != nullptr)
    {
        auto& p = banks[(size_t) juce::jlimit (0, shred::numBanks - 1, (int) apvts.getRawParameterValue ("bank")->load())];
        for (int i = 0; i < shred::maxSteps; ++i)
        {
            const char c = preset.line[i];
            p.set (i, c == 'C' ? shred::stepChop : (c == 'R' ? shred::stepRoll : (c == 'S' ? shred::stepStop : shred::stepOff)));
        }
    }
    presetIndex.store (index);
}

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
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "bank", 1 }, "Pattern", StringArray { "A", "B", "C", "D" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "chain", 1 }, "Chain", chainChoices, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "keys", 1 }, "Keyboard Mode", StringArray { "EFFECTS", "PITCH" }, 0));
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });
    // GESTE (notes F / F# ou boutons) : durée et montée de hauteur
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "glen", 1 }, "Gesture Length", gestureChoices, 1));
    floatParam ("gpitch", "Gesture Pitch", { 0.0f, 24.0f }, 12.0f, [] (float v) { return "+-" + String (roundToInt (v)) + " st"; });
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
    outSmooth.reset (sr, 0.03);
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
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

    // Enchaînement : CHAIN 2 / 4 fait défiler les patterns à partir de celui choisi, un tour chacun
    const int base = juce::jlimit (0, shred::numBanks - 1, (int) apvts.getRawParameterValue ("bank")->load());
    const int chainLen = chainLengths[juce::jlimit (0, 2, (int) apvts.getRawParameterValue ("chain")->load())];
    const long long cycle = (step - index) / length;
    const int bank = (base + (int) (((cycle % chainLen) + chainLen) % chainLen)) % shred::numBanks;
    playingBank.store (bank, std::memory_order_relaxed);
    if (index == 0)
        engine.forgetLock(); // en mode LOCK, une nouvelle tranche est capturée à chaque tour

    const int mode = banks[(size_t) bank].get (index);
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
    // Mode PITCH : chaque note rejoue la dernière syllabe transposée (C3 = hauteur d'origine).
    // Les notes jouées legato gardent la même syllabe, pour chanter une mélodie avec.
    if (apvts.getRawParameterValue ("keys")->load() > 0.5f)
    {
        if (m.isNoteOn())
        {
            auto s = pending;
            s.mode = shred::stepChop;
            s.stepSamples = midiEventSamples;
            s.gate = 1.0f;
            s.rampSt = 0.0f;
            s.pitchSt = (float) juce::jlimit (-36, 36, m.getNoteNumber() - 60);
            s.reverse = false;
            s.lock = heldNotes > 0;
            engine.startEvent (s);
            midiNote = m.getNoteNumber();
            midiGain = (float) m.getVelocity() / 127.0f;
            ++heldNotes;
            visEventCount.fetch_add (1, std::memory_order_relaxed);
        }
        else if (m.isNoteOff())
        {
            heldNotes = juce::jmax (0, heldNotes - 1);
            if (m.getNoteNumber() == midiNote || heldNotes == 0)
            {
                engine.releaseEvent();
                midiNote = -1;
                heldNotes = 0;
            }
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            engine.releaseEvent();
            midiNote = -1;
            heldNotes = 0;
        }
        return;
    }

    if (m.isNoteOn())
    {
        const int pc = m.getNoteNumber() % 12;
        if (pc == 5 || pc == 6) // F = GESTE UP, F# = GESTE DOWN
        {
            startGesture (pc == 5);
            midiNote = m.getNoteNumber();
            midiGain = (float) m.getVelocity() / 127.0f;
            return;
        }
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

void ShredAudioProcessor::startGesture (bool up)
{
    auto s = pending;
    s.mode = up ? shred::gestureUp : shred::gestureDown;
    s.stepSamples = gestureSamples;
    s.burstSamples = samplesPerQuarterNow * 0.5;
    s.rampSt = apvts.getRawParameterValue ("gpitch")->load();
    s.pitchSt = 0.0f;
    s.reverse = false;
    s.lock = false;
    engine.startEvent (s);
    visEventCount.fetch_add (1, std::memory_order_relaxed);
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
    samplesPerQuarterNow = samplesPerQuarter;
    gestureSamples = samplesPerQuarter * 4.0 * gestureBars[juce::jlimit (0, 3, (int) get ("glen"))];
    // Boutons GESTURE de l'interface (appui = départ, relâché = coupure)
    if (const int g = gestureRequest.exchange (0); g != 0)
    {
        startGesture (g == 1);
        midiNote = 1000; // comme une note tenue : le séquenceur attend
        midiGain = 1.0f;
    }
    if (gestureRelease.exchange (false) && midiNote == 1000)
    {
        engine.releaseEvent();
        midiNote = -1;
    }
    auto midiIt = midi.cbegin();

    if (! host.playing && wasPlaying)
    {
        currentStep = LLONG_MIN;
        playingStep.store (-1);
    }
    wasPlaying = host.playing;
    if (! host.playing)
        playingBank.store (juce::jlimit (0, shred::numBanks - 1, (int) get ("bank")), std::memory_order_relaxed);

    const float mix = get ("mix");
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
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

        const float outGain = outSmooth.getNextValue();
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
    for (int b = 0; b < shred::numBanks; ++b)
    {
        juce::String steps;
        for (int i = 0; i < shred::maxSteps; ++i)
            steps << banks[(size_t) b].get (i);
        state.setProperty (b == 0 ? juce::Identifier ("pattern") : juce::Identifier ("pattern" + juce::String (b + 1)), steps, nullptr);
    }
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ShredAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    state.removeProperty ("preset", nullptr);
    for (int b = 0; b < shred::numBanks; ++b)
    {
        const juce::Identifier id (b == 0 ? juce::String ("pattern") : "pattern" + juce::String (b + 1));
        if (b > 0 && ! state.hasProperty (id))
        {
            banks[(size_t) b].loadDefault();
            continue;
        }
        const auto steps = state.getProperty (id).toString();
        for (int i = 0; i < juce::jmin (shred::maxSteps, steps.length()); ++i)
            banks[(size_t) b].set (i, juce::jlimit (0, shred::numStepModes - 1, (int) steps[i] - (int) '0'));
    }
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* ShredAudioProcessor::createEditor() { return new ravie::ui::EditorShell<ShredAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShredAudioProcessor(); }
