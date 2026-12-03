// PrismVideoCheck <sortie.mp4> (Windows) : vérifie l'encodeur vidéo de PRISM avec le vrai Media Foundation.
// 1. Encode 2 s en 1920x1080 à 60 img/s (haut de l'image blanc, bas noir, comme une lecture OpenGL) + son.
// 2. Relit le fichier avec Media Foundation : nombre d'images, piste son, image à l'endroit, niveaux 16-235.
// 3. Le relit comme un clip du dossier d'images (VideoDecoder) : images, taille réduite, à l'endroit.
// Code de sortie : 0 = OK, 77 = Media Foundation absent (test sauté), autre = échec.

#include "VideoEncoder.h"
#include "ClipCheck.h"

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
constexpr int W = 1920, H = 1080, FPS = 60, SECONDS = 2, RATE = 48000;

int fail (const char* what, HRESULT hr = S_OK)
{
    std::printf ("ECHEC : %s (0x%08lX)\n", what, (unsigned long) hr);
    return 1;
}
} // namespace

int main (int argc, char* argv[])
{
    const std::string path = argc > 1 ? argv[1] : "prism-video-check.mp4";
    {
        auto encoder = prism::video::createEncoder();
        prism::video::EncoderSettings s;
        s.path = path;
        s.width = W;
        s.height = H;
        s.fps = FPS;
        s.sampleRate = RATE;
        s.videoBitrate = prism::video::recommendedBitrate (W, H, FPS);
        std::string error;
        if (! encoder->open (s, error))
        {
            std::printf ("Media Foundation indisponible : %s\n", error.c_str());
            return error.find ("Media Foundation") != std::string::npos ? 77 : 1;
        }
        // RGBA ligne du bas en premier : la moitié basse du tampon (bas de l'image) noire, la haute blanche
        std::vector<uint8_t> rgba ((size_t) W * H * 4), nv12 ((size_t) W * H * 3 / 2);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const uint8_t v = y >= H / 2 ? 255 : 0;
                uint8_t* p = rgba.data() + ((size_t) y * W + x) * 4;
                p[0] = p[1] = p[2] = v;
                p[3] = 255;
            }
        prism::video::rgbaToNv12 (rgba.data(), W, H, nv12.data());
        std::vector<int16_t> pcm ((size_t) RATE / FPS * 2);
        for (int f = 0; f < FPS * SECONDS; ++f)
        {
            for (int i = 0; i < RATE / FPS; ++i)
                pcm[(size_t) i * 2] = pcm[(size_t) i * 2 + 1] = (int16_t) (8000.0 * std::sin (6.2831853 * 440.0 * (f * (RATE / FPS) + i) / RATE));
            if (! encoder->writeFrame (nv12.data()) || ! encoder->writeAudio (pcm.data(), RATE / FPS))
                return fail ("ecriture");
        }
        if (! encoder->finish (error))
            return fail (error.c_str());
    }

    // Relecture
    CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    MFStartup (MF_VERSION);
    std::wstring wpath (path.begin(), path.end());
    IMFSourceReader* reader = nullptr;
    HRESULT hr = MFCreateSourceReaderFromURL (wpath.c_str(), nullptr, &reader);
    if (FAILED (hr))
        return fail ("relecture", hr);
    IMFMediaType* nv12Type = nullptr;
    MFCreateMediaType (&nv12Type);
    nv12Type->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    nv12Type->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_NV12);
    hr = reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, nv12Type);
    if (FAILED (hr))
        return fail ("decodeur H.264", hr);
    IMFMediaType* audioType = nullptr;
    const bool hasAudio = SUCCEEDED (reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, &audioType));
    UINT32 width = 0, height = 0;
    IMFMediaType* current = nullptr;
    reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current);
    MFGetAttributeSize (current, MF_MT_FRAME_SIZE, &width, &height);

    int frames = 0;
    int topLuma = -1, bottomLuma = -1;
    for (;;)
    {
        DWORD flags = 0;
        IMFSample* sample = nullptr;
        hr = reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, nullptr, &sample);
        if (FAILED (hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM))
            break;
        if (sample == nullptr)
            continue;
        if (frames == 30)
        {
            IMFMediaBuffer* buffer = nullptr;
            sample->ConvertToContiguousBuffer (&buffer);
            IMF2DBuffer* buf2d = nullptr;
            BYTE* scan0 = nullptr;
            LONG pitch = 0;
            if (SUCCEEDED (buffer->QueryInterface (IID_PPV_ARGS (&buf2d))) && SUCCEEDED (buf2d->Lock2D (&scan0, &pitch)))
            {
                topLuma = scan0[(size_t) 20 * pitch + W / 2];
                bottomLuma = scan0[(size_t) (H - 20) * pitch + W / 2];
                buf2d->Unlock2D();
            }
            else
            {
                BYTE* data = nullptr;
                buffer->Lock (&data, nullptr, nullptr);
                topLuma = data[(size_t) 20 * W + W / 2];
                bottomLuma = data[(size_t) (H - 20) * W + W / 2];
                buffer->Unlock();
            }
            if (buf2d != nullptr)
                buf2d->Release();
            buffer->Release();
        }
        sample->Release();
        ++frames;
    }
    std::printf ("%ux%u, %d images (attendu %d), son : %s, luminance haut %d (235) bas %d (16)\n", width, height, frames, FPS * SECONDS,
                 hasAudio ? "oui" : "NON", topLuma, bottomLuma);
    const bool ok = width == (UINT32) W && height == (UINT32) H && std::abs (frames - FPS * SECONDS) <= 1 && hasAudio
                    && std::abs (topLuma - 235) <= 8 && std::abs (bottomLuma - 16) <= 8;
    std::printf (ok ? "VIDEO OK\n" : "VIDEO ECHEC\n");
    const bool clipOk = checkClipDecoder (path, FPS * SECONDS);
    return ok && clipOk ? 0 : 1;
}
