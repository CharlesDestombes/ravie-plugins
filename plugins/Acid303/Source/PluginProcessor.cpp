#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>
#include <ravie/KeyLink.h>

namespace
{
constexpr int baseNote = 36;         // do grave (C1 dans Ableton) pour la note 0 du pattern
constexpr int midiTransposeRoot = 60; // C3 dans Ableton = pas de transposition
constexpr double gateLength = 0.5;    // fraction du pas pendant laquelle la note est tenue
constexpr int accentVelocity = 110;   // en mode clavier : vélocité >= 110 → accent

const double stepsPerQuarter[] = { 2.0, 4.0, 6.0, 8.0 };
} // namespace

const juce::StringArray Acid303AudioProcessor::rateChoices { "1/8", "1/16", "1/16T", "1/32" };

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout Acid303AudioProcessor::createParameterLayout()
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

    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto ms = [] (float v) { return String (roundToInt (v)) + " ms"; };

    floatParam ("tune", "Tune", { -100.0f, 100.0f }, 0.0f,
                [] (float v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " ct"; });
    floatParam ("wave", "Wave", { 0.0f, 1.0f }, 0.0f, [] (float v) {
        return v < 0.02f ? String ("Saw") : (v > 0.98f ? String ("Square") : String (roundToInt (v * 100.0f)) + " %");
    });

    NormalisableRange<float> cutoffRange { 40.0f, 8000.0f };
    cutoffRange.setSkewForCentre (600.0f);
    floatParam ("cutoff", "Cutoff", cutoffRange, 400.0f, [] (float v) {
        return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz";
    });
    floatParam ("reso", "Resonance", { 0.0f, 1.0f }, 0.75f, percent);
    floatParam ("envmod", "Env Mod", { 0.0f, 1.0f }, 0.55f, percent);

    NormalisableRange<float> decayRange { 150.0f, 2500.0f };
    decayRange.setSkewForCentre (600.0f);
    floatParam ("decay", "Decay", decayRange, 450.0f, ms);
    floatParam ("accent", "Accent", { 0.0f, 1.0f }, 0.6f, percent);

    NormalisableRange<float> slideRange { 10.0f, 300.0f };
    slideRange.setSkewForCentre (60.0f);
    floatParam ("slide", "Slide Time", slideRange, 60.0f, ms);
    floatParam ("drive", "Drive", { 0.0f, 1.0f }, 0.15f, percent);
    floatParam ("volume", "Volume", { -36.0f, 6.0f }, -6.0f,
                [] (float v) { return String (v, 1) + " dB"; });

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "seq", 1 }, "Sequencer On", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Rate", rateChoices, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "length", 1 }, "Length", 1, acid::maxSteps, 16));
    floatParam ("swing", "Swing", { 0.0f, 1.0f }, 0.0f, percent);
    layout.add (std::make_unique<AudioParameterInt> (
        ParameterID { "transpose", 1 }, "Transpose", -12, 12, 0, AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
            return (v > 0 ? "+" : "") + String (v) + " st";
        })));

    // Banques de patterns
    auto bankText = AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return String::charToString ((juce_wchar) ('A' + v - 1)); });
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "bank", 1 }, "Pattern", 1, acid::numBanks, 1, bankText));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "chain", 1 }, "Chain", 1, acid::numBanks, 1,
                                                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
                                                         return v == 1 ? String ("OFF") : String (v) + " PATT"; })));
    // Mods Devil Fish
    floatParam ("sub", "Sub Osc", { 0.0f, 1.0f }, 0.0f, percent);
    floatParam ("ffm", "Filter FM", { 0.0f, 1.0f }, 0.0f, percent);
    // Delay synchronisé
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dtime", 1 }, "Delay Time", StringArray { "1/16", "1/8", "3/16", "1/4" }, 2));
    floatParam ("dfb", "Delay Feedback", { 0.0f, 0.9f }, 0.45f, percent);
    floatParam ("dmix", "Delay Mix", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; });

    // Sortie MIDI, longueur par banque, évolution, tonalité partagée
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "midiout", 1 }, "MIDI Out", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "banklen", 1 }, "Length Per Bank", false));
    floatParam ("evolve", "Evolve", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; });
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Key Link", false));

    // Couleur de la saturation, balayage du cutoff calé sur les mesures
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dtype", 1 }, "Drive Type", StringArray { "SOFT", "OVERDRIVE", "FUZZ", "TUBE" }, 0));
    floatParam ("sweep", "Cutoff Sweep", { 0.0f, 4.0f }, 0.0f, [] (float v) { return v < 0.01f ? String ("OFF") : "+" + String (v, 1) + " oct"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "swrate", 1 }, "Sweep Length", sweepRateChoices(), 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "swshape", 1 }, "Sweep Shape", StringArray { "UP", "DOWN", "UP-DOWN" }, 0));

    return layout;
}

const juce::StringArray& Acid303AudioProcessor::sweepRateChoices()
{
    static const juce::StringArray c { "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS" };
    return c;
}

//==============================================================================
// Réglages d'usine : le son (et, pour la plupart, une ligne écrite dans la banque affichée).
// Ils ne touchent ni au séquenceur (SEQ, RATE, LENGTH, banques, chaîne), ni au volume, ni à MIDI OUT / KEY LINK.
namespace
{
const char* const soundIds[] = { "tune", "wave", "cutoff", "reso", "envmod", "decay", "accent", "slide", "drive", "sub", "ffm",
                                 "dtime", "dfb", "dmix", "dtype", "sweep", "swrate", "swshape" };

// Lignes : note (0..12), octave, gate, accent, slide
using Line = std::array<acid::Step, acid::maxSteps>;
const Line lines[] = {
    // 0 : squelch classique, fondamentale martelée
    { { { 0, 0, true, true, false }, { 0, 0, true, false, false }, { 12, 0, true, false, true }, { 0, 0, true, false, false },
        { 0, 0, true, true, false }, { 3, 0, true, false, false }, { 0, 0, false, false, false }, { 0, 0, true, false, true },
        { 7, 0, true, true, false }, { 0, 0, true, false, false }, { 0, 1, true, false, true }, { 0, 0, true, false, false },
        { 10, -1, true, true, false }, { 0, 0, true, false, false }, { 3, 0, true, false, true }, { 0, 0, true, false, false } } },
    // 1 : techno sombre (phrygien : 1 = seconde mineure)
    { { { 0, 0, true, true, false }, { 0, 0, false, false, false }, { 1, 0, true, false, true }, { 0, 0, true, false, false },
        { 0, 0, true, false, false }, { 0, 0, true, true, false }, { 7, -1, true, false, false }, { 0, 0, true, false, true },
        { 1, 0, true, true, false }, { 0, 0, true, false, false }, { 0, 0, false, false, false }, { 3, 0, true, false, true },
        { 0, 0, true, true, false }, { 1, 0, true, false, true }, { 0, 0, true, false, false }, { 0, 1, true, false, false } } },
    // 2 : bulles en croches, beaucoup de slides
    { { { 0, 0, true, false, true }, { 3, 0, true, false, true }, { 7, 0, true, true, false }, { 0, 0, false, false, false },
        { 5, 0, true, false, true }, { 3, 0, true, false, false }, { 0, 0, true, true, false }, { 0, 0, false, false, false },
        { 0, 1, true, false, true }, { 10, 0, true, false, true }, { 7, 0, true, true, false }, { 0, 0, false, false, false },
        { 3, 0, true, false, true }, { 5, 0, true, false, false }, { 0, 0, true, true, true }, { 0, 0, true, false, false } } },
    // 3 : hurleur, accents en rafale (les accents s'additionnent)
    { { { 0, 0, true, true, false }, { 0, 1, true, true, false }, { 0, 0, true, true, true }, { 3, 0, true, false, false },
        { 0, 0, true, false, false }, { 0, 0, true, true, false }, { 12, 0, true, true, true }, { 10, 0, true, false, false },
        { 0, 0, true, true, false }, { 0, 0, false, false, false }, { 7, 0, true, true, true }, { 5, 0, true, true, false },
        { 3, 0, true, false, true }, { 0, 0, true, true, false }, { 0, 1, true, true, false }, { 0, 0, true, false, false } } },
    // 4 : roulement grave et hypnotique
    { { { 0, 0, true, false, false }, { 0, 0, true, false, false }, { 0, 0, true, true, false }, { 0, 0, true, false, false },
        { 0, 0, true, false, false }, { 0, 0, true, false, true }, { 3, 0, true, false, false }, { 0, 0, true, false, false },
        { 0, 0, true, false, false }, { 0, 0, true, false, false }, { 0, 0, true, true, false }, { 0, 0, true, false, false },
        { 0, 0, true, false, false }, { 0, 0, true, false, true }, { 5, 0, true, false, false }, { 3, 0, true, false, false } } },
    // 5 : ligne longue pour les balayages, peu de notes, beaucoup d'espace
    { { { 0, 0, true, true, false }, { 0, 0, false, false, false }, { 0, 0, true, false, false }, { 0, 1, true, false, true },
        { 0, 0, true, false, false }, { 0, 0, false, false, false }, { 0, 0, true, true, false }, { 0, 0, false, false, false },
        { 0, 0, true, false, false }, { 7, 0, true, false, true }, { 0, 0, true, false, false }, { 0, 0, false, false, false },
        { 0, 0, true, true, false }, { 0, 0, true, false, false }, { 10, -1, true, false, true }, { 0, 0, true, false, false } } },
};

struct AcidPreset
{
    ravie::ui::FactoryPreset sound;
    int line; // -1 = ne touche pas au pattern
};

// dtype : 0 SOFT, 1 OVERDRIVE, 2 FUZZ, 3 TUBE    swrate : 0 1, 1 2, 2 4, 3 8, 4 16 mesures    swshape : 0 UP, 1 DOWN, 2 UP-DOWN
const std::vector<AcidPreset>& acidPresets()
{
    static const std::vector<AcidPreset> list {
        { { "INIT (SOUND ONLY)", {} }, -1 },
        { { "CLASSIC SQUELCH", { { "cutoff", 350 }, { "reso", 0.8f }, { "envmod", 0.6f }, { "decay", 400 }, { "accent", 0.7f }, { "drive", 0.2f } } }, 0 },
        { { "DARK ACID TECHNO", { { "cutoff", 200 }, { "reso", 0.85f }, { "envmod", 0.45f }, { "decay", 300 }, { "sub", 0.5f }, { "ffm", 0.15f },
                                  { "dtype", 1 }, { "drive", 0.45f } } }, 1 },
        { { "SQUARE BUBBLES", { { "wave", 1.0f }, { "cutoff", 500 }, { "reso", 0.7f }, { "envmod", 0.5f }, { "decay", 250 }, { "slide", 90 },
                                { "drive", 0.1f }, { "dmix", 0.25f }, { "dfb", 0.4f } } }, 2 },
        { { "FUZZ SCREAMER", { { "cutoff", 600 }, { "reso", 0.9f }, { "envmod", 0.7f }, { "accent", 0.95f }, { "dtype", 2 }, { "drive", 0.6f } } }, 3 },
        { { "DEEP ROLLER", { { "cutoff", 150 }, { "reso", 0.5f }, { "envmod", 0.35f }, { "decay", 900 }, { "sub", 0.7f }, { "dtype", 3 },
                             { "drive", 0.3f } } }, 4 },
        { { "8 BAR SWEEP UP", { { "cutoff", 120 }, { "reso", 0.85f }, { "envmod", 0.5f }, { "sweep", 3.0f }, { "swrate", 3 }, { "swshape", 0 },
                                { "drive", 0.25f } } }, 5 },
        { { "HYPNOTIC 4 BAR WAVE", { { "cutoff", 250 }, { "reso", 0.8f }, { "envmod", 0.4f }, { "sweep", 2.5f }, { "swrate", 2 }, { "swshape", 2 },
                                     { "dmix", 0.3f }, { "dtime", 2 } } }, 0 },
        { { "DEVIL FISH GROWL", { { "cutoff", 300 }, { "reso", 0.8f }, { "ffm", 0.5f }, { "sub", 0.4f }, { "dtype", 1 }, { "drive", 0.4f } } }, 1 },
        { { "TUBE WARM 303", { { "cutoff", 450 }, { "reso", 0.7f }, { "envmod", 0.55f }, { "dtype", 3 }, { "drive", 0.35f } } }, -1 },
    };
    return list;
}
} // namespace

const std::vector<ravie::ui::FactoryPreset>& Acid303AudioProcessor::factoryPresets()
{
    static const std::vector<ravie::ui::FactoryPreset> names = []
    {
        std::vector<ravie::ui::FactoryPreset> v;
        for (const auto& p : acidPresets())
            v.push_back (p.sound);
        return v;
    }();
    return names;
}

void Acid303AudioProcessor::loadFactoryPreset (int index)
{
    const auto& list = acidPresets();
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
    if (preset.line >= 0)
    {
        auto& pattern = currentPattern();
        const auto& line = lines[(size_t) preset.line];
        for (int i = 0; i < acid::maxSteps; ++i)
            pattern.set (i, line[(size_t) i]);
    }
    presetIndex.store (index);
}

//==============================================================================
Acid303AudioProcessor::Acid303AudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    pTune = apvts.getRawParameterValue ("tune");
    pWave = apvts.getRawParameterValue ("wave");
    pCutoff = apvts.getRawParameterValue ("cutoff");
    pReso = apvts.getRawParameterValue ("reso");
    pEnvMod = apvts.getRawParameterValue ("envmod");
    pDecay = apvts.getRawParameterValue ("decay");
    pAccent = apvts.getRawParameterValue ("accent");
    pSlide = apvts.getRawParameterValue ("slide");
    pDrive = apvts.getRawParameterValue ("drive");
    pVolume = apvts.getRawParameterValue ("volume");
    pSeqOn = apvts.getRawParameterValue ("seq");
    pRate = apvts.getRawParameterValue ("rate");
    pLength = apvts.getRawParameterValue ("length");
    pSwing = apvts.getRawParameterValue ("swing");
    pTranspose = apvts.getRawParameterValue ("transpose");
    pBank = apvts.getRawParameterValue ("bank");
    pChain = apvts.getRawParameterValue ("chain");
    pSub = apvts.getRawParameterValue ("sub");
    pFfm = apvts.getRawParameterValue ("ffm");
    pDelayTime = apvts.getRawParameterValue ("dtime");
    pDelayFb = apvts.getRawParameterValue ("dfb");
    pDelayMix = apvts.getRawParameterValue ("dmix");
    pMidiOut = apvts.getRawParameterValue ("midiout");
    pBankLen = apvts.getRawParameterValue ("banklen");
    pEvolve = apvts.getRawParameterValue ("evolve");
    pLink = apvts.getRawParameterValue ("link");
    pDistType = apvts.getRawParameterValue ("dtype");
    pSweep = apvts.getRawParameterValue ("sweep");
    pSweepRate = apvts.getRawParameterValue ("swrate");
    pSweepShape = apvts.getRawParameterValue ("swshape");
    midiOut.ensureSize (2048);
}

bool Acid303AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void Acid303AudioProcessor::prepareToPlay (double newSampleRate, int samplesPerBlock)
{
    sampleRate = newSampleRate;
    maxBlockSize = juce::jmax (1, samplesPerBlock);

    // Suréchantillonnage x2 : le filtre saturé et la résonance aliasent beaucoup moins.
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) maxBlockSize);
    setLatencySamples ((int) std::round (oversampler->getLatencyInSamples()));

    voice.prepare (sampleRate * 2.0);
    delay.prepare (sampleRate, 2.0);
    delay.setDamping (3500.0f);
    limiter.prepare (sampleRate, 0.97f, 120.0f);
    lastBankParam = -1;

    cutoffSmooth.reset (sampleRate, 0.02);
    cutoffSmooth.setCurrentAndTargetValue (pCutoff->load());
    for (auto* s : { &resoSmooth, &envModSmooth, &driveSmooth, &waveSmooth, &volumeSmooth })
        s->reset (sampleRate, 0.02);
    resoSmooth.setCurrentAndTargetValue (pReso->load());
    envModSmooth.setCurrentAndTargetValue (pEnvMod->load());
    driveSmooth.setCurrentAndTargetValue (pDrive->load());
    waveSmooth.setCurrentAndTargetValue (pWave->load());
    volumeSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pVolume->load()));

    stopSequencer();
    numHeld = 0;
    midiGate = false;
    outNote = -1;
}

//==============================================================================
void Acid303AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || oversampler == nullptr)
        return;
    curSample = 0;

    // KEY LINK : le pattern (écrit en do) est transposé dans la tonalité d'Anthem, et la gamme suit.
    if (pLink->load() > 0.5f)
    {
        const auto k = ravie::keylink::current();
        if (k.valid)
        {
            linkTranspose = k.root > 6 ? k.root - 12 : k.root;
            static constexpr int toAcid[] = { 0, 6, 3, 1, 2, 4, 6, 5 }; // gammes communes -> gammes d'Acid303
            const int s = toAcid[juce::jlimit (0, ravie::keylink::numScales - 1, k.scale)];
            linkedScale.store (s);
            linkedRoot.store (k.root);
            genScale.store (s);
        }
    }
    else
    {
        linkTranspose = 0;
        linkedScale.store (-1);
        linkedRoot.store (-1);
    }

    cutoffSmooth.setTargetValue (pCutoff->load());
    resoSmooth.setTargetValue (pReso->load());
    envModSmooth.setTargetValue (pEnvMod->load());
    driveSmooth.setTargetValue (pDrive->load());
    waveSmooth.setTargetValue (pWave->load());
    volumeSmooth.setTargetValue (juce::Decibels::decibelsToGain (pVolume->load()));

    // --- Changement de mode séquenceur / clavier ---
    const bool seqOn = pSeqOn->load() > 0.5f;
    if (seqOn != lastSeqOn)
    {
        stopSequencer();
        voice.noteOff();
        numHeld = 0;
        midiGate = false;
        lastSeqOn = seqOn;
    }

    // --- Position de lecture de l'hôte (Ableton) ---
    bool playing = false;
    double bpm = 120.0, ppq = 0.0;
    if (auto* hostPlayHead = getPlayHead())
    {
        if (auto pos = hostPlayHead->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    }

    hostPlaying = playing;
    blockPpq = ppq;
    ppqPerSample = bpm / 60.0 / sampleRate;

    seqActive = seqOn && playing;
    if (! seqActive && seqWasActive)
        stopSequencer();
    seqWasActive = seqActive;

    const int rateIndex = juce::jlimit (0, 3, (int) pRate->load());
    blockStepPos = ppq * stepsPerQuarter[rateIndex];
    stepsPerSample = bpm / 60.0 * stepsPerQuarter[rateIndex] / sampleRate;
    swingShift = pSwing->load() / 3.0; // jusqu'à 1/3 de pas de décalage sur les pas impairs
    blockLength = juce::jlimit (1, acid::maxSteps, (int) pLength->load());

    // Banque choisie (paramètre, ou note MIDI la plus récente : C-1..G-1)
    const int bankParam = juce::jlimit (1, acid::numBanks, (int) pBank->load()) - 1;
    if (bankParam != lastBankParam)
    {
        lastBankParam = bankParam;
        midiBank = -1;
    }
    baseBank = midiBank >= 0 ? midiBank : bankParam;
    chainLength = juce::jlimit (1, acid::numBanks, (int) pChain->load());
    if (! seqActive)
        playingBank.store (baseBank, std::memory_order_relaxed);

    // --- Rendu par morceaux de taille <= maxBlockSize (sécurité si l'hôte envoie plus) ---
    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();

    for (int start = 0; start < numSamples; start += maxBlockSize)
    {
        const int len = juce::jmin (maxBlockSize, numSamples - start);
        float* channel = buffer.getWritePointer (0, start);
        juce::dsp::AudioBlock<float> block (&channel, 1, (size_t) len);

        auto osBlock = oversampler->processSamplesUp (block);
        renderChunk (osBlock.getChannelPointer (0), start, len, midiIt, midiEnd);
        oversampler->processSamplesDown (block);
    }

    curSample = numSamples - 1;
    for (; midiIt != midiEnd; ++midiIt)
        handleMidi ((*midiIt).getMessage());

    // Sortie MIDI en direct : une autre piste d'Ableton peut jouer la ligne (MIDI From = Acid303).
    if (pMidiOut->load() > 0.5f)
        midi.swapWith (midiOut);
    else
        midi.clear();
    midiOut.clear();

    // Delay ping-pong synchronisé (le synthé reste mono, l'écho part à gauche puis à droite)
    const float dmix = pDelayMix->load();
    const bool stereo = buffer.getNumChannels() > 1;
    if (dmix > 0.001f)
    {
        static constexpr double delayQuarters[] = { 0.25, 0.5, 0.75, 1.0 };
        delay.setDelaySamples ((float) (delayQuarters[juce::jlimit (0, 3, (int) pDelayTime->load())] * 60.0 / bpm * sampleRate));
        delay.setFeedback (pDelayFb->load());
        float* l = buffer.getWritePointer (0);
        float* r = stereo ? buffer.getWritePointer (1) : nullptr;
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = l[i];
            float dl = 0.0f, dr = 0.0f;
            delay.process (x, x, dl, dr);
            l[i] = x + dl * dmix;
            if (r != nullptr)
                r[i] = x + dr * dmix;
            else
                l[i] += dr * dmix;
        }
        delayWasActive = true;
    }
    else
    {
        if (delayWasActive)
            delay.reset();
        delayWasActive = false;
        for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
    }

    // Sécurité : résonance + drive + volume au maximum ne dépassent plus 0 dBFS (transparent en dessous)
    {
        float* l = buffer.getWritePointer (0);
        float* r = stereo ? buffer.getWritePointer (1) : nullptr;
        for (int i = 0; i < numSamples; ++i)
        {
            float a = l[i], b = r != nullptr ? r[i] : l[i];
            limiter.process (a, b);
            l[i] = a;
            if (r != nullptr)
                r[i] = b;
        }
    }
}

void Acid303AudioProcessor::renderChunk (float* os, int startSample, int numSamples,
                                         juce::MidiBufferIterator& midiIt, const juce::MidiBufferIterator& midiEnd)
{
    acid::VoiceParams vp;
    vp.tuneCents = pTune->load();
    vp.decayMs = pDecay->load();
    vp.accent = pAccent->load();
    vp.slideMs = pSlide->load();
    vp.sub = pSub->load();
    vp.filterFm = pFfm->load();
    vp.bendSemis = bend;
    vp.distType = juce::jlimit (0, 3, (int) pDistType->load());
    const float brightness = std::exp2 (2.0f * juce::jmax (modWheel, pressure)); // molette / aftertouch : jusqu'à +2 octaves
    // SWEEP : le cutoff s'ouvre (ou se ferme) tout seul sur 1 à 16 mesures, calé sur Ableton
    const float sweep = pSweep->load();
    static constexpr double sweepBars[] = { 1.0, 2.0, 4.0, 8.0, 16.0 };
    const double sweepQuarters = sweepBars[juce::jlimit (0, 4, (int) pSweepRate->load())] * 4.0;
    const int sweepShape = (int) pSweepShape->load();

    for (int i = 0; i < numSamples; ++i)
    {
        const int sampleIndex = startSample + i;

        curSample = sampleIndex;
        while (midiIt != midiEnd && (*midiIt).samplePosition <= sampleIndex)
        {
            handleMidi ((*midiIt).getMessage());
            ++midiIt;
        }

        if (seqActive)
            runSequencer (blockStepPos + sampleIndex * stepsPerSample);

        float sweepMul = 1.0f;
        if (sweep > 0.01f && hostPlaying)
        {
            double phase = (blockPpq + sampleIndex * ppqPerSample) / sweepQuarters;
            phase -= std::floor (phase);
            const float lfo = sweepShape == 0 ? (float) phase : (sweepShape == 1 ? 1.0f - (float) phase : (float) (1.0 - std::abs (2.0 * phase - 1.0)));
            sweepMul = std::exp2 (sweep * lfo);
        }
        if (i == 0)
            sweepShown.store (sweepMul, std::memory_order_relaxed);
        vp.cutoffHz = juce::jmin (12000.0f, cutoffSmooth.getNextValue() * brightness * sweepMul);
        vp.resonance = resoSmooth.getNextValue();
        vp.envMod = envModSmooth.getNextValue();
        vp.drive = driveSmooth.getNextValue();
        vp.wave = waveSmooth.getNextValue();
        voice.setParams (vp);

        const float gain = volumeSmooth.getNextValue();
        os[2 * i] = voice.render() * gain;
        os[2 * i + 1] = voice.render() * gain;
    }
}

//==============================================================================
int Acid303AudioProcessor::noteForStep (const acid::Step& s) const noexcept
{
    const int transpose = (int) pTranspose->load() + midiTranspose + linkTranspose;
    return juce::jlimit (0, 127, baseNote + s.note + 12 * s.octave + transpose);
}

int Acid303AudioProcessor::bankLength (int bank) const noexcept
{
    return pBankLen->load() > 0.5f ? banks[(size_t) (bank % acid::numBanks)].getLength() : blockLength;
}

void Acid303AudioProcessor::seqNoteOn (int note, bool accent, bool legato)
{
    voice.noteOn (note, accent, legato);
    const auto on = juce::MidiMessage::noteOn (1, note, (juce::uint8) (accent ? 127 : 90));
    if (legato && outNote >= 0)
    {
        // Slide : la nouvelle note démarre avant la fin de l'ancienne (ce qu'attend un clone de 303)
        if (outNote != note)
        {
            midiOut.addEvent (on, curSample);
            midiOut.addEvent (juce::MidiMessage::noteOff (1, outNote), curSample);
        }
    }
    else
    {
        if (outNote >= 0)
            midiOut.addEvent (juce::MidiMessage::noteOff (1, outNote), curSample);
        midiOut.addEvent (on, curSample);
    }
    outNote = note;
}

void Acid303AudioProcessor::seqNoteOff()
{
    voice.noteOff();
    if (outNote >= 0)
        midiOut.addEvent (juce::MidiMessage::noteOff (1, outNote), curSample);
    outNote = -1;
}

void Acid303AudioProcessor::evolve (acid::Pattern& p, int length)
{
    // EVOLVE : à chaque début de pattern, une chance de modifier 1 (ou 2) pas, dans la gamme.
    const float amount = pEvolve->load();
    if (amount < 0.005f || rng.next01() > amount)
        return;
    const auto& table = acid::PatternGenerator::scaleTable()[juce::jlimit (0, acid::PatternGenerator::numScales - 1, genScale.load())];
    const int changes = amount > 0.66f ? 2 : 1;
    for (int n = 0; n < changes; ++n)
    {
        const int i = (int) (rng.next01() * (float) length) % juce::jmax (1, length);
        auto s = p.get (i);
        const float r = rng.next01();
        if (r < 0.4f)
        {
            // fondamentale, quinte et octave plus probables (cases 0, 4, 7 du tableau)
            static constexpr int picks[] = { 0, 0, 0, 1, 2, 3, 4, 4, 5, 6, 7 };
            s.note = table[picks[(int) (rng.next01() * 11.0f) % 11]];
            s.gate = true;
        }
        else if (r < 0.6f)
            s.accent = ! s.accent;
        else if (r < 0.75f)
            s.slide = ! s.slide;
        else if (r < 0.9f)
            s.octave = s.octave == 0 ? (rng.next01() < 0.5f ? -1 : 1) : 0;
        else if (i % 4 != 0)
            s.gate = ! s.gate; // les temps forts restent joués
        p.set (i, s);
    }
}

void Acid303AudioProcessor::runSequencer (double stepPos)
{
    const auto absStep = (long long) std::floor (stepPos);
    const double frac = stepPos - (double) absStep;
    const double stepStart = (absStep & 1) ? swingShift : 0.0;

    if (absStep != currentAbsStep)
    {
        currentAbsStep = absStep;
        stepTriggered = false;
    }

    if (! stepTriggered && frac >= stepStart)
    {
        stepTriggered = true;

        // Position dans la chaîne : chaque pattern peut avoir sa longueur (BANK LEN).
        // Le changement de banque n'a lieu qu'au début d'un pattern, comme sur une vraie 303.
        auto locate = [this, absStep] (int base, int& bank, int& idx)
        {
            long long total = 0;
            for (int c = 0; c < chainLength; ++c)
                total += bankLength (base + c);
            long long pos = ((absStep % total) + total) % total;
            for (int c = 0; c < chainLength; ++c)
            {
                const int len = bankLength (base + c);
                if (pos < len)
                {
                    bank = (base + c) % acid::numBanks;
                    idx = (int) pos;
                    return;
                }
                pos -= len;
            }
            bank = base;
            idx = 0;
        };
        int bank = 0, index = 0;
        locate (cycleBase < 0 ? baseBank : cycleBase, bank, index);
        if (index == 0 || currentBank < 0)
        {
            cycleBase = baseBank;
            locate (cycleBase, bank, index);
            currentBank = bank;
            playingBank.store (currentBank, std::memory_order_relaxed);
            if (index == 0)
                evolve (banks[(size_t) currentBank], bankLength (currentBank));
        }
        else
            currentBank = bank;
        playingStep.store (index, std::memory_order_relaxed);

        auto step = banks[(size_t) currentBank].get (index);
        if (step.gate && step.chance > 0 && rng.next01() > step.chanceValue())
            step.gate = false; // probabilité : le pas saute ce tour-ci
        ratchetCount = step.gate ? step.ratchet : 1;
        lastSub = 0;
        if (step.gate)
        {
            const bool legato = seqGate && currentSlide && ratchetCount == 1; // le pas précédent glisse vers celui-ci
            ratchetNote = noteForStep (step);
            ratchetAccent = step.accent;
            seqNoteOn (ratchetNote, step.accent, legato);
            seqGate = true;
            currentSlide = step.slide && ratchetCount == 1;
        }
        else
        {
            if (seqGate)
                seqNoteOff();
            seqGate = false;
            currentSlide = false;
        }
    }

    // Ratchet : la note est rejouée 2 à 4 fois dans le pas
    if (stepTriggered && ratchetCount > 1)
    {
        const double span = (1.0 - stepStart) / ratchetCount;
        const int sub = juce::jlimit (0, ratchetCount - 1, (int) ((frac - stepStart) / span));
        if (sub != lastSub)
        {
            lastSub = sub;
            seqNoteOn (ratchetNote, ratchetAccent, false);
            seqGate = true;
        }
        if (seqGate && frac >= stepStart + span * ((double) sub + gateLength))
        {
            seqNoteOff();
            seqGate = false;
        }
        return;
    }

    // Fin de la note (sauf si elle glisse vers la suivante)
    if (stepTriggered && seqGate && ! currentSlide && frac >= stepStart + gateLength)
    {
        seqNoteOff();
        seqGate = false;
    }
}

void Acid303AudioProcessor::stopSequencer()
{
    if (seqGate)
        seqNoteOff();
    seqGate = false;
    currentSlide = false;
    stepTriggered = false;
    currentAbsStep = LLONG_MIN;
    currentBank = -1;
    cycleBase = -1;
    ratchetCount = 1;
    playingStep.store (-1, std::memory_order_relaxed);
}

void Acid303AudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    const bool seqOn = lastSeqOn;
    const int transpose = (int) pTranspose->load() + linkTranspose;

    if (m.isPitchWheel())
    {
        bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f; // +/- 2 demi-tons
        midiOut.addEvent (m, curSample);
        return;
    }
    if (m.isControllerOfType (1))
    {
        modWheel = (float) m.getControllerValue() / 127.0f; // molette : ouvre le filtre
        return;
    }
    if (m.isChannelPressure() || m.isAftertouch())
    {
        pressure = (float) (m.isChannelPressure() ? m.getChannelPressureValue() : m.getAfterTouchValue()) / 127.0f;
        return;
    }

    if (m.isNoteOn())
    {
        if (seqOn && m.getNoteNumber() >= bankNoteBase && m.getNoteNumber() < bankNoteBase + acid::numBanks)
        {
            // Notes C-1..G-1 : choix de la banque A..H (prise en compte au début du prochain cycle)
            midiBank = m.getNoteNumber() - bankNoteBase;
            return;
        }
        if (seqOn)
        {
            // Avec le séquenceur : une note MIDI transpose le pattern (C3 = original)
            midiTranspose = juce::jlimit (-24, 24, m.getNoteNumber() - midiTransposeRoot);
            return;
        }

        const int note = m.getNoteNumber();
        const bool accent = m.getVelocity() >= accentVelocity;

        // retire la note si déjà tenue, puis l'empile
        int w = 0;
        for (int r = 0; r < numHeld; ++r)
            if (held[(size_t) r].note != note)
                held[(size_t) w++] = held[(size_t) r];
        numHeld = w;
        if (numHeld < (int) held.size())
            held[(size_t) numHeld++] = { note, accent };

        voice.noteOn (juce::jlimit (0, 127, note + transpose), accent, midiGate); // jeu lié = slide
        midiOut.addEvent (juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, note + transpose), m.getVelocity()), curSample);
        midiGate = true;
    }
    else if (m.isNoteOff())
    {
        if (seqOn)
            return;

        const int note = m.getNoteNumber();
        const bool wasTop = numHeld > 0 && held[(size_t) numHeld - 1].note == note;
        midiOut.addEvent (juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, note + transpose)), curSample);

        int w = 0;
        for (int r = 0; r < numHeld; ++r)
            if (held[(size_t) r].note != note)
                held[(size_t) w++] = held[(size_t) r];
        numHeld = w;

        if (numHeld == 0)
        {
            if (midiGate)
                voice.noteOff();
            midiGate = false;
        }
        else if (wasTop)
        {
            const auto& prev = held[(size_t) numHeld - 1];
            voice.noteOn (juce::jlimit (0, 127, prev.note + transpose), prev.accent, true);
        }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        midiOut.addEvent (m, curSample);
        numHeld = 0;
        if (midiGate)
            voice.noteOff();
        midiGate = false;
    }
}

//==============================================================================
void Acid303AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (int b = 0; b < acid::numBanks; ++b)
    {
        juce::ValueTree patternTree ("PATTERN");
        patternTree.setProperty ("bank", b, nullptr);
        patternTree.setProperty ("len", banks[(size_t) b].getLength(), nullptr);
        for (int i = 0; i < acid::maxSteps; ++i)
            patternTree.setProperty ("s" + juce::String (i), (int) banks[(size_t) b].get (i).pack(), nullptr);
        state.appendChild (patternTree, nullptr);
    }

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Acid303AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType()))
        return;

    // Les anciennes sessions n'ont qu'un PATTERN (sans numéro) : il va dans la banque A, les autres sont vidées.
    bool anyPattern = false;
    for (int c = state.getNumChildren(); --c >= 0;)
    {
        auto patternTree = state.getChild (c);
        if (! patternTree.hasType ("PATTERN"))
            continue;
        const int b = juce::jlimit (0, acid::numBanks - 1, (int) patternTree.getProperty ("bank", 0));
        banks[(size_t) b].setLength ((int) patternTree.getProperty ("len", acid::maxSteps));
        for (int i = 0; i < acid::maxSteps; ++i)
            if (patternTree.hasProperty ("s" + juce::String (i)))
                banks[(size_t) b].set (i, acid::Step::unpack ((uint32_t) (int) patternTree["s" + juce::String (i)]));
        if (! patternTree.hasProperty ("bank"))
            for (int other = 1; other < acid::numBanks; ++other)
                banks[(size_t) other].clear();
        state.removeChild (c, nullptr);
        anyPattern = true;
    }
    juce::ignoreUnused (anyPattern);

    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

//==============================================================================
juce::File Acid303AudioProcessor::exportMidiClip()
{
    // Les patterns joués (banque + chaîne) écrits note par note : accents = vélocité 127,
    // slides = notes qui se chevauchent (legato, comme une 303 les attend), ratchets = notes rapprochées.
    constexpr int ticks = 960;
    const int rateIndex = juce::jlimit (0, 3, (int) pRate->load());
    const double stepQ = 1.0 / stepsPerQuarter[rateIndex];
    const int length = juce::jlimit (1, acid::maxSteps, (int) pLength->load());
    const int chain = juce::jlimit (1, acid::numBanks, (int) pChain->load());
    const int first = juce::jlimit (1, acid::numBanks, (int) pBank->load()) - 1;
    const double swing = pSwing->load() / 3.0;

    juce::MidiMessageSequence seq;
    auto add = [&] (int note, int vel, double onQ, double offQ)
    {
        seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel).withTimeStamp (onQ * ticks));
        seq.addEvent (juce::MidiMessage::noteOff (1, note).withTimeStamp (offQ * ticks));
    };
    long long clipStep = 0;
    for (int c = 0; c < chain; ++c)
    {
        const auto& pat = banks[(size_t) ((first + c) % acid::numBanks)];
        const int patLen = pBankLen->load() > 0.5f ? pat.getLength() : length;
        for (int i = 0; i < patLen; ++i)
        {
            const auto s = pat.get (i);
            if (! s.gate)
                continue;
            const long long abs = clipStep + i;
            const double start = ((double) abs + ((abs & 1) ? swing : 0.0)) * stepQ;
            const int note = noteForStep (s) - midiTranspose;
            const int vel = s.accent ? 127 : 90;
            if (s.ratchet > 1)
            {
                const double span = (1.0 - ((abs & 1) ? swing : 0.0)) * stepQ / s.ratchet;
                for (int r = 0; r < s.ratchet; ++r)
                    add (note, vel, start + r * span, start + (r + gateLength) * span);
                continue;
            }
            // un slide tient la note jusqu'au début de la suivante (+ un petit chevauchement)
            const double end = s.slide ? start + stepQ * 1.06 : start + stepQ * gateLength;
            add (note, vel, start, end);
        }
        clipStep += patLen;
    }
    seq.updateMatchedPairs();
    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticks);
    file.addTrack (seq);

    auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Acid303 MIDI");
    folder.createDirectory();
    juce::String name = "ACID303 ";
    for (int c = 0; c < chain; ++c)
        name << juce::String::charToString ((juce::juce_wchar) ('A' + (first + c) % acid::numBanks));
    auto out = folder.getChildFile (name + ".mid");
    out.deleteFile();
    juce::FileOutputStream stream (out);
    if (! stream.openedOk() || ! file.writeTo (stream))
        return {};
    return out;
}

juce::AudioProcessorEditor* Acid303AudioProcessor::createEditor()
{
    return new ravie::ui::EditorShell<Acid303AudioProcessorEditor> (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Acid303AudioProcessor();
}
