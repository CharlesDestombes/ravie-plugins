// LarynxRender --watch <secondes> : affiche le voyant à chaque changement, pendant qu'EtauRender --live tourne à côté
// LarynxRender <sortie.wav> [--ui capture.png] [--demo demo.wav] [--dump dossier] [--compare dossier]
// Une voix de synthèse passée dans LARYNX avec chacun de ses presets, puis les tests de la fiche qui n'ont pas
// besoin d'Ableton. --dump enregistre des rendus bruts et leurs états ; --compare recharge ces états et vérifie
// que la sortie est identique au bit près (V2 avec ses fonctions éteintes = V1).

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "TestSignals.h"

#include <map>

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;
using Larynx = LarynxAudioProcessor;
const char* moduleIds[] = { "clean", "deess", "level", "dirt", "air" };

struct Rig
{
    Larynx p;
    FakePlayHead ph;
    double fs = sr;

    explicit Rig (double rate = sr, int channels = 2) : fs (rate)
    {
        const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (set);
        l.outputBuses.add (set);
        p.setBusesLayout (l);
        p.setRateAndBufferSizeDetails (fs, block);
        p.setPlayHead (&ph);
        ph.bpm = 120.0;
    }

    void set (const juce::String& id, float v) { setParam (p.apvts, id, v); }
    void modules (float v)
    {
        for (auto* id : moduleIds)
            set (id, v);
    }
    float get (const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
    void prepare() { p.prepareToPlay (fs, block); }

    Buffer run (const Buffer& in, std::function<void (int)> onBlock = {}, std::function<void (int)> after = {})
    {
        const int ch = p.getMainBusNumInputChannels();
        Buffer out (ch, in.getNumSamples()), buf (ch, block);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < in.getNumSamples(); pos += block)
        {
            const int n = juce::jmin (block, in.getNumSamples() - pos);
            if (onBlock)
                onBlock (pos);
            buf.setSize (ch, n, false, false, true);
            for (int c = 0; c < ch; ++c)
                buf.copyFrom (c, 0, in, c, pos, n);
            p.processBlock (buf, midi);
            for (int c = 0; c < ch; ++c)
                out.copyFrom (c, pos, buf, c, 0, n);
            ph.ppq += n / fs * ph.bpm / 60.0;
            if (after)
                after (pos);
        }
        return out;
    }
};

juce::String num (double v, int d = 1) { return d == 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, d); }

/** Une voyelle tenue (harmoniques de 160 Hz) : un son régulier, sans attaque. */
Buffer makeVowel (double fs, float amp, int len)
{
    auto b = silence (len);
    for (int h = 1; h <= 24; ++h)
        b = sum (b, sine (fs, 160.0 * h, amp / (float) h, len));
    return b;
}

/** Bruit limité à une bande, façon « s ». */
Buffer makeEss (double fs, float amp, int len)
{
    auto b = silence (len);
    ravie::dsp::FastRandom rng (5);
    ravie::dsp::Svf a, c;
    a.set (fs, 6800.0, 1.5);
    c.set (fs, 6800.0, 1.5);
    for (int i = 0; i < len; ++i)
    {
        const float v = 2.0f * amp * c.process (a.process (rng.nextBipolar()).band).band;
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

std::map<juce::String, std::function<void (Rig&)>> scenarios()
{
    std::map<juce::String, std::function<void (Rig&)>> list;
    for (int i = 0; i < (int) Larynx::factoryPresets().size(); ++i)
        list["preset" + juce::String (i)] = [i] (Rig& r) { r.p.loadFactoryPreset (i); };
    for (int seed = 1; seed <= 12; ++seed)
        list["hasard" + juce::String (seed)] = [seed] (Rig& r)
        {
            juce::Random rnd (seed);
            for (auto* id : { "clean", "deess", "level", "dirt", "air", "grain", "mix", "output", "calib" })
                r.p.apvts.getParameter (id)->setValueNotifyingHost (juce::String (id) == "calib" ? 0.4f + 0.2f * rnd.nextFloat() : rnd.nextFloat());
        };
    return list;
}

void saveSnapshot (juce::Component& c, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream os (file);
    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f), os);
}

const char* lightName (larynx::ClearanceLight::State s)
{
    const char* names[] = { "indisponible", "gris", "orange", "vert" };
    return names[(int) s];
}

/** Larynx en temps réel sur une voix, dans son propre processus : le voyant doit voir l'Étau d'un autre. */
int watch (double seconds)
{
    Rig r;
    r.prepare();
    const auto voice = makeVoice (sr, 4800);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    int last = -1;
    while (juce::Time::getMillisecondCounterHiRes() - start < seconds * 1000.0)
    {
        r.run (voice);
        pump (100);
        if (const int now = (int) r.p.light.get(); now != last)
        {
            last = now;
            std::cout << "voyant " << num ((juce::Time::getMillisecondCounterHiRes() - start) / 1000.0) << " s : " << lightName ((larynx::ClearanceLight::State) now) << "\n";
        }
    }
    return 0;
}

int dumpOrCompare (const juce::File& dir, bool compare)
{
    int bad = 0;
    const auto in = makeVoice (sr, (int) (4.0 * sr));
    for (auto& [name, setup] : scenarios())
    {
        const auto stateFile = dir.getChildFile (name + ".state"), audioFile = dir.getChildFile (name + ".f32");
        Rig r;
        juce::MemoryBlock mb;
        if (compare)
        {
            if (! stateFile.loadFileAsData (mb))
                return 1;
        }
        else
        {
            Rig source; // l'état est relu dans une instance neuve, comme le fera l'autre version
            setup (source);
            source.p.getStateInformation (mb);
            dir.createDirectory();
            stateFile.replaceWithData (mb.getData(), mb.getSize());
        }
        r.p.setStateInformation (mb.getData(), (int) mb.getSize());
        r.prepare();
        const auto out = r.run (in);
        juce::MemoryBlock audio;
        for (int c = 0; c < 2; ++c)
            audio.append (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
        if (compare)
        {
            juce::MemoryBlock ref;
            audioFile.loadFileAsData (ref);
            const bool same = ref == audio;
            bad += same ? 0 : 1;
            std::cout << name << " : " << (same ? "identique au bit pres  OK" : "DIFFERENT  ECHEC") << "\n";
        }
        else
            audioFile.replaceWithData (audio.getData(), audio.getSize());
    }
    return bad;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    std::cout << std::unitbuf; // les tests déjà passés restent lisibles si un suivant plante
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    juce::String uiFile, demoFile;
    for (int a = 1; a + 1 < argc; ++a)
    {
        const juce::String s (argv[a]);
        if (s == "--ui") uiFile = argv[a + 1];
        if (s == "--demo") demoFile = argv[a + 1];
        if (s == "--watch") return watch (juce::String (argv[a + 1]).getDoubleValue());
        if (s == "--dump") return dumpOrCompare (cwd.getChildFile (argv[a + 1]), false);
        if (s == "--compare") return dumpOrCompare (cwd.getChildFile (argv[a + 1]), true);
    }

    // --- Rendu : chaque preset sur 4 s de voix ---
    const int four = (int) (4.0 * sr);
    const auto voice = makeVoice (sr, four);
    const auto& presets = Larynx::factoryPresets();
    Buffer out (2, four * (int) presets.size());
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        Rig r;
        r.p.loadFactoryPreset (i);
        r.prepare();
        float ess = 0.0f, level = 0.0f;
        const auto o = r.run (voice, {}, [&] (int) { ess = juce::jmax (ess, r.p.essShown.load()); level = juce::jmax (level, r.p.levelShown.load()); });
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, i * four, o, c, 0, four);
        std::cout << presets[(size_t) i].name << " : crete " << num (db (o.getMagnitude (0, four))) << " dBFS, volume " << num (loudness (o, sr, 0, four)) << " LUFS (voix "
                  << num (loudness (voice, sr, 0, four)) << "), De-ess -" << num (ess) << " dB, Level -" << num (level) << " dB\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);

    if (demoFile.isNotEmpty())
    {
        // La voix seule sans LARYNX, puis avec chaque preset, puis posée sur une instru
        Buffer demo (2, four * ((int) presets.size() + 2));
        demo.clear();
        const auto m = sum (makeInstrumental (sr, 128.0, four), makeKicks (sr, 128.0, four, 0.5f));
        auto put = [&] (int slot, const Buffer& b) { for (int c = 0; c < 2; ++c) demo.copyFrom (c, slot * four, b, c, 0, four); };
        put (0, voice);
        for (int i = 1; i < (int) presets.size(); ++i)
        {
            Buffer part (2, four);
            for (int c = 0; c < 2; ++c)
                part.copyFrom (c, 0, out, c, i * four, four);
            put (i, part);
            if (i == 3)
                put ((int) presets.size() + 1, sum (m, part));
        }
        put ((int) presets.size(), sum (m, voice));
        writeWav (cwd.getChildFile (demoFile), demo, sr);
    }

    if (uiFile.isNotEmpty())
    {
        const auto file = cwd.getChildFile (uiFile);
        Rig r;
        r.p.loadFactoryPreset (3);
        r.prepare();
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.p.createEditor());
        for (int k = 0; k < 40; ++k)
        {
            Buffer part (2, 2048);
            for (int c = 0; c < 2; ++c)
                part.copyFrom (c, 0, voice, c, 2048 * k, 2048);
            r.run (part);
            pump (20);
        }
        captureEditor (r.p, file);
        {
            ravie::etaulink::Publisher etau; // V2 : voyant vert et réglages de THROW ouverts
            for (int k = 0; k < 6; ++k)
            {
                etau.publish (2.0f);
                r.run (voice);
                pump (60);
            }
            std::unique_ptr<juce::AudioProcessorEditor> v2 (new LarynxAudioProcessorEditor (r.p));
            dynamic_cast<LarynxAudioProcessorEditor&> (*v2).showThrowSettings (true);
            r.set ("throw", 1.0f);
            pump (60);
            saveSnapshot (*v2, file.getSiblingFile (file.getFileNameWithoutExtension() + "-v2.png"));
            r.set ("throw", 0.0f);
        }
    }

    Tests t;
    t.check (allFinite (out), "rendu : pas de NaN");

    // 1. Les cinq boutons et la Sortie à zéro : identique, à la latence déclarée près
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Rig r (fs);
        r.modules (0.0f);
        r.prepare();
        const auto in = makeVoice (fs, (int) fs);
        const auto o = r.run (in);
        const float d = maxDiff (in, o, r.p.getLatencySamples());
        t.check (d == 0.0f, "cinq boutons a zero, " + juce::String (fs, 0) + " Hz : son identique, retard " + juce::String (r.p.getLatencySamples()) + " echantillons ("
                                + num (1000.0 * r.p.getLatencySamples() / fs, 2) + " ms), ecart " + num (d, 9));
    }

    // 2. Clean : coupe-bas de 24 dB/oct, de 20 à 200 Hz, et creux de 6 dB au plus autour de 300 Hz
    {
        auto change = [] (float clean, double hz, float amp)
        {
            Rig r;
            r.modules (0.0f);
            r.set ("clean", clean);
            r.prepare();
            return db (toneLevel (r.run (sine (sr, hz, amp, (int) (2.0 * sr))), sr, hz, (int) sr, (int) sr)) - db (amp);
        };
        const float cut = change (1.0f, 200.0, 0.001f), slope = change (1.0f, 50.0, 0.001f) - change (1.0f, 100.0, 0.001f), mud = change (1.0f, 300.0, 0.4f) - change (1.0f, 300.0, 0.001f),
                    quiet = change (0.4f, 1000.0, 0.4f), low = change (0.05f, 100.0, 0.001f);
        t.check (std::abs (cut + 3.0f) < 0.3f && std::abs (slope + 24.0f) < 1.0f && mud < -5.0f && mud > -6.1f && std::abs (quiet) < 0.7f && std::abs (low) < 0.1f,
                 "Clean a 100 % : " + num (cut) + " dB a 200 Hz, pente " + num (slope) + " dB/oct, creux a 300 Hz " + num (mud) + " dB ; a 40 %, 1 kHz bouge de " + num (quiet, 2) + " dB ; a 5 %, 100 Hz de " + num (low, 2) + " dB");
    }

    // 3. De-ess : les « s » baissent, de 10 dB au plus, les voyelles ne bougent pas, à fort comme à faible volume
    {
        auto run = [] (const Buffer& in, float amount)
        {
            Rig r;
            r.modules (0.0f);
            r.set ("deess", amount);
            r.prepare();
            const auto o = r.run (in);
            return db (rms (o, 24000, 24000)) - db (rms (in, 24000, 24000));
        };
        const int len = (int) sr;
        const float loud = run (makeEss (sr, 0.4f, len), 1.0f), soft = run (makeEss (sr, 0.04f, len), 1.0f), def = run (makeEss (sr, 0.4f, len), 0.3f), vowel = run (makeVowel (sr, 0.3f, len), 1.0f);
        t.check (loud < -6.0f && loud > -10.1f && std::abs (loud - soft) < 1.0f && def < -1.5f && def > -3.1f && std::abs (vowel) < 0.1f,
                 "De-ess : un s fort " + num (loud) + " dB, faible " + num (soft) + " dB a 100 % ; " + num (def) + " dB a 30 % ; voyelle " + num (vowel, 2) + " dB");
    }

    // 4. Level : réduction totale qui suit le bouton, 12 dB au plus, et dynamique resserrée
    {
        juce::String text;
        bool ok = true;
        float previous = -1.0f;
        for (float amount : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            Rig r;
            r.modules (0.0f);
            r.set ("level", amount);
            r.prepare();
            const auto in = sine (sr, 500.0, 1.0f, (int) (2.0 * sr));
            const float drop = db (rms (in, (int) sr, (int) sr)) - db (rms (r.run (in), (int) sr, (int) sr));
            ok = ok && drop > previous && drop <= 12.01f * amount + 0.001f;
            previous = drop;
            text << " " << num (drop);
        }
        ok = ok && previous > 11.0f;
        Rig r;
        r.modules (0.0f);
        r.set ("level", 1.0f);
        r.prepare();
        const auto weak = sine (sr, 500.0, 0.05f, (int) (2.0 * sr)), strong = sine (sr, 500.0, 0.5f, (int) (2.0 * sr));
        const float a = db (rms (r.run (weak), (int) sr, (int) sr)), b = db (rms (r.run (strong), (int) sr, (int) sr));
        t.check (ok && b - a < 12.0f, "Level a 0, 25, 50, 75, 100 % sur un son a 0 dBFS : -dB" + text + " ; 20 dB d'ecart deviennent " + num (b - a) + " dB");
    }

    // 5. Dirt : volume compensé avec les trois grains, sur toute la course
    {
        const int len = (int) (6.0 * sr);
        const auto in = makeVoice (sr, len);
        const float ref = loudness (in, sr, (int) (3.0 * sr), (int) (3.0 * sr));
        juce::String text;
        float worst = 0.0f;
        for (int g = 0; g < 3; ++g)
        {
            text << " " << (g == 0 ? "CHAUD" : (g == 1 ? "CRUNCH" : "GABBER"));
            for (float d : { 0.1f, 0.4f, 0.7f, 1.0f })
            {
                Rig r;
                r.modules (0.0f);
                r.set ("dirt", d);
                r.set ("grain", (float) g);
                r.prepare();
                const float change = loudness (r.run (in), sr, (int) (3.0 * sr), (int) (3.0 * sr)) - ref;
                worst = juce::jmax (worst, std::abs (change));
                text << " " << (change > 0 ? "+" : "") << num (change);
            }
        }
        t.check (worst < 3.0f, "Dirt a volume compense (dB d'ecart percu a 10, 40, 70, 100 %) :" + text);
    }

    // 6. Dirt : harmoniques différentes selon le grain, et repliement étouffé par le suréchantillonnage
    {
        juce::String text;
        std::array<float, 3> third {};
        float alias = -200.0f;
        for (int g = 0; g < 3; ++g)
        {
            Rig r;
            r.modules (0.0f);
            r.set ("dirt", 0.6f);
            r.set ("grain", (float) g);
            r.prepare();
            const auto o = r.run (sine (sr, 1000.0, 0.15f, (int) (3.0 * sr)));
            const int at = (int) (2.0 * sr), n = (int) sr;
            const float f = db (toneLevel (o, sr, 1000.0, at, n));
            third[(size_t) g] = db (toneLevel (o, sr, 3000.0, at, n)) - f;
            text << " " << num (db (toneLevel (o, sr, 2000.0, at, n)) - f) << "/" << num (third[(size_t) g]);
            r.prepare();
            const auto high = r.run (sine (sr, 7100.0, 0.15f, (int) (3.0 * sr)));
            // 7100 x 5 = 35500 -> 12500 et 7100 x 7 = 49700 -> 1700 sans suréchantillonnage
            for (double hz : { 12500.0, 1700.0 })
                alias = juce::jmax (alias, db (toneLevel (high, sr, hz, at, n)) - db (toneLevel (high, sr, 7100.0, at, n)));
        }
        t.check (third[2] > third[0] + 3.0f && alias < -50.0f, "grains (harmonique 2 / 3, dB) :" + text + " ; repliement " + num (alias) + " dB");
    }

    // 7. Air : +4 dB à 3 kHz et +6 dB tout en haut à 100 %, rien dans les graves
    {
        auto change = [] (double hz)
        {
            Rig r;
            r.modules (0.0f);
            r.set ("air", 1.0f);
            r.prepare();
            return db (toneLevel (r.run (sine (sr, hz, 0.01f, (int) sr)), sr, hz, 24000, 24000)) + 40.0f;
        };
        const float low = change (150.0), mid = change (3000.0), high = change (18000.0);
        t.check (std::abs (low) < 0.2f && mid > 3.7f && mid < 5.2f && high > 4.5f && high < 7.0f, "Air a 100 % : 150 Hz " + num (low) + ", 3 kHz +" + num (mid) + ", 18 kHz +" + num (high) + " dB");
    }

    // 8. Calibrer : la même voix 12 dB plus basse donne les mêmes réductions, et le volume de sortie ne change pas
    {
        const int len = (int) (22.0 * sr);
        juce::String text;
        bool ok = true;
        for (int preset = 1; preset < (int) presets.size(); ++preset)
        {
            float level[2] = {}, ess[2] = {}, gain[2] = {}, trims[2] = {};
            for (int k = 0; k < 2; ++k)
            {
                const auto in = makeVoice (sr, len, k == 0 ? 0.35f : 0.35f * 0.251189f);
                Rig r;
                r.p.loadFactoryPreset (preset);
                r.prepare();
                r.p.startCalibration();
                int doneAt = 0, blocks = 0;
                const auto o = r.run (in, {}, [&] (int pos)
                {
                    if (r.p.applyCalibrationIfReady())
                        doneAt = pos;
                    if (pos > (int) (18.0 * sr))
                    {
                        ++blocks;
                        level[k] += r.p.levelShown.load();
                        ess[k] += r.p.essShown.load();
                    }
                });
                level[k] /= (float) blocks;
                ess[k] /= (float) blocks;
                trims[k] = r.get ("calib");
                gain[k] = loudness (o, sr, (int) (18.0 * sr), (int) (3.0 * sr)) - loudness (in, sr, (int) (18.0 * sr), (int) (3.0 * sr));
                ok = ok && doneAt > (int) (9.9 * sr) && doneAt < (int) (17.0 * sr);
            }
            ok = ok && std::abs (level[0] - level[1]) < 1.0f && std::abs (ess[0] - ess[1]) < 1.0f && std::abs (gain[0] - gain[1]) < 1.0f && std::abs (trims[1] - trims[0] - 12.0f) < 0.2f;
            text << " " << presets[(size_t) preset].name << " Level " << num (level[0], 2) << "/" << num (level[1], 2) << " De-ess " << num (ess[0], 2) << "/" << num (ess[1], 2) << " ;";
        }
        t.check (ok, "Calibrer, voix normale puis 12 dB plus basse (dB) :" + text);

        // Calibrer seul ne change pas le volume (modules à zéro), et sans son l'écoute attend
        Rig r;
        r.modules (0.0f);
        r.set ("calib", 17.0f);
        r.prepare();
        const auto o = r.run (voice);
        Rig s;
        s.prepare();
        s.p.startCalibration();
        s.run (silence (len));
        t.check (maxDiff (voice, o, r.p.getLatencySamples()) < 1.0e-6f && s.p.calibrator.isListening() && s.get ("calib") == 0.0f, "Calibrage seul : volume inchange ; sans voix, l'ecoute attend");
    }

    // 9. Différence muette quand les cinq boutons sont à 0, et égale à (traité - origine) sinon
    {
        auto render = [&] (bool diff, float v)
        {
            Rig r;
            r.modules (v);
            r.set ("diff", diff ? 1.0f : 0.0f);
            r.prepare();
            return r.run (voice);
        };
        const auto none = render (true, 0.0f), diff = render (true, 0.5f), wet = render (false, 0.5f);
        Rig l;
        l.prepare();
        const int lat = l.p.getLatencySamples();
        float d1 = 0.0f, d2 = 0.0f;
        for (int i = lat; i < four; ++i)
        {
            const float w = wet.getSample (0, i) - voice.getSample (0, i - lat), d = diff.getSample (0, i);
            d1 = juce::jmax (d1, std::abs (w - d));
            d2 = juce::jmax (d2, std::abs (w + d));
        }
        const float silent = none.getMagnitude (0, four);
        t.check (silent == 0.0f && juce::jmin (d1, d2) < 1.0e-5f && rms (diff, 0, four) > 0.001f, "Difference : muette a zero (" + num (silent, 9) + "), et bien ce que Larynx change (" + num (juce::jmin (d1, d2), 7) + ")");
    }

    // 10. Bypass à volume égal
    {
        const auto in = makeVoice (sr, (int) (24.0 * sr));
        juce::String text;
        bool ok = true;
        for (int preset = 1; preset < (int) presets.size(); ++preset)
        {
            Rig r;
            r.p.loadFactoryPreset (preset);
            r.set ("output", 5.0f);
            r.prepare();
            const auto o = r.run (in, [&r] (int pos) { if (pos >= (int) (12.0 * sr) && pos < (int) (12.0 * sr) + block) r.set ("bypass", 1.0f); });
            const float before = loudness (o, sr, (int) (6.0 * sr), (int) (6.0 * sr)), after = loudness (o, sr, (int) (15.0 * sr), (int) (6.0 * sr));
            ok = ok && std::abs (before - after) < 1.0f;
            text << " " << num (before) << "/" << num (after);
        }
        t.check (ok, "bypass a volume egal, 4 presets (LUFS traite / bypass) :" + text);
    }

    // 11. Aucun clic : chaque réglage saute d'un bout à l'autre pendant une voyelle tenue, presets compris
    {
        const int len = (int) (1.5 * sr);
        const auto in = sum (sine (sr, 160.0, 0.2f, len), sine (sr, 640.0, 0.05f, len));
        juce::String worstName;
        float worst = 0.0f;
        auto trial = [&] (const juce::String& name, std::function<void (Rig&, int)> change)
        {
            Rig r;
            r.prepare();
            // référence : la cassure la plus forte à chaque position, tenue
            float ref = roughness (in, 4800, len);
            for (int k = 0; k < 3; ++k)
            {
                change (r, k);
                r.prepare();
                ref = juce::jmax (ref, roughness (r.run (in), (int) (0.5 * sr), len));
            }
            r.prepare();
            int k = 0;
            const auto o = r.run (in, [&] (int pos) { if (pos > (int) (0.4 * sr) && (pos / block) % 24 == 0) change (r, k++); });
            const float x = roughness (o, (int) (0.4 * sr), len) / ref;
            if (x > 1.5f)
                std::cout << "  " << name << " : cassure x" << num (x, 2) << "\n";
            if (x > worst)
            {
                worst = x;
                worstName = name;
            }
        };
        Rig probe;
        for (auto* prm : probe.p.getParameters())
            if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (prm))
            {
                const auto id = q->getParameterID();
                trial (id, [id] (Rig& r, int k) { r.p.apvts.getParameter (id)->setValueNotifyingHost (k % 2 ? 0.0f : 1.0f); });
            }
        trial ("grains a fond", [] (Rig& r, int k) { r.set ("dirt", 0.8f); r.set ("grain", (float) (k % 3)); });
        trial ("presets", [] (Rig& r, int k) { r.p.loadFactoryPreset (k % 2 ? 3 : 4); });
        t.check (worst < 3.0f, "aucun clic sur " + juce::String (probe.p.getParameters().size()) + " reglages et les presets : pire cassure x" + num (worst, 2) + " (" + worstName + ") ; un clic depasse x10");
    }

    // 12. Session : tous les réglages reviennent
    {
        Rig a, b;
        juce::Random rnd (5);
        for (auto* prm : a.p.getParameters())
            prm->setValueNotifyingHost (rnd.nextFloat());
        a.p.presetIndex.store (3);
        juce::MemoryBlock mb;
        a.p.getStateInformation (mb);
        b.p.setStateInformation (mb.getData(), (int) mb.getSize());
        float worst = 0.0f;
        for (int i = 0; i < a.p.getParameters().size(); ++i)
        {
            auto* qa = dynamic_cast<juce::RangedAudioParameter*> (a.p.getParameters()[i]);
            auto* qb = dynamic_cast<juce::RangedAudioParameter*> (b.p.getParameters()[i]);
            worst = juce::jmax (worst, std::abs (qa->convertFrom0to1 (qa->getValue()) - qb->convertFrom0to1 (qb->getValue())));
        }
        t.check (worst < 1.0e-4f && b.p.presetIndex.load() == 3, "projet rouvert : " + juce::String (a.p.getParameters().size()) + " reglages et le preset retrouves (ecart " + num (worst, 6) + ")");
    }

    // 13. Mix 0 % = voix d'origine ; mono = stéréo ; 96 kHz et entrée cassée
    {
        Rig dry;
        dry.p.loadFactoryPreset (3);
        dry.set ("mix", 0.0f);
        dry.prepare();
        const float d0 = maxDiff (voice, dry.run (voice), dry.p.getLatencySamples());
        Rig m (sr, 1), s, hi (96000.0), bad;
        for (auto* r : { &m, &s, &hi, &bad })
        {
            r->p.loadFactoryPreset (3);
            r->prepare();
        }
        Buffer mono (1, four);
        mono.copyFrom (0, 0, voice, 0, 0, four);
        const auto om = m.run (mono), os = s.run (voice);
        float d = 0.0f;
        for (int i = 0; i < four; ++i)
            d = juce::jmax (d, std::abs (om.getSample (0, i) - os.getSample (0, i)));
        t.check (d0 < 1.0e-6f && d < 1.0e-6f && allFinite (hi.run (voice)), "mix 0 = voix d'origine (ecart " + num (d0, 8) + "), mono = stereo (" + num (d, 8) + "), 96 kHz stable");
        auto in = voice;
        for (int i = 10000; i < 10100; ++i)
            in.setSample (0, i, std::numeric_limits<float>::quiet_NaN());
        const auto o = bad.run (in);
        t.check (allFinite (o) && rms (o, 48000, 40000) > 0.01f, "entree NaN : sortie propre, le son revient");
    }

    // 14. A/B du bandeau, rappel visible à l'ouverture, clic = réglages conseillés
    {
        Rig r;
        r.set ("dirt", 0.33f);
        r.prepare();
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.p.createEditor());
        pump (100);
        auto click = [&] (const char* text) { if (auto* b = findButton (*ed, text)) b->triggerClick(); pump (120); };
        click ("B");
        r.set ("dirt", 0.77f);
        pump (100);
        click ("A");
        const float a = r.get ("dirt");
        click ("B");
        const float b = r.get ("dirt");
        t.check (std::abs (a - 0.33f) < 0.01f && std::abs (b - 0.77f) < 0.01f, "A/B : A = " + num (a, 2) + ", B = " + num (b, 2));

        ReminderBar* bar = nullptr;
        AdvicePanel* advice = nullptr;
        std::function<void (juce::Component&)> search = [&] (juce::Component& c)
        {
            for (auto* child : c.getChildren())
            {
                if (auto* x = dynamic_cast<ReminderBar*> (child)) bar = x;
                if (auto* x = dynamic_cast<AdvicePanel*> (child)) advice = x;
                search (*child);
            }
        };
        search (*ed);
        const bool before = bar != nullptr && advice != nullptr && bar->isVisible() && ! bar->getBounds().isEmpty() && ! advice->isVisible();
        if (bar != nullptr && bar->onClick)
            bar->onClick();
        const bool opened = advice != nullptr && advice->isVisible();
        if (uiFile.isNotEmpty())
        {
            const auto f = cwd.getChildFile (uiFile);
            saveSnapshot (*ed, f.getSiblingFile (f.getFileNameWithoutExtension() + "-conseils.png"));
        }
        if (bar != nullptr && bar->onClick)
            bar->onClick();
        t.check (before && opened && ! advice->isVisible(), "rappel 2-4 kHz visible a l'ouverture ; un clic affiche les reglages conseilles, un autre les ferme");
    }

    // 15. V2, THROW : la voix tenue pendant le bouton revient à chaque temps, un peu plus bas, puis tout s'éteint
    {
        const int len = (int) (20.0 * sr), burst = (int) (0.12 * sr);
        auto in = silence (len);
        const auto vowel = makeVowel (sr, 0.2f, burst);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < burst; ++i)
                in.setSample (c, 9600 + i, vowel.getSample (c, i) * (float) std::sin (juce::MathConstants<double>::pi * i / burst));
        juce::String text;
        bool ok = true;
        struct Case { float time; double beats, bpm; int grain; };
        for (const auto c : { Case { 0, 0.5, 120, 0 }, Case { 1, 1.0, 174, 1 }, Case { 2, 1.5, 140, 2 } })
        {
            Rig r;
            r.modules (0.0f);
            r.ph.bpm = c.bpm;
            r.set ("throwtime", c.time);
            r.set ("grain", (float) c.grain);
            r.prepare();
            const auto o = r.run (in, [&] (int pos) { r.set ("throw", pos >= 4800 && pos < 9600 + burst + 960 ? 1.0f : 0.0f); });
            const double beat = c.beats * 60.0 / c.bpm * sr;
            const int start = 9600 + r.p.getLatencySamples();
            const float dry = rms (o, start, burst);
            text << " [" << num (c.bpm, 0) << " BPM";
            float previous = 0.0f;
            for (int k = 1; k <= 4; ++k)
            {
                const int at = start + (int) std::lround (k * beat);
                const float level = db (rms (o, at, burst)), gap = db (rms (o, at - 2400, 1900));
                ok = ok && gap < level - 20.0f;
                if (k == 1)
                    ok = ok && level - db (dry) > -13.0f && level - db (dry) < -2.0f;
                else
                    ok = ok && level - previous < -5.5f && level - previous > -11.0f; // 45 % = -6,9 dB, plus le filtre
                previous = level;
                text << " " << num (level - db (dry));
            }
            // Calage exact : décalage qui superpose le mieux les échos 1 et 2 (les filtres de la boucle le bougent de quelques échantillons)
            int offset = 0;
            double best = 0.0;
            for (int lag = -100; lag <= 100; ++lag)
            {
                double dot = 0.0;
                for (int i = 0; i < burst; ++i)
                    dot += (double) o.getSample (0, start + (int) std::lround (beat) + i) * o.getSample (0, start + (int) std::lround (2.0 * beat) + lag + i);
                if (dot > best)
                {
                    best = dot;
                    offset = lag;
                }
            }
            ok = ok && std::abs (offset) <= 48; // 1 ms
            text << " dB, calage " << offset << " ech.";
            const float end = o.getMagnitude (len - (int) sr, (int) sr);
            ok = ok && end == 0.0f;
            text << ", fin " << num (end, 6) << "]";
        }
        t.check (ok, "V2 THROW, echos 1 a 4 par rapport a la voix :" + text);
    }

    // 16. V2, THROW : appuyer, relâcher, changer de tempo, de temps et de grain pendant les répétitions ne claque pas
    {
        const int len = (int) (6.0 * sr);
        const auto in = sine (sr, 700.0, 0.2f, len);
        auto throwOnly = [&] (std::function<void (Rig&, int)> change, bool held)
        {
            Rig r;
            r.modules (0.0f);
            r.set ("throw", held ? 1.0f : 0.0f);
            r.prepare();
            auto o = r.run (in, [&] (int pos) { if (change) change (r, pos / block); });
            const int lat = r.p.getLatencySamples();
            for (int c = 0; c < 2; ++c)
                for (int i = lat; i < len; ++i)
                    o.addSample (c, i, -in.getSample (c, i - lat));
            return o;
        };
        const auto steady = throwOnly ({}, true);
        const float ref = roughness (steady, (int) (3.0 * sr), len);
        const float press = roughness (throwOnly ([] (Rig& r, int k) { r.set ("throw", (k / 90) % 2 == 1 ? 1.0f : 0.0f); }, false), 4800, len) / ref;
        const float tempo = roughness (throwOnly ([] (Rig& r, int k) { r.ph.bpm = 120.0 + 20.0 * ((k / 100) % 3); }, true), 4800, len) / ref;
        const float time = roughness (throwOnly ([] (Rig& r, int k) { r.set ("throwtime", (float) ((k / 100) % 3)); }, true), 4800, len) / ref;
        const float grain = roughness (throwOnly ([] (Rig& r, int k) { r.set ("grain", (float) ((k / 100) % 2)); }, true), 4800, len) / ref;
        const float knobs = roughness (throwOnly ([] (Rig& r, int k) { r.set ("throwfb", (k / 50) % 2 ? 0.45f : 0.0f); r.set ("throwlevel", (k / 70) % 2 ? -6.0f : -24.0f); }, true), 4800, len) / ref;
        const float worst = juce::jmax (press, juce::jmax (tempo, time), juce::jmax (grain, knobs));
        t.check (worst < 3.0f, "V2 THROW sans clic : appui x" + num (press, 2) + ", tempo x" + num (tempo, 2) + ", temps x" + num (time, 2) + ", grain x" + num (grain, 2) + ", reglages x" + num (knobs, 2) + " ; un clic depasse x10");

        // Répétitions au maximum, bouton tenu : ça ne s'emballe pas. Et sans THROW, régler ses boutons ne change rien
        Rig r;
        r.p.loadFactoryPreset (3);
        r.set ("throwfb", 0.9f);
        r.set ("throwlevel", 0.0f);
        r.set ("throw", 1.0f);
        r.prepare();
        const auto loud = r.run (makeVoice (sr, (int) (20.0 * sr)));
        Rig a, b;
        b.set ("throwfb", 0.9f);
        b.set ("throwlevel", 6.0f);
        b.set ("throwtime", 2.0f);
        a.prepare();
        b.prepare();
        const float d = maxDiff (a.run (voice), b.run (voice));
        t.check (allFinite (loud) && loud.getMagnitude (0, loud.getNumSamples()) < 2.0f && d == 0.0f,
                 "V2 THROW : repetitions a 90 %, crete " + num (db (loud.getMagnitude (0, loud.getNumSamples()))) + " dBFS ; bouton relache, ses reglages ne changent rien (ecart " + num (d, 9) + ")");
    }

    // 17. V2, voyant : gris, orange quand Étau arrive, vert quand il baisse, orange après 10 s de voix sans baisse, gris quand il part
    {
        using Light = larynx::ClearanceLight;
        Light light;
        juce::String text;
        bool ok = true;
        auto expect = [&] (Light::State got, Light::State want, const char* when)
        {
            ok = ok && got == want;
            text << " " << when << " " << lightName (got) << " ;";
        };
        // Un autre Étau tourne peut-être sur cette machine : on part de l'état réel
        ok = ok && ravie::etaulink::current().available && ravie::etaulink::current().publishers == 0;
        expect (light.update (ravie::etaulink::current(), true), Light::noEtau, "sans Etau");
        {
            ravie::etaulink::Publisher etau, other;
            etau.publish (0.0f);
            other.publish (0.5f);
            ok = ok && ravie::etaulink::current().publishers == 2;
            for (int k = 0; k < 20; ++k)
                light.update (ravie::etaulink::current(), true);
            expect (light.get(), Light::notCleared, "Etau pose");
            etau.publish (1.6f);
            light.update (ravie::etaulink::current(), false);
            expect (light.get(), Light::notCleared, "baisse sans voix");
            light.update (ravie::etaulink::current(), true);
            expect (light.get(), Light::cleared, "baisse de 1.6 dB sur la voix");
            etau.publish (0.0f);
            for (int k = 0; k < 500; ++k)
                light.update (ravie::etaulink::current(), false);
            expect (light.get(), Light::cleared, "longue pause de la voix");
            for (int k = 0; k < 95; ++k)
                light.update (ravie::etaulink::current(), true);
            expect (light.get(), Light::cleared, "9.5 s de voix");
            for (int k = 0; k < 10; ++k)
                light.update (ravie::etaulink::current(), true);
            expect (light.get(), Light::notCleared, "10.5 s de voix");
        }
        expect (light.update (ravie::etaulink::current(), true), Light::noEtau, "Etau retire");
        expect (light.update ({}, true), Light::unavailable, "memoire partagee refusee :");
        // Plus d'Étau que de places : les suivants attendent, et prennent la première place rendue
        {
            std::vector<std::unique_ptr<ravie::etaulink::Publisher>> many;
            for (int k = 0; k < ravie::etaulink::maxPublishers + 3; ++k)
            {
                many.push_back (std::make_unique<ravie::etaulink::Publisher>());
                many.back()->publish (0.0f);
            }
            ok = ok && ravie::etaulink::current().publishers == ravie::etaulink::maxPublishers;
            many.erase (many.begin());
            many.back()->publish (3.0f);
            ok = ok && std::abs (ravie::etaulink::current().cutDb - 3.0f) < 0.01f;
        }
        ok = ok && ravie::etaulink::current().publishers == 0;
        t.check (ok, "V2 voyant :" + text);
    }

    std::cout << (t.failures == 0 ? juce::String ("Tous les tests passent") : juce::String (t.failures) + " ECHECS") << "\n";
    return t.failures;
}
