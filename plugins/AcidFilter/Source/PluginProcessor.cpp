#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

namespace
{
constexpr int accentVelocity = 110;          // MIDI : vélocité >= 110 → accent
constexpr float envModOctaves = 5.0f;        // portée max de l'enveloppe sur le cutoff
constexpr float accentOctaves = 2.5f;        // portée du sweep d'accent
const double stepsPerQuarter[] = { 2.0, 4.0, 6.0, 8.0 };
} // namespace

const juce::StringArray AcidFilterAudioProcessor::rateChoices { "1/8", "1/16", "1/16T", "1/32" };
const juce::StringArray AcidFilterAudioProcessor::sourceChoices { "SEQ", "MIDI", "INPUT", "SIDECHAIN" };
const juce::StringArray AcidFilterAudioProcessor::modeChoices { "LP", "HP", "BP" };
const juce::StringArray AcidFilterAudioProcessor::lfoRateChoices { "1/1", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T" };

// Réglages d'usine : le son seulement (source, vitesse, longueur, motifs et banques ne bougent pas)
namespace
{
const char* const soundIds[] = { "cutoff", "reso", "drive", "envmod", "decay", "accent", "mix", "sens", "mode", "lforate", "lfoamt", "spread", "keytrk" };
}

const std::vector<ravie::ui::FactoryPreset>& AcidFilterAudioProcessor::factoryPresets()
{
    // mode : 0 LP, 1 HP, 2 BP    lforate : 0 1/1, 1 1/2, 2 1/4, 3 1/8, 4 1/16, 5 1/4T, 6 1/8T
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT (SOUND ONLY)", {} },
        { "CLASSIC ACID ON A SYNTH", { { "cutoff", 300 }, { "reso", 0.75f }, { "envmod", 0.6f }, { "decay", 250 }, { "accent", 0.7f }, { "drive", 0.35f } } },
        { "DRUM LOOP SQUELCH", { { "cutoff", 600 }, { "reso", 0.6f }, { "envmod", 0.5f }, { "decay", 120 }, { "drive", 0.5f }, { "mix", 0.8f } } },
        { "HP RESO SWEEP 1 BAR", { { "mode", 1 }, { "cutoff", 400 }, { "reso", 0.7f }, { "envmod", 0.3f }, { "lfoamt", 0.6f }, { "lforate", 0 } } },
        { "BANDPASS TALKER", { { "mode", 2 }, { "cutoff", 800 }, { "reso", 0.8f }, { "envmod", 0.7f }, { "decay", 180 } } },
        { "WIDE STEREO WOBBLE", { { "spread", 0.8f }, { "lfoamt", 0.4f }, { "lforate", 3 }, { "reso", 0.65f } } },
        { "DIRTY BASS FILTER", { { "cutoff", 180 }, { "reso", 0.85f }, { "drive", 0.8f }, { "envmod", 0.45f } } },
        { "KEY TRACK SCREAM", { { "keytrk", 1.0f }, { "reso", 0.9f }, { "cutoff", 250 }, { "envmod", 0.5f } } },
        { "SUBTLE MOVEMENT", { { "reso", 0.4f }, { "envmod", 0.3f }, { "mix", 0.5f }, { "lfoamt", 0.2f }, { "lforate", 2 }, { "drive", 0.15f } } },
        { "TRIPLET CHOPS", { { "lforate", 6 }, { "lfoamt", 0.7f }, { "reso", 0.65f }, { "envmod", 0.4f } } },
    };
    return presets;
}

void AcidFilterAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPresetTo (apvts, p[(size_t) index], soundIds);
    presetIndex.store (index);
}
namespace
{
const double lfoQuarters[] = { 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0 };
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout AcidFilterAudioProcessor::createParameterLayout()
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
    auto hz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz"; };

    NormalisableRange<float> cutoffRange { 30.0f, 16000.0f };
    cutoffRange.setSkewForCentre (800.0f);
    floatParam ("cutoff", "Cutoff", cutoffRange, 350.0f, hz);
    floatParam ("reso", "Resonance", { 0.0f, 1.0f }, 0.7f, percent);
    floatParam ("drive", "Drive", { 0.0f, 1.0f }, 0.35f, percent);

    floatParam ("envmod", "Env Mod", { 0.0f, 1.0f }, 0.55f, percent);
    NormalisableRange<float> decayRange { 30.0f, 2500.0f };
    decayRange.setSkewForCentre (300.0f);
    floatParam ("decay", "Decay", decayRange, 250.0f, [] (float v) { return String (roundToInt (v)) + " ms"; });
    floatParam ("accent", "Accent", { 0.0f, 1.0f }, 0.65f, percent);

    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "source", 1 }, "Trigger Source", sourceChoices, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Rate", rateChoices, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "length", 1 }, "Length", 1, acidfilter::maxSteps, 16));
    floatParam ("sens", "Sensitivity", { 0.0f, 1.0f }, 0.5f, percent);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Filter Mode", modeChoices, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lforate", 1 }, "LFO Rate", lfoRateChoices, 2));
    floatParam ("lfoamt", "LFO Amount", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : "+-" + String (v * 2.0f, 1) + " oct"; });
    floatParam ("spread", "Stereo Spread", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("MONO") : "+-" + String (v * 0.5f, 2) + " oct"; });

    // Banques de motifs A..H et suivi des notes MIDI
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "bank", 1 }, "Pattern", 1, numBanks, 1,
                                                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
                                                         return String::charToString ((juce_wchar) ('A' + v - 1)); })));
    floatParam ("keytrk", "Key Track", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; });

    return layout;
}

//==============================================================================
AcidFilterAudioProcessor::AcidFilterAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    pCutoff = apvts.getRawParameterValue ("cutoff");
    pReso = apvts.getRawParameterValue ("reso");
    pDrive = apvts.getRawParameterValue ("drive");
    pEnvMod = apvts.getRawParameterValue ("envmod");
    pDecay = apvts.getRawParameterValue ("decay");
    pAccent = apvts.getRawParameterValue ("accent");
    pMix = apvts.getRawParameterValue ("mix");
    pOutput = apvts.getRawParameterValue ("output");
    pSource = apvts.getRawParameterValue ("source");
    pRate = apvts.getRawParameterValue ("rate");
    pLength = apvts.getRawParameterValue ("length");
    pSens = apvts.getRawParameterValue ("sens");
    pMode = apvts.getRawParameterValue ("mode");
    pLfoRate = apvts.getRawParameterValue ("lforate");
    pLfoAmt = apvts.getRawParameterValue ("lfoamt");
    pSpread = apvts.getRawParameterValue ("spread");
    pBank = apvts.getRawParameterValue ("bank");
    pKeyTrack = apvts.getRawParameterValue ("keytrk");
}

bool AcidFilterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return layouts.getMainInputChannelSet() == out;
}

void AcidFilterAudioProcessor::prepareToPlay (double newSampleRate, int samplesPerBlock)
{
    sampleRate = newSampleRate;
    maxBlockSize = juce::jmax (1, samplesPerBlock);

    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) maxBlockSize);
    setLatencySamples ((int) std::round (oversampler->getLatencyInSamples()));
    bypassDelay.prepare (2, getLatencySamples());

    for (auto& f : filters)
        f.prepare (sampleRate * 2.0);
    for (auto& f : svfs)
        f.reset();
    lfoPhase = 0.0;
    envelope.prepare (sampleRate);

    cutoffSmooth.reset (sampleRate, 0.02);
    cutoffSmooth.setCurrentAndTargetValue (pCutoff->load());
    for (auto* s : { &resoSmooth, &driveSmooth, &envModSmooth, &mixSmooth, &outputSmooth })
        s->reset (sampleRate, 0.02);
    resoSmooth.setCurrentAndTargetValue (pReso->load());
    displayCutoff.store (pCutoff->load() * cutoffCompensation (resonanceToK (pReso->load())), std::memory_order_relaxed);
    displayK.store (resonanceToK (pReso->load()), std::memory_order_relaxed);
    driveSmooth.setCurrentAndTargetValue (pDrive->load());
    envModSmooth.setCurrentAndTargetValue (pEnvMod->load());
    mixSmooth.setCurrentAndTargetValue (pMix->load());
    outputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    stopSequencer();
}

//==============================================================================
void AcidFilterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    bypassDelay.record (buffer, getMainBusNumInputChannels());

    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, getTotalNumOutputChannels());
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numSamples == 0 || oversampler == nullptr || numChannels == 0)
        return;

    cutoffSmooth.setTargetValue (pCutoff->load());
    resoSmooth.setTargetValue (pReso->load());
    driveSmooth.setTargetValue (pDrive->load());
    envModSmooth.setTargetValue (pEnvMod->load());
    mixSmooth.setTargetValue (pMix->load());
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    envelope.setDecayMs (pDecay->load());
    envelope.setAccentAmount (pAccent->load());

    // --- Source de déclenchement ---
    const int source = juce::jlimit (0, 3, (int) pSource->load());
    if (source != currentSource)
    {
        stopSequencer();
        currentSource = source;
    }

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

    const bool seqActive = source == sourceSeq && playing;
    if (! seqActive && seqWasActive)
        stopSequencer();
    seqWasActive = seqActive;

    const int rateIndex = juce::jlimit (0, 3, (int) pRate->load());
    blockStepPos = ppq * stepsPerQuarter[rateIndex];
    stepsPerSample = bpm / 60.0 * stepsPerQuarter[rateIndex] / sampleRate;
    blockLength = juce::jlimit (1, acidfilter::maxSteps, (int) pLength->load());
    // SENS : -18 à +18 dB, 50 % = 0 dB. (Avant : +12 dB à 50 %, l'enveloppe plafonnait dès -12 dBFS
    // et restait bloquée à fond sur un son à volume normal : le filtre ne bougeait plus.)
    const float sensGain = juce::Decibels::decibelsToGain (pSens->load() * 36.0f - 18.0f);

    // Banque choisie (paramètre, ou note MIDI C-1..G-1), prise en compte au début du motif suivant
    const int bankParam = juce::jlimit (1, numBanks, (int) pBank->load()) - 1;
    if (bankParam != lastBankParam)
    {
        lastBankParam = bankParam;
        midiBank = -1;
    }
    if (! seqActive)
    {
        currentBank = -1;
        playingBank.store (midiBank >= 0 ? midiBank : bankParam, std::memory_order_relaxed);
    }
    const float keyTrack = pKeyTrack->load();
    const float noteCoef = 1.0f - std::exp (-1.0f / (0.02f * (float) sampleRate)); // glissé de 20 ms entre les notes

    // Sidechain : l'enveloppe suit le kick (ou autre) d'une autre piste
    const float* sc[2] = { nullptr, nullptr };
    if (source == sourceSidechain && getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        if (scBus.getNumChannels() > 0)
        {
            sc[0] = scBus.getReadPointer (0);
            sc[1] = scBus.getReadPointer (scBus.getNumChannels() > 1 ? 1 : 0);
        }
    }

    // LFO synchronisé (calé sur la position d'Ableton quand il joue)
    const int mode = juce::jlimit (0, 2, (int) pMode->load());
    const float lfoAmt = pLfoAmt->load() * 2.0f; // octaves
    const double lfoPeriod = lfoQuarters[juce::jlimit (0, 6, (int) pLfoRate->load())];
    const double lfoInc = bpm / 60.0 / lfoPeriod / sampleRate;
    if (playing)
        lfoPhase = std::fmod (ppq / lfoPeriod, 1.0);
    const float spreadOct = pSpread->load() * 0.5f;

    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();

    float fcInternal = 0.0f, k = 0.0f;

    for (int start = 0; start < numSamples; start += maxBlockSize)
    {
        const int len = juce::jmin (maxBlockSize, numSamples - start);

        float* channels[2] = { buffer.getWritePointer (0, start),
                               buffer.getWritePointer (numChannels > 1 ? 1 : 0, start) };
        juce::dsp::AudioBlock<float> block (channels, (size_t) numChannels, (size_t) len);
        auto os = oversampler->processSamplesUp (block);

        for (int i = 0; i < len; ++i)
        {
            const int sampleIndex = start + i;

            // Événements MIDI
            while (midiIt != midiEnd && (*midiIt).samplePosition <= sampleIndex)
            {
                handleMidi ((*midiIt).getMessage());
                ++midiIt;
            }

            // Enveloppe
            float env;
            if (source == sourceInput)
            {
                float level = 0.0f;
                for (int ch = 0; ch < numChannels; ++ch)
                    level = juce::jmax (level, std::abs (channels[ch][i]));
                env = envelope.tickFollower (level * sensGain);
            }
            else if (source == sourceSidechain)
            {
                const float level = sc[0] != nullptr ? juce::jmax (std::abs (sc[0][sampleIndex]), std::abs (sc[1][sampleIndex])) : 0.0f;
                env = envelope.tickFollower (level * sensGain);
            }
            else
            {
                if (seqActive)
                    runSequencer (blockStepPos + sampleIndex * stepsPerSample);
                env = envelope.tickTriggered();
            }
            const float accentCv = envelope.getAccentCv();

            // Fréquence de coupure modulée
            k = resonanceToK (resoSmooth.getNextValue());
            const float lfo = lfoAmt > 0.0f ? lfoAmt * (float) std::sin (juce::MathConstants<double>::twoPi * lfoPhase) : 0.0f;
            lfoPhase += lfoInc;
            if (lfoPhase >= 1.0)
                lfoPhase -= 1.0;
            noteOctavesSmoothed += (noteOctaves - noteOctavesSmoothed) * noteCoef;
            const float octaves = std::log2 (cutoffSmooth.getNextValue()) + keyTrack * noteOctavesSmoothed
                                + envModSmooth.getNextValue() * envModOctaves * env
                                + accentCv * accentOctaves + lfo;
            fcInternal = juce::jlimit (20.0f, (float) sampleRate * 0.9f,
                                       std::exp2 (octaves) * cutoffCompensation (k));

            // Saturation : drive + un coup de plus sur les accents
            const float saturation = 1.0f + driveSmooth.getNextValue() * 7.0f + accentCv * 2.5f;
            const float gain = makeupGain (k) * std::sqrt (saturation);
            const float reso01 = juce::jlimit (0.0f, 1.0f, pReso->load());
            const float q = svfQ (reso01), svfBpGain = svfBandGain (reso01);
            const float mix = mixSmooth.getNextValue();
            const float outGain = outputSmooth.getNextValue();

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& f = filters[(size_t) ch];
                // SPREAD : gauche un peu plus bas, droite un peu plus haut
                const float fc = spreadOct > 0.0f && numChannels > 1
                                     ? juce::jlimit (20.0f, (float) sampleRate * 0.9f, fcInternal * std::exp2 (ch == 0 ? -spreadOct : spreadOct))
                                     : fcInternal;
                f.setCutoff (fc);
                f.setResonance (k);
                f.setSaturation (saturation);
                auto& svf = svfs[(size_t) ch];
                if (mode != modeLP)
                    svf.set (juce::jmin (fc / cutoffCompensation (k), (float) sampleRate * 0.9f), (float) sampleRate * 2.0f, q);

                float* data = os.getChannelPointer ((size_t) ch);
                for (int j = 0; j < 2; ++j)
                {
                    const float dry = data[2 * i + j];
                    float wet;
                    if (mode == modeLP)
                        wet = std::tanh (f.process (dry) * gain); // écrêtage doux de sortie
                    else
                    {
                        // HP / BP : filtre à variable d'état résonant, même saturation en entrée et en sortie
                        float lp, bp, hp;
                        svf.tick (std::tanh (dry * saturation) / saturation, lp, bp, hp);
                        wet = std::tanh ((mode == modeHP ? hp : bp * svfBpGain) * std::sqrt (saturation));
                    }
                    data[2 * i + j] = (dry + (wet - dry) * mix) * outGain;
                }
            }
        }

        oversampler->processSamplesDown (block);
    }

    for (; midiIt != midiEnd; ++midiIt)
        handleMidi ((*midiIt).getMessage());

    if (numChannels == 1)
        for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);

    displayCutoff.store (fcInternal, std::memory_order_relaxed);
    displayK.store (k, std::memory_order_relaxed);
    displayEnv.store (envelope.getEnvelope(), std::memory_order_relaxed);
}

//==============================================================================
void AcidFilterAudioProcessor::runSequencer (double stepPos)
{
    const auto absStep = (long long) std::floor (stepPos);
    if (absStep == currentAbsStep && stepTriggered)
        return;

    currentAbsStep = absStep;
    stepTriggered = true;

    const int index = (int) (((absStep % blockLength) + blockLength) % blockLength);
    playingStep.store (index, std::memory_order_relaxed);
    if (index == 0 || currentBank < 0)
    {
        currentBank = midiBank >= 0 ? midiBank : juce::jlimit (1, numBanks, (int) pBank->load()) - 1;
        playingBank.store (currentBank, std::memory_order_relaxed);
    }

    const auto state = banks[(size_t) currentBank].get (index);
    if (state != acidfilter::StepState::off)
        envelope.trigger (state == acidfilter::StepState::accent);
}

void AcidFilterAudioProcessor::stopSequencer()
{
    currentAbsStep = LLONG_MIN;
    stepTriggered = false;
    currentBank = -1;
    playingStep.store (-1, std::memory_order_relaxed);
}

void AcidFilterAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (! m.isNoteOn())
        return;
    const int note = m.getNoteNumber();
    if (note >= bankNoteBase && note < bankNoteBase + numBanks)
    {
        midiBank = note - bankNoteBase; // C-1..G-1 : banque A..H
        return;
    }
    noteOctaves = (float) (note - 60) / 12.0f; // KEY TRACK : C3 = cutoff tel quel
    if (currentSource == sourceMidi)
        envelope.trigger (m.getVelocity() >= accentVelocity);
}

//==============================================================================
void AcidFilterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (int b = 0; b < numBanks; ++b)
    {
        juce::ValueTree patternTree ("PATTERN");
        patternTree.setProperty ("bank", b, nullptr);
        for (int i = 0; i < acidfilter::maxSteps; ++i)
            patternTree.setProperty ("s" + juce::String (i), (int) banks[(size_t) b].get (i), nullptr);
        state.appendChild (patternTree, nullptr);
    }

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AcidFilterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType()))
        return;

    // Les anciennes sessions n'ont qu'un PATTERN (sans numéro) : il va dans la banque A.
    for (int c = state.getNumChildren(); --c >= 0;)
    {
        auto patternTree = state.getChild (c);
        if (! patternTree.hasType ("PATTERN"))
            continue;
        const int b = juce::jlimit (0, numBanks - 1, (int) patternTree.getProperty ("bank", 0));
        for (int i = 0; i < acidfilter::maxSteps; ++i)
            if (patternTree.hasProperty ("s" + juce::String (i)))
                banks[(size_t) b].set (i, (acidfilter::StepState) juce::jlimit (0, 2, (int) patternTree["s" + juce::String (i)]));
        state.removeChild (c, nullptr);
    }

    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

//==============================================================================
juce::AudioProcessorEditor* AcidFilterAudioProcessor::createEditor()
{
    return new ravie::ui::EditorShell<AcidFilterAudioProcessorEditor> (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AcidFilterAudioProcessor();
}
