#pragma once

#include <juce_graphics/juce_graphics.h>

#include <functional>
#include <memory>

class PrismAudioProcessor;

namespace prism
{
/**
    Caméra en direct (webcam, carte d'acquisition HDMI / USB vue comme une webcam) : tant que
    l'objet existe, chaque image reçue est envoyée à PrismAudioProcessor::pushCameraFrame.
    Windows : DirectShow (CameraDevice de JUCE). Mac : AVFoundation (CameraMac.mm). Ailleurs : rien.
*/
class CameraSource
{
public:
    virtual ~CameraSource() = default;
};

/** Noms des caméras branchées. */
juce::StringArray listCameras();
/** Ouvre la caméra n (index dans listCameras) ; nul et error si c'est impossible. À appeler sur le fil des messages. */
std::unique_ptr<CameraSource> openCamera (int index, PrismAudioProcessor& processor, juce::String& error);
/** Vrai si ce programme sait lire une caméra (Windows, Mac, ou fausse caméra des tests). */
bool camerasSupported();

/** Tests : fausses caméras à la place des vraies (nulles = les vraies). */
std::function<juce::StringArray()>& cameraListOverride();
std::function<std::unique_ptr<CameraSource> (int, PrismAudioProcessor&)>& cameraOpenOverride();
} // namespace prism
