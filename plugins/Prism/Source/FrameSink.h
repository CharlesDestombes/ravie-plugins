#pragma once

// Sortie vidéo vers d'autres logiciels (Spout sous Windows, dans Prism Live). Sans en-tête OpenGL :
// Spout apporte ses propres définitions.

namespace prism
{
/** Appelée sur le fil OpenGL après chaque image, l'image finale dans le framebuffer par défaut (w x h). */
struct FrameSink
{
    virtual ~FrameSink() = default;
    virtual bool send (int w, int h) = 0; // faux : envoi impossible
};
} // namespace prism
