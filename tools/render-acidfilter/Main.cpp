// Fait passer une boucle de test dans AcidFilter et écrit le résultat en WAV.
//
// Usage : AcidFilterRender <sortie.wav> [bpm] [mesures] [seq|input] [--dry dry.wav]
//         AcidFilterRender --ui <capture.png>

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <random>

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 138.0, ppq = 0.0;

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

/** Boucle de test : kick 4/4, charleston en doubles-croches, accord de do mineur en dents de scie. */
juce::AudioBuffer<float> makeTestLoop (double sampleRate, double bpm, int bars)
{
    const int total = (int) (bars * 4 * 60.0 / bpm * sampleRate);
    juce::AudioBuffer<float> buf (2, total);
    buf.clear();

    const double sixteenth = 60.0 / bpm / 4.0 * sampleRate;
    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);

    const double chord[] = { 65.41, 77.78, 98.0, 130.81, 155.56 }; // C2 Eb2 G2 C3 Eb3
    double phases[5][2] = {};
    float hpState = 0.0f;

    for (int n = 0; n < total; ++n)
    {
        const double stepPos = n / sixteenth;
        const int step = (int) stepPos;
        const double t = (stepPos - step) * sixteenth / sampleRate; // temps depuis le début du pas

        float kick = 0.0f;
        if (step % 4 == 0)
        {
            const double f = 50.0 + 120.0 * std::exp (-t * 30.0);
            kick = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * f * t) * std::exp (-t * 9.0)) * 0.8f;
        }

        const float rawNoise = noise (rng);
        const float hp = rawNoise - hpState;
        hpState = rawNoise;
        const float hat = hp * (float) std::exp (-t * (step % 2 == 1 ? 25.0 : 60.0)) * 0.12f;

        for (int ch = 0; ch < 2; ++ch)
        {
            float pad = 0.0f;
            for (int v = 0; v < 5; ++v)
            {
                const double detune = ch == 0 ? 0.997 : 1.003;
                phases[v][ch] += chord[v] * detune / sampleRate;
                phases[v][ch] -= std::floor (phases[v][ch]);
                pad += (float) (2.0 * phases[v][ch] - 1.0);
            }
            buf.setSample (ch, n, 0.5f * (kick + hat + pad * 0.09f));
        }
    }
    return buf;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto cwd = juce::File::getCurrentWorkingDirectory();

    if (argc < 2)
    {
        std::cerr << "Usage: AcidFilterRender <out.wav> [bpm] [bars] [seq|input] [--dry dry.wav]\n"
                     "       AcidFilterRender --ui <capture.png>\n";
        return 1;
    }

    if (juce::String (argv[1]) == "--ui" && argc > 2)
    {
        AcidFilterAudioProcessor proc;
        proc.playingStep = 5;
        proc.displayCutoff = 900.0f;
        proc.displayK = AcidFilterAudioProcessor::resonanceToK (0.7f);
        proc.displayEnv = 0.6f;
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        juce::Thread::sleep (200);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200); // laisse les timers peindre
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto png = cwd.getChildFile (argv[2]);
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (image, os);
        std::cout << "UI: " << png.getFullPathName() << "\n";
        return 0;
    }

    const double bpm = argc > 2 ? std::atof (argv[2]) : 138.0;
    const int bars = argc > 3 ? std::atoi (argv[3]) : 8;
    const bool inputMode = argc > 4 && juce::String (argv[4]) == "input";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480;

    auto input = makeTestLoop (sampleRate, bpm, bars);
    for (int a = 1; a + 1 < argc; ++a)
        if (juce::String (argv[a]) == "--dry")
            writeWav (cwd.getChildFile (argv[a + 1]), input, sampleRate);

    AcidFilterAudioProcessor proc;
    FakePlayHead playHead;
    playHead.bpm = bpm;
    proc.setPlayHead (&playHead);
    proc.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    proc.prepareToPlay (sampleRate, blockSize);
    auto& apvts = proc.apvts;
    if (inputMode)
        setParam (apvts, "source", 2.0f);

    const int total = input.getNumSamples();
    juce::AudioBuffer<float> out (2, total);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    bool finite = true;

    for (int pos = 0; pos < total; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, total - pos);
        const double t = (double) pos / total;
        const double sweep = std::sin (t * juce::MathConstants<double>::pi);

        setParam (apvts, "cutoff", (float) (120.0 + 1400.0 * sweep * sweep));
        setParam (apvts, "reso", (float) (0.5 + 0.5 * t));      // jusqu'à l'auto-oscillation à la fin
        setParam (apvts, "drive", (float) (0.2 + 0.6 * t));

        playHead.ppq = pos / sampleRate * bpm / 60.0;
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
    }

    if (! writeWav (cwd.getChildFile (argv[1]), out, sampleRate))
    {
        std::cerr << "Impossible d'écrire la sortie\n";
        return 1;
    }

    std::cout << "OK: " << argv[1] << "  (" << total / sampleRate << " s, peak " << juce::Decibels::gainToDecibels (peak)
              << " dBFS, input peak " << juce::Decibels::gainToDecibels (input.getMagnitude (0, total)) << " dBFS)\n";

    if (! finite || peak < 0.01f || peak > 4.0f)
    {
        std::cerr << "ECHEC: niveau anormal\n";
        return 2;
    }
    return 0;
}
