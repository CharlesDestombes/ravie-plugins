#pragma once

// Mac : la fenêtre plein écran des visuels passe au-dessus de la barre des menus de macOS
// (sinon une bande grise reste en haut du vidéoprojecteur). Ailleurs : ne fait rien.

namespace prism
{
/** nativeView : getPeer()->getNativeHandle() d'une fenêtre sans bordure. */
void raiseAboveMenuBar (void* nativeView);

/** Prism Live pendant un set : le système ne doit pas ralentir l'appli quand sa fenêtre est cachée derrière
    une autre (Windows 11 : « économie d'énergie » des applis en arrière-plan ; Mac : App Nap), ni mettre
    l'ordinateur en veille. Sinon les lumières DMX et l'horloge deviennent irrégulières. */
void keepFullSpeedDuringShow (bool on);
} // namespace prism
