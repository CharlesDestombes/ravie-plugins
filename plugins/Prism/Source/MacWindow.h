#pragma once

// Mac : la fenêtre plein écran des visuels passe au-dessus de la barre des menus de macOS
// (sinon une bande grise reste en haut du vidéoprojecteur). Ailleurs : ne fait rien.

namespace prism
{
/** nativeView : getPeer()->getNativeHandle() d'une fenêtre sans bordure. */
void raiseAboveMenuBar (void* nativeView);
} // namespace prism
