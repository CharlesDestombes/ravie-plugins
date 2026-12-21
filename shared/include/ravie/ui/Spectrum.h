#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>
#include <vector>

/*
    Spectre en direct commun à ETAU et LARYNX (modules à lier : juce_dsp).
    Le fil audio écrit dans un anneau sans verrou ; l'éditeur calcule la FFT de son côté.
*/
namespace ravie::ui
{
/** Anneau d'échantillons mono écrit par le fil audio, lu par l'éditeur. */
class SpectrumTap
{
public:
    static constexpr int size = 8192;

    void push (float x) noexcept
    {
        const auto w = write.load (std::memory_order_relaxed);
        ring[(size_t) (w & (size - 1))].store (x, std::memory_order_relaxed);
        write.store (w + 1, std::memory_order_release);
    }

    void latest (float* dest, int count) const noexcept
    {
        const auto w = write.load (std::memory_order_acquire);
        for (int i = 0; i < count; ++i)
            dest[i] = ring[(size_t) ((w - (uint32_t) count + (uint32_t) i) & (size - 1))].load (std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, size> ring {};
    std::atomic<uint32_t> write { 0 };
};

/** Spectre lissé, lu en dB à n'importe quelle fréquence. */
class SpectrumAnalyser
{
public:
    static constexpr int order = 12, fftSize = 1 << order;

    void update (const SpectrumTap& tap)
    {
        tap.latest (data.data(), fftSize);
        std::fill (data.begin() + fftSize, data.end(), 0.0f);
        window.multiplyWithWindowingTable (data.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (data.data(), true);
        for (int i = 0; i <= fftSize / 2; ++i)
        {
            const float power = data[(size_t) i] * data[(size_t) i] * norm;
            auto& s = bins[(size_t) i];
            s = power > s ? s + (power - s) * 0.6f : s + (power - s) * 0.18f;
        }
    }

    /** Niveau (dB) autour de hz, moyenné sur 1/12 d'octave. Incliné de +3 dB/oct : une musique équilibrée paraît plate. */
    float levelAt (float hz, double sampleRate) const
    {
        const float binHz = (float) sampleRate / (float) fftSize;
        const float a = hz * 0.9715f / binHz, b = hz * 1.0293f / binHz;
        float p = 0.0f;
        if (b - a < 1.5f)
        {
            const int i = juce::jlimit (0, fftSize / 2 - 1, (int) (hz / binHz));
            const float t = juce::jlimit (0.0f, 1.0f, hz / binHz - (float) i);
            p = bins[(size_t) i] * (1.0f - t) + bins[(size_t) i + 1] * t;
        }
        else
        {
            const int i0 = juce::jlimit (0, fftSize / 2, (int) a), i1 = juce::jlimit (0, fftSize / 2, (int) b);
            for (int i = i0; i <= i1; ++i)
                p = juce::jmax (p, bins[(size_t) i]);
        }
        return 10.0f * std::log10 (p + 1.0e-12f) + 3.0f * std::log2 (juce::jmax (20.0f, hz) / 1000.0f);
    }

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> data = std::vector<float> ((size_t) fftSize * 2, 0.0f);
    std::array<float, fftSize / 2 + 1> bins {};
    static constexpr float norm = 16.0f / ((float) fftSize * (float) fftSize); // sinus à 0 dBFS = 0 dB (fenêtre de Hann)
};

/** Axe des fréquences logarithmique 20 Hz - 20 kHz. */
struct FrequencyAxis
{
    juce::Rectangle<float> area;

    float toX (float hz) const { return area.getX() + area.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
    float toHz (float x) const { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - area.getX()) / area.getWidth())); }
};
} // namespace ravie::ui
