#pragma once

// Outils communs aux outils de rendu de Grind, Stab, Orbit et Surge :
// fausse tête de lecture, écriture WAV, passage d'un buffer dans un processeur, capture d'écran,
// petites mesures et compteur de tests.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <functional>
#include <iostream>

namespace rendertool
{
struct FakePlayHead : juce::AudioPlayHead
{
    bool playing = true;
    double bpm = 140.0, ppq = 0.0, startPpq = 0.0; // startPpq : position (en noires) du début du rendu
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
        info.setIsPlaying (playing);
        info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return info;
    }
};

inline bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& b, double sr)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> s (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (s, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

inline void setParam (juce::AudioProcessorValueTreeState& s, const juce::String& id, float value)
{
    if (auto* p = s.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

/** Prépare un processeur stéréo à 48 kHz. */
inline void prepare (juce::AudioProcessor& p, FakePlayHead& ph, double sr, int block, int inputs = 2)
{
    p.setPlayHead (&ph);
    p.setPlayConfigDetails (inputs, 2, sr, block);
    p.prepareToPlay (sr, block);
}

/**
    Fait passer io dans p par blocs (sur place). midiAt(pos, n, midi) peut ajouter des notes au bloc ;
    perBlock(pos) est appelé après chaque bloc (capture d'écran, mesures...).
*/
inline void run (juce::AudioProcessor& p, FakePlayHead& ph, juce::AudioBuffer<float>& io, double sr, int block,
                 std::function<void (int, int, juce::MidiBuffer&)> midiAt = {}, std::function<void (int)> perBlock = {})
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < io.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, io.getNumSamples() - pos);
        ph.ppq = ph.startPpq + pos / sr * ph.bpm / 60.0;
        buf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            buf.copyFrom (c, 0, io, juce::jmin (c, io.getNumChannels() - 1), pos, n);
        midi.clear();
        if (midiAt)
            midiAt (pos, n, midi);
        p.processBlock (buf, midi);
        for (int c = 0; c < juce::jmin (2, io.getNumChannels()); ++c)
            io.copyFrom (c, pos, buf, c, 0, n);
        if (perBlock)
            perBlock (pos);
    }
}

/** Capture de l'éditeur (laisse le temps aux minuteries de dessiner). */
template <typename Proc>
void captureEditor (Proc& p, const juce::File& file)
{
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
    const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream os (file);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::cout << "UI: " << file.getFileName() << "\n";
}

inline float rms (const juce::AudioBuffer<float>& b, int start, int len, int ch = 0)
{
    start = juce::jlimit (0, b.getNumSamples(), start);
    len = juce::jlimit (0, b.getNumSamples() - start, len);
    return len > 0 ? b.getRMSLevel (ch, start, len) : 0.0f;
}

inline float db (float g) { return juce::Decibels::gainToDecibels (g, -150.0f); }

inline juce::AudioBuffer<float> sine (double sr, double hz, float amp, int len)
{
    juce::AudioBuffer<float> b (2, len);
    for (int i = 0; i < len; ++i)
    {
        const float v = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

/** Amplitude d'une fréquence (corrélation avec un sinus et un cosinus). */
inline float toneLevel (const juce::AudioBuffer<float>& b, double sr, double hz, int start, int len, int ch = 0)
{
    double s = 0.0, c = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * hz * (start + i) / sr;
        s += b.getSample (ch, start + i) * std::sin (w);
        c += b.getSample (ch, start + i) * std::cos (w);
    }
    return (float) (2.0 * std::sqrt (s * s + c * c) / len);
}

inline bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)))
                return false;
    return true;
}

struct Tests
{
    int failures = 0;
    void check (bool ok, const juce::String& what)
    {
        failures += ok ? 0 : 1;
        std::cout << what << (ok ? "  OK" : "  ECHEC") << "\n";
    }
};
} // namespace rendertool
