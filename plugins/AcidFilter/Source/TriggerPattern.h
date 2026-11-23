#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <random>

namespace acidfilter
{
constexpr int maxSteps = 16;

enum class StepState : uint8_t { off = 0, trigger = 1, accent = 2 };

/** 16 pas : rien / déclenchement / déclenchement accentué. Lisible sans verrou côté audio. */
class TriggerPattern
{
public:
    TriggerPattern() { loadDefault(); }

    StepState get (int i) const noexcept { return (StepState) steps[(size_t) i].load (std::memory_order_relaxed); }

    void set (int i, StepState s) noexcept
    {
        steps[(size_t) i].store ((uint8_t) s, std::memory_order_relaxed);
        version.fetch_add (1, std::memory_order_relaxed);
    }

    uint32_t getVersion() const noexcept { return version.load (std::memory_order_relaxed); }

    void clear() noexcept
    {
        for (int i = 0; i < maxSteps; ++i)
            set (i, StepState::off);
    }

    /** Toutes les doubles-croches, accents sur un motif acid classique. */
    void loadDefault() noexcept
    {
        const char* line = "A.xAx.A.xAx.xAxA";
        for (int i = 0; i < maxSteps; ++i)
            set (i, line[i] == 'A' ? StepState::accent : (line[i] == 'x' ? StepState::trigger : StepState::off));
    }

    void randomise() noexcept
    {
        std::mt19937 rng (std::random_device {}());
        std::uniform_real_distribution<float> d (0.0f, 1.0f);
        for (int i = 0; i < maxSteps; ++i)
        {
            const float r = d (rng);
            const float trigChance = i % 4 == 0 ? 0.95f : 0.7f;
            set (i, r > trigChance ? StepState::off : (d (rng) < 0.35f ? StepState::accent : StepState::trigger));
        }
    }

private:
    std::array<std::atomic<uint8_t>, maxSteps> steps {};
    std::atomic<uint32_t> version { 0 };
};
} // namespace acidfilter
