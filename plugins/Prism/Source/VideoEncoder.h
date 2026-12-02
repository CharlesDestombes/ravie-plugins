#pragma once

// Encodeur MP4 (H.264 + AAC) pour l'export vidéo de PRISM.
// - Windows : Media Foundation, fourni avec Windows 10 / 11 (rien à installer, accélération
//   matérielle de la carte graphique quand elle existe).
// - Mac : AVFoundation, fourni avec macOS (VideoEncoderMac.mm).
// - Ailleurs (outil de test Linux) : le programme ffmpeg, s'il est installé.
// Ce fichier n'inclut pas JUCE : la version Windows peut inclure les en-têtes système sans conflit.

#include <cstdint>
#include <memory>
#include <string>

namespace prism::video
{
struct EncoderSettings
{
    std::string path;           // fichier .mp4 (UTF-8)
    int width = 1920, height = 1080, fps = 60;
    int sampleRate = 48000, channels = 2; // 44100 ou 48000 (exigence de l'encodeur AAC)
    int videoBitrate = 16000000;           // bits par seconde
};

class Encoder
{
public:
    virtual ~Encoder() = default;
    /** À appeler depuis le fil qui écrira les images (Media Foundation y initialise COM). */
    virtual bool open (const EncoderSettings&, std::string& error) = 0;
    /** Une image NV12 : width x height octets de luminance puis width x height / 2 de chrominance (U, V alternés). */
    virtual bool writeFrame (const uint8_t* nv12) = 0;
    /** Du son 16 bits entrelacé, à la suite du précédent. */
    virtual bool writeAudio (const int16_t* interleaved, int numFrames) = 0;
    /** Termine le fichier. */
    virtual bool finish (std::string& error) = 0;
};

std::unique_ptr<Encoder> createEncoder();

/** Débit conseillé : environ 0,15 bit par pixel (les visuels ont du grain et beaucoup de détails). */
inline int recommendedBitrate (int width, int height, int fps)
{
    const double bits = (double) width * height * fps * 0.15;
    return (int) (bits < 1.5e6 ? 1.5e6 : (bits > 60.0e6 ? 60.0e6 : bits));
}

/** RGBA ligne du bas en premier (lecture OpenGL) -> NV12 BT.709 « TV » (16-235), l'image remise à l'endroit. */
void rgbaToNv12 (const uint8_t* rgba, int width, int height, uint8_t* nv12);
} // namespace prism::video
