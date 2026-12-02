// Lecture des clips vidéo de PRISM sur Mac : AVFoundation (fourni avec macOS, rien à installer).
// Compilé avec ARC (-fobjc-arc).

#include "VideoDecoder.h"

#if defined(__APPLE__)

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include <cmath>

#if ! __has_feature(objc_arc)
    #error "VideoDecoderMac.mm doit etre compile avec -fobjc-arc"
#endif

namespace prism::video
{
bool decodeVideo (const DecodeSettings& settings, const std::function<void (double)>& onInfo,
                  const std::function<bool (DecodedFrame&)>& onFrame, std::string& error)
{
    @autoreleasepool
    {
        NSString* path = [NSString stringWithUTF8String:settings.path.c_str()];
        if (path == nil)
        {
            error = "chemin du fichier invalide";
            return false;
        }
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:path] options:nil];
        NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType:AVMediaTypeVideo];
        AVAssetTrack* track = tracks.firstObject;
        if (track == nil)
        {
            error = "Pas d'image dans ce fichier (ou format non lu par macOS)";
            return false;
        }
        // Vidéo de téléphone filmée en hauteur : la transformation dit de combien la redresser (sens horaire)
        const CGAffineTransform t = track.preferredTransform;
        const int rotation = (int) std::lround (std::atan2 ((double) t.b, (double) t.a) * 180.0 / M_PI);

        NSError* err = nil;
        AVAssetReader* reader = [AVAssetReader assetReaderWithAsset:asset error:&err];
        if (reader == nil)
        {
            error = "AVFoundation ne peut pas lire ce clip";
            return false;
        }
        NSDictionary* outputSettings = @{ (NSString*) kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA) };
        AVAssetReaderTrackOutput* output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:outputSettings];
        output.alwaysCopiesSampleData = NO;
        if (! [reader canAddOutput:output])
        {
            error = "AVFoundation ne peut pas decoder ce clip";
            return false;
        }
        [reader addOutput:output];
        reader.timeRange = CMTimeRangeMake (kCMTimeZero, CMTimeMakeWithSeconds (settings.maxSeconds, 600));
        if (! [reader startReading])
        {
            error = "AVFoundation ne peut pas decoder ce clip";
            return false;
        }
        onInfo ((double) track.nominalFrameRate);
        DecodedFrame frame;
        int frames = 0;
        for (;;)
        {
            bool keepGoing = true, gotSample = false;
            @autoreleasepool
            {
                CMSampleBufferRef sample = [output copyNextSampleBuffer];
                if (sample != nullptr)
                {
                    gotSample = true;
                    const double seconds = CMTimeGetSeconds (CMSampleBufferGetPresentationTimeStamp (sample));
                    CVImageBufferRef image = CMSampleBufferGetImageBuffer (sample);
                    if (image != nullptr && seconds <= settings.maxSeconds
                        && CVPixelBufferLockBaseAddress (image, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess)
                    {
                        const auto* base = static_cast<const uint8_t*> (CVPixelBufferGetBaseAddress (image));
                        const int w = (int) CVPixelBufferGetWidth (image), h = (int) CVPixelBufferGetHeight (image);
                        const int stride = (int) CVPixelBufferGetBytesPerRow (image);
                        if (base != nullptr && w > 0 && h > 0)
                        {
                            shrinkAndRotate (base, w, h, stride, rotation, settings.maxSide, frame);
                            frame.seconds = std::isfinite (seconds) ? seconds : frames / 30.0;
                            ++frames;
                            CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                            keepGoing = onFrame (frame);
                        }
                        else
                            CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                    }
                    CFRelease (sample);
                }
            }
            if (! gotSample || ! keepGoing)
                break;
        }
        if (reader.status == AVAssetReaderStatusReading)
            [reader cancelReading];
        if (frames == 0)
            error = reader.status == AVAssetReaderStatusFailed ? "Erreur de lecture du clip" : "Aucune image lue dans ce clip";
        return frames > 0;
    }
}
} // namespace prism::video
#endif
