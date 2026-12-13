#pragma once
// Morceaux réels pour le banc : un WAV (16/24/32 bits ou flottant, mono ou stéréo, toute fréquence)
// et, si on l'a, un fichier de vérité :
//   bpm 141.0 0.0727     (tempo constant et instant du 1er temps, en s)
//   kick 15.392          (un vrai kick par ligne)
//   zone 170.3 219.0     (passage sans kick : tout kick détecté y est faux)
// Sans vérité, le banc affiche seulement ce que Prism a trouvé (kicks par minute, BPM affiché).

#include "Synth.h"

#include <fstream>
#include <sstream>
#include <cstring>
#include <iterator>

namespace bench
{
inline bool readWav (const std::string& path, std::vector<float>& out)
{
    std::ifstream f (path, std::ios::binary);
    if (! f)
        return false;
    std::vector<char> d ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) != 0 || std::memcmp (d.data() + 8, "WAVE", 4) != 0)
        return false;
    auto u16 = [&] (size_t p) { return (uint32_t) (uint8_t) d[p] | ((uint32_t) (uint8_t) d[p + 1] << 8); };
    auto u32 = [&] (size_t p) { return u16 (p) | (u16 (p + 2) << 16); };
    int format = 0, channels = 0, bits = 0;
    double rate = 0.0;
    size_t dataPos = 0, dataLen = 0;
    for (size_t p = 12; p + 8 <= d.size();)
    {
        const uint32_t len = u32 (p + 4);
        if (std::memcmp (d.data() + p, "fmt ", 4) == 0)
        {
            format = (int) u16 (p + 8);
            channels = (int) u16 (p + 10);
            rate = (double) u32 (p + 12);
            bits = (int) u16 (p + 22);
            if (format == 0xFFFE && len >= 26)
                format = (int) u16 (p + 32); // WAVE_FORMAT_EXTENSIBLE : sous-format
        }
        else if (std::memcmp (d.data() + p, "data", 4) == 0)
        {
            dataPos = p + 8;
            dataLen = std::min<size_t> (len, d.size() - dataPos);
        }
        p += 8 + len + (len & 1);
    }
    if (dataPos == 0 || channels < 1 || rate <= 0.0 || ! (format == 1 || format == 3))
        return false;
    const int bytes = bits / 8;
    const size_t frames = dataLen / (size_t) (bytes * channels);
    std::vector<float> mono (frames);
    for (size_t i = 0; i < frames; ++i)
    {
        double s = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            const char* q = d.data() + dataPos + (i * channels + c) * bytes;
            double v = 0.0;
            if (format == 3 && bits == 32)
            {
                float fv;
                std::memcpy (&fv, q, 4);
                v = fv;
            }
            else if (bits == 16)
                v = (int16_t) ((uint8_t) q[0] | ((uint8_t) q[1] << 8)) / 32768.0;
            else if (bits == 24)
                v = (double) ((int32_t) (((uint32_t) (uint8_t) q[0] << 8) | ((uint32_t) (uint8_t) q[1] << 16) | ((uint32_t) (uint8_t) q[2] << 24)) >> 8) / 8388608.0;
            else if (bits == 32)
                v = (int32_t) ((uint32_t) (uint8_t) q[0] | ((uint32_t) (uint8_t) q[1] << 8) | ((uint32_t) (uint8_t) q[2] << 16) | ((uint32_t) (uint8_t) q[3] << 24))
                    / 2147483648.0;
            s += v;
        }
        mono[i] = (float) (s / channels); // comme Prism : moyenne des canaux
    }
    // Rééchantillonnage linéaire à la fréquence du banc
    const double ratio = rate / sr;
    out.resize ((size_t) (frames / ratio));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double x = i * ratio;
        const size_t a = std::min (frames - 1, (size_t) x);
        const size_t b = std::min (frames - 1, a + 1);
        out[i] = (float) (mono[a] + (x - a) * (mono[b] - mono[a]));
    }
    return true;
}

// Fichier brut flottant 32 bits mono à 48 kHz (sortie de ffmpeg -f f32le -ac 1 -ar 48000)
inline bool readRaw (const std::string& path, std::vector<float>& out)
{
    std::ifstream f (path, std::ios::binary | std::ios::ate);
    if (! f)
        return false;
    const auto n = (size_t) f.tellg() / sizeof (float);
    out.resize (n);
    f.seekg (0);
    f.read ((char*) out.data(), (std::streamsize) (n * sizeof (float)));
    return true;
}

inline bool loadReal (const std::string& audioPath, const std::string& truthPath, Track& tr, bool& hasTruth)
{
    tr.name = audioPath.substr (audioPath.find_last_of ("/\\") + 1);
    const bool isWav = audioPath.size() > 4 && (audioPath.substr (audioPath.size() - 4) == ".wav" || audioPath.substr (audioPath.size() - 4) == ".WAV");
    if (! (isWav ? readWav (audioPath, tr.audio) : readRaw (audioPath, tr.audio)))
        return false;
    hasTruth = false;
    tr.tempoSegments = { { 0.0, 120.0 } };
    if (truthPath.empty())
        return true;
    std::ifstream t (truthPath);
    if (! t)
        return false;
    std::string line;
    double t0 = 0.0, bpm = 0.0;
    while (std::getline (t, line))
    {
        std::istringstream ls (line);
        std::string key;
        ls >> key;
        if (key == "bpm")
            ls >> bpm >> t0;
        else if (key == "kick")
        {
            double k;
            ls >> k;
            tr.kicks.push_back (k);
        }
        else if (key == "zone")
        {
            double a, b;
            ls >> a >> b;
            tr.noKickZones.push_back ({ a, b });
        }
    }
    if (bpm <= 0.0)
        return false;
    tr.tempoSegments = { { 0.0, bpm } };
    const double dur = tr.audio.size() / sr;
    for (double b = t0; b < dur; b += 60.0 / bpm)
        tr.beats.push_back (b);
    std::sort (tr.kicks.begin(), tr.kicks.end());
    tr.measureFrom = tr.kicks.empty() ? 0.0 : tr.kicks.front();
    hasTruth = true;
    return true;
}
} // namespace bench
