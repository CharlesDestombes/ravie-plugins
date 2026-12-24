// StabRender <sortie.wav> [--ui capture.png]
// Une phrase MIDI (1 mesure à 140 BPM) jouée par chacun des réglages d'usine de STAB, à la suite,
// puis auto-tests : hauteur en REPITCH et en STRETCH, durée, accords, reverse, one shot,
// couleur 8 bits, WAV importé (autre fréquence d'échantillonnage), vol de voix, état.

#include "PluginProcessor.h"
#include "RenderCommon.h"

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0, bpm = 140.0;
constexpr int block = 256;

struct Note
{
    double beat;
    int note;
    double lengthBeats;
    int velocity = 110;
};

/** Joue des notes (temps en noires) dans un processeur neuf ou déjà réglé. */
juce::AudioBuffer<float> play (StabAudioProcessor& p, const std::vector<Note>& notes, double seconds)
{
    FakePlayHead ph;
    ph.bpm = bpm;
    prepare (p, ph, sr, block, 0);
    juce::AudioBuffer<float> out (2, (int) (seconds * sr));
    out.clear();
    const double beat = 60.0 / bpm * sr;
    run (p, ph, out, sr, block, [&] (int pos, int n, juce::MidiBuffer& m)
    {
        for (auto& nt : notes)
        {
            const int on = (int) (nt.beat * beat), off = (int) ((nt.beat + nt.lengthBeats) * beat);
            if (on >= pos && on < pos + n)
                m.addEvent (juce::MidiMessage::noteOn (1, nt.note, (juce::uint8) nt.velocity), on - pos);
            if (off >= pos && off < pos + n)
                m.addEvent (juce::MidiMessage::noteOff (1, nt.note), off - pos);
        }
    });
    return out;
}

/** Durée audible : dernier instant où le niveau (fenêtres de 10 ms) dépasse crête - 40 dB. */
double audibleSeconds (const juce::AudioBuffer<float>& b)
{
    const int w = (int) (0.01 * sr);
    float peak = 0.0f;
    std::vector<float> levels;
    for (int i = 0; i + w <= b.getNumSamples(); i += w)
    {
        levels.push_back (b.getRMSLevel (0, i, w));
        peak = juce::jmax (peak, levels.back());
    }
    for (int k = (int) levels.size() - 1; k >= 0; --k)
        if (levels[(size_t) k] > peak * 0.01f)
            return (k + 1) * 0.01;
    return 0.0;
}

/** Fréquence dominante entre lo et hi Hz (balayage par pas de 1 %). */
double dominant (const juce::AudioBuffer<float>& b, double lo, double hi, int start, int len)
{
    double best = lo;
    float bestLevel = 0.0f;
    for (double f = lo; f <= hi; f *= 1.01)
    {
        const float l = toneLevel (b, sr, f, start, len);
        if (l > bestLevel)
        {
            bestLevel = l;
            best = f;
        }
    }
    return best;
}

double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    juce::String uiFile;
    for (int a = 1; a + 1 < argc; ++a)
        if (juce::String (argv[a]) == "--ui")
            uiFile = argv[a + 1];

    // --- Rendu : une mesure par réglage d'usine ---
    const std::vector<Note> phrase { { 0.0, 60, 0.4 }, { 0.75, 60, 0.4 }, { 1.5, 63, 0.4 }, { 2.5, 67, 0.5, 90 }, { 3.0, 58, 0.9, 127 } };
    const auto& presets = StabAudioProcessor::factoryPresets();
    const int barLen = (int) (4 * 60.0 / bpm * sr);
    juce::AudioBuffer<float> out (2, barLen * (int) presets.size());
    float peak = 0.0f;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        StabAudioProcessor p;
        p.loadFactoryPreset (i);
        const auto r = play (p, phrase, 4 * 60.0 / bpm);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, i * barLen, r, c, 0, barLen);
        const float m = r.getMagnitude (0, r.getNumSamples());
        peak = juce::jmax (peak, m);
        std::cout << presets[(size_t) i].name << " : crete " << juce::String (db (m), 1) << " dBFS\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);
    if (uiFile.isNotEmpty())
    {
        StabAudioProcessor p;
        p.loadFactoryPreset (2);
        play (p, { { 0.0, 60, 2.0 } }, 0.3);
        captureEditor (p, cwd.getChildFile (uiFile));
    }

    Tests t;
    // 1. REPITCH : une octave au-dessus = fondamentale x2 et son deux fois plus court
    {
        StabAudioProcessor a, b;
        setParam (a.apvts, "source", 0.0f);
        setParam (b.apvts, "source", 0.0f);
        const auto ra = play (a, { { 0.0, 60, 4.0 } }, 2.0);
        const auto rb = play (b, { { 0.0, 72, 4.0 } }, 2.0);
        const double fa = dominant (ra, 200.0, 330.0, 2400, 9600), fb = dominant (rb, 400.0, 660.0, 2400, 9600);
        const double da = audibleSeconds (ra), dbs = audibleSeconds (rb);
        t.check (std::abs (cents (fa, 261.63)) < 25.0 && std::abs (cents (fb, 523.25)) < 25.0 && std::abs (dbs / da - 0.5) < 0.08,
                 "REPITCH : " + juce::String (fa, 1) + " Hz / " + juce::String (fb, 1) + " Hz, durees " + juce::String (da, 2) + " s / " + juce::String (dbs, 2) + " s");
    }
    // 2. STRETCH : une octave au-dessus = même durée ; SPEED 0.5 = deux fois plus long
    {
        auto render = [&] (int note, float speed)
        {
            StabAudioProcessor p;
            setParam (p.apvts, "source", 6.0f); // VOX HEY
            setParam (p.apvts, "mode", 1.0f);
            setParam (p.apvts, "speed", speed);
            return play (p, { { 0.0, note, 4.0 } }, 2.0);
        };
        const auto base = render (60, 1.0f), up = render (72, 1.0f), slow = render (60, 0.5f);
        const double d0 = audibleSeconds (base), d1 = audibleSeconds (up), d2 = audibleSeconds (slow);
        const double f0 = dominant (base, 190.0, 260.0, 9600, 4800), f1 = dominant (up, 380.0, 520.0, 9600, 4800);
        t.check (std::abs (d1 / d0 - 1.0) < 0.12 && std::abs (d2 / d0 - 2.0) < 0.2 && std::abs (cents (f1, f0) - 1200.0) < 40.0,
                 "STRETCH : durees " + juce::String (d0, 2) + " / " + juce::String (d1, 2) + " (octave) / " + juce::String (d2, 2) + " s (x0.5), "
                     + juce::String (cents (f1, f0), 0) + " cents");
    }
    // 3. Mémoire d'accord MINOR : une touche = 3 voix, la tierce mineure est là
    {
        StabAudioProcessor p;
        setParam (p.apvts, "source", 0.0f);
        setParam (p.apvts, "chord", 1.0f);
        const auto r = play (p, { { 0.0, 60, 4.0 } }, 0.2);
        const int voices = p.activeVoices.load();
        const float third = toneLevel (r, sr, 311.13, 1200, 4800), maj = toneLevel (r, sr, 329.63, 1200, 4800);
        t.check (voices == 3 && third > 4.0f * maj, "CHORD MINOR : " + juce::String (voices) + " voix, tierce mineure " + juce::String (db (third) - db (maj), 1) + " dB au-dessus de la majeure");
    }
    // 4. REVERSE : le son de l'orgue (qui décroît) monte au lieu de descendre
    {
        StabAudioProcessor p;
        setParam (p.apvts, "source", 0.0f);
        setParam (p.apvts, "reverse", 1.0f);
        const auto r = play (p, { { 0.0, 60, 4.0 } }, 1.3);
        const float early = rms (r, (int) (0.05 * sr), (int) (0.2 * sr)), late = rms (r, (int) (0.95 * sr), (int) (0.2 * sr));
        t.check (late > early * 4.0f, "REVERSE : debut " + juce::String (db (early), 1) + " dB, fin " + juce::String (db (late), 1) + " dB");
    }
    // 5. ONE SHOT : coupé = relâcher la touche arrête le son ; allumé = le sample va au bout
    {
        auto tail = [&] (bool oneShot)
        {
            StabAudioProcessor p;
            setParam (p.apvts, "source", 2.0f); // PIANO
            setParam (p.apvts, "oneshot", oneShot ? 1.0f : 0.0f);
            const auto r = play (p, { { 0.0, 60, 0.4 } }, 1.2);
            return rms (r, (int) (0.6 * sr), (int) (0.2 * sr));
        };
        const float on = tail (true), off = tail (false);
        t.check (db (on) - db (off) > 30.0f, "ONE SHOT : apres relachement " + juce::String (db (on), 1) + " dB (on) / " + juce::String (db (off), 1) + " dB (off)");
    }
    // 6. VINTAGE 8-BIT 22K : valeurs tenues (échantillonneur-bloqueur) et quantifiées sur 8 bits
    {
        StabAudioProcessor p;
        setParam (p.apvts, "source", 1.0f);
        setParam (p.apvts, "vintage", 3.0f);
        const auto r = play (p, { { 0.0, 60, 4.0 } }, 0.5);
        int held = 0, onGrid = 0, count = 0;
        for (int i = 4800; i < 20000; ++i)
        {
            const float v = r.getSample (0, i);
            held += v == r.getSample (0, i - 1) ? 1 : 0;
            const float q = v * 128.0f;
            onGrid += std::abs (q - std::round (q)) < 1.0e-3f ? 1 : 0;
            ++count;
        }
        t.check (held > count * 0.45 && onGrid == count, "VINTAGE 8-BIT : " + juce::String (100 * held / count) + " % de valeurs tenues, quantification 8 bits");
    }
    // 7. WAV importé à 44,1 kHz (la 440 Hz) : joué à la note ROOT, il sort à 440 Hz ; il survit à la sauvegarde de l'état
    {
        const auto wavFile = juce::File::createTempFile (".wav");
        writeWav (wavFile, sine (44100.0, 440.0, 0.5f, 44100), 44100.0);
        StabAudioProcessor p;
        const bool loaded = p.loadUserFile (wavFile);
        wavFile.deleteFile();
        const auto r = play (p, { { 0.0, 60, 4.0 } }, 0.6);
        const double f = dominant (r, 400.0, 480.0, 4800, 9600);
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        StabAudioProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool restored = q.getUserName() == p.getUserName() && q.getSourceSample (stab::user) != nullptr
                              && (int) q.apvts.getRawParameterValue ("source")->load() == stab::user;
        t.check (loaded && std::abs (cents (f, 440.0)) < 20.0 && restored, "WAV importe : " + juce::String (f, 1) + " Hz, etat recharge " + (restored ? "oui" : "non"));
    }
    // 8. Rafale de 64 notes en accord MIN9 : voix volées proprement, rien n'explose, ALL NOTES OFF coupe tout
    {
        StabAudioProcessor p;
        setParam (p.apvts, "source", 4.0f);
        setParam (p.apvts, "chord", 8.0f);
        setParam (p.apvts, "oneshot", 0.0f);
        setParam (p.apvts, "release", 2000.0f);
        FakePlayHead ph;
        prepare (p, ph, sr, block, 0);
        juce::AudioBuffer<float> r (2, (int) sr);
        r.clear();
        int maxVoices = 0;
        run (p, ph, r, sr, block, [&] (int pos, int, juce::MidiBuffer& m)
        {
            if (pos < (int) (0.5 * sr))
                m.addEvent (juce::MidiMessage::noteOn (1, 36 + (pos / block) % 48, (juce::uint8) 127), 0);
            if (pos >= (int) (0.6 * sr) && pos < (int) (0.6 * sr) + block)
                m.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        }, [&] (int) { maxVoices = juce::jmax (maxVoices, p.activeVoices.load()); });
        const float end = rms (r, (int) (0.8 * sr), (int) (0.2 * sr));
        t.check (allFinite (r) && maxVoices <= StabAudioProcessor::maxVoices && r.getMagnitude (0, r.getNumSamples()) < 4.0f && end < 1.0e-5f,
                 "rafale : " + juce::String (maxVoices) + " voix max, crete " + juce::String (db (r.getMagnitude (0, r.getNumSamples())), 1) + " dBFS, apres ALL NOTES OFF "
                     + juce::String (db (end), 1) + " dB");
    }
    // 9. Pitch bend : +2 demi-tons
    {
        StabAudioProcessor p;
        setParam (p.apvts, "source", 1.0f);
        FakePlayHead ph;
        prepare (p, ph, sr, block, 0);
        juce::AudioBuffer<float> r (2, (int) (0.6 * sr));
        r.clear();
        run (p, ph, r, sr, block, [&] (int pos, int, juce::MidiBuffer& m)
        {
            if (pos == 0)
            {
                m.addEvent (juce::MidiMessage::pitchWheel (1, 16383), 0);
                m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 1);
            }
        });
        const double f = dominant (r, 260.0, 330.0, 4800, 9600);
        t.check (std::abs (cents (f, 293.66)) < 30.0, "pitch bend : " + juce::String (f, 1) + " Hz (attendu 293,7)");
    }
    // 10. SLICE : boucle de 8 croches, chacune à sa fréquence ; une touche = une croche, à sa hauteur d'origine
    {
        constexpr int step = 12000; // 0,25 s
        juce::AudioBuffer<float> loop (2, 8 * step);
        loop.clear();
        auto hz = [] (int i) { return 300.0 * std::pow (2.0, i / 6.0); };
        for (int s = 0; s < 8; ++s)
            for (int i = 0; i < step; ++i)
            {
                const float v = (float) (std::sin (juce::MathConstants<double>::twoPi * hz (s) * i / sr) * std::exp (-i / 3000.0)) * (s % 2 == 0 ? 0.8f : 0.3f);
                loop.setSample (0, s * step + i, v);
                loop.setSample (1, s * step + i, v);
            }
        const auto file = juce::File::createTempFile (".wav");
        writeWav (file, loop, sr);
        for (const float mode : { 2.0f, 5.0f }) // 8 parts égales, HITS
        {
            StabAudioProcessor p;
            p.loadUserFile (file);
            setParam (p.apvts, "slice", mode);
            setParam (p.apvts, "root", 48.0f);
            double starts[stab::maxSlices];
            const auto sample = p.getSourceSample (stab::user);
            const int count = stab::sliceStarts (sample->hits, (int) mode, 0.5f, starts);
            double worstStart = 0.0, worstPitch = 0.0;
            for (int s = 0; s < 8 && count == 8; ++s)
            {
                worstStart = juce::jmax (worstStart, std::abs (starts[s] * 8.0 - s) * 0.25);
                const auto r = play (p, { { 0.0, 48 + s, 0.1 } }, 0.35);
                worstPitch = juce::jmax (worstPitch, std::abs (cents (dominant (r, 250.0, 800.0, 200, 8000), hz (s))));
                worstPitch = juce::jmax (worstPitch, r.getMagnitude (0, step + 1000, 2000) > 1.0e-3f ? 999.0 : 0.0); // s'arrête à la fin de la tranche
            }
            const auto outside = play (p, { { 0.0, 47, 1.0 }, { 0.0, 56, 1.0 } }, 0.3);
            t.check (count == 8 && worstStart < 0.003 && worstPitch < 25.0 && outside.getMagnitude (0, outside.getNumSamples()) == 0.0f,
                     juce::String ("SLICE ") + (mode < 5.0f ? "8" : "HITS") + " : " + juce::String (count) + " tranches, calage " + juce::String (worstStart * 1000.0, 1)
                         + " ms, hauteur a " + juce::String (worstPitch, 0) + " centiemes pres");
        }
        // Rejouer les 8 tranches dans l'ordre et en rythme redonne la boucle ; CUT : une seule voix à la fois
        StabAudioProcessor p;
        p.loadUserFile (file);
        file.deleteFile();
        setParam (p.apvts, "slice", 2.0f);
        std::vector<Note> notes;
        for (int s = 0; s < 8; ++s)
            notes.push_back ({ s * 0.25 * bpm / 60.0, 60 + s, 0.05, 127 });
        const auto r = play (p, notes, 2.0);
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = 0; i < 8 * step; ++i)
        {
            const double a = r.getSample (0, i), b = loop.getSample (0, i);
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        int voices[2] {};
        for (int k = 0; k < 2; ++k)
        {
            setParam (p.apvts, "scut", k == 0 ? 1.0f : 0.0f);
            FakePlayHead ph;
            prepare (p, ph, sr, block, 0);
            juce::AudioBuffer<float> b (2, (int) (0.2 * sr));
            b.clear();
            run (p, ph, b, sr, block, [&] (int pos, int, juce::MidiBuffer& m)
            {
                if (pos == 0 || pos == block * 10 || pos == block * 20)
                    m.addEvent (juce::MidiMessage::noteOn (1, 60 + pos / (block * 10), (juce::uint8) 100), 0);
            });
            voices[k] = p.activeVoices.load();
        }
        const double match = xy / std::sqrt (xx * yy);
        t.check (match > 0.98 && voices[0] == 1 && voices[1] == 3,
                 "SLICE rejoue : boucle retrouvee a " + juce::String (match * 100.0, 1) + " %, voix avec CUT " + juce::String (voices[0]) + ", sans " + juce::String (voices[1]));
    }
    std::cout << (t.failures == 0 ? "TESTS STAB OK" : "ECHECS STAB") << "\n";
    return std::isfinite (peak) && peak < 4.0f && t.failures == 0 ? 0 : 2;
}
