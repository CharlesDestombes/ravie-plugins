// StrobeRender <sortie.wav> [--ui capture.png]
// Nappe de "supersaw" tenue (138 BPM) passée dans STROBE ; mesure le niveau de chaque double-croche
// et le compare au motif du gate.

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <ravie/ui/EditorShell.h>

#include <iostream>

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

    // Nappe : accord de la mineur, 7 dents de scie désaccordées par note
    juce::AudioBuffer<float> in (2, total);
    const double notes[] = { 220.0, 261.63, 329.63, 440.0 };
    std::vector<double> ph (4 * 7 * 2, 0.0);
    for (int i = 0; i < total; ++i)
        for (int c = 0; c < 2; ++c)
        {
            float s = 0.0f;
            for (int n = 0; n < 4; ++n)
                for (int v = 0; v < 7; ++v)
                {
                    auto& p = ph[(size_t) ((n * 7 + v) * 2 + c)];
                    p += notes[n] * (1.0 + (v - 3) * 0.004 + c * 0.001) / sr;
                    p -= std::floor (p);
                    s += (float) (2.0 * p - 1.0);
                }
            in.setSample (c, i, s * 0.02f);
        }

    StrobeAudioProcessor proc;
    FakePlayHead phd;
    proc.setPlayHead (&phd);
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);
    auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    setP ("pdepth", 0.5f);

    juce::AudioBuffer<float> out (2, total), buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        phd.ppq = pos / sr * bpm / 60.0;
        if (pos > total / 2)
            setP ("stereo", 1.0f); // 2e moitié : mode ping-pong
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            buf.copyFrom (c, 0, in, c, pos, n);
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, buf, c, 0, n);
    }

    // Vérification : niveau RMS du milieu de chaque double-croche de la 1re mesure (avant le ping-pong)
    const double sixteenth = 60.0 / bpm / 4.0 * sr;
    std::cout << "motif mesure : ";
    int mismatches = 0;
    for (int s = 16; s < 32; ++s)
    {
        const int a = (int) (s * sixteenth + 0.1 * sixteenth), b = (int) (s * sixteenth + 0.45 * sixteenth);
        const float rmsOut = out.getRMSLevel (0, a, b - a), rmsIn = in.getRMSLevel (0, a, b - a);
        const bool open = rmsOut > rmsIn * 0.2f;
        const bool expected = proc.gate.get (s % 16) > 0.0f;
        mismatches += open != expected ? 1 : 0;
        std::cout << (open ? 'x' : '.');
    }
    std::cout << "  (erreurs : " << mismatches << ")\n";

    // --- Tests des nouveautés ---
    int failures = 0;
    auto runFresh = [&] (StrobeAudioProcessor& p, juce::AudioBuffer<float>& io)
    {
        p.setPlayHead (&phd);
        p.prepareToPlay (sr, block);
        juce::AudioBuffer<float> b;
        for (int pos = 0; pos < io.getNumSamples(); pos += block)
        {
            const int n = juce::jmin (block, io.getNumSamples() - pos);
            phd.ppq = pos / sr * bpm / 60.0;
            b.setSize (io.getNumChannels(), n, false, false, true);
            for (int c = 0; c < io.getNumChannels(); ++c)
                b.copyFrom (c, 0, io, c, pos, n);
            p.processBlock (b, midi);
            for (int c = 0; c < io.getNumChannels(); ++c)
                io.copyFrom (c, pos, b, c, 0, n);
        }
    };
    auto setOn = [] (StrobeAudioProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    const int len = (int) (4 * 4 * 60.0 / bpm * sr);
    {
        // Ratchet x2 sur le pas 1 : deux impulsions dans la double-croche
        StrobeAudioProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.gate.loadPreset (6);
        p.gate.set (0, 1.0f);
        p.gate.setRatchet (0, 2);
        setOn (p, "duty", 0.5f);
        setOn (p, "smooth", 0.3f);
        juce::AudioBuffer<float> io (2, len);
        io.copyFrom (0, 0, in, 0, 0, len);
        io.copyFrom (1, 0, in, 1, 0, len);
        runFresh (p, io);
        juce::String shape;
        const int bar = (int) (4 * sixteenth * 4); // 2e mesure
        for (int k = 0; k < 4; ++k)
        {
            const int a = bar + (int) ((k + 0.2) * sixteenth / 4), b = bar + (int) ((k + 0.8) * sixteenth / 4);
            shape << (io.getRMSLevel (0, a, b - a) > in.getRMSLevel (0, a, b - a) * 0.3f ? "x" : ".");
        }
        const bool ok = shape == "x.x.";
        failures += ok ? 0 : 1;
        std::cout << "ratchet x2 : quarts de double-croche " << shape << " (attendu x.x.)" << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        // Probabilité 50 % : le pas joue environ une fois sur deux
        StrobeAudioProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.gate.loadPreset (6);
        p.gate.set (0, 1.0f);
        p.gate.setChance (0, 0.5f);
        setOn (p, "length", 1.0f);
        juce::AudioBuffer<float> io (2, len);
        io.copyFrom (0, 0, in, 0, 0, len);
        io.copyFrom (1, 0, in, 1, 0, len);
        runFresh (p, io);
        int played = 0, steps = 0;
        for (int st = 1; (st + 1) * sixteenth < len; ++st, ++steps)
        {
            const int a = (int) ((st + 0.1) * sixteenth), b = (int) ((st + 0.4) * sixteenth);
            played += io.getRMSLevel (0, a, b - a) > in.getRMSLevel (0, a, b - a) * 0.3f ? 1 : 0;
        }
        const float ratio = (float) played / (float) steps;
        const bool ok = ratio > 0.3f && ratio < 0.7f;
        failures += ok ? 0 : 1;
        std::cout << "chance 50 % : " << played << " pas joues sur " << steps << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        // PUMP à fond sur un grave pur : la courbe qui repart de zéro à chaque temps ne doit pas claquer
        StrobeAudioProcessor p;
        setOn (p, "depth", 0.0f);
        setOn (p, "pdepth", 1.0f);
        juce::AudioBuffer<float> io (2, len);
        for (int i = 0; i < len; ++i)
            for (int c = 0; c < 2; ++c)
                io.setSample (c, i, 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 50.0 * i / sr));
        runFresh (p, io);
        float jump = 0.0f;
        for (int i = (int) (0.1 * sr); i < len; ++i)
            jump = juce::jmax (jump, std::abs (io.getSample (0, i) - io.getSample (0, i - 1)));
        const bool ok = jump < 0.03f; // un sinus de 50 Hz bouge de 0,003 par échantillon ; un saut net, de 0,5
        failures += ok ? 0 : 1;
        std::cout << "pump sans clic : plus grand saut " << jump << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        // SPLIT 200 Hz, gate fermé : le grave (60 Hz) passe, l'aigu (3 kHz) est coupé
        StrobeAudioProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.gate.loadPreset (6);
        setOn (p, "split", 200.0f);
        juce::AudioBuffer<float> io (2, len), low (2, len);
        for (int i = 0; i < len; ++i)
        {
            const float l = 0.4f * (float) std::sin (2 * juce::MathConstants<double>::pi * 60.0 * i / sr);
            const float h = 0.4f * (float) std::sin (2 * juce::MathConstants<double>::pi * 3000.0 * i / sr);
            for (int c = 0; c < 2; ++c) { io.setSample (c, i, l + h); low.setSample (c, i, l); }
        }
        runFresh (p, io);
        const float outDb = juce::Decibels::gainToDecibels (io.getRMSLevel (0, len / 2, len / 2));
        const float lowDb = juce::Decibels::gainToDecibels (low.getRMSLevel (0, len / 2, len / 2));
        const bool ok = std::abs (outDb - lowDb) < 1.5f;
        failures += ok ? 0 : 1;
        std::cout << "split 200 Hz, gate ferme : sortie " << outDb << " dB, grave seul " << lowDb << " dB" << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        // Sidechain : le pump creuse le son sur chaque coup de kick
        StrobeAudioProcessor p;
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        const bool layoutOk = p.setBusesLayout (layout);
        p.setRateAndBufferSizeDetails (sr, block);
        std::cout << "   bus sidechain : " << (layoutOk ? "actif" : "refuse") << ", entrees " << p.getTotalNumInputChannels() << "\n";
        setOn (p, "depth", 0.0f);
        setOn (p, "pdepth", 1.0f);
        setOn (p, "psource", 1.0f);
        juce::AudioBuffer<float> io (4, len);
        const double beat = 60.0 / bpm * sr;
        for (int i = 0; i < len; ++i)
        {
            const double t = std::fmod ((double) i, beat) / sr;
            const float kick = t < 0.08 ? (float) (std::sin (2 * juce::MathConstants<double>::pi * 55.0 * t) * std::exp (-t * 30.0)) : 0.0f;
            io.setSample (0, i, in.getSample (0, i));
            io.setSample (1, i, in.getSample (1, i));
            io.setSample (2, i, kick);
            io.setSample (3, i, kick);
        }
        runFresh (p, io);
        const int b4 = (int) (4 * beat);
        const float duck = io.getRMSLevel (0, b4 + (int) (0.005 * sr), (int) (0.03 * sr));
        const float open = io.getRMSLevel (0, b4 + (int) (0.75 * beat), (int) (0.1 * beat));
        const float depthDb = juce::Decibels::gainToDecibels (duck / open);
        const bool ok = depthDb < -10.0f;
        failures += ok ? 0 : 1;
        std::cout << "sidechain : creusement sur le kick " << depthDb << " dB" << (ok ? "  OK" : "  ECHEC") << "\n";
    }
    {
        // Sidechain avec un kick plus long et 12 dB plus bas (fader baissé) : creuse quand même, et le son
        // revient à son niveau avant le kick suivant (avant : creusement plafonné, son jamais revenu)
        StrobeAudioProcessor p;
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        p.setBusesLayout (layout);
        p.setRateAndBufferSizeDetails (sr, block);
        setOn (p, "depth", 0.0f);
        setOn (p, "pdepth", 1.0f);
        setOn (p, "psource", 1.0f);
        juce::AudioBuffer<float> io (4, len);
        const double beat = 60.0 / bpm * sr;
        for (int i = 0; i < len; ++i)
        {
            const double t = std::fmod ((double) i, beat) / sr;
            const float kick = t < 0.2 ? 0.25f * (float) std::tanh (4.0 * std::sin (2 * juce::MathConstants<double>::pi * 55.0 * t)) : 0.0f;
            io.setSample (0, i, in.getSample (0, i));
            io.setSample (1, i, in.getSample (1, i));
            io.setSample (2, i, kick);
            io.setSample (3, i, kick);
        }
        runFresh (p, io);
        const int b4 = (int) (4 * beat);
        const float duck = io.getRMSLevel (0, b4 + (int) (0.02 * sr), (int) (0.1 * sr)) / in.getRMSLevel (0, b4 + (int) (0.02 * sr), (int) (0.1 * sr));
        const float back = io.getRMSLevel (0, b4 + (int) (0.85 * beat), (int) (0.1 * beat)) / in.getRMSLevel (0, b4 + (int) (0.85 * beat), (int) (0.1 * beat));
        const float dDb = juce::Decibels::gainToDecibels (duck), bDb = juce::Decibels::gainToDecibels (back);
        const bool ok = dDb < -15.0f && bDb > -3.0f;
        failures += ok ? 0 : 1;
        std::cout << "sidechain kick long a -12 dB : " << dDb << " dB pendant, " << bDb << " dB avant le suivant" << (ok ? "  OK" : "  ECHEC") << "\n";
    }

    // Bandeau commun : UNDO et A/B (via les vrais boutons de l'éditeur)
    {
        StrobeAudioProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        std::function<juce::Button* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& text) -> juce::Button*
        {
            if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && b->getButtonText() == text)
                return b;
            for (auto* child : c.getChildren())
                if (auto* r = find (*child, text))
                    return r;
            return nullptr;
        };
        auto wait = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (900); };
        auto depth = [&] { return p.apvts.getRawParameterValue ("depth")->load(); };
        std::function<ravie::ui::PresetStrip* (juce::Component&)> findStrip = [&] (juce::Component& c) -> ravie::ui::PresetStrip*
        {
            if (auto* s = dynamic_cast<ravie::ui::PresetStrip*> (&c))
                return s;
            for (auto* child : c.getChildren())
                if (auto* r = findStrip (*child))
                    return r;
            return nullptr;
        };
        auto touch = [&] { if (auto* s = findStrip (*ed)) s->noteUserEdit(); }; // l'UNDO n'enregistre que les gestes de l'utilisateur
        wait();
        touch();
        setOn (p, "depth", 0.3f);
        p.gate.set (3, 0.5f);
        wait();
        find (*ed, "UNDO")->triggerClick();
        wait();
        const bool undoOk = std::abs (depth() - 1.0f) < 0.01f && p.gate.get (3) > 0.99f;
        find (*ed, "REDO")->triggerClick();
        wait();
        const bool redoOk = std::abs (depth() - 0.3f) < 0.01f;
        find (*ed, "B")->triggerClick();
        wait();
        touch();
        setOn (p, "depth", 0.7f);
        wait();
        find (*ed, "A")->triggerClick();
        wait();
        const float a = depth();
        find (*ed, "B")->triggerClick();
        wait();
        const float b = depth();
        const bool abOk = std::abs (a - 0.3f) < 0.01f && std::abs (b - 0.7f) < 0.01f;
        const bool ok = undoOk && redoOk && abOk;
        failures += ok ? 0 : 1;
        std::cout << "bandeau : undo " << (undoOk ? "oui" : "non") << ", redo " << (redoOk ? "oui" : "non") << ", A = " << a << " / B = " << b
                  << (ok ? "  OK" : "  ECHEC") << "\n";
    }

    juce::WavAudioFormat wav;
    auto file = cwd.getChildFile (argv[1]);
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> st (file.createOutputStream().release());
    auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    w->writeFromAudioSampleBuffer (out, 0, total);
    w.reset();

    if (argc > 3 && juce::String (argv[2]) == "--ui")
    {
        proc.gate.loadPreset (4); // STUTTER : montre les ratchets et probabilités
        phd.ppq = 3.37; // tête de lecture au milieu d'une mesure pour la capture
        buf.setSize (2, block, false, false, true);
        proc.processBlock (buf, midi);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (cwd.getChildFile (argv[3]));
        os.setPosition (0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    std::cout << (mismatches + failures == 0 ? "TESTS STROBE OK" : "ECHECS STROBE") << "\n";
    return mismatches + failures == 0 ? 0 : 3;
}
