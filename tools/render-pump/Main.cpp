// PumpRender <sortie.wav> [--dry dry.wav] [--demo demo.wav] [--ui capture.png]
// Un morceau kick + basse + nappe passé dans PUMP avec chacun de ses réglages d'usine (2 mesures chacun,
// le kick arrivant par l'entrée sidechain pour les réglages de ducking), puis auto-tests : courbe de
// compression statique, knee, sidechain, mode AUTO, filtre de détection, lookahead, attaque / relâchement,
// ducking au tempo / MIDI / KICK, multibande (réponse plate et grave seul), écoute, mix, état, stabilité.

#include "PluginProcessor.h"
#include "RenderCommon.h"

#include <ravie/dsp/Random.h>

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;
constexpr double twoPi = 2.0 * juce::MathConstants<double>::pi;

/** Prépare un PUMP stéréo, avec ou sans entrée sidechain active. */
void prepareProc (PumpAudioProcessor& p, FakePlayHead& ph, bool sidechain)
{
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = sidechain ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    p.setBusesLayout (layout);
    p.setRateAndBufferSizeDetails (sr, block);
    p.setPlayHead (&ph);
    p.prepareToPlay (sr, block);
}

/**
    Fait passer in (2 canaux) dans p, avec sc (2 canaux) sur l'entrée sidechain si non nul.
    midiAt(pos, n, midi) peut ajouter des notes au bloc.
*/
juce::AudioBuffer<float> runSc (PumpAudioProcessor& p, FakePlayHead& ph, const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>* sc,
                                std::function<void (int, int, juce::MidiBuffer&)> midiAt = {})
{
    juce::AudioBuffer<float> out (2, in.getNumSamples());
    const int chans = p.getTotalNumInputChannels();
    juce::AudioBuffer<float> buf (juce::jmax (2, chans), block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < in.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, in.getNumSamples() - pos);
        ph.ppq = ph.startPpq + pos / sr * ph.bpm / 60.0;
        buf.setSize (buf.getNumChannels(), n, false, false, true);
        buf.clear();
        for (int c = 0; c < 2; ++c)
            buf.copyFrom (c, 0, in, c, pos, n);
        if (sc != nullptr && chans >= 4)
            for (int c = 0; c < 2; ++c)
                buf.copyFrom (2 + c, 0, *sc, c, pos, n);
        midi.clear();
        if (midiAt)
            midiAt (pos, n, midi);
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, n);
    }
    return out;
}

juce::AudioBuffer<float> process (PumpAudioProcessor& p, const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>* sc = nullptr, double bpm = 120.0,
                                  std::function<void (int, int, juce::MidiBuffer&)> midiAt = {})
{
    FakePlayHead ph;
    ph.bpm = bpm;
    prepareProc (p, ph, sc != nullptr);
    return runSc (p, ph, in, sc, midiAt);
}

/** Kick de synthèse (sinus qui descend de 150 à 50 Hz) sur chaque temps. */
juce::AudioBuffer<float> makeKicks (double bpm, int len, float amp = 0.9f)
{
    juce::AudioBuffer<float> b (2, len);
    b.clear();
    const double beat = 60.0 / bpm * sr;
    for (int k = 0; k * beat < len; ++k)
    {
        const int start = (int) (k * beat);
        double ph = 0.0;
        for (int i = 0; i < (int) (0.25 * sr) && start + i < len; ++i)
        {
            const double t = i / sr;
            ph += (50.0 + 100.0 * std::exp (-t * 30.0)) / sr;
            const float v = amp * (float) (std::sin (twoPi * ph) * std::exp (-t * 9.0) * std::min (1.0, t / 0.001));
            b.setSample (0, start + i, v);
            b.setSample (1, start + i, v);
        }
    }
    return b;
}

/** Basse en dents de scie (la, fa, do, sol : une note par mesure, tenue) + nappe d'accords : de quoi entendre le pompage. */
juce::AudioBuffer<float> makeMusic (double bpm, int bars)
{
    const int barLen = (int) (4.0 * 60.0 / bpm * sr);
    juce::AudioBuffer<float> b (2, bars * barLen);
    b.clear();
    const double bassNotes[] = { 55.0, 43.65, 65.41, 49.0 };
    const double chords[4][3] = { { 220.0, 261.63, 329.63 }, { 174.61, 220.0, 261.63 }, { 261.63, 329.63, 392.0 }, { 196.0, 246.94, 293.66 } };
    double bassPh = 0.0, padPh[3][2] = {};
    float lp = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const int bar = (i / barLen) % 4;
        bassPh += bassNotes[bar] / sr;
        bassPh -= std::floor (bassPh);
        float bass = (float) (2.0 * bassPh - 1.0);
        lp += (bass - lp) * 0.08f; // basse ronde
        float l = lp * 0.45f, r = lp * 0.45f;
        for (int v = 0; v < 3; ++v)
            for (int s = 0; s < 2; ++s)
            {
                padPh[v][s] += chords[bar][v] * (s == 0 ? 0.997 : 1.003) / sr;
                padPh[v][s] -= std::floor (padPh[v][s]);
                const float saw = (float) (2.0 * padPh[v][s] - 1.0) * 0.045f;
                (s == 0 ? l : r) += saw;
            }
        b.setSample (0, i, l);
        b.setSample (1, i, r);
    }
    return b;
}

float peakIn (const juce::AudioBuffer<float>& b, int start, int len, int ch = 0)
{
    start = juce::jlimit (0, b.getNumSamples(), start);
    return b.getMagnitude (ch, start, juce::jlimit (0, b.getNumSamples() - start, len));
}

/** Réglages neutres pour les tests : rien ne bouge tant qu'on ne l'active pas. */
void neutral (PumpAudioProcessor& p)
{
    setParam (p.apvts, "ratio", 1.0f);
    setParam (p.apvts, "trig", 0.0f);
    setParam (p.apvts, "knee", 0.0f);
    setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceInput);
}

/** Les réglages d'usine qui compressent la piste elle-même (pas de kick en sidechain). */
bool presetOnFullMix (int i)
{
    const juce::String name = PumpAudioProcessor::factoryPresets()[(size_t) i].name;
    return name == "INIT" || name == "BUS GLUE" || name == "NY PARALLEL" || name == "PEAK CATCH";
}

/** Passe un morceau dans un réglage d'usine : kick sur le sidechain (puis remis dans le mix) ou piste entière. */
juce::AudioBuffer<float> renderPreset (int index, const juce::AudioBuffer<float>& music, const juce::AudioBuffer<float>& kicks, double bpm)
{
    PumpAudioProcessor p;
    p.loadFactoryPreset (index);
    const int beat = (int) (60.0 / bpm * sr);
    auto midiAt = [beat] (int pos, int n, juce::MidiBuffer& m)
    {
        for (int s = 0; s < n; ++s)
            if ((pos + s) % beat == 0)
                m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), s);
    };
    if (presetOnFullMix (index))
    {
        juce::AudioBuffer<float> mix (music);
        for (int c = 0; c < 2; ++c)
            mix.addFrom (c, 0, kicks, c, 0, mix.getNumSamples());
        return process (p, mix, nullptr, bpm);
    }
    auto r = process (p, music, &kicks, bpm, midiAt);
    for (int c = 0; c < 2; ++c)
        r.addFrom (c, 0, kicks, c, 0, r.getNumSamples());
    return r;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    juce::String uiFile, dryFile, demoFile;
    for (int a = 1; a + 1 < argc; ++a)
    {
        if (juce::String (argv[a]) == "--ui") uiFile = argv[a + 1];
        if (juce::String (argv[a]) == "--dry") dryFile = argv[a + 1];
        if (juce::String (argv[a]) == "--demo") demoFile = argv[a + 1];
    }

    // --- Rendu : chaque réglage d'usine sur 2 mesures ---
    constexpr double bpm = 128.0;
    const int barLen = (int) (4.0 * 60.0 / bpm * sr);
    const auto music = makeMusic (bpm, 2);
    const auto kicks = makeKicks (bpm, music.getNumSamples(), 0.7f);
    const auto& presets = PumpAudioProcessor::factoryPresets();
    juce::AudioBuffer<float> out (2, music.getNumSamples() * (int) presets.size());
    float peak = 0.0f;
    bool finite = true;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        const auto r = renderPreset (i, music, kicks, bpm);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, i * music.getNumSamples(), r, c, 0, r.getNumSamples());
        const float m = r.getMagnitude (0, r.getNumSamples());
        peak = juce::jmax (peak, m);
        finite = finite && allFinite (r);
        std::cout << presets[(size_t) i].name << " : crete " << juce::String (db (m), 1) << " dBFS, RMS " << juce::String (db (rms (r, 0, r.getNumSamples())), 1) << " dB\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);

    if (dryFile.isNotEmpty())
    {
        juce::AudioBuffer<float> dry (music);
        for (int c = 0; c < 2; ++c)
            dry.addFrom (c, 0, kicks, c, 0, dry.getNumSamples());
        writeWav (cwd.getChildFile (dryFile), dry, sr);
    }

    // Démo à écouter : 4 mesures sans PUMP, puis 4 mesures par réglage marquant
    if (demoFile.isNotEmpty())
    {
        const auto m4 = makeMusic (bpm, 4);
        const auto k4 = makeKicks (bpm, m4.getNumSamples(), 0.7f);
        const char* order[] = { "KICK SIDECHAIN", "PUMP 1/4", "HARD CUT", "BASS ONLY", "PSY ROLL", "SLOW BREATH" };
        juce::AudioBuffer<float> demo (2, m4.getNumSamples() * 7);
        demo.clear();
        for (int c = 0; c < 2; ++c)
        {
            demo.copyFrom (c, 0, m4, c, 0, m4.getNumSamples());
            demo.addFrom (c, 0, k4, c, 0, m4.getNumSamples());
        }
        std::cout << "demo : 0 SANS PUMP";
        for (int k = 0; k < 6; ++k)
            for (int i = 0; i < (int) presets.size(); ++i)
                if (juce::String (presets[(size_t) i].name) == order[k])
                {
                    const auto r = renderPreset (i, m4, k4, bpm);
                    for (int c = 0; c < 2; ++c)
                        demo.copyFrom (c, (k + 1) * m4.getNumSamples(), r, c, 0, r.getNumSamples());
                    std::cout << ", " << (k + 1) << " " << order[k];
                }
        std::cout << " (4 mesures chacun)\n";
        writeWav (cwd.getChildFile (demoFile), demo, sr);
    }

    if (uiFile.isNotEmpty())
    {
        PumpAudioProcessor p;
        p.loadFactoryPreset (1); // KICK SIDECHAIN
        setParam (p.apvts, "trig", 1.0f);
        setParam (p.apvts, "depth", 0.4f);
        FakePlayHead ph;
        ph.bpm = bpm;
        prepareProc (p, ph, true);
        const auto m = makeMusic (bpm, 4);
        const auto k = makeKicks (bpm, m.getNumSamples());
        // on s'arrête juste après un kick pour que l'affichage montre un creux
        juce::AudioBuffer<float> part (2, 3 * barLen + barLen / 2 + 2400), kpart (2, part.getNumSamples());
        for (int c = 0; c < 2; ++c)
        {
            part.copyFrom (c, 0, m, c, 0, part.getNumSamples());
            kpart.copyFrom (c, 0, k, c, 0, part.getNumSamples());
        }
        runSc (p, ph, part, &kpart);
        captureEditor (p, cwd.getChildFile (uiFile));
    }

    Tests t;
    const int beat = (int) (60.0 / 120.0 * sr); // 120 BPM dans les tests
    // 1. Courbe statique : sinus 1 kHz à -6 dBFS, seuil -20, ratio 4 → crête attendue -20 + 14/4 = -16,5 dBFS
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "thresh", -20.0f);
        setParam (p.apvts, "ratio", 4.0f);
        setParam (p.apvts, "attack", 1.0f);
        setParam (p.apvts, "release", 200.0f);
        const auto r = process (p, sine (sr, 1000.0, 0.5f, (int) sr));
        const float outDb = db (peakIn (r, (int) (0.7 * sr), (int) (0.25 * sr)));
        t.check (std::abs (outDb + 16.5f) < 1.0f, "seuil -20 / ratio 4 : crete " + juce::String (outDb, 2) + " dBFS (attendu -16.5)");
    }
    // 2. Knee 12 dB : courbe douce autour du seuil
    {
        const float a = PumpAudioProcessor::gainComputer (-20.0f, -20.0f, 4.0f, 12.0f), b = PumpAudioProcessor::gainComputer (-10.0f, -20.0f, 4.0f, 12.0f),
                    c = PumpAudioProcessor::gainComputer (-30.0f, -20.0f, 4.0f, 12.0f), d = PumpAudioProcessor::gainComputer (-14.0f, -20.0f, 4.0f, 12.0f);
        t.check (std::abs (a + 1.125f) < 0.01f && std::abs (b + 7.5f) < 0.01f && c == 0.0f && std::abs (d + 4.5f) < 0.01f,
                 "knee 12 dB : " + juce::String (a, 3) + " dB au seuil, " + juce::String (b, 2) + " dB a +10, " + juce::String (d, 2) + " dB en bout de knee");
    }
    // 3. Ratio 1 et ducking coupé : le son ressort à l'identique
    {
        PumpAudioProcessor p;
        neutral (p);
        const auto in = makeMusic (120.0, 1);
        const auto r = process (p, in);
        float diff = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < r.getNumSamples(); ++i)
                diff = juce::jmax (diff, std::abs (r.getSample (c, i) - in.getSample (c, i)));
        t.check (diff < 1.0e-6f, "ratio 1 : son intact (ecart " + juce::String (diff) + ")");
    }
    // 4. Sidechain : le kick d'une autre piste creuse une nappe calme (sous le seuil)
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceSidechain);
        setParam (p.apvts, "thresh", -30.0f);
        setParam (p.apvts, "ratio", 10.0f);
        setParam (p.apvts, "attack", 0.3f);
        setParam (p.apvts, "release", 120.0f);
        const auto in = sine (sr, 220.0, 0.1f, 4 * beat);
        const auto k = makeKicks (120.0, 4 * beat);
        const auto r = process (p, in, &k);
        const float onKick = rms (r, 3 * beat + 240, 960), open = rms (r, 3 * beat + (int) (0.85 * beat), 2400);
        const float depthDb = db (onKick) - db (open);
        PumpAudioProcessor q; // même chose sans signal sur le sidechain : rien ne bouge
        neutral (q);
        setParam (q.apvts, "source", (float) PumpAudioProcessor::sourceSidechain);
        setParam (q.apvts, "thresh", -30.0f);
        setParam (q.apvts, "ratio", 10.0f);
        juce::AudioBuffer<float> silent (2, 4 * beat);
        silent.clear();
        const auto r2 = process (q, in, &silent);
        const float still = db (rms (r2, 3 * beat, beat)) - db (rms (in, 3 * beat, beat));
        t.check (depthDb < -15.0f && std::abs (still) < 0.1f,
                 "sidechain : creux de " + juce::String (depthDb, 1) + " dB sur le kick, " + juce::String (still, 2) + " dB sans signal sidechain");
    }
    // 5. Mode AUTO : sans signal sidechain, PUMP compresse la piste elle-même ; avec, il suit le kick
    {
        auto run = [&] (bool withKick)
        {
            PumpAudioProcessor p;
            neutral (p);
            setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceAuto);
            setParam (p.apvts, "thresh", -20.0f);
            setParam (p.apvts, "ratio", 10.0f);
            const auto in = sine (sr, 220.0, 0.5f, 4 * beat);
            juce::AudioBuffer<float> k = withKick ? makeKicks (120.0, 4 * beat, 0.05f) : juce::AudioBuffer<float> (2, 4 * beat);
            if (! withKick)
                k.clear();
            const auto r = process (p, in, &k);
            return db (rms (r, 3 * beat, beat)) - db (rms (in, 3 * beat, beat));
        };
        const float self = run (false), kick = run (true);
        t.check (self < -8.0f && kick > -1.0f,
                 "AUTO : piste compressee de " + juce::String (self, 1) + " dB sans sidechain, " + juce::String (kick, 1) + " dB avec un kick faible en sidechain");
    }
    // 6. Filtre de détection : un grave à 50 Hz sur le sidechain ne déclenche plus avec HPF 500 Hz
    {
        auto grWith = [&] (float hpf)
        {
            PumpAudioProcessor p;
            neutral (p);
            setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceSidechain);
            setParam (p.apvts, "thresh", -20.0f);
            setParam (p.apvts, "ratio", 10.0f);
            setParam (p.apvts, "hpf", hpf);
            const auto in = sine (sr, 1000.0, 0.2f, (int) sr);
            const auto sc = sine (sr, 50.0, 0.5f, (int) sr);
            const auto r = process (p, in, &sc);
            return db (rms (r, (int) (0.6 * sr), (int) (0.3 * sr))) - db (rms (in, (int) (0.6 * sr), (int) (0.3 * sr)));
        };
        const float off = grWith (20.0f), on = grWith (500.0f);
        t.check (off < -10.0f && on > -1.0f, "HPF de detection : " + juce::String (off, 1) + " dB sans filtre, " + juce::String (on, 1) + " dB avec HPF 500 Hz");
    }
    // 7. Lookahead 5 ms : latence annoncée, son retardé d'autant, attaque mieux tenue
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "lookahead", 5.0f);
        juce::AudioBuffer<float> imp (2, 4096);
        imp.clear();
        imp.setSample (0, 1000, 0.5f);
        imp.setSample (1, 1000, 0.5f);
        const auto r = process (p, imp);
        int at = 0;
        for (int i = 0; i < r.getNumSamples(); ++i)
            if (std::abs (r.getSample (0, i)) > 0.25f)
                at = i;
        auto overshoot = [&] (float la)
        {
            PumpAudioProcessor q;
            neutral (q);
            setParam (q.apvts, "thresh", -20.0f);
            setParam (q.apvts, "ratio", 20.0f);
            setParam (q.apvts, "attack", 1.0f);
            setParam (q.apvts, "lookahead", la);
            juce::AudioBuffer<float> step (2, (int) (0.3 * sr));
            step.clear();
            for (int i = (int) (0.1 * sr); i < step.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    step.setSample (c, i, 0.9f * (float) std::sin (twoPi * 200.0 * i / sr));
            const auto o = process (q, step);
            return db (o.getMagnitude (0, 0, o.getNumSamples()));
        };
        const float without = overshoot (0.0f), with = overshoot (5.0f);
        t.check (p.getLatencySamples() == 240 && at == 1240 && with < without - 3.0f,
                 "lookahead 5 ms : latence " + juce::String (p.getLatencySamples()) + " ech., impulsion a " + juce::String (at) + " (attendu 1240), crete d'attaque "
                     + juce::String (without, 1) + " -> " + juce::String (with, 1) + " dBFS");
    }
    // 8. Relâchement : 200 ms après un coup fort, RELEASE 500 ms garde nettement plus de réduction que 50 ms
    {
        auto grAfter = [&] (float release)
        {
            PumpAudioProcessor p;
            neutral (p);
            setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceSidechain);
            setParam (p.apvts, "thresh", -30.0f);
            setParam (p.apvts, "ratio", 20.0f);
            setParam (p.apvts, "release", release);
            const auto in = sine (sr, 300.0, 0.2f, (int) sr);
            auto sc = sine (sr, 300.0, 0.8f, (int) sr);
            for (int i = (int) (0.3 * sr); i < sc.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    sc.setSample (c, i, 0.0f);
            const auto r = process (p, in, &sc);
            return db (rms (r, (int) (0.5 * sr), 960)) - db (rms (in, (int) (0.5 * sr), 960));
        };
        const float fast = grAfter (50.0f), slow = grAfter (500.0f);
        t.check (fast > -1.0f && slow < -6.0f, "release : " + juce::String (fast, 1) + " dB (50 ms) / " + juce::String (slow, 1) + " dB (500 ms) 200 ms apres le coup");
    }
    // 9. Ducking au tempo (1/4, 120 BPM) : creux sur chaque temps, plein en fin de temps
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "trig", (float) PumpAudioProcessor::trigTempo);
        setParam (p.apvts, "rate", 2.0f);
        const auto r = process (p, sine (sr, 440.0, 0.5f, 4 * beat));
        const float dip = rms (r, 2 * beat + 48, 240), open = rms (r, 2 * beat + (int) (0.85 * beat), 2400);
        int minAt = 2 * beat - 2400;
        for (int i = minAt, lo = 0; i < 2 * beat + 2400; i += 48)
        {
            const float v = rms (r, i, 48);
            if (lo == 0 || v < rms (r, minAt, 48))
                minAt = i;
            lo = 1;
        }
        t.check (db (dip) - db (open) < -18.0f && std::abs (minAt - 2 * beat) < 480,
                 "TEMPO 1/4 : creux " + juce::String (db (dip) - db (open), 1) + " dB, au plus bas " + juce::String ((minAt - 2 * beat) * 1000.0 / sr, 1) + " ms apres le temps");
    }
    // 10. Ducking MIDI : rien avant la note, creux juste après, revenu un temps plus tard
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "trig", (float) PumpAudioProcessor::trigMidi);
        const int noteAt = (int) sr;
        const auto in = sine (sr, 440.0, 0.5f, 2 * (int) sr);
        const auto r = process (p, in, nullptr, 120.0, [noteAt] (int pos, int n, juce::MidiBuffer& m)
        {
            if (noteAt >= pos && noteAt < pos + n)
                m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), noteAt - pos);
        });
        const float before = db (rms (r, (int) (0.5 * sr), 4800)) - db (rms (in, (int) (0.5 * sr), 4800));
        const float dip = db (rms (r, noteAt + 48, 240)) - db (rms (in, noteAt + 48, 240));
        const float after = db (rms (r, noteAt + beat + 2400, 4800)) - db (rms (in, noteAt + beat + 2400, 4800));
        t.check (std::abs (before) < 0.05f && dip < -18.0f && std::abs (after) < 0.1f,
                 "MIDI : " + juce::String (before, 2) + " dB avant la note, creux " + juce::String (dip, 1) + " dB, " + juce::String (after, 2) + " dB un temps apres");
    }
    // 11. Ducking KICK : la courbe repart sur chaque kick du sidechain, pas entre
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "trig", (float) PumpAudioProcessor::trigKick);
        setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceSidechain);
        setParam (p.apvts, "rate", 1.0f); // 1/8 : la courbe finit bien avant le kick suivant
        const auto in = sine (sr, 440.0, 0.5f, 4 * beat);
        const auto k = makeKicks (120.0, 4 * beat);
        const auto r = process (p, in, &k);
        const float dip1 = db (rms (r, beat + 96, 240)) - db (rms (in, beat + 96, 240));
        const float dip3 = db (rms (r, 3 * beat + 96, 240)) - db (rms (in, 3 * beat + 96, 240));
        const float between = db (rms (r, beat + (int) (0.75 * beat), 2400)) - db (rms (in, beat + (int) (0.75 * beat), 2400));
        t.check (dip1 < -20.0f && dip3 < -20.0f && std::abs (between) < 0.2f,
                 "KICK : creux " + juce::String (dip1, 1) + " / " + juce::String (dip3, 1) + " dB sur les kicks, " + juce::String (between, 2) + " dB entre");
    }
    // 11 bis. Ducking KICK avec un kick saturé dont la queue reste à fond jusqu'au suivant (Hammer) :
    // il ne redescend jamais sous le seuil, chaque coup doit quand même relancer la courbe
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "trig", (float) PumpAudioProcessor::trigKick);
        setParam (p.apvts, "source", (float) PumpAudioProcessor::sourceSidechain);
        setParam (p.apvts, "rate", 1.0f);
        const double bpm = 150.0;
        const int b150 = (int) (60.0 / bpm * sr);
        const auto in = sine (sr, 440.0, 0.5f, 6 * b150);
        juce::AudioBuffer<float> k (2, 6 * b150);
        for (int i = 0; i < k.getNumSamples(); ++i)
        {
            static double ph = 0.0;
            const int pos = i % b150;
            if (pos == 0)
                ph = 0.0;
            const double t = pos / sr;
            ph += (50.0 * std::exp2 (36.0 / 12.0 * std::exp (-t / 0.03))) / sr; // +36 demi-tons qui retombent, comme Hammer
            const float v = 0.97f * (float) std::tanh (30.0 * std::sin (twoPi * ph) * std::exp (-t * 3.0));
            k.setSample (0, i, v);
            k.setSample (1, i, v);
        }
        const auto r = process (p, in, &k, bpm);
        bool all = true;
        juce::String dips;
        for (int b = 1; b < 6; ++b)
        {
            float dip = 0.0f; // creux le plus profond (fenêtres de 5 ms) dans les 150 ms qui suivent le coup
            int when = 0;
            for (int w = 0; w < 30; ++w)
            {
                const float d = db (rms (r, b * b150 + w * 240, 240)) - db (rms (in, b * b150 + w * 240, 240));
                if (d < dip)
                {
                    dip = d;
                    when = w * 5;
                }
            }
            all = all && dip < -15.0f && when <= 60;
            dips << juce::String (dip, 1) << " (" << when << " ms) ";
        }
        t.check (all, "KICK sur un kick sature continu (150 BPM) : creux " + dips + "dB a chaque coup");
    }
    // 12. Multibande « grave seul » : le 60 Hz se creuse, le 6 kHz ne bouge pas
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "trig", (float) PumpAudioProcessor::trigTempo);
        setParam (p.apvts, "mband", 1.0f);
        setParam (p.apvts, "alow", 1.0f);
        setParam (p.apvts, "amid", 0.0f);
        setParam (p.apvts, "ahigh", 0.0f);
        auto in = sine (sr, 60.0, 0.4f, 4 * beat);
        const auto hi = sine (sr, 6000.0, 0.2f, 4 * beat);
        for (int c = 0; c < 2; ++c)
            in.addFrom (c, 0, hi, c, 0, in.getNumSamples());
        const auto r = process (p, in);
        const int at = 2 * beat + 240;
        const float low = db (toneLevel (r, sr, 60.0, at, 960)) - db (toneLevel (r, sr, 60.0, 2 * beat + (int) (0.85 * beat), 4800));
        const float high = db (toneLevel (r, sr, 6000.0, at, 960)) - db (toneLevel (r, sr, 6000.0, 2 * beat + (int) (0.85 * beat), 4800));
        t.check (low < -15.0f && std::abs (high) < 1.0f, "multibande grave seul : 60 Hz " + juce::String (low, 1) + " dB, 6 kHz " + juce::String (high, 2) + " dB");
    }
    // 13. Multibande sans réduction : réponse plate (crossovers Linkwitz-Riley)
    {
        float worst = 0.0f;
        for (double hz : { 50.0, 120.0, 400.0, 2500.0, 9000.0 })
        {
            PumpAudioProcessor p;
            neutral (p);
            setParam (p.apvts, "mband", 1.0f);
            const auto in = sine (sr, hz, 0.3f, (int) (0.5 * sr));
            const auto r = process (p, in);
            worst = juce::jmax (worst, std::abs (db (toneLevel (r, sr, hz, (int) (0.3 * sr), 4800)) - db (0.3f)));
        }
        t.check (worst < 0.1f, "multibande sans reduction : ecart max " + juce::String (worst, 3) + " dB (50 Hz a 9 kHz)");
    }
    // 14. LISTEN : on entend le signal de détection filtré (HPF 1 kHz : le 50 Hz disparaît)
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "listen", 1.0f);
        setParam (p.apvts, "hpf", 1000.0f);
        const auto in = sine (sr, 50.0, 0.5f, (int) (0.5 * sr));
        const auto r = process (p, in);
        const float d = db (rms (r, (int) (0.3 * sr), 4800)) - db (rms (in, (int) (0.3 * sr), 4800));
        t.check (d < -30.0f, "LISTEN + HPF 1 kHz : 50 Hz a " + juce::String (d, 1) + " dB");
    }
    // 15. MIX 0 : son d'origine intact même avec une compression extrême
    {
        PumpAudioProcessor p;
        neutral (p);
        setParam (p.apvts, "thresh", -50.0f);
        setParam (p.apvts, "ratio", 20.0f);
        setParam (p.apvts, "makeup", 20.0f);
        setParam (p.apvts, "trig", 1.0f);
        setParam (p.apvts, "mix", 0.0f);
        const auto in = makeMusic (120.0, 1);
        const auto r = process (p, in);
        float diff = 0.0f;
        for (int i = 0; i < r.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (r.getSample (0, i) - in.getSample (0, i)));
        t.check (diff < 1.0e-6f, "MIX 0 : son d'origine intact (ecart " + juce::String (diff) + ")");
    }
    // 16. État : la courbe dessinée et les réglages reviennent à l'identique
    {
        PumpAudioProcessor p;
        p.loadFactoryPreset (4);
        p.curve.addPoint ({ 0.6f, 0.3f });
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        PumpAudioProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool ok = q.curve.toString() == p.curve.toString() && q.apvts.getRawParameterValue ("mband")->load() > 0.5f
                        && std::abs (q.apvts.getRawParameterValue ("ahigh")->load()) < 1.0e-6f && q.curvePreset.load() == p.curvePreset.load();
        t.check (ok, "etat : courbe (" + juce::String ((int) q.curve.getPoints().size()) + " points) et reglages restaures");
    }
    // 17. Mono : piste mono acceptée et traitée
    {
        PumpAudioProcessor p;
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.inputBuses.add (juce::AudioChannelSet::disabled());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        const bool ok = p.checkBusesLayoutSupported (mono) && p.setBusesLayout (mono);
        p.setRateAndBufferSizeDetails (sr, block);
        p.prepareToPlay (sr, block);
        setParam (p.apvts, "thresh", -20.0f);
        juce::AudioBuffer<float> b (1, block);
        juce::MidiBuffer m;
        float outPk = 0.0f;
        for (int k = 0; k < 200; ++k)
        {
            for (int i = 0; i < block; ++i)
                b.setSample (0, i, 0.5f * (float) std::sin (twoPi * 1000.0 * (k * block + i) / sr));
            p.processBlock (b, m);
            outPk = b.getMagnitude (0, 0, block);
        }
        t.check (ok && outPk < 0.3f && outPk > 0.05f, "mono : " + juce::String (ok ? "accepte" : "refuse") + ", crete " + juce::String (db (outPk), 1) + " dBFS");
    }
    // 18. Stabilité : réglages extrêmes, entrée et sidechain à +6 dB
    {
        bool ok = true;
        float worst = 0.0f;
        ravie::dsp::FastRandom rng (7);
        juce::AudioBuffer<float> noise (2, (int) (2 * sr)), scNoise (2, (int) (2 * sr));
        for (int i = 0; i < noise.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
            {
                noise.setSample (c, i, 2.0f * rng.nextBipolar());
                scNoise.setSample (c, i, (i % 24000 < 2400 ? 2.0f : 0.0f) * rng.nextBipolar());
            }
        for (int k = 0; k < 6; ++k)
        {
            PumpAudioProcessor p;
            setParam (p.apvts, "source", (float) (k % 3));
            setParam (p.apvts, "thresh", k % 2 == 0 ? -60.0f : 0.0f);
            setParam (p.apvts, "ratio", 20.0f);
            setParam (p.apvts, "attack", 0.05f);
            setParam (p.apvts, "release", k < 3 ? 10.0f : 1000.0f);
            setParam (p.apvts, "knee", (float) k * 4.0f);
            setParam (p.apvts, "detect", (float) (k % 2));
            setParam (p.apvts, "lookahead", (float) k * 2.0f);
            setParam (p.apvts, "makeup", 24.0f);
            setParam (p.apvts, "hpf", 1000.0f);
            setParam (p.apvts, "lpf", 60.0f);
            setParam (p.apvts, "trig", (float) (k % 4));
            setParam (p.apvts, "rate", (float) (k % 5));
            setParam (p.apvts, "mband", (float) (k % 2));
            setParam (p.apvts, "xlow", 500.0f);
            setParam (p.apvts, "xhigh", 800.0f);
            setParam (p.apvts, "mix", 0.5f);
            const auto r = process (p, noise, &scNoise, 174.0);
            const float m = r.getMagnitude (0, r.getNumSamples());
            worst = juce::jmax (worst, m);
            ok = ok && allFinite (r);
        }
        t.check (ok, "stabilite (reglages extremes) : sortie finie, crete max " + juce::String (db (worst), 1) + " dBFS");
    }
    std::cout << (t.failures == 0 ? "TESTS PUMP OK" : "ECHECS PUMP") << "\n";
    return finite && std::isfinite (peak) && peak < 4.0f && t.failures == 0 ? 0 : 2;
}
