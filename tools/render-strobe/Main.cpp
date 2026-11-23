// StrobeRender <sortie.wav> [--ui capture.png]
// Nappe de "supersaw" tenue (138 BPM) passée dans STROBE ; mesure le niveau de chaque double-croche
// et le compare au motif du gate.

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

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
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    constexpr double sr = 48000.0, bpm = 138.0;
    constexpr int block = 256;
    const int total = (int) (8 * 4 * 60.0 / bpm * sr);

    // Nappe : accord de la mineur, 7 dents de scie désaccordées par note
    juce::AudioBuffer<float> in (2, total);
    const double notes[] = { 220.0, 261.63, 329.63, 440.0 };
    std::vector<double> ph (4 * 7 * 2, 0.0);
    for (int i = 0; i < total; ++i)
        for (int c = 0; c < 2; ++c)
        {
            float s = 0.0f;
            for (int n = 0; n < 4; ++n)
                for (int v = 0; v < 7; ++v)
                {
                    auto& p = ph[(size_t) ((n * 7 + v) * 2 + c)];
                    p += notes[n] * (1.0 + (v - 3) * 0.004 + c * 0.001) / sr;
                    p -= std::floor (p);
                    s += (float) (2.0 * p - 1.0);
                }
            in.setSample (c, i, s * 0.02f);
        }

    StrobeAudioProcessor proc;
    FakePlayHead phd;
    proc.setPlayHead (&phd);
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    setP ("pdepth", 0.5f);

    juce::AudioBuffer<float> out (2, total), buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        phd.ppq = pos / sr * bpm / 60.0;
        if (pos > total / 2)
            setP ("stereo", 1.0f); // 2e moitié : mode ping-pong
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            buf.copyFrom (c, 0, in, c, pos, n);
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, n);
    }

    // Vérification : niveau RMS du milieu de chaque double-croche de la 1re mesure (avant le ping-pong)
    const double sixteenth = 60.0 / bpm / 4.0 * sr;
    std::cout << "motif mesure : ";
    int mismatches = 0;
    for (int s = 16; s < 32; ++s)
    {
        const int a = (int) (s * sixteenth + 0.1 * sixteenth), b = (int) (s * sixteenth + 0.45 * sixteenth);
        const float rmsOut = out.getRMSLevel (0, a, b - a), rmsIn = in.getRMSLevel (0, a, b - a);
        const bool open = rmsOut > rmsIn * 0.2f;
        const bool expected = proc.gate.get (s % 16) > 0.0f;
        mismatches += open != expected ? 1 : 0;
        std::cout << (open ? 'x' : '.');
    }
    std::cout << "  (erreurs : " << mismatches << ")\n";

    juce::WavAudioFormat wav;
    auto file = cwd.getChildFile (argv[1]);
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> st (file.createOutputStream().release());
    auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    w->writeFromAudioSampleBuffer (out, 0, total);
    w.reset();

    if (argc > 3 && juce::String (argv[2]) == "--ui")
    {
        phd.ppq = 3.37; // tête de lecture au milieu d'une mesure pour la capture
        buf.setSize (2, block, false, false, true);
        proc.processBlock (buf, midi);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (cwd.getChildFile (argv[3]));
        os.setPosition (0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    return mismatches == 0 ? 0 : 3;
}
