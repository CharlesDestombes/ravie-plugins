// HooverRender [sortie.wav] [--ui capture.png [n° de son]]
// Lance les tests (hauteur, glide, modes de voix, dés, état), puis rend une phrase de chaque son d'usine.

#include "PluginProcessor.h"
#include "Presets.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;

struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 170.0, ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setIsPlaying (playing);
        return info;
    }
};

struct Note
{
    double startS, lengthS;
    int note, velocity;
};

/** Rend une liste de notes, renvoie l'audio. */
juce::AudioBuffer<float> play (HooverAudioProcessor& proc, FakePlayHead& ph, const std::vector<Note>& notes, double seconds)
{
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total), buf (2, block);
    out.clear();
    proc.prepareToPlay (sr, block);
    for (int pos = 0; pos < total; pos += block)
    {
        const int len = juce::jmin (block, total - pos);
        buf.setSize (2, len, false, false, true);
        juce::MidiBuffer midi;
        for (auto& n : notes)
        {
            const int on = (int) (n.startS * sr), off = (int) ((n.startS + n.lengthS) * sr);
            if (on >= pos && on < pos + len)
                midi.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) n.velocity), on - pos);
            if (off >= pos && off < pos + len)
                midi.addEvent (juce::MidiMessage::noteOff (1, n.note), off - pos);
        }
        ph.ppq = pos / sr * ph.bpm / 60.0;
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, len);
    }
    return out;
}

/** Fréquence moyenne par comptage des passages par zéro montants entre deux instants. */
double measureHz (const juce::AudioBuffer<float>& b, double fromS, double toS)
{
    const int a = (int) (fromS * sr), z = juce::jmin (b.getNumSamples() - 1, (int) (toS * sr));
    const float* x = b.getReadPointer (0);
    int first = -1, last = -1, count = 0;
    for (int i = a + 1; i < z; ++i)
        if (x[i - 1] <= 0.0f && x[i] > 0.0f)
        {
            if (first < 0) first = i;
            last = i;
            ++count;
        }
    return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
}

double rmsDb (const juce::AudioBuffer<float>& b, double fromS, double toS)
{
    const int a = (int) (fromS * sr), z = juce::jmin (b.getNumSamples(), (int) (toS * sr));
    return juce::Decibels::gainToDecibels (b.getRMSLevel (0, a, juce::jmax (1, z - a)), -200.0f);
}

void setP (HooverAudioProcessor& proc, const char* id, float v)
{
    auto* p = proc.apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

/** Amplitude (dB) de la composante à une fréquence donnée (Goertzel, canal gauche). */
double toneDb (const juce::AudioBuffer<float>& b, double fromS, double toS, double hz)
{
    const int a = (int) (fromS * sr), z = juce::jmin (b.getNumSamples(), (int) (toS * sr));
    const double w = 2.0 * juce::MathConstants<double>::pi * hz / sr, c = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    const float* x = b.getReadPointer (0);
    for (int i = a; i < z; ++i)
    {
        const double s0 = x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double mag = std::sqrt (juce::jmax (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) * 2.0 / juce::jmax (1, z - a);
    return juce::Decibels::gainToDecibels (mag, -200.0);
}

bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)))
                return false;
    return true;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    HooverAudioProcessor proc;
    FakePlayHead ph;
    proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (0, 2, sr, block);
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what)
    {
        failures += ok ? 0 : 1;
        std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n";
    };

    // 1. Justesse : une scie seule, sans unison ni modulation, sur un La 440
    {
        proc.loadFactoryPreset (0);
        for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> {
                 { "shape", 0.0f }, { "unison", 1 }, { "sub", 0.0f }, { "chorus", 0.0f }, { "cutoff", 2500.0f }, { "reso", 0.0f },
                 { "envamt", 0.0f }, { "keytrack", 0.0f } })
            setP (proc, id, v);
        auto b = play (proc, ph, { { 0.05, 1.0, 69, 110 } }, 1.2);
        const double hz = measureHz (b, 0.3, 1.0);
        check (std::abs (hz - 440.0) < 2.0, "justesse La4 : " + juce::String (hz, 2) + " Hz (attendu 440)");

        setP (proc, "sync", 0.0f);
        setP (proc, "pstart", 12.0f);
        setP (proc, "ptime", 300.0f);
        b = play (proc, ph, { { 0.05, 1.0, 69, 110 } }, 1.2);
        const double early = measureHz (b, 0.06, 0.1), late = measureHz (b, 0.6, 1.0);
        check (early > 600.0 && std::abs (late - 440.0) < 3.0,
               "enveloppe de pitch +12 : debut " + juce::String (early, 0) + " Hz, fin " + juce::String (late, 1) + " Hz");
        setP (proc, "pstart", 0.0f);

        // Glide en mode LEGATO : La3 -> La4 sur 200 ms
        setP (proc, "mode", 2.0f);
        setP (proc, "glide", 200.0f);
        b = play (proc, ph, { { 0.05, 1.0, 57, 110 }, { 0.6, 0.8, 69, 110 } }, 1.6);
        const double before = measureHz (b, 0.3, 0.58), mid = measureHz (b, 0.62, 0.68), after = measureHz (b, 1.1, 1.38);
        check (std::abs (before - 220.0) < 2.0 && mid > 235.0 && mid < 420.0 && std::abs (after - 440.0) < 3.0,
               "glide 220 -> 440 Hz : " + juce::String (before, 1) + " / " + juce::String (mid, 0) + " / " + juce::String (after, 1));

        // LEGATO : la 2e note liée ne relance pas les enveloppes (ici celle du filtre, courte et sans sustain)
        setP (proc, "glide", 0.0f);
        setP (proc, "cutoff", 250.0f);
        setP (proc, "envamt", 0.8f);
        setP (proc, "mdecay", 80.0f);
        setP (proc, "msustain", 0.0f);
        b = play (proc, ph, { { 0.05, 0.9, 60, 110 }, { 0.6, 0.6, 64, 110 } }, 1.3);
        const double legatoLevel = rmsDb (b, 0.6, 0.66);
        setP (proc, "mode", 1.0f);
        b = play (proc, ph, { { 0.05, 0.9, 60, 110 }, { 0.6, 0.6, 64, 110 } }, 1.3);
        const double monoLevel = rmsDb (b, 0.6, 0.66);
        check (monoLevel > legatoLevel + 3.0, "MONO relance le filtre, LEGATO non : " + juce::String (monoLevel, 1) + " dB contre "
                                                  + juce::String (legatoLevel, 1) + " dB");
        for (auto* id : { "cutoff", "envamt", "mdecay", "msustain" })
            setP (proc, id, proc.apvts.getParameter (id)->convertFrom0to1 (proc.apvts.getParameter (id)->getDefaultValue()));
        setP (proc, "cutoff", 2500.0f);
        setP (proc, "envamt", 0.0f);

        // POLY : un accord de 4 notes = 4 voix
        setP (proc, "mode", 0.0f);
        proc.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        for (int nn : { 60, 64, 67, 71 })
            midi.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 100), 0);
        proc.processBlock (buf, midi);
        check (proc.voicesActive.load() == 4, "poly : " + juce::String (proc.voicesActive.load()) + " voix pour un accord de 4 notes");

        // Sync et FM : le son s'enrichit (plus de passages par zéro), reste fini
        setP (proc, "sync", 0.6f);
        b = play (proc, ph, { { 0.05, 0.5, 57, 110 } }, 0.7);
        check (allFinite (b) && rmsDb (b, 0.1, 0.5) > -40.0, "sync x5.2 : signal fini, " + juce::String (rmsDb (b, 0.1, 0.5), 1) + " dB RMS");
    }

    // 2. Dés : chaque style donne un son audible, fini, sans saturation dangereuse
    for (int st = 0; st < hoover::numStyles; ++st)
    {
        bool ok = true;
        juce::String detail;
        for (int k = 0; k < 6; ++k)
        {
            proc.diceStyle (st);
            auto b = play (proc, ph, { { 0.02, 0.4, 57, 110 }, { 0.45, 0.4, 60, 110 } }, 1.0);
            const double lvl = rmsDb (b, 0.05, 0.85);
            const float pk = b.getMagnitude (0, b.getNumSamples());
            ok = ok && allFinite (b) && lvl > -45.0 && pk <= 1.0f;
            detail = proc.getPresetName();
        }
        check (ok, "dice " + hoover::styleNames()[st] + " x6 (dernier : " + detail + ")");
    }

    // 3. État : sauvegarde / rechargement fidèle (nom du son compris)
    {
        proc.loadFactoryPreset (3);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        HooverAudioProcessor copy;
        copy.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = copy.getPresetName() == proc.getPresetName();
        for (auto* p : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                same = same && std::abs (rp->getValue() - copy.apvts.getParameter (rp->getParameterID())->getValue()) < 1.0e-5f;
        check (same, "etat sauvegarde / recharge (" + proc.getPresetName() + ")");
    }

    // 4. Rendu : une phrase par son d'usine (riff rave en La mineur, 170 BPM)
    const auto& presets = hoover::factoryPresets();
    const double beat = 60.0 / 170.0;
    std::vector<Note> riff;
    const int line[] = { 57, 57, 69, 57, 64, 57, 67, 65 };
    for (int i = 0; i < 8; ++i)
        riff.push_back ({ i * beat * 0.5, beat * 0.45, line[i], i % 4 == 0 ? 120 : 96 });
    riff.push_back ({ 4 * beat, 2.2 * beat, 57, 120 });
    riff.push_back ({ 4 * beat, 2.2 * beat, 64, 110 }); // double note : quinte en POLY, liaison en MONO
    const double phraseS = 7.5 * beat;

    juce::AudioBuffer<float> all (2, (int) (phraseS * sr * (double) presets.size()));
    all.clear();
    bool presetsOk = true;
    for (size_t i = 0; i < presets.size(); ++i)
    {
        proc.loadFactoryPreset ((int) i);
        auto b = play (proc, ph, riff, phraseS);
        const double lvl = rmsDb (b, 0.0, phraseS);
        const float pk = b.getMagnitude (0, b.getNumSamples());
        const bool ok = allFinite (b) && lvl > -40.0 && pk <= 1.0f;
        presetsOk = presetsOk && ok;
        std::cout << "  " << juce::String (presets[i].name).paddedRight (' ', 18) << " RMS " << juce::String (lvl, 1)
                  << " dB, crete " << juce::String (juce::Decibels::gainToDecibels (pk), 1) << " dBFS" << (ok ? "" : "  <-- ECHEC") << "\n";
        for (int c = 0; c < 2; ++c)
            all.copyFrom (c, (int) (i * phraseS * sr), b, c, 0, b.getNumSamples());
    }
    check (presetsOk, juce::String ((int) presets.size()) + " sons d'usine audibles, finis, sans ecretage");

    // 5. Ajouts (après le rendu, pour ne pas changer le hasard des sons d'usine) : accord dans une seule voix, OSC 2, filtres NOTCH / BP24, delay et reverb (queue après la note)
    {
        proc.loadFactoryPreset (0);
        setP (proc, "chorus", 0.0f);
        setP (proc, "chord", 9.0f); // MIN+OCT : 4 notes
        proc.prepareToPlay (sr, block);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
        proc.processBlock (buf, midi);
        check (proc.voicesActive.load() == 1, "chord : 1 voix pour un accord de 4 notes (" + juce::String (proc.voicesActive.load()) + ")");
        auto b = play (proc, ph, { { 0.05, 0.6, 57, 110 } }, 0.8);
        check (allFinite (b) && rmsDb (b, 0.1, 0.6) > -35.0, "chord MIN+OCT : " + juce::String (rmsDb (b, 0.1, 0.6), 1) + " dB RMS");
        setP (proc, "chord", 0.0f);

        // OSC 2 seul à l'octave : la scie principale se renforce, le son reste juste et fini
        setP (proc, "shape", 0.0f);
        setP (proc, "unison", 1.0f);
        setP (proc, "sub", 0.0f);
        b = play (proc, ph, { { 0.05, 1.0, 69, 110 } }, 1.2);
        const double without = toneDb (b, 0.3, 1.0, 220.0);
        setP (proc, "osc2lvl", 1.0f);
        setP (proc, "osc2oct", -1.0f);
        b = play (proc, ph, { { 0.05, 1.0, 69, 110 } }, 1.2);
        const double with = toneDb (b, 0.3, 1.0, 220.0);
        check (allFinite (b) && with > without + 30.0 && with > -40.0,
               "osc 2 a -1 octave : 220 Hz a " + juce::String (with, 1) + " dB (sans : " + juce::String (without, 1) + " dB)");
        setP (proc, "osc2lvl", 0.0f);

        for (int ft : { 4, 5 })
        {
            setP (proc, "ftype", (float) ft);
            setP (proc, "fdrive", 0.7f);
            setP (proc, "cutoff", 900.0f);
            b = play (proc, ph, { { 0.05, 0.5, 57, 110 } }, 0.7);
            check (allFinite (b) && rmsDb (b, 0.1, 0.5) > -40.0,
                   juce::String (ft == 4 ? "filtre NOTCH" : "filtre BP24") + " + drive : " + juce::String (rmsDb (b, 0.1, 0.5), 1) + " dB RMS");
        }
        setP (proc, "ftype", 0.0f);
        setP (proc, "fdrive", 0.0f);
        setP (proc, "cutoff", 2500.0f);

        // Delay et reverb : la queue continue après la fin du son sec
        setP (proc, "release", 30.0f);
        const auto dry = play (proc, ph, { { 0.05, 0.3, 57, 110 } }, 1.5);
        setP (proc, "dlymix", 0.6f);
        setP (proc, "revmix", 0.6f);
        const auto wet = play (proc, ph, { { 0.05, 0.3, 57, 110 } }, 1.5);
        check (allFinite (wet) && rmsDb (wet, 0.8, 1.4) > rmsDb (dry, 0.8, 1.4) + 30.0,
               "delay + reverb : queue a " + juce::String (rmsDb (wet, 0.8, 1.4), 1) + " dB (sec : " + juce::String (rmsDb (dry, 0.8, 1.4), 1) + " dB)");
    }

    if (argc > 1 && ! juce::String (argv[1]).startsWith ("--"))
    {
        auto file = cwd.getChildFile (argv[1]);
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> st (file.createOutputStream().release());
        auto w = juce::WavAudioFormat().createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
    }

    for (int a = 1; a + 1 < argc; ++a)
        if (juce::String (argv[a]) == "--ui")
        {
            proc.loadFactoryPreset (a + 2 < argc ? juce::String (argv[a + 2]).getIntValue() : 1);
            play (proc, ph, { { 0.0, 1.0, 57, 110 } }, 0.3);
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
            const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (cwd.getChildFile (argv[a + 1]));
            os.setPosition (0);
            os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        }

    std::cout << (failures == 0 ? "TESTS HOOVER OK" : "ECHECS HOOVER") << "\n";
    return failures == 0 ? 0 : 2;
}
