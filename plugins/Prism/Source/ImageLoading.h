#pragma once

#include <juce_graphics/juce_graphics.h>
#include <cstring>
#include <vector>

/* Lecture des photos : orientation EXIF (photos de téléphone tenues à la verticale)
   et réduction de taille propre (moyenne des pixels couverts, pas d'escalier ni de moiré). */
namespace prism::imageload
{
namespace detail
{
    inline int readU16 (const uint8_t* p, bool le) { return le ? (p[0] | (p[1] << 8)) : ((p[0] << 8) | p[1]); }
    inline uint32_t readU32 (const uint8_t* p, bool le)
    {
        return le ? ((uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24))
                  : (((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3]);
    }

    /** Bloc TIFF (en-tête II/MM) : renvoie la valeur du tag Orientation (0x0112) du premier IFD, 1 sinon. */
    inline int orientationFromTiff (const uint8_t* t, size_t n)
    {
        if (n < 8)
            return 1;
        bool le;
        if (t[0] == 'I' && t[1] == 'I') le = true;
        else if (t[0] == 'M' && t[1] == 'M') le = false;
        else return 1;
        if (readU16 (t + 2, le) != 42)
            return 1;
        const uint32_t ifd = readU32 (t + 4, le);
        if ((size_t) ifd + 2 > n)
            return 1;
        const int count = readU16 (t + ifd, le);
        for (int i = 0; i < count; ++i)
        {
            const size_t e = (size_t) ifd + 2 + (size_t) i * 12;
            if (e + 12 > n)
                break;
            if (readU16 (t + e, le) == 0x0112)
            {
                const int v = readU16 (t + e + 8, le); // type SHORT : valeur dans les 2 premiers octets
                return v >= 1 && v <= 8 ? v : 1;
            }
        }
        return 1;
    }
}

/** Orientation EXIF (1 à 8) d'une photo JPEG ou PNG ; 1 si absente ou illisible. */
inline int readOrientation (const void* data, size_t size)
{
    const auto* d = static_cast<const uint8_t*> (data);
    if (size >= 4 && d[0] == 0xFF && d[1] == 0xD8) // JPEG : on parcourt les marqueurs jusqu'à l'image
    {
        size_t pos = 2;
        while (pos + 4 <= size)
        {
            if (d[pos] != 0xFF)
                return 1;
            const uint8_t marker = d[pos + 1];
            if (marker == 0xFF) { ++pos; continue; }                   // octets de remplissage
            if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) { pos += 2; continue; }
            if (marker == 0xDA || marker == 0xD9)                      // début de l'image : plus d'EXIF après
                return 1;
            const size_t len = (size_t) detail::readU16 (d + pos + 2, false);
            if (len < 2 || pos + 2 + len > size)
                return 1;
            if (marker == 0xE1 && len >= 8 && std::memcmp (d + pos + 4, "Exif\0\0", 6) == 0)
                return detail::orientationFromTiff (d + pos + 10, len - 8);
            pos += 2 + len;
        }
        return 1;
    }
    static const uint8_t pngSig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    if (size >= 8 && std::memcmp (d, pngSig, 8) == 0) // PNG : bloc eXIf (avant les données d'image)
    {
        size_t pos = 8;
        while (pos + 12 <= size)
        {
            const size_t len = detail::readU32 (d + pos, false);
            if (pos + 12 + len > size)
                return 1;
            if (std::memcmp (d + pos + 4, "eXIf", 4) == 0)
                return detail::orientationFromTiff (d + pos + 8, len);
            if (std::memcmp (d + pos + 4, "IDAT", 4) == 0 || std::memcmp (d + pos + 4, "IEND", 4) == 0)
                return 1;
            pos += 12 + len;
        }
    }
    return 1;
}

/** Remet l'image à l'endroit selon l'orientation EXIF (6 = tournée d'un quart de tour à droite, etc.). */
inline juce::Image applyOrientation (const juce::Image& src, int orientation)
{
    if (orientation <= 1 || orientation > 8 || ! src.isValid())
        return src;
    const auto in = src.convertedToFormat (juce::Image::ARGB);
    const int W = in.getWidth(), H = in.getHeight();
    const bool swap = orientation >= 5;
    juce::Image out (juce::Image::ARGB, swap ? H : W, swap ? W : H, false);
    const juce::Image::BitmapData s (in, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData o (out, juce::Image::BitmapData::writeOnly);
    for (int dy = 0; dy < out.getHeight(); ++dy)
    {
        auto* row = reinterpret_cast<uint32_t*> (o.getLinePointer (dy));
        for (int dx = 0; dx < out.getWidth(); ++dx)
        {
            int sx = dx, sy = dy;
            switch (orientation)
            {
                case 2: sx = W - 1 - dx; break;                       // miroir horizontal
                case 3: sx = W - 1 - dx; sy = H - 1 - dy; break;      // demi-tour
                case 4: sy = H - 1 - dy; break;                       // miroir vertical
                case 5: sx = dy; sy = dx; break;                      // transposée
                case 6: sx = dy; sy = H - 1 - dx; break;              // quart de tour à droite
                case 7: sx = W - 1 - dy; sy = H - 1 - dx; break;      // transverse
                case 8: sx = W - 1 - dy; sy = dx; break;              // quart de tour à gauche
                default: break;
            }
            row[dx] = *reinterpret_cast<const uint32_t*> (s.getPixelPointer (sx, sy));
        }
    }
    return out;
}

/** Réduction par moyenne des pixels couverts (filtre « boîte » exact, en deux passes).
    Bien plus net et sans moiré que le rééchantillonnage bilinéaire quand on divise par 2 ou plus. */
inline juce::Image downscale (const juce::Image& src, int newW, int newH)
{
    const auto in = src.convertedToFormat (juce::Image::ARGB);
    const int W = in.getWidth(), H = in.getHeight();
    newW = juce::jlimit (1, W, newW);
    newH = juce::jlimit (1, H, newH);
    if (newW == W && newH == H)
        return in;

    // Poids de chaque pixel source pour chaque pixel de sortie, sur un axe
    struct Tap { int first; std::vector<float> w; };
    auto weights = [] (int from, int to)
    {
        std::vector<Tap> taps ((size_t) to);
        const double k = (double) from / to;
        for (int i = 0; i < to; ++i)
        {
            const double a = i * k, b = (i + 1) * k;
            auto& t = taps[(size_t) i];
            t.first = (int) a;
            const int last = juce::jmin (from - 1, (int) std::ceil (b) - 1);
            for (int j = t.first; j <= last; ++j)
                t.w.push_back ((float) ((juce::jmin (b, j + 1.0) - juce::jmax (a, (double) j)) / k));
        }
        return taps;
    };
    const auto tx = weights (W, newW), ty = weights (H, newH);

    // Passe horizontale : W x H -> newW x H (flottants, 4 canaux)
    std::vector<float> mid ((size_t) newW * (size_t) H * 4);
    {
        const juce::Image::BitmapData s (in, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < H; ++y)
        {
            const auto* line = s.getLinePointer (y);
            float* m = mid.data() + (size_t) y * (size_t) newW * 4;
            for (int x = 0; x < newW; ++x)
            {
                const auto& t = tx[(size_t) x];
                float acc[4] = { 0, 0, 0, 0 };
                for (size_t j = 0; j < t.w.size(); ++j)
                {
                    const auto* p = line + (size_t) (t.first + (int) j) * (size_t) s.pixelStride;
                    for (int c = 0; c < 4; ++c)
                        acc[c] += t.w[j] * p[c];
                }
                for (int c = 0; c < 4; ++c)
                    m[x * 4 + c] = acc[c];
            }
        }
    }
    // Passe verticale : newW x H -> newW x newH
    juce::Image out (juce::Image::ARGB, newW, newH, false);
    juce::Image::BitmapData o (out, juce::Image::BitmapData::writeOnly);
    std::vector<float> acc ((size_t) newW * 4);
    for (int y = 0; y < newH; ++y)
    {
        const auto& t = ty[(size_t) y];
        std::fill (acc.begin(), acc.end(), 0.0f);
        for (size_t j = 0; j < t.w.size(); ++j)
        {
            const float* m = mid.data() + (size_t) (t.first + (int) j) * (size_t) newW * 4;
            for (size_t i = 0; i < acc.size(); ++i)
                acc[i] += t.w[j] * m[i];
        }
        auto* line = o.getLinePointer (y);
        for (int x = 0; x < newW; ++x)
            for (int c = 0; c < 4; ++c)
                line[(size_t) x * (size_t) o.pixelStride + (size_t) c] = (uint8_t) juce::jlimit (0, 255, (int) (acc[(size_t) (x * 4 + c)] + 0.5f));
    }
    return out;
}

/** Taille de chargement d'une photo (largeur x hauteur déjà à l'endroit) :
    juste assez pour REMPLIR un écran screenW x screenH sans agrandir (mode COVER),
    jamais plus grande que l'original ni que maxSide. */
inline juce::Point<int> fitForScreen (int w, int h, int screenW, int screenH, int maxSide)
{
    double k = juce::jmax ((double) screenW / w, (double) screenH / h);
    k = juce::jmin (k, 1.0, (double) maxSide / juce::jmax (w, h));
    return { juce::jmax (1, juce::roundToInt (w * k)), juce::jmax (1, juce::roundToInt (h * k)) };
}
} // namespace prism::imageload
