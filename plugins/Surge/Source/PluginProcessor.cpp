#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/KeyLink.h>
#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>

namespace
{
const juce::StringArray lengthChoices { "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS" };
const int lengthValues[] = { 1, 2, 4, 8, 16 };
const juce::StringArray phraseChoices { "8 BARS", "16 BARS", "32 BARS" };
const int phraseValues[] = { 8, 16, 32 };
const juce::StringArray keyChoices { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
} // namespace

int SurgeAudioProcessor::lengthBars (int index) noexcept { return lengthValues[juce::jlimit (0, 4, index)]; }
int SurgeAudioProcessor::phraseBars (int index) noexcept { return phraseValues[juce::jlimit (0, 2, index)]; }

juce::AudioProcessorValueTreeState::ParameterLayout SurgeAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto hz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    auto skewed = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r { lo, hi };
        r.setSkewForCentre (centre);
        return r;
    };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "trigger", 1 }, "Trigger", StringArray { "MIDI", "AUTO" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length", lengthChoices, 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "phrase", 1 }, "Phrase", phraseChoices, 1));
    floatParam ("curve", "Curve", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("nlevel", "Noise Level", { 0.0f, 1.0f }, 0.7f, percent);
    floatParam ("nfrom", "Noise From", skewed (50.0f, 5000.0f, 500.0f), 300.0f, hz);
    floatParam ("nto", "Noise To", skewed (1000.0f, 20000.0f, 6000.0f), 14000.0f, hz);
    floatParam ("nreso", "Noise Resonance", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("tlevel", "Tone Level", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("trange", "Tone Rise", { 0.0f, 48.0f }, 24.0f, [] (float v) { return "+" + String (roundToInt (v)) + " st"; });
    floatParam ("tdetune", "Detune", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("rlevel", "Snare Roll", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("accel", "Accelerate", { 0.0f, 1.0f }, 0.3f, percent);
    floatParam ("width", "Width", { 0.0f, 1.0f }, 0.8f, percent);
    floatParam ("ilevel", "Impact Level", { 0.0f, 1.0f }, 0.6f, percent);
    floatParam ("idecay", "Impact Decay", skewed (0.2f, 4.0f, 1.2f), 1.5f, [] (float v) { return String (v, 2) + " s"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keyChoices, 9));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Key Link", false));
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& SurgeAudioProcessor::factoryPresets()
{
    // length : 0 1 BAR, 1 2, 2 4, 3 8, 4 16    phrase : 0 8, 1 16, 2 32
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "EPIC 8 BARS", { { "length", 3 }, { "trange", 36 }, { "rlevel", 0.6f }, { "curve", 0.65f }, { "ilevel", 0.8f }, { "idecay", 2.5f } } },
        { "SNARE BUILD", { { "nlevel", 0.35f }, { "tlevel", 0.15f }, { "rlevel", 1.0f }, { "accel", 0.0f }, { "curve", 0.3f } } },
        { "WHITE NOISE SWEEP", { { "tlevel", 0.0f }, { "rlevel", 0.0f }, { "accel", 0.0f }, { "nreso", 0.6f }, { "nfrom", 150 }, { "nto", 18000 } } },
        { "GABBER ALARM", { { "length", 1 }, { "tlevel", 0.8f }, { "trange", 12 }, { "tdetune", 0.8f }, { "accel", 1.0f }, { "rlevel", 0.7f }, { "nlevel", 0.4f } } },
        { "SHORT FILL", { { "length", 0 }, { "phrase", 0 }, { "rlevel", 0.8f }, { "trange", 12 }, { "ilevel", 0.4f }, { "idecay", 0.8f } } },
        { "HARDCORE 16", { { "length", 4 }, { "phrase", 2 }, { "trange", 48 }, { "curve", 0.8f }, { "rlevel", 0.5f }, { "accel", 0.5f }, { "ilevel", 1.0f },
                           { "idecay", 3.0f } } },
        { "TRANCE UPLIFTER", { { "length", 3 }, { "nlevel", 0.5f }, { "tlevel", 0.7f }, { "trange", 24 }, { "tdetune", 0.7f }, { "rlevel", 0.3f }, { "accel", 0.15f },
                               { "width", 1.0f } } },
        { "IMPACT ONLY", { { "nlevel", 0.0f }, { "tlevel", 0.0f }, { "rlevel", 0.0f }, { "ilevel", 1.0f }, { "idecay", 2.0f } } },
    };
    return presets;
}

const juce::String SurgeAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void SurgeAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPreset (apvts, p[(size_t) index]);
    presetIndex.store (index);
}

SurgeAudioProcessor::SurgeAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool SurgeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SurgeAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    engine.prepare (sr);
    midiNote = -1;
    midiElapsed = 0.0;
    lastInPhrase = -1.0;
    autoRising = false;
    limiter.prepare (sr, 0.97f, 150.0f);
    outSmooth.reset (sr, 0.02);
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

int SurgeAudioProcessor::autoBaseNote() const
{
    if (apvts.getRawParameterValue ("link")->load() > 0.5f)
    {
        const auto k = ravie::keylink::current();
        if (k.valid)
            return 48 + k.root;
    }
    return 48 + (int) apvts.getRawParameterValue ("key")->load();
}

void SurgeAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        midiNote = m.getNoteNumber();
        midiElapsed = 0.0;
        engine.startRise (midiNote);
        baseNote.store (midiNote);
    }
    else if (m.isNoteOff() && m.getNoteNumber() == midiNote)
    {
        engine.stopRise (false);
        midiNote = -1;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        engine.stopRise (false);
        midiNote = -1;
    }
}

void SurgeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || numCh == 0)
        return;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    surge::Settings s;
    s.curve = get ("curve");
    s.noiseLevel = get ("nlevel");
    s.noiseFrom = get ("nfrom");
    s.noiseTo = get ("nto");
    s.noiseReso = get ("nreso");
    s.toneLevel = get ("tlevel");
    s.toneRange = get ("trange");
    s.detune = get ("tdetune");
    s.rollLevel = get ("rlevel");
    s.accel = get ("accel");
    s.width = get ("width");
    s.impactLevel = get ("ilevel");
    s.impactDecay = get ("idecay");
    engine.setSettings (s);

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const bool autoMode = get ("trigger") > 0.5f;
    const int phrase = phraseBars ((int) get ("phrase"));
    const int length = juce::jmin (phrase, lengthBars ((int) get ("length")));
    const double beatsPerSample = host.bpm / 60.0 / sampleRate;
    const double riseStart = (double) (phrase - length);
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));

    if (! (autoMode && host.playing))
    {
        if (autoRising)
        {
            engine.stopRise (false);
            autoRising = false;
        }
        lastInPhrase = -1.0;
    }

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);
    auto midiIt = midi.cbegin();
    float shownProgress = -1.0f, shownPhrase = -1.0f;
    for (int i = 0; i < n; ++i)
    {
        for (; midiIt != midi.cend() && (*midiIt).samplePosition <= i; ++midiIt)
            handleMidi ((*midiIt).getMessage());

        float p = 0.0f;
        double beats = 0.0;
        shownProgress = -1.0f;
        if (midiNote >= 0)
        {
            // Montée lancée au clavier : LENGTH mesures à partir de la note
            midiElapsed += beatsPerSample;
            beats = midiElapsed;
            p = (float) (midiElapsed / (length * 4.0));
            if (p >= 1.0f)
            {
                engine.stopRise (true);
                impacts.fetch_add (1, std::memory_order_relaxed);
                midiNote = -1;
                p = 1.0f;
            }
            shownProgress = p;
        }
        else if (autoMode && host.playing)
        {
            // Montée automatique : les LENGTH dernières mesures de chaque phrase
            const double bars = (host.ppq + i * beatsPerSample) / 4.0;
            double inPhrase = std::fmod (bars, (double) phrase);
            if (inPhrase < 0.0)
                inPhrase += phrase;
            shownPhrase = (float) inPhrase;
            if (inPhrase >= riseStart)
            {
                if (! autoRising)
                {
                    engine.startRise (autoBaseNote());
                    baseNote.store (autoBaseNote());
                    autoRising = true;
                }
                p = (float) ((inPhrase - riseStart) / length);
                beats = (inPhrase - riseStart) * 4.0;
                shownProgress = p;
            }
            else if (autoRising)
            {
                // Retour au début de la phrase : le drop. (Un saut de boucle ailleurs coupe sans impact.)
                const bool drop = lastInPhrase > phrase - 0.25 && inPhrase < 0.25;
                engine.stopRise (drop);
                if (drop)
                    impacts.fetch_add (1, std::memory_order_relaxed);
                autoRising = false;
            }
            lastInPhrase = inPhrase;
        }

        if (shownProgress >= 0.0f)
        {
            heldP = p;
            heldBeats = beats;
        }
        float l = 0.0f, r = 0.0f;
        engine.render (juce::jlimit (0.0f, 1.0f, heldP), heldBeats, l, r); // en fondu de sortie : reste où il en était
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
    progress.store (shownProgress, std::memory_order_relaxed);
    phrasePosition.store (shownPhrase, std::memory_order_relaxed);
}

void SurgeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SurgeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* SurgeAudioProcessor::createEditor() { return new ravie::ui::EditorShell<SurgeAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SurgeAudioProcessor(); }
