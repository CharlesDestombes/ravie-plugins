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
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scene", 1 }, "Scene", StringArray { "TUNNEL", "PARTICLES", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH", "AUTO" }, autoScene));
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
    currentSampleRate.store (sampleRate);
}

void PrismAudioProcessor::copyRecent (float* left, float* right, int n) const noexcept
{
    n = juce::jlimit (1, ringSize, n);
    const int w = ringWrite.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
    {
        const int idx = (w - n + i + ringSize) % ringSize;
        left[i] = ringL[(size_t) idx];
        right[i] = ringR[(size_t) idx];
    }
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

    int w = ringWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        ringL[(size_t) w] = left[i];
        ringR[(size_t) w] = right != nullptr ? right[i] : left[i];
        w = (w + 1) % ringSize;
    }
    ringWrite.store (w, std::memory_order_release);

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    hostPpq.store (host.ppq);
    hostBpm.store (host.bpm);
    hostPlaying.store (host.playing);
    hostStampMs.store (juce::Time::getMillisecondCounterHiRes());
}

void PrismAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("version", 2, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    // Version 1 (3 scènes) : AUTO était l'index 3, c'est maintenant SCOPE -> on remet AUTO
    if ((int) state.getProperty ("version", 1) < 2)
        for (auto child : state)
            if (child.getProperty ("id").toString() == "scene" && (int) child.getProperty ("value") == 3)
                child.setProperty ("value", autoScene, nullptr);
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* PrismAudioProcessor::createEditor() { return new ravie::ui::EditorShell<PrismAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismAudioProcessor(); }
