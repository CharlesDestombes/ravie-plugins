#pragma once

// 3e étape de PrismVideoCheck : relit le fichier encodé avec le lecteur des clips de PRISM
// (VideoDecoder : Media Foundation sous Windows, AVFoundation sur Mac), comme un clip du dossier d'images.
// Attendu : toutes les images, réduites à 854 x 480, à l'endroit (haut blanc, bas noir).

#include "VideoDecoder.h"

#include <cstdio>
#include <cstdlib>
#include <string>

inline bool checkClipDecoder (const std::string& path, int expectedFrames)
{
    int frames = 0, width = 0, height = 0, top = -1, bottom = -1;
    prism::video::DecodeSettings settings;
    settings.path = path;
    settings.maxSide = 854;
    std::string error;
    const bool read = prism::video::decodeVideo (
        settings, [] (double) {},
        [&] (prism::video::DecodedFrame& f)
        {
            if (frames == expectedFrames / 2)
            {
                width = f.width;
                height = f.height;
                top = f.bgra[((size_t) f.height / 4 * (size_t) f.width + (size_t) f.width / 2) * 4 + 1];
                bottom = f.bgra[((size_t) f.height * 3 / 4 * (size_t) f.width + (size_t) f.width / 2) * 4 + 1];
            }
            ++frames;
            return true;
        },
        error);
    std::printf ("clip relu : %d images (attendu %d), %dx%d, haut %d, bas %d %s\n", frames, expectedFrames, width, height, top, bottom,
                 read ? "" : error.c_str());
    const bool ok = read && std::abs (frames - expectedFrames) <= 1 && width == 854 && height == 480 && top > 200 && bottom < 50;
    std::printf (ok ? "LECTURE DES CLIPS OK\n" : "LECTURE DES CLIPS ECHEC\n");
    return ok;
}
