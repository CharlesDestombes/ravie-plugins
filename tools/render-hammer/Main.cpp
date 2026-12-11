// Outil de dev HAMMER :
//   HammerRender presets <out.wav>              : une frappe de chaque preset d'usine, à la suite
//   HammerRender loop <out.wav> <preset> [bpm]  : 4 mesures de kick 4/4 avec un preset
//   HammerRender ui <capture.png> [preset]      : capture de l'interface
//   HammerRender stress                         : réglages extrêmes, vérifie l'absence de NaN / explosion
//   HammerRender hit <out.wav> <preset> [id=valeur ...] : une frappe d'un preset modifié

#include <ravie/KeyLink.h>
#include "PluginProcessor.h"
#include "Presets.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
constexpr double sr = 48000.0;
constexpr int blockSize = 256;

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

/** Rend `seconds` secondes, avec des notes aux positions données (en échantillons). */
juce::AudioBuffer<float> renderHits (HammerAudioProcessor& proc, double seconds, const std::vector<int>& hits, int note = 36,
                                     float velocity = 1.0f)
{
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total), block (2, blockSize);
    for (int pos = 0; pos < total; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, total - pos);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer midi;
        for (int h : hits)
            if (h >= pos && h < pos + n)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, velocity), h - pos);
        proc.processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);
    }
    return out;
}

int findPreset (const juce::String& name)
{
    const auto& presets = hammer::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        if (name.equalsIgnoreCase (presets[i].name))
            return (int) i;
    return juce::jlimit (0, (int) presets.size() - 1, name.getIntValue());
}

/** Fréquence fondamentale estimée par passages à zéro sur une fenêtre. */
float estimateHz (const float* x, int n)
{
    int crossings = 0;
    for (int i = 1; i < n; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            ++crossings;
    return (float) crossings / ((float) n / (float) sr);
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const juce::String mode = argc > 1 ? argv[1] : "";

    HammerAudioProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, blockSize);
    proc.prepareToPlay (sr, blockSize);

    if (mode == "presets" && argc > 2)
    {
        const auto& presets = hammer::factoryPresets();
        juce::AudioBuffer<float> all (2, 0);
        for (size_t i = 0; i < presets.size(); ++i)
        {
            proc.loadFactoryPreset ((int) i);
            const auto p = proc.readParams();
            auto hit = renderHits (proc, p.totalLengthMs() * 0.001 + 0.25, { 0 });

            const float peak = hit.getMagnitude (0, 0, hit.getNumSamples());
            const int tailStart = (int) ((p.attackMs + p.holdMs) * 0.001 * sr);
            const float tailHz = estimateHz (hit.getReadPointer (0) + tailStart, (int) (0.08 * sr));
            bool finite = true;
            for (int s = 0; s < hit.getNumSamples(); ++s)
                finite = finite && std::isfinite (hit.getSample (0, s));
            std::cout << juce::String (presets[i].name).paddedRight (' ', 16) << " len " << juce::roundToInt (p.totalLengthMs())
                      << " ms, peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dBFS, tail ~"
                      << juce::roundToInt (tailHz) << " Hz" << (finite ? "" : "  !! NaN") << "\n";

            const int start = all.getNumSamples();
            all.setSize (2, start + hit.getNumSamples(), true, true);
            for (int ch = 0; ch < 2; ++ch)
                all.copyFrom (ch, start, hit, ch, 0, hit.getNumSamples());
        }
        return writeWav (cwd.getChildFile (argv[2]), all) ? 0 : 1;
    }

    if (mode == "loop" && argc > 3)
    {
        proc.loadFactoryPreset (findPreset (argv[3]));
        const double bpm = argc > 4 ? std::atof (argv[4]) : 180.0;
        for (int a = 5; a < argc; ++a) // réglages en plus : id=valeur
        {
            const juce::String kv (argv[a]);
            if (auto* q = proc.apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false)))
                q->setValueNotifyingHost (q->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        }
        proc.prepareToPlay (sr, blockSize);
        const int beat = (int) (60.0 / bpm * sr);
        std::vector<int> hits;
        for (int b = 0; b < 16; ++b)
            hits.push_back (b * beat);
        auto out = renderHits (proc, 16 * 60.0 / bpm + 0.5, hits);
        std::cout << "loop peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())) << " dBFS\n";
        return writeWav (cwd.getChildFile (argv[2]), out) ? 0 : 1;
    }

    if (mode == "hit" && argc > 3)
    {
        proc.loadFactoryPreset (findPreset (argv[3]));
        std::vector<std::pair<juce::String, float>> values;
        for (auto* p : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                values.emplace_back (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
        for (int a = 4; a < argc; ++a)
        {
            const juce::String kv (argv[a]);
            for (auto& [id, v] : values)
                if (id == kv.upToFirstOccurrenceOf ("=", false, false))
                    v = kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
        hammer::applyValues (proc.apvts, values);
        auto out = renderHits (proc, proc.readParams().totalLengthMs() * 0.001 + 0.1, { 0 });
        return writeWav (cwd.getChildFile (argv[2]), out) ? 0 : 1;
    }

    if (mode == "tests")
    {
        int failures = 0;
        auto check = [&] (bool ok, const juce::String& what) { failures += ok ? 0 : 1; std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n"; };
        auto set = [&] (HammerAudioProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        auto rms = [] (const juce::AudioBuffer<float>& b, double from, double to) { return b.getRMSLevel (0, (int) (from * sr), (int) ((to - from) * sr)); };
        auto finite = [] (const juce::AudioBuffer<float>& b) { for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (0, i))) return false; return true; };

        // Rumble : de l'énergie grave longtemps après la fin du kick
        {
            proc.loadFactoryPreset (0);
            set (proc, "tail", 300.0f);
            const auto dry = renderHits (proc, 2.0, { 0 });
            set (proc, "rumble", 0.6f);
            proc.prepareToPlay (sr, blockSize);
            const auto wet = renderHits (proc, 2.0, { 0 });
            const float a = juce::Decibels::gainToDecibels (rms (dry, 0.7, 1.4) + 1.0e-9f), b = juce::Decibels::gainToDecibels (rms (wet, 0.7, 1.4));
            check (b > a + 30.0f && b > -40.0f && finite (wet), "rumble : queue apres le kick " + juce::String (a, 1) + " dB -> " + juce::String (b, 1) + " dB");
            // creusé pendant l'attaque : le rumble ne doit pas ajouter de crête
            const float pa = dry.getMagnitude (0, 0, (int) (0.05 * sr)), pb = wet.getMagnitude (0, 0, (int) (0.05 * sr));
            check (pb < pa * 1.1f, "rumble creuse sous l'attaque : crete " + juce::String (pa, 3) + " -> " + juce::String (pb, 3));
        }
        // Couche de transitoire : un clic de bruit importé + passage par l'état
        {
            proc.loadFactoryPreset (0);
            auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("hammer_layer_test.wav");
            juce::AudioBuffer<float> click (1, (int) (0.02 * sr));
            juce::Random r (7);
            for (int i = 0; i < click.getNumSamples(); ++i)
                click.setSample (0, i, (r.nextFloat() * 2.0f - 1.0f) * (1.0f - (float) i / (float) click.getNumSamples()));
            {
                juce::WavAudioFormat wav;
                tmp.deleteFile();
                std::unique_ptr<juce::OutputStream> st (tmp.createOutputStream());
                auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (24));
                w->writeFromAudioSampleBuffer (click, 0, click.getNumSamples());
            }
            set (proc, "click", 0.0f);
            set (proc, "tone", 2000.0f);
            const auto base = renderHits (proc, 0.3, { 0 });
            const bool loaded = proc.loadLayerFile (tmp);
            set (proc, "tlevel", 1.0f);
            const auto layered = renderHits (proc, 0.3, { 0 });
            // énergie haute fréquence : différence premier ordre
            auto hf = [] (const juce::AudioBuffer<float>& b) { double e = 0; for (int i = 1; i < (int) (0.02 * sr); ++i) { const double d = b.getSample (0, i) - b.getSample (0, i - 1); e += d * d; } return e; };
            check (loaded && hf (layered) > hf (base) * 3.0, "couche importee : energie aigue x" + juce::String (hf (layered) / juce::jmax (1.0e-12, hf (base)), 1));
            juce::MemoryBlock st;
            proc.getStateInformation (st);
            HammerAudioProcessor other;
            other.setStateInformation (st.getData(), (int) st.getSize());
            check (other.getLayerName() == "hammer_layer_test", "sample sauve dans l'etat (preset partageable) : " + other.getLayerName());
            proc.clearLayer();
            tmp.deleteFile();
        }
        // Export WAV
        {
            proc.loadFactoryPreset (2);
            const auto f = proc.renderKickToFile();
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
            const double len = rd != nullptr ? (double) rd->lengthInSamples / rd->sampleRate : 0.0;
            float hi = 0;
            if (rd != nullptr)
            {
                juce::AudioBuffer<float> b ((int) rd->numChannels, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                hi = b.getMagnitude (0, b.getNumSamples());
            }
            check (rd != nullptr && len > 0.2 && hi > 0.3f, "export WAV : " + f.getFileName() + ", " + juce::String (len, 2) + " s, crete " + juce::String (hi, 2));
        }
        // Dé par style + nouveaux types de distorsion
        for (int style = 0; style < 4; ++style)
        {
            proc.randomizeStyle (style);
            proc.prepareToPlay (sr, blockSize);
            const auto hit = renderHits (proc, proc.readParams().totalLengthMs() * 0.001 + 0.2, { 0 });
            const float peak = hit.getMagnitude (0, 0, hit.getNumSamples());
            check (finite (hit) && peak > 0.2f && peak < 0.97f, proc.getPresetName() + " : crete " + juce::String (peak, 2) + ", type "
                                                                   + HammerAudioProcessor::typeChoices[(int) proc.apvts.getRawParameterValue ("dtype")->load()]);
        }
        for (int t : { 4, 5 })
        {
            proc.loadFactoryPreset (0);
            set (proc, "dtype", (float) t);
            const auto hit = renderHits (proc, 0.5, { 0 });
            check (finite (hit) && hit.getMagnitude (0, 0, hit.getNumSamples()) > 0.2f, "distorsion " + HammerAudioProcessor::typeChoices[t]);
        }
        // VELO : la vélocité change le volume, malgré la distorsion
        {
            proc.loadFactoryPreset (0);
            set (proc, "velsens", 1.0f);
            proc.prepareToPlay (sr, blockSize);
            const auto loud = renderHits (proc, 0.4, { 0 }, 36, 1.0f);
            proc.prepareToPlay (sr, blockSize);
            const auto soft = renderHits (proc, 0.4, { 0 }, 36, 0.5f);
            const float d = juce::Decibels::gainToDecibels (rms (soft, 0.0, 0.3) / rms (loud, 0.0, 0.3));
            check (d < -4.0f && d > -8.0f, "VELO 100 % : velocite 64 = " + juce::String (d, 1) + " dB (attendu ~-6)");
        }
        // RMB DUCK : règle le creusement du rumble sous le kick, même sans BASS
        {
            auto underKick = [&] (float duck)
            {
                proc.loadFactoryPreset (0);
                set (proc, "rumble", 0.8f);
                set (proc, "rduck", duck);
                proc.prepareToPlay (sr, blockSize);
                const auto out = renderHits (proc, 3.0, { 0, (int) (0.5 * sr), (int) (1.0 * sr), (int) (1.5 * sr) });
                proc.prepareToPlay (sr, blockSize);
                set (proc, "rumble", 0.0f);
                const auto dry = renderHits (proc, 3.0, { 0, (int) (0.5 * sr), (int) (1.0 * sr), (int) (1.5 * sr) });
                juce::AudioBuffer<float> diff (dry);
                diff.addFrom (0, 0, out, 0, 0, out.getNumSamples(), -1.0f);
                return diff.getRMSLevel (0, (int) (1.5 * sr + 0.01 * sr), (int) (0.15 * sr)); // rumble pendant le kick
            };
            const float full = underKick (1.0f), none = underKick (0.0f);
            check (none > full * 3.0f, "RMB DUCK sans BASS : rumble sous le kick x" + juce::String (none / juce::jmax (1.0e-6f, full), 1) + " entre 100 % et 0 %");
        }
        // KEY LINK : la note d'Anthem est suivie même avec KEY TRACK sur OFF
        {
            proc.loadFactoryPreset (0);
            set (proc, "keytrack", 0.0f);
            set (proc, "link", 1.0f);
            set (proc, "drive", 0.0f);
            set (proc, "smash", 0.0f);
            set (proc, "amount", 0.0f);
            set (proc, "pstart", 0.0f);
            set (proc, "tdrop", 0.0f);
            ravie::keylink::publish (7, 0); // sol
            proc.prepareToPlay (sr, blockSize);
            const auto hit = renderHits (proc, 0.4, { 0 }, 36);
            const float hz = estimateHz (hit.getReadPointer (0, (int) (0.05 * sr)), (int) (0.2 * sr));
            check (std::abs (hz - 49.0f) < 4.0f, "KEY LINK avec KEY TRACK OFF : " + juce::String (hz, 1) + " Hz (sol1 = 49 Hz)");
            set (proc, "link", 0.0f);
        }
        // TAIL par défaut : à 150 BPM, le kick INIT laisse un creux avant le suivant
        {
            proc.loadFactoryPreset (0);
            proc.prepareToPlay (sr, blockSize);
            const int beat = (int) (0.4 * sr);
            const auto out = renderHits (proc, 1.2, { 0, beat, 2 * beat });
            const float gap = out.getMagnitude (0, 2 * beat - (int) (0.02 * sr), (int) (0.015 * sr));
            check (gap < 0.1f, "INIT a 150 BPM : niveau juste avant le kick suivant " + juce::String (juce::Decibels::gainToDecibels (gap + 1.0e-9f), 1) + " dBFS");
        }
        std::cout << (failures == 0 ? "TESTS HAMMER OK" : "ECHECS HAMMER") << "\n";
        return failures == 0 ? 0 : 3;
    }

    if (mode == "ui" && argc > 2)
    {
        if (argc > 3)
            proc.loadFactoryPreset (findPreset (argv[3]));
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        renderHits (proc, 0.12, { 0 }); // une frappe : la tête de lecture apparaît
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto png = cwd.getChildFile (argv[2]);
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (image, os);
        std::cout << "UI: " << png.getFullPathName() << "\n";
        return 0;
    }

    if (mode == "stress")
    {
        // Toutes les combinaisons extrêmes des réglages les plus risqués
        int failures = 0;
        for (int type = 0; type < 4; ++type)
            for (float drive : { 0.0f, 1.0f })
                for (float pstart : { 0.0f, 72.0f })
                    for (float ptime : { 2.0f, 300.0f })
                        for (float crush : { 0.0f, 1.0f })
                        {
                            hammer::applyValues (proc.apvts, { { "dtype", (float) type }, { "drive", drive }, { "amount", 1.0f },
                                                               { "bite", 1.0f }, { "bfreq", 4000.0f }, { "pstart", pstart },
                                                               { "ptime", ptime }, { "crush", crush }, { "attack", 0.0f },
                                                               { "tail", 20.0f }, { "hold", 0.0f }, { "output", 6.0f },
                                                               { "clip", 0.0f }, { "click", 1.0f }, { "wave", 1.0f } });
                            // Rafale de notes très rapprochées (retrigger) + toutes les hauteurs
                            std::vector<int> hits;
                            for (int k = 0; k < 40; ++k)
                                hits.push_back (k * 37);
                            auto out = renderHits (proc, 0.3, hits, 127, 1.0f);
                            const float peak = out.getMagnitude (0, out.getNumSamples());
                            if (! std::isfinite (peak) || peak > 4.0f)
                            {
                                ++failures;
                                std::cout << "FAIL type " << type << " drive " << drive << " peak " << peak << "\n";
                            }
                        }
        std::cout << (failures == 0 ? "stress OK" : "stress FAILED") << "\n";
        return failures == 0 ? 0 : 2;
    }

    std::cerr << "Usage: HammerRender presets|loop|ui|stress ...\n";
    return 1;
}
