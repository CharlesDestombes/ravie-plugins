#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

#include <ravie/ui/Controls.h>

namespace
{
const juce::StringArray rateChoices { "1/8", "1/16", "1/32", "1/16T" };
const double stepsPerQuarter[] = { 2.0, 4.0, 8.0, 6.0 };
const juce::StringArray pumpChoices { "1/8", "1/4", "1/2", "1 BAR" };
const double pumpQuarters[] = { 0.5, 1.0, 2.0, 4.0 };
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout StrobeAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Gate Rate", rateChoices, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "length", 1 }, "Length", 1, strobe::maxSteps, 16));
    floatParam ("swing", "Swing", { 0.0f, 1.0f }, 0.0f, percent);
    NormalisableRange<float> smooth { 0.3f, 60.0f };
    smooth.setSkewForCentre (6.0f);
    floatParam ("smooth", "Smooth", smooth, 3.0f, [] (float v) { return String (v, 1) + " ms"; });
    floatParam ("duty", "Duty", { 0.1f, 1.0f }, 0.6f, percent);
    floatParam ("depth", "Gate Depth", { 0.0f, 1.0f }, 1.0f, percent);
    NormalisableRange<float> split { 20.0f, 2000.0f };
    split.setSkewForCentre (200.0f);
    floatParam ("split", "Gate Split", split, 20.0f, [] (float v) { return v < 25.0f ? String ("FULL") : String (roundToInt (v)) + " Hz"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "psource", 1 }, "Pump Source", StringArray { "CURVE", "SIDECHAIN" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "stereo", 1 }, "Stereo Ping-Pong", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "prate", 1 }, "Pump Rate", pumpChoices, 1));
    floatParam ("pdepth", "Pump Depth", { 0.0f, 1.0f }, 0.0f, percent);
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });

    // Banques de motifs (notes C-1..G-1) et gate en filtre
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "bank", 1 }, "Pattern", 1, numBanks, 1,
                                                     AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
                                                         return String::charToString ((juce_wchar) ('A' + v - 1)); })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gmode", 1 }, "Gate Mode", StringArray { "VOLUME", "FILTER LP", "FILTER HP", "PAN", "CRUSH" }, 0));
    floatParam ("greso", "Filter Resonance", { 0.0f, 1.0f }, 0.3f, percent);
    return layout;
}

StrobeAudioProcessor::StrobeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool StrobeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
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

void StrobeAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    envL = envR = bypassL = bypassR = 1.0f;
    pumpSoft.prepare (sr);
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, samplesPerBlock), 2 };
    crossover.prepare (spec);
    crossover.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    scFollower.prepare (sr, 0.001f, 0.12f);
    lastStep = -1;
    stepPlays = true;
    currentBank = -1;
    for (auto& f : svf)
        f.reset();
    panPos = 0.0f;
    crushPhase = 0.0f;
    crushHeldL = crushHeldR = 0.0f;
    smoothersReady = false;
}

void StrobeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Notes C-1..G-1 : choix de la banque A..H (au début du motif suivant)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn() && m.getNoteNumber() >= bankNoteBase && m.getNoteNumber() < bankNoteBase + numBanks)
            midiBank = m.getNoteNumber() - bankNoteBase;
    }
    midi.clear();

    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || numCh == 0)
        return;

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const auto host = ravie::ui::HostPosition::read (getPlayHead());

    const double spq = stepsPerQuarter[juce::jlimit (0, 3, (int) get ("rate"))];
    const int length = juce::jlimit (1, strobe::maxSteps, (int) get ("length"));
    const double swing = get ("swing") / 3.0;       // décalage des pas impairs (jusqu'à 1/3 de pas)
    const float smoothMs = get ("smooth");
    const float duty = get ("duty");
    const float depthTarget = get ("depth");
    const bool stereo = get ("stereo") > 0.5f;
    const double pumpLen = pumpQuarters[juce::jlimit (0, 3, (int) get ("prate"))];
    const float pumpDepthTarget = get ("pdepth");
    const float mixTarget = get ("mix");
    const float outGainTarget = juce::Decibels::decibelsToGain (get ("output"));
    // DEPTH, PUMP DEPTH, MIX et OUTPUT glissent (≈ 10 ms) : plus de clics quand on les automatise
    const float paramSlew = 1.0f - std::exp (-1.0f / (0.01f * (float) sampleRate));
    if (! smoothersReady)
    {
        depthS = depthTarget; pumpDepthS = pumpDepthTarget; mixS = mixTarget; outGainS = outGainTarget;
        smoothersReady = true;
    }
    const int bankParam = juce::jlimit (1, numBanks, (int) get ("bank")) - 1;
    if (bankParam != lastBankParam)
    {
        lastBankParam = bankParam;
        midiBank = -1;
    }
    if (! host.playing)
    {
        currentBank = -1;
        playingBank.store (midiBank >= 0 ? midiBank : bankParam, std::memory_order_relaxed);
    }
    const int gateMode = juce::jlimit (0, 4, (int) get ("gmode"));
    const float filterK = 2.0f - 1.9f * get ("greso");
    const float piOverFs = juce::MathConstants<float>::pi / (float) sampleRate;
    const float splitHz = get ("split");
    const bool useSplit = splitHz >= 25.0f;
    if (useSplit)
        crossover.setCutoffFrequency (splitHz);

    // Sidechain : le pump suit le kick d'une autre piste au lieu de la courbe dessinée
    const bool scMode = get ("psource") > 0.5f;
    const float* sc[2] = { nullptr, nullptr };
    if (scMode && getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto scBus = getBusBuffer (buffer, true, 1);
        if (scBus.getNumChannels() > 0)
        {
            sc[0] = scBus.getReadPointer (0);
            sc[1] = scBus.getReadPointer (scBus.getNumChannels() > 1 ? 1 : 0);
        }
    }

    const float attack = 1.0f - std::exp (-1.0f / (0.5f * smoothMs * 0.001f * (float) sampleRate));
    const float release = 1.0f - std::exp (-1.0f / (smoothMs * 0.001f * (float) sampleRate));
    const float bypassCoef = 1.0f - std::exp (-1.0f / (0.01f * (float) sampleRate));
    const double quartersPerSample = host.bpm / 60.0 / sampleRate;
    const double pumpAhead = 0.004 * host.bpm / 60.0 / pumpLen;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);
    auto boundary = [swing] (long long k) { return (double) k + ((k & 1) ? swing : 0.0); };

    float gL = 1.0f, gR = 1.0f;
    for (int i = 0; i < n; ++i)
    {
        depthS += (depthTarget - depthS) * paramSlew;
        pumpDepthS += (pumpDepthTarget - pumpDepthS) * paramSlew;
        mixS += (mixTarget - mixS) * paramSlew;
        outGainS += (outGainTarget - outGainS) * paramSlew;
        const float depth = depthS, pumpDepth = pumpDepthS, mix = mixS, outGain = outGainS;
        float targetL = 1.0f, targetR = 1.0f, pumpGain = 1.0f;

        if (host.playing)
        {
            const double q = host.ppq + i * quartersPerSample;
            const bool starting = lastStep == -1;

            // --- Gate : pas effectif (avec swing) et position dans ce pas ---
            const double p = q * spq;
            auto k = (long long) std::floor (p);
            if (p < boundary (k))
                --k;
            const double local = (p - boundary (k)) / (boundary (k + 1) - boundary (k));
            const int index = (int) (((k % length) + length) % length);
            if (k != lastStep) // nouveau pas : on tire sa probabilité une fois
            {
                lastStep = k;
                if (index == 0 || currentBank < 0) // banque : changement au début du motif
                {
                    currentBank = midiBank >= 0 ? midiBank : bankParam;
                    playingBank.store (currentBank, std::memory_order_relaxed);
                }
                const float chance = banks[(size_t) currentBank].getChance (index);
                stepPlays = chance >= 0.999f || rng.next01() < chance;
            }
            // Ratchet : le pas est découpé en 1 à 4 sous-pas, chacun avec le même duty
            const int ratchet = banks[(size_t) currentBank].getRatchet (index);
            const double sub = local * ratchet - std::floor (local * ratchet);
            const float level = (stepPlays && sub < duty) ? banks[(size_t) currentBank].get (index) : 0.0f;

            if (stereo) // ping-pong : pas pairs à gauche, impairs à droite
            {
                targetL = (index % 2 == 0) ? level : 0.0f;
                targetR = (index % 2 == 1) ? level : 0.0f;
            }
            else
                targetL = targetR = level;

            if (i == 0)
                playingStep.store (index, std::memory_order_relaxed);

            // --- Pump ---
            if (scMode)
            {
                const float x = sc[0] != nullptr ? juce::jmax (std::abs (sc[0][i]), std::abs (sc[1][i])) : 0.0f;
                // creusement relatif à la crête récente du kick : il respire entre deux coups, quel que soit le fader du kick
                pumpGain = 1.0f - pumpDepth * scFollower.process (x);
                if (i == 0)
                    pumpPhase.store (-1.0f, std::memory_order_relaxed);
            }
            else
            {
                double phase = std::fmod (q / pumpLen, 1.0);
                if (phase < 0.0)
                    phase += 1.0;
                // Au retour à zéro de la courbe, la chute commence 4 ms avant le temps : `pumpSoft` peut l'arrondir
                // (pas de clic) sans laisser passer l'attaque du temps
                const float curve = juce::jmin (pump.lookup (phase), pump.lookup (std::fmod (phase + pumpAhead, 1.0)));
                pumpGain = 1.0f - pumpDepth * (1.0f - curve);
                if (i == 0)
                    pumpPhase.store ((float) phase, std::memory_order_relaxed);
            }

            envL += (targetL - envL) * (targetL > envL ? attack : release);
            envR += (targetR - envR) * (targetR > envR ? attack : release);
            bypassL += (1.0f - depth * (1.0f - envL) - bypassL) * 0.5f;
            bypassR += (1.0f - depth * (1.0f - envR) - bypassR) * 0.5f;
            gL = bypassL;
            gR = bypassR;
            if (starting) // départ de la lecture : on part directement au creux
                pumpSoft.reset (pumpGain);
            pumpNow = pumpSoft.process (pumpGain); // la courbe repart de zéro à chaque cycle : arrondi, sinon clic
        }
        else
        {
            // Transport arrêté : le son passe sans gate (retour en douceur)
            bypassL += (1.0f - bypassL) * bypassCoef;
            bypassR += (1.0f - bypassR) * bypassCoef;
            envL = envR = 1.0f;
            gL = bypassL;
            gR = bypassR;
            pumpNow = pumpSoft.process (1.0f);
            lastStep = -1;
            currentBank = -1;
        }

        // Gate seulement au-dessus de SPLIT (le grave reste continu), pump sur tout le signal.
        // Le grave est extrait par un Linkwitz-Riley et l'aigu = signal - grave : gate ouvert => sortie identique.
        const float inL = left[i], inR = right[i];
        float wetL, wetR;
        if (gateMode == 3)
        {
            // PAN : pas ouverts à droite, pas fermés à gauche (DEPTH = largeur du balancement), le grave reste au centre
            const float target = host.playing ? depth * (2.0f * envL - 1.0f) : 0.0f;
            panPos += (target - panPos) * bypassCoef * 4.0f;
            const float angle = (panPos + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float pl = std::cos (angle) * 1.41421356f, pr = std::sin (angle) * 1.41421356f;
            const float lowL = useSplit ? crossover.processSample (0, inL) : 0.0f;
            const float lowR = useSplit ? crossover.processSample (1, inR) : 0.0f;
            wetL = (lowL + (inL - lowL) * pl) * pumpNow;
            wetR = (lowR + (inR - lowR) * pr) * pumpNow;
        }
        else if (gateMode == 4)
        {
            // CRUSH : plus le gate est fermé, plus le son perd de bits et de fréquence d'échantillonnage
            const float c = juce::jlimit (0.0f, 1.0f, 1.0f - gL);
            const float lowL = useSplit ? crossover.processSample (0, inL) : 0.0f;
            const float lowR = useSplit ? crossover.processSample (1, inR) : 0.0f;
            const float hiL = inL - lowL, hiR = inR - lowR;
            float cl = hiL, cr = hiR;
            if (c > 0.001f)
            {
                crushPhase += std::exp2 (-c * 4.5f);
                if (crushPhase >= 1.0f)
                {
                    crushPhase -= std::floor (crushPhase);
                    const float q = std::exp2 (15.0f - 11.0f * c);
                    crushHeldL = std::round (juce::jlimit (-1.0f, 1.0f, hiL) * q) / q;
                    crushHeldR = std::round (juce::jlimit (-1.0f, 1.0f, hiR) * q) / q;
                }
                cl = hiL + (crushHeldL - hiL) * juce::jmin (1.0f, c * 1.5f);
                cr = hiR + (crushHeldR - hiR) * juce::jmin (1.0f, c * 1.5f);
            }
            else
            {
                crushHeldL = hiL;
                crushHeldR = hiR;
            }
            wetL = (lowL + cl) * pumpNow;
            wetR = (lowR + cr) * pumpNow;
        }
        else if (gateMode > 0)
        {
            // FILTER : le gate ouvre / ferme un filtre (LP : fermé = sourd, HP : fermé = fin), le volume reste
            const bool hp = gateMode == 2;
            auto cutoffFor = [hp] (float open) { return hp ? 20.0f * std::exp2 ((1.0f - open) * 7.6f) : 120.0f * std::exp2 (open * 7.2f); };
            const float gLc = std::tan (piOverFs * juce::jmin (cutoffFor (gL), (float) sampleRate * 0.45f));
            const float gRc = std::tan (piOverFs * juce::jmin (cutoffFor (gR), (float) sampleRate * 0.45f));
            const float lowL = useSplit ? crossover.processSample (0, inL) : 0.0f;
            const float lowR = useSplit ? crossover.processSample (1, inR) : 0.0f;
            wetL = (lowL + svf[0].process (inL - lowL, gLc, filterK, hp)) * pumpNow;
            wetR = (lowR + svf[1].process (inR - lowR, gRc, filterK, hp)) * pumpNow;
        }
        else if (useSplit)
        {
            const float lowL = crossover.processSample (0, inL);
            const float lowR = crossover.processSample (1, inR);
            wetL = (lowL + (inL - lowL) * gL) * pumpNow;
            wetR = (lowR + (inR - lowR) * gR) * pumpNow;
        }
        else
        {
            wetL = inL * gL * pumpNow;
            wetR = inR * gR * pumpNow;
        }
        left[i] = (inL + (wetL - inL) * mix) * outGain;
        if (numCh > 1)
            right[i] = (inR + (wetR - inR) * mix) * outGain;
    }

    if (! host.playing)
    {
        playingStep.store (-1, std::memory_order_relaxed);
        pumpPhase.store (-1.0f, std::memory_order_relaxed);
    }
    gainL.store (gL * pumpNow, std::memory_order_relaxed);
    gainR.store (gR * pumpNow, std::memory_order_relaxed);
}

void StrobeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("gate", gate.toString(), nullptr);
    state.setProperty ("pump", pump.toString(), nullptr);
    state.setProperty ("mods", gate.modifiersToString(), nullptr);
    for (int b = 1; b < numBanks; ++b) // banques B..H
    {
        state.setProperty ("gate" + juce::String (b + 1), banks[(size_t) b].toString(), nullptr);
        state.setProperty ("mods" + juce::String (b + 1), banks[(size_t) b].modifiersToString(), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StrobeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (state.hasProperty ("gate"))
        gate.fromString (state.getProperty ("gate").toString());
    if (state.hasProperty ("mods"))
        gate.modifiersFromString (state.getProperty ("mods").toString());
    else
        gate.resetModifiers();
    if (state.hasProperty ("pump"))
        pump.fromString (state.getProperty ("pump").toString());
    for (int b = 1; b < numBanks; ++b)
    {
        const auto gk = "gate" + juce::String (b + 1), mk = "mods" + juce::String (b + 1);
        if (state.hasProperty (gk))
            banks[(size_t) b].fromString (state.getProperty (gk).toString());
        else
            banks[(size_t) b].loadPreset (0);
        if (state.hasProperty (mk))
            banks[(size_t) b].modifiersFromString (state.getProperty (mk).toString());
        else
            banks[(size_t) b].resetModifiers();
        state.removeProperty (gk, nullptr);
        state.removeProperty (mk, nullptr);
    }
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* StrobeAudioProcessor::createEditor() { return new ravie::ui::EditorShell<StrobeAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StrobeAudioProcessor(); }
