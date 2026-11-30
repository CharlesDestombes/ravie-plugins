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

    if (juce::String (argv[1]) == "--tests")
    {
        constexpr double sr = 48000.0;
        constexpr int bs = 480;
        int failures = 0;
        auto check = [&] (bool ok, const juce::String& what) { failures += ok ? 0 : 1; std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n"; };
        FakePlayHead ph;
        ph.bpm = 120.0;
        auto set = [] (AcidFilterAudioProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const int len = (int) (4.0 * sr);
        juce::AudioBuffer<float> noise (2, len);
        juce::Random r (3);
        for (int i = 0; i < len; ++i) { const float n = (r.nextFloat() * 2.0f - 1.0f) * 0.25f; noise.setSample (0, i, n); noise.setSample (1, i, n); }
        auto run = [&] (AcidFilterAudioProcessor& p, juce::AudioBuffer<float> io)
        {
            p.setPlayHead (&ph);
            p.prepareToPlay (sr, bs);
            juce::AudioBuffer<float> b;
            for (int pos = 0; pos < io.getNumSamples(); pos += bs)
            {
                const int n = juce::jmin (bs, io.getNumSamples() - pos);
                ph.ppq = pos / sr * ph.bpm / 60.0;
                b.setSize (io.getNumChannels(), n, false, false, true);
                for (int c = 0; c < io.getNumChannels(); ++c) b.copyFrom (c, 0, io, c, pos, n);
                juce::MidiBuffer m;
                p.processBlock (b, m);
                for (int c = 0; c < io.getNumChannels(); ++c) io.copyFrom (c, pos, b, c, 0, n);
            }
            return io;
        };
        // part d'énergie sous ~250 Hz (passe-bas 4 pôles) dans un signal
        auto lowShare = [&] (const juce::AudioBuffer<float>& b, int ch, int from, int n)
        {
            double s1 = 0, s2 = 0, s3 = 0, s4 = 0, el = 0, et = 0;
            const double a = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 250.0 / sr);
            for (int i = from; i < from + n; ++i)
            {
                const double x = b.getSample (ch, i);
                s1 += (x - s1) * a; s2 += (s1 - s2) * a; s3 += (s2 - s3) * a; s4 += (s3 - s4) * a;
                el += s4 * s4;
                et += x * x;
            }
            return el / (et + 1e-12);
        };
        auto fresh = [&] (AcidFilterAudioProcessor& p, int mode)
        {
            p.setPlayConfigDetails (2, 2, sr, bs);
            set (p, "source", 1.0f); // MIDI sans note : enveloppe au repos
            set (p, "cutoff", 600.0f);
            set (p, "reso", 0.2f);
            set (p, "envmod", 0.0f);
            set (p, "drive", 0.0f);
            set (p, "mode", (float) mode);
        };
        double shares[3];
        for (int mode = 0; mode < 3; ++mode)
        {
            AcidFilterAudioProcessor p;
            fresh (p, mode);
            const auto out = run (p, noise);
            shares[mode] = lowShare (out, 0, len / 2, len / 2);
        }
        const double in = lowShare (noise, 0, len / 2, len / 2);
        check (shares[0] > in * 4.0 && shares[1] < in * 0.3 && shares[2] > shares[1] && shares[2] < shares[0],
               "modes : part de grave " + juce::String (in, 3) + " entree, LP " + juce::String (shares[0], 3) + ", HP " + juce::String (shares[1], 3)
                   + ", BP " + juce::String (shares[2], 3));
        {
            AcidFilterAudioProcessor p;
            fresh (p, 0);
            set (p, "lfoamt", 1.0f);
            set (p, "lforate", 2.0f); // 1/4 : une période par temps (0,5 s)
            const auto out = run (p, noise);
            float lo = 1e9f, hi = 0.0f;
            for (int w = 0; w < 16; ++w)
            {
                const float v = out.getRMSLevel (0, len / 2 + w * (int) (sr / 32), (int) (sr / 64));
                lo = juce::jmin (lo, v);
                hi = juce::jmax (hi, v);
            }
            check (juce::Decibels::gainToDecibels (hi / lo) > 6.0f, "LFO 1/4 : variation de niveau " + juce::String (juce::Decibels::gainToDecibels (hi / lo), 1) + " dB sur un temps");
        }
        {
            AcidFilterAudioProcessor p;
            fresh (p, 0);
            set (p, "spread", 1.0f);
            const auto out = run (p, noise);
            const double l = lowShare (out, 0, len / 2, len / 2), rr = lowShare (out, 1, len / 2, len / 2);
            check (l > rr * 1.1, "spread : gauche plus sombre que droite (" + juce::String (l, 3) + " / " + juce::String (rr, 3) + ")");
        }
        {
            AcidFilterAudioProcessor p;
            auto layout = p.getBusesLayout();
            layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            const bool ok = p.setBusesLayout (layout);
            p.setRateAndBufferSizeDetails (sr, bs);
            fresh (p, 0);
            p.setPlayConfigDetails (4, 2, sr, bs);
            p.setBusesLayout (layout);
            set (p, "source", 3.0f);
            set (p, "cutoff", 200.0f);
            set (p, "envmod", 1.0f);
            set (p, "decay", 120.0f);
            juce::AudioBuffer<float> io (4, len);
            const double beat = 0.5 * sr;
            for (int i = 0; i < len; ++i)
            {
                const double t = std::fmod ((double) i, beat) / sr;
                const float kick = t < 0.05 ? (float) std::sin (2 * juce::MathConstants<double>::pi * 55.0 * t) : 0.0f;
                io.setSample (0, i, noise.getSample (0, i));
                io.setSample (1, i, noise.getSample (1, i));
                io.setSample (2, i, kick);
                io.setSample (3, i, kick);
            }
            const auto out = run (p, io);
            const int b4 = (int) (4 * beat);
            const double onKick = lowShare (out, 0, b4 + (int) (0.01 * sr), (int) (0.04 * sr));
            const double between = lowShare (out, 0, b4 + (int) (0.35 * sr), (int) (0.1 * sr));
            check (ok && onKick < between * 0.8, "sidechain : filtre ouvert sur le kick (grave " + juce::String (onKick, 3) + ") ferme entre (grave " + juce::String (between, 3) + ")");
        }
        {
            // Niveau constant : filtre grand ouvert, Drive 0, Output 0 dB → même volume qu'en bypass,
            // quelle que soit la résonance (bug : -5,5 dB à 70 % de résonance).
            juce::AudioBuffer<float> tone (2, len);
            for (int i = 0; i < len; ++i)
            {
                const float v = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * i / sr);
                tone.setSample (0, i, v);
                tone.setSample (1, i, v);
            }
            const float inRms = tone.getRMSLevel (0, len / 2, len / 2);
            for (float reso : { 0.0f, 0.4f, 0.7f, 0.9f })
            {
                AcidFilterAudioProcessor p;
                fresh (p, 0);
                set (p, "cutoff", 16000.0f);
                set (p, "reso", reso);
                const auto out = run (p, tone);
                const float db = juce::Decibels::gainToDecibels (out.getRMSLevel (0, len / 2, len / 2) / inRms);
                check (std::abs (db) < 1.0f, "niveau constant, reso " + juce::String (juce::roundToInt (reso * 100.0f)) + " % : "
                                                 + juce::String (db, 2) + " dB");
            }
        }
        std::cout << (failures == 0 ? "TESTS ACIDFILTER OK" : "ECHECS ACIDFILTER") << "\n";
        return failures == 0 ? 0 : 3;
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
