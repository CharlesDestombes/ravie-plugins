// PrismVideoCheck <sortie.mp4> (Mac) : vérifie l'encodeur vidéo de PRISM avec le vrai AVFoundation.
// 1. Encode 2 s en 1920x1080 à 60 img/s (haut de l'image blanc, bas noir, comme une lecture OpenGL) + son.
// 2. Relit le fichier avec AVFoundation : nombre d'images, piste son, image à l'endroit, niveaux 16-235.
// 3. Le relit comme un clip du dossier d'images (VideoDecoder) : images, taille réduite, à l'endroit.
// Code de sortie : 0 = OK, autre = échec. Compilé avec ARC.

#include "VideoEncoder.h"
#include "ClipCheck.h"

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
constexpr int W = 1920, H = 1080, FPS = 60, SECONDS = 2, RATE = 48000;

int fail (const char* what)
{
    std::printf ("ECHEC : %s\n", what);
    return 1;
}
} // namespace

int main (int argc, char* argv[])
{
    @autoreleasepool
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
                return fail (error.c_str());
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
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]] options:nil];
        NSArray<AVAssetTrack*>* videoTracks = [asset tracksWithMediaType:AVMediaTypeVideo];
        NSArray<AVAssetTrack*>* audioTracks = [asset tracksWithMediaType:AVMediaTypeAudio];
        if (videoTracks.count != 1)
            return fail ("piste video absente");
        if (audioTracks.count != 1)
            return fail ("piste son absente");
        const CGSize size = videoTracks[0].naturalSize;
        if ((int) size.width != W || (int) size.height != H)
            return fail ("mauvaise taille d'image");

        NSError* err = nil;
        AVAssetReader* reader = [[AVAssetReader alloc] initWithAsset:asset error:&err];
        if (reader == nil)
            return fail ("relecture impossible");
        AVAssetReaderTrackOutput* out = [AVAssetReaderTrackOutput
            assetReaderTrackOutputWithTrack:videoTracks[0]
                             outputSettings:@{ (NSString*) kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange) }];
        [reader addOutput:out];
        if (! [reader startReading])
            return fail ("relecture impossible (demarrage)");
        int frames = 0;
        int top = -1, bottom = -1;
        while (CMSampleBufferRef sample = [out copyNextSampleBuffer])
        {
            if (CVImageBufferRef image = CMSampleBufferGetImageBuffer (sample))
            {
                if (frames == FPS) // une image du milieu
                {
                    CVPixelBufferLockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                    const auto* y = (const uint8_t*) CVPixelBufferGetBaseAddressOfPlane (image, 0);
                    const size_t stride = CVPixelBufferGetBytesPerRowOfPlane (image, 0);
                    top = y[(size_t) (H / 4) * stride + W / 2];
                    bottom = y[(size_t) (3 * H / 4) * stride + W / 2];
                    CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                }
                ++frames;
            }
            CFRelease (sample);
        }
        std::printf ("%d images, haut %d, bas %d, son %.2f s\n", frames, top, bottom, CMTimeGetSeconds (audioTracks[0].timeRange.duration));
        if (frames != FPS * SECONDS)
            return fail ("nombre d'images");
        if (top < 225 || top > 245 || bottom < 10 || bottom > 26)
            return fail ("image a l'envers ou mauvais niveaux (attendu haut ~235, bas ~16)");
        if (CMTimeGetSeconds (audioTracks[0].timeRange.duration) < SECONDS - 0.1)
            return fail ("son trop court");
        std::printf ("OK\n");
        return checkClipDecoder (path, FPS * SECONDS) ? 0 : 1;
    }
}
