// Rend quelques mesures d'Acid303 dans un fichier WAV, en simulant Ableton
// (tempo, position de lecture) et en automatisant le cutoff et la résonance.
//
// Usage : Acid303Render <sortie.wav> [bpm] [mesures] [--random]

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 138.0;
    double ppq = 0.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (true);
        info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return info;
    }
};

void setParam (juce::AudioProcessorValueTreeState& apvts, const char* id, float value)
{
    auto* p = apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    if (argc < 2)
    {
        std::cerr << "Usage: Acid303Render <out.wav> [bpm] [bars] [--random]\n"
                     "       Acid303Render --ui <capture.png>\n";
        return 1;
    }

    // Capture de l'interface (nécessite un écran, ou xvfb-run sous Linux)
    if (juce::String (argv[1]) == "--ui" && argc > 2)
    {
        Acid303AudioProcessor proc;
        proc.playingStep = 5;
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const juce::File png = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (image, os);
        std::cout << "UI: " << png.getFullPathName() << "\n";
        return 0;
    }

    const juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    const double bpm = argc > 2 ? std::atof (argv[2]) : 138.0;
    const int bars = argc > 3 ? std::atoi (argv[3]) : 8;
    const bool random = argc > 4 && juce::String (argv[4]) == "--random";

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480;

    Acid303AudioProcessor proc;
    FakePlayHead playHead;
    playHead.bpm = bpm;
    proc.setPlayHead (&playHead);
    proc.setPlayConfigDetails (0, 2, sampleRate, blockSize);
    proc.prepareToPlay (sampleRate, blockSize);

    if (random)
        acid::PatternGenerator().randomise (proc.pattern);

    auto& apvts = proc.apvts;
    setParam (apvts, "drive", 0.35f);

    const double totalBeats = bars * 4.0;
    const int totalSamples = (int) (totalBeats * 60.0 / bpm * sampleRate);
    juce::AudioBuffer<float> out (2, totalSamples);
    juce::AudioBuffer<float> block (2, blockSize);
    juce::MidiBuffer midi;

    float peak = 0.0f;
    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, totalSamples - pos);
        const double t = (double) pos / totalSamples; // 0 → 1 sur tout le rendu

        // Automation façon "live" : le cutoff s'ouvre puis se referme, la résonance monte
        const double sweep = std::sin (t * juce::MathConstants<double>::pi);
        setParam (apvts, "cutoff", (float) (150.0 + 1800.0 * sweep * sweep));
        setParam (apvts, "reso", (float) (0.55 + 0.4 * t));
        setParam (apvts, "envmod", (float) (0.35 + 0.5 * sweep));

        playHead.ppq = pos / sampleRate * bpm / 60.0;
        block.setSize (2, n, false, false, true);
        midi.clear();
        proc.processBlock (block, midi);

        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);
        peak = juce::jmax (peak, block.getMagnitude (0, 0, n));
    }

    outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (outFile.createOutputStream().release());
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                   .withSampleRate (sampleRate)
                                                   .withNumChannels (2)
                                                   .withBitsPerSample (24));
    if (writer == nullptr)
    {
        std::cerr << "Impossible d'écrire " << outFile.getFullPathName() << "\n";
        return 1;
    }
    writer->writeFromAudioSampleBuffer (out, 0, totalSamples);
    writer.reset();

    std::cout << "OK: " << outFile.getFullPathName() << "  (" << totalSamples / sampleRate << " s, peak "
              << juce::Decibels::gainToDecibels (peak) << " dBFS)\n";

    // Contrôles de base : du son, pas de NaN, pas d'écrêtage numérique
    if (peak < 0.01f || ! std::isfinite (peak) || peak > 1.5f)
    {
        std::cerr << "ECHEC: niveau anormal\n";
        return 2;
    }
    return 0;
}
