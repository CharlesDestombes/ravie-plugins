// AnthemRender <sortie.wav> [--ui capture.png] [--preset N]
// Joue 8 mesures (138 BPM), affiche les accords réellement envoyés en MIDI et rend l'audio du synthé.

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <map>
#include <set>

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
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    constexpr double sr = 48000.0, bpm = 138.0;
    constexpr int block = 256;
    const int total = (int) (8 * 4 * 60.0 / bpm * sr);

    AnthemAudioProcessor proc;
    FakePlayHead ph;
    proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);

    // 1er passage : accords seuls (sortie CHORDS) pour vérifier la grille ; 2e passage : rendu complet
    auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    setP ("outmode", 0.0f);
    juce::AudioBuffer<float> out (2, total), buf (2, block);
    std::map<int, std::set<int>> notesPerBar; // notes d'accords (hors arpège) par mesure
    int noteOns = 0, noteOffs = 0;
    std::set<int> held;
    float peak = 0.0f;

    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        ph.ppq = pos / sr * bpm / 60.0;
        buf.setSize (2, n, false, false, true);
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn())
            {
                ++noteOns;
                held.insert (m.getNoteNumber());
                const double q = ph.ppq + meta.samplePosition * bpm / 60.0 / sr;
                notesPerBar[(int) std::floor (q / 4.0 + 1.0e-6)].insert (m.getNoteNumber() % 12);
            }
            if (m.isNoteOff())
            {
                ++noteOffs;
                held.erase (m.getNoteNumber());
            }
        }
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, n);
        peak = juce::jmax (peak, buf.getMagnitude (0, n));
    }

    // Tests des nouveautés : swing, strum, lift, export MIDI
    struct On { double q; int note, vel; };
    auto collect = [&] (int bars)
    {
        std::vector<On> ons;
        proc.prepareToPlay (sr, block);
        const int len = (int) (bars * 4 * 60.0 / bpm * sr);
        for (int pos = 0; pos < len; pos += block)
        {
            ph.ppq = pos / sr * bpm / 60.0;
            buf.setSize (2, block, false, false, true);
            juce::MidiBuffer midi;
            proc.processBlock (buf, midi);
            for (const auto meta : midi)
                if (meta.getMessage().isNoteOn())
                    ons.push_back ({ ph.ppq + meta.samplePosition * bpm / 60.0 / sr, meta.getMessage().getNoteNumber(), meta.getMessage().getVelocity() });
        }
        return ons;
    };
    int failures = 0;
    {
        setP ("outmode", 1.0f); // arpège seul, 1/16
        setP ("bass", 0.0f);
        setP ("swing", 0.32f);  // 66 %
        double maxOffDelay = 0.0, maxOnDelay = 0.0;
        for (auto& o : collect (2))
        {
            const double step = o.q * 4.0, frac = step - std::floor (step + 1.0e-6);
            const bool odd = ((long long) std::floor (step + 1.0e-6)) % 2 == 1;
            (odd ? maxOffDelay : maxOnDelay) = std::max (odd ? maxOffDelay : maxOnDelay, frac);
        }
        // la 2e double de chaque paire doit arriver 0.32 * 0.25 = 0.08 noire plus tard (soit 0.32 pas)
        const bool ok = std::abs (maxOffDelay - 0.32) < 0.03 && maxOnDelay < 0.03;
        failures += ok ? 0 : 1;
        std::cout << "swing 66 % : retard des contretemps " << maxOffDelay << " pas (attendu 0.32), temps " << maxOnDelay << (ok ? "  OK" : "  ECHEC") << "\n";
        setP ("swing", 0.0f);
    }
    {
        setP ("outmode", 0.0f);
        setP ("strum", 40.0f);
        const auto ons = collect (1);
        // premier accord : notes jouées l'une après l'autre
        std::vector<double> firstChord;
        for (auto& o : ons)
            if (! ons.empty() && o.q < ons.front().q + 0.3) firstChord.push_back (o.q);
        const double spreadMs = firstChord.size() > 1 ? (firstChord.back() - firstChord.front()) * 60000.0 / bpm : 0.0;
        const double expected = 40.0 * (double) (firstChord.size() - 1);
        const bool ok = std::abs (spreadMs - expected) < 6.0;
        failures += ok ? 0 : 1;
        std::cout << "strum 40 ms : " << firstChord.size() << " notes etalees sur " << spreadMs << " ms (attendu " << expected << ")" << (ok ? "  OK" : "  ECHEC") << "\n";
        setP ("strum", 0.0f);
    }
    {
        const auto base = collect (1);
        setP ("lift", 2.0f);
        const auto lifted = collect (1);
        setP ("lift", 0.0f);
        const bool ok = ! base.empty() && base.size() == lifted.size() && lifted.front().note == base.front().note + 2;
        failures += ok ? 0 : 1;
        std::cout << "lift +2 : " << base.front().note << " -> " << lifted.front().note << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        setP ("outmode", 2.0f);
        setP ("bass", 1.0f);
        const auto f = proc.exportMidiClip();
        juce::MidiFile mf;
        juce::FileInputStream in (f);
        const bool read = in.openedOk() && mf.readFrom (in);
        int ons = 0, unmatched = 0;
        double lastTick = 0.0;
        if (read && mf.getNumTracks() > 0)
            for (auto* e : *mf.getTrack (0))
                if (e->message.isNoteOn())
                {
                    ++ons;
                    if (e->noteOffObject == nullptr)
                    {
                        ++unmatched;
                        std::cout << "   sans note off : note " << e->message.getNoteNumber() << " a " << e->message.getTimeStamp() / 960.0 << "\n";
                    }
                    lastTick = std::max (lastTick, e->message.getTimeStamp());
                }
        if (unmatched > 0)
            for (auto* e : *mf.getTrack (0))
                if (e->message.isNoteOnOrOff() && e->message.getNoteNumber() == 81)
                    std::cout << "      81 " << (e->message.isNoteOn() ? "on " : "off ") << e->message.getTimeStamp() / 960.0 << "\n";
        const bool ok = read && ons > 50 && unmatched == 0 && lastTick < 16 * 960 - 1;
        failures += ok ? 0 : 1;
        std::cout << "export MIDI : " << f.getFileName() << ", " << ons << " notes, " << unmatched << " sans note off, fin a "
                  << lastTick / 960.0 << " noires" << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    int presetArg = -1;
    for (int a = 2; a + 1 < argc; ++a)
        if (juce::String (argv[a]) == "--preset")
            presetArg = juce::String (argv[a + 1]).getIntValue();
    if (presetArg >= 0)
    {
        proc.loadFactoryPreset (presetArg);
        std::cout << "reglage d'usine : " << AnthemAudioProcessor::factoryPresets()[(size_t) presetArg].name << "\n";
    }
    else
    {
    setP ("swing", 0.16f);
    setP ("strum", 10.0f);
    setP ("human", 0.3f);

    // 2e passage : sortie complète (accords + arpège) pour le rendu audio
    setP ("outmode", 2.0f);
    }
    proc.prepareToPlay (sr, block);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        ph.ppq = pos / sr * bpm / 60.0;
        buf.setSize (2, n, false, false, true);
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, n);
        peak = juce::jmax (peak, buf.getMagnitude (0, n));
    }

    const auto& names = anthem::keyNames();
    for (auto& [bar, pcs] : notesPerBar)
    {
        std::cout << "mesure " << bar + 1 << " : ";
        for (int pc : pcs)
            std::cout << names[pc] << " ";
        std::cout << "\n";
    }
    std::cout << "note on " << noteOns << ", note off " << noteOffs << ", notes encore tenues " << held.size()
              << ", peak " << juce::Decibels::gainToDecibels (peak) << " dBFS\n";

    juce::WavAudioFormat wav;
    auto file = cwd.getChildFile (argv[1]);
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> st (file.createOutputStream().release());
    auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    w->writeFromAudioSampleBuffer (out, 0, total);
    w.reset();

    // Tests des ajouts de décembre 2026 (après le rendu : ils changent l'enchaînement des accords)
    for (auto* p : proc.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    {
        setP ("outmode", 0.0f);
        setP ("bass", 0.0f);
        setP ("ctype", 6.0f); // 9TH
        const auto ons = collect (1);
        int first = 0;
        for (auto& o : ons)
            first += std::abs (o.q - ons.front().q) < 0.01 ? 1 : 0;
        const bool ok = first == 5;
        failures += ok ? 0 : 1;
        std::cout << "accord 9TH : " << first << " notes (attendu 5)" << (ok ? "  OK" : "  ECHEC") << "\n";
        setP ("ctype", 0.0f);
    }
    {
        setP ("outmode", 1.0f);
        setP ("arpmode", 5.0f); // PEDAL
        setP ("arpoct", 1.0f);
        const auto ons = collect (1);
        bool ok = ons.size() >= 8;
        for (size_t k = 0; ok && k + 2 < 8; k += 2)
            ok = ons[k].note == ons[0].note && ons[k + 1].note > ons[0].note;
        failures += ok ? 0 : 1;
        std::cout << "arp PEDAL : note grave une fois sur deux" << (ok ? "  OK" : "  ECHEC") << "\n";
        setP ("arpmode", 6.0f); // OUT-IN
        const auto io = collect (1);
        ok = io.size() >= 3 && io[1].note > io[2].note && io[2].note > io[0].note;
        failures += ok ? 0 : 1;
        std::cout << "arp OUT-IN : " << (io.size() >= 3 ? io[0].note : 0) << " " << (io.size() >= 3 ? io[1].note : 0) << " "
                  << (io.size() >= 3 ? io[2].note : 0) << (ok ? "  OK" : "  ECHEC") << "\n";
        setP ("arpmode", 0.0f);
        setP ("arpoct", 2.0f);
    }
    {
        // TRANCE GATE 8THS à 100 % : une double-croche sur deux est quasi muette
        auto energy = [&] (int gate)
        {
            setP ("outmode", 0.0f);
            setP ("rhythm", 0.0f);
            setP ("gate", (float) gate);
            proc.prepareToPlay (sr, block);
            std::array<double, 2> e {};
            const int len = (int) (2 * 4 * 60.0 / bpm * sr);
            for (int pos = 0; pos < len; pos += block)
            {
                ph.ppq = pos / sr * bpm / 60.0;
                buf.setSize (2, block, false, false, true);
                juce::MidiBuffer midi;
                proc.processBlock (buf, midi);
                for (int i = 0; i < block; ++i)
                {
                    const double q = ph.ppq + i * bpm / 60.0 / sr;
                    if (q < 1.0)
                        continue; // laisse l'attaque passer
                    const int step = (int) std::floor (q * 4.0) & 1;
                    const double frac = q * 4.0 - std::floor (q * 4.0);
                    if (frac > 0.1 && frac < 0.5)
                        e[(size_t) step] += (double) buf.getSample (0, i) * buf.getSample (0, i);
                }
            }
            return e;
        };
        const auto off = energy (0), on = energy (2);
        setP ("gate", 0.0f);
        setP ("rhythm", 1.0f);
        const bool ok = on[1] < off[1] * 0.01 && on[0] > off[0] * 0.5;
        failures += ok ? 0 : 1;
        std::cout << "trance gate 8THS : contretemps " << juce::Decibels::gainToDecibels ((float) std::sqrt (on[1] / (off[1] + 1e-12)))
                  << " dB, temps " << juce::Decibels::gainToDecibels ((float) std::sqrt (on[0] / (off[0] + 1e-12))) << " dB" << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        // Réglage d'usine : la tonalité de l'utilisateur ne bouge pas, CUSTOM reste à sa place
        setP ("key", 2.0f);
        proc.loadFactoryPreset (1);
        const bool ok = (int) proc.apvts.getRawParameterValue ("key")->load() == 2 && (int) proc.apvts.getRawParameterValue ("gate")->load() == 5
                        && juce::String (anthem::progressions()[(size_t) anthem::customProgressionIndex()].name) == "CUSTOM";
        failures += ok ? 0 : 1;
        std::cout << "reglage d'usine (tonalite gardee, CUSTOM en 10e)" << (ok ? "  OK" : "  ECHEC") << "\n";
        // retour aux valeurs par défaut
        for (auto* p : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                rp->setValueNotifyingHost (rp->getDefaultValue());
    }


    // DETUNE TYPE : régulier, les battements entre scies se répètent (l'enveloppe revient à l'identique) ; JP, non.
    {
        float repeat[2] {};
        for (int k = 0; k < 2; ++k)
        {
            anthem::SuperSaw s;
            s.prepare (sr);
            s.setParams (1.0f, 1.0f);
            s.setDetune (0.5f);
            s.setSpread (k == 0 ? ravie::dsp::SawSpread::classic : ravie::dsp::SawSpread::jp);
            s.noteOn (69, 1.0f);
            std::vector<double> env; // niveau par tranches de 5 ms (au moins deux périodes de la note)
            double sum = 0.0;
            for (int i = 0; i < (int) (9.0 * sr); ++i)
            {
                float l, r;
                s.render (l, r);
                sum += (double) (l + r) * (l + r);
                if (i % 240 == 239)
                {
                    if (i > (int) (3.0 * sr))
                        env.push_back (std::sqrt (sum));
                    sum = 0.0;
                }
            }
            double mean = 0.0;
            for (double e : env)
                mean += e / (double) env.size();
            for (size_t lag = 60; lag < 400; ++lag) // 0,3 à 2 s
            {
                double xy = 0.0, xx = 0.0, yy = 0.0;
                for (size_t i = 0; i + lag < env.size(); ++i)
                {
                    const double a = env[i] - mean, b = env[i + lag] - mean;
                    xy += a * b;
                    xx += a * a;
                    yy += b * b;
                }
                repeat[k] = juce::jmax (repeat[k], (float) (xy / std::sqrt (xx * yy)));
            }
        }
        const bool ok = repeat[0] > 0.85f && repeat[1] < 0.8f;
        failures += ok ? 0 : 1;
        std::cout << "DETUNE TYPE : repetition des battements CLASSIC " << repeat[0] << ", JP " << repeat[1] << (ok ? "  OK" : "  ECHEC") << "\n";
    }

    if (argc > 3 && juce::String (argv[2]) == "--ui")
    {
        ph.ppq = 4.6;
        buf.setSize (2, block, false, false, true);
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (cwd.getChildFile (argv[3]));
        os.setPosition (0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    std::cout << (failures == 0 ? "TESTS ANTHEM OK" : "ECHECS ANTHEM") << "\n";
    return std::isfinite (peak) && peak < 4.0f && failures == 0 ? 0 : 2;
}
