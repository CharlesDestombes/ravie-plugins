// Fait passer une boucle de test dans RIFT et écrit le résultat en WAV.
// Usage : RiftRender <sortie.wav> [bpm] [mesures] [--dry dry.wav] [--ui capture.png] [--mix 0..1]
//         [--preset N] : réglage d'usine N (0 = INIT), sans le scénario, avec 8 s de silence à la fin pour la queue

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
    if (argc > 1 && juce::String (argv[1]) == "--tests")
    {
        juce::ScopedJuceInitialiser_GUI init;
        constexpr double sr = 48000.0;
        constexpr int bs = 480;
        int failures = 0;
        auto check = [&] (bool ok, const juce::String& what) { failures += ok ? 0 : 1; std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n"; };
        struct Head : juce::AudioPlayHead
        {
            double ppq = 0.0;
            bool playing = true;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i;
                i.setBpm (120.0);
                i.setPpqPosition (ppq);
                i.setIsPlaying (playing);
                return i;
            }
        } head;
        auto set = [] (RiftAudioProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        auto prepare = [&] (RiftAudioProcessor& p)
        {
            p.setPlayHead (&head);
            p.setPlayConfigDetails (2, 2, sr, bs);
            p.prepareToPlay (sr, bs);
            for (auto [id, v] : { std::pair<const char*, float> { "mix", 1.0f }, { "cloud", 1.0f }, { "dmix", 0.0f }, { "rmix", 0.0f }, { "spread", 0.0f },
                                  { "chaos", 0.0f }, { "stutter", 0.0f }, { "reverse", 0.0f }, { "feedback", 0.0f }, { "spray", 0.1f } })
                set (p, id, v);
        };
        auto run = [&] (RiftAudioProcessor& p, juce::AudioBuffer<float>& io, std::function<void (int, juce::MidiBuffer&)> perBlock = {})
        {
            juce::AudioBuffer<float> b;
            for (int pos = 0; pos < io.getNumSamples(); pos += bs)
            {
                const int n = juce::jmin (bs, io.getNumSamples() - pos);
                head.ppq = pos / sr * 2.0;
                b.setSize (2, n, false, false, true);
                for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, io, c, pos, n);
                juce::MidiBuffer m;
                if (perBlock) perBlock (pos, m);
                p.processBlock (b, m);
                for (int c = 0; c < 2; ++c) io.copyFrom (c, pos, b, c, 0, n);
            }
        };
        auto sine = [&] (double hz, double seconds)
        {
            juce::AudioBuffer<float> b (2, (int) (seconds * sr));
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr));
            return b;
        };
        auto freq = [&] (const juce::AudioBuffer<float>& b, int from, int n)
        {
            int z = 0;
            for (int i = from + 1; i < from + n; ++i)
                z += (b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f) ? 1 : 0;
            return (double) z / ((double) n / sr);
        };
        // 1. KEYS : rien sans note, une octave au-dessus avec C4 tenu
        {
            RiftAudioProcessor p;
            prepare (p);
            set (p, "keys", 1.0f);
            auto io = sine (440.0, 4.0);
            run (p, io, [&] (int pos, juce::MidiBuffer& m) { if (pos == (int) (2.0 * sr)) m.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 100), 0); });
            const float silent = io.getRMSLevel (0, (int) (1.0 * sr), (int) (0.9 * sr));
            const float playing = io.getRMSLevel (0, (int) (3.0 * sr), (int) (0.9 * sr));
            const double hz = freq (io, (int) (3.0 * sr), (int) (0.9 * sr));
            check (silent < 0.002f && playing > 0.02f && std::abs (hz - 880.0) < 40.0,
                   "keys : " + juce::String (silent, 4) + " sans note, " + juce::String (playing, 3) + " avec C4 a " + juce::String ((int) hz) + " Hz (attendu 880)");
        }
        // 2. Gamme
        check (rift::quantiseToScale (4.2f, 2) == 5.0f && rift::quantiseToScale (6.0f, 1) == 7.0f && rift::quantiseToScale (11.0f, 4) == 12.0f
                   && rift::quantiseToScale (7.0f, 5) == 7.0f && rift::quantiseToScale (-3.0f, 2) == -2.0f,
               "gamme : hauteurs ramenees sur la gamme");
        // 3. FREEZE calé sur la mesure
        {
            RiftAudioProcessor p;
            prepare (p);
            set (p, "fsync", 2.0f);
            auto io = sine (220.0, 3.0);
            bool beforeBar = false, afterBar = false;
            run (p, io, [&] (int pos, juce::MidiBuffer&) {
                const double q = pos / sr * 2.0;
                if (std::abs (q - 1.3) < 0.011) set (p, "freeze", 1.0f);
                if (q > 2.0 && q < 3.9) beforeBar |= p.visFrozen.load();
                if (q > 4.05) afterBar = p.visFrozen.load();
            });
            check (! beforeBar && afterBar, "freeze BAR : declenche a 1.3, gele seulement a la mesure suivante");
        }
        // 4. DUCK : l'effet se retire pendant le son sec
        {
            float ratios[2];
            for (int k = 0; k < 2; ++k)
            {
                RiftAudioProcessor p;
                prepare (p);
                set (p, "rmix", 0.8f);
                set (p, "duck", k == 0 ? 0.0f : 1.0f);
                auto io = sine (330.0, 4.0);
                for (int i = 0; i < io.getNumSamples(); ++i)
                    if (std::fmod ((double) i / sr, 1.0) > 0.5)
                        for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.0f);
                run (p, io);
                const float on = io.getRMSLevel (0, (int) (2.1 * sr), (int) (0.35 * sr));
                const float off = io.getRMSLevel (0, (int) (2.6 * sr), (int) (0.35 * sr));
                ratios[k] = on / juce::jmax (1.0e-6f, off);
            }
            check (ratios[1] < ratios[0] * 0.3f, "duck : effet pendant / apres le son " + juce::String (ratios[0], 2) + " sans duck, " + juce::String (ratios[1], 2) + " avec");
        }
        // 5. Pad X/Y aux extrêmes
        {
            bool ok = true;
            for (float x : { 0.0f, 1.0f })
                for (float y : { 0.0f, 1.0f })
                {
                    RiftAudioProcessor p;
                    prepare (p);
                    set (p, "macrox", x);
                    set (p, "macroy", y);
                    auto io = sine (300.0, 2.0);
                    run (p, io);
                    for (int i = 0; i < io.getNumSamples(); ++i)
                        ok = ok && std::isfinite (io.getSample (0, i)) && std::abs (io.getSample (0, i)) < 2.0f;
                }
            check (ok, "pad X/Y aux 4 coins : signal fini et borne");
        }
        // 6. BLOOM : la queue dure bien plus longtemps ; ATMOSPHERE à fond reste bornée
        {
            float tails[2];
            bool ok = true;
            for (int k = 0; k < 2; ++k)
            {
                RiftAudioProcessor p;
                prepare (p);
                set (p, "rmix", 0.4f);
                set (p, "bloom", k == 0 ? 0.0f : 1.0f);
                set (p, "haze", k == 0 ? 0.0f : 1.0f);
                set (p, "drift", k == 0 ? 0.0f : 1.0f);
                set (p, "cloud", 0.0f);
                auto io = sine (330.0, 12.0);
                for (int i = (int) (1.0 * sr); i < io.getNumSamples(); ++i)
                    for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.0f);
                run (p, io);
                tails[k] = io.getRMSLevel (0, (int) (8.0 * sr), (int) (2.0 * sr));
                for (int i = 0; i < io.getNumSamples(); ++i)
                    ok = ok && std::isfinite (io.getSample (0, i)) && std::abs (io.getSample (0, i)) < 1.5f;
            }
            check (ok && tails[1] > 0.003f && tails[1] > tails[0] * 20.0f,
                   "bloom : queue 7 a 9 s apres la fin du son " + juce::String (tails[0], 5) + " sans, " + juce::String (tails[1], 4) + " avec");
        }
        // 7. Réglages d'usine : chacun se charge et sonne (fini, borné, audible)
        {
            bool ok = true;
            for (int i = 0; i < (int) RiftAudioProcessor::factoryPresets().size(); ++i)
            {
                RiftAudioProcessor p;
                prepare (p);
                p.loadFactoryPreset (i);
                auto io = sine (262.0, 3.0);
                run (p, io);
                const float rms = io.getRMSLevel (0, (int) (1.5 * sr), (int) (1.5 * sr));
                for (int n = 0; n < io.getNumSamples(); ++n)
                    ok = ok && std::isfinite (io.getSample (0, n)) && std::abs (io.getSample (0, n)) < 1.5f;
                ok = ok && rms > 0.02f && p.presetIndex.load() == i;
                std::cout << "  " << RiftAudioProcessor::factoryPresets()[(size_t) i].name << " : rms " << rms << "\n";
            }
            check (ok, "reglages d'usine : tous finis, bornes et audibles");
        }
        // 8. DRAG AUDIO : les dernières mesures entières, coupées à l'échantillon près
        {
            constexpr int bar = 96000; // 2 s à 120 BPM
            std::mt19937 noiseRng (5);
            std::uniform_real_distribution<float> noise (-0.3f, 0.3f);
            // Joue `source` (sec seul) dans un Rift neuf ; at = position de l'hôte (en échantillons) selon le temps écoulé
            auto capture = [&] (juce::AudioBuffer<float>& source, int wantedChoice, int stoppedSeconds, std::function<double (int)> at)
            {
                auto p = std::make_unique<RiftAudioProcessor>();
                prepare (*p);
                set (*p, "mix", 0.0f);
                set (*p, "capbars", (float) wantedChoice);
                p->prepareToPlay (sr, bs);
                juce::AudioBuffer<float> b (2, bs);
                juce::MidiBuffer m;
                for (int pos = 0; pos + bs <= source.getNumSamples() + stoppedSeconds * (int) sr; pos += bs)
                {
                    head.playing = pos < source.getNumSamples();
                    head.ppq = at (juce::jmin (pos, source.getNumSamples())) / sr * 2.0;
                    b.clear();
                    if (head.playing)
                        for (int c = 0; c < 2; ++c)
                            b.copyFrom (c, 0, source, c, pos, bs);
                    p->processBlock (b, m);
                }
                head.playing = true;
                return p;
            };
            auto makeNoise = [&] (int samples)
            {
                juce::AudioBuffer<float> b (2, samples / bs * bs);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < b.getNumSamples(); ++i)
                        b.setSample (c, i, noise (noiseRng));
                return b;
            };
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("rift-capture", "");
            // Le WAV écrit doit être `bars` mesures de `source` à partir de `from`
            auto same = [&] (const RiftAudioProcessor& p, const juce::AudioBuffer<float>& source, int from, int bars)
            {
                const auto file = p.exportCapture (folder);
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
                if (reader == nullptr || reader->lengthInSamples != bars * bar || reader->sampleRate != sr)
                    return false;
                juce::AudioBuffer<float> b (2, bars * bar);
                reader->read (&b, 0, bars * bar, 0, true, true);
                float worst = 0.0f;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < bars * bar; ++i)
                        worst = juce::jmax (worst, std::abs (b.getSample (c, i) - source.getSample (c, from + i)));
                return worst < 1.0e-4f;
            };
            auto straight = [] (int pos) { return (double) pos; };
            auto song = makeNoise (5 * bar + 40000);
            check (same (*capture (song, 2, 0, straight), song, bar, 4) && same (*capture (song, 0, 0, straight), song, 4 * bar, 1),
                   "capture en lecture : 4 mesures et 1 mesure, a l'echantillon pres");
            check (same (*capture (song, 2, 60, straight), song, bar, 4), "capture 60 s apres l'arret : les memes 4 mesures");
            auto whole = makeNoise (4 * bar);
            check (same (*capture (whole, 2, 1, straight), whole, 0, 4), "arret pile sur la barre : la derniere mesure est la");
            check (same (*capture (song, 2, 0, [] (int pos) { return (double) (pos % (2 * 96000)); }), song, bar, 4), "boucle de 2 mesures : 4 mesures raccordees");
            check (same (*capture (song, 3, 0, [] (int pos) { return pos < 200160 ? (double) pos : (double) pos + 31200; }), song, 3 * bar - 31200, 2),
                   "saut hors mesure : on ne garde que les mesures d'apres");
            {
                auto longSong = makeNoise (14 * bar);
                check (same (*capture (longSong, 3, 0, straight), longSong, 6 * bar, 8), "8 mesures dans un morceau plus long que la memoire");
                auto shortSong = makeNoise (48000);
                auto p = capture (shortSong, 2, 0, [] (int pos) { return pos + 9600.0; });
                RiftAudioProcessor fresh;
                prepare (fresh);
                check (p->recorder.available (4) == 0 && p->recorder.copy (4).left.size() == 48000u && ! fresh.exportCapture (folder).existsAsFile(),
                       "moins d'une mesure : ce qui a ete joue ; rien joue : pas de fichier");
            }
            // Tempo et blocs quelconques : longueur juste à un échantillon près
            {
                ravie::dsp::BarRecorder rec;
                rec.prepare (44100.0);
                std::vector<float> zeros (1024, 0.0f);
                const double qps = 133.7 / 60.0 / 44100.0;
                double ppq = 0.37;
                for (int i = 0; i < 900; ++i)
                {
                    const int n = 1 + (i * 397) % 1024;
                    rec.push (zeros.data(), zeros.data(), n, true, ppq, 133.7, 3.0); // mesures à 3/4
                    ppq += n * qps;
                }
                const auto clip = rec.copy (4);
                check (clip.bars == 4 && std::abs ((double) clip.left.size() - 12.0 / qps) <= 1.0, "3/4 a 133,7 BPM : " + juce::String ((int) clip.left.size()) + " echantillons");
            }
            folder.deleteRecursively();
        }
        std::cout << (failures == 0 ? "TESTS RIFT OK" : "ECHECS RIFT") << "\n";
        return failures == 0 ? 0 : 3;
    }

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
    int presetArg = -1;
    constexpr double sr = 48000.0;
    constexpr int blockSize = 512;

    for (int a = 1; a + 1 < argc; ++a)
        if (juce::String (argv[a]) == "--preset")
            presetArg = std::atoi (argv[a + 1]);
    auto input = makeTestLoop (sr, bpm, bars);
    if (presetArg >= 0)
    {
        const int loopLength = input.getNumSamples();
        input.setSize (2, loopLength + (int) (8.0 * sr), true, true);
    }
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

    if (presetArg >= 0)
    {
        proc.loadFactoryPreset (presetArg);
        std::cout << "Reglage d'usine : " << RiftAudioProcessor::factoryPresets()[(size_t) juce::jlimit (0, (int) RiftAudioProcessor::factoryPresets().size() - 1, presetArg)].name << "\n";
    }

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
        if (presetArg < 0)
        {
        setParam (apvts, "freeze", (bar >= 5.0 && bar < 6.5) ? 1.0f : 0.0f);
        setParam (apvts, "pitch", stress ? 24.0f : (bar >= 3.0 && bar < 5.0 ? 12.0f : 0.0f));
        setParam (apvts, "shape", bar >= 3.0 ? 0.8f : 0.2f);
        setParam (apvts, "mix", forcedMix >= 0.0f ? forcedMix : (bar >= 5.0 && bar < 6.5 ? 0.85f : 0.5f));
        }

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
