// Outil de dev HAMMER :
//   HammerRender presets <out.wav>              : une frappe de chaque preset d'usine, à la suite
//   HammerRender loop <out.wav> <preset> [bpm]  : 4 mesures de kick 4/4 avec un preset
//   HammerRender ui <capture.png> [preset]      : capture de l'interface
//   HammerRender stress                         : réglages extrêmes, vérifie l'absence de NaN / explosion
//   HammerRender hit <out.wav> <preset> [id=valeur ...] : une frappe d'un preset modifié

#include "PluginProcessor.h"
#include "Presets.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
constexpr double sr = 48000.0;
constexpr int blockSize = 256;

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

/** Rend `seconds` secondes, avec des notes aux positions données (en échantillons). */
juce::AudioBuffer<float> renderHits (HammerAudioProcessor& proc, double seconds, const std::vector<int>& hits, int note = 36,
                                     float velocity = 1.0f)
{
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total), block (2, blockSize);
    for (int pos = 0; pos < total; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, total - pos);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer midi;
        for (int h : hits)
            if (h >= pos && h < pos + n)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, velocity), h - pos);
        proc.processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);
    }
    return out;
}

int findPreset (const juce::String& name)
{
    const auto& presets = hammer::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        if (name.equalsIgnoreCase (presets[i].name))
            return (int) i;
    return juce::jlimit (0, (int) presets.size() - 1, name.getIntValue());
}

/** Fréquence fondamentale estimée par passages à zéro sur une fenêtre. */
float estimateHz (const float* x, int n)
{
    int crossings = 0;
    for (int i = 1; i < n; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            ++crossings;
    return (float) crossings / ((float) n / (float) sr);
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const juce::String mode = argc > 1 ? argv[1] : "";

    HammerAudioProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, blockSize);
    proc.prepareToPlay (sr, blockSize);

    if (mode == "presets" && argc > 2)
    {
        const auto& presets = hammer::factoryPresets();
        juce::AudioBuffer<float> all (2, 0);
        for (size_t i = 0; i < presets.size(); ++i)
        {
            proc.loadFactoryPreset ((int) i);
            const auto p = proc.readParams();
            auto hit = renderHits (proc, p.totalLengthMs() * 0.001 + 0.25, { 0 });

            const float peak = hit.getMagnitude (0, 0, hit.getNumSamples());
            const int tailStart = (int) ((p.attackMs + p.holdMs) * 0.001 * sr);
            const float tailHz = estimateHz (hit.getReadPointer (0) + tailStart, (int) (0.08 * sr));
            bool finite = true;
            for (int s = 0; s < hit.getNumSamples(); ++s)
                finite = finite && std::isfinite (hit.getSample (0, s));
            std::cout << juce::String (presets[i].name).paddedRight (' ', 16) << " len " << juce::roundToInt (p.totalLengthMs())
                      << " ms, peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dBFS, tail ~"
                      << juce::roundToInt (tailHz) << " Hz" << (finite ? "" : "  !! NaN") << "\n";

            const int start = all.getNumSamples();
            all.setSize (2, start + hit.getNumSamples(), true, true);
            for (int ch = 0; ch < 2; ++ch)
                all.copyFrom (ch, start, hit, ch, 0, hit.getNumSamples());
        }
        return writeWav (cwd.getChildFile (argv[2]), all) ? 0 : 1;
    }

    if (mode == "loop" && argc > 3)
    {
        proc.loadFactoryPreset (findPreset (argv[3]));
        const double bpm = argc > 4 ? std::atof (argv[4]) : 180.0;
        const int beat = (int) (60.0 / bpm * sr);
        std::vector<int> hits;
        for (int b = 0; b < 16; ++b)
            hits.push_back (b * beat);
        auto out = renderHits (proc, 16 * 60.0 / bpm + 0.5, hits);
        std::cout << "loop peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())) << " dBFS\n";
        return writeWav (cwd.getChildFile (argv[2]), out) ? 0 : 1;
    }

    if (mode == "hit" && argc > 3)
    {
        proc.loadFactoryPreset (findPreset (argv[3]));
        std::vector<std::pair<juce::String, float>> values;
        for (auto* p : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                values.emplace_back (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
        for (int a = 4; a < argc; ++a)
        {
            const juce::String kv (argv[a]);
            for (auto& [id, v] : values)
                if (id == kv.upToFirstOccurrenceOf ("=", false, false))
                    v = kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
        hammer::applyValues (proc.apvts, values);
        auto out = renderHits (proc, proc.readParams().totalLengthMs() * 0.001 + 0.1, { 0 });
        return writeWav (cwd.getChildFile (argv[2]), out) ? 0 : 1;
    }

    if (mode == "ui" && argc > 2)
    {
        if (argc > 3)
            proc.loadFactoryPreset (findPreset (argv[3]));
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        renderHits (proc, 0.12, { 0 }); // une frappe : la tête de lecture apparaît
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto png = cwd.getChildFile (argv[2]);
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (image, os);
        std::cout << "UI: " << png.getFullPathName() << "\n";
        return 0;
    }

    if (mode == "stress")
    {
        // Toutes les combinaisons extrêmes des réglages les plus risqués
        int failures = 0;
        for (int type = 0; type < 4; ++type)
            for (float drive : { 0.0f, 1.0f })
                for (float pstart : { 0.0f, 72.0f })
                    for (float ptime : { 2.0f, 300.0f })
                        for (float crush : { 0.0f, 1.0f })
                        {
                            hammer::applyValues (proc.apvts, { { "dtype", (float) type }, { "drive", drive }, { "amount", 1.0f },
                                                               { "bite", 1.0f }, { "bfreq", 4000.0f }, { "pstart", pstart },
                                                               { "ptime", ptime }, { "crush", crush }, { "attack", 0.0f },
                                                               { "tail", 20.0f }, { "hold", 0.0f }, { "output", 6.0f },
                                                               { "clip", 0.0f }, { "click", 1.0f }, { "wave", 1.0f } });
                            // Rafale de notes très rapprochées (retrigger) + toutes les hauteurs
                            std::vector<int> hits;
                            for (int k = 0; k < 40; ++k)
                                hits.push_back (k * 37);
                            auto out = renderHits (proc, 0.3, hits, 127, 1.0f);
                            const float peak = out.getMagnitude (0, out.getNumSamples());
                            if (! std::isfinite (peak) || peak > 4.0f)
                            {
                                ++failures;
                                std::cout << "FAIL type " << type << " drive " << drive << " peak " << peak << "\n";
                            }
                        }
        std::cout << (failures == 0 ? "stress OK" : "stress FAILED") << "\n";
        return failures == 0 ? 0 : 2;
    }

    std::cerr << "Usage: HammerRender presets|loop|ui|stress ...\n";
    return 1;
}
