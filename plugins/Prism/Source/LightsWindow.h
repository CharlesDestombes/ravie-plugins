#pragma once

#include "DmxOutput.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace prism::lights
{
/** Page « Lumières » de Prism Live : boîtier, appareils, profils, ambiance, visualiseur, moniteur DMX. */
std::unique_ptr<juce::Component> createLightsPage (DmxOutput& output, PrismAudioProcessor& processor);
} // namespace prism::lights
