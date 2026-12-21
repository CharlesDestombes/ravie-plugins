// EtauRender --live <secondes> : tourne en temps réel sans rien baisser, puis avec PLACE A LA VOIX à mi-chemin (voir LarynxRender --watch)
// EtauRender <sortie.wav> [--ui capture.png] [--demo demo.wav] [--dump dossier] [--compare dossier]
// Un morceau de synthèse passé dans ETAU avec chacun de ses presets, puis les tests de la fiche qui n'ont pas
// besoin d'Ableton. --dump enregistre des rendus bruts et leurs états ; --compare recharge ces états et vérifie
// que la sortie est identique au bit près (V2 avec ses fonctions éteintes = V1).

#include "PluginProcessor.h"
#include "TestSignals.h"

#include <map>

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;
using Etau = EtauAudioProcessor;

struct Rig
{
    Etau p;
    FakePlayHead ph;
    double fs = sr;
    juce::int64 position = 0;

    explicit Rig (double rate = sr, bool sidechain = true, int channels = 2) : fs (rate)
    {
        const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (set);
        l.inputBuses.add (sidechain ? set : juce::AudioChannelSet::disabled());
        l.outputBuses.add (set);
        jassert (p.checkBusesLayoutSupported (l));
        p.setBusesLayout (l);
        p.setRateAndBufferSizeDetails (fs, block);
        p.setPlayHead (&ph);
        ph.bpm = 120.0;
    }

    void set (const juce::String& id, float v) { setParam (p.apvts, id, v); }
    void setAll (const char* name, float v)
    {
        for (int b = 0; b < 3; ++b)
            set (Etau::bandParam (b, name), v);
    }
    float get (const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
    void prepare() { p.prepareToPlay (fs, block); }

    /** Passe in (et sc sur le sidechain). onBlock(pos) est appelé avant chaque bloc. */
    Buffer run (const Buffer& in, const Buffer* sc = nullptr, std::function<void (int)> onBlock = {}, std::function<void (int)> after = {})
    {
        const int main = p.getMainBusNumInputChannels();
        Buffer out (main, in.getNumSamples()), buf (juce::jmax (main, p.getTotalNumInputChannels()), block);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < in.getNumSamples(); pos += block)
        {
            const int n = juce::jmin (block, in.getNumSamples() - pos);
            if (onBlock)
                onBlock (pos);
            buf.setSize (buf.getNumChannels(), n, false, false, true);
            buf.clear();
            for (int c = 0; c < main; ++c)
                buf.copyFrom (c, 0, in, c, pos, n);
            if (sc != nullptr)
                for (int c = main; c < buf.getNumChannels(); ++c)
                    buf.copyFrom (c, 0, *sc, juce::jmin (c - main, sc->getNumChannels() - 1), pos, n);
            p.processBlock (buf, midi);
            for (int c = 0; c < main; ++c)
                out.copyFrom (c, pos, buf, c, 0, n);
            ph.ppq += n / fs * ph.bpm / 60.0;
            if (after)
                after (pos);
        }
        return out;
    }
};

juce::String num (double v, int d = 1) { return d == 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, d); }

/** Rendus dont la sortie doit rester la même au bit près d'une version à l'autre. */
std::map<juce::String, std::function<void (Rig&)>> scenarios()
{
    std::map<juce::String, std::function<void (Rig&)>> list;
    for (int i = 0; i < (int) Etau::factoryPresets().size(); ++i)
        list["preset" + juce::String (i)] = [i] (Rig& r) { r.p.loadFactoryPreset (i); };
    for (int seed = 1; seed <= 12; ++seed)
        list["hasard" + juce::String (seed)] = [seed] (Rig& r)
        {
            juce::Random rnd (seed);
            for (auto* prm : r.p.getParameters())
                if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (prm))
                {
                    const auto id = q->getParameterID();
                    if (id.endsWith ("trig"))
                        q->setValueNotifyingHost (q->convertTo0to1 ((float) rnd.nextInt (2))); // V1 : BANDE ou SIDECHAIN
                    else if (id != "bypass" && id != "diff" && ! id.endsWith ("solo"))
                        q->setValueNotifyingHost (rnd.nextFloat());
                }
        };
    return list;
}

Buffer renderScenario (Rig& r)
{
    r.prepare();
    const int len = (int) (4.0 * sr);
    const auto in = makeInstrumental (sr, 120.0, len), sc = sum (makeVoice (sr, len), makeKicks (sr, 120.0, len, 0.5f));
    return r.run (in, &sc);
}

int live (double seconds)
{
    Rig r;
    r.setAll ("max", 0.0f);
    r.prepare();
    const auto music = makeInstrumental (sr, 128.0, 4800), voice = makeVoice (sr, 4800);
    const int steps = (int) (seconds * 10.0);
    for (int k = 0; k < steps; ++k)
    {
        if (k == steps / 2)
            r.p.loadFactoryPreset (1);
        r.run (music, &voice);
        pump (100);
    }
    return 0;
}

int dumpOrCompare (const juce::File& dir, bool compare)
{
    int bad = 0;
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
        const auto out = renderScenario (r);
        juce::MemoryBlock audio;
        for (int c = 0; c < 2; ++c)
            audio.append (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
        if (compare)
        {
            juce::MemoryBlock ref;
            audioFile.loadFileAsData (ref);
            const bool same = ref == audio;
            bad += same ? 0 : 1;
            float gap = 0.0f;
            if (ref.getSize() == audio.getSize())
                for (size_t i = 0; i < audio.getSize() / sizeof (float); ++i)
                    gap = juce::jmax (gap, std::abs (static_cast<const float*> (ref.getData())[i] - static_cast<const float*> (audio.getData())[i]));
            std::cout << name << " : " << (same ? juce::String ("identique au bit pres  OK") : "DIFFERENT, ecart " + juce::String (gap, 9) + "  ECHEC") << "\n";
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
        if (s == "--live") return live (juce::String (argv[a + 1]).getDoubleValue());
        if (s == "--dump") return dumpOrCompare (cwd.getChildFile (argv[a + 1]), false);
        if (s == "--compare") return dumpOrCompare (cwd.getChildFile (argv[a + 1]), true);
    }

    // --- Rendu : chaque preset sur 2 mesures, voix ou kick en sidechain ---
    constexpr double bpm = 128.0;
    const int twoBars = (int) (480.0 / bpm * sr);
    const auto music = makeInstrumental (sr, bpm, twoBars), voice = makeVoice (sr, twoBars, 0.35f, 1.4, 0.5), kicks = makeKicks (sr, bpm, twoBars, 0.6f);
    const auto& presets = Etau::factoryPresets();
    Buffer out (2, twoBars * (int) presets.size());
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        Rig r;
        r.ph.bpm = bpm;
        r.p.loadFactoryPreset (i);
        r.prepare();
        const auto o = r.run (music, i == 2 ? &kicks : &voice);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, i * twoBars, o, c, 0, twoBars);
        std::cout << presets[(size_t) i].name << " : crete " << num (db (o.getMagnitude (0, twoBars))) << " dBFS\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);

    if (demoFile.isNotEmpty())
    {
        // Avant / après, voix et kick remis dans le mix : 4 mesures sans ETAU, 4 mesures avec
        const int len = 2 * twoBars;
        const auto m = makeInstrumental (sr, bpm, len), v = makeVoice (sr, len, 0.35f, 2.2, 0.8), k = makeKicks (sr, bpm, len, 0.6f);
        Buffer demo (2, len * 4);
        demo.clear();
        for (int part = 0; part < 4; ++part)
        {
            const bool withVoice = part < 2;
            Rig r;
            r.ph.bpm = bpm;
            r.p.loadFactoryPreset (part == 1 ? 1 : (part == 3 ? 2 : 0));
            if (part % 2 == 0)
                r.setAll ("bypass", 1.0f);
            r.prepare();
            const auto o = sum (r.run (m, withVoice ? &v : &k), withVoice ? v : k);
            for (int c = 0; c < 2; ++c)
                demo.copyFrom (c, part * len, o, c, 0, len);
        }
        writeWav (cwd.getChildFile (demoFile), demo, sr);
    }

    if (uiFile.isNotEmpty())
    {
        Rig r;
        r.p.loadFactoryPreset (1);
        r.set ("lobypass", 0.0f);
        r.set ("lothresh", -24.0f);
        r.prepare();
        const auto m = makeInstrumental (sr, bpm, (int) (1.2 * sr)), v = makeVoice (sr, (int) (1.2 * sr));
        r.run (m, &v);
        captureEditor (r.p, cwd.getChildFile (uiFile));
        Rig v2; // les fonctions de la V2
        v2.set ("lotrig", (float) Etau::trigPump);
        v2.set ("midtrig", (float) Etau::trigSideLeft);
        v2.set ("follow", 1.0f);
        v2.prepare();
        v2.ph.playing = true;
        v2.run (m, &v);
        captureEditor (v2.p, cwd.getChildFile (uiFile).getSiblingFile (juce::File::createFileWithoutCheckingPath (uiFile).getFileNameWithoutExtension() + "-v2.png"));
        Rig waiting; // rien en sidechain
        waiting.p.loadFactoryPreset (1);
        waiting.prepare();
        waiting.run (makeInstrumental (sr, bpm, (int) (3.0 * sr)));
        captureEditor (waiting.p, cwd.getChildFile (uiFile).getSiblingFile (juce::File (uiFile).getFileNameWithoutExtension() + "-sans-sidechain.png"));
    }

    Tests t;
    t.check (allFinite (out), "rendu : pas de NaN");

    // 1. Sans compression, volume plat à 0,1 dB près sur tout le spectre
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        float worst = 0.0f;
        for (double hz = 20.0; hz <= 20000.0; hz *= 1.5848932)
        {
            Rig r (fs);
            r.setAll ("ratio", 1.0f);
            r.prepare();
            const auto o = r.run (sine (fs, hz, 0.5f, (int) (0.5 * fs)));
            worst = juce::jmax (worst, std::abs (db (toneLevel (o, fs, hz, (int) (0.25 * fs), (int) (0.25 * fs))) - db (0.5f)));
        }
        t.check (worst < 0.1f, "sans compression, volume plat a " + juce::String (fs, 0) + " Hz : ecart max " + num (worst, 3) + " dB");
    }

    // 2. « Place à la voix » : seuls les 2-4 kHz baissent, et seulement pendant les phrases
    {
        Rig r;
        r.p.loadFactoryPreset (1);
        r.prepare();
        const double tones[] = { 100.0, 500.0, 1000.0, 2828.0, 8000.0, 12000.0 };
        auto in = silence ((int) (6.0 * sr));
        for (double hz : tones)
            in = sum (in, sine (sr, hz, 0.1f, in.getNumSamples()));
        const auto v = makeVoice (sr, in.getNumSamples(), 0.35f, 2.0, 2.0); // phrases 0-2 s et 4-6 s
        const auto o = r.run (in, &v);
        juce::String text;
        bool ok = true;
        for (double hz : tones)
        {
            const float during = db (toneLevel (o, sr, hz, (int) (4.5 * sr), (int) sr)) + 20.0f, pause = db (toneLevel (o, sr, hz, (int) (2.8 * sr), (int) sr)) + 20.0f;
            text << " " << juce::String (hz, 0) << " Hz " << num (during, 2) << "/" << num (pause, 2);
            ok = ok && std::abs (pause) < 0.05f && (hz == 2828.0 ? during < -1.4f && during > -3.0f : std::abs (during) < 0.25f);
        }
        t.check (ok, "Place a la voix (dB pendant la phrase / pendant la pause) :" + text);
    }

    // 3. Une bande en sidechain et une bande sur son propre signal en même temps
    {
        Rig r;
        r.set ("lothresh", -30.0f);
        r.set ("lomax", 6.0f);
        r.set ("midtrig", 1.0f);
        r.set ("midthresh", -30.0f);
        r.set ("midratio", 10.0f);
        r.set ("midmax", 4.0f);
        r.set ("hibypass", 1.0f);
        r.prepare();
        const int len = (int) (2.0 * sr);
        const auto in = sum (sine (sr, 60.0, 0.5f, len), sine (sr, 900.0, 0.02f, len)); // le medium est trop faible pour se déclencher seul
        auto sc = silence (len);
        for (int i = len / 2; i < len; ++i)
            for (int c = 0; c < 2; ++c)
                sc.setSample (c, i, 0.5f * (float) std::sin (tau * 300.0 * i / sr));
        const auto o = r.run (in, &sc);
        auto change = [&] (double hz, float amp, double at) { return db (toneLevel (o, sr, hz, (int) (at * sr), 24000)) - db (amp); };
        const float low1 = change (60.0, 0.5f, 0.4), low2 = change (60.0, 0.5f, 1.4), mid1 = change (900.0, 0.02f, 0.4), mid2 = change (900.0, 0.02f, 1.4);
        t.check (std::abs (low1 + 6.0f) < 0.3f && std::abs (low2 + 6.0f) < 0.3f && std::abs (mid1) < 0.1f && std::abs (mid2 + 4.0f) < 0.3f,
                 "graves sur eux-memes " + num (low1) + " / " + num (low2) + " dB, mediums sans puis avec sidechain " + num (mid1) + " / " + num (mid2) + " dB");
    }

    // 4. La baisse ne dépasse jamais la Réduction max (mesurée sur le son, seuils au plus bas, entrée à +6 dB)
    {
        float worst = -100.0f;
        for (float limit : { 0.0f, 3.0f, 12.0f, 24.0f })
        {
            Rig r;
            r.setAll ("thresh", -60.0f);
            r.setAll ("ratio", 20.0f);
            r.setAll ("max", limit);
            r.setAll ("attack", 0.1f);
            r.set ("midtrig", 1.0f);
            r.prepare();
            const auto in = sine (sr, 1000.0, 2.0f, (int) sr);
            const auto o = r.run (in, &in, {}, [&] (int) { for (auto& x : r.p.reductionShown) worst = juce::jmax (worst, x.load() - limit); });
            worst = juce::jmax (worst, -(db (rms (o, 24000, 24000)) - db (rms (in, 24000, 24000))) - limit);
        }
        t.check (worst < 0.01f, "reduction max jamais depassee : au pire " + num (worst, 4) + " dB au-dessus");
    }

    // 5. Seuil auto : après 10 s d'écoute, les passages forts atteignent la Réduction max à 1 dB près
    {
        const int len = (int) (13.0 * sr);
        struct Case { const char* name; int preset; Buffer in, sc; };
        std::vector<Case> cases;
        cases.push_back ({ "voix en sidechain", 1, makeInstrumental (sr, 128.0, len), makeVoice (sr, len) });
        cases.push_back ({ "voix faible en sidechain", 1, makeInstrumental (sr, 128.0, len), makeVoice (sr, len, 0.03f) });
        cases.push_back ({ "kick en sidechain", 2, makeInstrumental (sr, 128.0, len), makeKicks (sr, 128.0, len, 0.6f) });
        cases.push_back ({ "303 sur elle-meme", 3, makeInstrumental (sr, 128.0, len), silence (len) });
        cases.push_back ({ "bus entier", 4, sum (makeInstrumental (sr, 128.0, len), makeKicks (sr, 128.0, len, 0.6f)), silence (len) });
        for (auto& c : cases)
        {
            Rig r;
            r.p.loadFactoryPreset (c.preset);
            r.setAll ("thresh", -1.0f);
            r.prepare();
            r.p.startAutoThreshold();
            int doneAt = 0;
            r.run (c.in, &c.sc, {}, [&] (int pos) { if (r.p.applyAutoThresholdIfReady()) doneAt = pos; });
            // relecture avec le seuil trouvé : part du temps passée à moins de 0,5 dB de la Réduction max
            r.prepare();
            std::array<int, 3> close {};
            int total = 0;
            r.run (c.in, &c.sc, {}, [&] (int pos)
            {
                if (pos < (int) sr)
                    return;
                ++total;
                for (int b = 0; b < 3; ++b)
                    close[(size_t) b] += r.p.reductionShown[(size_t) b].load() > r.get (Etau::bandParam (b, "max")) - 0.5f ? 1 : 0;
            });
            bool ok = doneAt > (int) (9.9 * sr) && doneAt < (int) (12.9 * sr);
            juce::String text;
            for (int b = 0; b < 3; ++b)
                if (r.get (Etau::bandParam (b, "bypass")) < 0.5f)
                {
                    const float part = (float) close[(size_t) b] / (float) total, thr = r.get (Etau::bandParam (b, "thresh"));
                    ok = ok && part > 0.03f && part < 0.7f && thr < -1.5f;
                    text << " " << Etau::bandParam (b, "") << " seuil " << num (thr) << " dB, au maximum " << num (part * 100.0f, 0) << " % du temps ;";
                }
                else
                    ok = ok && std::abs (r.get (Etau::bandParam (b, "thresh")) + 1.0f) < 0.01f; // bande coupée : seuil intact
            t.check (ok, "seuil auto, " + juce::String (c.name) + " (fini a " + num (doneAt / sr) + " s) :" + text);
        }
        // Sans son, l'écoute attend au lieu de mettre un seuil n'importe où
        Rig r;
        r.prepare();
        r.p.startAutoThreshold();
        r.run (silence (len));
        t.check (r.p.autoThreshold.isListening() && ! r.p.applyAutoThresholdIfReady() && std::abs (r.get ("lothresh") + 20.0f) < 0.01f, "seuil auto sans son : attend, seuils intacts");
    }

    // 6. Retour au tempo : la remontée dure la note choisie, et suit un changement de tempo
    {
        auto recovery = [] (Rig& r, double atBpm)
        {
            r.ph.bpm = atBpm;
            const int on = (int) (0.4 * sr), len = (int) (2.0 * sr);
            const auto in = sine (sr, 1000.0, 0.2f, len);
            auto sc = silence (len);
            for (int i = 0; i < on; ++i)
                for (int c = 0; c < 2; ++c)
                    sc.setSample (c, i, 0.8f * (float) std::sin (tau * 1000.0 * i / sr));
            const auto o = r.run (in, &sc);
            for (int i = on; i < len - 48; i += 48)
                if (db (toneLevel (o, sr, 1000.0, i, 48)) - db (0.2f) > -1.0f) // 90 % de 10 dB remontés
                    return (i - on) * 1000.0 / sr;
            return 1.0e9;
        };
        Rig r;
        r.set ("midtrig", 1.0f);
        r.set ("midthresh", -50.0f);
        r.set ("midratio", 20.0f);
        r.set ("midmax", 10.0f);
        r.set ("midattack", 0.1f);
        r.prepare();
        bool ok = true;
        juce::String text;
        const double beats[] = { 0.125, 0.25, 0.5, 1.0 };
        for (int s = 1; s <= 4; ++s)
            for (double b : { 120.0, 170.0 })
            {
                r.set ("midsync", (float) s);
                const double got = recovery (r, b), want = beats[s - 1] * 60000.0 / b;
                ok = ok && std::abs (got - want) < want * 0.06 + 2.0;
                text << " " << num (got, 0) << "/" << num (want, 0);
            }
        t.check (ok, "retour au tempo 1/32 a 1/4, a 120 puis 170 BPM sans recharger (ms mesurees/attendues) :" + text);
    }

    // 7. Aucun clic : chaque réglage saute d'un bout à l'autre pendant un son tenu, coupures et presets compris
    {
        // Attaque et retour réglés lents : ce qu'on cherche, ce sont les sauts du plugin, pas le travail du compresseur
        const int len = (int) (1.5 * sr);
        const auto in = sum (sine (sr, 110.0, 0.25f, len), sine (sr, 700.0, 0.05f, len));
        const auto sc = sine (sr, 300.0, 0.3f, len);
        juce::String worstName;
        float worst = 0.0f;
        auto trial = [&] (const juce::String& name, std::function<void (Rig&)> base, std::function<void (Rig&, int)> change)
        {
            Rig r;
            r.setAll ("attack", 20.0f);
            base (r);
            r.prepare();
            int k = 0;
            const auto o = r.run (in, &sc, [&] (int pos) { if (pos > (int) (0.4 * sr) && (pos / block) % 24 == 0) change (r, k++); });
            const float ref = juce::jmax (roughness (in, 4800, len), roughness (o, (int) (0.2 * sr), (int) (0.2 * sr)));
            const float x = roughness (o, (int) (0.4 * sr), len) / ref;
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
                if (id == "output" || id.endsWith ("gain") || id.endsWith ("attack")) // le volume monte vraiment : testé à part ci-dessous
                    continue;
                trial (id, [] (Rig&) {}, [id] (Rig& r, int k) { r.p.apvts.getParameter (id)->setValueNotifyingHost (id.endsWith ("trig") ? (k % 2 ? 0.0f : 0.25f) : (k % 2 ? 0.0f : 1.0f)); });
            }
        trial ("gain", [] (Rig&) {}, [] (Rig& r, int k) { r.setAll ("gain", k % 2 ? 0.0f : -12.0f); });
        trial ("sortie", [] (Rig&) {}, [] (Rig& r, int k) { r.set ("output", k % 2 ? 0.0f : -24.0f); });
        trial ("coupures balayees", [] (Rig&) {}, [] (Rig& r, int k) { r.set ("x1", k % 2 ? 40.0f : 3000.0f); r.set ("x2", k % 3 ? 500.0f : 16000.0f); });
        trial ("sidechain G / D", [] (Rig&) {}, [] (Rig& r, int k) { r.setAll ("trig", (float) (k % 2 ? Etau::trigSideLeft : Etau::trigSideRight)); });
        trial ("suiveur 303", [] (Rig&) {}, [] (Rig& r, int k) { r.set ("follow", k % 2 ? 0.0f : 1.0f); });
        trial ("presets", [] (Rig&) {}, [] (Rig& r, int k) { r.p.loadFactoryPreset (k % (int) Etau::factoryPresets().size()); });
        t.check (worst < 3.0f, "aucun clic sur " + juce::String (probe.p.getParameters().size()) + " reglages, coupures et presets : pire cassure x" + num (worst, 2) + " (" + worstName + ") ; un clic depasse x10");
    }

    // 8. Session : tous les réglages reviennent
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
            const float va = qa->convertFrom0to1 (qa->getValue()), vb = qb->convertFrom0to1 (qb->getValue());
            worst = juce::jmax (worst, std::abs (va - vb) / juce::jmax (1.0f, std::abs (va)));
        }
        t.check (worst < 1.0e-4f && b.p.presetIndex.load() == 3, "projet rouvert : " + juce::String (a.p.getParameters().size()) + " reglages et le preset retrouves (ecart " + num (worst, 6) + ")");
    }

    // 9. Coupure 1 toujours au moins une demi-octave sous la Coupure 2
    {
        Rig r;
        r.set ("x1", 3000.0f);
        r.set ("x2", 500.0f);
        r.prepare();
        r.run (silence (4800));
        const float ratio = r.p.crossHighShown.load() / r.p.crossLowShown.load();
        t.check (std::abs (ratio - 1.41421f) < 0.001f, "Coupure 1 a 3 kHz, Coupure 2 a 500 Hz : rapport " + num (ratio, 3) + " (demi-octave = 1.414)");
    }

    // 10. Écoute : un kick filtré à 150 Hz garde son corps, un clic à 5 kHz ne déclenche plus rien
    {
        auto reductionWith = [] (double hz, float high)
        {
            Rig r;
            r.set ("midtrig", 1.0f);
            r.set ("midthresh", -30.0f);
            r.set ("midratio", 10.0f);
            r.set ("schigh", high);
            r.prepare();
            const auto in = sine (sr, 1000.0, 0.1f, (int) sr), sc = sine (sr, hz, 0.3f, (int) sr);
            r.run (in, &sc);
            return r.p.reductionShown[1].load();
        };
        const float body = reductionWith (60.0, 150.0f), clickOpen = reductionWith (5000.0, 20000.0f), clickCut = reductionWith (5000.0, 150.0f);
        t.check (body > 10.0f && clickOpen > 10.0f && clickCut < 0.1f, "Ecoute : 60 Hz " + num (body) + " dB, 5 kHz " + num (clickOpen) + " dB sans filtre et " + num (clickCut) + " dB avec Haut a 150 Hz");
    }

    // 11. « Pas de signal en sidechain »
    {
        Rig r;
        r.p.loadFactoryPreset (1);
        r.prepare();
        const auto m = makeInstrumental (sr, 128.0, (int) (3.0 * sr)), v = makeVoice (sr, m.getNumSamples());
        r.run (m);
        const bool shown = r.p.sidechainSilent.load() && r.p.bandWaitsForSidechain (1);
        r.run (m, &v);
        const bool gone = ! r.p.sidechainSilent.load();
        Rig none (sr, false);
        none.p.loadFactoryPreset (1);
        none.prepare();
        none.run (m);
        t.check (shown && gone && none.p.sidechainSilent.load(), "message Pas de signal en sidechain : affiche sans signal ou sans branchement, disparait avec la voix");
    }

    // 12. Mix 0 % = son d'origine passé par les mêmes filtres ; Différence = ce qui manque, au même niveau
    {
        const auto in = makeInstrumental (sr, 120.0, (int) (2.0 * sr));
        auto render = [&] (float mix, bool diff, float ratio)
        {
            Rig r;
            r.setAll ("thresh", -40.0f);
            r.setAll ("ratio", ratio);
            r.set ("mix", mix);
            r.set ("diff", diff ? 1.0f : 0.0f);
            r.prepare();
            return r.run (in);
        };
        const auto flat = render (1.0f, false, 1.0f), dry = render (0.0f, false, 8.0f), wet = render (1.0f, false, 8.0f), diff = render (1.0f, true, 8.0f), none = render (1.0f, true, 1.0f);
        const float a = maxDiff (flat, dry), b = maxDiff (flat, sum (wet, diff)), c = none.getMagnitude (0, none.getNumSamples()), level = db (rms (diff, 48000, 48000));
        t.check (a < 1.0e-5f && b < 1.0e-5f && c < 1.0e-6f && level > -60.0f,
                 "mix 0 = filtres seuls (ecart " + num (a, 7) + "), son + difference = origine (" + num (b, 7) + "), difference muette sans compression (" + num (c, 7) + ")");
    }

    // 13. Bypass à volume égal
    {
        const auto in = makeInstrumental (sr, 120.0, (int) (10.0 * sr));
        Rig r;
        r.setAll ("thresh", -40.0f);
        r.setAll ("ratio", 8.0f);
        r.set ("output", -5.0f);
        r.prepare();
        const auto o = r.run (in, nullptr, [&r] (int pos) { if (pos >= (int) (6.0 * sr) && pos < (int) (6.0 * sr) + block) r.set ("bypass", 1.0f); });
        const int two = (int) (2.0 * sr); // mêmes 4 mesures de musique avant et après
        const float before = loudness (o, sr, (int) (4.0 * sr), two), after = loudness (o, sr, (int) (8.0 * sr), two), orig = loudness (in, sr, (int) (8.0 * sr), two);
        t.check (std::abs (before - after) < 1.0f && orig - after > 4.0f, "bypass a volume egal : traite " + num (before) + ", bypass " + num (after) + ", origine " + num (orig) + " LUFS");
    }

    // 14. Solo et bypass de bande
    {
        const auto in = sum (sum (sine (sr, 60.0, 0.1f, (int) sr), sine (sr, 900.0, 0.1f, (int) sr)), sine (sr, 12000.0, 0.1f, (int) sr));
        Rig r;
        r.setAll ("ratio", 1.0f);
        r.set ("midsolo", 1.0f);
        r.set ("midgain", 6.0f);
        r.set ("midbypass", 1.0f);
        r.prepare();
        const auto o = r.run (in);
        auto level = [&] (double hz) { return db (toneLevel (o, sr, hz, 24000, 24000)) + 20.0f; };
        t.check (level (60.0) < -30.0f && level (12000.0) < -30.0f && std::abs (level (900.0)) < 0.2f,
                 "solo mediums : 60 Hz " + num (level (60.0)) + ", 900 Hz " + num (level (900.0)) + " (gain ignore car bande en bypass), 12 kHz " + num (level (12000.0)) + " dB");
    }

    // 15. Mono, stéréo liée, aucune latence, fréquences extrêmes
    {
        Rig m (sr, true, 1), s, hi (96000.0);
        for (auto* r : { &m, &s, &hi })
        {
            r->setAll ("thresh", -30.0f);
            r->prepare();
        }
        const auto in = makeInstrumental (sr, 120.0, (int) sr);
        Buffer mono (1, in.getNumSamples()), twice (2, in.getNumSamples());
        for (int c = 0; c < 2; ++c)
            twice.copyFrom (c, 0, in, 0, 0, in.getNumSamples());
        mono.copyFrom (0, 0, in, 0, 0, in.getNumSamples());
        const auto om = m.run (mono), os = s.run (twice);
        float d = 0.0f;
        for (int i = 0; i < om.getNumSamples(); ++i)
            d = juce::jmax (d, std::abs (om.getSample (0, i) - os.getSample (0, i)));
        t.check (d < 1.0e-6f && s.p.getLatencySamples() == 0 && allFinite (hi.run (in)), "mono = stereo (ecart " + num (d, 8) + "), latence 0, 96 kHz stable");
    }

    // 16. Une entrée cassée (NaN) ne rend pas le plugin muet pour toujours
    {
        Rig r;
        r.prepare();
        auto in = sine (sr, 500.0, 0.3f, (int) sr);
        for (int i = 10000; i < 10100; ++i)
            in.setSample (0, i, std::numeric_limits<float>::quiet_NaN());
        const auto o = r.run (in);
        t.check (allFinite (o) && rms (o, 30000, 10000) > 0.1f, "entree NaN : sortie propre, le son revient");
    }

    // 17. A/B du bandeau : B garde ses réglages, A revient à l'identique
    {
        Rig r;
        r.set ("midthresh", -33.0f);
        r.prepare();
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.p.createEditor());
        pump (100);
        auto click = [&] (const char* text) { if (auto* b = findButton (*ed, text)) b->triggerClick(); pump (120); };
        click ("B");
        r.set ("midthresh", -11.0f);
        pump (100);
        click ("A");
        const float a = r.get ("midthresh");
        click ("B");
        const float b = r.get ("midthresh");
        t.check (std::abs (a + 33.0f) < 0.01f && std::abs (b + 11.0f) < 0.01f, "A/B : A = " + num (a) + " dB, B = " + num (b) + " dB");
    }

    // 18. V2, Sidechain G et D : chaque côté ne s'écoute que lui-même ; en mono les deux choix se valent
    {
        const auto in = sine (sr, 1000.0, 0.1f, (int) sr), tone = sine (sr, 300.0, 0.5f, (int) sr);
        auto reduction = [&] (int trigger, bool onLeft, bool onRight, bool mono)
        {
            Rig r;
            if (mono)
            {
                auto l = r.p.getBusesLayout();
                l.inputBuses.getReference (1) = juce::AudioChannelSet::mono();
                r.p.setBusesLayout (l);
            }
            r.set ("midtrig", (float) trigger);
            r.set ("midthresh", -30.0f);
            r.set ("midratio", 10.0f);
            r.prepare();
            Buffer sc (tone);
            if (! onLeft)
                sc.clear (0, 0, sc.getNumSamples());
            if (! onRight)
                sc.clear (1, 0, sc.getNumSamples());
            const auto o = r.run (in, &sc);
            return db (rms (in, 24000, 24000)) - db (rms (o, 24000, 24000));
        };
        const float gl = reduction (Etau::trigSideLeft, true, false, false), gr = reduction (Etau::trigSideLeft, false, true, false), dl = reduction (Etau::trigSideRight, true, false, false),
                    dr = reduction (Etau::trigSideRight, false, true, false), gm = reduction (Etau::trigSideLeft, true, true, true), dm = reduction (Etau::trigSideRight, true, true, true);
        t.check (std::abs (gl - 12.0f) < 0.2f && gr < 0.01f && dl < 0.01f && std::abs (dr - 12.0f) < 0.2f && gm == dm && gm > 11.0f,
                 "V2 sidechain G : -" + num (gl) + " dB avec le signal a gauche, -" + num (gr) + " a droite ; D : -" + num (dl) + " / -" + num (dr) + " ; mono : G -" + num (gm) + ", D -" + num (dm));
    }

    // 19. V2, pompe interne : la baisse suit la courbe à la position du morceau, après un saut et un changement de tempo aussi
    {
        for (int rate = 0; rate < 5; ++rate)
        {
            Rig r;
            r.set ("midtrig", (float) Etau::trigPump);
            r.set ("midmax", 9.0f);
            r.set ("pumprate", (float) rate);
            r.set ("x1", 100.0f);
            r.set ("x2", 12000.0f);
            r.prepare();
            const int len = (int) (6.0 * sr), stop = (int) (5.0 * sr);
            r.ph.playing = true;
            r.ph.ppq = 3.3;
            std::vector<float> wanted ((size_t) len, 0.0f), wantedPhase ((size_t) len, 0.0f);
            const auto in = sine (sr, 1200.0, 0.2f, len);
            const auto curve = r.p.readPumpCurve();
            const auto o = r.run (in, nullptr, [&] (int pos)
            {
                if (pos / block == 280) r.ph.ppq = 17.81;     // saut de lecture
                if (pos / block == 560) r.ph.bpm = 174.0;     // changement de tempo
                r.ph.playing = pos < stop;
                for (int i = 0; i < block && pos + i < len; ++i)
                {
                    const double phase = etau::PumpCurve::phaseAt (r.ph.ppq + i / sr * r.ph.bpm / 60.0, rate);
                    wantedPhase[(size_t) (pos + i)] = (float) phase;
                    wanted[(size_t) (pos + i)] = pos < stop ? 9.0f * curve.at ((float) phase) : 0.0f;
                }
            });
            float worst = 0.0f, deepest = 0.0f;
            for (int i = 4800; i + 480 < len; i += 40) // un cycle de 1200 Hz
            {
                bool calm = true; // 15 ms après un retour au début, un saut ou l'arrêt, le lissage finit son mouvement
                for (int k = juce::jmax (1, i - 720); k < i + 40; ++k)
                    calm = calm && std::abs (wanted[(size_t) k] - wanted[(size_t) k - 1]) < 0.5f;
                const float got = db (0.2f) - db (toneLevel (o, sr, 1200.0, i, 40));
                deepest = juce::jmax (deepest, got);
                if (calm)
                    worst = juce::jmax (worst, std::abs (got - wanted[(size_t) i + 20]));
            }
            const float after = db (0.2f) - db (toneLevel (o, sr, 1200.0, (int) (5.5 * sr), 4800));
            const char* names[] = { "1/16", "1/8", "1/4", "1/2", "1/1" };
            t.check (worst < 0.8f && deepest > 8.7f && deepest < 9.1f && std::abs (after) < 0.02f,
                     "V2 pompe " + juce::String (names[rate]) + " : ecart max a la courbe " + num (worst, 2) + " dB (saut + 120 puis 174 BPM), creux " + num (deepest) + " dB sur 9, a l'arret " + num (after, 2) + " dB");
        }
        // Clics : la pompe seule, sur une note grave et tenue, comparée à une coupure nette
        Rig r;
        r.setAll ("trig", (float) Etau::trigPump);
        r.prepare();
        r.ph.playing = true;
        const auto in = sine (sr, 110.0, 0.3f, (int) (3.0 * sr));
        const auto o = r.run (in, nullptr, [&] (int pos) { if (pos / block == 200) r.ph.ppq += 0.37; r.ph.playing = pos < (int) (2.0 * sr); });
        const float x = roughness (o, 4800, o.getNumSamples()) ;
        t.check (x < 0.01f, "V2 pompe : retour au debut, saut et arret sans clic (cassure " + num (x, 4) + ", une coupure nette de 12 dB ferait environ 0.2)");
    }

    // 20. V2, suiveur 303 : suit un balayage de 300 Hz à 5 kHz, sans clic, et ne bouge pas sans pic net
    {
        const int len = (int) (6.0 * sr);
        auto acid = [&] (double from, double to, float q)
        {
            auto b = silence (len);
            ravie::dsp::Svf f;
            double ph = 0.0;
            for (int i = 0; i < len; ++i)
            {
                if (i % 8 == 0)
                    f.set (sr, from * std::pow (to / from, i / (double) len), q);
                ph += 55.0 / sr;
                ph -= std::floor (ph);
                const float v = 0.1f * f.process ((float) (2.0 * ph - 1.0)).low;
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            return b;
        };
        for (bool up : { true, false })
        {
            const double from = up ? 300.0 : 5000.0, to = up ? 5000.0 : 300.0;
            const auto in = acid (from, to, 10.0f);
            Rig r, still;
            for (auto* x : { &r, &still })
            {
                x->set ("midthresh", -30.0f);
                x->set ("midratio", 4.0f);
                x->set ("midmax", 6.0f);
                x->setAll ("attack", 20.0f);
                x->set ("follow", x == &r ? 1.0f : 0.0f);
                x->prepare();
            }
            int good = 0, total = 0;
            float worst = 0.0f, width = 0.0f;
            const auto o = r.run (in, nullptr, {}, [&] (int pos)
            {
                if (pos < (int) (0.2 * sr))
                    return;
                const double at = from * std::pow (to / from, (pos + block) / (double) len);
                const float lo = r.p.crossLowShown.load(), hi = r.p.crossHighShown.load();
                const float off = std::abs ((float) std::log2 (std::sqrt (lo * hi) / at));
                worst = juce::jmax (worst, off);
                width = juce::jmax (width, std::abs (std::log2 (hi / lo) - 1.0f));
                good += off < 0.25f ? 1 : 0;
                ++total;
            });
            const auto ref = still.run (in);
            const float cut = roughness (o, 9600, len) / juce::jmax (roughness (ref, 9600, len), roughness (in, 9600, len));
            t.check (good > total * 95 / 100 && worst < 0.5f && width < 0.01f && cut < 1.5f,
                     juce::String ("V2 suiveur, balayage ") + (up ? "300 Hz a 5 kHz" : "5 kHz a 300 Hz") + " : a moins d'un quart d'octave " + num (100.0 * good / total, 0) + " % du temps, au pire "
                         + num (worst, 2) + " octave, bande d'une octave (ecart " + num (width, 4) + "), cassure x" + num (cut, 2));
        }

        // Sans pic net : bruit, scie sans résonance, silence. Puis le pic s'arrête : la bande reste où elle est
        juce::String text;
        bool ok = true;
        auto noise = silence (len);
        ravie::dsp::FastRandom rng (9);
        for (int i = 0; i < len; ++i)
            for (int c = 0; c < 2; ++c)
                noise.setSample (c, i, 0.2f * rng.nextBipolar());
        for (auto* in : { &noise })
        {
            Rig r;
            r.set ("follow", 1.0f);
            r.prepare();
            float moved = 0.0f;
            r.run (*in, nullptr, {}, [&] (int) { moved = juce::jmax (moved, std::abs (std::log2 (r.p.crossLowShown.load() / 200.0f))); });
            ok = ok && moved < 0.01f;
            text << " bruit " << num (moved, 3);
        }
        {
            Rig r;
            r.set ("follow", 1.0f);
            r.prepare();
            float moved = 0.0f;
            r.run (acid (12000.0, 12000.0, 0.7f), nullptr, {}, [&] (int) { moved = juce::jmax (moved, std::abs (std::log2 (r.p.crossLowShown.load() / 200.0f))); });
            ok = ok && moved < 0.01f;
            text << ", scie ouverte " << num (moved, 3);
            r.run (acid (1200.0, 1200.0, 10.0f));
            const float held = r.p.crossLowShown.load();
            r.run (noise);
            const float later = r.p.crossLowShown.load();
            r.set ("follow", 0.0f);
            r.run (noise);
            const float back = r.p.crossLowShown.load();
            ok = ok && std::abs (std::log2 (held * 1.41421f / 1200.0f)) < 0.2f && std::abs (std::log2 (later / held)) < 0.05f && std::abs (back - 200.0f) < 0.5f;
            text << " octave ; pic a 1200 Hz : coupure " << num (held, 0) << " Hz, gardee sans pic " << num (later, 0) << " Hz, suiveur eteint " << num (back, 0) << " Hz";
        }
        t.check (ok, "V2 suiveur sans pic net, deplacement :" + text);
    }

    // 21. Un projet de la V1 ouvert dans la V2 : les fonctions de la V2 sont éteintes, même si elles étaient allumées avant
    {
        Rig v1, r;
        juce::MemoryBlock mb;
        v1.p.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        for (auto* e = xml->getFirstChildElement(); e != nullptr;)
        {
            auto* next = e->getNextElement();
            const auto id = e->getStringAttribute ("id");
            if (id.startsWith ("pump") || id == "follow")
                xml->removeChildElement (e, true);
            e = next;
        }
        juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        r.set ("follow", 1.0f);
        r.set ("pumprate", 4.0f);
        r.p.setStateInformation (mb.getData(), (int) mb.getSize());
        t.check (r.get ("follow") == 0.0f && r.get ("pumprate") == 2.0f, "projet V1 dans la V2 : suiveur eteint, pompe a 1/4");
    }

    std::cout << (t.failures == 0 ? juce::String ("Tous les tests passent") : juce::String (t.failures) + " ECHECS") << "\n";
    return t.failures;
}
