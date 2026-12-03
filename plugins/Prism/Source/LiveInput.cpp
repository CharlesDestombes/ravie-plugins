#include "LiveInput.h"
#include "PluginProcessor.h"

#if PRISM_CAMERA && JUCE_WINDOWS
    #include <juce_video/juce_video.h>
#endif
#if defined(__APPLE__)
    #include "CameraMac.h"
#endif

namespace prism
{
std::function<juce::StringArray()>& cameraListOverride()
{
    static std::function<juce::StringArray()> f;
    return f;
}

std::function<std::unique_ptr<CameraSource> (int, PrismAudioProcessor&)>& cameraOpenOverride()
{
    static std::function<std::unique_ptr<CameraSource> (int, PrismAudioProcessor&)> f;
    return f;
}

namespace
{
#if PRISM_CAMERA && JUCE_WINDOWS
/** Windows : CameraDevice de JUCE (DirectShow), une image RGB neuve à chaque image de la caméra. */
class WindowsCamera final : public CameraSource, private juce::CameraDevice::Listener
{
public:
    WindowsCamera (std::unique_ptr<juce::CameraDevice> d, PrismAudioProcessor& p) : device (std::move (d)), processor (p)
    {
        device->addListener (this);
    }
    ~WindowsCamera() override { device->removeListener (this); }

private:
    void imageReceived (const juce::Image& image) override { processor.pushCameraFrame (image); }
    std::unique_ptr<juce::CameraDevice> device;
    PrismAudioProcessor& processor;
};
#endif

#if defined(__APPLE__)
/** Mac : AVFoundation ; l'image BGRA est copiée dans une juce::Image ARGB (même ordre des octets). */
class AppleCamera final : public CameraSource
{
public:
    std::unique_ptr<video::MacCamera> camera;
};
#endif
} // namespace

bool camerasSupported()
{
#if (PRISM_CAMERA && JUCE_WINDOWS) || defined(__APPLE__)
    return true;
#else
    return cameraOpenOverride() != nullptr;
#endif
}

juce::StringArray listCameras()
{
    if (cameraListOverride())
        return cameraListOverride()();
#if PRISM_CAMERA && JUCE_WINDOWS
    return juce::CameraDevice::getAvailableDevices();
#elif defined(__APPLE__)
    juce::StringArray names;
    for (const auto& n : video::listMacCameras())
        names.add (juce::String::fromUTF8 (n.c_str()));
    return names;
#else
    return {};
#endif
}

std::unique_ptr<CameraSource> openCamera (int index, PrismAudioProcessor& processor, juce::String& error)
{
    if (cameraOpenOverride())
        return cameraOpenOverride() (index, processor);
#if PRISM_CAMERA && JUCE_WINDOWS
    // On demande du 1280 x 720 au plus : assez pour le projecteur, léger pour la carte graphique
    std::unique_ptr<juce::CameraDevice> device (juce::CameraDevice::openDevice (index, 320, 240, 1280, 720, false));
    if (device == nullptr)
    {
        error = "Camera occupee ou inaccessible";
        return nullptr;
    }
    return std::make_unique<WindowsCamera> (std::move (device), processor);
#elif defined(__APPLE__)
    std::string err;
    auto cam = std::make_unique<AppleCamera>();
    cam->camera = video::openMacCamera (index,
        [&processor] (const uint8_t* bgra, int w, int h, int stride)
        {
            if (w <= 0 || h <= 0)
                return;
            juce::Image img (juce::Image::ARGB, w, h, false);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
                std::memcpy (bd.getLinePointer (y), bgra + (size_t) y * (size_t) stride, (size_t) w * 4);
            processor.pushCameraFrame (img);
        },
        err);
    if (cam->camera == nullptr)
    {
        error = juce::String::fromUTF8 (err.c_str());
        return nullptr;
    }
    return cam;
#else
    juce::ignoreUnused (index, processor);
    error = "Pas de camera sur ce systeme";
    return nullptr;
#endif
}
} // namespace prism
