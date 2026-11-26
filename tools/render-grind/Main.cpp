// GrindRender <sortie.wav> [--dry dry.wav] [--ui capture.png]
// Boucle de test (kick, basse, charley, lead) passée dans GRIND avec chacun de ses réglages d'usine
// (2 mesures chacun, à la suite), puis auto-tests : silence, son sec intact, latence, AUTO GAIN,
// LISTEN, harmoniques, réglages extrêmes.

#include "PluginProcessor.h"
#include "RenderCommon.h"

#include <ravie/dsp/Random.h>

using namespace rendertool;

namespace
{
constexpr double sr = 48000.0, bpm = 150.0;
constexpr int block = 256;

juce::AudioBuffer<float> makeLoop (int bars)
{
    const int beat = (int) (60.0 / bpm * sr);
    const int total = bars * 4 * beat;
    juce::AudioBuffer<float> b (2, total);
    b.clear();
    ravie::dsp::FastRandom rng (7);
    double kickPhase = 0.0, bassPhase = 0.0, leadPhase = 0.0;
    float hp = 0.0f, prev = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        const int inBeat = i % beat;
        const double t = inBeat / sr;
        // Kick : sinus qui tombe de 220 à 50 Hz
        const double kf = 50.0 + 170.0 * std::exp (-t * 30.0);
        kickPhase += kf / sr;
        const float kick = 0.8f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * kickPhase) * (float) std::exp (-t * 6.0);
        // Basse en contretemps (la 2e croche de chaque temps)
        const double tb = (inBeat - beat / 2) / sr;
        bassPhase += 55.0 / sr;
        const float bass = inBeat >= beat / 2 ? 0.25f * (float) (2.0 * (bassPhase - std::floor (bassPhase)) - 1.0) * (float) std::exp (-tb * 8.0) : 0.0f;
        // Charley : bruit filtré passe-haut, sur les doubles-croches
        const float noise = rng.nextBipolar();
        hp = 0.9f * (hp + noise - prev);
        prev = noise;
        const double th = (inBeat % (beat / 4)) / sr;
        const float hat = 0.12f * hp * (float) std::exp (-th * 60.0);
        // Lead : carré en la, une mesure sur deux
        leadPhase += 440.0 / sr;
        const bool leadOn = (i / (4 * beat)) % 2 == 1;
        const float lead = leadOn ? 0.1f * (leadPhase - std::floor (leadPhase) < 0.5 ? 1.0f : -1.0f) : 0.0f;
        b.setSample (0, i, kick + bass + hat + lead);
        b.setSample (1, i, kick + bass + hat * 0.6f + lead);
    }
    return b;
}

juce::AudioBuffer<float> process (GrindAudioProcessor& p, juce::AudioBuffer<float> in)
{
    FakePlayHead ph;
    ph.bpm = bpm;
    run (p, ph, in, sr, block);
    return in;
}

void fresh (GrindAudioProcessor& p)
{
    FakePlayHead ph;
    prepare (p, ph, sr, block);
    p.setPlayHead (nullptr);
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
        return 1;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    juce::String uiFile, dryFile;
    for (int a = 1; a + 1 < argc; ++a)
    {
        if (juce::String (argv[a]) == "--ui") uiFile = argv[a + 1];
        if (juce::String (argv[a]) == "--dry") dryFile = argv[a + 1];
    }

    // --- Rendu : chaque réglage d'usine sur 2 mesures ---
    const auto loop = makeLoop (2);
    const auto& presets = GrindAudioProcessor::factoryPresets();
    juce::AudioBuffer<float> out (2, loop.getNumSamples() * (int) presets.size());
    float peak = 0.0f;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        GrindAudioProcessor p;
        fresh (p);
        p.loadFactoryPreset (i);
        const auto r = process (p, loop);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, i * loop.getNumSamples(), r, c, 0, r.getNumSamples());
        const float m = r.getMagnitude (0, r.getNumSamples());
        peak = juce::jmax (peak, m);
        std::cout << presets[(size_t) i].name << " : crete " << juce::String (db (m), 1) << " dBFS, RMS "
                  << juce::String (db (r.getRMSLevel (0, 0, r.getNumSamples())), 1) << " dB\n";
    }
    writeWav (cwd.getChildFile (argv[1]), out, sr);
    if (dryFile.isNotEmpty())
        writeWav (cwd.getChildFile (dryFile), loop, sr);
    if (uiFile.isNotEmpty())
    {
        GrindAudioProcessor p;
        fresh (p);
        p.loadFactoryPreset (1);
        process (p, loop);
        captureEditor (p, cwd.getChildFile (uiFile));
    }

    Tests t;
    // 1. Silence en entrée = silence en sortie (même à fond, même en RECT : pas de continu)
    {
        GrindAudioProcessor p;
        fresh (p);
        p.loadFactoryPreset (8); // TERROR
        juce::AudioBuffer<float> z (2, (int) sr);
        z.clear();
        const auto r = process (p, z);
        t.check (r.getMagnitude (0, r.getNumSamples()) < 1.0e-6f, "silence : sortie " + juce::String (db (r.getMagnitude (0, r.getNumSamples())), 1) + " dBFS");
    }
    // 2. MIX 0 : le son sec ressort à l'identique, retardé exactement de la latence annoncée
    const int lat = [&]
    {
        GrindAudioProcessor p;
        setParam (p.apvts, "mix", 0.0f);
        fresh (p);
        const auto r = process (p, loop);
        const int L = p.getLatencySamples();
        float diff = 0.0f;
        for (int i = L; i < r.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (r.getSample (0, i) - loop.getSample (0, i - L)));
        t.check (diff < 1.0e-6f && L > 0, "MIX 0 : son sec identique (latence " + juce::String (L) + " ech., ecart " + juce::String (diff) + ")");
        return L;
    }();
    // 3. Toutes les bandes CLEAN : la séparation en bandes ne change pas le volume (sinus 60 Hz, 400 Hz, 3 kHz, 9 kHz)
    {
        bool ok = true;
        juce::String detail;
        for (double hz : { 60.0, 400.0, 3000.0, 9000.0 })
        {
            GrindAudioProcessor p;
            fresh (p);
            for (int b = 0; b < 3; ++b)
                setParam (p.apvts, GrindAudioProcessor::bandParam (b, "on"), 0.0f);
            const auto in = sine (sr, hz, 0.5f, (int) sr);
            const auto r = process (p, in);
            const float d = db (rms (r, (int) (sr * 0.5), (int) (sr * 0.4))) - db (rms (in, (int) (sr * 0.5), (int) (sr * 0.4)));
            ok = ok && std::abs (d) < 0.3f;
            detail << juce::String (hz, 0) << " Hz " << juce::String (d, 2) << " dB  ";
        }
        t.check (ok, "bandes CLEAN, reponse plate : " + detail);
    }
    // 4. AUTO GAIN : 40 dB de drive sur un sinus à -12 dBFS, le volume reste proche de l'entrée
    {
        GrindAudioProcessor p;
        fresh (p);
        setParam (p.apvts, "middrive", 40.0f);
        const auto in = sine (sr, 600.0, 0.25f, (int) (2 * sr));
        const auto r = process (p, in);
        const float d = db (rms (r, (int) sr, (int) (sr * 0.8))) - db (rms (in, (int) sr, (int) (sr * 0.8)));
        GrindAudioProcessor q;
        fresh (q);
        setParam (q.apvts, "middrive", 40.0f);
        setParam (q.apvts, "autogain", 0.0f);
        const auto r2 = process (q, in);
        const float d2 = db (rms (r2, (int) sr, (int) (sr * 0.8))) - db (rms (in, (int) sr, (int) (sr * 0.8)));
        t.check (std::abs (d) < 2.0f && d2 > 6.0f, "AUTO GAIN : ecart " + juce::String (d, 1) + " dB (sans : " + juce::String (d2, 1) + " dB)");
    }
    // 5. LISTEN LOW : un sinus à 3 kHz disparaît, un sinus à 60 Hz reste
    {
        auto level = [&] (double hz)
        {
            GrindAudioProcessor p;
            fresh (p);
            setParam (p.apvts, "listen", 1.0f);
            const auto in = sine (sr, hz, 0.3f, (int) sr);
            const auto r = process (p, in);
            return db (rms (r, (int) (sr * 0.5), (int) (sr * 0.4))) - db (rms (in, (int) (sr * 0.5), (int) (sr * 0.4)));
        };
        const float high = level (3000.0), low = level (60.0);
        t.check (high < -30.0f && low > -6.0f, "LISTEN LOW : 3 kHz " + juce::String (high, 1) + " dB, 60 Hz " + juce::String (low, 1) + " dB");
    }
    // 6. CLIP sur un sinus de 200 Hz (bande MID) : harmoniques impaires (3e) nettement présentes
    {
        GrindAudioProcessor p;
        fresh (p);
        setParam (p.apvts, "lowx", 60.0f);
        setParam (p.apvts, "midtype", 1.0f);
        setParam (p.apvts, "middrive", 24.0f);
        setParam (p.apvts, "autogain", 0.0f);
        const auto r = process (p, sine (sr, 300.0, 0.3f, (int) sr));
        const float f1 = toneLevel (r, sr, 300.0, (int) (sr * 0.5), 4800), h3 = toneLevel (r, sr, 900.0, (int) (sr * 0.5), 4800);
        t.check (db (h3) - db (f1) > -20.0f && r.getMagnitude (0, (int) (sr * 0.5), 4800) < 1.05f,
                 "CLIP : 3e harmonique a " + juce::String (db (h3) - db (f1), 1) + " dB du fondamental");
    }
    // 7. Réglages extrêmes, toutes les courbes, crossovers aux limites : rien n'explose
    {
        bool ok = true;
        float worst = 0.0f;
        for (int type = 0; type < grind::numTypes; ++type)
        {
            GrindAudioProcessor p;
            fresh (p);
            for (int b = 0; b < 3; ++b)
            {
                setParam (p.apvts, GrindAudioProcessor::bandParam (b, "type"), (float) type);
                setParam (p.apvts, GrindAudioProcessor::bandParam (b, "drive"), 48.0f);
                setParam (p.apvts, GrindAudioProcessor::bandParam (b, "level"), 12.0f);
            }
            setParam (p.apvts, "lowx", type % 2 ? 600.0f : 40.0f);
            setParam (p.apvts, "highx", type % 2 ? 800.0f : 10000.0f);
            setParam (p.apvts, "autogain", type % 2 ? 1.0f : 0.0f);
            auto in = loop;
            in.applyGain (4.0f); // entrée à +12 dB au-dessus du 0 dBFS
            const auto r = process (p, in);
            const float m = r.getMagnitude (0, r.getNumSamples());
            worst = juce::jmax (worst, m);
            ok = ok && allFinite (r) && m < 40.0f;
        }
        t.check (ok, "reglages extremes : crete max " + juce::String (db (worst), 1) + " dBFS");
    }
    // 8. Blocs de taille variable (plus grands que prévu) : même résultat que des blocs réguliers
    {
        GrindAudioProcessor a, b;
        a.loadFactoryPreset (2);
        b.loadFactoryPreset (2);
        fresh (a);
        FakePlayHead ph;
        b.setPlayConfigDetails (2, 2, sr, 128);
        b.prepareToPlay (sr, 128);
        const auto ra = process (a, loop);
        auto rb = loop;
        juce::MidiBuffer m;
        int pos = 0, k = 0;
        const int sizes[] = { 128, 1000, 7, 333, 128 };
        while (pos < rb.getNumSamples())
        {
            const int n = juce::jmin (sizes[k++ % 5], rb.getNumSamples() - pos);
            juce::AudioBuffer<float> chunk (rb.getArrayOfWritePointers(), 2, pos, n);
            b.processBlock (chunk, m);
            pos += n;
        }
        float diff = 0.0f;
        for (int i = 0; i < ra.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (ra.getSample (0, i) - rb.getSample (0, i)));
        t.check (diff < 1.0e-3f, "blocs irreguliers : ecart " + juce::String (diff));
    }
    // 9. État : sauvegarde / rechargement
    {
        GrindAudioProcessor a, b;
        a.loadFactoryPreset (3);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool ok = b.getCurrentProgram() == 3 && b.apvts.getRawParameterValue ("middrive")->load() == a.apvts.getRawParameterValue ("middrive")->load();
        t.check (ok, "etat sauvegarde / recharge");
    }
    juce::ignoreUnused (lat);
    std::cout << (t.failures == 0 ? "TESTS GRIND OK" : "ECHECS GRIND") << "\n";
    return std::isfinite (peak) && peak < 4.0f && t.failures == 0 ? 0 : 2;
}
