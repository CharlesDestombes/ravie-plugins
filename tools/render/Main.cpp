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
    if (juce::String (argv[1]) == "--tests")
    {
        constexpr double sr = 48000.0;
        constexpr int bs = 480;
        int failures = 0;
        auto check = [&] (bool ok, const juce::String& what) { failures += ok ? 0 : 1; std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n"; };
        FakePlayHead ph;
        ph.bpm = 120.0;
        const double bar = 4.0 * 60.0 / ph.bpm * sr; // 16 pas en 1/16 = une mesure
        auto run = [&] (Acid303AudioProcessor& p, double bars, std::function<void (int, juce::MidiBuffer&)> perBlock = {})
        {
            p.setPlayHead (&ph);
            const int total = (int) (bars * bar);
            juce::AudioBuffer<float> out (2, total), b (2, bs);
            for (int pos = 0; pos < total; pos += bs)
            {
                const int n = juce::jmin (bs, total - pos);
                ph.ppq = pos / sr * ph.bpm / 60.0;
                b.setSize (2, n, false, false, true);
                juce::MidiBuffer m;
                if (perBlock) perBlock (pos, m);
                p.processBlock (b, m);
                for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
            }
            return out;
        };
        auto fresh = [&] (Acid303AudioProcessor& p) { p.setPlayConfigDetails (0, 2, sr, bs); p.prepareToPlay (sr, bs); };
        auto single = [] (acid::Pattern& pat, acid::Step s) { pat.clear(); s.gate = true; pat.set (0, s); };

        // 1. Chaîne A -> B
        {
            Acid303AudioProcessor p;
            fresh (p);
            setParam (p.apvts, "chain", 2.0f);
            juce::String seen;
            run (p, 4.0, [&] (int pos, juce::MidiBuffer&) { if (pos % (int) bar == (int) (bar / 2) - (int) (bar / 2) % bs) seen << juce::String::charToString ((juce::juce_wchar) ('A' + p.playingBank.load())); });
            check (seen == "ABAB", "chaine de 2 patterns : " + seen + " (attendu ABAB)");
        }
        // 2. Choix de banque par note MIDI (C#-1 = B), pris en compte au cycle suivant
        {
            Acid303AudioProcessor p;
            fresh (p);
            juce::String seen;
            run (p, 3.0, [&] (int pos, juce::MidiBuffer& m) {
                if (pos == bs * 10) m.addEvent (juce::MidiMessage::noteOn (1, 13, (juce::uint8) 100), 0);
                if (pos % (int) bar == (int) (bar / 2) - (int) (bar / 2) % bs) seen << juce::String::charToString ((juce::juce_wchar) ('A' + p.playingBank.load())); });
            check (seen == "ABB", "banque par note MIDI : " + seen + " (attendu ABB)");
        }
        // 3. Ratchet x4 : 4 notes dans le pas
        {
            Acid303AudioProcessor p;
            fresh (p);
            acid::Step st; st.ratchet = 4; st.note = 0;
            single (p.banks[0], st);
            setParam (p.apvts, "decay", 2000.0f);
            const auto out = run (p, 2.0);
            const double step = bar / 16.0, sub = step / 4.0;
            int ons = 0;
            for (int k = 0; k < 4; ++k)
            {
                const int s0 = (int) (bar + k * sub);
                const float on = out.getRMSLevel (0, s0 + (int) (sub * 0.1), (int) (sub * 0.3));
                const float off = out.getRMSLevel (0, s0 + (int) (sub * 0.8), (int) (sub * 0.18));
                ons += on > off * 2.0f ? 1 : 0;
            }
            check (ons == 4, "ratchet x4 : " + juce::String (ons) + " notes distinctes dans le pas");
        }
        // 4. Probabilité 25 %
        {
            Acid303AudioProcessor p;
            fresh (p);
            acid::Step st; st.chance = 3;
            single (p.banks[0], st);
            const auto out = run (p, 40.0);
            int played = 0;
            for (int c = 0; c < 40; ++c)
                played += out.getRMSLevel (0, (int) (c * bar), (int) (bar / 16.0)) > 0.01f ? 1 : 0;
            check (played >= 4 && played <= 18, "chance 25 % : " + juce::String (played) + " notes jouees sur 40");
        }
        // 5. Delay ping-pong
        {
            Acid303AudioProcessor p, dry;
            fresh (p);
            fresh (dry);
            single (p.banks[0], acid::Step {});
            single (dry.banks[0], acid::Step {});
            setParam (p.apvts, "dmix", 0.6f);
            setParam (p.apvts, "dfb", 0.5f);
            const auto out = run (p, 1.0);
            const auto ref = run (dry, 1.0);
            const int a = (int) (bar * 0.4);
            const float l = out.getRMSLevel (0, a, (int) (bar * 0.5)), r = out.getRMSLevel (1, a, (int) (bar * 0.5));
            const float d = ref.getRMSLevel (0, a, (int) (bar * 0.5));
            // 1er écho (3/16) à gauche seulement : on vérifie le ping-pong juste après
            const int e1 = (int) (bar * 3.0 / 16.0);
            const float l1 = out.getRMSLevel (0, e1 + 200, (int) (bar / 32.0)), r1 = out.getRMSLevel (1, e1 + 200, (int) (bar / 32.0));
            check (l > d * 5.0f && r > d * 5.0f && std::abs (l1 - r1) > 0.2f * juce::jmax (l1, r1),
                   "delay : echos " + juce::String (juce::Decibels::gainToDecibels (l / juce::jmax (1.0e-6f, d)), 0) + " dB au-dessus du sec, 1er echo G "
                       + juce::String (l1, 3) + " / D " + juce::String (r1, 3));
        }
        // 6. Sub + filter FM
        {
            Acid303AudioProcessor p;
            fresh (p);
            setParam (p.apvts, "sub", 1.0f);
            setParam (p.apvts, "ffm", 0.8f);
            const auto out = run (p, 2.0);
            bool finite = true;
            for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i));
            const float pk = out.getMagnitude (0, 0, out.getNumSamples());
            check (finite && pk > 0.05f && pk < 1.5f, "sub + filter FM : crete " + juce::String (pk, 2));
        }
        // 7. Export MIDI (pattern par défaut : 14 notes, slides qui se chevauchent)
        {
            Acid303AudioProcessor p;
            fresh (p);
            const auto f = p.exportMidiClip();
            juce::MidiFile mf;
            juce::FileInputStream in (f);
            int ons = 0, overlaps = 0;
            if (in.openedOk() && mf.readFrom (in))
            {
                auto* t = mf.getTrack (0);
                for (int i = 0; i < t->getNumEvents(); ++i)
                    if (auto* e = t->getEventPointer (i); e->message.isNoteOn())
                    {
                        ++ons;
                        for (int j = i + 1; j < t->getNumEvents(); ++j)
                            if (auto* o = t->getEventPointer (j); o->message.isNoteOn())
                            {
                                overlaps += e->noteOffObject != nullptr && e->noteOffObject->message.getTimeStamp() > o->message.getTimeStamp() ? 1 : 0;
                                break;
                            }
                    }
            }
            int gates = 0, slides = 0;
            for (int i = 0; i < acid::maxSteps; ++i)
            {
                const auto s = p.banks[0].get (i);
                gates += s.gate ? 1 : 0;
                slides += s.gate && s.slide && i + 1 < acid::maxSteps && p.banks[0].get (i + 1).gate ? 1 : 0;
            }
            check (ons == gates && overlaps == slides, "export MIDI : " + juce::String (ons) + " notes (attendu " + juce::String (gates) + "), "
                                                           + juce::String (overlaps) + " slides lies (attendu " + juce::String (slides) + ")");
        }
        // 8. Ancienne session (un seul pattern sans numéro) -> banque A
        {
            Acid303AudioProcessor p;
            juce::ValueTree st ("PARAMS");
            juce::ValueTree pt ("PATTERN");
            acid::Step s; s.gate = true; s.note = 7;
            for (int i = 0; i < acid::maxSteps; ++i) pt.setProperty ("s" + juce::String (i), (int) s.pack(), nullptr);
            st.appendChild (pt, nullptr);
            juce::MemoryBlock mb;
            juce::AudioProcessor::copyXmlToBinary (*st.createXml(), mb);
            p.setStateInformation (mb.getData(), (int) mb.getSize());
            check (p.banks[0].get (5).note == 7 && ! p.banks[1].get (0).gate, "ancienne session chargee dans la banque A");
        }
        std::cout << (failures == 0 ? "TESTS ACID303 OK" : "ECHECS ACID303") << "\n";
        return failures == 0 ? 0 : 3;
    }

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
        acid::PatternGenerator().randomise (proc.currentPattern());

    auto& apvts = proc.apvts;
    setParam (apvts, "drive", 0.35f);
    // Démo des nouveautés : sub, delay 3/16, un roulement en fin de pattern
    setParam (apvts, "sub", 0.35f);
    setParam (apvts, "dmix", 0.25f);
    {
        auto st = proc.currentPattern().get (15);
        st.gate = true;
        st.ratchet = 3;
        proc.currentPattern().set (15, st);
    }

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
