#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>

namespace
{
const juce::StringArray timeChoices { "1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/2D", "1/1" };
const double timeBeats[] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0 };
const juce::StringArray shiftChoices { "OFF", "-12", "-7", "-5", "+5", "+7", "+12" };
const float shiftSemis[] = { 0.0f, -12.0f, -7.0f, -5.0f, 5.0f, 7.0f, 12.0f };
const juce::StringArray rateChoices { "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS", "8 BARS" };
const double rateBeats[] = { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
constexpr double maxDelaySeconds = 4.0;
} // namespace

double OrbitAudioProcessor::delayBeats (int index) noexcept { return timeBeats[juce::jlimit (0, 9, index)]; }

juce::AudioProcessorValueTreeState::ParameterLayout OrbitAudioProcessor::createParameterLayout()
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

    // Délai
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dtime", 1 }, "Delay Time", timeChoices, 3));
    floatParam ("dfeed", "Delay Feedback", { 0.0f, 0.95f }, 0.45f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "dpong", 1 }, "Ping Pong", true));
    floatParam ("dlow", "Delay Low Cut", skewed (20.0f, 2000.0f, 200.0f), 150.0f, hz);
    floatParam ("dhigh", "Delay High Cut", skewed (1000.0f, 20000.0f, 5000.0f), 6000.0f, hz);
    floatParam ("dwow", "Delay Wow", { 0.0f, 1.0f }, 0.15f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dshift", 1 }, "Delay Shift", shiftChoices, 0));
    floatParam ("dlevel", "Delay Level", { 0.0f, 1.0f }, 0.6f, percent);
    // Réverbe
    floatParam ("size", "Size", { 0.0f, 1.0f }, 0.6f, percent);
    floatParam ("decay", "Decay", skewed (0.3f, 30.0f, 4.0f), 4.0f, [] (float v) { return String (v, v < 10.0f ? 1 : 0) + " s"; });
    floatParam ("damp", "Damping", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("shimmer", "Shimmer", { 0.0f, 1.0f }, 0.0f, percent);
    floatParam ("predelay", "Pre-Delay", { 0.0f, 300.0f }, 20.0f, [] (float v) { return String (roundToInt (v)) + " ms"; });
    floatParam ("vmod", "Reverb Mod", { 0.0f, 1.0f }, 0.3f, percent);
    floatParam ("vlevel", "Reverb Level", { 0.0f, 1.0f }, 0.6f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "routing", 1 }, "Routing", StringArray { "PARALLEL", "DELAY > VERB" }, 1));
    // Psyché, ducking, sortie
    floatParam ("phaser", "Phaser", { 0.0f, 1.0f }, 0.0f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "prate", 1 }, "Phaser Rate", rateChoices, 3));
    floatParam ("duck", "Duck", { 0.0f, 1.0f }, 0.3f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 0.35f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });

    // Ajouts : temps libre en ms, decalage gauche / droite, coupe-bas de reverbe, largeur, ducking en sidechain
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dmode", 1 }, "Delay Mode", StringArray { "SYNC", "MS" }, 0));
    floatParam ("dms", "Delay Time ms", skewed (10.0f, 2000.0f, 300.0f), 375.0f, [] (float v) { return String (roundToInt (v)) + " ms"; });
    floatParam ("doffset", "Delay L/R Offset", { -40.0f, 40.0f }, 0.0f,
                [] (float v) { return std::abs (v) < 0.05f ? String ("0 ms") : (v > 0 ? "R +" : "L +") + String (std::abs (v), 1) + " ms"; });
    floatParam ("vlowcut", "Reverb Low Cut", skewed (20.0f, 1000.0f, 200.0f), 20.0f, [hz] (float v) { return v <= 20.5f ? String ("OFF") : hz (v); });
    floatParam ("width", "Width", { 0.0f, 2.0f }, 1.0f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "ducksrc", 1 }, "Duck Source", StringArray { "INPUT", "SIDECHAIN" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "fsync", 1 }, "Freeze Sync", StringArray { "FREE", "BEAT", "BAR" }, 0));
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& OrbitAudioProcessor::factoryPresets()
{
    // dtime : 0 1/16, 1 1/8T, 2 1/8, 3 1/8D, 4 1/4T, 5 1/4, 6 1/4D, 7 1/2, 8 1/2D, 9 1/1
    // dshift : 0 OFF, 1 -12, 2 -7, 3 -5, 4 +5, 5 +7, 6 +12    prate : 0 1/4 .. 5 8 BARS
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "TRANCE BREAK", { { "dtime", 3 }, { "dfeed", 0.55f }, { "decay", 8 }, { "size", 0.85f }, { "duck", 0.6f }, { "mix", 0.45f }, { "predelay", 40 } } },
        { "GOA SPIRAL", { { "dtime", 3 }, { "dfeed", 0.7f }, { "dshift", 5 }, { "phaser", 0.7f }, { "prate", 4 }, { "decay", 5 }, { "vlevel", 0.4f }, { "mix", 0.4f } } },
        { "SHIMMER HEAVEN", { { "dlevel", 0.25f }, { "shimmer", 0.6f }, { "decay", 12 }, { "size", 1.0f }, { "damp", 0.25f }, { "vmod", 0.5f }, { "vlevel", 0.8f },
                              { "mix", 0.5f }, { "duck", 0.4f }, { "output", -3.0f } } },
        { "DUB SPACE", { { "dtime", 6 }, { "dfeed", 0.75f }, { "dlow", 300 }, { "dhigh", 2500 }, { "dwow", 0.45f }, { "dlevel", 0.8f }, { "routing", 0 },
                         { "vlevel", 0.3f }, { "decay", 2.5f }, { "mix", 0.4f } } },
        { "PSY PHASER", { { "dtime", 0 }, { "dfeed", 0.4f }, { "phaser", 1.0f }, { "prate", 2 }, { "decay", 2.0f }, { "size", 0.4f }, { "mix", 0.4f } } },
        { "ANTHEM VOCAL", { { "dtime", 5 }, { "dfeed", 0.35f }, { "decay", 3.0f }, { "predelay", 60 }, { "duck", 0.7f }, { "mix", 0.35f }, { "dhigh", 4500 } } },
        { "DOWNWARD", { { "dtime", 6 }, { "dfeed", 0.6f }, { "dshift", 1 }, { "dlevel", 0.8f }, { "vlevel", 0.5f }, { "decay", 6.0f }, { "mix", 0.4f } } },
        { "INFINITE PAD", { { "dlevel", 0.0f }, { "decay", 30.0f }, { "size", 1.0f }, { "damp", 0.5f }, { "vmod", 0.7f }, { "shimmer", 0.25f }, { "vlevel", 1.0f },
                            { "mix", 0.6f }, { "phaser", 0.3f }, { "prate", 5 }, { "output", -5.0f } } },
        { "GATED HALL", { { "dlevel", 0.0f }, { "decay", 1.2f }, { "size", 0.7f }, { "duck", 1.0f }, { "vlevel", 1.0f }, { "mix", 0.4f } } },
        { "TECHNO SEND", { { "dtime", 3 }, { "dfeed", 0.4f }, { "dlow", 400 }, { "decay", 5.0f }, { "size", 0.8f }, { "vlowcut", 350 }, { "duck", 0.6f },
                           { "ducksrc", 1 }, { "mix", 1.0f }, { "width", 1.3f } } },
        { "HAAS WIDE", { { "dmode", 1 }, { "dms", 120 }, { "doffset", 18 }, { "dfeed", 0.2f }, { "dpong", 0 }, { "dlevel", 0.5f }, { "vlevel", 0.3f },
                         { "decay", 1.5f }, { "vlowcut", 250 }, { "width", 1.6f }, { "mix", 0.35f } } },
        { "SLAPBACK", { { "dmode", 1 }, { "dms", 95 }, { "dfeed", 0.15f }, { "dpong", 0 }, { "dhigh", 4000 }, { "dlevel", 0.7f }, { "vlevel", 0.0f },
                        { "mix", 0.3f } } },
    };
    return presets;
}

const juce::String OrbitAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void OrbitAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPreset (apvts, p[(size_t) index]);
    presetIndex.store (index);
}

OrbitAudioProcessor::OrbitAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool OrbitAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void OrbitAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    for (int c = 0; c < 2; ++c)
    {
        delayLines[(size_t) c].prepare ((int) ((maxDelaySeconds + 0.05) * sr) + 4096);
        verbLowCut[(size_t) c].reset();
        delayShifters[(size_t) c].prepare (sr);
        delayLow[(size_t) c] = {};
        delayHigh[(size_t) c] = {};
        predelayLine[c].prepare ((int) (0.31 * sr));
        phasers[(size_t) c].reset();
    }
    fdn.prepare (sr);
    shimmerShifter.prepare (sr);
    shimmerShifter.setRatio (2.0f);
    shimmerTone = {};
    shimmerFeedback = 0.0f;
    delaySamples = delayTarget = 0.0;
    offsetL = offsetR = -1.0;
    freezeFade.prepare ((float) sr);
    frozen = apvts.getRawParameterValue ("freeze")->load() > 0.5f;
    freezeFade.reset (frozen);
    frozenShown.store (frozen);
    delaySlew = 1.0 - std::exp (-1.0 / (0.08 * sr));
    wowPhase = 0.0f;
    wowSmooth = apvts.getRawParameterValue ("dwow")->load() * 0.004f * (float) sr;
    wowSlew = 1.0f - std::exp (-1.0f / (0.1f * (float) sr));
    freePhase = 0.0;
    lastLowCut = -1.0f;
    // relâchement 150 ms : l'effet a le temps de revenir entre deux kicks à 128 BPM et plus
    duckFollower.prepare (sr, 0.002f, 0.15f);
    limiter.prepare (sr, 0.95f, 200.0f);
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    for (auto* s : { &mixSmooth, &outSmooth, &dLevelSmooth, &vLevelSmooth, &feedbackSmooth })
        s->reset (sr, 0.05);
    mixSmooth.setCurrentAndTargetValue (get ("mix"));
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    dLevelSmooth.setCurrentAndTargetValue (get ("dlevel"));
    vLevelSmooth.setCurrentAndTargetValue (get ("vlevel"));
    feedbackSmooth.setCurrentAndTargetValue (get ("dfeed"));
}

void OrbitAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || numCh == 0)
        return;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const float fs = (float) sampleRate;
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    bpmShown.store ((float) host.bpm, std::memory_order_relaxed);

    // --- Réglages du bloc ---
    // FREEZE : tout de suite (FREE, ou transport arrêté), sinon pile sur le prochain temps / la prochaine mesure
    const bool freezeRequest = get ("freeze") > 0.5f;
    int freezeAt = -1; // échantillon où FREEZE bascule dans ce bloc (-1 = pas dans ce bloc)
    if (freezeRequest != frozen)
    {
        const int freezeSync = juce::jlimit (0, 2, (int) get ("fsync"));
        freezeAt = 0;
        if (freezeSync > 0 && host.playing)
        {
            const double grid = freezeSync == 1 ? 1.0 : 4.0;
            const double wait = std::ceil (host.ppq / grid - 1.0e-4) * grid - host.ppq; // en noires
            const double at = std::round (juce::jmax (0.0, wait) * 60.0 / host.bpm * sampleRate);
            freezeAt = at < n ? (int) at : -1;
        }
    }
    const double beats = delayBeats ((int) get ("dtime"));
    const bool msMode = get ("dmode") > 0.5f;
    const double delaySeconds = msMode ? get ("dms") * 0.001 : beats * 60.0 / host.bpm;
    const double exactDelay = juce::jlimit (16.0, maxDelaySeconds * sampleRate, delaySeconds * sampleRate);
    auto applyFreeze = [&]
    {
        // figé : nombre entier d'échantillons, la boucle se relit sans interpolation, donc sans perte
        delayTarget = frozen ? std::round (exactDelay) : exactDelay;
        feedbackSmooth.setTargetValue (frozen ? 1.0f : get ("dfeed"));
        fdn.set (get ("size"), get ("decay"), get ("damp"), get ("vmod"), frozen);
    };
    if (freezeAt == 0)
        frozen = freezeRequest;
    applyFreeze();
    const float offset = get ("doffset") * 0.001f * fs;
    const double offTargetL = std::round (juce::jmax (0.0f, -offset)), offTargetR = std::round (juce::jmax (0.0f, offset));
    if (offsetL < 0.0)
    {
        offsetL = offTargetL;
        offsetR = offTargetR;
    }
    const float lowCut = get ("vlowcut");
    const bool lowCutOn = lowCut > 20.5f;
    if (lowCutOn && lowCut != lastLowCut)
    {
        for (auto& f : verbLowCut)
            f.setHighpass (sampleRate, lowCut, 0.707);
        lastLowCut = lowCut;
    }
    const float width = get ("width");
    const bool widthOn = std::abs (width - 1.0f) > 1.0e-4f;
    // Ducking pilote par une autre piste (le kick) via l'entree sidechain
    const float* scL = nullptr;
    const float* scR = nullptr;
    if (get ("ducksrc") > 0.5f && getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0)
        {
            scL = sc.getReadPointer (0);
            scR = sc.getReadPointer (sc.getNumChannels() > 1 ? 1 : 0);
        }
    }
    if (delaySamples <= 0.0)
        delaySamples = delayTarget;
    const bool pong = get ("dpong") > 0.5f;
    for (int c = 0; c < 2; ++c)
    {
        delayLow[(size_t) c].setHz (get ("dlow"), fs);
        delayHigh[(size_t) c].setHz (get ("dhigh"), fs);
        delayShifters[(size_t) c].setRatio (std::exp2 (shiftSemis[juce::jlimit (0, 6, (int) get ("dshift"))] / 12.0f));
    }
    const float wow = get ("dwow") * 0.004f * fs;
    dLevelSmooth.setTargetValue (get ("dlevel"));
    vLevelSmooth.setTargetValue (get ("vlevel"));
    const float shimmer = get ("shimmer");
    shimmerTone.setHz (400.0f, fs);
    const float predelay = juce::jmax (1.0f, get ("predelay") * 0.001f * fs);
    const bool series = get ("routing") > 0.5f;
    const float phaserDepth = get ("phaser");
    const double phaserBeats = rateBeats[juce::jlimit (0, 5, (int) get ("prate"))];
    const float duck = get ("duck");
    mixSmooth.setTargetValue (get ("mix"));
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    auto glide = [slew = delaySlew] (double& value, double target)
    {
        value += (target - value) * slew;
        if (std::abs (target - value) < 0.001)
            value = target;
    };

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);
    float wetPeak = 0.0f, duckShown = 1.0f;
    for (int i = 0; i < n; ++i)
    {
        if (i == freezeAt && i > 0)
        {
            frozen = freezeRequest;
            applyFreeze();
        }
        const float inL = left[i], inR = numCh > 1 ? right[i] : left[i];

        // Ducking : le retour baisse tant que le son sec joue, remonte dans les trous
        const float peak = scL != nullptr ? juce::jmax (std::abs (scL[i]), std::abs (scR[i])) : juce::jmax (std::abs (inL), std::abs (inR));
        const float duckGain = 1.0f - 0.92f * duck * duckFollower.process (peak);
        duckShown = juce::jmin (duckShown, duckGain);

        // --- Délai ---
        glide (delaySamples, delayTarget);
        glide (offsetL, offTargetL);
        glide (offsetR, offTargetR);
        freezeFade.process (frozen);
        const float held = freezeFade.amount, inputGain = 1.0f - held;
        wowPhase += 0.55f / fs;
        wowPhase -= std::floor (wowPhase);
        wowSmooth += (wow - wowSmooth) * wowSlew; // WOW glisse : changer d'un coup faisait sauter la lecture du délai
        const float wobble = wowSmooth * (0.5f + 0.5f * std::sin (orbit::twoPi * wowPhase));
        const float readL = delayLines[0].readHermite ((float) (delaySamples + offsetL) + wobble);
        const float readR = delayLines[1].readHermite ((float) (delaySamples + offsetR) + wobble * 0.85f);
        const float fb = feedbackSmooth.getNextValue();
        float loopL = delayShifters[0].process (delayHigh[0].lp (delayLow[0].hp (readL)));
        float loopR = delayShifters[1].process (delayHigh[1].lp (delayLow[1].hp (readR)));
        if (held > 0.0f || freezeFade.still > 0.0f)
        {
            // en FREEZE la boucle tourne telle quelle : ni filtre, ni transposition, ni WOW (qu'on garde à l'écoute)
            const float moving = 1.0f - freezeFade.still;
            loopL += (delayLines[0].readHermite ((float) (delaySamples + offsetL) + wobble * moving) - loopL) * held;
            loopR += (delayLines[1].readHermite ((float) (delaySamples + offsetR) + wobble * 0.85f * moving) - loopR) * held;
        }
        float writeL, writeR;
        if (pong)
        {
            writeL = 0.5f * (inL + inR) * inputGain + loopR * fb;
            writeR = loopL * fb;
        }
        else
        {
            writeL = inL * inputGain + loopL * fb;
            writeR = inR * inputGain + loopR * fb;
        }
        // saturation douce dans la boucle : même à fond, les échos ne s'emballent pas
        const float softL = std::tanh (writeL), softR = std::tanh (writeR);
        delayLines[0].push (softL + (writeL - softL) * held);
        delayLines[1].push (softR + (writeR - softR) * held);
        const float dLevel = dLevelSmooth.getNextValue();
        const float delayL = readL * dLevel, delayR = readR * dLevel;

        // --- Réverbe ---
        float vinL = inL + (series ? delayL : 0.0f), vinR = inR + (series ? delayR : 0.0f);
        predelayLine[0].push (vinL);
        predelayLine[1].push (vinR);
        vinL = predelayLine[0].read (predelay) + shimmerFeedback;
        vinR = predelayLine[1].read (predelay) + shimmerFeedback;
        if (lowCutOn) // coupe-bas de la reverbe : le kick et la basse restent secs et nets
        {
            vinL = verbLowCut[0].process (vinL);
            vinR = verbLowCut[1].process (vinR);
        }
        float verbL, verbR;
        fdn.process (vinL, vinR, verbL, verbR);
        // Shimmer : la queue repasse dans la réverbe une octave au-dessus
        shimmerFeedback = shimmer > 0.0f ? std::tanh (shimmerTone.hp (shimmerShifter.process (0.5f * (verbL + verbR)))) * shimmer * 0.45f : 0.0f;
        const float vLevel = vLevelSmooth.getNextValue();

        float wetL = delayL + verbL * vLevel, wetR = delayR + verbR * vLevel;

        // --- Phaser calé sur les mesures ---
        if (phaserDepth > 0.001f)
        {
            double pos;
            if (host.playing)
                pos = (host.ppq + i * host.bpm / 60.0 / sampleRate) / phaserBeats;
            else
            {
                freePhase += host.bpm / 60.0 / sampleRate / phaserBeats;
                pos = freePhase;
            }
            pos -= std::floor (pos);
            const float lfoL = 0.5f - 0.5f * std::cos (orbit::twoPi * (float) pos);
            const float lfoR = 0.5f - 0.5f * std::cos (orbit::twoPi * (float) (pos + 0.25));
            wetL = phasers[0].process (wetL, lfoL, phaserDepth, fs);
            wetR = phasers[1].process (wetR, lfoR, phaserDepth, fs);
            if (i == n - 1)
                phaserPos.store (lfoL, std::memory_order_relaxed);
        }
        if (widthOn) // largeur de l'effet (mid / side)
        {
            const float mid = 0.5f * (wetL + wetR), side = 0.5f * (wetL - wetR) * width;
            wetL = mid + side;
            wetR = mid - side;
        }
        wetL *= duckGain;
        wetR *= duckGain;
        limiter.process (wetL, wetR);
        wetPeak = juce::jmax (wetPeak, std::abs (wetL), std::abs (wetR));

        // MIX : le sec reste à fond jusqu'à 50 %, puis baisse (100 % = que l'effet, pour une piste de retour)
        const float mix = mixSmooth.getNextValue();
        const float dryGain = juce::jmin (1.0f, 2.0f * (1.0f - mix)), wetGain = juce::jmin (1.0f, 2.0f * mix);
        const float out = outSmooth.getNextValue();
        left[i] = (inL * dryGain + wetL * wetGain) * out;
        if (numCh > 1)
            right[i] = (inR * dryGain + wetR * wetGain) * out;
    }
    duckGain.store (duckShown, std::memory_order_relaxed);
    frozenShown.store (frozen, std::memory_order_relaxed);
    wetLevel.store (juce::jmax (wetPeak, wetLevel.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
}

void OrbitAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void OrbitAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* OrbitAudioProcessor::createEditor() { return new ravie::ui::EditorShell<OrbitAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OrbitAudioProcessor(); }
