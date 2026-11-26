#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/EditorShell.h>

namespace
{
const char* bandPrefix[] = { "lo", "mid", "hi" };
const juce::StringArray typeChoices { "TUBE", "CLIP", "FOLD", "RECT", "CRUSH" };
constexpr int osStages = 2; // 2 étages de x2 = suréchantillonnage 4x

/** Rapport RMS sortie / entrée de la courbe pour un sinus d'amplitude amp (drive g compris). */
float sineGain (int type, float amp, float g, float bits)
{
    constexpr int points = 24;
    double in = 0.0, out = 0.0;
    for (int k = 0; k < points; ++k)
    {
        const float x = amp * std::sin (juce::MathConstants<float>::twoPi * ((float) k + 0.5f) / (float) points);
        const float y = grind::shape (type, x * g, bits);
        in += (double) x * x;
        out += (double) y * y;
    }
    // le coupe-continu retire la moyenne : on l'enlève aussi de l'estimation
    double mean = 0.0;
    for (int k = 0; k < points; ++k)
        mean += grind::shape (type, amp * g * std::sin (juce::MathConstants<float>::twoPi * ((float) k + 0.5f) / (float) points), bits);
    mean /= points;
    out = juce::jmax (0.0, out - points * mean * mean);
    return (float) std::sqrt (out / juce::jmax (1.0e-20, in));
}
} // namespace

juce::String GrindAudioProcessor::bandParam (int band, const char* name) { return juce::String (bandPrefix[band]) + name; }

juce::AudioProcessorValueTreeState::ParameterLayout GrindAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto floatParam = [&] (const String& id, const String& name, NormalisableRange<float> r, float def, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto db = [] (float v) { return (v > 0.0f ? "+" : "") + String (v, 1) + " dB"; };
    auto hz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz"; };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };

    NormalisableRange<float> lowRange { 40.0f, 600.0f };
    lowRange.setSkewForCentre (150.0f);
    NormalisableRange<float> highRange { 800.0f, 10000.0f };
    highRange.setSkewForCentre (2500.0f);
    NormalisableRange<float> toneRange { 1000.0f, 20000.0f };
    toneRange.setSkewForCentre (6000.0f);
    floatParam ("lowx", "Low Crossover", lowRange, 150.0f, hz);
    floatParam ("highx", "High Crossover", highRange, 2500.0f, hz);

    const char* bandNames[] = { "Low", "Mid", "High" };
    const float driveDefaults[] = { 12.0f, 18.0f, 6.0f };
    const int typeDefaults[] = { grind::tube, grind::clip, grind::tube };
    for (int b = 0; b < numBands; ++b)
    {
        const String n (bandNames[b]);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandParam (b, "on"), 1 }, n + " Drive On", true));
        floatParam (bandParam (b, "drive"), n + " Drive", { 0.0f, 48.0f }, driveDefaults[b], [] (float v) { return String (v, 1) + " dB"; });
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { bandParam (b, "type"), 1 }, n + " Type", typeChoices, typeDefaults[b]));
        floatParam (bandParam (b, "level"), n + " Level", { -24.0f, 12.0f }, 0.0f, db);
    }
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "listen", 1 }, "Listen", StringArray { "ALL", "LOW", "MID", "HIGH" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "autogain", 1 }, "Auto Gain", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "monobass", 1 }, "Mono Bass", false));
    floatParam ("tone", "Tone", toneRange, 20000.0f, [] (float v) { return v >= 19900.0f ? String ("OPEN") : (v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"); });
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 1.0f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, db);
    return layout;
}

const std::vector<ravie::ui::FactoryPreset>& GrindAudioProcessor::factoryPresets()
{
    // Index des types : 0 TUBE, 1 CLIP, 2 FOLD, 3 RECT, 4 CRUSH
    static const std::vector<ravie::ui::FactoryPreset> presets {
        { "INIT", {} },
        { "GABBER KICK", { { "lowx", 120 }, { "highx", 3000 }, { "lodrive", 30 }, { "lotype", 1 }, { "lolevel", 0 }, { "middrive", 36 }, { "midtype", 1 },
                           { "midlevel", -3 }, { "hidrive", 12 }, { "hitype", 0 }, { "hilevel", -6 }, { "monobass", 1 }, { "tone", 9000 } } },
        { "RAWSTYLE SCREECH", { { "lowx", 180 }, { "highx", 2200 }, { "lodrive", 18 }, { "lotype", 0 }, { "middrive", 32 }, { "midtype", 3 },
                                { "hidrive", 24 }, { "hitype", 2 }, { "hilevel", -4 }, { "monobass", 1 }, { "tone", 12000 } } },
        { "ACID BURN", { { "lowx", 200 }, { "highx", 3500 }, { "lodrive", 6 }, { "lotype", 0 }, { "middrive", 26 }, { "midtype", 2 }, { "midlevel", -2 },
                         { "hidrive", 10 }, { "hitype", 0 }, { "tone", 14000 } } },
        { "INDUSTRIAL", { { "lowx", 150 }, { "highx", 1800 }, { "lodrive", 24 }, { "lotype", 1 }, { "middrive", 40 }, { "midtype", 4 }, { "midlevel", -4 },
                          { "hidrive", 30 }, { "hitype", 4 }, { "hilevel", -8 }, { "monobass", 1 } } },
        { "HOOVER FUZZ", { { "lowx", 250 }, { "highx", 4000 }, { "loon", 0 }, { "middrive", 22 }, { "midtype", 0 }, { "hidrive", 14 },
                           { "hitype", 1 }, { "hilevel", -3 }, { "tone", 11000 } } },
        { "BREAKS CRUNCH", { { "lowx", 100 }, { "highx", 5000 }, { "loon", 0 }, { "middrive", 20 }, { "midtype", 4 }, { "hidrive", 8 }, { "hitype", 4 },
                             { "mix", 0.7f } } },
        { "WARM TAPE", { { "lowx", 120 }, { "highx", 6000 }, { "lodrive", 6 }, { "lotype", 0 }, { "middrive", 9 }, { "midtype", 0 }, { "hidrive", 3 },
                         { "hitype", 0 }, { "tone", 13000 } } },
        { "TERROR", { { "lowx", 90 }, { "highx", 2000 }, { "lodrive", 42 }, { "lotype", 1 }, { "middrive", 44 }, { "midtype", 3 }, { "midlevel", -4 },
                      { "hidrive", 36 }, { "hitype", 2 }, { "hilevel", -9 }, { "monobass", 1 }, { "tone", 8000 } } },
    };
    return presets;
}

const juce::String GrindAudioProcessor::getProgramName (int index)
{
    const auto& p = factoryPresets();
    return index >= 0 && index < (int) p.size() ? juce::String (p[(size_t) index].name) : juce::String();
}

void GrindAudioProcessor::loadFactoryPreset (int index)
{
    const auto& p = factoryPresets();
    if (index < 0 || index >= (int) p.size())
        return;
    ravie::ui::applyFactoryPreset (apvts, p[(size_t) index]);
    presetIndex.store (index);
}

GrindAudioProcessor::GrindAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    splitLow.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    splitHigh.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    lowAllpass.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
}

bool GrindAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void GrindAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = juce::jmax (16, samplesPerBlock);

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
    for (auto* f : { &splitLow, &splitHigh, &lowAllpass })
    {
        f->prepare (spec);
        f->reset();
    }
    lastLowX = lastHighX = lastTone = -1.0f;

    for (int b = 0; b < numBands; ++b)
    {
        oversamplers[(size_t) b] = std::make_unique<juce::dsp::Oversampling<float>> (
            2, osStages, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversamplers[(size_t) b]->initProcessing ((size_t) maxBlock);
        bandBuffers[(size_t) b].setSize (2, maxBlock);
        envIn[(size_t) b] = envOut[(size_t) b] = 0.0f;
        makeup[(size_t) b] = gainTarget[(size_t) b] = 1.0f;
        estimateCounter[(size_t) b] = 0;
        dcX[(size_t) b] = dcY[(size_t) b] = {};
        driveSmooth[(size_t) b].reset (sr, 0.03);
        driveSmooth[(size_t) b].setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue (bandParam (b, "drive"))->load()));
        levelSmooth[(size_t) b].reset (sr, 0.03);
        levelSmooth[(size_t) b].setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue (bandParam (b, "level"))->load()));
    }
    latency = (int) std::round (oversamplers[0]->getLatencyInSamples());
    setLatencySamples (latency);
    for (auto& d : dryDelay)
        d.assign ((size_t) latency + 1, 0.0f);
    dryWrite = 0;
    dryBuffer.setSize (2, maxBlock);

    dcCoef = std::exp (-2.0f * juce::MathConstants<float>::pi * 8.0f / (float) sr);
    envCoef = std::exp (-1.0f / (0.1f * (float) sr));
    makeupCoef = 1.0f - std::exp (-1.0f / (0.05f * (float) sr));
    makeupFall = 1.0f - std::exp (-1.0f / (0.002f * (float) sr));
    targets.assign ((size_t) maxBlock, 1.0f);
    mixSmooth.reset (sr, 0.03);
    mixSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load());
    outSmooth.reset (sr, 0.03);
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    for (auto& t : toneFilters)
        t.reset();
}

void GrindAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    const int total = buffer.getNumSamples();
    if (numCh == 0 || total == 0 || oversamplers[0] == nullptr)
        return;

    std::array<double, numBands> sumIn {}, sumOut {};
    float peak = 0.0f;
    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);
        float* chans[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (numCh > 1 ? 1 : 0, start) };
        processChunk (chans, numCh, n);
        for (int b = 0; b < numBands; ++b)
        {
            sumIn[(size_t) b] += envIn[(size_t) b];
            sumOut[(size_t) b] += envOut[(size_t) b];
        }
        for (int c = 0; c < numCh; ++c)
            peak = juce::jmax (peak, juce::FloatVectorOperations::findMaximum (chans[c], n), -juce::FloatVectorOperations::findMinimum (chans[c], n));
    }
    const int chunks = (total + maxBlock - 1) / maxBlock;
    for (int b = 0; b < numBands; ++b)
    {
        bandIn[(size_t) b].store (std::sqrt ((float) (sumIn[(size_t) b] / chunks)), std::memory_order_relaxed);
        bandOut[(size_t) b].store (std::sqrt ((float) (sumOut[(size_t) b] / chunks)), std::memory_order_relaxed);
    }
    outPeak.store (juce::jmax (peak, outPeak.load (std::memory_order_relaxed) * 0.92f), std::memory_order_relaxed);
}

void GrindAudioProcessor::processChunk (float* const* channels, int numCh, int n)
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };

    // --- Fréquences de coupure ---
    const float lowX = get ("lowx");
    const float highX = juce::jmax (lowX * 2.0f, get ("highx"));
    if (lowX != lastLowX)
    {
        splitLow.setCutoffFrequency (lowX);
        lastLowX = lowX;
    }
    if (highX != lastHighX)
    {
        splitHigh.setCutoffFrequency (highX);
        lowAllpass.setCutoffFrequency (highX);
        lastHighX = highX;
    }
    const bool monoBass = get ("monobass") > 0.5f;

    // --- Séparation en 3 bandes + copie du son sec retardé ---
    for (int i = 0; i < n; ++i)
    {
        float lo[2] {}, mid[2] {}, hi[2] {};
        for (int c = 0; c < 2; ++c)
        {
            const float x = channels[juce::jmin (c, numCh - 1)][i];
            float rest = 0.0f;
            splitLow.processSample (c, x, lo[c], rest);
            lo[c] = lowAllpass.processSample (c, lo[c]);
            splitHigh.processSample (c, rest, mid[c], hi[c]);

            auto& d = dryDelay[(size_t) c];
            d[(size_t) dryWrite] = x;
            dryBuffer.setSample (c, i, d[(size_t) ((dryWrite + 1) % (int) d.size())]);
        }
        dryWrite = (dryWrite + 1) % (int) dryDelay[0].size();
        if (monoBass)
            lo[0] = lo[1] = 0.5f * (lo[0] + lo[1]);
        for (int c = 0; c < 2; ++c)
        {
            bandBuffers[0].setSample (c, i, lo[c]);
            bandBuffers[1].setSample (c, i, mid[c]);
            bandBuffers[2].setSample (c, i, hi[c]);
        }
    }

    // --- Distorsion de chaque bande, à 4x ---
    const int listen = (int) get ("listen");
    const bool autoGain = get ("autogain") > 0.5f;
    for (int b = 0; b < numBands; ++b)
    {
        const bool on = get (bandParam (b, "on")) > 0.5f;
        const int type = (int) get (bandParam (b, "type"));
        const float driveDb = get (bandParam (b, "drive"));
        const float bits = grind::crushBits (driveDb);
        auto& ds = driveSmooth[(size_t) b];
        ds.setTargetValue (juce::Decibels::decibelsToGain (driveDb));
        const float g0 = ds.getCurrentValue();
        ds.skip (n);
        const float g1 = ds.getCurrentValue();

        auto& buf = bandBuffers[(size_t) b];
        // Niveau d'entrée de la bande (affichage) et AUTO GAIN : toutes les 32 valeurs, on calcule
        // de combien la courbe changerait le volume d'un sinus de ce niveau, et on compense d'autant.
        // (Estimation faite avant la distorsion : pas de retard, pas d'emballement au démarrage.)
        auto& ei = envIn[(size_t) b];
        auto& tg = gainTarget[(size_t) b];
        auto& counter = estimateCounter[(size_t) b];
        for (int i = 0; i < n; ++i)
        {
            const float l = buf.getSample (0, i), r = buf.getSample (1, i);
            ei = ei * envCoef + (1.0f - envCoef) * 0.5f * (l * l + r * r);
            if (++counter >= 32)
            {
                counter = 0;
                const float amp = std::sqrt (2.0f * ei);
                if (on && amp > 1.0e-5f)
                {
                    const float g = g0 + (g1 - g0) * (float) i / (float) n;
                    tg = juce::jlimit (0.03f, 2.0f, 1.0f / juce::jmax (1.0e-4f, sineGain (type, amp, g, bits)));
                }
                else if (! on)
                    tg = 1.0f;
            }
            targets[(size_t) i] = tg;
        }

        juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), 2, (size_t) n);
        auto up = oversamplers[(size_t) b]->processSamplesUp (block);
        if (on)
        {
            const int un = (int) up.getNumSamples();
            for (size_t c = 0; c < 2; ++c)
            {
                float* s = up.getChannelPointer (c);
                for (int i = 0; i < un; ++i)
                {
                    const float g = g0 + (g1 - g0) * (float) i / (float) un;
                    s[i] = grind::shape (type, s[i] * g, bits);
                }
            }
        }
        oversamplers[(size_t) b]->processSamplesDown (block);

        // Coupe-continu (RECT et TUBE en créent), niveau de sortie, AUTO GAIN
        auto& eo = envOut[(size_t) b];
        auto& mk = makeup[(size_t) b];
        auto& ls = levelSmooth[(size_t) b];
        ls.setTargetValue (juce::Decibels::decibelsToGain (get (bandParam (b, "level"))));
        const bool audible = listen == 0 || listen == b + 1;
        for (int i = 0; i < n; ++i)
        {
            float l = buf.getSample (0, i), r = buf.getSample (1, i);
            if (on)
            {
                auto& x = dcX[(size_t) b];
                auto& y = dcY[(size_t) b];
                y[0] = l - x[0] + dcCoef * y[0];
                x[0] = l;
                y[1] = r - x[1] + dcCoef * y[1];
                x[1] = r;
                l = y[0];
                r = y[1];
            }
            eo = eo * envCoef + (1.0f - envCoef) * 0.5f * (l * l + r * r);
            const float target = autoGain ? targets[(size_t) i] : 1.0f;
            mk += (target - mk) * (target < mk ? makeupFall : makeupCoef); // baisse vite, remonte doucement
            const float gain = ls.getNextValue() * mk * (audible ? 1.0f : 0.0f);
            buf.setSample (0, i, l * gain);
            buf.setSample (1, i, r * gain);
        }
    }

    // --- Recollage, TONE, MIX, OUTPUT ---
    const float tone = get ("tone");
    if (tone != lastTone)
    {
        for (auto& t : toneFilters)
            t.setLowpass (sampleRate, tone, 0.707);
        lastTone = tone;
    }
    const bool toneOn = tone < 19900.0f;
    mixSmooth.setTargetValue (get ("mix"));
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    for (int i = 0; i < n; ++i)
    {
        const float mix = mixSmooth.getNextValue(), out = outSmooth.getNextValue();
        for (int c = 0; c < numCh; ++c)
        {
            float wet = bandBuffers[0].getSample (c, i) + bandBuffers[1].getSample (c, i) + bandBuffers[2].getSample (c, i);
            if (toneOn)
                wet = toneFilters[(size_t) c].process (wet);
            const float dry = dryBuffer.getSample (c, i);
            channels[c][i] = (dry + (wet - dry) * mix) * out;
        }
    }
}

void GrindAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GrindAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store ((int) state.getProperty ("preset", -1));
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* GrindAudioProcessor::createEditor() { return new ravie::ui::EditorShell<GrindAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GrindAudioProcessor(); }
