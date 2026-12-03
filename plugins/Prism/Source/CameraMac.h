#pragma once

// Caméra en direct sur Mac (webcam, carte d'acquisition HDMI / USB) : AVFoundation (CameraMac.mm).
// Ce fichier n'inclut pas JUCE.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace prism::video
{
/** Noms des caméras branchées (même ordre que l'index de openMacCamera). */
std::vector<std::string> listMacCameras();

class MacCamera
{
public:
    virtual ~MacCamera() = default;
};

/**
    Ouvre la caméra n. onFrame reçoit chaque image (BGRA, ligne du haut en premier, stride en octets)
    depuis un fil de la caméra. La première fois, macOS demande l'autorisation : la caméra démarre
    quand on l'accepte. Renvoie nul (et error) si c'est impossible.
*/
std::unique_ptr<MacCamera> openMacCamera (int index, std::function<void (const uint8_t* bgra, int width, int height, int stride)> onFrame,
                                          std::string& error);
} // namespace prism::video
