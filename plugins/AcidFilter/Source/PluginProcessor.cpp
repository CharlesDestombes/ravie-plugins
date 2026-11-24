#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>

namespace
{
constexpr int accentVelocity = 110;          // MIDI : vélocité >= 110 → accent
constexpr float envModOctaves = 5.0f;        // portée max de l'enveloppe sur le cutoff
constexpr float accentOctaves = 2.5f;        // portée du sweep d'accent
const double stepsPerQuarter[] = { 2.0, 4.0, 6.0, 8.0 };
} // namespace

const juce::StringArray AcidFilterAudioProcessor::rateChoices { "1/8", "1/16", "1/16T", "1/32" };
const juce::StringArray AcidFilterAudioProcessor::sourceChoices { "SEQ", "MIDI", "INPUT" };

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

    return layout;
}

//==============================================================================
AcidFilterAudioProcessor::AcidFilterAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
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
}

bool AcidFilterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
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

    for (auto& f : filters)
        f.prepare (sampleRate * 2.0);
    envelope.prepare (sampleRate);

    cutoffSmooth.reset (sampleRate, 0.02);
    cutoffSmooth.setCurrentAndTargetValue (pCutoff->load());
    for (auto* s : { &resoSmooth, &driveSmooth, &envModSmooth, &mixSmooth, &outputSmooth })
        s->reset (sampleRate, 0.02);
    resoSmooth.setCurrentAndTargetValue (pReso->load());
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
    const int source = juce::jlimit (0, 2, (int) pSource->load());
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
    const float sensGain = juce::Decibels::decibelsToGain (pSens->load() * 36.0f - 6.0f);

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
            else
            {
                if (seqActive)
                    runSequencer (blockStepPos + sampleIndex * stepsPerSample);
                env = envelope.tickTriggered();
            }
            const float accentCv = envelope.getAccentCv();

            // Fréquence de coupure modulée
            k = resonanceToK (resoSmooth.getNextValue());
            const float octaves = std::log2 (cutoffSmooth.getNextValue())
                                + envModSmooth.getNextValue() * envModOctaves * env
                                + accentCv * accentOctaves;
            fcInternal = juce::jlimit (20.0f, (float) sampleRate * 0.9f,
                                       std::exp2 (octaves) * cutoffCompensation (k));

            // Saturation : drive + un coup de plus sur les accents
            const float saturation = 1.0f + driveSmooth.getNextValue() * 7.0f + accentCv * 2.5f;
            const float gain = makeupGain (k) * std::sqrt (saturation);
            const float mix = mixSmooth.getNextValue();
            const float outGain = outputSmooth.getNextValue();

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& f = filters[(size_t) ch];
                f.setCutoff (fcInternal);
                f.setResonance (k);
                f.setSaturation (saturation);

                float* data = os.getChannelPointer ((size_t) ch);
                for (int j = 0; j < 2; ++j)
                {
                    const float dry = data[2 * i + j];
                    const float wet = std::tanh (f.process (dry) * gain); // écrêtage doux de sortie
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

    const auto state = pattern.get (index);
    if (state != acidfilter::StepState::off)
        envelope.trigger (state == acidfilter::StepState::accent);
}

void AcidFilterAudioProcessor::stopSequencer()
{
    currentAbsStep = LLONG_MIN;
    stepTriggered = false;
    playingStep.store (-1, std::memory_order_relaxed);
}

void AcidFilterAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (currentSource == sourceMidi && m.isNoteOn())
        envelope.trigger (m.getVelocity() >= accentVelocity);
}

//==============================================================================
void AcidFilterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree patternTree ("PATTERN");
    for (int i = 0; i < acidfilter::maxSteps; ++i)
        patternTree.setProperty ("s" + juce::String (i), (int) pattern.get (i), nullptr);
    state.appendChild (patternTree, nullptr);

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

    if (auto patternTree = state.getChildWithName ("PATTERN"); patternTree.isValid())
    {
        for (int i = 0; i < acidfilter::maxSteps; ++i)
            if (patternTree.hasProperty ("s" + juce::String (i)))
                pattern.set (i, (acidfilter::StepState) juce::jlimit (0, 2, (int) patternTree["s" + juce::String (i)]));
        state.removeChild (patternTree, nullptr);
    }

    apvts.replaceState (state);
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
