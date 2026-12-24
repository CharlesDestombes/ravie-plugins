// SurgeRender <sortie.wav> [--ui capture.png]
// Chaque réglage d'usine de SURGE en mode AUTO à 140 BPM : de la demi-mesure avant la montée jusqu'à
// 2 mesures après le drop, à la suite. Puis auto-tests : calage de la montée et de l'impact sur la phrase,
// roulement qui accélère, grille de roulement (GRID), montée au clavier (hauteur), relâchement, transport arrêté, saut de boucle,
// tonalité, stabilité.

#include "PluginProcessor.h"
#include "RenderCommon.h"

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 256;

/** Rend `bars` mesures à partir de la mesure `fromBar` (0 = début du morceau). */
juce::AudioBuffer<float> renderBars (SurgeAudioProcessor& p, double bpm, double fromBar, double bars,
                                     std::function<void (int, int, juce::MidiBuffer&)> midiAt = {}, bool playing = true)
{
    FakePlayHead ph;
    ph.bpm = bpm;
    ph.playing = playing;
    ph.startPpq = fromBar * 4.0;
    prepare (p, ph, sr, block, 0);
    juce::AudioBuffer<float> out (2, (int) (bars * 4.0 * 60.0 / bpm * sr));
    out.clear();
    run (p, ph, out, sr, block, midiAt);
    return out;
}

int barSamples (double bpm) { return (int) (4.0 * 60.0 / bpm * sr); }

double dominant (const juce::AudioBuffer<float>& b, double lo, double hi, int start, int len)
{
    double best = lo;
    float bestLevel = 0.0f;
    for (double f = lo; f <= hi; f *= 1.005)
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

/** Réglage « tout coupé sauf » pour isoler une couche. */
void only (SurgeAudioProcessor& p, const char* keep)
{
    for (auto* id : { "nlevel", "tlevel", "rlevel", "ilevel" })
        setParam (p.apvts, id, juce::String (id) == keep ? 1.0f : 0.0f);
    setParam (p.apvts, "accel", 0.0f);
}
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

    // --- Rendu : chaque réglage d'usine, de la demi-mesure avant la montée à 2 mesures après le drop ---
    constexpr double bpm = 140.0;
    const auto& presets = SurgeAudioProcessor::factoryPresets();
    juce::AudioBuffer<float> out (2, 0);
    float peak = 0.0f;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        SurgeAudioProcessor p;
        p.loadFactoryPreset (i);
        const int phrase = SurgeAudioProcessor::phraseBars ((int) p.apvts.getRawParameterValue ("phrase")->load());
        const int length = SurgeAudioProcessor::lengthBars ((int) p.apvts.getRawParameterValue ("length")->load());
        const auto r = renderBars (p, bpm, phrase - length - 0.5, length + 2.5);
        const int at = out.getNumSamples();
        out.setSize (2, at + r.getNumSamples(), true, true);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, at, r, c, 0, r.getNumSamples());
        const float m = r.getMagnitude (0, r.getNumSamples());
        peak = juce::jmax (peak, m);
        std::cout << presets[(size_t) i].name << " : " << length << " mesures, crete " << juce::String (db (m), 1) << " dBFS, impacts " << p.impacts.load() << "\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);
    if (uiFile.isNotEmpty())
    {
        SurgeAudioProcessor p;
        p.loadFactoryPreset (12);
        renderBars (p, bpm, 12.0, 2.75); // GRID - STOP THEN ROLL : aux 3/4 de la montée
        captureEditor (p, cwd.getChildFile (uiFile));
    }

    Tests t;
    // 1. AUTO, phrase de 8, montée de 2 mesures (120 BPM) : silence avant la mesure 7, montée, impact sur la mesure 9
    {
        SurgeAudioProcessor p;
        setParam (p.apvts, "phrase", 0.0f);
        setParam (p.apvts, "length", 1.0f);
        const auto r = renderBars (p, 120.0, 0.0, 10.0);
        const int bar = barSamples (120.0);
        const float before = r.getMagnitude (0, 0, 6 * bar - 10);
        const float early = rms (r, 6 * bar, bar / 4), late = rms (r, 8 * bar - bar / 4, bar / 4);
        const float impact = rms (r, 8 * bar + 200, (int) (0.15 * sr));
        t.check (before == 0.0f && db (late) - db (early) > 10.0f && impact > late * 0.5f && p.impacts.load() == 1,
                 "AUTO : avant " + juce::String (db (before), 1) + " dB, montee " + juce::String (db (early), 1) + " -> " + juce::String (db (late), 1)
                     + " dB, impact " + juce::String (db (impact), 1) + " dB, " + juce::String (p.impacts.load()) + " impact(s)");
    }
    // 2. Roulement : 4 mesures = 8 noires + 8 croches + 8 doubles + 16 triples = 40 coups (100 BPM)
    {
        SurgeAudioProcessor p;
        only (p, "rlevel");
        setParam (p.apvts, "phrase", 0.0f);
        const int bar = barSamples (100.0);
        const auto r = renderBars (p, 100.0, 3.9, 4.05);
        const int w = (int) (0.004 * sr);
        int hits = 0, lastHit = -100000;
        for (int i = 4 * w; i + w < r.getNumSamples(); i += w / 2)
        {
            const float now = rms (r, i, w), before = rms (r, i - 3 * w, w);
            if (now > 1.0e-4f && now > 2.5f * before && i - lastHit > (int) (0.04 * sr))
            {
                ++hits;
                lastHit = i;
            }
        }
        juce::ignoreUnused (bar);
        t.check (std::abs (hits - 40) <= 1, "roulement : " + juce::String (hits) + " coups sur 4 mesures (attendu 40)");
    }
    // 3. MIDI : la note donne la hauteur de départ (A3 = 220 Hz), la supersaw monte d'une octave en 1 mesure
    {
        SurgeAudioProcessor p;
        only (p, "tlevel");
        setParam (p.apvts, "trigger", 0.0f);
        setParam (p.apvts, "length", 0.0f);
        setParam (p.apvts, "curve", 0.0f);
        setParam (p.apvts, "tdetune", 0.0f);
        setParam (p.apvts, "trange", 12.0f);
        const auto r = renderBars (p, 120.0, 0.0, 1.0, [] (int pos, int, juce::MidiBuffer& m)
        {
            if (pos == 0)
                m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
        });
        const int bar = barSamples (120.0);
        const double f0 = dominant (r, 200.0, 245.0, (int) (0.02 * bar), (int) (0.04 * bar));
        const double f1 = dominant (r, 380.0, 450.0, (int) (0.9 * bar), (int) (0.04 * bar));
        const double expected = 220.0 * std::exp2 (0.92 * 12.0 / 12.0);
        t.check (std::abs (f0 / 223.0 - 1.0) < 0.03 && std::abs (f1 / expected - 1.0) < 0.03,
                 "MIDI : depart " + juce::String (f0, 1) + " Hz, a 92 % " + juce::String (f1, 1) + " Hz (attendu ~" + juce::String (expected, 0) + ")");
    }
    // 4. MIDI : relâcher la note avant la fin coupe la montée, sans impact
    {
        SurgeAudioProcessor p;
        setParam (p.apvts, "trigger", 0.0f);
        const int bar = barSamples (120.0);
        const auto r = renderBars (p, 120.0, 0.0, 2.0, [bar] (int pos, int n, juce::MidiBuffer& m)
        {
            if (pos == 0)
                m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
            if (bar >= pos && bar < pos + n)
                m.addEvent (juce::MidiMessage::noteOff (1, 60), bar - pos);
        });
        const float after = r.getMagnitude (0, bar + (int) (0.3 * sr), (int) (0.5 * sr));
        t.check (after < 1.0e-4f && p.impacts.load() == 0, "MIDI relache : " + juce::String (db (after), 1) + " dBFS apres, " + juce::String (p.impacts.load()) + " impact");
    }
    // 5. AUTO transport arrêté : rien
    {
        SurgeAudioProcessor p;
        const auto r = renderBars (p, 140.0, 14.0, 2.0, {}, false);
        t.check (r.getMagnitude (0, r.getNumSamples()) == 0.0f, "transport arrete : silence");
    }
    // 6. Saut de boucle en pleine montée (retour de la mesure 15 à la mesure 13) : pas d'impact
    {
        SurgeAudioProcessor p;
        FakePlayHead ph;
        ph.bpm = 140.0;
        ph.startPpq = 13.0 * 4.0;
        prepare (p, ph, sr, block, 0);
        juce::AudioBuffer<float> io (2, 4 * barSamples (140.0));
        io.clear();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer m;
        double ppq = 13.0 * 4.0;
        for (int pos = 0; pos < io.getNumSamples(); pos += block)
        {
            ph.ppq = ppq;
            buf.clear();
            p.processBlock (buf, m);
            ppq += block / sr * 140.0 / 60.0;
            if (ppq >= 15.0 * 4.0)
                ppq -= 2.0 * 4.0; // boucle de 2 mesures
        }
        t.check (p.impacts.load() == 0, "saut de boucle : " + juce::String (p.impacts.load()) + " impact");
    }
    // 7. KEY : en AUTO, la supersaw part de la tonique choisie (C -> 130,8 Hz)
    {
        SurgeAudioProcessor p;
        only (p, "tlevel");
        setParam (p.apvts, "tdetune", 0.0f);
        setParam (p.apvts, "key", 0.0f);
        setParam (p.apvts, "phrase", 0.0f);
        const auto r = renderBars (p, 120.0, 4.0, 0.25);
        const double f = dominant (r, 120.0, 145.0, 2400, 9600);
        t.check (std::abs (f / 131.5 - 1.0) < 0.03, "KEY C : depart " + juce::String (f, 1) + " Hz");
    }
    // 8. Stabilité : tous les réglages d'usine à 200 BPM, puis tout à fond
    {
        bool ok = true;
        float worst = 0.0f;
        for (int i = 0; i <= (int) presets.size(); ++i)
        {
            SurgeAudioProcessor p;
            if (i < (int) presets.size())
                p.loadFactoryPreset (i);
            else
                for (auto* id : { "nlevel", "nreso", "tlevel", "tdetune", "rlevel", "accel", "width", "ilevel", "curve" })
                    setParam (p.apvts, id, 1.0f);
            const auto r = renderBars (p, 200.0, 0.0, 34.0);
            const float m = r.getMagnitude (0, r.getNumSamples());
            worst = juce::jmax (worst, m);
            ok = ok && allFinite (r) && m <= 1.0f;
        }
        t.check (ok, "stabilite : crete max " + juce::String (db (worst), 1) + " dBFS");
    }
    // 9. GRID : un seul pas allumé (pas 16 en x8) sur 4 mesures à 100 BPM = 8 coups, tous dans le dernier temps
    auto countHits = [] (const juce::AudioBuffer<float>& r, int from, int to)
    {
        const int w = (int) (0.004 * sr);
        int hits = 0, lastHit = -100000;
        for (int i = juce::jmax (4 * w, from); i + w < to; i += w / 2)
        {
            const float now = rms (r, i, w), before = rms (r, i - 3 * w, w);
            if (now > 1.0e-4f && now > 2.5f * before && i - lastHit > (int) (0.04 * sr))
            {
                ++hits;
                lastHit = i;
            }
        }
        return hits;
    };
    auto gridOnly = [] (SurgeAudioProcessor& p, std::array<int, 16> grid)
    {
        only (p, "rlevel");
        setParam (p.apvts, "phrase", 0.0f);
        setParam (p.apvts, "rollmode", 1.0f);
        for (int i = 0; i < 16; ++i)
            setParam (p.apvts, SurgeAudioProcessor::stepParamId (i), (float) grid[(size_t) i]);
    };
    {
        SurgeAudioProcessor p;
        gridOnly (p, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4 });
        setParam (p.apvts, "rbuild", 0.0f);
        const int bar = barSamples (100.0);
        const auto r = renderBars (p, 100.0, 4.0, 4.0); // la montée occupe les mesures 5 à 8
        const int lastBeat = 4 * bar - bar / 4;
        const float before = r.getMagnitude (0, 0, lastBeat - 10);
        const int hits = countHits (r, lastBeat - 200, r.getNumSamples());
        t.check (hits == 8 && before < 1.0e-4f, "GRID pas 16 en x8 : " + juce::String (hits) + " coups dans le dernier temps (attendu 8), avant "
                                                    + juce::String (db (before), 1) + " dBFS");
    }
    // 10. GRID par défaut = la rampe classique : même nombre de coups que RAMP (test 2)
    {
        SurgeAudioProcessor p;
        gridOnly (p, surge::defaultRollGrid());
        const auto r = renderBars (p, 100.0, 3.9, 4.05);
        const int hits = countHits (r, 0, r.getNumSamples());
        t.check (std::abs (hits - 40) <= 1, "GRID par defaut : " + juce::String (hits) + " coups sur 4 mesures (attendu 40)");
    }
    // 11. ROLL BUILD à 0 : un coup au début de la montée sonne aussi fort qu'à la fin (à 100 %, -20 dB et plus)
    for (const float build : { 0.0f, 1.0f })
    {
        SurgeAudioProcessor p;
        gridOnly (p, { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 });
        setParam (p.apvts, "rbuild", build);
        const int bar = barSamples (100.0);
        const auto r = renderBars (p, 100.0, 4.0, 4.0);
        const float first = r.getMagnitude (0, 0, bar / 4), last = r.getMagnitude (0, 4 * bar - bar / 4, bar / 4);
        const float gap = db (last) - db (first);
        t.check (build < 0.5f ? std::abs (gap) < 3.0f : gap > 20.0f,
                 "ROLL BUILD " + juce::String (juce::roundToInt (build * 100.0f)) + " % : 1er coup " + juce::String (db (first), 1) + " dB, dernier "
                     + juce::String (db (last), 1) + " dB");
    }
    // 12. ROLL PITCH : +12 demi-tons double la fréquence du corps de la caisse claire
    {
        float found[2] {};
        for (int k = 0; k < 2; ++k)
        {
            SurgeAudioProcessor p;
            gridOnly (p, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 });
            setParam (p.apvts, SurgeAudioProcessor::stepParamId (0), 1.0f);
            setParam (p.apvts, "rbuild", 0.0f);
            setParam (p.apvts, "rdecay", 0.3f);
            setParam (p.apvts, "rpitch", k == 0 ? 0.0f : 12.0f);
            const auto r = renderBars (p, 100.0, 4.0, 0.25);
            found[k] = (float) dominant (r, 150.0, 500.0, 200, 4800);
        }
        t.check (std::abs (found[1] / found[0] - 2.0f) < 0.08f, "ROLL PITCH +12 : " + juce::String (found[0], 1) + " -> " + juce::String (found[1], 1) + " Hz");
    }
    // 13. DETUNE TYPE : JP garde l'étendue de CLASSIC et la scie du centre, mais déplace les scies du milieu
    {
        juce::AudioBuffer<float> r[2];
        float centre[2] {};
        for (int k = 0; k < 2; ++k)
        {
            SurgeAudioProcessor p;
            only (p, "tlevel");
            setParam (p.apvts, "trange", 0.0f);
            setParam (p.apvts, "tdetune", 1.0f);
            setParam (p.apvts, "tdtype", (float) k);
            r[k] = renderBars (p, 100.0, 12.0, 4.0);
            centre[k] = r[k].getRMSLevel (0, 5 * r[k].getNumSamples() / 8, r[k].getNumSamples() / 4);
        }
        float diff = 0.0f;
        for (int i = 0; i < r[0].getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (r[0].getSample (0, i) - r[1].getSample (0, i)));
        t.check (diff > 0.02f && std::abs (db (centre[1] / centre[0])) < 1.5f,
                 "DETUNE TYPE JP : son different (ecart " + juce::String (diff, 2) + "), volume " + juce::String (db (centre[1] / centre[0]), 2) + " dB");
    }
    std::cout << (t.failures == 0 ? "TESTS SURGE OK" : "ECHECS SURGE") << "\n";
    return std::isfinite (peak) && peak < 4.0f && t.failures == 0 ? 0 : 2;
}
