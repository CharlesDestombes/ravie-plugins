#pragma once

#include "PluginProcessor.h"

#include <memory>

namespace prism::live
{
/** Horloge Ableton Link (rekordbox en mode Performance, Ableton, Traktor...). Appli autonome seulement. */
std::unique_ptr<PrismAudioProcessor::ExternalClock> createLinkClock();
} // namespace prism::live
