// EuclideRender [sortie.wav] [--ui capture.png [n° de kit]]
// Tests (motifs euclidiens, calage du séquenceur, swing, accents, polyrythmie, MIDI entrant, export MIDI,
// dés, état), puis rendu de 2 mesures de chaque kit d'usine.

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <map>

using namespace euclide;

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

struct Hit
{
    double q;
    int note, velocity;
};

struct Run
{
    juce::AudioBuffer<float> audio;
    std::vector<Hit> hits;
    int noteOffs = 0;
};

Run play (EuclideAudioProcessor& proc, FakePlayHead& ph, double bars, double startQ = 0.0)
{
    Run run;
    const double seconds = bars * 4.0 * 60.0 / ph.bpm;
    const int total = (int) (seconds * sr);
    run.audio.setSize (2, total);
    run.audio.clear();
    juce::AudioBuffer<float> buf (2, block);
    proc.prepareToPlay (sr, block);
    ph.playing = true;
    for (int pos = 0; pos < total; pos += block)
    {
        const int len = juce::jmin (block, total - pos);
        buf.setSize (2, len, false, false, true);
        ph.ppq = startQ + pos / sr * ph.bpm / 60.0;
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn())
                run.hits.push_back ({ ph.ppq + meta.samplePosition * ph.bpm / 60.0 / sr, m.getNoteNumber(), m.getVelocity() });
            else if (m.isNoteOff())
                ++run.noteOffs;
        }
        for (int c = 0; c < 2; ++c)
            run.audio.copyFrom (c, pos, buf, c, 0, len);
    }
    // arrêt : toutes les notes doivent être coupées
    ph.playing = false;
    juce::MidiBuffer midi;
    buf.setSize (2, block, false, false, true);
    proc.processBlock (buf, midi);
    for (const auto meta : midi)
        if (meta.getMessage().isNoteOff())
            ++run.noteOffs;
    return run;
}

void setP (EuclideAudioProcessor& proc, const juce::String& id, float v)
{
    auto* p = proc.apvts.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)))
                return false;
    return true;
}

double rmsDb (const juce::AudioBuffer<float>& b)
{
    return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples()), -200.0f);
}

juce::String pattern (int steps, int hits, int rot)
{
    juce::String s;
    for (int i = 0; i < steps; ++i)
        s << (euclidHit (steps, hits, rot, i) ? "x" : ".");
    return s;
}

/** Ne garder qu'une piste allumée (les autres coupées). */
void solo (EuclideAudioProcessor& proc, int track)
{
    for (int t = 0; t < numTracks; ++t)
        setP (proc, trackParam (t, "on"), t == track ? 1.0f : 0.0f);
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what)
    {
        failures += ok ? 0 : 1;
        std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n";
    };

    // 1. Motifs euclidiens ----------------------------------------------------------
    check (pattern (8, 3, 0) == "x..x..x.", "3 sur 8 = tresillo : " + pattern (8, 3, 0));
    check (pattern (16, 4, 0) == "x...x...x...x...", "4 sur 16 = 4x4 : " + pattern (16, 4, 0));
    check (pattern (16, 4, 2) == "..x...x...x...x.", "4 sur 16 decale de 2 = contretemps : " + pattern (16, 4, 2));
    {
        // Chaque motif a le bon nombre de coups, et ses écarts ne diffèrent jamais de plus d'un pas
        bool ok = true;
        for (int steps = 1; steps <= maxSteps; ++steps)
            for (int hits = 0; hits <= steps; ++hits)
            {
                std::vector<int> pos;
                for (int i = 0; i < steps; ++i)
                    if (euclidHit (steps, hits, 0, i))
                        pos.push_back (i);
                ok = ok && (int) pos.size() == hits;
                if (hits > 1)
                {
                    int lo = 1000, hi = 0;
                    for (size_t k = 0; k < pos.size(); ++k)
                    {
                        const int gap = k + 1 < pos.size() ? pos[k + 1] - pos[k] : pos[0] + steps - pos[k];
                        lo = std::min (lo, gap);
                        hi = std::max (hi, gap);
                    }
                    ok = ok && hi - lo <= 1;
                }
            }
        check (ok, "528 motifs (1 a 32 pas) : bon nombre de coups, repartition reguliere");
    }
    {
        int accents = 0;
        for (int i = 0; i < 16; ++i)
            accents += isAccent (16, 16, 0, 4, i) ? 1 : 0;
        check (accents == 4 && isAccent (16, 16, 0, 4, 0) && isAccent (16, 16, 0, 4, 4), "4 accents sur 16 charleys : sur les temps");
    }

    // 2. Séquenceur ---------------------------------------------------------------
    EuclideAudioProcessor proc;
    FakePlayHead ph;
    proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (0, 2, sr, block);
    {
        proc.loadKit (0); // GABBER 4X4
        solo (proc, 0);
        auto run = play (proc, ph, 4);
        double maxErr = 0.0;
        for (auto& h : run.hits)
            maxErr = std::max (maxErr, std::abs (h.q - std::round (h.q)));
        const double errSamples = maxErr * 60.0 / ph.bpm * sr;
        check (run.hits.size() == 16 && errSamples < 1.0,
               "kick 4x4 sur 4 mesures : " + juce::String ((int) run.hits.size()) + " coups, ecart max " + juce::String (errSamples, 2) + " echantillon");
        check (run.noteOffs == (int) run.hits.size(), "chaque note on a sa note off (" + juce::String (run.noteOffs) + ")");
    }
    {
        // Polyrythmie : un motif de 13 pas tourne contre la mesure
        proc.loadKit (0);
        solo (proc, 1);
        setP (proc, trackParam (1, "steps"), 13.0f);
        setP (proc, trackParam (1, "hits"), 5.0f);
        setP (proc, trackParam (1, "rot"), 0.0f);
        auto run = play (proc, ph, 4);
        int expected = 0;
        for (int i = 0; i < 64; ++i)
            expected += euclidHit (13, 5, 0, i % 13) ? 1 : 0;
        check ((int) run.hits.size() == expected, "polyrythmie 5 sur 13 en 1/16 : " + juce::String ((int) run.hits.size()) + " coups (attendu "
                                                      + juce::String (expected) + ")");
    }
    {
        // Swing : les doubles-croches paires arrivent en retard de 0.32 pas à 66 %
        proc.loadKit (0);
        solo (proc, 3); // charleys 16/16
        setP (proc, trackParam (3, "chance"), 1.0f);
        setP (proc, "swing", 0.32f);
        auto run = play (proc, ph, 1);
        double offMax = 0.0, onMax = 0.0;
        for (auto& h : run.hits)
        {
            const double step = h.q * 4.0, frac = step - std::floor (step + 1.0e-6);
            ((long long) std::floor (step + 1.0e-6) % 2 == 1 ? offMax : onMax) = std::max ((long long) std::floor (step + 1.0e-6) % 2 == 1 ? offMax : onMax, frac);
        }
        check (std::abs (offMax - 0.32) < 0.02 && onMax < 0.02, "swing 66 % : retard " + juce::String (offMax, 3) + " pas (attendu 0.32)");
        // Accents : 4 coups à 127 par mesure, sur les temps
        int loud = 0;
        bool onBeats = true;
        for (auto& h : run.hits)
            if (h.velocity == 127)
            {
                ++loud;
                onBeats = onBeats && std::abs (h.q - std::round (h.q)) < 0.01;
            }
        check (loud == 4 && onBeats, "accents : " + juce::String (loud) + " coups a 127, sur les temps");
        setP (proc, "swing", 0.0f);
    }
    {
        // Chance à 50 % : à peu près la moitié des coups
        proc.loadKit (0);
        solo (proc, 3);
        setP (proc, trackParam (3, "chance"), 0.5f);
        auto run = play (proc, ph, 8);
        check (run.hits.size() > 40 && run.hits.size() < 88, "chance 50 % : " + juce::String ((int) run.hits.size()) + " coups sur 128 pas");
    }
    {
        // Lecture lancée en plein milieu d'un pas : pas de coup en retard, on attend le pas suivant
        proc.loadKit (0);
        solo (proc, 0);
        auto run = play (proc, ph, 1, 0.5);
        check (! run.hits.empty() && std::abs (run.hits.front().q - 1.0) < 0.001,
               "lecture lancee a 0.5 noire : premier kick a " + juce::String (run.hits.empty() ? -1.0 : run.hits.front().q, 3));
    }
    {
        // MIDI entrant à l'arrêt : la note 36 fait sonner le kick
        proc.loadKit (0);
        proc.prepareToPlay (sr, block);
        ph.playing = false;
        juce::AudioBuffer<float> buf (2, block);
        float peak = 0.0f;
        for (int k = 0; k < 40; ++k)
        {
            juce::MidiBuffer midi;
            if (k == 0)
                midi.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 120), 10);
            proc.processBlock (buf, midi);
            peak = std::max (peak, buf.getMagnitude (0, block));
        }
        check (peak > 0.1f, "note MIDI 36 a l'arret -> kick joue (crete " + juce::String (juce::Decibels::gainToDecibels (peak), 1) + " dBFS)");
    }
    {
        // Charley fermé qui coupe le charley ouvert
        proc.loadKit (0);
        solo (proc, -1);
        proc.prepareToPlay (sr, block);
        ph.playing = false;
        juce::AudioBuffer<float> buf (2, block);
        auto energyAfter = [&] (bool choke)
        {
            proc.prepareToPlay (sr, block);
            double e = 0.0;
            for (int k = 0; k < 60; ++k)
            {
                juce::MidiBuffer midi;
                if (k == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 46, (juce::uint8) 120), 0); // charley ouvert (piste 2)
                if (k == 10 && choke)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 42, (juce::uint8) 1), 0);   // charley fermé très doux
                proc.processBlock (buf, midi);
                if (k > 14)
                    e += buf.getRMSLevel (0, 0, block);
            }
            return e;
        };
        const double open = energyAfter (false), choked = energyAfter (true);
        check (choked < open * 0.2, "le charley ferme coupe le charley ouvert (" + juce::String (choked / open * 100.0, 1) + " % de la queue)");
    }
    {
        // Bouton Play / Pause : Euclide joue seul quand l'hôte est à l'arrêt (horloge interne).
        // Instance à part : le hasard du séquenceur de « proc » ne doit pas bouger (rendus de référence).
        EuclideAudioProcessor tproc;
        tproc.setPlayHead (&ph);
        tproc.setPlayConfigDetails (0, 2, sr, block);
        tproc.loadKit (0); // GABBER 4X4 : kick sur chaque temps
        solo (tproc, 0);
        tproc.prepareToPlay (sr, block);
        ph.playing = false;
        juce::AudioBuffer<float> buf (2, block);
        auto runBlocks = [&] (int blocks, std::vector<long long>& at, long long& clock, int& offs)
        {
            for (int k = 0; k < blocks; ++k, clock += block)
            {
                juce::MidiBuffer midi;
                tproc.processBlock (buf, midi);
                for (const auto meta : midi)
                {
                    if (meta.getMessage().isNoteOn())
                        at.push_back (clock + meta.samplePosition);
                    else if (meta.getMessage().isNoteOff())
                        ++offs;
                }
            }
        };
        std::vector<long long> at;
        long long clock = 0;
        int offs = 0;
        const int barBlocks = (int) std::ceil (4.0 * 60.0 / ph.bpm * sr / block);
        runBlocks (barBlocks, at, clock, offs);
        check (at.empty() && tproc.transportState.load() == EuclideAudioProcessor::stopped, "hote a l'arret, sans Play : silence");

        tproc.togglePlay();
        at.clear();
        clock = 0;
        runBlocks (barBlocks, at, clock, offs);
        const double beat = 60.0 / ph.bpm * sr;
        at.erase (std::remove_if (at.begin(), at.end(), [&] (long long x) { return (double) x > 3.5 * beat; }), at.end()); // 1 mesure pile
        double err = 0.0;
        for (size_t k = 0; k < at.size(); ++k)
            err = std::max (err, std::abs ((double) at[k] - (double) k * beat));
        check (at.size() == 4 && err < 1.5 && tproc.transportState.load() == EuclideAudioProcessor::internalPlaying,
               "Play sans hote : " + juce::String ((int) at.size()) + " kicks sur 1 mesure au tempo de l'hote, ecart " + juce::String (err, 2) + " ech.");

        tproc.togglePlay(); // Pause : plus rien, notes relâchées, position gardée
        at.clear();
        offs = 0;
        runBlocks (barBlocks, at, clock, offs);
        check (at.empty() && tproc.transportState.load() == EuclideAudioProcessor::internalPaused && tproc.playStep[0].load() >= 0,
               "Pause : silence, tete de lecture figee");
        tproc.rewind();
        runBlocks (1, at, clock, offs);
        check (tproc.transportState.load() == EuclideAudioProcessor::stopped, "clic droit au centre : retour au debut");

        // Sans tempo de l'hôte (Standalone) : TEMPO
        struct NoTempoHead : juce::AudioPlayHead
        {
            juce::Optional<PositionInfo> getPosition() const override { return PositionInfo(); }
        } noTempo;
        tproc.setPlayHead (&noTempo);
        setP (tproc, "tempo", 120.0f);
        tproc.togglePlay();
        at.clear();
        clock = 0;
        runBlocks ((int) std::ceil (2.0 * sr / block), at, clock, offs); // 2 s à 120 BPM = 4 temps
        check (at.size() == 4 && std::abs ((double) at.back() - 1.5 * sr) < 1.5, "Standalone : horloge interne au TEMPO (120 BPM)");
        tproc.togglePlay();
        runBlocks (1, at, clock, offs);
        tproc.rewind();
        runBlocks (1, at, clock, offs);
        tproc.setPlayHead (&ph);

        // Hôte en lecture : Pause rend Euclide muet, Play le recale sur l'hôte
        auto run = play (tproc, ph, 1);
        check (run.hits.size() == 4 && tproc.transportState.load() == EuclideAudioProcessor::stopped, "hote en lecture : Euclide suit l'hote");
        tproc.prepareToPlay (sr, block);
        ph.playing = true;
        ph.ppq = 0.0;
        tproc.togglePlay();
        at.clear();
        for (int k = 0; k < barBlocks; ++k)
        {
            ph.ppq = k * block / sr * ph.bpm / 60.0;
            juce::MidiBuffer midi;
            tproc.processBlock (buf, midi);
            for (const auto meta : midi)
                if (meta.getMessage().isNoteOn())
                    at.push_back (k);
        }
        check (at.empty() && tproc.transportState.load() == EuclideAudioProcessor::hostPaused, "hote en lecture + Pause : muet");
        tproc.togglePlay();
        ph.playing = false;
        juce::MidiBuffer last;
        tproc.processBlock (buf, last);
        setP (tproc, "tempo", 150.0f);
    }
    {
        // Pas posés à la main (clic sur la roue)
        EuclideAudioProcessor tproc;
        tproc.loadKit (0);
        tproc.clearSteps (0);
        const auto ts = tproc.readTrack (0);
        const bool before = tproc.stepHit (0, ts, 2);
        tproc.setStep (0, 2, ! before);
        const bool flipped = tproc.stepHit (0, ts, 2) != before;
        tproc.setStep (0, 2, ! before); // même valeur : rien ne change
        const bool stable = tproc.stepHit (0, ts, 2) != before;
        tproc.setStep (0, 2, before);
        check (flipped && stable && tproc.flips[0].load() == 0, "pas cliquables : poser / retirer un coup");
    }
    {
        // Export MIDI : 4 mesures, toutes les notes fermées
        proc.loadKit (7); // FREETEKNO
        const auto f = proc.exportMidiClip();
        juce::MidiFile mf;
        juce::FileInputStream in (f);
        const bool read = in.openedOk() && mf.readFrom (in);
        int ons = 0, unmatched = 0;
        if (read && mf.getNumTracks() > 0)
            for (auto* e : *mf.getTrack (0))
                if (e->message.isNoteOn())
                {
                    ++ons;
                    unmatched += e->noteOffObject == nullptr ? 1 : 0;
                }
        check (read && ons > 100 && unmatched == 0, "export MIDI " + f.getFileName() + " : " + juce::String (ons) + " notes, " + juce::String (unmatched) + " sans note off");
    }
    {
        // État : sauvegarde / rechargement
        proc.diceStyle (gabber);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        EuclideAudioProcessor copy;
        copy.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = copy.getKitName() == proc.getKitName();
        for (auto* p : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                same = same && std::abs (rp->getValue() - copy.apvts.getParameter (rp->getParameterID())->getValue()) < 1.0e-5f;
        check (same, "etat sauvegarde / recharge (" + proc.getKitName() + ")");
    }

    // 3. Dés et kits ----------------------------------------------------------------
    for (int st = 0; st < numStyles; ++st)
    {
        bool ok = true;
        for (int k = 0; k < 5; ++k)
        {
            proc.diceStyle (st);
            auto run = play (proc, ph, 2);
            ok = ok && allFinite (run.audio) && rmsDb (run.audio) > -40.0 && run.audio.getMagnitude (0, run.audio.getNumSamples()) <= 1.0f;
        }
        check (ok, "dice " + styleNames()[st] + " x5 (dernier : " + proc.getKitName() + ")");
    }

    const auto& list = kits();
    const double barsPerKit = 2.0;
    juce::AudioBuffer<float> all;
    bool kitsOk = true;
    for (int k = 0; k < (int) list.size(); ++k)
    {
        proc.loadKit (k);
        ph.bpm = list[(size_t) k].style == tekno ? 175.0 : (list[(size_t) k].style == hardcore ? 165.0 : 185.0);
        auto run = play (proc, ph, barsPerKit);
        const double lvl = rmsDb (run.audio);
        const float pk = run.audio.getMagnitude (0, run.audio.getNumSamples());
        const bool ok = allFinite (run.audio) && lvl > -35.0 && pk <= 1.0f && run.noteOffs == (int) run.hits.size();
        kitsOk = kitsOk && ok;
        std::map<int, int> perNote;
        for (auto& h : run.hits)
            ++perNote[h.note];
        std::cout << "  " << juce::String (list[(size_t) k].name).paddedRight (' ', 16) << " " << (int) ph.bpm << " BPM  RMS "
                  << juce::String (lvl, 1) << " dB, crete " << juce::String (juce::Decibels::gainToDecibels (pk), 1) << " dBFS, "
                  << (int) run.hits.size() << " coups" << (ok ? "" : "  <-- ECHEC") << "\n";
        const int offset = all.getNumSamples();
        all.setSize (2, offset + run.audio.getNumSamples(), true, true);
        for (int c = 0; c < 2; ++c)
            all.copyFrom (c, offset, run.audio, c, 0, run.audio.getNumSamples());
    }
    ph.bpm = 170.0;
    check (kitsOk, juce::String ((int) list.size()) + " kits audibles, finis, sans ecretage, MIDI propre");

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
            proc.loadKit (a + 2 < argc ? juce::String (argv[a + 2]).getIntValue() : 0);
            play (proc, ph, 0.3);
            ph.playing = true;
            ph.ppq = 1.25;
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            proc.processBlock (buf, midi);
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
            const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (cwd.getChildFile (argv[a + 1]));
            os.setPosition (0);
            os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        }

    std::cout << (failures == 0 ? "TESTS EUCLIDE OK" : "ECHECS EUCLIDE") << "\n";
    return failures == 0 ? 0 : 2;
}
