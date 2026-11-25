#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>

juce::AudioProcessorValueTreeState::ParameterLayout PrismAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto number = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> { 0.0f, 1.0f }, def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    };
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scene", 1 }, "Scene", StringArray { "TUNNEL", "PARTICLES", "KALEIDO", "AUTO" }, 3));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "autobars", 1 }, "Auto Every", StringArray { "4 BARS", "8 BARS", "16 BARS", "32 BARS" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "palette", 1 }, "Palette",
                                                        StringArray { "RAVIE", "ACID", "ICE", "FIRE", "TOXIC", "MONO" }, 0));
    number ("sens", "Sensitivity", 0.5f);
    number ("speed", "Speed", 0.5f);
    number ("trails", "Trails", 0.5f);
    number ("intensity", "Intensity", 0.7f);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "safe", 1 }, "Flash Safe", true));
    return layout;
}

PrismAudioProcessor::PrismAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

bool PrismAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void PrismAudioProcessor::prepareToPlay (double sampleRate, int)
{
    analyzer.prepare (sampleRate);
}

double PrismAudioProcessor::currentPpq() const noexcept
{
    const double ppq = hostPpq.load();
    if (! hostPlaying.load())
        return ppq;
    const double elapsedMs = juce::jlimit (0.0, 500.0, juce::Time::getMillisecondCounterHiRes() - hostStampMs.load());
    return ppq + elapsedMs / 60000.0 * hostBpm.load();
}

void PrismAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    // Le son n'est jamais modifié : on l'analyse seulement.
    const int n = buffer.getNumSamples();
    const float* left = buffer.getReadPointer (0);
    const float* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr;
    analyzer.process (left, right, n, apvts.getRawParameterValue ("sens")->load(), features);

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    hostPpq.store (host.ppq);
    hostBpm.store (host.bpm);
    hostPlaying.store (host.playing);
    hostStampMs.store (juce::Time::getMillisecondCounterHiRes());
}

void PrismAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* PrismAudioProcessor::createEditor() { return new ravie::ui::EditorShell<PrismAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismAudioProcessor(); }
