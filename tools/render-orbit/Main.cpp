// OrbitRender <sortie.wav> [--dry dry.wav] [--ui capture.png]
// Stabs d'accord trance (avec des trous, comme dans un break) passés dans ORBIT avec chacun de ses
// réglages d'usine (2 mesures de jeu + 2 mesures de queue chacun), puis auto-tests : calage des échos,
// ping-pong, durée de la réverbe, freeze, ducking, transposition, sec intact, queue qui s'éteint, stabilité.

#include "PluginProcessor.h"
#include "RenderCommon.h"

#include <ravie/dsp/Random.h>

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;

/** Stabs : accord de la mineur en dents de scie, joués sur certaines croches de 2 mesures, puis silence. */
juce::AudioBuffer<float> makeStabs (double bpm, int bars, int silentBars)
{
    const int eighth = (int) (30.0 / bpm * sr);
    const int total = (bars + silentBars) * 8 * eighth;
    juce::AudioBuffer<float> b (2, total);
    b.clear();
    const bool pattern[] = { 1, 0, 0, 1, 0, 0, 1, 0 };
    const double notes[] = { 220.0, 261.63, 329.63, 440.0 };
    for (int e = 0; e < bars * 8; ++e)
    {
        if (! pattern[e % 8])
            continue;
        const int start = e * eighth;
        for (int i = 0; i < eighth && start + i < total; ++i)
        {
            const double t = i / sr;
            float v = 0.0f;
            for (double f : notes)
            {
                const double ph = f * t;
                v += (float) (2.0 * (ph - std::floor (ph)) - 1.0);
            }
            const float env = (float) (std::min (1.0, t / 0.002) * std::exp (-t * 9.0));
            b.addSample (0, start + i, v * env * 0.15f);
            b.addSample (1, start + i, v * env * 0.15f);
        }
    }
    return b;
}

juce::AudioBuffer<float> process (OrbitAudioProcessor& p, juce::AudioBuffer<float> io, double bpm = 120.0)
{
    FakePlayHead ph;
    ph.bpm = bpm;
    prepare (p, ph, sr, block);
    run (p, ph, io, sr, block);
    return io;
}

juce::AudioBuffer<float> impulse (int len)
{
    juce::AudioBuffer<float> b (2, len);
    b.clear();
    b.setSample (0, 10, 0.8f);
    b.setSample (1, 10, 0.8f);
    return b;
}

/** Position (échantillon) du maximum entre a et b. */
int peakAt (const juce::AudioBuffer<float>& b, int ch, int a, int e)
{
    int best = a;
    for (int i = a; i < e; ++i)
        if (std::abs (b.getSample (ch, i)) > std::abs (b.getSample (ch, best)))
            best = i;
    return best;
}

float peakIn (const juce::AudioBuffer<float>& b, int ch, int a, int len) { return b.getMagnitude (ch, a, juce::jmin (len, b.getNumSamples() - a)); }

/** Effet seul : MIX à 100 %, ducking coupé, réverbe ou délai coupés à la demande. */
void wetOnly (OrbitAudioProcessor& p, bool delay, bool verb)
{
    setParam (p.apvts, "mix", 1.0f);
    setParam (p.apvts, "duck", 0.0f);
    setParam (p.apvts, "dlevel", delay ? 1.0f : 0.0f);
    setParam (p.apvts, "vlevel", verb ? 1.0f : 0.0f);
    setParam (p.apvts, "routing", 0.0f);
    setParam (p.apvts, "dwow", 0.0f);
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    juce::String uiFile, dryFile;
    for (int a = 1; a + 1 < argc; ++a)
    {
        if (juce::String (argv[a]) == "--ui") uiFile = argv[a + 1];
        if (juce::String (argv[a]) == "--dry") dryFile = argv[a + 1];
    }

    // --- Rendu ---
    constexpr double bpm = 138.0;
    const auto stabs = makeStabs (bpm, 2, 2);
    const auto& presets = OrbitAudioProcessor::factoryPresets();
    juce::AudioBuffer<float> out (2, stabs.getNumSamples() * (int) presets.size());
    float peak = 0.0f;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        OrbitAudioProcessor p;
        p.loadFactoryPreset (i);
        const auto r = process (p, stabs, bpm);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, i * stabs.getNumSamples(), r, c, 0, r.getNumSamples());
        const float m = r.getMagnitude (0, r.getNumSamples());
        peak = juce::jmax (peak, m);
        const int half = r.getNumSamples() / 2;
        std::cout << presets[(size_t) i].name << " : crete " << juce::String (db (m), 1) << " dBFS, queue (mesures 3-4) RMS "
                  << juce::String (db (rms (r, half, half)), 1) << " dB\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);
    if (dryFile.isNotEmpty())
        writeWav (cwd.getChildFile (dryFile), stabs, sr);
    if (uiFile.isNotEmpty())
    {
        OrbitAudioProcessor p;
        p.loadFactoryPreset (2);
        process (p, stabs, bpm);
        captureEditor (p, cwd.getChildFile (uiFile));
    }

    Tests t;
    const int beat = (int) (60.0 / 120.0 * sr); // 120 BPM dans les tests
    // 1. Échos à la noire (120 BPM) : un écho par temps, chacun ~-6 dB sous le précédent (FEEDBACK 50 %)
    {
        OrbitAudioProcessor p;
        wetOnly (p, true, false);
        setParam (p.apvts, "dtime", 5.0f); // 1/4
        setParam (p.apvts, "dpong", 0.0f);
        setParam (p.apvts, "dfeed", 0.5f);
        setParam (p.apvts, "dlow", 20.0f);
        setParam (p.apvts, "dhigh", 20000.0f);
        const auto r = process (p, impulse (4 * beat));
        const int e1 = peakAt (r, 0, beat / 2, beat + beat / 2), e2 = peakAt (r, 0, beat + beat / 2, 2 * beat + beat / 2);
        const float a1 = std::abs (r.getSample (0, e1)), a2 = std::abs (r.getSample (0, e2));
        t.check (std::abs (e1 - (beat + 10)) <= 3 && std::abs (e2 - (2 * beat + 10)) <= 4 && std::abs (db (a2) - db (a1) + 6.0f) < 1.5f,
                 "echos 1/4 : " + juce::String (e1 - 10) + " / " + juce::String (e2 - 10) + " ech. (attendu " + juce::String (beat) + " / " + juce::String (2 * beat)
                     + "), 2e echo " + juce::String (db (a2) - db (a1), 1) + " dB");
    }
    // 2. Ping-pong : 1er écho à gauche seulement, 2e à droite seulement
    {
        OrbitAudioProcessor p;
        wetOnly (p, true, false);
        setParam (p.apvts, "dtime", 5.0f);
        setParam (p.apvts, "dfeed", 0.6f);
        const auto r = process (p, impulse (3 * beat));
        const float l1 = peakIn (r, 0, beat - 200, 400), r1 = peakIn (r, 1, beat - 200, 400);
        const float l2 = peakIn (r, 0, 2 * beat - 200, 400), r2 = peakIn (r, 1, 2 * beat - 200, 400);
        t.check (l1 > 0.1f && r1 < l1 * 0.01f && r2 > 0.05f && l2 < r2 * 0.01f,
                 "ping-pong : echo 1 G " + juce::String (db (l1), 1) + " / D " + juce::String (db (r1), 1) + " dB, echo 2 G " + juce::String (db (l2), 1) + " / D "
                     + juce::String (db (r2), 1) + " dB");
    }
    // 3. Réverbe DECAY 2 s : la queue perd ~60 dB en 2 s (mesure de -5 à -25 dB, x3)
    {
        OrbitAudioProcessor p;
        wetOnly (p, false, true);
        setParam (p.apvts, "decay", 2.0f);
        setParam (p.apvts, "predelay", 0.0f);
        setParam (p.apvts, "damp", 0.0f);
        const auto r = process (p, impulse ((int) (4 * sr)));
        // Intégrale de Schroeder (énergie restante)
        std::vector<double> energy ((size_t) r.getNumSamples() + 1, 0.0);
        for (int i = r.getNumSamples() - 1; i >= 0; --i)
            energy[(size_t) i] = energy[(size_t) i + 1] + r.getSample (0, i) * r.getSample (0, i) + r.getSample (1, i) * r.getSample (1, i);
        auto timeAt = [&] (double dbDown)
        {
            const double target = energy[0] * std::pow (10.0, -dbDown / 10.0);
            for (size_t i = 0; i < energy.size(); ++i)
                if (energy[i] < target)
                    return (double) i / sr;
            return 0.0;
        };
        const double rt = (timeAt (25.0) - timeAt (5.0)) * 3.0;
        t.check (rt > 1.4 && rt < 2.8, "reverbe DECAY 2 s : RT60 mesure " + juce::String (rt, 2) + " s");
    }
    // 4. FREEZE : la queue tient (moins de 6 dB de perte entre 1 s et 5 s)
    {
        OrbitAudioProcessor p;
        wetOnly (p, false, true);
        setParam (p.apvts, "decay", 3.0f);
        FakePlayHead ph;
        prepare (p, ph, sr, block);
        juce::AudioBuffer<float> io (2, (int) (6 * sr));
        io.clear();
        ravie::dsp::FastRandom rng (5);
        for (int i = 0; i < (int) (0.5 * sr); ++i)
            for (int c = 0; c < 2; ++c)
                io.setSample (c, i, 0.3f * rng.nextBipolar());
        run (p, ph, io, sr, block, {}, [&] (int pos)
        {
            if (pos >= (int) (0.6 * sr) && pos < (int) (0.6 * sr) + block)
                setParam (p.apvts, "freeze", 1.0f);
        });
        const float a = rms (io, (int) sr, (int) (0.5 * sr)), b = rms (io, (int) (5 * sr), (int) (0.5 * sr));
        t.check (b > 1.0e-3f && db (a) - db (b) < 6.0f, "FREEZE : " + juce::String (db (a), 1) + " dB a 1 s, " + juce::String (db (b), 1) + " dB a 5 s");
    }
    // 5. DUCK : sous un son tenu, l'effet est nettement plus bas avec DUCK à fond
    {
        auto wetUnder = [&] (float duck)
        {
            OrbitAudioProcessor p;
            wetOnly (p, true, true);
            setParam (p.apvts, "duck", duck);
            const auto r = process (p, sine (sr, 330.0, 0.3f, (int) (2 * sr)));
            return rms (r, (int) sr, (int) (0.8 * sr));
        };
        const float off = wetUnder (0.0f), on = wetUnder (1.0f);
        t.check (db (off) - db (on) > 12.0f, "DUCK : effet sous le son " + juce::String (db (off) - db (on), 1) + " dB plus bas");
    }
    // 5 bis. DUCK sur des kicks forts à 128 BPM : l'effet se creuse sur chaque kick et revient avant le suivant
    {
        const int beat128 = (int) (60.0 / 128.0 * sr);
        juce::AudioBuffer<float> kicks (2, 8 * beat128);
        kicks.clear();
        for (int k = 0; k < 8; ++k)
            for (int i = 0; i < (int) (0.18 * sr); ++i)
            {
                const double t = i / sr;
                const float v = 0.95f * (float) std::tanh (6.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t));
                kicks.setSample (0, k * beat128 + i, v);
                kicks.setSample (1, k * beat128 + i, v);
            }
        auto wet = [&] (float duck)
        {
            OrbitAudioProcessor p;
            wetOnly (p, true, true);
            setParam (p.apvts, "duck", duck);
            return process (p, kicks, 128.0);
        };
        const auto off = wet (0.0f), on = wet (1.0f);
        float before = 0.0f, during = 0.0f;
        for (int k = 4; k < 7; ++k)
        {
            before += db (rms (on, k * beat128 - (int) (0.06 * sr), (int) (0.05 * sr))) - db (rms (off, k * beat128 - (int) (0.06 * sr), (int) (0.05 * sr)));
            during += db (rms (on, k * beat128 + (int) (0.02 * sr), (int) (0.1 * sr))) - db (rms (off, k * beat128 + (int) (0.02 * sr), (int) (0.1 * sr)));
        }
        before /= 3.0f;
        during /= 3.0f;
        t.check (during < -15.0f && before > -6.0f, "DUCK sur kicks 128 BPM : " + juce::String (during, 1) + " dB pendant le kick, "
                                                      + juce::String (before, 1) + " dB juste avant le suivant");
    }
    // 6. SHIFT +12 : le 2e écho d'un la 440 sort surtout à 880 Hz
    {
        OrbitAudioProcessor p;
        wetOnly (p, true, false);
        setParam (p.apvts, "dtime", 5.0f);
        setParam (p.apvts, "dpong", 0.0f);
        setParam (p.apvts, "dfeed", 0.7f);
        setParam (p.apvts, "dshift", 6.0f);
        setParam (p.apvts, "dlow", 20.0f);
        setParam (p.apvts, "dhigh", 20000.0f);
        auto in = sine (sr, 440.0, 0.4f, 3 * beat);
        for (int i = beat / 4; i < in.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
                in.setSample (c, i, 0.0f);
        const auto r = process (p, in);
        const int s2 = 2 * beat + 2400;
        const float f440 = toneLevel (r, sr, 440.0, s2, 4800), f880 = toneLevel (r, sr, 880.0, s2, 4800);
        t.check (f880 > 4.0f * f440, "SHIFT +12 : 2e echo, 880 Hz " + juce::String (db (f880) - db (f440), 1) + " dB au-dessus de 440 Hz");
    }
    // 7. MIX 0 : le son sec ressort à l'identique
    {
        OrbitAudioProcessor p;
        setParam (p.apvts, "mix", 0.0f);
        const auto r = process (p, stabs);
        float diff = 0.0f;
        for (int i = 0; i < r.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (r.getSample (0, i) - stabs.getSample (0, i)));
        t.check (diff < 1.0e-6f, "MIX 0 : son sec identique (ecart " + juce::String (diff) + ")");
    }
    // 8. Queue qui s'éteint : DECAY 1 s, plus rien 5 s après la fin du son
    {
        OrbitAudioProcessor p;
        setParam (p.apvts, "decay", 1.0f);
        setParam (p.apvts, "dfeed", 0.3f);
        juce::AudioBuffer<float> in (2, (int) (7 * sr));
        in.clear();
        for (int c = 0; c < 2; ++c)
            in.copyFrom (c, 0, stabs, c, 0, juce::jmin (stabs.getNumSamples(), (int) sr));
        const auto r = process (p, in);
        const float tail = peakIn (r, 0, (int) (6 * sr), (int) sr);
        t.check (tail < 1.0e-4f, "queue eteinte : " + juce::String (db (tail), 1) + " dBFS 5 s apres la fin");
    }
    // FREEZE : la queue figée garde son niveau et ses aigus (avant : -15 dB d'aigus en 9 s)
    for (const bool delay : { false, true })
    {
        OrbitAudioProcessor p;
        wetOnly (p, delay, ! delay);
        setParam (p.apvts, "dwow", 0.3f);
        juce::AudioBuffer<float> io (2, (int) (12 * sr));
        io.clear();
        ravie::dsp::FastRandom rng (3);
        for (int i = 0; i < (int) (2 * sr); ++i)
            for (int c = 0; c < 2; ++c)
                io.setSample (c, i, 0.1f * rng.nextBipolar());
        FakePlayHead ph;
        ph.bpm = 120.0;
        prepare (p, ph, sr, block);
        juce::AudioBuffer<float> start (io.getArrayOfWritePointers(), 2, 0, (int) (1.9 * sr));
        juce::AudioBuffer<float> held (io.getArrayOfWritePointers(), 2, (int) (1.9 * sr), io.getNumSamples() - (int) (1.9 * sr));
        run (p, ph, start, sr, block);
        setParam (p.apvts, "freeze", 1.0f);
        run (p, ph, held, sr, block);
        // aigus = différence entre échantillons voisins
        auto treble = [&io] (double a, double e)
        {
            double sum = 0.0;
            for (int i = (int) (a * sr); i < (int) (e * sr); ++i)
                sum += std::pow (io.getSample (0, i) - io.getSample (0, i - 1), 2.0);
            return (float) std::sqrt (sum / ((e - a) * sr));
        };
        const float lost = db (treble (9.0, 10.5) / treble (3.0, 4.5)); // fenêtres calées sur la boucle du délai (0,75 s)
        t.check (std::abs (lost) < 1.0f, juce::String (delay ? "freeze du delai" : "freeze de la reverbe") + " : aigus " + juce::String (lost, 2) + " dB en 6 s");
    }
    // 8 bis. FREEZE SYNC : demandé au temps 1,3, il se met tout de suite (FREE), au temps 2 (BEAT) ou à la mesure (BAR), à l'échantillon près.
    // Entrée = marches de niveau ; ce qui entre après la bascule ne doit plus se retrouver dans la boucle.
    for (int mode = 0; mode < 3; ++mode)
    {
        OrbitAudioProcessor p;
        setParam (p.apvts, "fsync", (float) mode);
        FakePlayHead ph;
        ph.bpm = 120.0;
        prepare (p, ph, sr, block);
        juce::AudioBuffer<float> io (2, (int) (4 * sr));
        io.clear();
        int frozenAt = -1, freeAt = -1;
        run (p, ph, io, sr, block, [&] (int pos, int, juce::MidiBuffer&)
        {
            if (frozenAt < 0 && p.frozenShown.load())
                frozenAt = pos;
            if (frozenAt >= 0 && freeAt < 0 && ! p.frozenShown.load())
                freeAt = pos;
            if (pos <= (int) (0.65 * sr) && pos + block > (int) (0.65 * sr))
                setParam (p.apvts, "freeze", 1.0f);
            if (pos <= (int) (2.65 * sr) && pos + block > (int) (2.65 * sr))
                setParam (p.apvts, "freeze", 0.0f);
        });
        const double on[] = { 0.65, 1.0, 2.0 }, off[] = { 2.65, 3.0, 4.0 };
        const bool offOk = mode == 2 ? freeAt < 0 : std::abs (freeAt / sr - off[mode]) < 2.1 * block / sr;
        t.check (frozenAt >= 0 && std::abs (frozenAt / sr - on[mode]) < 2.1 * block / sr && offOk,
                 juce::String ("FREEZE SYNC ") + (mode == 0 ? "FREE" : (mode == 1 ? "BEAT" : "BAR")) + " : demande a 0,65 s, fige a " + juce::String (frozenAt / sr, 3)
                     + " s, relache a " + (freeAt < 0 ? juce::String ("la mesure suivante") : juce::String (freeAt / sr, 3) + " s"));
    }
    // 9. Stabilité : tous les réglages poussés (feedback max, shimmer max, transposition, freeze), entrée à +6 dB
    {
        bool ok = true;
        float worst = 0.0f;
        ravie::dsp::FastRandom rng (9);
        juce::AudioBuffer<float> noise (2, (int) (8 * sr));
        for (int i = 0; i < noise.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
                noise.setSample (c, i, (i < (int) (4 * sr) ? 2.0f : 0.0f) * rng.nextBipolar());
        for (int k = 0; k < 4; ++k)
        {
            OrbitAudioProcessor p;
            setParam (p.apvts, "mix", 1.0f);
            setParam (p.apvts, "dfeed", 0.95f);
            setParam (p.apvts, "shimmer", 1.0f);
            setParam (p.apvts, "decay", 30.0f);
            setParam (p.apvts, "size", (float) k / 3.0f);
            setParam (p.apvts, "dshift", (float) (k + 3));
            setParam (p.apvts, "phaser", 1.0f);
            setParam (p.apvts, "freeze", k == 3 ? 1.0f : 0.0f);
            setParam (p.apvts, "dtime", (float) (k * 3));
            const auto r = process (p, noise, 174.0);
            const float m = r.getMagnitude (0, r.getNumSamples());
            worst = juce::jmax (worst, m);
            ok = ok && allFinite (r) && m < 4.0f;
        }
        t.check (ok, "stabilite (feedback, shimmer, freeze a fond) : crete max " + juce::String (db (worst), 1) + " dBFS");
    }
    std::cout << (t.failures == 0 ? "TESTS ORBIT OK" : "ECHECS ORBIT") << "\n";
    return std::isfinite (peak) && peak < 4.0f && t.failures == 0 ? 0 : 2;
}
