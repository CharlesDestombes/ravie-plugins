#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/ParamHelpers.h>

using ravie::dsp::dbToGain;
using ravie::dsp::gainToDb;

namespace
{
const char* const bandPrefix[] = { "lo", "mid", "hi" };
const char* const bandNames[] = { "Graves", "Mediums", "Aigus" };
constexpr int controlStep = 16; // les coupures bougent tous les 16 échantillons
constexpr double noteBeats[] = { 0.0, 0.125, 0.25, 0.5, 1.0 }; // MS, 1/32, 1/16, 1/8, 1/4

/** Réglages chargés par un preset : tout sauf la Sortie, le bypass et la Différence, qui servent à comparer. */
const std::vector<const char*>& presetIds()
{
    static const std::vector<const char*> ids {
        "lotrig", "lothresh", "loratio", "loattack", "lorelease", "losync", "lomax", "logain", "losolo", "lobypass",
        "midtrig", "midthresh", "midratio", "midattack", "midrelease", "midsync", "midmax", "midgain", "midsolo", "midbypass",
        "hitrig", "hithresh", "hiratio", "hiattack", "hirelease", "hisync", "himax", "higain", "hisolo", "hibypass",
        "x1", "x2", "sclow", "schigh", "mix"
    };
    return ids;
}
} // namespace

juce::String EtauAudioProcessor::bandParam (int band, const char* name) { return juce::String (bandPrefix[band]) + name; }

juce::AudioProcessorValueTreeState::ParameterLayout EtauAudioProcessor::createParameterLayout()
{
    using namespace ravie::ui::param;
    Layout layout;
    for (int b = 0; b < numBands; ++b)
    {
        auto id = [b] (const char* n) { return bandParam (b, n); };
        auto name = [b] (const char* n) { return juce::String (bandNames[b]) + " " + n; };
        // Les trois dernières places sont réservées à la V2 : la position de SIDECHAIN dans la liste ne
        // bougera donc pas, et l'automation faite avec la V1 restera juste.
        addChoice (layout, id ("trig"), name ("Declencheur"), { "BANDE", "SIDECHAIN", "RESERVE 1", "RESERVE 2", "RESERVE 3" }, 0);
        addDb (layout, id ("thresh"), name ("Seuil"), -60.0f, 0.0f, -20.0f);
        add (layout, id ("ratio"), name ("Ratio"), skewed (1.0f, 20.0f, 4.0f), 2.0f, [] (float v) { return juce::String (v, v < 10.0f ? 1 : 0) + ":1"; },
             [] (const juce::String& t) { return numberIn (t.upToFirstOccurrenceOf (":", false, false)); });
        addMs (layout, id ("attack"), name ("Attaque"), 0.1f, 100.0f, 8.0f, 10.0f);
        addMs (layout, id ("release"), name ("Retour"), 10.0f, 1000.0f, 150.0f, 150.0f);
        addChoice (layout, id ("sync"), name ("Retour tempo"), { "MS", "1/32", "1/16", "1/8", "1/4" }, 0);
        add (layout, id ("max"), name ("Reduction max"), { 0.0f, 24.0f }, 12.0f, [] (float v) { return juce::String (v, 1) + " dB"; });
        addDb (layout, id ("gain"), name ("Gain"), -12.0f, 12.0f, 0.0f);
        addBool (layout, id ("solo"), name ("Solo"), false);
        addBool (layout, id ("bypass"), name ("Bypass"), false);
    }
    addHz (layout, "x1", "Coupure 1", 40.0f, 3000.0f, 200.0f);
    addHz (layout, "x2", "Coupure 2", 500.0f, 16000.0f, 4000.0f);
    addHz (layout, "sclow", "Ecoute bas", 20.0f, 20000.0f, 20.0f, [] (float v) { return v <= 20.5f ? juce::String ("TOUT") : hzText (v); });
    addHz (layout, "schigh", "Ecoute haut", 20.0f, 20000.0f, 20000.0f, [] (float v) { return v >= 19500.0f ? juce::String ("TOUT") : hzText (v); });
    addPercent (layout, "mix", "Mix", 1.0f);
    addDb (layout, "output", "Sortie", -24.0f, 12.0f, 0.0f);
    addBool (layout, "bypass", "Bypass volume egal", false);
    addBool (layout, "diff", "Difference", false);
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& EtauAudioProcessor::factoryPresets()
{
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "PLACE A LA VOIX", { { "x1", 2000 }, { "x2", 4000 }, { "lobypass", 1 }, { "hibypass", 1 },
                               { "midtrig", trigSidechain }, { "midthresh", -30 }, { "midratio", 4 }, { "midmax", 3 }, { "midattack", 10 }, { "midrelease", 150 } } },
        { "KICK / BASSE", { { "x1", 150 }, { "midbypass", 1 }, { "hibypass", 1 },
                            { "lotrig", trigSidechain }, { "lothresh", -24 }, { "loratio", 10 }, { "lomax", 9 }, { "loattack", 1 }, { "lorelease", 100 } } },
        { "DOMPTER LA 303", { { "x1", 1000 }, { "x2", 4000 }, { "lobypass", 1 }, { "hibypass", 1 },
                              { "midthresh", -24 }, { "midratio", 4 }, { "midmax", 6 }, { "midattack", 5 }, { "midrelease", 80 } } },
        { "COLLER LE BUS", { { "loratio", 2 }, { "midratio", 2 }, { "hiratio", 2 }, { "lomax", 2 }, { "midmax", 2 }, { "himax", 2 },
                             { "loattack", 30 }, { "midattack", 30 }, { "hiattack", 30 }, { "lorelease", 200 }, { "midrelease", 200 }, { "hirelease", 200 },
                             { "lothresh", -18 }, { "midthresh", -22 }, { "hithresh", -28 } } },
    };
    return presets;
}

const juce::String EtauAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void EtauAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    cancelAutoThreshold(); // l'écoute en cours ne correspond plus aux réglages
    ravie::ui::applyFactoryPresetTo (apvts, p[(size_t) index], presetIds());
    presetIndex.store (index);
}

EtauAudioProcessor::EtauAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (int b = 0; b < numBands; ++b)
    {
        auto& band = bands[(size_t) b];
        auto raw = [this, b] (const char* n) { return apvts.getRawParameterValue (bandParam (b, n)); };
        band.trigger = raw ("trig");
        band.threshold = raw ("thresh");
        band.ratio = raw ("ratio");
        band.attack = raw ("attack");
        band.release = raw ("release");
        band.sync = raw ("sync");
        band.maxReduction = raw ("max");
        band.gain = raw ("gain");
        band.solo = raw ("solo");
        band.bypass = raw ("bypass");
    }
    x1Param = apvts.getRawParameterValue ("x1");
    x2Param = apvts.getRawParameterValue ("x2");
    listenLow = apvts.getRawParameterValue ("sclow");
    listenHigh = apvts.getRawParameterValue ("schigh");
    mixParam = apvts.getRawParameterValue ("mix");
    outputParam = apvts.getRawParameterValue ("output");
    bypassParam = apvts.getRawParameterValue ("bypass");
    diffParam = apvts.getRawParameterValue ("diff");
    startTimerHz (10);
}

bool EtauAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if ((out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) || layouts.getMainInputChannelSet() != out)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        return sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo();
    }
    return true;
}

bool EtauAudioProcessor::anySolo() const noexcept
{
    return std::any_of (bands.begin(), bands.end(), [] (const Band& b) { return b.solo->load() > 0.5f; });
}

bool EtauAudioProcessor::bandWaitsForSidechain (int band) const noexcept
{
    const auto& b = bands[(size_t) band];
    return b.bypass->load() < 0.5f && (int) b.trigger->load() == trigSidechain;
}

void EtauAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    splitter.prepare (sr);
    freqCoef = 1.0f - ravie::dsp::smoothingCoef (0.015, sr / controlStep);
    x2Log = std::log2 (x2Param->load());
    x1Log = std::log2 (limitLowCrossover (x1Param->load(), x2Param->load()));
    listenLowLog = std::log2 (listenLow->load());
    listenHighLog = std::log2 (listenHigh->load());

    const bool solo = anySolo();
    for (auto& b : bands)
    {
        b.comp.prepare (sr);
        for (auto* s : { &b.thresholdS, &b.ratioS, &b.maxS, &b.gainS })
            s->reset (sr, 0.02);
        for (auto* s : { &b.activeS, &b.audibleS, &b.fromSidechain })
            s->reset (sr, 0.01);
        b.thresholdS.setCurrentAndTargetValue (b.threshold->load());
        b.ratioS.setCurrentAndTargetValue (b.ratio->load());
        b.maxS.setCurrentAndTargetValue (b.maxReduction->load());
        b.gainS.setCurrentAndTargetValue (b.gain->load());
        b.activeS.setCurrentAndTargetValue (b.bypass->load() > 0.5f ? 0.0f : 1.0f);
        b.audibleS.setCurrentAndTargetValue (! solo || b.solo->load() > 0.5f ? 1.0f : 0.0f);
        b.fromSidechain.setCurrentAndTargetValue ((int) b.trigger->load() == trigSidechain ? 1.0f : 0.0f);
    }
    mixS.reset (sr, 0.03);
    mixS.setCurrentAndTargetValue (mixParam->load());
    outS.reset (sr, 0.03);
    outS.setCurrentAndTargetValue (dbToGain (outputParam->load()));
    for (auto* m : { &inMeter, &outMeter, &sidechainMeter })
        m->prepare (sr);
    autoThreshold.prepare (sr);
    scSilentSamples = (int) (10.0 * sr);
    sidechainSilent.store (true);
    resetAudio();
}

void EtauAudioProcessor::resetAudio()
{
    splitter.reset();
    for (auto& b : bands)
        b.comp.reset();
    for (int c = 0; c < 2; ++c)
    {
        scHighpass[(size_t) c].reset();
        scLowpass[(size_t) c].reset();
    }
    compare.prepare (sampleRate, bypassParam->load() > 0.5f, diffParam->load() > 0.5f);
}

void EtauAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples();
    auto mainIn = getBusBuffer (buffer, true, 0);
    const int numCh = juce::jmin (2, mainIn.getNumChannels(), getMainBusNumOutputChannels());
    if (n == 0 || numCh == 0)
        return;
    float* io[2] = { buffer.getWritePointer (0), buffer.getWritePointer (numCh > 1 ? 1 : 0) };

    // --- Sidechain ---
    const float* sc[2] = { nullptr, nullptr };
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        if (scBus.getNumChannels() > 0)
        {
            sc[0] = scBus.getReadPointer (0);
            sc[1] = scBus.getReadPointer (scBus.getNumChannels() > 1 ? 1 : 0);
        }
    }
    float scPeak = 0.0f;
    if (sc[0] != nullptr)
        for (const float* p : sc)
        {
            const auto r = juce::FloatVectorOperations::findMinAndMax (p, n);
            scPeak = juce::jmax (scPeak, -r.getStart(), r.getEnd());
        }
    scSilentSamples = scPeak > 1.0e-4f ? 0 : juce::jmin (scSilentSamples + n, (int) (10.0 * sampleRate));
    sidechainSilent.store (scSilentSamples > (int) (2.0 * sampleRate), std::memory_order_relaxed); // les silences entre deux phrases ne comptent pas
    sidechainMeter.push (scPeak, n);

    // --- Réglages du bloc ---
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    lastBpm.store (host.bpm, std::memory_order_relaxed);
    const bool solo = anySolo();
    for (auto& b : bands)
    {
        const int sync = juce::jlimit (0, 4, (int) b.sync->load());
        const float releaseMs = sync == 0 ? b.release->load() : (float) (noteBeats[sync] * 60000.0 / host.bpm);
        b.comp.setTimes (b.attack->load(), releaseMs);
        b.thresholdS.setTargetValue (b.threshold->load());
        b.ratioS.setTargetValue (b.ratio->load());
        b.maxS.setTargetValue (b.maxReduction->load());
        b.gainS.setTargetValue (b.gain->load());
        b.activeS.setTargetValue (b.bypass->load() > 0.5f ? 0.0f : 1.0f);
        b.audibleS.setTargetValue (! solo || b.solo->load() > 0.5f ? 1.0f : 0.0f);
        b.fromSidechain.setTargetValue ((int) b.trigger->load() == trigSidechain ? 1.0f : 0.0f);
    }
    mixS.setTargetValue (mixParam->load());
    outS.setTargetValue (dbToGain (outputParam->load()));
    const bool diff = diffParam->load() > 0.5f;
    compare.setModes (bypassParam->load() > 0.5f, diff, solo || diff);

    const float x2Target = std::log2 (x2Param->load());
    const float x1Target = std::log2 (limitLowCrossover (x1Param->load(), x2Param->load()));
    const float scLow = listenLow->load(), scHigh = listenHigh->load();
    const float scLowTarget = std::log2 (scLow), scHighTarget = std::log2 (scHigh);
    const bool useScLow = scLow > 20.5f, useScHigh = scHigh < 19500.0f;
    const bool learning = autoThreshold.isListening();
    auto glide = [this] (float& v, float target)
    {
        v += (target - v) * freqCoef;
        if (std::abs (target - v) < 1.0e-4f)
            v = target;
    };

    std::array<float, numBands> blockReduction {};
    float inPeak = 0.0f, outPeak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        if (i % controlStep == 0)
        {
            glide (x1Log, x1Target);
            glide (x2Log, x2Target);
            splitter.setFrequencies (std::exp2 (x1Log), std::exp2 (x2Log));
            glide (listenLowLog, scLowTarget);
            glide (listenHighLog, scHighTarget);
            for (int c = 0; c < 2; ++c)
            {
                scHighpass[(size_t) c].set (sampleRate, std::exp2 (listenLowLog), 0.7071);
                scLowpass[(size_t) c].set (sampleRate, std::exp2 (listenHighLog), 0.7071);
            }
        }

        const float inL = io[0][i], inR = numCh > 1 ? io[1][i] : inL;
        const auto left = splitter.process (0, inL);
        const auto right = numCh > 1 ? splitter.process (1, inR) : left;

        // Niveau du sidechain, limité à la zone d'Écoute
        float scLevel = 0.0f;
        if (sc[0] != nullptr)
            for (int c = 0; c < 2; ++c)
            {
                float s = sc[c][i];
                const float hp = scHighpass[(size_t) c].process (s).high; // les filtres tournent toujours : pas de saut quand on les active
                s = useScLow ? hp : s;
                const float lp = scLowpass[(size_t) c].process (s).low;
                scLevel = juce::jmax (scLevel, std::abs (useScHigh ? lp : s));
            }

        float alignedL = 0.0f, alignedR = 0.0f, wetL = 0.0f, wetR = 0.0f;
        std::array<float, numBands> heard {};
        for (int b = 0; b < numBands; ++b)
        {
            auto& band = bands[(size_t) b];
            const float l = left[(size_t) b], r = right[(size_t) b];
            const float ownLevel = juce::jmax (std::abs (l), std::abs (r));
            const float threshold = band.thresholdS.getNextValue(), ratio = band.ratioS.getNextValue(), maxRed = band.maxS.getNextValue();
            const float w = band.fromSidechain.getNextValue();
            float target = 0.0f;
            if (w < 1.0f)
                target += (1.0f - w) * ravie::dsp::Compressor::staticReduction (gainToDb (ownLevel), threshold, ratio, maxRed);
            if (w > 0.0f)
                target += w * ravie::dsp::Compressor::staticReduction (gainToDb (scLevel), threshold, ratio, maxRed);
            const float active = band.activeS.getNextValue();
            const float reduction = band.comp.process (target) * active;
            const float gain = dbToGain (band.gainS.getNextValue() * active - reduction);
            const float audible = band.audibleS.getNextValue();
            alignedL += l * audible;
            alignedR += r * audible;
            wetL += l * gain * audible;
            wetR += r * gain * audible;
            blockReduction[(size_t) b] = juce::jmax (blockReduction[(size_t) b], reduction);
            heard[(size_t) b] = active > 0.5f ? (w > 0.5f ? scLevel : ownLevel) : 0.0f;
        }
        if (learning)
            autoThreshold.listen (heard);

        const float mix = mixS.getNextValue(), out = outS.getNextValue();
        float oL = (alignedL + (wetL - alignedL) * mix) * out;
        float oR = (alignedR + (wetR - alignedR) * mix) * out;
        compare.process (inL, inR, alignedL, alignedR, out, oL, oR);
        if (! std::isfinite (oL + oR)) // entrée cassée : on repart propre au lieu de rester muet
        {
            resetAudio();
            oL = oR = 0.0f;
        }
        io[0][i] = oL;
        if (numCh > 1)
            io[1][i] = oR;

        inPeak = juce::jmax (inPeak, std::abs (inL), std::abs (inR));
        outPeak = juce::jmax (outPeak, std::abs (oL), std::abs (oR));
        inTap.push (0.5f * (inL + inR));
        outTap.push (0.5f * (oL + oR));
    }

    inMeter.push (inPeak, n);
    outMeter.push (outPeak, n);
    const float fall = 40.0f * (float) n / (float) sampleRate; // l'aiguille retombe de 40 dB/s
    for (int b = 0; b < numBands; ++b)
        reductionShown[(size_t) b].store (juce::jmax (blockReduction[(size_t) b], reductionShown[(size_t) b].load (std::memory_order_relaxed) - fall), std::memory_order_relaxed);
    crossLowShown.store (std::exp2 (x1Log), std::memory_order_relaxed);
    crossHighShown.store (std::exp2 (x2Log), std::memory_order_relaxed);
}

//==============================================================================
bool EtauAudioProcessor::applyAutoThresholdIfReady()
{
    if (! autoThreshold.isReady())
        return false;
    for (int b = 0; b < numBands; ++b)
    {
        const auto& band = bands[(size_t) b];
        if (band.bypass->load() > 0.5f)
            continue;
        const int sync = juce::jlimit (0, 4, (int) band.sync->load());
        const float releaseMs = sync == 0 ? band.release->load() : (float) (noteBeats[sync] * 60000.0 / lastBpm.load());
        const float t = autoThreshold.thresholdFor (b, band.threshold->load(), band.ratio->load(), band.maxReduction->load(), band.attack->load(), releaseMs);
        if (auto* p = apvts.getParameter (bandParam (b, "thresh")))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (t));
            p->endChangeGesture();
        }
    }
    autoThreshold.cancel();
    return true;
}

void EtauAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void EtauAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    cancelAutoThreshold();
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* EtauAudioProcessor::createEditor() { return new ravie::ui::EditorShell<EtauAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EtauAudioProcessor(); }
