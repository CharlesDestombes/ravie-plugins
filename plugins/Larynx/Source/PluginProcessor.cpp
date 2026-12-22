#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/EditorShell.h>
#include <ravie/ui/ParamHelpers.h>

namespace
{
/** Réglages chargés par un preset : ni la Sortie, ni le Calibrage (il dépend de la voix), ni les boutons d'écoute, ni THROW. */
constexpr const char* presetIds[] = { "clean", "deess", "level", "dirt", "grain", "air", "mix" };
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout LarynxAudioProcessor::createParameterLayout()
{
    using namespace ravie::ui::param;
    Layout layout;
    addPercent (layout, "clean", "Clean", 0.40f);
    addPercent (layout, "deess", "De-ess", 0.30f);
    addPercent (layout, "level", "Level", 0.40f);
    addPercent (layout, "dirt", "Dirt", 0.10f);
    addPercent (layout, "air", "Air", 0.25f);
    addChoice (layout, "grain", "Grain", { "CHAUD", "CRUNCH", "GABBER" }, larynx::warm);
    addPercent (layout, "mix", "Mix", 1.0f);
    addDb (layout, "output", "Sortie", -24.0f, 12.0f, 0.0f);
    addDb (layout, "calib", "Calibrage", -larynx::Calibrator::maxTrimDb, larynx::Calibrator::maxTrimDb, 0.0f);
    addBool (layout, "bypass", "Bypass volume egal", false);
    addBool (layout, "diff", "Difference", false);
    addBool (layout, "throw", "Throw", false);
    addChoice (layout, "throwtime", "Throw temps", { "1/8", "1/4", "1/4 POINTE" }, 1);
    add (layout, "throwfb", "Throw repetitions", { 0.0f, 0.9f }, 0.45f, percentText, [] (const juce::String& t) { return numberIn (t) * 0.01f; });
    addDb (layout, "throwlevel", "Throw niveau", -24.0f, 6.0f, -6.0f);
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& LarynxAudioProcessor::factoryPresets()
{
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "VOIX BRUTE", { { "clean", 0.40f }, { "deess", 0.30f }, { "level", 0.50f }, { "dirt", 0.10f }, { "air", 0.30f }, { "grain", larynx::warm } } },
        { "ACAPELLA RAP", { { "clean", 0.30f }, { "deess", 0.15f }, { "level", 0.15f }, { "dirt", 0.10f }, { "air", 0.10f }, { "grain", larynx::warm } } },
        { "HARDCORE", { { "clean", 0.60f }, { "deess", 0.40f }, { "level", 0.80f }, { "dirt", 0.70f }, { "air", 0.25f }, { "grain", larynx::gabber } } },
        { "TRANCE", { { "clean", 0.45f }, { "deess", 0.45f }, { "level", 0.50f }, { "dirt", 0.05f }, { "air", 0.65f }, { "grain", larynx::warm } } },
    };
    return presets;
}

const juce::String LarynxAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void LarynxAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPresetTo (apvts, p[(size_t) index], presetIds);
    presetIndex.store (index);
}

LarynxAudioProcessor::LarynxAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    cleanParam = raw ("clean");
    deessParam = raw ("deess");
    levelParam = raw ("level");
    dirtParam = raw ("dirt");
    airParam = raw ("air");
    grainParam = raw ("grain");
    trimParam = raw ("calib");
    mixParam = raw ("mix");
    outputParam = raw ("output");
    bypassParam = raw ("bypass");
    diffParam = raw ("diff");
    throwParam = raw ("throw");
    throwTime = raw ("throwtime");
    throwFeedback = raw ("throwfb");
    throwLevel = raw ("throwlevel");
    larynx::GrainLoudness::get(); // la table se calcule ici, pas sur le fil audio
    startTimerHz (10);
}

bool LarynxAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

larynx::VoiceChain::Settings LarynxAudioProcessor::readSettings() const noexcept
{
    larynx::VoiceChain::Settings s;
    s.clean = cleanParam->load();
    s.deess = deessParam->load();
    s.level = levelParam->load();
    s.dirt = dirtParam->load();
    s.air = airParam->load();
    s.grain = juce::jlimit (0, larynx::numGrains - 1, (int) grainParam->load());
    s.trimDb = trimParam->load();
    return s;
}

void LarynxAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = juce::jmax (16, samplesPerBlock);
    chain.prepare (sr, maxBlock, readSettings());
    latency = chain.getLatency();
    setLatencySamples (latency);
    bypassDelay.prepare (2, latency);
    throwDelay.prepare (sr, maxBlock);
    for (auto& w : wet)
        w.assign ((size_t) maxBlock, 0.0f);
    for (auto& d : dryLine)
        d.assign ((size_t) latency + 1, 0.0f);
    dryPos = 0;
    compare.prepare (sr, bypassParam->load() > 0.5f, diffParam->load() > 0.5f);
    calibrator.prepare (sr);
    mixS.reset (sr, 0.03);
    mixS.setCurrentAndTargetValue (mixParam->load());
    outS.reset (sr, 0.03);
    outS.setCurrentAndTargetValue (ravie::dsp::dbToGain (outputParam->load()));
    inMeter.prepare (sr);
    outMeter.prepare (sr);
    essShown.store (0.0f);
    levelShown.store (0.0f);
}

void LarynxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    bypassDelay.record (buffer, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, buffer.getNumChannels(), getMainBusNumOutputChannels());
    if (n == 0 || numCh == 0 || wet[0].empty())
        return;
    chain.setTargets (readSettings());
    mixS.setTargetValue (mixParam->load());
    outS.setTargetValue (ravie::dsp::dbToGain (outputParam->load()));
    const bool diff = diffParam->load() > 0.5f;
    compare.setModes (bypassParam->load() > 0.5f, diff, diff);
    throwSettings.held = throwParam->load() > 0.5f;
    throwSettings.time = (int) throwTime->load();
    throwSettings.feedback = throwFeedback->load();
    throwSettings.levelDb = throwLevel->load();
    throwSettings.grain = juce::jlimit (0, larynx::numGrains - 1, (int) grainParam->load());
    throwSettings.bpm = ravie::ui::HostPosition::read (getPlayHead()).bpm;
    for (int start = 0; start < n; start += maxBlock)
        processChunk (buffer.getWritePointer (0, start), numCh > 1 ? buffer.getWritePointer (1, start) : nullptr, numCh, juce::jmin (maxBlock, n - start));
}

void LarynxAudioProcessor::processChunk (float* left, float* right, int numCh, int n)
{
    float inPeak = 0.0f, outPeak = 0.0f;
    const bool calibrating = calibrator.isListening();
    for (int i = 0; i < n; ++i)
    {
        const float l = left[i], r = numCh > 1 ? right[i] : l;
        wet[0][(size_t) i] = l;
        wet[1][(size_t) i] = r;
        if (calibrating)
            calibrator.listen (l, r);
        inPeak = juce::jmax (inPeak, std::abs (l), std::abs (r));
        inTap.push (0.5f * (l + r));
    }
    float* w[2] = { wet[0].data(), wet[1].data() };
    chain.process (w, n);
    throwDelay.process (w, n, throwSettings);

    bool broken = false;
    for (int i = 0; i < n; ++i)
    {
        // Son d'origine recalé sur la latence du suréchantillonnage
        dryLine[0][(size_t) dryPos] = left[i];
        dryLine[1][(size_t) dryPos] = numCh > 1 ? right[i] : left[i];
        dryPos = (dryPos + 1) % (latency + 1);
        const float dryL = dryLine[0][(size_t) dryPos], dryR = dryLine[1][(size_t) dryPos];
        const float mix = mixS.getNextValue(), out = outS.getNextValue();
        float oL = (dryL + (w[0][i] - dryL) * mix) * out;
        float oR = (dryR + (w[1][i] - dryR) * mix) * out;
        compare.process (dryL, dryR, dryL, dryR, out, oL, oR);
        if (! std::isfinite (oL + oR))
        {
            broken = true;
            oL = oR = 0.0f;
        }
        left[i] = oL;
        if (numCh > 1)
            right[i] = oR;
        outPeak = juce::jmax (outPeak, std::abs (oL), std::abs (oR));
        outTap.push (0.5f * (oL + oR));
    }
    if (broken) // entrée cassée : on repart propre au lieu de rester muet
    {
        chain.reset();
        throwDelay.reset();
        compare.prepare (sampleRate, bypassParam->load() > 0.5f, diffParam->load() > 0.5f);
        for (auto& d : dryLine)
            std::fill (d.begin(), d.end(), 0.0f);
    }

    if (inPeak > voicePeak.load (std::memory_order_relaxed))
        voicePeak.store (inPeak, std::memory_order_relaxed);
    inMeter.push (inPeak, n);
    outMeter.push (outPeak, n);
    const float fall = 40.0f * (float) n / (float) sampleRate;
    essShown.store (juce::jmax (chain.essReduction, essShown.load (std::memory_order_relaxed) - fall), std::memory_order_relaxed);
    levelShown.store (juce::jmax (chain.levelReduction, levelShown.load (std::memory_order_relaxed) - fall), std::memory_order_relaxed);
}

//==============================================================================
void LarynxAudioProcessor::timerCallback()
{
    applyCalibrationIfReady();
    // Une voix faible mais calibrée compte aussi : on la juge après le Calibrage
    const float voiceDb = ravie::dsp::gainToDb (voicePeak.exchange (0.0f)) + trimParam->load();
    light.update (ravie::etaulink::current(), voiceDb > -40.0f);
}

bool LarynxAudioProcessor::applyCalibrationIfReady()
{
    if (! calibrator.isReady())
        return false;
    if (auto* p = apvts.getParameter ("calib"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (calibrator.recommendedTrim()));
        p->endChangeGesture();
    }
    calibrator.cancel();
    return true;
}

void LarynxAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void LarynxAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    cancelCalibration();
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* LarynxAudioProcessor::createEditor() { return new ravie::ui::EditorShell<LarynxAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LarynxAudioProcessor(); }
