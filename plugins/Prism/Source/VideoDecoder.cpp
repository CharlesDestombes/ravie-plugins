#include "VideoDecoder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace prism::video
{
void shrinkAndRotate (const uint8_t* src, int width, int height, int stride, int rotation, int maxSide, DecodedFrame& out)
{
    width = std::max (1, width);
    height = std::max (1, height);
    const double k = std::min (1.0, (double) std::max (16, maxSide) / (double) std::max (width, height));
    const int sw = std::max (1, (int) std::lround (width * k)), sh = std::max (1, (int) std::lround (height * k));

    // 1. Réduction : chaque pixel de sortie = moyenne du rectangle de pixels qu'il recouvre
    std::vector<int> x0 ((size_t) sw + 1);
    for (int x = 0; x <= sw; ++x)
        x0[(size_t) x] = std::min (width, (int) ((long long) x * width / sw));
    std::vector<uint8_t> small ((size_t) sw * (size_t) sh * 4);
    std::vector<uint32_t> acc ((size_t) sw * 3);
    for (int y = 0; y < sh; ++y)
    {
        const int ya = (int) ((long long) y * height / sh);
        const int yb = std::max (ya + 1, (int) ((long long) (y + 1) * height / sh));
        std::fill (acc.begin(), acc.end(), 0u);
        for (int sy = ya; sy < yb; ++sy)
        {
            const uint8_t* row = src + (std::ptrdiff_t) sy * stride;
            for (int x = 0; x < sw; ++x)
            {
                const int xa = x0[(size_t) x], xb = std::max (xa + 1, x0[(size_t) x + 1]);
                uint32_t b = 0, g = 0, r = 0;
                for (int sx = xa; sx < xb; ++sx)
                {
                    const uint8_t* p = row + (size_t) sx * 4;
                    b += p[0];
                    g += p[1];
                    r += p[2];
                }
                acc[(size_t) x * 3] += b;
                acc[(size_t) x * 3 + 1] += g;
                acc[(size_t) x * 3 + 2] += r;
            }
        }
        uint8_t* dst = small.data() + (size_t) y * (size_t) sw * 4;
        for (int x = 0; x < sw; ++x)
        {
            const int xa = x0[(size_t) x], xb = std::max (xa + 1, x0[(size_t) x + 1]);
            const uint32_t n = (uint32_t) ((xb - xa) * (yb - ya));
            dst[x * 4] = (uint8_t) ((acc[(size_t) x * 3] + n / 2) / n);
            dst[x * 4 + 1] = (uint8_t) ((acc[(size_t) x * 3 + 1] + n / 2) / n);
            dst[x * 4 + 2] = (uint8_t) ((acc[(size_t) x * 3 + 2] + n / 2) / n);
            dst[x * 4 + 3] = 255;
        }
    }

    // 2. Rotation horaire (vidéo filmée en hauteur : l'image est rangée couchée dans le fichier)
    rotation = ((rotation % 360) + 360) % 360;
    rotation = (rotation + 45) / 90 * 90 % 360;
    if (rotation == 0)
    {
        out.bgra = std::move (small);
        out.width = sw;
        out.height = sh;
        return;
    }
    const bool swap = rotation == 90 || rotation == 270;
    out.width = swap ? sh : sw;
    out.height = swap ? sw : sh;
    out.bgra.resize ((size_t) out.width * (size_t) out.height * 4);
    auto* o = reinterpret_cast<uint32_t*> (out.bgra.data());
    const auto* s = reinterpret_cast<const uint32_t*> (small.data());
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x)
        {
            int sx, sy;
            if (rotation == 90) { sx = y; sy = sh - 1 - x; }          // haut de l'image = côté gauche du fichier
            else if (rotation == 180) { sx = sw - 1 - x; sy = sh - 1 - y; }
            else { sx = sw - 1 - y; sy = x; }                        // 270
            o[(size_t) y * (size_t) out.width + (size_t) x] = s[(size_t) sy * (size_t) sw + (size_t) sx];
        }
}
} // namespace prism::video

#if defined(_WIN32)
//==============================================================================
// Windows : Media Foundation (lecteur de source, conversion en RGB32 par le processeur vidéo)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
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
struct ComPtr
{
    T* p = nullptr;
    ~ComPtr() { reset(); }
    void reset()
    {
        if (p != nullptr)
            p->Release();
        p = nullptr;
    }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

std::wstring widen (const std::string& utf8)
{
    if (utf8.empty())
        return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, utf8.c_str(), (int) utf8.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, utf8.c_str(), (int) utf8.size(), w.data(), n);
    return w;
}

std::string hresultText (const char* what, HRESULT hr)
{
    char buf[96];
    std::snprintf (buf, sizeof (buf), "%s (0x%08lX)", what, (unsigned long) hr);
    return buf;
}

/** Taille, pas des lignes et zone visible de l'image décodée (le décodeur H.264 arrondit à 16 lignes). */
struct Layout
{
    UINT32 width = 0, height = 0, cropX = 0, cropY = 0, cropW = 0, cropH = 0;
    LONG stride = 0;
};

bool readLayout (IMFSourceReader* reader, Layout& l)
{
    ComPtr<IMFMediaType> type;
    if (FAILED (reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, type.put())))
        return false;
    if (FAILED (MFGetAttributeSize (type.p, MF_MT_FRAME_SIZE, &l.width, &l.height)) || l.width == 0 || l.height == 0)
        return false;
    UINT32 s = 0;
    if (SUCCEEDED (type->GetUINT32 (MF_MT_DEFAULT_STRIDE, &s)))
        l.stride = (LONG) (INT32) s;
    else if (FAILED (MFGetStrideForBitmapInfoHeader (MFVideoFormat_RGB32.Data1, l.width, &l.stride)))
        l.stride = -(LONG) l.width * 4; // RGB sans indication : rangé de bas en haut (convention Windows)
    l.cropX = l.cropY = 0;
    l.cropW = l.width;
    l.cropH = l.height;
    MFVideoArea area {};
    if (SUCCEEDED (type->GetBlob (MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8*) &area, (UINT32) sizeof (area), nullptr)))
    {
        const int x = area.OffsetX.value, y = area.OffsetY.value;
        const int w = (int) area.Area.cx, h = (int) area.Area.cy;
        if (x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= (int) l.width && y + h <= (int) l.height)
        {
            l.cropX = (UINT32) x;
            l.cropY = (UINT32) y;
            l.cropW = (UINT32) w;
            l.cropH = (UINT32) h;
        }
    }
    return true;
}
} // namespace

bool decodeVideo (const DecodeSettings& settings, const std::function<void (double)>& onInfo,
                  const std::function<bool (DecodedFrame&)>& onFrame, std::string& error)
{
    const HRESULT co = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    const bool coOwned = SUCCEEDED (co);
    if (FAILED (MFStartup (MF_VERSION, MFSTARTUP_FULL)))
    {
        error = "Media Foundation indisponible";
        if (coOwned)
            CoUninitialize();
        return false;
    }
    bool ok = false;
    {
        ComPtr<IMFAttributes> attr;
        ComPtr<IMFSourceReader> reader;
        HRESULT hr = MFCreateAttributes (attr.put(), 2);
        if (SUCCEEDED (hr))
            hr = attr->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE); // YUV -> RGB32 par Windows
        if (SUCCEEDED (hr))
            hr = MFCreateSourceReaderFromURL (widen (settings.path).c_str(), attr.p, reader.put());
        if (FAILED (hr))
            error = hresultText ("Format video non lu par Windows", hr);

        int rotation = 0;
        double fps = 0.0;
        if (SUCCEEDED (hr))
        {
            reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
            hr = reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
            if (FAILED (hr))
                error = "Pas d'image dans ce fichier";
        }
        if (SUCCEEDED (hr))
        {
            ComPtr<IMFMediaType> native;
            if (SUCCEEDED (reader->GetNativeMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, native.put())))
            {
                UINT32 rot = 0;
                if (SUCCEEDED (native->GetUINT32 (MF_MT_VIDEO_ROTATION, &rot)))
                    rotation = (int) rot; // rotation de l'image rangée, sens inverse des aiguilles : on la redresse en sens horaire
                UINT32 num = 0, den = 0;
                if (SUCCEEDED (MFGetAttributeRatio (native.p, MF_MT_FRAME_RATE, &num, &den)) && den > 0)
                    fps = (double) num / (double) den;
            }
            ComPtr<IMFMediaType> type;
            hr = MFCreateMediaType (type.put());
            if (SUCCEEDED (hr))
                hr = type->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
            if (SUCCEEDED (hr))
                hr = type->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
            if (SUCCEEDED (hr))
                hr = reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, type.p);
            if (FAILED (hr))
                error = hresultText ("Windows ne sait pas decoder ce clip (codec manquant ?)", hr);
        }
        Layout layout;
        if (SUCCEEDED (hr) && ! readLayout (reader.p, layout))
        {
            hr = E_FAIL;
            error = "Taille de l'image inconnue";
        }
        if (SUCCEEDED (hr))
        {
            onInfo (fps);
            DecodedFrame frame;
            int frames = 0;
            for (;;)
            {
                DWORD stream = 0, flags = 0;
                LONGLONG stamp = 0;
                ComPtr<IMFSample> sample;
                hr = reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &stream, &flags, &stamp, sample.put());
                if (FAILED (hr))
                {
                    error = hresultText ("Erreur de lecture du clip", hr);
                    break;
                }
                if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) != 0 && ! readLayout (reader.p, layout))
                    break;
                if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
                    break;
                if (! sample)
                    continue;
                const double seconds = (double) stamp / 1.0e7;
                if (seconds > settings.maxSeconds)
                    break;
                ComPtr<IMFMediaBuffer> buffer;
                if (FAILED (sample->ConvertToContiguousBuffer (buffer.put())))
                    continue;
                BYTE* scan0 = nullptr;
                LONG pitch = 0;
                ComPtr<IMF2DBuffer> buffer2d;
                bool locked2d = SUCCEEDED (buffer->QueryInterface (__uuidof (IMF2DBuffer), reinterpret_cast<void**> (buffer2d.put())))
                                && SUCCEEDED (buffer2d->Lock2D (&scan0, &pitch));
                DWORD maxLen = 0, curLen = 0;
                if (! locked2d)
                {
                    BYTE* data = nullptr;
                    if (FAILED (buffer->Lock (&data, &maxLen, &curLen)))
                        continue;
                    pitch = layout.stride;
                    // pas négatif : la première ligne en mémoire est celle du bas
                    scan0 = pitch < 0 ? data + (size_t) (-pitch) * (layout.height - 1) : data;
                    if ((size_t) curLen < (size_t) std::abs (pitch) * layout.height)
                    {
                        buffer->Unlock();
                        continue;
                    }
                }
                const BYTE* top = scan0 + (std::ptrdiff_t) layout.cropY * pitch + (std::ptrdiff_t) layout.cropX * 4;
                shrinkAndRotate (top, (int) layout.cropW, (int) layout.cropH, (int) pitch, rotation, settings.maxSide, frame);
                if (locked2d)
                    buffer2d->Unlock2D();
                else
                    buffer->Unlock();
                frame.seconds = seconds;
                ++frames;
                if (! onFrame (frame))
                    break;
            }
            ok = frames > 0;
            if (! ok && error.empty())
                error = "Aucune image lue dans ce clip";
        }
    }
    MFShutdown();
    if (coOwned)
        CoUninitialize();
    return ok;
}
} // namespace prism::video

#elif ! defined(__APPLE__)
//==============================================================================
// Ailleurs (Linux, outil de test) : ffprobe / ffmpeg en ligne de commande
namespace prism::video
{
namespace
{
std::string quoted (const std::string& s)
{
    std::string q = "'";
    for (char c : s)
        q += c == '\'' ? std::string ("'\\''") : std::string (1, c);
    return q + "'";
}
} // namespace

bool decodeVideo (const DecodeSettings& settings, const std::function<void (double)>& onInfo,
                  const std::function<bool (DecodedFrame&)>& onFrame, std::string& error)
{
    // Taille et cadence (sans rotation automatique : les clips de test sont droits)
    int w = 0, h = 0;
    double fps = 0.0;
    {
        const std::string cmd = "ffprobe -v error -select_streams v:0 -show_entries stream=width,height,r_frame_rate "
                                "-of csv=p=0 " + quoted (settings.path) + " 2>/dev/null";
        FILE* p = popen (cmd.c_str(), "r");
        if (p == nullptr)
        {
            error = "ffprobe introuvable";
            return false;
        }
        char line[256] = {};
        if (std::fgets (line, sizeof (line), p) != nullptr)
        {
            int num = 0, den = 1;
            if (std::sscanf (line, "%d,%d,%d/%d", &w, &h, &num, &den) >= 2 && den > 0)
                fps = (double) num / den;
        }
        pclose (p);
    }
    if (w <= 0 || h <= 0)
    {
        error = "Format video non lu (ffprobe)";
        return false;
    }
    const double k = std::min (1.0, (double) settings.maxSide / std::max (w, h));
    const int ow = std::max (2, (int) std::lround (w * k)), oh = std::max (2, (int) std::lround (h * k));
    char filter[64];
    std::snprintf (filter, sizeof (filter), "scale=%d:%d:flags=area", ow, oh);
    char seconds[32];
    std::snprintf (seconds, sizeof (seconds), "%.3f", settings.maxSeconds);
    const std::string cmd = "ffmpeg -v error -noautorotate -i " + quoted (settings.path) + " -t " + seconds + " -an -vf " + filter
                            + " -fps_mode passthrough -f rawvideo -pix_fmt bgra - 2>/dev/null";
    FILE* p = popen (cmd.c_str(), "r");
    if (p == nullptr)
    {
        error = "ffmpeg introuvable";
        return false;
    }
    onInfo (fps);
    std::vector<uint8_t> raw ((size_t) ow * (size_t) oh * 4);
    DecodedFrame frame;
    int frames = 0;
    while (std::fread (raw.data(), 1, raw.size(), p) == raw.size())
    {
        shrinkAndRotate (raw.data(), ow, oh, ow * 4, 0, settings.maxSide, frame);
        frame.seconds = fps > 0.0 ? frames / fps : frames / 30.0;
        ++frames;
        if (! onFrame (frame))
            break;
    }
    pclose (p);
    if (frames == 0)
        error = "Aucune image lue dans ce clip";
    return frames > 0;
}
} // namespace prism::video
#endif
