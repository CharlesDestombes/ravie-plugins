// VerdictRender <dossier de sortie>
//  1. Étalonnage : sinus 997 Hz stéréo à -6.02 dBFS -> doit lire -6.02 LUFS (BS.1770)
//  2. True peak : sinus fs/4 déphasé de 45° (crêtes d'échantillons à -3 dB) -> ~0 dBTP
//  3. Export : en mode non temps réel, la sortie doit être identique à l'entrée
//  4. Mix de test + référence -> captures des 6 onglets

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>

#include <iostream>
#include <random>

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (150.0);
        info.setPpqPosition (ppq);
        info.setIsPlaying (playing);
        return info;
    }
};

constexpr double sr = 48000.0;
constexpr int block = 512;

void run (VerdictAudioProcessor& p, FakePlayHead& ph, const juce::AudioBuffer<float>& in, juce::AudioBuffer<float>* out = nullptr)
{
    juce::AudioBuffer<float> b (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < in.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, in.getNumSamples() - pos);
        ph.ppq = pos / sr * 150.0 / 60.0;
        b.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            b.copyFrom (c, 0, in, c, pos, n);
        p.processBlock (b, midi);
        if (out != nullptr)
            for (int c = 0; c < 2; ++c)
                out->copyFrom (c, pos, b, c, 0, n);
    }
}

/** "Mix" de test : kick, basse, nappe, charley ; brightness règle l'aigu, width la largeur. */
juce::AudioBuffer<float> makeMix (double seconds, float brightness, float width, float gain)
{
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> b (2, total);
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const double beat = 60.0 / 150.0 * sr;
    double ph[6] = {};
    float hpState = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        const double tb = std::fmod (i, beat) / sr;
        const float kick = (float) (std::sin (2 * juce::MathConstants<double>::pi * (50 + 150 * std::exp (-tb * 30)) * tb) * std::exp (-tb * 6));
        ph[0] += 55.0 / sr; ph[0] -= std::floor (ph[0]);
        const float bass = (float) (2 * ph[0] - 1) * 0.25f * (float) (tb > 0.12 ? 1.0 : tb / 0.12);
        float padL = 0, padR = 0;
        const double notes[] = { 220, 261.6, 329.6, 440 };
        for (int k = 0; k < 4; ++k)
        {
            ph[1 + k] += notes[k] / sr * (1.0 + 0.002 * k); ph[1 + k] -= std::floor (ph[1 + k]);
            const float s = (float) (2 * ph[1 + k] - 1) * 0.05f;
            padL += s * (k % 2 ? 1 - width : 1);
            padR += s * (k % 2 ? 1 : 1 - width);
        }
        const float n = u (rng);
        const float hat = (n - hpState) * (float) std::exp (-std::fmod (i, beat / 2) / sr * 40) * 0.15f * brightness;
        hpState = n;
        b.setSample (0, i, (kick * 0.6f + bass + padL + hat) * gain);
        b.setSample (1, i, (kick * 0.6f + bass + padR + hat) * gain);
    }
    return b;
}

void snapshotPages (VerdictAudioProcessor& p, const juce::File& dir)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* editor = &dynamic_cast<ravie::ui::EditorShell<VerdictAudioProcessorEditor>*> (ed.get())->getInner();
    const char* names[] = { "compare", "spectrum", "loudness", "stereo", "systems", "report" };
    for (int i = 0; i < 6; ++i)
    {
        editor->showPage (i);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (250);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto f = dir.getChildFile (juce::String ("verdict_") + names[i] + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    dir.createDirectory();
    int failures = 0;

    // 1. Étalonnage loudness
    {
        VerdictAudioProcessor p;
        FakePlayHead ph;
        p.setPlayHead (&ph);
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        juce::AudioBuffer<float> sine (2, (int) (10 * sr));
        for (int i = 0; i < sine.getNumSamples(); ++i)
        {
            const float s = 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 997.0 * i / sr);
            sine.setSample (0, i, s);
            sine.setSample (1, i, s);
        }
        run (p, ph, sine);
        const float l = p.integrated.load();
        const bool ok = std::abs (l + 6.02f) < 0.1f;
        failures += ok ? 0 : 1;
        std::cout << "1. sinus 997 Hz -6.02 dBFS : integre " << l << " LUFS, LRA " << p.lra.load() << (ok ? "  OK" : "  ECHEC") << "\n";
    }

    // 2. True peak
    {
        VerdictAudioProcessor p;
        FakePlayHead ph;
        p.setPlayHead (&ph);
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        juce::AudioBuffer<float> s (2, (int) sr);
        for (int i = 0; i < s.getNumSamples(); ++i)
        {
            const float v = (float) std::sin (2 * juce::MathConstants<double>::pi * 12000.0 * i / sr + juce::MathConstants<double>::pi / 4);
            s.setSample (0, i, v);
            s.setSample (1, i, v);
        }
        run (p, ph, s);
        const bool ok = p.samplePeak.load() < -2.5f && p.truePeak.load() > -0.6f;
        failures += ok ? 0 : 1;
        std::cout << "2. pics inter-echantillons : sample peak " << p.samplePeak.load() << " dBFS, true peak " << p.truePeak.load() << " dBTP"
                  << (ok ? "  OK" : "  ECHEC") << "\n";
    }

    // 3 et 4. Mix + référence, écoute en REF + système, puis export
    VerdictAudioProcessor p;
    FakePlayHead ph;
    p.setPlayHead (&ph);
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);

    auto ref = makeMix (20.0, 2.5f, 0.6f, 1.6f); // référence : plus brillante, plus large, plus forte
    {
        auto f = dir.getChildFile ("reference_test.wav");
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> st (f.createOutputStream().release());
        juce::WavAudioFormat wav;
        auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (ref, 0, ref.getNumSamples());
        w.reset();
        p.loadReference (f);
        for (int k = 0; k < 100 && (p.busyJobs.load() > 0 || ! p.getReferenceProfile().valid); ++k)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    std::cout << "   reference : " << p.getStatus() << "\n";

    auto mix = makeMix (20.0, 1.0f, 0.15f, 0.8f);
    run (p, ph, mix);
    juce::Thread::sleep (300);

    // Écoute de la référence, alignée en volume
    {
        auto refP = p.getReferenceProfile();
        p.refGainDb.store (p.integrated.load() - refP.lufs);
        p.apvts.getParameter ("listen")->setValueNotifyingHost (1.0f);
        juce::AudioBuffer<float> out (2, (int) (3 * sr));
        auto part = makeMix (3.0, 1.0f, 0.15f, 0.8f);
        run (p, ph, part, &out);
        std::cout << "   ecoute REF : gain d'alignement " << p.refGainDb.load() << " dB, niveau RMS sortie "
                  << juce::Decibels::gainToDecibels (out.getRMSLevel (0, (int) sr, (int) sr)) << " dBFS\n";
        p.apvts.getParameter ("listen")->setValueNotifyingHost (0.0f);
    }

    // 5. SYNC : la référence suit le transport (départ, boucle, arrêt)
    {
        p.apvts.getParameter ("listen")->setValueNotifyingHost (1.0f);
        juce::AudioBuffer<float> b (2, block);
        juce::MidiBuffer midi;
        auto playFrom = [&] (double startSec, double seconds)
        {
            for (int k = 0; k < (int) (seconds * sr / block); ++k)
            {
                ph.ppq = (startSec + k * block / sr) * 150.0 / 60.0;
                b.clear();
                p.processBlock (b, midi);
            }
        };
        ph.playing = false;
        playFrom (0.0, 0.1);
        ph.playing = true;
        playFrom (30.0, 1.0); // lecture lancée à 0:30 dans Ableton
        const double afterStart = p.refPosition.load() / sr;
        playFrom (30.0, 0.25); // boucle d'Ableton qui revient à 0:30
        const double afterLoop = p.refPosition.load() / sr;
        ph.playing = false;
        const double beforeStop = p.refPosition.load();
        playFrom (31.0, 0.5);
        const bool paused = p.refPosition.load() == beforeStop;
        ph.playing = true;
        const bool ok = std::abs (afterStart - 1.0) < 0.03 && std::abs (afterLoop - 0.25) < 0.03 && paused;
        failures += ok ? 0 : 1;
        std::cout << "5. sync transport : ref a " << afterStart << " s apres 1 s de lecture, " << afterLoop
                  << " s apres retour de boucle, pause a l'arret " << (paused ? "oui" : "non") << (ok ? "  OK" : "  ECHEC") << "\n";
        p.apvts.getParameter ("listen")->setValueNotifyingHost (0.0f);
    }

    // 3. Export : simulation "téléphone" + mono actifs, mais en non temps réel -> sortie = entrée
    {
        p.apvts.getParameter ("system")->setValueNotifyingHost (p.apvts.getParameter ("system")->convertTo0to1 (1.0f));
        p.apvts.getParameter ("mono")->setValueNotifyingHost (1.0f);
        juce::AudioBuffer<float> out (2, mix.getNumSamples());
        p.setNonRealtime (true);
        run (p, ph, mix, &out);
        p.setNonRealtime (false);
        float maxDiff = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < mix.getNumSamples(); ++i)
                maxDiff = juce::jmax (maxDiff, std::abs (out.getSample (c, i) - mix.getSample (c, i)));
        const bool ok = maxDiff == 0.0f;
        failures += ok ? 0 : 1;
        std::cout << "3. export (telephone + mono actifs) : ecart max sortie/entree " << maxDiff << (ok ? "  OK (intact)" : "  ECHEC") << "\n";

        juce::AudioBuffer<float> live (2, mix.getNumSamples());
        run (p, ph, mix, &live);
        std::cout << "   en temps reel, telephone : RMS " << juce::Decibels::gainToDecibels (live.getRMSLevel (0, 0, live.getNumSamples()))
                  << " dBFS (entree " << juce::Decibels::gainToDecibels (mix.getRMSLevel (0, 0, mix.getNumSamples())) << ")\n";
        p.apvts.getParameter ("system")->setValueNotifyingHost (0.0f);
        p.apvts.getParameter ("mono")->setValueNotifyingHost (0.0f);
    }

    run (p, ph, mix); // encore un peu d'analyse pour des écrans bien remplis
    juce::Thread::sleep (300);
    const auto snap = p.analyzer.getSnapshot();
    std::cout << "   mix : " << p.integrated.load() << " LUFS, TP " << p.truePeak.load() << " dBTP, trames analysees " << snap.frames << "\n";
    for (auto& r : verdict::spectralRemarks (snap.average, p.getReferenceProfile()))
        std::cout << "   remarque : " << r.text << "\n";
    for (auto& r : verdict::alerts (snap, p.integrated.load(), p.truePeak.load(), p.maxShortTerm.load()))
        std::cout << "   alerte : " << r.text << "\n";
    {
        const auto moves = verdict::eqSuggestions (snap.average, p.getReferenceProfile());
        for (auto& m : moves)
            std::cout << "   eq : " << verdict::describe (m) << "\n";
        bool highBoost = false;
        for (auto& m : moves)
            highBoost |= m.hz > 4000.0f && m.gainDb > 0.0f;
        failures += highBoost ? 0 : 1;
        std::cout << "6. EQ suggeree (ref plus brillante) : " << (highBoost ? "remonte bien les aigus  OK" : "ne remonte pas les aigus  ECHEC") << "\n";
        std::cout << "   carte du morceau : " << p.songLength.load() << " s enregistrees\n";
    }

    p.trackName = "TEST MIX";
    snapshotPages (p, dir);

    // 7. Fenêtre flottante : s'ouvre, met la vue d'Ableton en veille, se referme proprement
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        VerdictAudioProcessorEditor::openFloatingWindow (p);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        const bool opened = p.floatingWindow != nullptr && p.floatingWindow->isVisible();
        {
            const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = dir.getChildFile ("verdict_floating_placeholder.png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        VerdictAudioProcessorEditor::closeFloatingWindow (p);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        const bool ok = opened && p.floatingWindow == nullptr;
        failures += ok ? 0 : 1;
        std::cout << "7. fenetre flottante : " << (opened ? "ouverte" : "PAS OUVERTE") << ", "
                  << (p.floatingWindow == nullptr ? "refermee" : "PAS REFERMEE") << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    std::cout << (failures == 0 ? "TOUS LES TESTS PASSENT" : "ECHECS : " + std::to_string (failures)) << "\n";
    return failures == 0 ? 0 : 3;
}
