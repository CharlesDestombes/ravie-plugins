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
    return std::isfinite (peak) && peak < 4.0f ? 0 : 2;
}
