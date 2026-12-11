// Ableton Link pour Prism Live. Fichier séparé : les en-têtes de Link (asio, winsock)
// n'aiment pas cohabiter avec ceux de JUCE sous Windows.

#include <ableton/Link.hpp>

#include "LinkClock.h"

#include <atomic>

namespace prism::live
{
namespace
{
class LinkClock final : public PrismAudioProcessor::ExternalClock
{
public:
    LinkClock() : link (120.0)
    {
        link.setNumPeersCallback ([this] (std::size_t n) { peers.store ((int) n); });
    }
    ~LinkClock() override { link.enable (false); }

    bool read (double& beat, double& bpm) noexcept override
    {
        if (! enabled.load (std::memory_order_relaxed) || peers.load (std::memory_order_relaxed) == 0)
            return false;
        const auto now = link.clock().micros();
        const auto state = link.captureAudioSessionState();
        bpm = state.tempo();
        beat = state.beatAtTime (now, 4.0); // mesures de 4 temps alignées sur la session
        return true;
    }

    bool readOffAudioThread (double& beat, double& bpm) noexcept override
    {
        if (! enabled.load (std::memory_order_relaxed) || peers.load (std::memory_order_relaxed) == 0)
            return false;
        const auto now = link.clock().micros();
        const auto state = link.captureAppSessionState(); // hors du fil du son : la version « appli »
        bpm = state.tempo();
        beat = state.beatAtTime (now, 4.0);
        return true;
    }

    void setEnabled (bool on) override
    {
        if (on != enabled.load())
        {
            enabled.store (on);
            link.enable (on);
        }
    }

    int numPeers() const noexcept override { return enabled.load() ? peers.load() : 0; }

private:
    ableton::Link link;
    std::atomic<int> peers { 0 };
    std::atomic<bool> enabled { false };
};
} // namespace

std::unique_ptr<PrismAudioProcessor::ExternalClock> createLinkClock() { return std::make_unique<LinkClock>(); }
} // namespace prism::live
