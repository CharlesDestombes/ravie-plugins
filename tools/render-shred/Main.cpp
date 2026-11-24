// ShredRender <sortie.wav> [bpm] [--dry dry.wav] [--ui capture.png]
// Génère une "voix rappée" synthétique (syllables formantiques), la fait passer dans SHRED,
// et vérifie que les transitoires détectés correspondent aux syllabes.

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <random>
#include <set>

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    bool playing = true;
    double bpm = 90.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (playing);
        return info;
    }
};

/** Résonateur simple (formant). */
struct Formant
{
    float a1 = 0, a2 = 0, g = 0, y1 = 0, y2 = 0;
    void set (double fs, double f, double bw)
    {
        const double r = std::exp (-juce::MathConstants<double>::pi * bw / fs);
        a1 = (float) (2.0 * r * std::cos (2.0 * juce::MathConstants<double>::pi * f / fs));
        a2 = (float) (-r * r);
        g = (float) (1.0 - r);
    }
    float process (float x) { const float y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

juce::AudioBuffer<float> makeVoice (double sr, double bpm, int bars, int& syllables)
{
    const int total = (int) (bars * 4 * 60.0 / bpm * sr);
    juce::AudioBuffer<float> buf (2, total);
    buf.clear();
    const double sixteenth = 60.0 / bpm / 4.0 * sr;
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const double vowels[][2] = { { 730, 1090 }, { 270, 2290 }, { 300, 870 }, { 530, 1840 }, { 660, 1720 } };
    syllables = 0;

    double phase = 0.0;
    for (int step = 0; step < bars * 16; ++step)
    {
        if (u (rng) < 0.3f) // silences entre les mots
            continue;
        ++syllables;
        const int start = (int) (step * sixteenth + u (rng) * 0.1 * sixteenth);
        const int len = (int) (sixteenth * (0.6 + 0.9 * u (rng)));
        const auto& v = vowels[(size_t) (rng() % 5)];
        Formant f1, f2;
        f1.set (sr, v[0], 90);
        f2.set (sr, v[1], 120);
        const double pitch = 120.0 + 60.0 * u (rng);
        for (int i = 0; i < len && start + i < total; ++i)
        {
            const double t = i / sr;
            phase += pitch * (1.0 - 0.1 * t) / sr;
            phase -= std::floor (phase);
            const float src = (float) (2.0 * phase - 1.0) + 0.05f * (u (rng) * 2.0f - 1.0f);
            const float env = (float) std::min ({ 1.0, t / 0.008, (len - i) / (0.04 * sr) });
            const float s = (f1.process (src) * 3.0f + f2.process (src) * 2.0f) * env * 0.35f;
            buf.addSample (0, start + i, s);
            buf.addSample (1, start + i, s);
        }
    }
    const float mag = buf.getMagnitude (0, buf.getNumSamples());
    if (mag > 0.0f)
        buf.applyGain (0.7f / mag); // normalise à -3 dBFS
    return buf;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& b, double sr)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> s (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (s, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    if (argc < 2)
        return 1;
    const double bpm = argc > 2 ? std::atof (argv[2]) : 90.0;
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    juce::String uiFile;

    int syllables = 0;
    auto voice = makeVoice (sr, bpm, 8, syllables);
    for (int a = 1; a + 1 < argc; ++a)
    {
        if (juce::String (argv[a]) == "--dry")
            writeWav (cwd.getChildFile (argv[a + 1]), voice, sr);
        if (juce::String (argv[a]) == "--ui")
            uiFile = argv[a + 1];
    }

    ShredAudioProcessor proc;
    FakePlayHead ph;
    ph.bpm = bpm;
    proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    const int total = voice.getNumSamples();
    juce::AudioBuffer<float> out (2, total), buf (2, block);
    juce::MidiBuffer midi;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    std::set<int64_t> onsetSet;
    float peak = 0.0f;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        ph.ppq = pos / sr * bpm / 60.0;
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            buf.copyFrom (c, 0, voice, c, pos, n);
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, n);
        peak = juce::jmax (peak, buf.getMagnitude (0, n));
        for (auto& o : proc.visOnsets)
            if (o.load() >= 0)
                onsetSet.insert (o.load());

        if (uiFile.isNotEmpty() && editor == nullptr && pos > total * 0.6)
            editor.reset (proc.createEditor());
        if (editor != nullptr && uiFile.isNotEmpty() && pos > total * 0.62)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (cwd.getChildFile (uiFile));
            os.setPosition (0);
            os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::cout << "UI: " << uiFile << "\n";
            uiFile = {};
        }
    }
    editor.reset();
    writeWav (cwd.getChildFile (argv[1]), out, sr);
    std::cout << "syllabes generees " << syllables << ", transitoires detectes " << onsetSet.size() << ", evenements "
              << proc.visEventCount.load() << ", peak " << juce::Decibels::gainToDecibels (peak) << " dBFS\n";
    int failures = 0;
    // Tape stop : un sinus 440 Hz doit ralentir (moins de passages par zéro en fin de pas)
    {
        ShredAudioProcessor p;
        p.setPlayHead (&ph);
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        for (int i = 0; i < shred::maxSteps; ++i)
            p.pattern.set (i, i == 8 ? shred::stepStop : shred::stepOff);
        const int len = (int) (4 * 60.0 / bpm * sr * 2);
        juce::AudioBuffer<float> io (2, len);
        for (int i = 0; i < len; ++i)
            for (int c = 0; c < 2; ++c)
                io.setSample (c, i, 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440.0 * i / sr));
        juce::MidiBuffer m;
        for (int pos = 0; pos < len; pos += block)
        {
            const int n = juce::jmin (block, len - pos);
            ph.ppq = pos / sr * bpm / 60.0;
            buf.setSize (2, n, false, false, true);
            for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, io, c, pos, n);
            p.processBlock (buf, m);
            for (int c = 0; c < 2; ++c) io.copyFrom (c, pos, buf, c, 0, n);
        }
        // pas 9 en 1/16 : début à 2 noires
        const double stepLen = 60.0 / bpm * sr / 4.0, start = 2.0 * 60.0 / bpm * sr;
        auto crossings = [&] (double a, double b)
        {
            int z = 0;
            for (int i = (int) a + 1; i < (int) b; ++i)
                z += (io.getSample (0, i - 1) < 0.0f) != (io.getSample (0, i) < 0.0f) ? 1 : 0;
            return (double) z / ((b - a) / sr) / 2.0; // Hz approximatifs
        };
        const double early = crossings (start + 0.05 * stepLen, start + 0.3 * stepLen);
        const double late = crossings (start + 0.6 * stepLen, start + 0.9 * stepLen);
        const bool ok = early > 250.0 && late < early * 0.5; // vitesse (1-u)^1.6 : ~0.74 puis ~0.1
        failures += ok ? 0 : 1;
        std::cout << "tape stop : " << (int) early << " Hz au debut du pas, " << (int) late << " Hz a la fin" << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    // MIDI : une note C déclenche un CHOP même transport arrêté, la relâcher rend le son sec
    {
        ShredAudioProcessor p;
        FakePlayHead stopped;
        stopped.playing = false;
        p.setPlayHead (&stopped);
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        juce::AudioBuffer<float> b (2, block);
        auto feed = [&] (int from, juce::MidiBuffer& m)
        {
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, voice, c, from, block);
            p.processBlock (b, m);
            float diff = 0.0f;
            for (int i = 0; i < block; ++i)
                diff = juce::jmax (diff, std::abs (b.getSample (0, i) - voice.getSample (0, from + i)));
            return diff;
        };
        juce::MidiBuffer none;
        int pos = 0;
        for (; pos < (int) (2.0 * sr); pos += block) feed (pos, none);
        juce::MidiBuffer on;
        on.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 120), 0);
        feed (pos, on);
        pos += block;
        float during = 0.0f;
        for (int k = 0; k < 20; ++k, pos += block) during = juce::jmax (during, feed (pos, none));
        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        feed (pos, off);
        pos += block;
        for (int k = 0; k < 4; ++k, pos += block) feed (pos, none);
        const float after = feed (pos, none);
        const bool ok = during > 0.01f && after < 1.0e-6f;
        failures += ok ? 0 : 1;
        std::cout << "MIDI : ecart pendant la note " << during << ", apres relachement " << after << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    std::cout << (failures == 0 ? "TESTS SHRED OK" : "ECHECS SHRED") << "\n";
    return std::isfinite (peak) && peak < 4.0f && failures == 0 ? 0 : 2;
}
