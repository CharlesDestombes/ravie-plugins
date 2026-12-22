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
        "x1", "x2", "sclow", "schigh", "mix",
        "pumprate", "pumpx1", "pumpy1", "pumpx2", "pumpy2", "pumpx3", "pumpy3", "pumpx4", "pumpy4", "follow"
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
        addChoice (layout, id ("trig"), name ("Declencheur"), { "BANDE", "SIDECHAIN", "SIDECHAIN G", "SIDECHAIN D", "POMPE" }, 0);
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
    addChoice (layout, "pumprate", "Pompe vitesse", { "1/16", "1/8", "1/4", "1/2", "1/1" }, etau::PumpCurve::defaultRate);
    for (int k = 0; k < etau::PumpCurve::numPoints; ++k)
    {
        const auto n = juce::String (k + 1);
        addPercent (layout, "pumpx" + n, "Pompe point " + n + " position", etau::PumpCurve::defaults[(size_t) k].x);
        addPercent (layout, "pumpy" + n, "Pompe point " + n + " profondeur", etau::PumpCurve::defaults[(size_t) k].y);
    }
    addBool (layout, "follow", "Suiveur 303", false);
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
    pumpRate = apvts.getRawParameterValue ("pumprate");
    followParam = apvts.getRawParameterValue ("follow");
    for (int k = 0; k < etau::PumpCurve::numPoints; ++k)
    {
        pumpX[(size_t) k] = apvts.getRawParameterValue ("pumpx" + juce::String (k + 1));
        pumpY[(size_t) k] = apvts.getRawParameterValue ("pumpy" + juce::String (k + 1));
    }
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
    const int t = triggerOf (band);
    return b.bypass->load() < 0.5f && t >= trigSidechain && t <= trigSideRight;
}

bool EtauAudioProcessor::bandMissesSidechain (int band) const noexcept
{
    if (! bandWaitsForSidechain (band))
        return false;
    const int t = triggerOf (band);
    return t == trigSidechain ? sidechainSilent.load() : sideSilent[t == trigSideLeft ? 0 : 1].load();
}

etau::PumpCurve EtauAudioProcessor::readPumpCurve() const noexcept
{
    etau::PumpCurve c;
    for (size_t k = 0; k < c.points.size(); ++k)
        c.points[k] = { pumpX[k]->load(), pumpY[k]->load() };
    c.sort();
    return c;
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
        for (auto* s : { &b.activeS, &b.audibleS })
            s->reset (sr, 0.01);
        for (int t = 0; t < numTriggers; ++t)
        {
            b.source[(size_t) t].reset (sr, 0.01);
            b.source[(size_t) t].setCurrentAndTargetValue ((int) b.trigger->load() == t ? 1.0f : 0.0f);
        }
        b.thresholdS.setCurrentAndTargetValue (b.threshold->load());
        b.ratioS.setCurrentAndTargetValue (b.ratio->load());
        b.maxS.setCurrentAndTargetValue (b.maxReduction->load());
        b.gainS.setCurrentAndTargetValue (b.gain->load());
        b.activeS.setCurrentAndTargetValue (b.bypass->load() > 0.5f ? 0.0f : 1.0f);
        b.audibleS.setCurrentAndTargetValue (! solo || b.solo->load() > 0.5f ? 1.0f : 0.0f);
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
    for (size_t c = 0; c < 2; ++c)
    {
        sideSilentSamples[c] = scSilentSamples;
        sideSilent[c].store (true);
    }
    pumpCoef = 1.0f - ravie::dsp::smoothingCoef (0.003, sr);
    pumpPhaseShown.store (-1.0f);
    follower.prepare (sr);
    followCoef = 1.0f - ravie::dsp::smoothingCoef (0.03, sr / controlStep);
    following = peakFound = false;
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
    follower.reset();
    pumpLevel = 0.0f;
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
    float scPeak = 0.0f, sidePeak[2] = {};
    if (sc[0] != nullptr)
        for (size_t c = 0; c < 2; ++c)
        {
            const auto r = juce::FloatVectorOperations::findMinAndMax (sc[c], n);
            sidePeak[c] = juce::jmax (-r.getStart(), r.getEnd());
            scPeak = juce::jmax (scPeak, sidePeak[c]);
        }
    scSilentSamples = scPeak > 1.0e-4f ? 0 : juce::jmin (scSilentSamples + n, (int) (10.0 * sampleRate));
    sidechainSilent.store (scSilentSamples > (int) (2.0 * sampleRate), std::memory_order_relaxed); // les silences entre deux phrases ne comptent pas
    for (size_t c = 0; c < 2; ++c)
    {
        sideSilentSamples[c] = sidePeak[c] > 1.0e-4f ? 0 : juce::jmin (sideSilentSamples[c] + n, (int) (10.0 * sampleRate));
        sideSilent[c].store (sideSilentSamples[c] > (int) (2.0 * sampleRate), std::memory_order_relaxed);
    }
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
        for (int t = 0; t < numTriggers; ++t)
            b.source[(size_t) t].setTargetValue ((int) b.trigger->load() == t ? 1.0f : 0.0f);
    }

    // --- Pompe interne : la position vient d'Ableton à chaque bloc, elle ne peut donc pas dériver ---
    const auto pump = readPumpCurve();
    const int rate = juce::jlimit (0, etau::PumpCurve::numRates - 1, (int) pumpRate->load());
    double pumpPhase = etau::PumpCurve::phaseAt (host.ppq, rate);
    const double pumpStep = host.bpm / 60.0 / sampleRate / etau::PumpCurve::beats[rate];
    pumpPhaseShown.store (host.playing ? (float) pumpPhase : -1.0f, std::memory_order_relaxed);

    // --- Suiveur 303 ---
    const bool follow = followParam->load() > 0.5f;
    if (follow && ! following) // il part de la position réglée, et n'en bouge que s'il trouve un pic
    {
        follower.reset();
        peakFound = false;
    }
    following = follow;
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
            if (follow)
                peakFound = follower.findPeak (peakLog) || peakFound;
            if (follow && peakFound) // une octave autour du pic
            {
                x1Log += (peakLog - 0.5f - x1Log) * followCoef;
                x2Log += (peakLog + 0.5f - x2Log) * followCoef;
            }
            else
            {
                glide (x1Log, x1Target);
                glide (x2Log, x2Target);
            }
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
        if (follow)
            follower.push (0.5f * (inL + inR));
        const auto left = splitter.process (0, inL);
        const auto right = numCh > 1 ? splitter.process (1, inR) : left;

        // Niveau du sidechain, limité à la zone d'Écoute
        float scLevel = 0.0f, sideLevel[2] = {};
        if (sc[0] != nullptr)
            for (int c = 0; c < 2; ++c)
            {
                float s = sc[c][i];
                const float hp = scHighpass[(size_t) c].process (s).high; // les filtres tournent toujours : pas de saut quand on les active
                s = useScLow ? hp : s;
                const float lp = scLowpass[(size_t) c].process (s).low;
                sideLevel[c] = std::abs (useScHigh ? lp : s);
                scLevel = juce::jmax (scLevel, sideLevel[c]);
            }

        // Le lissage de 3 ms arrondit seulement le retour au début de la courbe et l'arrêt de la lecture
        pumpLevel += ((host.playing ? pump.at ((float) pumpPhase) : 0.0f) - pumpLevel) * pumpCoef;
        pumpPhase += pumpStep;
        if (pumpPhase >= 1.0)
            pumpPhase -= 1.0;

        float alignedL = 0.0f, alignedR = 0.0f, wetL = 0.0f, wetR = 0.0f;
        std::array<float, numBands> heard {};
        for (int b = 0; b < numBands; ++b)
        {
            auto& band = bands[(size_t) b];
            const float l = left[(size_t) b], r = right[(size_t) b];
            const float ownLevel = juce::jmax (std::abs (l), std::abs (r));
            const float threshold = band.thresholdS.getNextValue(), ratio = band.ratioS.getNextValue(), maxRed = band.maxS.getNextValue();
            const float levels[] = { ownLevel, scLevel, sideLevel[0], sideLevel[1] }; // dans l'ordre de Trigger
            float target = 0.0f, listened = 0.0f;
            for (int t = trigBand; t <= trigSideRight; ++t)
            {
                const float w = band.source[(size_t) t].getNextValue();
                if (w > 0.0f)
                    target += w * ravie::dsp::Compressor::staticReduction (gainToDb (levels[t]), threshold, ratio, maxRed);
                if (w > 0.5f)
                    listened = levels[t];
            }
            const float pumpPart = band.source[trigPump].getNextValue();
            const float active = band.activeS.getNextValue();
            float reduction = band.comp.process (target) * active;
            if (pumpPart > 0.0f) // la courbe est déjà un mouvement : ni attaque ni retour
                reduction = juce::jmin (maxRed, reduction + pumpPart * pumpLevel * maxRed * active);
            const float gain = dbToGain (band.gainS.getNextValue() * active - reduction);
            const float audible = band.audibleS.getNextValue();
            alignedL += l * audible;
            alignedR += r * audible;
            wetL += l * gain * audible;
            wetR += r * gain * audible;
            blockReduction[(size_t) b] = juce::jmax (blockReduction[(size_t) b], reduction);
            heard[(size_t) b] = active > 0.5f ? listened : 0.0f;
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

    // Baisse au milieu des 2-4 kHz, là où est la voix (pour le voyant de Larynx)
    if (bypassParam->load() < 0.5f && ! diff)
    {
        const auto w = ravie::dsp::ThreeBandSplitter::weightsAt (2828.0f, std::exp2 (x1Log), std::exp2 (x2Log));
        float left = 0.0f;
        for (size_t b = 0; b < (size_t) numBands; ++b)
            left += w[b] * dbToGain (-blockReduction[b]);
        const float cut = -gainToDb (1.0f + (left - 1.0f) * mixParam->load());
        if (cut > voiceZoneCut.load (std::memory_order_relaxed))
            voiceZoneCut.store (cut, std::memory_order_relaxed);
    }
}

void EtauAudioProcessor::timerCallback()
{
    applyAutoThresholdIfReady();
    larynxLink.publish (voiceZoneCut.exchange (0.0f)); // le plus fort depuis le dernier passage ; 0 si l'audio est arrêté
}

//==============================================================================
bool EtauAudioProcessor::applyAutoThresholdIfReady()
{
    if (! autoThreshold.isReady())
        return false;
    for (int b = 0; b < numBands; ++b)
    {
        const auto& band = bands[(size_t) b];
        if (band.bypass->load() > 0.5f || triggerOf (b) == trigPump) // la pompe n'a pas de seuil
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
