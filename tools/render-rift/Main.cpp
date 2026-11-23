// Fait passer une boucle de test dans RIFT et écrit le résultat en WAV.
// Usage : RiftRender <sortie.wav> [bpm] [mesures] [--dry dry.wav] [--ui capture.png] [--mix 0..1]

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <random>

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (true);
        return info;
    }
};

void setParam (juce::AudioProcessorValueTreeState& apvts, const char* id, float value)
{
    auto* p = apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

/** Arpège de do mineur en croches (dents de scie filtrées) + kick / caisse claire. */
juce::AudioBuffer<float> makeTestLoop (double sr, double bpm, int bars)
{
    const int total = (int) (bars * 4 * 60.0 / bpm * sr);
    juce::AudioBuffer<float> buf (2, total);
    buf.clear();
    const double eighth = 60.0 / bpm / 2.0 * sr;
    const double notes[] = { 261.63, 311.13, 392.0, 466.16, 523.25, 466.16, 392.0, 311.13 };
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
    double phase = 0.0;
    float lp = 0.0f;

    for (int n = 0; n < total; ++n)
    {
        const int step = (int) (n / eighth);
        const double t = (n - step * eighth) / sr;
        const double f = notes[step % 8] * (step % 16 >= 8 ? 0.5 : 1.0);
        phase += f / sr;
        phase -= std::floor (phase);
        const float saw = (float) (2.0 * phase - 1.0);
        lp += (saw - lp) * 0.15f;
        float s = lp * (float) std::exp (-t * 7.0) * 0.35f;

        const int beatStep = step % 4;
        if (beatStep == 0) // kick sur chaque noire
            s += (float) (std::sin (2.0 * juce::MathConstants<double>::pi * (45.0 + 90.0 * std::exp (-t * 35.0)) * t) * std::exp (-t * 10.0)) * 0.5f;
        if (beatStep == 2 && (step / 4) % 2 == 1) // caisse claire
            s += noise (rng) * (float) std::exp (-t * 18.0) * 0.25f;

        buf.setSample (0, n, s);
        buf.setSample (1, n, s);
    }
    return buf;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sr)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    if (argc < 2)
    {
        std::cerr << "Usage: RiftRender <out.wav> [bpm] [bars] [--dry dry.wav] [--ui capture.png]\n";
        return 1;
    }

    const double bpm = argc > 2 ? std::atof (argv[2]) : 120.0;
    const int bars = argc > 3 ? std::atoi (argv[3]) : 8;
    juce::String uiFile;
    float forcedMix = -1.0f;
    constexpr double sr = 48000.0;
    constexpr int blockSize = 512;

    auto input = makeTestLoop (sr, bpm, bars);
    for (int a = 1; a + 1 < argc; ++a)
    {
        if (juce::String (argv[a]) == "--dry")
            writeWav (cwd.getChildFile (argv[a + 1]), input, sr);
        if (juce::String (argv[a]) == "--ui")
            uiFile = argv[a + 1];
        if (juce::String (argv[a]) == "--mix")
            forcedMix = (float) std::atof (argv[a + 1]);
    }

    RiftAudioProcessor proc;
    FakePlayHead playHead;
    playHead.bpm = bpm;
    proc.setPlayHead (&playHead);
    proc.setPlayConfigDetails (2, 2, sr, blockSize);
    proc.prepareToPlay (sr, blockSize);
    auto& apvts = proc.apvts;
    setParam (apvts, "stutter", 0.3f);
    setParam (apvts, "spread", 0.4f);

    bool stress = false;
    for (int a = 1; a < argc; ++a)
        stress = stress || juce::String (argv[a]) == "--stress";
    if (stress) // réglages extrêmes : tout au maximum
        for (auto [id, v] : { std::pair { "size", 1000.0f }, { "density", 60.0f }, { "spray", 1.0f }, { "spread", 1.0f },
                               { "feedback", 0.9f }, { "dfb", 0.95f }, { "dmix", 1.0f }, { "rmix", 1.0f }, { "rsize", 1.0f },
                               { "chaos", 1.0f }, { "stutter", 1.0f }, { "width", 1.0f }, { "cloud", 1.0f } })
            setParam (apvts, id, v);

    const int total = input.getNumSamples();
    juce::AudioBuffer<float> out (2, total);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    bool finite = true;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    bool snapped = false;

    for (int pos = 0; pos < total; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, total - pos);
        const double bar = pos / (sr * 240.0 / bpm);

        // Scénario : texture douce → grains plus durs et pitchés → FREEZE → retour
        setParam (apvts, "freeze", (bar >= 5.0 && bar < 6.5) ? 1.0f : 0.0f);
        setParam (apvts, "pitch", stress ? 24.0f : (bar >= 3.0 && bar < 5.0 ? 12.0f : 0.0f));
        setParam (apvts, "shape", bar >= 3.0 ? 0.8f : 0.2f);
        setParam (apvts, "mix", forcedMix >= 0.0f ? forcedMix : (bar >= 5.0 && bar < 6.5 ? 0.85f : 0.5f));

        playHead.ppq = pos / sr * bpm / 60.0;
        block.setSize (2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch)
            block.copyFrom (ch, 0, input, ch, pos, n);
        midi.clear();
        proc.processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);

        const float m = block.getMagnitude (0, n);
        finite = finite && std::isfinite (m);
        peak = juce::jmax (peak, m);

        // Capture d'écran au milieu : l'éditeur est ouvert un peu avant pour accumuler les traces
        const int snapAt = (int) (sr * 240.0 / bpm * 3.6);
        const int openAt = snapAt - (int) (sr * 0.8);
        if (uiFile.isNotEmpty() && editor == nullptr && pos >= openAt)
            editor.reset (proc.createEditor());
        if (editor != nullptr && ! snapped)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1000 * blockSize / (int) sr + 1);
        if (editor != nullptr && ! snapped && pos >= snapAt)
        {
            snapped = true;
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            const auto png = cwd.getChildFile (uiFile);
            png.deleteFile();
            juce::FileOutputStream os (png);
            juce::PNGImageFormat().writeImageToStream (image, os);
            std::cout << "UI: " << png.getFullPathName() << "\n";
        }
    }

    editor.reset();
    if (! writeWav (cwd.getChildFile (argv[1]), out, sr))
        return 1;

    std::cout << "OK: " << argv[1] << " (" << total / sr << " s, peak " << juce::Decibels::gainToDecibels (peak)
              << " dBFS, input peak " << juce::Decibels::gainToDecibels (input.getMagnitude (0, total)) << " dBFS, stutters "
              << proc.visStutter.load() << ")\n";
    if (! finite || peak < 0.01f || peak > 4.0f)
    {
        std::cerr << "ECHEC: niveau anormal\n";
        return 2;
    }
    return 0;
}
