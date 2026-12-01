#include "SpoutOutput.h"

#if defined(_WIN32) && PRISM_SPOUT
 #include <SpoutSender.h>

namespace prism::live
{
namespace
{
class SpoutSink : public FrameSink
{
public:
    SpoutSink() { sender.SetSenderName ("Prism Live"); }
    ~SpoutSink() override { sender.ReleaseSender(); }

    bool send (int w, int h) override
    {
        if (sender.SendFbo (0, (unsigned int) w, (unsigned int) h, true))
        {
            sentOnce = true;
            return true;
        }
        // Fenêtre réduite : rien à envoyer, ce n'est pas une panne. Échec avant toute image : pas de Spout.
        return sentOnce;
    }

private:
    SpoutSender sender;
    bool sentOnce = false;
};
} // namespace

std::unique_ptr<FrameSink> makeSpoutSink() { return std::make_unique<SpoutSink>(); }
bool spoutAvailable() { return true; }
} // namespace prism::live
#else
namespace prism::live
{
std::unique_ptr<FrameSink> makeSpoutSink() { return nullptr; }
bool spoutAvailable() { return false; }
} // namespace prism::live
#endif
