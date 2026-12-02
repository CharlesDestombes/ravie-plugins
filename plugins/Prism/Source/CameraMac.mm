// Caméra en direct de PRISM sur Mac : AVFoundation (AVCaptureSession + sortie vidéo BGRA).
// Compilé avec ARC (-fobjc-arc).

#include "CameraMac.h"

#if defined(__APPLE__)

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include <atomic>

#if ! __has_feature(objc_arc)
    #error "CameraMac.mm doit etre compile avec -fobjc-arc"
#endif

using FrameCallback = std::function<void (const uint8_t*, int, int, int)>;

@interface RaviePrismCameraDelegate : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
{
@public
    FrameCallback onFrame;
}
@end

@implementation RaviePrismCameraDelegate
- (void)captureOutput:(AVCaptureOutput*)output didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer fromConnection:(AVCaptureConnection*)connection
{
    (void) output;
    (void) connection;
    CVImageBufferRef image = CMSampleBufferGetImageBuffer (sampleBuffer);
    if (image == nullptr || ! onFrame)
        return;
    if (CVPixelBufferLockBaseAddress (image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
        return;
    const auto* base = static_cast<const uint8_t*> (CVPixelBufferGetBaseAddress (image));
    if (base != nullptr)
        onFrame (base, (int) CVPixelBufferGetWidth (image), (int) CVPixelBufferGetHeight (image), (int) CVPixelBufferGetBytesPerRow (image));
    CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
}
@end

namespace prism::video
{
namespace
{
NSArray<AVCaptureDevice*>* captureDevices()
{
    NSMutableArray<AVCaptureDeviceType>* types = [NSMutableArray arrayWithObject:AVCaptureDeviceTypeBuiltInWideAngleCamera];
    if (@available (macOS 14.0, *))
        [types addObject:AVCaptureDeviceTypeExternal];
    else
        [types addObject:AVCaptureDeviceTypeExternalUnknown];
    AVCaptureDeviceDiscoverySession* discovery = [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes:types
                                                                                                        mediaType:AVMediaTypeVideo
                                                                                                         position:AVCaptureDevicePositionUnspecified];
    return discovery.devices;
}

class AVCamera final : public MacCamera
{
public:
    ~AVCamera() override
    {
        @autoreleasepool
        {
            // Plus d'image après la destruction : arrêt, plus de délégué, file vidée
            stopped->store (true);
            if (session != nil)
                [session stopRunning];
            if (output != nil)
                [output setSampleBufferDelegate:nil queue:nil];
            if (queue != nil)
                dispatch_sync (queue, ^{});
            if (delegate != nil)
                delegate->onFrame = nullptr;
        }
    }

    bool start (AVCaptureDevice* device, FrameCallback callback, std::string& error)
    {
        NSError* err = nil;
        AVCaptureDeviceInput* input = [AVCaptureDeviceInput deviceInputWithDevice:device error:&err];
        if (input == nil)
        {
            error = "Camera occupee ou inaccessible";
            return false;
        }
        session = [[AVCaptureSession alloc] init];
        if ([session canSetSessionPreset:AVCaptureSessionPreset1280x720])
            session.sessionPreset = AVCaptureSessionPreset1280x720;
        if (! [session canAddInput:input])
        {
            error = "Camera inaccessible";
            return false;
        }
        [session addInput:input];
        output = [[AVCaptureVideoDataOutput alloc] init];
        output.videoSettings = @{ (NSString*) kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA) };
        output.alwaysDiscardsLateVideoFrames = YES;
        delegate = [[RaviePrismCameraDelegate alloc] init];
        delegate->onFrame = std::move (callback);
        queue = dispatch_queue_create ("ravie.prism.camera", DISPATCH_QUEUE_SERIAL);
        [output setSampleBufferDelegate:delegate queue:queue];
        if (! [session canAddOutput:output])
        {
            error = "Camera inaccessible";
            return false;
        }
        [session addOutput:output];
        AVCaptureSession* s = session;
        // Autorisation : demandée la première fois, la caméra démarre quand elle est accordée
        switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo])
        {
            case AVAuthorizationStatusAuthorized:
                [s startRunning];
                return true;
            case AVAuthorizationStatusNotDetermined:
            {
                auto flag = stopped; // la caméra peut avoir été fermée avant la réponse
                [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo
                                         completionHandler:^(BOOL granted) {
                                             if (granted && ! flag->load())
                                                 [s startRunning];
                                         }];
                return true;
            }
            default:
                error = "Camera refusee : Reglages Systeme > Confidentialite > Camera > RAVIE Prism Live";
                return false;
        }
    }

private:
    AVCaptureSession* session = nil;
    AVCaptureVideoDataOutput* output = nil;
    RaviePrismCameraDelegate* delegate = nil;
    dispatch_queue_t queue = nil;
    std::shared_ptr<std::atomic<bool>> stopped = std::make_shared<std::atomic<bool>> (false);
};
} // namespace

std::vector<std::string> listMacCameras()
{
    std::vector<std::string> names;
    @autoreleasepool
    {
        for (AVCaptureDevice* d in captureDevices())
            names.push_back (d.localizedName != nil ? std::string ([d.localizedName UTF8String]) : std::string ("Camera"));
    }
    return names;
}

std::unique_ptr<MacCamera> openMacCamera (int index, std::function<void (const uint8_t*, int, int, int)> onFrame, std::string& error)
{
    @autoreleasepool
    {
        NSArray<AVCaptureDevice*>* devices = captureDevices();
        if (index < 0 || index >= (int) devices.count)
        {
            error = "Camera introuvable";
            return nullptr;
        }
        auto cam = std::make_unique<AVCamera>();
        if (! cam->start (devices[(NSUInteger) index], std::move (onFrame), error))
            return nullptr;
        return cam;
    }
}
} // namespace prism::video
#endif
