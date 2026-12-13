// Banc d'essai de la détection du kick (Analyzer.h) et du tempo (TempoDetector.h) de Prism Live.
// Construit des boucles synthétiques réalistes, les passe dans l'analyse comme le ferait l'appli
// (blocs de 512 échantillons à 48 kHz) et mesure : faux kicks, kicks manqués, BPM trouvé, calage des temps.
//
//   ./build.sh && ./tempo-kick-test            (résumé)
//   ./tempo-kick-test --wav dossier            (écrit aussi les boucles en WAV pour les écouter)
//   ./tempo-kick-test --check                  (code de sortie 1 si un seuil n'est pas tenu)

#include "Analyzer.h"
#include "TempoDetector.h"
#include "Scenarios.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

using namespace bench;

#ifndef PRISM_TEMPO_FOLLOWER
// Ancienne logique de PrismAudioProcessor::runLiveClock (partie « tempo détecté »), pour comparer
struct TempoFollowerCompat
{
    double jumpCandidate = 0.0;
    int jumpVotes = 0;
    bool locked = false;
    void follow (const prism::TempoDetector::Estimate& est, bool fresh, int n, double sampleRate, double& ppq, double& bpm)
    {
        if (! (fresh && est.confidence > 0.12))
            return;
        locked = false;
        const double d = est.bpm;
        if (std::abs (d - bpm) / bpm < 0.03)
        {
            bpm += 0.35 * (d - bpm);
            jumpVotes = 0;
            locked = true;
        }
        else
        {
            jumpVotes = std::abs (d - jumpCandidate) / d < 0.02 ? jumpVotes + 1 : 1;
            jumpCandidate = d;
            if (jumpVotes >= 3)
            {
                bpm = d;
                jumpVotes = 0;
                locked = true;
            }
        }
        if (locked)
        {
            const double ppqEnd = ppq + n / sampleRate * bpm / 60.0;
            double err = est.phase - (ppqEnd - std::floor (ppqEnd));
            err -= std::round (err);
            ppq += std::clamp (0.5 * err, -0.15, 0.15);
        }
    }
};
#endif

struct Result
{
    int truth = 0, hit = 0, falseKicks = 0, missed = 0, breakFalse = 0;
    double lockedPct = 0.0, phaseSigned = 0.0, bpmMeanErr = 0.0, bpmMaxErr = 0.0, within01 = 0.0, phaseMs = 0.0, lockTime = -1.0, displayed = 0.0;
};

static Result run (const Track& tr)
{
    const int block = 512;
    prism::Analyzer analyzer;
    analyzer.prepare (sr);
    prism::Features features;
    prism::TempoDetector tempo;
    tempo.prepare (sr);
    tempo.minBpm = tr.minBpm;
#ifdef PRISM_TEMPO_FOLLOWER
    prism::TempoFollower follower;
#else
    TempoFollowerCompat follower;
#endif
    double ppq = 0.0, bpm = 120.0;
    std::vector<double> detections;
    uint32_t seen = 0;
    Result r;
    double errSum = 0.0, phaseSum = 0.0;
    int errCount = 0, phaseCount = 0, within = 0, lockedCount = 0, checks = 0;
    double phaseSignedSum = 0.0;
    double lastBad = 0.0;
    const int total = (int) tr.audio.size();
    for (int pos = 0; pos + block <= total; pos += block)
    {
        const float* x = tr.audio.data() + pos;
#ifdef PRISM_ANALYZER_GRID
        analyzer.setBeatGrid (ppq, bpm, follower.locked);
#endif
        analyzer.process (x, nullptr, block, 0.5f, features);
        const uint32_t k = features.kickCount.load();
        const double tEnd = (pos + block) / sr;
        for (uint32_t i = seen; i < k; ++i)
        {
            detections.push_back (tEnd);
#ifdef PRISM_ANALYZER_GRID
            tempo.noteKick();
#endif
        }
        seen = k;

        const bool fresh = tempo.process (x, nullptr, block);
        #ifdef PRISM_ANALYZER_GRID
        // Comme PrismAudioProcessor::runLiveClock : un kick dans les 2 dernières mesures ?
        const bool kicksPresent = analyzer.samplesSinceKick() < (long long) (8.0 * 60.0 / bpm * sr);
        follower.follow (tempo.latest(), fresh, block, sr, ppq, bpm, kicksPresent);
#else
        follower.follow (tempo.latest(), fresh, block, sr, ppq, bpm);
#endif
        ppq += block / sr * bpm / 60.0;

        // Mesures du tempo toutes les 0,5 s, après 12 s (et pas dans les 12 s qui suivent un changement)
        if ((pos / block) % 47 == 0)
        {
            const double truthBpm = tr.tempoAt (tEnd);
            double lastChange = 0.0;
            for (auto& s : tr.tempoSegments)
                if (tEnd >= s.first)
                    lastChange = s.first;
            const double e = std::abs (bpm - truthBpm);
            ++checks;
            lockedCount += follower.locked ? 1 : 0;
            if (e > 0.1 || ! follower.locked)
                lastBad = tEnd;
            if (tEnd - lastChange >= 12.0)
            {
                errSum += e;
                r.bpmMaxErr = std::max (r.bpmMaxErr, e);
                within += e <= 0.1 ? 1 : 0;
                ++errCount;
                // Calage : le temps de l'horloge doit tomber sur le vrai temps
                auto it = std::upper_bound (tr.beats.begin(), tr.beats.end(), tEnd);
                if (it != tr.beats.begin() && it != tr.beats.end())
                {
                    const double b0 = *(it - 1), b1 = *it;
                    const double truthFrac = (tEnd - b0) / (b1 - b0);
                    double d = (ppq - std::floor (ppq)) - truthFrac;
                    d -= std::round (d);
                    phaseSum += std::abs (d) * (b1 - b0) * 1000.0;
                    phaseSignedSum += d * (b1 - b0) * 1000.0;
                    if (std::getenv ("BENCH_TRACE") != nullptr && std::string (std::getenv ("BENCH_TRACE")) == tr.name)
                        std::printf ("  t=%5.1f bpm=%8.3f cale=%d ecart=%6.1f ms\n", tEnd, bpm, (int) follower.locked, d * (b1 - b0) * 1000.0);
                    ++phaseCount;
                }
            }
            r.displayed = bpm;
        }
    }
    r.lockTime = lastBad;
    r.bpmMeanErr = errCount > 0 ? errSum / errCount : 99.0;
    r.within01 = errCount > 0 ? 100.0 * within / errCount : 0.0;
    r.phaseMs = phaseCount > 0 ? phaseSum / phaseCount : 999.0;
    r.phaseSigned = phaseCount > 0 ? phaseSignedSum / phaseCount : 0.0;
    r.lockedPct = checks > 0 ? 100.0 * lockedCount / checks : 0.0;

    // Kicks : une détection compte si elle tombe entre -10 et +60 ms d'un vrai kick (après 1 s de chauffe)
    std::vector<bool> used (tr.kicks.size(), false);
    for (double d : detections)
    {
        if (d < 1.0)
            continue;
        bool ok = false;
        for (size_t i = 0; i < tr.kicks.size(); ++i)
            if (! used[i] && d >= tr.kicks[i] - 0.01 && d <= tr.kicks[i] + 0.06)
            {
                used[i] = true;
                ok = true;
                break;
            }
        if (ok)
            ++r.hit;
        else
        {
            if (std::getenv ("BENCH_TRACE") != nullptr && std::string (std::getenv ("BENCH_TRACE")) == tr.name)
                std::printf ("  faux kick a %.3f s\n", d);
            ++r.falseKicks;
            for (auto& z : tr.noKickZones)
                if (d >= z.first && d <= z.second)
                    ++r.breakFalse;
        }
    }
    for (size_t i = 0; i < tr.kicks.size(); ++i)
        if (tr.kicks[i] >= 1.0)
        {
            ++r.truth;
            r.missed += used[i] ? 0 : 1;
            if (! used[i] && std::getenv ("BENCH_TRACE") != nullptr && std::string (std::getenv ("BENCH_TRACE")) == tr.name)
                std::printf ("  kick manque a %.3f s\n", tr.kicks[i]);
        }
    return r;
}

static void writeWav (const std::string& path, const std::vector<float>& a)
{
    std::ofstream f (path, std::ios::binary);
    auto u32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); };
    auto u16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
    f.write ("RIFF", 4);
    u32 (36 + (uint32_t) a.size() * 2);
    f.write ("WAVEfmt ", 8);
    u32 (16); u16 (1); u16 (1); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 2); u16 (2); u16 (16);
    f.write ("data", 4);
    u32 ((uint32_t) a.size() * 2);
    for (float v : a)
    {
        const int16_t s = (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f);
        f.write ((const char*) &s, 2);
    }
}

int main (int argc, char** argv)
{
    std::string wavDir;
    bool check = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--wav") == 0 && i + 1 < argc)
            wavDir = argv[++i];
        else if (std::strcmp (argv[i], "--check") == 0)
            check = true;
    }
    std::printf ("%-36s %6s %6s %6s %6s %6s | %8s %8s %8s %6s %7s %7s %6s %6s\n", "scenario", "kicks", "trouv", "faux", "manq", "break",
                 "BPM aff", "err moy", "err max", "<0.1%", "cal ms", "biais", "cale a", "%cale");
    int failures = 0;
    int totalFalse = 0, totalMissed = 0, totalTruth = 0;
    for (auto& rec : recipes())
    {
        const Track tr = build (rec);
        if (! wavDir.empty())
            writeWav (wavDir + "/" + tr.name + ".wav", tr.audio);
        const Result r = run (tr);
        if (tr.noBeat)
        {
            std::printf ("%-36s %6d %6d %6d %6d %6d | %8s %8s %8s %6s %7s %7s %6s %5.0f%%\n", tr.name.c_str(), 0, 0, r.falseKicks, 0, 0, "-", "-", "-", "-", "-", "-", "-",
                         r.lockedPct);
            totalFalse += r.falseKicks;
            if (r.falseKicks > 6 || r.lockedPct > 5.0)
                ++failures;
            continue;
        }
        std::printf ("%-36s %6d %6d %6d %6d %6d | %8.2f %8.3f %8.3f %5.0f%% %7.1f %7.1f %5.1fs %5.0f%%\n", tr.name.c_str(), r.truth, r.hit, r.falseKicks, r.missed,
                     r.breakFalse, r.displayed, r.bpmMeanErr, r.bpmMaxErr, r.within01, r.phaseMs, r.phaseSigned, r.lockTime, r.lockedPct);
        totalFalse += r.falseKicks;
        totalMissed += r.missed;
        totalTruth += r.truth;
        // Seuils du test automatique
        // Seuils : moins de 3 % de faux kicks, moins de 4 % de manqués, BPM à 0,05 près en moyenne
        // (0,25 au pire), temps calés à 15 ms
        const bool ok = r.falseKicks * 100 <= 3 * r.truth && r.missed * 100 <= 4 * r.truth && r.bpmMeanErr < 0.05 && r.bpmMaxErr < 0.25
                        && (tr.phaseAmbiguous || r.phaseMs < 15.0);
        if (! ok && ! tr.knownLimit)
        {
            ++failures;
            std::printf ("  ^ hors seuils\n");
        }
    }
    std::printf ("TOTAL : %d kicks, %d faux (%.1f%%), %d manqués (%.1f%%)\n", totalTruth, totalFalse, 100.0 * totalFalse / totalTruth, totalMissed,
                 100.0 * totalMissed / totalTruth);
    if (check)
        std::printf ("%s (%d scénario(s) hors seuils)\n", failures == 0 ? "OK" : "ECHEC", failures);
    return check && failures > 0 ? 1 : 0;
}
