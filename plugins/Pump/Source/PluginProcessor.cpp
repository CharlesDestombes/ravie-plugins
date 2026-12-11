#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>

namespace
{
const juce::StringArray rateChoices { "1/16", "1/8", "1/4", "1/2", "1 BAR" };
const double rateBeatsTable[] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
constexpr float maxLookaheadMs = 10.0f;

float coefFor (float ms, double sr) noexcept { return ms <= 0.0f ? 0.0f : std::exp (-1.0f / (ms * 0.001f * (float) sr)); }

/** Courbe d'usine associée à chaque réglage d'usine (index dans DuckCurve::presetNames). */
const int presetCurves[] = { 0, 0, 0, 1, 0, 0, 0, 3, 0, 0, 2, 0 };
} // namespace

double PumpAudioProcessor::rateBeats (int index) noexcept { return rateBeatsTable[juce::jlimit (0, 4, index)]; }

float PumpAudioProcessor::gainComputer (float levelDb, float threshold, float ratio, float knee) noexcept
{
    const float over = levelDb - threshold;
    const float slope = 1.0f / juce::jmax (1.0f, ratio) - 1.0f; // <= 0
    if (knee > 0.0f && 2.0f * std::abs (over) <= knee)
    {
        const float x = over + 0.5f * knee;
        return slope * x * x / (2.0f * knee);
    }
    return over > 0.0f ? slope * over : 0.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout PumpAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto decibels = [] (float v) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; };
    auto ms = [] (float v) { return v < 10.0f ? String (v, v < 1.0f ? 2 : 1) + " ms" : String (roundToInt (v)) + " ms"; };
    auto hz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    auto skewed = [] (float lo, float hi, float centre)
    {
        NormalisableRange<float> r { lo, hi };
        r.setSkewForCentre (centre);
        return r;
    };

    // Compresseur
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "source", 1 }, "Source", StringArray { "AUTO", "INPUT", "SIDECHAIN" }, 0));
    floatParam ("thresh", "Threshold", { -60.0f, 0.0f }, -20.0f, decibels);
    floatParam ("ratio", "Ratio", skewed (1.0f, 20.0f, 4.0f), 4.0f, [] (float v) { return v >= 19.95f ? String ("LIMIT") : String (v, v < 10.0f ? 1 : 0) + ":1"; });
    floatParam ("attack", "Attack", skewed (0.05f, 100.0f, 8.0f), 5.0f, ms);
    floatParam ("release", "Release", skewed (10.0f, 1000.0f, 150.0f), 150.0f, ms);
    floatParam ("knee", "Knee", { 0.0f, 24.0f }, 6.0f, [] (float v) { return String (v, 1) + " dB"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "detect", 1 }, "Detection", StringArray { "PEAK", "RMS" }, 0));
    floatParam ("lookahead", "Lookahead", { 0.0f, maxLookaheadMs }, 0.0f, [] (float v) { return v < 0.05f ? String ("OFF") : String (v, 1) + " ms"; });
    floatParam ("makeup", "Makeup", { -12.0f, 24.0f }, 0.0f, decibels);
    // Filtre de détection
    floatParam ("hpf", "Detector HPF", skewed (20.0f, 1000.0f, 120.0f), 20.0f, [hz] (float v) { return v <= 20.5f ? String ("OFF") : hz (v); });
    floatParam ("lpf", "Detector LPF", skewed (60.0f, 20000.0f, 1500.0f), 20000.0f, [hz] (float v) { return v >= 19900.0f ? String ("OFF") : hz (v); });
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "listen", 1 }, "Listen Detector", false));
    // Ducking dessiné
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "trig", 1 }, "Duck Trigger", StringArray { "OFF", "TEMPO", "MIDI", "KICK" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Duck Rate", rateChoices, 2));
    floatParam ("depth", "Duck Depth", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("sens", "Kick Threshold", { -60.0f, 0.0f }, -24.0f, decibels);
    // Multibande
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "mband", 1 }, "Multiband", false));
    floatParam ("xlow", "Low / Mid", skewed (40.0f, 500.0f, 150.0f), 120.0f, hz);
    floatParam ("xhigh", "Mid / High", skewed (800.0f, 12000.0f, 3000.0f), 2500.0f, hz);
    floatParam ("alow", "Low Amount", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("amid", "Mid Amount", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("ahigh", "High Amount", { 0.0f, 1.0f }, 1.0f, percent);
    // Sortie
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, decibels);
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& PumpAudioProcessor::factoryPresets()
{
    // source : 0 AUTO, 1 INPUT, 2 SIDECHAIN    trig : 0 OFF, 1 TEMPO, 2 MIDI, 3 KICK    rate : 0 1/16, 1 1/8, 2 1/4, 3 1/2, 4 1 BAR
    // La courbe dessinée associée est dans presetCurves.
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "KICK SIDECHAIN", { { "source", 2 }, { "thresh", -32 }, { "ratio", 10 }, { "attack", 0.3f }, { "release", 160 }, { "knee", 4 }, { "lpf", 180 } } },
        { "PUMP 1/4", { { "trig", 1 }, { "ratio", 1 }, { "rate", 2 }, { "depth", 1.0f } } },
        { "HARD CUT", { { "trig", 1 }, { "ratio", 1 }, { "rate", 2 }, { "depth", 1.0f } } },
        { "BASS ONLY", { { "trig", 1 }, { "ratio", 1 }, { "rate", 2 }, { "mband", 1 }, { "alow", 1.0f }, { "amid", 0.25f }, { "ahigh", 0.0f }, { "xlow", 150 } } },
        { "KICK TRIGGER", { { "trig", 3 }, { "source", 0 }, { "ratio", 1 }, { "rate", 2 }, { "sens", -24 }, { "lpf", 150 } } },
        { "MIDI DUCK", { { "trig", 2 }, { "ratio", 1 }, { "rate", 2 } } },
        { "PSY ROLL", { { "trig", 1 }, { "ratio", 1 }, { "rate", 0 }, { "depth", 0.85f }, { "mband", 1 }, { "alow", 1.0f }, { "amid", 0.4f }, { "ahigh", 0.0f }, { "xlow", 180 } } },
        { "BUS GLUE", { { "thresh", -18 }, { "ratio", 2 }, { "attack", 30 }, { "release", 300 }, { "knee", 12 }, { "detect", 1 }, { "makeup", 2 }, { "hpf", 80 } } },
        { "NY PARALLEL", { { "thresh", -36 }, { "ratio", 10 }, { "attack", 1 }, { "release", 80 }, { "knee", 3 }, { "makeup", 14 }, { "mix", 0.4f } } },
        { "SLOW BREATH", { { "trig", 1 }, { "ratio", 1 }, { "rate", 3 }, { "depth", 0.7f } } },
        { "PEAK CATCH", { { "thresh", -6 }, { "ratio", 20 }, { "attack", 0.05f }, { "release", 60 }, { "knee", 0 }, { "lookahead", 5 } } },
    };
    return presets;
}

const juce::String PumpAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void PumpAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPreset (apvts, p[(size_t) index]);
    curve.loadPreset (presetCurves[index]);
    curvePreset.store (presetCurves[index]);
    presetIndex.store (index);
}

PumpAudioProcessor::PumpAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool PumpAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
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

void PumpAudioProcessor::updateLatency (int samples)
{
    if (samples != latency)
    {
        latency = samples;
        setLatencySamples (samples);
    }
}

void PumpAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    for (int c = 0; c < 2; ++c)
    {
        delayBuf[c].assign ((size_t) (maxLookaheadMs * 0.001 * sr) + 8, 0.0f);
        detHp[(size_t) c].reset();
        detLp[(size_t) c].reset();
        xLow[c].reset();
        xHigh[c].reset();
        xHighAllpass[c].reset();
    }
    delayWrite = 0;
    bypassDelay.prepare (2, (int) (maxLookaheadMs * 0.001 * sr) + 8);
    lastXLow = lastXHigh = -1.0f;
    rmsState = 0.0f;
    rmsCoef = coefFor (10.0f, sr);
    grHold = grSmooth = 0.0f;
    phase = 1.0;
    freePhase = 0.0;
    duckGainSmooth = 1.0f;
    duckSlew = 1.0f - coefFor (0.8f, sr);
    mbSlew = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));
    mbFade = apvts.getRawParameterValue ("mband")->load() > 0.5f ? 1.0f : 0.0f;
    kickDetector.prepare (sr);
    limiter.prepare (sr, 0.99f, 120.0f);
    for (auto& f : kickLp)
    {
        f.setLowpass (sr, 150.0, 0.707);
        f.reset();
    }
    scHeard = 0.0f;
    scSilentSamples = (int) sr;
    histIn = histOut = histGr = 0.0f;
    histCount = 0;
    histInterval = juce::jmax (1, (int) (0.005 * sr));
    latency = -1;
    updateLatency (juce::roundToInt (apvts.getRawParameterValue ("lookahead")->load() * 0.001f * (float) sr));

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    for (auto* s : { &mixSmooth, &outSmooth, &makeupSmooth })
        s->reset (sr, 0.03);
    mixSmooth.setCurrentAndTargetValue (get ("mix"));
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    makeupSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (get ("makeup")));
}

void PumpAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    bypassDelay.record (buffer, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    auto mainIn = getBusBuffer (buffer, true, 0);
    const int numCh = juce::jmin (2, mainIn.getNumChannels(), getMainBusNumOutputChannels());
    if (n == 0 || numCh == 0)
    {
        midi.clear();
        return;
    }
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const auto host = ravie::ui::HostPosition::read (getPlayHead());

    // --- Réglages du bloc ---
    const int source = juce::jlimit (0, 2, (int) get ("source"));
    const float threshold = get ("thresh"), ratio = get ("ratio"), knee = get ("knee");
    const float attackCoef = coefFor (get ("attack"), sampleRate), releaseCoef = coefFor (get ("release"), sampleRate);
    const bool rms = get ("detect") > 0.5f;
    const int la = juce::jlimit (0, (int) delayBuf[0].size() - 2, juce::roundToInt (get ("lookahead") * 0.001f * (float) sampleRate));
    updateLatency (la);
    const float hpf = get ("hpf"), lpf = get ("lpf");
    const bool useHp = hpf > 20.5f, useLp = lpf < 19900.0f;
    for (int c = 0; c < 2; ++c)
    {
        if (useHp)
            detHp[(size_t) c].setHighpass (sampleRate, hpf, 0.707);
        if (useLp)
            detLp[(size_t) c].setLowpass (sampleRate, lpf, 0.707);
    }
    const bool listen = get ("listen") > 0.5f;
    const int trig = juce::jlimit (0, 3, (int) get ("trig"));
    const double beatsPerCurve = rateBeats ((int) get ("rate"));
    const double phaseInc = host.bpm / 60.0 / sampleRate / beatsPerCurve;
    const float depth = get ("depth");
    const float sensLin = juce::Decibels::decibelsToGain (get ("sens"));
    const bool mband = get ("mband") > 0.5f;
    if (mband || mbFade > 0.0f)
    {
        const float xl = get ("xlow"), xh = juce::jmax (get ("xhigh"), get ("xlow") * 2.0f);
        if (std::abs (xl - lastXLow) > 0.01f || std::abs (xh - lastXHigh) > 0.01f)
        {
            for (int c = 0; c < 2; ++c)
            {
                xLow[c].set (sampleRate, xl);
                xHigh[c].set (sampleRate, xh);
                xHighAllpass[c].set (sampleRate, xh);
            }
            lastXLow = xl;
            lastXHigh = xh;
        }
    }
    const float amtLow = get ("alow"), amtMid = get ("amid"), amtHigh = get ("ahigh");
    mixSmooth.setTargetValue (get ("mix"));
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    makeupSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("makeup")));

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
    if (sc[0] != nullptr)
    {
        float m = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                m = juce::jmax (m, std::abs (sc[c][i]));
        scSilentSamples = m > 1.0e-4f ? 0 : juce::jmin (scSilentSamples + n, (int) sampleRate * 10);
    }
    else
        scSilentSamples = (int) sampleRate * 10;
    const bool scAlive = scSilentSamples < (int) (0.5 * sampleRate); // un signal est arrivé il y a moins d'une demi-seconde
    const bool fromSidechain = sc[0] != nullptr && (source == sourceSidechain || (source == sourceAuto && scAlive));
    usingSidechain.store (fromSidechain, std::memory_order_relaxed);
    sidechainSilent.store (! scAlive, std::memory_order_relaxed);

    if (trig != trigKick)
        kickDetector.reset();

    float* io[2] = { buffer.getWritePointer (0), buffer.getWritePointer (numCh > 1 ? 1 : 0) };
    const int bufLen = (int) delayBuf[0].size();
    auto midiIt = midi.cbegin();
    float blockGr = 0.0f, blockIn = 0.0f, blockOut = 0.0f, lastDetDb = -100.0f;

    for (int i = 0; i < n; ++i)
    {
        const float inL = io[0][i], inR = numCh > 1 ? io[1][i] : inL;

        // --- Signal de détection (filtré) ---
        float dL = fromSidechain ? sc[0][i] : inL, dR = fromSidechain ? sc[1][i] : inR;
        if (useHp)
        {
            dL = detHp[0].process (dL);
            dR = detHp[1].process (dR);
        }
        if (useLp)
        {
            dL = detLp[0].process (dL);
            dR = detLp[1].process (dR);
        }
        const float peak = juce::jmax (std::abs (dL), std::abs (dR));
        float level;
        if (rms)
        {
            rmsState = rmsCoef * rmsState + (1.0f - rmsCoef) * 0.5f * (dL * dL + dR * dR);
            level = std::sqrt (rmsState);
        }
        else
            level = peak;
        const float levelDb = juce::Decibels::gainToDecibels (level, -120.0f);
        lastDetDb = levelDb;

        // --- Compresseur : réduction statique puis lissage « découplé » (crête avec relâchement, puis attaque) ---
        const float target = -gainComputer (levelDb, threshold, ratio, knee); // dB de réduction, >= 0
        grHold = juce::jmax (target, releaseCoef * grHold + (1.0f - releaseCoef) * target);
        grSmooth = attackCoef * grSmooth + (1.0f - attackCoef) * grHold;
        const float compDb = -grSmooth;

        // --- Ducking dessiné ---
        while (midiIt != midi.cend() && (*midiIt).samplePosition <= i)
        {
            const auto msg = (*midiIt).getMessage();
            if (trig == trigMidi && msg.isNoteOn())
                phase = 0.0;
            ++midiIt;
        }
        if (trig == trigKick)
        {
            // Le grave seulement : c'est là qu'un kick saturé à longue queue laisse un creux à chaque coup
            float kL = dL, kR = dR;
            if (! useLp)
            {
                kL = kickLp[0].process (kL);
                kR = kickLp[1].process (kR);
            }
            if (kickDetector.process (juce::jmax (std::abs (kL), std::abs (kR)), sensLin))
                phase = 0.0;
        }
        float duckTarget = 1.0f;
        double shownPhase = -1.0;
        if (trig == trigTempo)
        {
            double pos;
            if (host.playing)
                pos = (host.ppq + (i - la) * host.bpm / 60.0 / sampleRate) / beatsPerCurve; // - la : le son sort avec le retard du lookahead
            else
            {
                freePhase += phaseInc;
                pos = freePhase;
            }
            pos -= std::floor (pos);
            shownPhase = pos;
        }
        else if (trig == trigMidi || trig == trigKick)
        {
            if (phase < 1.0)
            {
                shownPhase = phase;
                phase = juce::jmin (1.0, phase + phaseInc);
            }
        }
        if (shownPhase >= 0.0)
            duckTarget = 1.0f - depth * (1.0f - curve.lookup (shownPhase));
        duckGainSmooth += (duckTarget - duckGainSmooth) * duckSlew;
        const float duckDb = juce::Decibels::gainToDecibels (duckGainSmooth, -80.0f);
        const float totalDb = compDb + duckDb;

        // --- Lookahead : le son passe avec un retard, la détection non ---
        delayBuf[0][(size_t) delayWrite] = inL;
        delayBuf[1][(size_t) delayWrite] = inR;
        int readPos = delayWrite - la;
        if (readPos < 0)
            readPos += bufLen;
        const float xL = delayBuf[0][(size_t) readPos], xR = delayBuf[1][(size_t) readPos];
        if (++delayWrite >= bufLen)
            delayWrite = 0;

        float wetL, wetR;
        const float makeup = makeupSmooth.getNextValue();
        // MULTIBAND : fondu de 10 ms entre les deux traitements (le passage d'un coup claquait)
        mbFade += ((mband ? 1.0f : 0.0f) - mbFade) * mbSlew;
        if (! mband && mbFade < 1.0e-4f) mbFade = 0.0f;
        if (mband && mbFade > 0.9999f) mbFade = 1.0f;
        wetL = wetR = 0.0f;
        if (mbFade > 0.0f)
        {
            const float gLow = juce::Decibels::decibelsToGain (totalDb * amtLow, -120.0f);
            const float gMid = juce::Decibels::decibelsToGain (totalDb * amtMid, -120.0f);
            const float gHigh = juce::Decibels::decibelsToGain (totalDb * amtHigh, -120.0f);
            float y[2];
            const float x[2] = { xL, xR };
            for (int c = 0; c < 2; ++c)
            {
                float low, rest, mid, high;
                xLow[c].split (x[c], low, rest);
                xHigh[c].split (rest, mid, high);
                low = xHighAllpass[c].allpass (low); // même rotation de phase que mid + high
                y[c] = low * gLow + mid * gMid + high * gHigh;
            }
            wetL = y[0] * makeup * mbFade;
            wetR = y[1] * makeup * mbFade;
        }
        if (mbFade < 1.0f)
        {
            const float g = juce::Decibels::decibelsToGain (totalDb, -120.0f) * makeup * (1.0f - mbFade);
            wetL += xL * g;
            wetR += xR * g;
        }
        if (listen)
        {
            wetL = dL;
            wetR = dR;
        }

        const float mix = mixSmooth.getNextValue(), out = outSmooth.getNextValue();
        float oL = (xL * (1.0f - mix) + wetL * mix) * out;
        float oR = (xR * (1.0f - mix) + wetR * mix) * out;
        limiter.process (oL, oR); // sécurité : MAKEUP sans compression (sidechain vide) ne dépasse plus 0 dBFS
        io[0][i] = oL;
        if (numCh > 1)
            io[1][i] = oR;

        // --- Mesures ---
        const float inPeak = juce::jmax (std::abs (inL), std::abs (inR)), outPeak = juce::jmax (std::abs (oL), std::abs (oR));
        blockGr = juce::jmin (blockGr, totalDb);
        blockIn = juce::jmax (blockIn, inPeak);
        blockOut = juce::jmax (blockOut, outPeak);
        histIn = juce::jmax (histIn, inPeak);
        histOut = juce::jmax (histOut, outPeak);
        histGr = juce::jmin (histGr, totalDb);
        if (++histCount >= histInterval)
        {
            history.push (histIn, histOut, histGr);
            histIn = histOut = histGr = 0.0f;
            histCount = 0;
        }
        if (i == n - 1)
            duckPhase.store ((float) shownPhase, std::memory_order_relaxed);
    }
    midi.clear();

    grNow.store (blockGr, std::memory_order_relaxed);
    inLevel.store (juce::jmax (blockIn, inLevel.load (std::memory_order_relaxed) * 0.92f), std::memory_order_relaxed);
    outLevel.store (juce::jmax (blockOut, outLevel.load (std::memory_order_relaxed) * 0.92f), std::memory_order_relaxed);
    detLevelDb.store (lastDetDb, std::memory_order_relaxed);
}

void PumpAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    state.setProperty ("curve", curve.toString(), nullptr);
    state.setProperty ("curvePreset", curvePreset.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PumpAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    curvePreset.store ((int) state.getProperty ("curvePreset", -1));
    if (state.hasProperty ("curve"))
        curve.fromString (state.getProperty ("curve").toString());
    else
        curve.loadPreset (0);
    state.removeProperty ("curve", nullptr);
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* PumpAudioProcessor::createEditor() { return new ravie::ui::EditorShell<PumpAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PumpAudioProcessor(); }
