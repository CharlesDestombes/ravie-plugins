#include "VideoEncoder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace prism::video
{
void rgbaToNv12 (const uint8_t* rgba, int width, int height, uint8_t* nv12)
{
    // BT.709, plage « TV » (16-235) : ce qu'attendent les lecteurs et YouTube
    uint8_t* yPlane = nv12;
    uint8_t* uvPlane = nv12 + (size_t) width * (size_t) height;
    const size_t stride = (size_t) width * 4;
    for (int y = 0; y < height; ++y)
    {
        const uint8_t* src = rgba + (size_t) (height - 1 - y) * stride; // OpenGL : ligne du bas en premier
        uint8_t* dst = yPlane + (size_t) y * (size_t) width;
        for (int x = 0; x < width; ++x, src += 4)
            dst[x] = (uint8_t) (((47 * src[0] + 157 * src[1] + 16 * src[2] + 128) >> 8) + 16);
    }
    for (int y = 0; y < height / 2; ++y)
    {
        const uint8_t* row0 = rgba + (size_t) (height - 1 - 2 * y) * stride;
        const uint8_t* row1 = rgba + (size_t) (height - 2 - 2 * y) * stride;
        uint8_t* dst = uvPlane + (size_t) y * (size_t) width;
        for (int x = 0; x < width / 2; ++x)
        {
            const size_t o = (size_t) x * 8;
            const int r = row0[o] + row0[o + 4] + row1[o] + row1[o + 4];
            const int g = row0[o + 1] + row0[o + 5] + row1[o + 1] + row1[o + 5];
            const int b = row0[o + 2] + row0[o + 6] + row1[o + 2] + row1[o + 6];
            // moyenne des 4 pixels (somme / 4) intégrée au décalage : >> 10 au lieu de >> 8
            dst[2 * x] = (uint8_t) std::min (255, std::max (0, ((-26 * r - 87 * g + 112 * b + 512) >> 10) + 128));
            dst[2 * x + 1] = (uint8_t) std::min (255, std::max (0, ((112 * r - 102 * g - 10 * b + 512) >> 10) + 128));
        }
    }
}
} // namespace prism::video

#if defined(_WIN32)
//==============================================================================
// Windows : Media Foundation
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #include <codecapi.h>
    #include <mfapi.h>
    #include <mferror.h>
    #include <mfidl.h>
    #include <mfreadwrite.h>

    #if defined(_MSC_VER)
        #pragma comment(lib, "mfplat.lib")
        #pragma comment(lib, "mfreadwrite.lib")
        #pragma comment(lib, "mfuuid.lib")
        #pragma comment(lib, "ole32.lib")
    #endif

namespace prism::video
{
namespace
{
template <typename T>
void release (T*& p)
{
    if (p != nullptr)
    {
        p->Release();
        p = nullptr;
    }
}

std::wstring widen (const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, s.data(), (int) s.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, s.data(), (int) s.size(), w.data(), n);
    return w;
}

std::string hex (HRESULT hr)
{
    char buf[32];
    std::snprintf (buf, sizeof (buf), "0x%08lX", (unsigned long) hr);
    return buf;
}

class MediaFoundationEncoder final : public Encoder
{
public:
    ~MediaFoundationEncoder() override { shutdown(); }

    bool open (const EncoderSettings& s, std::string& error) override
    {
        settings = s;
        const HRESULT co = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        comInitialised = SUCCEEDED (co); // RPC_E_CHANGED_MODE : COM est déjà prêt sur ce fil, on continue
        if (FAILED (MFStartup (MF_VERSION, MFSTARTUP_FULL)))
        {
            error = "Media Foundation n'est pas disponible sur ce PC (Windows N : installer le \"Media Feature Pack\").";
            return false;
        }
        mfStarted = true;
        // D'abord avec l'encodeur de la carte graphique (rapide), sinon l'encodeur logiciel de Windows
        HRESULT hr = tryOpen (true);
        if (FAILED (hr))
        {
            releaseWriter();
            DeleteFileW (widen (settings.path).c_str());
            hr = tryOpen (false);
        }
        if (FAILED (hr))
        {
            releaseWriter();
            error = "Windows refuse de creer la video (" + hex (hr) + "). Essaie une resolution plus petite ou 30 images/s.";
            return false;
        }
        return true;
    }

    bool writeFrame (const uint8_t* nv12) override
    {
        if (writer == nullptr)
            return false;
        const DWORD size = (DWORD) ((size_t) settings.width * (size_t) settings.height * 3 / 2);
        const LONGLONG t0 = frameTime (framesWritten), t1 = frameTime (framesWritten + 1);
        const bool ok = writeBuffer (videoStream, nv12, size, t0, t1 - t0);
        ++framesWritten;
        return ok;
    }

    bool writeAudio (const int16_t* interleaved, int numFrames) override
    {
        if (writer == nullptr || numFrames <= 0)
            return writer != nullptr;
        const DWORD size = (DWORD) ((size_t) numFrames * (size_t) settings.channels * sizeof (int16_t));
        const LONGLONG t0 = audioTime (audioWritten), t1 = audioTime (audioWritten + numFrames);
        audioWritten += numFrames;
        return writeBuffer (audioStream, reinterpret_cast<const uint8_t*> (interleaved), size, t0, t1 - t0);
    }

    bool finish (std::string& error) override
    {
        bool ok = writer != nullptr;
        if (writer != nullptr)
        {
            const HRESULT hr = writer->Finalize();
            if (FAILED (hr))
            {
                error = "Finalisation de la video impossible (" + hex (hr) + ")";
                ok = false;
            }
        }
        shutdown();
        return ok;
    }

private:
    LONGLONG frameTime (long long frame) const { return (LONGLONG) ((frame * 10000000LL) / settings.fps); }
    LONGLONG audioTime (long long sample) const { return (LONGLONG) ((sample * 10000000LL) / settings.sampleRate); }

    bool writeBuffer (DWORD stream, const uint8_t* data, DWORD size, LONGLONG time, LONGLONG duration)
    {
        IMFMediaBuffer* buffer = nullptr;
        IMFSample* sample = nullptr;
        BYTE* dst = nullptr;
        HRESULT hr = MFCreateMemoryBuffer (size, &buffer);
        if (SUCCEEDED (hr))
            hr = buffer->Lock (&dst, nullptr, nullptr);
        if (SUCCEEDED (hr))
        {
            std::memcpy (dst, data, size);
            buffer->Unlock();
            hr = buffer->SetCurrentLength (size);
        }
        if (SUCCEEDED (hr))
            hr = MFCreateSample (&sample);
        if (SUCCEEDED (hr))
            hr = sample->AddBuffer (buffer);
        if (SUCCEEDED (hr))
            hr = sample->SetSampleTime (time);
        if (SUCCEEDED (hr))
            hr = sample->SetSampleDuration (duration);
        if (SUCCEEDED (hr))
            hr = writer->WriteSample (stream, sample);
        release (sample);
        release (buffer);
        return SUCCEEDED (hr);
    }

    static void setColour (IMFMediaType* t)
    {
        t->SetUINT32 (MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        t->SetUINT32 (MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
        t->SetUINT32 (MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
        t->SetUINT32 (MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
    }

    HRESULT tryOpen (bool hardware)
    {
        IMFAttributes* attributes = nullptr;
        IMFMediaType *videoOut = nullptr, *videoIn = nullptr, *audioOut = nullptr, *audioIn = nullptr;
        HRESULT hr = MFCreateAttributes (&attributes, 3);
        if (SUCCEEDED (hr))
            hr = attributes->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hardware ? TRUE : FALSE);
        if (SUCCEEDED (hr))
            hr = attributes->SetGUID (MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
        if (SUCCEEDED (hr))
            hr = attributes->SetUINT32 (MF_SINK_WRITER_DISABLE_THROTTLING, TRUE); // on écrit hors temps réel : pas de pause
        const auto path = widen (settings.path);
        if (SUCCEEDED (hr))
            hr = MFCreateSinkWriterFromURL (path.c_str(), nullptr, attributes, &writer);

        // Vidéo : H.264 High, images carrées, progressif
        if (SUCCEEDED (hr))
            hr = MFCreateMediaType (&videoOut);
        if (SUCCEEDED (hr))
        {
            videoOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
            videoOut->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_H264);
            videoOut->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32) settings.videoBitrate);
            videoOut->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            videoOut->SetUINT32 (MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
            MFSetAttributeSize (videoOut, MF_MT_FRAME_SIZE, (UINT32) settings.width, (UINT32) settings.height);
            MFSetAttributeRatio (videoOut, MF_MT_FRAME_RATE, (UINT32) settings.fps, 1);
            MFSetAttributeRatio (videoOut, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            setColour (videoOut);
            hr = writer->AddStream (videoOut, &videoStream);
        }
        if (SUCCEEDED (hr))
            hr = MFCreateMediaType (&videoIn);
        if (SUCCEEDED (hr))
        {
            videoIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
            videoIn->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_NV12);
            videoIn->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            videoIn->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32) settings.width);
            videoIn->SetUINT32 (MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
            MFSetAttributeSize (videoIn, MF_MT_FRAME_SIZE, (UINT32) settings.width, (UINT32) settings.height);
            MFSetAttributeRatio (videoIn, MF_MT_FRAME_RATE, (UINT32) settings.fps, 1);
            MFSetAttributeRatio (videoIn, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            setColour (videoIn);
            hr = writer->SetInputMediaType (videoStream, videoIn, nullptr);
        }

        // Son : AAC 192 kb/s à partir de PCM 16 bits
        if (SUCCEEDED (hr))
            hr = MFCreateMediaType (&audioOut);
        if (SUCCEEDED (hr))
        {
            audioOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            audioOut->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
            audioOut->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            audioOut->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) settings.sampleRate);
            audioOut->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, (UINT32) settings.channels);
            audioOut->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
            hr = writer->AddStream (audioOut, &audioStream);
        }
        if (SUCCEEDED (hr))
            hr = MFCreateMediaType (&audioIn);
        if (SUCCEEDED (hr))
        {
            audioIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            audioIn->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
            audioIn->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            audioIn->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) settings.sampleRate);
            audioIn->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, (UINT32) settings.channels);
            audioIn->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, (UINT32) (settings.channels * 2));
            audioIn->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) (settings.sampleRate * settings.channels * 2));
            audioIn->SetUINT32 (MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
            hr = writer->SetInputMediaType (audioStream, audioIn, nullptr);
        }
        if (SUCCEEDED (hr))
            hr = writer->BeginWriting();

        release (audioIn);
        release (audioOut);
        release (videoIn);
        release (videoOut);
        release (attributes);
        return hr;
    }

    void releaseWriter() { release (writer); }

    void shutdown()
    {
        releaseWriter();
        if (mfStarted)
            MFShutdown();
        if (comInitialised)
            CoUninitialize();
        mfStarted = comInitialised = false;
    }

    EncoderSettings settings;
    IMFSinkWriter* writer = nullptr;
    DWORD videoStream = 0, audioStream = 0;
    long long framesWritten = 0, audioWritten = 0;
    bool comInitialised = false, mfStarted = false;
};
} // namespace

std::unique_ptr<Encoder> createEncoder() { return std::make_unique<MediaFoundationEncoder>(); }
} // namespace prism::video

#elif ! defined(__APPLE__) // Mac : VideoEncoderMac.mm (AVFoundation)
//==============================================================================
// Autres systèmes (outil de test) : ffmpeg. L'image passe par un tuyau, le son par un fichier
// temporaire, puis les deux sont réunis dans le MP4 final.
    #include <csignal>
    #include <unistd.h>

namespace prism::video
{
namespace
{
std::string quote (const std::string& s)
{
    std::string out = "'";
    for (char c : s)
        out += c == '\'' ? std::string ("'\\''") : std::string (1, c);
    return out + "'";
}

class FfmpegEncoder final : public Encoder
{
public:
    ~FfmpegEncoder() override
    {
        if (videoPipe != nullptr)
            pclose (videoPipe);
        if (audioFile != nullptr)
            std::fclose (audioFile);
        cleanup();
    }

    bool open (const EncoderSettings& s, std::string& error) override
    {
        settings = s;
        std::signal (SIGPIPE, SIG_IGN); // ffmpeg absent : une erreur d'écriture plutôt qu'un plantage
        videoTemp = s.path + ".video.mp4";
        audioTemp = s.path + ".audio.raw";
        char size[64];
        std::snprintf (size, sizeof (size), "%dx%d", s.width, s.height);
        const std::string cmd = "ffmpeg -loglevel error -y -f rawvideo -pix_fmt nv12 -s " + std::string (size) + " -r " + std::to_string (s.fps)
                                + " -i - -c:v libx264 -preset veryfast -b:v " + std::to_string (s.videoBitrate)
                                + " -pix_fmt yuv420p -color_range tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 " + quote (videoTemp);
        videoPipe = popen (cmd.c_str(), "w");
        audioFile = std::fopen (audioTemp.c_str(), "wb");
        if (videoPipe == nullptr || audioFile == nullptr)
        {
            error = "ffmpeg introuvable";
            return false;
        }
        return true;
    }

    bool writeFrame (const uint8_t* nv12) override
    {
        const size_t size = (size_t) settings.width * (size_t) settings.height * 3 / 2;
        return videoPipe != nullptr && std::fwrite (nv12, 1, size, videoPipe) == size;
    }

    bool writeAudio (const int16_t* interleaved, int numFrames) override
    {
        const size_t n = (size_t) numFrames * (size_t) settings.channels;
        return audioFile != nullptr && std::fwrite (interleaved, sizeof (int16_t), n, audioFile) == n;
    }

    bool finish (std::string& error) override
    {
        const int videoStatus = videoPipe != nullptr ? pclose (videoPipe) : -1;
        videoPipe = nullptr;
        if (audioFile != nullptr)
            std::fclose (audioFile);
        audioFile = nullptr;
        if (videoStatus != 0)
        {
            error = "ffmpeg a echoue (video)";
            cleanup();
            return false;
        }
        const std::string cmd = "ffmpeg -loglevel error -y -i " + quote (videoTemp) + " -f s16le -ar " + std::to_string (settings.sampleRate) + " -ac "
                                + std::to_string (settings.channels) + " -i " + quote (audioTemp)
                                + " -c:v copy -c:a aac -b:a 192k -movflags +faststart " + quote (settings.path);
        const int status = std::system (cmd.c_str());
        cleanup();
        if (status != 0)
        {
            error = "ffmpeg a echoue (son)";
            return false;
        }
        return true;
    }

private:
    void cleanup()
    {
        if (! videoTemp.empty())
            unlink (videoTemp.c_str());
        if (! audioTemp.empty())
            unlink (audioTemp.c_str());
    }

    EncoderSettings settings;
    FILE* videoPipe = nullptr;
    FILE* audioFile = nullptr;
    std::string videoTemp, audioTemp;
};
} // namespace

std::unique_ptr<Encoder> createEncoder() { return std::make_unique<FfmpegEncoder>(); }
} // namespace prism::video
#endif
