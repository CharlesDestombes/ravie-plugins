#pragma once

// Lecture des clips vidéo du dossier d'images (MP4, MOV...) : chaque image est décodée puis
// réduite, en BGRA (l'ordre des octets d'une juce::Image ARGB), ligne du haut en premier.
// - Windows : Media Foundation (fourni avec Windows 10 / 11, comme l'export MP4).
// - Mac : AVFoundation (VideoDecoderMac.mm).
// - Ailleurs (outil de test Linux) : le programme ffmpeg, s'il est installé.
// Ce fichier n'inclut pas JUCE : la version Windows peut inclure les en-têtes système sans conflit.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace prism::video
{
/** Une image décodée, prête à garder : BGRA, alpha à 255, ligne du haut en premier, stride = width * 4. */
struct DecodedFrame
{
    std::vector<uint8_t> bgra;
    int width = 0, height = 0;
    double seconds = 0.0; // instant de l'image dans le clip
};

struct DecodeSettings
{
    std::string path;          // fichier (UTF-8)
    int maxSide = 854;         // côté le plus long après réduction
    double maxSeconds = 30.0;  // on ne garde que le début des clips plus longs
};

/**
    Décode le clip du début à la fin (ou maxSeconds). onInfo reçoit le nombre d'images par seconde
    du fichier (0 s'il est inconnu) ; onFrame reçoit chaque image et renvoie faux pour arrêter.
    Renvoie faux (et error) si le fichier ne peut pas être lu.
*/
bool decodeVideo (const DecodeSettings& settings, const std::function<void (double sourceFps)>& onInfo,
                  const std::function<bool (DecodedFrame&)>& onFrame, std::string& error);

/**
    Réduit (moyenne des pixels, côté le plus long <= maxSide) et redresse (rotation horaire de 0, 90,
    180 ou 270 degrés : vidéos de téléphone filmées en hauteur) une image BGRA.
    stride en octets, négatif si les lignes sont rangées de bas en haut ; l'alpha est forcé à 255.
*/
void shrinkAndRotate (const uint8_t* src, int width, int height, int stride, int rotation, int maxSide, DecodedFrame& out);
} // namespace prism::video
