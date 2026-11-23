#include "PluginProcessor.h"
#include "PluginEditor.h"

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
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "stereo", 1 }, "Stereo Ping-Pong", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "prate", 1 }, "Pump Rate", pumpChoices, 1));
    floatParam ("pdepth", "Pump Depth", { 0.0f, 1.0f }, 0.0f, percent);
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });
    return layout;
}

StrobeAudioProcessor::StrobeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool StrobeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void StrobeAudioProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    envL = envR = bypassL = bypassR = 1.0f;
}

void StrobeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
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
    const float depth = get ("depth");
    const bool stereo = get ("stereo") > 0.5f;
    const double pumpLen = pumpQuarters[juce::jlimit (0, 3, (int) get ("prate"))];
    const float pumpDepth = get ("pdepth");
    const float mix = get ("mix");
    const float outGain = juce::Decibels::decibelsToGain (get ("output"));

    const float attack = 1.0f - std::exp (-1.0f / (0.5f * smoothMs * 0.001f * (float) sampleRate));
    const float release = 1.0f - std::exp (-1.0f / (smoothMs * 0.001f * (float) sampleRate));
    const float bypassCoef = 1.0f - std::exp (-1.0f / (0.01f * (float) sampleRate));
    const double quartersPerSample = host.bpm / 60.0 / sampleRate;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);
    auto boundary = [swing] (long long k) { return (double) k + ((k & 1) ? swing : 0.0); };

    float gL = 1.0f, gR = 1.0f;
    for (int i = 0; i < n; ++i)
    {
        float targetL = 1.0f, targetR = 1.0f, pumpGain = 1.0f;

        if (host.playing)
        {
            const double q = host.ppq + i * quartersPerSample;

            // --- Gate : pas effectif (avec swing) et position dans ce pas ---
            const double p = q * spq;
            auto k = (long long) std::floor (p);
            if (p < boundary (k))
                --k;
            const double local = (p - boundary (k)) / (boundary (k + 1) - boundary (k));
            const int index = (int) (((k % length) + length) % length);
            const float level = local < duty ? gate.get (index) : 0.0f;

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
            double phase = std::fmod (q / pumpLen, 1.0);
            if (phase < 0.0)
                phase += 1.0;
            pumpGain = 1.0f - pumpDepth * (1.0f - pump.lookup (phase));
            if (i == 0)
                pumpPhase.store ((float) phase, std::memory_order_relaxed);

            envL += (targetL - envL) * (targetL > envL ? attack : release);
            envR += (targetR - envR) * (targetR > envR ? attack : release);
            bypassL += (1.0f - depth * (1.0f - envL) - bypassL) * 0.5f;
            bypassR += (1.0f - depth * (1.0f - envR) - bypassR) * 0.5f;
            gL = bypassL * pumpGain;
            gR = bypassR * pumpGain;
        }
        else
        {
            // Transport arrêté : le son passe sans gate (retour en douceur)
            bypassL += (1.0f - bypassL) * bypassCoef;
            bypassR += (1.0f - bypassR) * bypassCoef;
            envL = envR = 1.0f;
            gL = bypassL;
            gR = bypassR;
        }

        const float inL = left[i], inR = right[i];
        left[i] = (inL + (inL * gL - inL) * mix) * outGain;
        if (numCh > 1)
            right[i] = (inR + (inR * gR - inR) * mix) * outGain;
    }

    if (! host.playing)
    {
        playingStep.store (-1, std::memory_order_relaxed);
        pumpPhase.store (-1.0f, std::memory_order_relaxed);
    }
    gainL.store (gL, std::memory_order_relaxed);
    gainR.store (gR, std::memory_order_relaxed);
}

void StrobeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("gate", gate.toString(), nullptr);
    state.setProperty ("pump", pump.toString(), nullptr);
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
    if (state.hasProperty ("pump"))
        pump.fromString (state.getProperty ("pump").toString());
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* StrobeAudioProcessor::createEditor() { return new StrobeAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StrobeAudioProcessor(); }
