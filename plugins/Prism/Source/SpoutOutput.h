#pragma once

// Sortie Spout de Prism Live (Windows) : l'image de Prism partagée avec OBS, Resolume,
// TouchDesigner, MadMapper... sans copie par le processeur (texture partagée de la carte graphique).

#include "FrameSink.h"

#include <memory>

namespace prism::live
{
/** Sortie Spout nommée « Prism Live » (nulle hors de Windows). À créer sur le fil OpenGL. */
std::unique_ptr<FrameSink> makeSpoutSink();
/** Vrai si Spout est disponible sur ce système (Windows). */
bool spoutAvailable();
} // namespace prism::live
