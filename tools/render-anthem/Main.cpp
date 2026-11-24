// AnthemRender <sortie.wav> [--ui capture.png]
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
    setP ("swing", 0.16f);
    setP ("strum", 10.0f);
    setP ("human", 0.3f);

    // 2e passage : sortie complète (accords + arpège) pour le rendu audio
    setP ("outmode", 2.0f);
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
