// Encodeur MP4 de PRISM sur Mac : AVFoundation (fourni avec macOS, rien à installer).
// H.264 (accéléré par la puce vidéo du Mac quand elle existe) + AAC. Compilé avec ARC (-fobjc-arc).

#include "VideoEncoder.h"

#if defined(__APPLE__)

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include <chrono>
#include <cstring>
#include <thread>

#if ! __has_feature(objc_arc)
    #error "VideoEncoderMac.mm doit etre compile avec -fobjc-arc"
#endif

namespace prism::video
{
namespace
{
class AVFoundationEncoder final : public Encoder
{
public:
    ~AVFoundationEncoder() override
    {
        if (writer != nil && writer.status == AVAssetWriterStatusWriting)
            [writer cancelWriting];
        if (audioFormat != nullptr)
            CFRelease (audioFormat);
    }

    bool open (const EncoderSettings& s, std::string& error) override
    {
        @autoreleasepool
        {
            settings = s;
            NSString* path = [NSString stringWithUTF8String:s.path.c_str()];
            if (path == nil)
            {
                error = "chemin du fichier invalide";
                return false;
            }
            [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
            NSError* err = nil;
            writer = [[AVAssetWriter alloc] initWithURL:[NSURL fileURLWithPath:path] fileType:AVFileTypeMPEG4 error:&err];
            if (writer == nil)
            {
                error = "AVFoundation : impossible de creer le fichier" + describe (err);
                return false;
            }
            writer.shouldOptimizeForNetworkUse = YES; // l'index en tête du fichier, comme +faststart

            NSDictionary* colour = @{
                AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
                AVVideoTransferFunctionKey : AVVideoTransferFunction_ITU_R_709_2,
                AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2,
            };
            NSDictionary* videoSettings = @{
                AVVideoCodecKey : AVVideoCodecTypeH264,
                AVVideoWidthKey : @(s.width),
                AVVideoHeightKey : @(s.height),
                AVVideoColorPropertiesKey : colour,
                AVVideoCompressionPropertiesKey : @{
                    AVVideoAverageBitRateKey : @(s.videoBitrate),
                    AVVideoExpectedSourceFrameRateKey : @(s.fps),
                    AVVideoMaxKeyFrameIntervalKey : @(s.fps * 2),
                    AVVideoProfileLevelKey : AVVideoProfileLevelH264HighAutoLevel,
                },
            };
            videoInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:videoSettings];
            videoInput.expectsMediaDataInRealTime = NO;
            NSDictionary* pixelAttributes = @{
                (NSString*) kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange), // NV12 16-235
                (NSString*) kCVPixelBufferWidthKey : @(s.width),
                (NSString*) kCVPixelBufferHeightKey : @(s.height),
                (NSString*) kCVPixelBufferIOSurfacePropertiesKey : @{},
            };
            adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:videoInput
                                                                                       sourcePixelBufferAttributes:pixelAttributes];
            if (! [writer canAddInput:videoInput])
            {
                error = "AVFoundation refuse la video " + std::to_string (s.width) + "x" + std::to_string (s.height);
                return false;
            }
            [writer addInput:videoInput];

            // Son : PCM 16 bits entrelacé -> AAC 192 kbit/s
            AudioStreamBasicDescription pcm {};
            pcm.mSampleRate = s.sampleRate;
            pcm.mFormatID = kAudioFormatLinearPCM;
            pcm.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
            pcm.mChannelsPerFrame = (UInt32) s.channels;
            pcm.mBitsPerChannel = 16;
            pcm.mBytesPerFrame = (UInt32) (2 * s.channels);
            pcm.mFramesPerPacket = 1;
            pcm.mBytesPerPacket = pcm.mBytesPerFrame;
            if (CMAudioFormatDescriptionCreate (kCFAllocatorDefault, &pcm, 0, nullptr, 0, nullptr, nullptr, &audioFormat) != noErr)
            {
                error = "AVFoundation : format audio refuse";
                return false;
            }
            AudioChannelLayout layout {};
            layout.mChannelLayoutTag = s.channels == 1 ? kAudioChannelLayoutTag_Mono : kAudioChannelLayoutTag_Stereo;
            NSDictionary* audioSettings = @{
                AVFormatIDKey : @(kAudioFormatMPEG4AAC),
                AVSampleRateKey : @(s.sampleRate),
                AVNumberOfChannelsKey : @(s.channels),
                AVEncoderBitRateKey : @(192000),
                AVChannelLayoutKey : [NSData dataWithBytes:&layout length:sizeof (layout)],
            };
            audioInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:audioSettings sourceFormatHint:audioFormat];
            audioInput.expectsMediaDataInRealTime = NO;
            if (! [writer canAddInput:audioInput])
            {
                error = "AVFoundation refuse le son (" + std::to_string (s.sampleRate) + " Hz)";
                return false;
            }
            [writer addInput:audioInput];

            if (! [writer startWriting])
            {
                error = "AVFoundation : ecriture impossible" + describe (writer.error);
                return false;
            }
            [writer startSessionAtSourceTime:kCMTimeZero];
            return true;
        }
    }

    bool writeFrame (const uint8_t* nv12) override
    {
        @autoreleasepool
        {
            if (! waitUntilReady (videoInput))
                return false;
            CVPixelBufferRef buffer = nullptr;
            if (adaptor.pixelBufferPool == nullptr
                || CVPixelBufferPoolCreatePixelBuffer (kCFAllocatorDefault, adaptor.pixelBufferPool, &buffer) != kCVReturnSuccess)
                return false;
            CVPixelBufferLockBaseAddress (buffer, 0);
            const size_t w = (size_t) settings.width, h = (size_t) settings.height;
            copyPlane (nv12, w, h, (uint8_t*) CVPixelBufferGetBaseAddressOfPlane (buffer, 0), CVPixelBufferGetBytesPerRowOfPlane (buffer, 0));
            copyPlane (nv12 + w * h, w, h / 2, (uint8_t*) CVPixelBufferGetBaseAddressOfPlane (buffer, 1), CVPixelBufferGetBytesPerRowOfPlane (buffer, 1));
            CVPixelBufferUnlockBaseAddress (buffer, 0);
            CVBufferSetAttachment (buffer, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
            CVBufferSetAttachment (buffer, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
            CVBufferSetAttachment (buffer, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
            const bool ok = [adaptor appendPixelBuffer:buffer withPresentationTime:CMTimeMake (framesWritten, settings.fps)];
            CVPixelBufferRelease (buffer);
            if (ok)
                ++framesWritten;
            return ok;
        }
    }

    bool writeAudio (const int16_t* interleaved, int numFrames) override
    {
        if (numFrames <= 0)
            return true;
        @autoreleasepool
        {
            if (! waitUntilReady (audioInput))
                return false;
            const size_t bytes = (size_t) numFrames * (size_t) settings.channels * sizeof (int16_t);
            CMBlockBufferRef block = nullptr;
            if (CMBlockBufferCreateWithMemoryBlock (kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes,
                                                    kCMBlockBufferAssureMemoryNowFlag, &block)
                != kCMBlockBufferNoErr)
                return false;
            CMBlockBufferReplaceDataBytes (interleaved, block, 0, bytes);
            CMSampleBufferRef sample = nullptr;
            const OSStatus st = CMAudioSampleBufferCreateReadyWithPacketDescriptions (
                kCFAllocatorDefault, block, audioFormat, (CMItemCount) numFrames, CMTimeMake (audioFramesWritten, settings.sampleRate), nullptr, &sample);
            CFRelease (block);
            if (st != noErr)
                return false;
            const bool ok = [audioInput appendSampleBuffer:sample];
            CFRelease (sample);
            if (ok)
                audioFramesWritten += numFrames;
            return ok;
        }
    }

    bool finish (std::string& error) override
    {
        @autoreleasepool
        {
            if (writer == nil || writer.status != AVAssetWriterStatusWriting)
            {
                error = "AVFoundation : l'encodage a echoue" + describe (writer != nil ? writer.error : nil);
                return false;
            }
            [videoInput markAsFinished];
            [audioInput markAsFinished];
            dispatch_semaphore_t done = dispatch_semaphore_create (0);
            [writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal (done); }];
            dispatch_semaphore_wait (done, DISPATCH_TIME_FOREVER);
            if (writer.status != AVAssetWriterStatusCompleted)
            {
                error = "AVFoundation : finalisation impossible" + describe (writer.error);
                return false;
            }
            return true;
        }
    }

private:
    static std::string describe (NSError* e)
    {
        if (e == nil)
            return {};
        const char* text = e.localizedDescription.UTF8String;
        return text != nullptr ? std::string (" (") + text + ")" : std::string();
    }

    static void copyPlane (const uint8_t* src, size_t width, size_t rows, uint8_t* dst, size_t dstStride)
    {
        for (size_t y = 0; y < rows; ++y)
            std::memcpy (dst + y * dstStride, src + y * width, width);
    }

    /** AVFoundation entrelace son et image : une piste en avance attend l'autre (on écrit les deux tour à tour). */
    bool waitUntilReady (AVAssetWriterInput* input)
    {
        for (int i = 0; i < 10000; ++i) // 10 s au plus
        {
            if (writer.status != AVAssetWriterStatusWriting)
                return false;
            if (input.readyForMoreMediaData)
                return true;
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        return false;
    }

    EncoderSettings settings;
    AVAssetWriter* writer = nil;
    AVAssetWriterInput* videoInput = nil;
    AVAssetWriterInput* audioInput = nil;
    AVAssetWriterInputPixelBufferAdaptor* adaptor = nil;
    CMAudioFormatDescriptionRef audioFormat = nullptr;
    int64_t framesWritten = 0, audioFramesWritten = 0;
};
} // namespace

std::unique_ptr<Encoder> createEncoder() { return std::make_unique<AVFoundationEncoder>(); }
} // namespace prism::video

#endif
