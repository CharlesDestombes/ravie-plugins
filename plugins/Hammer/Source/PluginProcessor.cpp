#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include "Presets.h"

namespace
{
// Ordre des pointeurs dans raw[]
enum ParamIndex
{
    pTune, pKeyTrack, pPitchStart, pPitchTime, pPitchCurve, pTailDrop,
    pAttack, pHold, pTail, pTailShape, pWave, pVelSens,
    pClick, pClickTone,
    pDrive, pBite, pBiteFreq, pType, pAmount, pTone, pCrush,
    pOutput, pClip, pFocus, pSmash, pSub, numParams
};

const char* paramIds[] = { "tune", "keytrack", "pstart", "ptime", "pcurve", "tdrop",
                           "attack", "hold", "tail", "tshape", "wave", "velsens",
                           "click", "ctone",
                           "drive", "bite", "bfreq", "dtype", "amount", "tone", "crush",
                           "output", "clip", "focus", "smash", "sub" };
static_assert (sizeof (paramIds) / sizeof (paramIds[0]) == numParams);
} // namespace

const juce::StringArray HammerAudioProcessor::typeChoices { "TUBE", "HARD", "FOLD", "RECT" };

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
    floatParam ("tail", "Tail", skewed (20.0f, 2500.0f, 400.0f), 450.0f, ms);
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

    return layout;
}

//==============================================================================
HammerAudioProcessor::HammerAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (int i = 0; i < numParams; ++i)
        raw[i] = apvts.getRawParameterValue (paramIds[i]);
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
    p.type = (hammer::DistType) juce::jlimit (0, 3, (int) raw[pType]->load());
    p.amount = raw[pAmount]->load();
    p.toneHz = raw[pTone]->load();
    p.crush = raw[pCrush]->load();
    p.outputDb = raw[pOutput]->load();
    p.clip = raw[pClip]->load() > 0.5f;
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

    engine.setParams (readParams());
    float* out = buffer.getWritePointer (0);

    if (pendingHits.exchange (0, std::memory_order_relaxed) > 0)
    {
        engine.trigger (lastNote.load(), 1.0f);
        triggerCount.fetch_add (1, std::memory_order_relaxed);
    }

    // Rendu découpé aux positions exactes des notes MIDI
    int pos = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isNoteOn())
            continue;
        const int at = juce::jlimit (pos, numSamples, meta.samplePosition);
        render (out, pos, at);
        pos = at;
        engine.trigger (msg.getNoteNumber(), msg.getFloatVelocity());
        lastNote.store (msg.getNoteNumber(), std::memory_order_relaxed);
        triggerCount.fetch_add (1, std::memory_order_relaxed);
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
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* HammerAudioProcessor::createEditor()
{
    return new ravie::ui::EditorShell<HammerAudioProcessorEditor> (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HammerAudioProcessor();
}
