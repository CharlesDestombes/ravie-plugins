#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>

namespace
{
const juce::StringArray lengthChoices { "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS" };
const int lengthValues[] = { 1, 2, 4, 8, 16 };
const juce::StringArray phraseChoices { "8 BARS", "16 BARS", "32 BARS" };
const int phraseValues[] = { 8, 16, 32 };
const juce::StringArray everyChoices { "EVERY", "EVERY 2ND", "EVERY 4TH" };
const int everyValues[] = { 1, 2, 4 };
const juce::StringArray gapChoices { "OFF", "1/2 BEAT", "1 BEAT", "2 BEATS", "1 BAR" };
const double gapValues[] = { 0.0, 0.5, 1.0, 2.0, 4.0 };
} // namespace

int SurgeFxAudioProcessor::lengthBars (int index) noexcept { return lengthValues[juce::jlimit (0, 4, index)]; }
int SurgeFxAudioProcessor::phraseBars (int index) noexcept { return phraseValues[juce::jlimit (0, 2, index)]; }
double SurgeFxAudioProcessor::gapBeats (int index) noexcept { return gapValues[juce::jlimit (0, 4, index)]; }

juce::AudioProcessorValueTreeState::ParameterLayout SurgeFxAudioProcessor::createParameterLayout()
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
    NormalisableRange<float> hpRange { 100.0f, 5000.0f };
    hpRange.setSkewForCentre (800.0f);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "trigger", 1 }, "Trigger", StringArray { "MIDI NOTE", "AUTO" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Rise Length", lengthChoices, 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "phrase", 1 }, "Drop Every", phraseChoices, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "skip", 1 }, "Skip Phrases", 0, 16, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("NONE") : String (v); })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "everyn", 1 }, "Rise Every", everyChoices, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "armed", 1 }, "Auto Armed", true));
    floatParam ("curve", "Build Curve", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("hpto", "HP End", hpRange, 900.0f, hz);
    floatParam ("hpreso", "HP Resonance", { 0.0f, 1.0f }, 0.35f, percent);
    floatParam ("wash", "Wash", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("washsize", "Wash Size", { 0.0f, 1.0f }, 0.8f, percent);
    floatParam ("chop", "Chop", { 0.0f, 1.0f }, 0.3f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gap", 1 }, "Gap Before Drop", gapChoices, 2));
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& SurgeFxAudioProcessor::factoryPresets()
{
    // length : 0 1, 1 2, 2 4, 3 8, 4 16 mesures    phrase : 0 8, 1 16, 2 32    gap : 0 OFF, 1 1/2 temps, 2 1 temps, 3 2 temps, 4 1 mesure
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT - 4 BARS, DROP EVERY 16", {} },
        { "TECHNO MASTER BUILD - 8 BARS", { { "length", 3 }, { "phrase", 2 }, { "hpto", 600 }, { "hpreso", 0.2f }, { "wash", 0.3f }, { "chop", 0.0f },
                                            { "gap", 1 }, { "curve", 0.6f } } },
        { "TRANCE BREAK WASH - 8 BARS", { { "length", 3 }, { "hpto", 1200 }, { "wash", 0.85f }, { "washsize", 0.95f }, { "chop", 0.15f }, { "gap", 2 } } },
        { "ACID SQUEEZE - 4 BARS", { { "hpto", 1500 }, { "hpreso", 0.75f }, { "wash", 0.2f }, { "chop", 0.4f }, { "gap", 1 } } },
        { "GABBER STUTTER - 2 BARS", { { "length", 1 }, { "hpto", 400 }, { "hpreso", 0.4f }, { "wash", 0.1f }, { "chop", 1.0f }, { "curve", 0.8f }, { "gap", 1 } } },
        { "SHORT FILL - 1 BAR, EVERY 8", { { "length", 0 }, { "phrase", 0 }, { "hpto", 500 }, { "wash", 0.25f }, { "chop", 0.5f }, { "gap", 0 } } },
        { "BIG SILENCE - 4 BARS + 1 BAR GAP", { { "hpto", 1000 }, { "wash", 0.6f }, { "gap", 4 }, { "chop", 0.2f } } },
        { "SKIP INTRO, EVERY 2ND - 8 BARS", { { "length", 3 }, { "skip", 1 }, { "everyn", 1 }, { "hpto", 800 }, { "wash", 0.5f } } },
    };
    return presets;
}

const juce::String SurgeFxAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void SurgeFxAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPreset (apvts, p[(size_t) index]);
    presetIndex.store (index);
}

SurgeFxAudioProcessor::SurgeFxAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool SurgeFxAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void SurgeFxAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    resoS = -1.0f;
    for (auto& f : hp)
        f.reset();
    reverb.setSampleRate (sr);
    reverb.reset();
    sendBuffer.setSize (2, juce::jmax (16, samplesPerBlock));
    dryBuffer.setSize (2, juce::jmax (16, samplesPerBlock));
    limiter.prepare (sr, 0.98f, 150.0f);
    midiNote = -1;
    midiElapsed = 0.0;
    lastInPhrase = -1.0;
    autoRising = false;
    amount = 0.0f;
    heldP = 0.0f;
    gapGain = 1.0f;
    tremPhase = lastBeats = 0.0;
    coefCountdown = 0;
    mixSmooth.reset (sr, 0.03);
    mixSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load());
    outSmooth.reset (sr, 0.03);
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

void SurgeFxAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        midiNote = m.getNoteNumber();
        midiElapsed = 0.0;
        tremPhase = lastBeats = 0.0;
    }
    else if ((m.isNoteOff() && m.getNoteNumber() == midiNote) || m.isAllNotesOff() || m.isAllSoundOff())
        midiNote = -1;
}

void SurgeFxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, total);
    if (total == 0 || numCh == 0)
        return;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const float fs = (float) sampleRate;

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const bool autoMode = get ("trigger") > 0.5f;
    const int phrase = phraseBars ((int) get ("phrase"));
    const int length = juce::jmin (phrase, lengthBars ((int) get ("length")));
    const double riseBeats = length * 4.0;
    const double riseStart = (double) (phrase - length);
    const double beatsPerSample = host.bpm / 60.0 / sampleRate;
    const int skip = (int) get ("skip");
    const int everyN = everyValues[juce::jlimit (0, 2, (int) get ("everyn"))];
    const bool armed = get ("armed") > 0.5f;
    const float curve = get ("curve"), hpTo = get ("hpto"), resoTarget = get ("hpreso");
    const float washTarget = get ("wash"), chopTarget = get ("chop");
    // HP RESO, WASH et CHOP glissent (≈ 10 ms) : plus de clics quand on les automatise
    const float paramSlew = 1.0f - std::exp (-1.0f / (0.01f * (float) sampleRate));
    if (resoS < 0.0f)
    {
        resoS = resoTarget; washS = washTarget; chopS = chopTarget;
    }
    const double gap = juce::jmin (gapBeats ((int) get ("gap")), riseBeats * 0.5);
    mixSmooth.setTargetValue (get ("mix"));
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.5f + 0.49f * get ("washsize");
    rp.damping = 0.45f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    reverb.setParameters (rp);

    if (! (autoMode && host.playing))
    {
        autoRising = false;
        lastInPhrase = -1.0;
    }

    const float upCoef = 1.0f - std::exp (-1.0f / (0.01f * fs));
    const float downCoef = 1.0f - std::exp (-1.0f / (0.003f * fs));
    const float gapCoef = 1.0f - std::exp (-1.0f / (0.002f * fs));
    float shownProgress = -1.0f, shownPhrase = -1.0f, shownCut = 20.0f;
    bool shownArmed = true, shownGap = false;

    // Le moteur travaille par morceaux de la taille du tampon de réverbe
    const int chunk = sendBuffer.getNumSamples();
    auto midiIt = midi.cbegin();
    for (int start = 0; start < total; start += chunk)
    {
        const int n = juce::jmin (chunk, total - start);
        float* left = buffer.getWritePointer (0, start);
        float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0, start);
        float* sendL = sendBuffer.getWritePointer (0);
        float* sendR = sendBuffer.getWritePointer (1);
        float* dryL = dryBuffer.getWritePointer (0);
        float* dryR = dryBuffer.getWritePointer (1);

        for (int j = 0; j < n; ++j)
        {
            resoS += (resoTarget - resoS) * paramSlew;
            washS += (washTarget - washS) * paramSlew;
            chopS += (chopTarget - chopS) * paramSlew;
            const float reso = resoS, wash = washS, chop = chopS;
            const int i = start + j;
            for (; midiIt != midi.cend() && (*midiIt).samplePosition <= i; ++midiIt)
                handleMidi ((*midiIt).getMessage());

            // --- Où en est la montée ? ---
            bool rising = false;
            double beats = 0.0;
            float p = 0.0f;
            if (midiNote >= 0)
            {
                midiElapsed += beatsPerSample;
                beats = midiElapsed;
                p = (float) (midiElapsed / riseBeats);
                if (p >= 1.0f)
                {
                    midiNote = -1; // fin de la montée = le drop
                    drops.fetch_add (1, std::memory_order_relaxed);
                }
                else
                    rising = true;
            }
            else if (autoMode && host.playing)
            {
                const double bars = (host.ppq + i * beatsPerSample) / 4.0;
                double inPhrase = std::fmod (bars, (double) phrase);
                if (inPhrase < 0.0)
                    inPhrase += phrase;
                shownPhrase = (float) inPhrase;
                const int phraseIndex = (int) std::floor (bars / (double) phrase + 1.0e-9);
                const bool thisPhrase = armed && phraseIndex >= skip && (phraseIndex - skip) % everyN == 0;
                shownArmed = thisPhrase;
                if (inPhrase >= riseStart && (autoRising || thisPhrase))
                {
                    if (! autoRising)
                    {
                        autoRising = true;
                        tremPhase = lastBeats = 0.0;
                    }
                    rising = true;
                    p = (float) ((inPhrase - riseStart) / length);
                    beats = (inPhrase - riseStart) * 4.0;
                }
                else if (autoRising)
                {
                    if (lastInPhrase > phrase - 0.25 && inPhrase < 0.25)
                        drops.fetch_add (1, std::memory_order_relaxed);
                    autoRising = false;
                }
                lastInPhrase = inPhrase;
            }
            if (rising)
            {
                heldP = juce::jlimit (0.0f, 1.0f, p);
                shownProgress = heldP;
            }
            amount += ((rising ? 1.0f : 0.0f) - amount) * (rising ? upCoef : downCoef);
            const bool inGap = rising && gap > 0.0 && beats >= riseBeats - gap;
            shownGap = shownGap || inGap;
            gapGain += ((inGap ? 0.0f : 1.0f) - gapGain) * gapCoef;

            const float inL = left[j], inR = numCh > 1 ? right[j] : left[j];
            if (amount < 1.0e-5f && gapGain > 0.99999f)
            {
                // Hors montée : le son passe tel quel (les filtres restent à l'arrêt)
                dryL[j] = inL;
                dryR[j] = inR;
                sendL[j] = sendR[j] = 0.0f;
                continue;
            }

            const float sp = surge::shapeProgress (heldP, curve);
            if (--coefCountdown <= 0)
            {
                coefCountdown = 16;
                const float cutoff = 20.0f * std::pow (hpTo / 20.0f, sp);
                for (auto& f : hp)
                    f.set (cutoff, reso, fs);
                shownCut = cutoff;
            }
            float lp, hpOut;
            hp[0].process (inL, lp, hpOut);
            float yL = inL + (hpOut - inL) * amount;
            hp[1].process (inR, lp, hpOut);
            float yR = inR + (hpOut - inR) * amount;

            // CHOP : hachage de volume qui accélère (noire -> triple-croche)
            if (rising)
            {
                const double dBeats = juce::jmax (0.0, beats - lastBeats);
                lastBeats = beats;
                tremPhase += dBeats * std::exp2 (3.0f * sp);
            }
            const float trem = 1.0f - chop * amount * (0.5f - 0.5f * std::cos (surge::twoPi * (float) (tremPhase - std::floor (tremPhase))));
            yL *= trem * gapGain;
            yR *= trem * gapGain;
            dryL[j] = yL;
            dryR[j] = yR;
            const float send = wash * sp * amount;
            sendL[j] = yL * send;
            sendR[j] = yR * send;
        }

        // WASH : la réverbe continue de sonner dans le trou et après le drop
        reverb.processStereo (sendL, sendR, n);

        for (int j = 0; j < n; ++j)
        {
            const float inL = left[j], inR = numCh > 1 ? right[j] : left[j];
            float l = dryL[j] + sendL[j] * 0.7f;
            float r = dryR[j] + sendR[j] * 0.7f;
            const float mix = mixSmooth.getNextValue(), out = outSmooth.getNextValue();
            l = (inL + (l - inL) * mix) * out;
            r = (inR + (r - inR) * mix) * out;
            limiter.process (l, r);
            if (numCh > 1)
            {
                left[j] = l;
                right[j] = r;
            }
            else
                left[j] = 0.5f * (l + r);
        }
    }
    midi.clear();
    progress.store (shownProgress, std::memory_order_relaxed);
    phrasePosition.store (shownPhrase, std::memory_order_relaxed);
    phraseArmed.store (shownArmed, std::memory_order_relaxed);
    cutoffShown.store (shownProgress >= 0.0f ? shownCut : 20.0f, std::memory_order_relaxed);
    gapNow.store (shownGap, std::memory_order_relaxed);
}

void SurgeFxAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SurgeFxAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* SurgeFxAudioProcessor::createEditor() { return new ravie::ui::EditorShell<SurgeFxAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SurgeFxAudioProcessor(); }
