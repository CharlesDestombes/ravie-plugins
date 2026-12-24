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
const juce::StringArray stepChoices { "OFF", "x1", "x2", "x4", "x8", "x16" };
const juce::StringArray everyChoices { "EVERY", "EVERY 2ND", "EVERY 4TH" };
const int everyValues[] = { 1, 2, 4 };
const juce::StringArray fallChoices { "1/2 BAR", "1 BAR", "2 BARS", "4 BARS" };
const double fallBeats[] = { 2.0, 4.0, 8.0, 16.0 };

/** Valeurs d'une grille de roulement pour un réglage d'usine (mode GRID inclus). */
std::vector<std::pair<const char*, float>> withGrid (std::vector<std::pair<const char*, float>> values, const std::array<int, 16>& grid)
{
    values.push_back ({ "rollmode", 1.0f });
    for (int i = 0; i < 16; ++i)
        values.push_back ({ SurgeAudioProcessor::stepParamId (i), (float) grid[(size_t) i] });
    return values;
}
} // namespace

const char* SurgeAudioProcessor::stepParamId (int step) noexcept
{
    static const char* ids[] = { "rstep1", "rstep2", "rstep3", "rstep4", "rstep5", "rstep6", "rstep7", "rstep8",
                                 "rstep9", "rstep10", "rstep11", "rstep12", "rstep13", "rstep14", "rstep15", "rstep16" };
    return ids[juce::jlimit (0, 15, step)];
}

const std::vector<SurgeAudioProcessor::RollPattern>& SurgeAudioProcessor::rollPatterns()
{
    static const std::vector<RollPattern> patterns {
        { "CRESCENDO (CLASSIC)", surge::defaultRollGrid() },
        { "ONE BIG ROLL ON STEP 16", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5 } },
        { "ROLLS ON STEPS 15 + 16", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 5 } },
        { "ROLLS ON STEPS 8 + 16", { 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 5 } },
        { "ONE HIT PER BAR + FILL", { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 3, 5 } },
        { "OFFBEAT STUTTER", { 0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 3, 0, 4, 0, 5 } },
        { "STEADY 16THS", { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3 } },
        { "STOP THEN ROLL", { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 3, 4, 5, 5 } },
        { "CLEAR", {} },
    };
    return patterns;
}

namespace
{
void setPlain (juce::RangedAudioParameter* p, float value)
{
    if (p == nullptr)
        return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (value));
    p->endChangeGesture();
}
} // namespace

void SurgeAudioProcessor::applyRollPattern (int index)
{
    const auto& list = rollPatterns();
    if (index < 0 || index >= (int) list.size())
        return;
    setPlain (apvts.getParameter ("rollmode"), 1.0f);
    for (int i = 0; i < surge::numRollSteps; ++i)
        setPlain (apvts.getParameter (stepParamId (i)), (float) list[(size_t) index].steps[(size_t) i]);
}

void SurgeAudioProcessor::setRollStep (int step, int state)
{
    if (apvts.getRawParameterValue ("rollmode")->load() < 0.5f)
        setPlain (apvts.getParameter ("rollmode"), 1.0f); // toucher la grille passe en mode GRID
    setPlain (apvts.getParameter (stepParamId (step)), (float) juce::jlimit (0, 5, state));
}

int SurgeAudioProcessor::getRollStep (int step) const
{
    return (int) apvts.getRawParameterValue (stepParamId (step))->load();
}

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

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "trigger", 1 }, "Trigger", StringArray { "MIDI NOTE", "AUTO" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Rise Length", lengthChoices, 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "phrase", 1 }, "Drop Every", phraseChoices, 1));
    floatParam ("curve", "Build Curve", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("nlevel", "Noise Level", { 0.0f, 1.0f }, 0.7f, percent);
    floatParam ("nfrom", "Noise From", skewed (50.0f, 5000.0f, 500.0f), 300.0f, hz);
    floatParam ("nto", "Noise To", skewed (1000.0f, 20000.0f, 6000.0f), 14000.0f, hz);
    floatParam ("nreso", "Noise Resonance", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("tlevel", "Tone Level", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("trange", "Tone Rise", { 0.0f, 48.0f }, 24.0f, [] (float v) { return "+" + String (roundToInt (v)) + " st"; });
    floatParam ("tdetune", "Detune", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("rlevel", "Roll Level", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("accel", "Tremolo", { 0.0f, 1.0f }, 0.3f, percent);
    floatParam ("width", "Width", { 0.0f, 1.0f }, 0.8f, percent);
    floatParam ("ilevel", "Impact Level", { 0.0f, 1.0f }, 0.6f, percent);
    floatParam ("idecay", "Impact Decay", skewed (0.2f, 4.0f, 1.2f), 1.5f, [] (float v) { return String (v, 2) + " s"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keyChoices, 9));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Key Link", false));
    // Roulement : mode, grille de 16 pas, son
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rollmode", 1 }, "Roll Mode", StringArray { "RAMP", "GRID" }, 0));
    const auto grid = surge::defaultRollGrid();
    for (int i = 0; i < surge::numRollSteps; ++i)
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { stepParamId (i), 1 }, "Roll Step " + String (i + 1), stepChoices, grid[(size_t) i]));
    floatParam ("rpitch", "Roll Pitch", { -12.0f, 12.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; });
    floatParam ("rdecay", "Roll Decay", skewed (0.01f, 0.4f, 0.08f), 0.05f, [] (float v) { return String (roundToInt (v * 1000.0f)) + " ms"; });
    floatParam ("rbuild", "Roll Build", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });

    // Mode AUTO : quelles phrases ont leur montée (pas dans l'intro, une phrase sur deux...)
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "skip", 1 }, "Skip Phrases", 0, 16, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("NONE") : String (v); })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "everyn", 1 }, "Rise Every", everyChoices, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "armed", 1 }, "Auto Armed", true));
    // Descente après l'impact
    floatParam ("flevel", "Fall Level", { 0.0f, 1.0f }, 0.0f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "flength", 1 }, "Fall Length", fallChoices, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "tdtype", 1 }, "Detune Type", StringArray { "CLASSIC", "JP" }, 0));
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& SurgeAudioProcessor::factoryPresets()
{
    // length : 0 1 BAR, 1 2, 2 4, 3 8, 4 16    phrase : 0 8, 1 16, 2 32
    // L'ordre des 9 premiers ne bouge pas (numéro enregistré dans les projets).
    // Les noms disent le style et la durée de la montée.
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT - 4 BARS, DROP EVERY 16", {} },
        { "EPIC BUILD - 8 BARS", { { "length", 3 }, { "trange", 36 }, { "rlevel", 0.6f }, { "curve", 0.65f }, { "ilevel", 0.8f }, { "idecay", 2.5f } } },
        { "SNARE BUILD - 4 BARS", { { "nlevel", 0.35f }, { "tlevel", 0.15f }, { "rlevel", 1.0f }, { "accel", 0.0f }, { "curve", 0.3f } } },
        { "NOISE SWEEP ONLY - 4 BARS", { { "tlevel", 0.0f }, { "rlevel", 0.0f }, { "accel", 0.0f }, { "nreso", 0.6f }, { "nfrom", 150 }, { "nto", 18000 } } },
        { "GABBER ALARM - 2 BARS", { { "length", 1 }, { "tlevel", 0.8f }, { "trange", 12 }, { "tdetune", 0.8f }, { "accel", 1.0f }, { "rlevel", 0.7f }, { "nlevel", 0.4f } } },
        { "SHORT FILL - 1 BAR, DROP EVERY 8", { { "length", 0 }, { "phrase", 0 }, { "rlevel", 0.8f }, { "trange", 12 }, { "ilevel", 0.4f }, { "idecay", 0.8f } } },
        { "HARDCORE BUILD - 16 BARS", { { "length", 4 }, { "phrase", 2 }, { "trange", 48 }, { "curve", 0.8f }, { "rlevel", 0.5f }, { "accel", 0.5f }, { "ilevel", 1.0f },
                                        { "idecay", 3.0f } } },
        { "TRANCE UPLIFTER - 8 BARS", { { "length", 3 }, { "nlevel", 0.5f }, { "tlevel", 0.7f }, { "trange", 24 }, { "tdetune", 0.7f }, { "rlevel", 0.3f }, { "accel", 0.15f },
                                        { "width", 1.0f } } },
        { "IMPACT ONLY (NO RISE)", { { "nlevel", 0.0f }, { "tlevel", 0.0f }, { "rlevel", 0.0f }, { "ilevel", 1.0f }, { "idecay", 2.0f } } },
        // Roulement dessiné (mode GRID) : sur 4 mesures, 1 pas = 1 temps
        { "GRID - BIG ROLL ON LAST BEAT", withGrid ({ { "rlevel", 0.9f }, { "rbuild", 0.0f }, { "rdecay", 0.04f }, { "accel", 0.0f } },
                                                    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5 }) },
        { "GRID - ROLLS ON BEAT 8 + 16", withGrid ({ { "rlevel", 0.8f }, { "rbuild", 0.3f }, { "accel", 0.0f } },
                                                   { 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 5 }) },
        { "GRID - LOW PULSE + FILL", withGrid ({ { "rlevel", 0.7f }, { "rbuild", 0.5f }, { "rpitch", -7.0f }, { "rdecay", 0.09f }, { "accel", 0.0f } },
                                               { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 3, 5 }) },
        { "GRID - STOP THEN ROLL", withGrid ({ { "rlevel", 0.9f }, { "rbuild", 0.4f }, { "curve", 0.7f } },
                                             { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 3, 4, 5, 5 }) },
        { "GRID - OFFBEAT STUTTER - 2 BARS", withGrid ({ { "length", 1 }, { "rlevel", 0.7f }, { "rbuild", 0.6f }, { "rpitch", 4.0f }, { "rdecay", 0.03f } },
                                                       { 0, 2, 0, 2, 0, 2, 0, 2, 0, 3, 0, 3, 0, 4, 0, 4 }) },
        // Choix des phrases et descente (everyn : 0 chaque, 1 une sur 2, 2 une sur 4    flength : 0 1/2, 1 1, 2 2, 3 4 mesures)
        { "TECHNO - SKIP INTRO, FALL - 8 BARS", { { "length", 3 }, { "phrase", 2 }, { "skip", 1 }, { "flevel", 0.6f }, { "flength", 2 },
                                                   { "tlevel", 0.2f }, { "nreso", 0.55f }, { "rlevel", 0.25f } } },
        { "TRANCE - EVERY 2ND, BIG FALL - 8 BARS", { { "length", 3 }, { "everyn", 1 }, { "trange", 24 }, { "tdetune", 0.7f }, { "flevel", 0.8f },
                                                      { "flength", 3 }, { "ilevel", 0.8f }, { "idecay", 2.5f } } },
        { "DOWNLIFTER ONLY", { { "nlevel", 0.0f }, { "tlevel", 0.0f }, { "rlevel", 0.0f }, { "ilevel", 0.0f }, { "flevel", 1.0f }, { "flength", 2 } } },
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
    s.jpDetune = get ("tdtype") > 0.5f;
    s.rollLevel = get ("rlevel");
    s.accel = get ("accel");
    s.width = get ("width");
    s.impactLevel = get ("ilevel");
    s.impactDecay = get ("idecay");
    s.rollGrid = get ("rollmode") > 0.5f;
    for (int i = 0; i < surge::numRollSteps; ++i)
        s.rollSteps[(size_t) i] = (int) get (stepParamId (i));
    s.rollPitch = get ("rpitch");
    s.rollDecay = get ("rdecay");
    s.rollBuild = get ("rbuild");
    s.fallLevel = get ("flevel");

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const bool autoMode = get ("trigger") > 0.5f;
    const int phrase = phraseBars ((int) get ("phrase"));
    const int length = juce::jmin (phrase, lengthBars ((int) get ("length")));
    const double beatsPerSample = host.bpm / 60.0 / sampleRate;
    const double riseStart = (double) (phrase - length);
    s.riseBeats = length * 4.0;
    s.fallSeconds = (float) (fallBeats[juce::jlimit (0, 3, (int) get ("flength"))] * 60.0 / host.bpm);
    const int skip = (int) get ("skip");
    const int everyN = everyValues[juce::jlimit (0, 2, (int) get ("everyn"))];
    const bool armed = get ("armed") > 0.5f;
    engine.setSettings (s);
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
    bool shownArmed = true;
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
            // Cette phrase a-t-elle sa montée ? (SKIP : les premières phrases sans montée ; EVERY : une sur N)
            const int phraseIndex = (int) std::floor (bars / (double) phrase + 1.0e-9);
            const bool thisPhrase = armed && phraseIndex >= skip && (phraseIndex - skip) % everyN == 0;
            shownArmed = thisPhrase;
            if (inPhrase >= riseStart && (autoRising || thisPhrase))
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
    rollStep.store (shownProgress >= 0.0f ? juce::jlimit (0, surge::numRollSteps - 1, (int) (shownProgress * surge::numRollSteps)) : -1,
                    std::memory_order_relaxed);
    phrasePosition.store (shownPhrase, std::memory_order_relaxed);
    phraseArmed.store (shownArmed, std::memory_order_relaxed);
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
