/*
    PluginFuzz : banc d'essai de fiabilité pour les VST3 RAVIE.

    Charge un .vst3 comme le ferait Ableton et le malmène :
      - réglages par défaut, tout au minimum, tout au maximum, 40 tirages au hasard
      - fréquences 44,1 / 48 / 96 / 192 kHz, tailles de bloc variables (1 à 2048)
      - mono si le plug-in l'accepte, bypass
      - sauvegarde / rappel d'état (les paramètres doivent revenir à l'identique)
      - silence après le son (la queue doit s'éteindre, sans coût CPU de dénormaux)
      - sauts brusques de chaque paramètre sur un son tenu (clics / zips)

    Sortie : une ligne par problème ("PROBLEME ..."), puis un résumé.
    Usage : PluginFuzz <chemin.vst3> [--quick]
*/
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <chrono>
#include <random>
#include <atomic>

#if defined (FUZZ_NO_HOOKS) || ! defined (__linux__)
namespace rt { inline thread_local bool inAudio = false; inline std::atomic<long> allocs { 0 }, frees { 0 }, locks { 0 }; inline bool countOn = false, countAllocs = true; }
#endif
// --- Compteurs d'allocations et de verrous pendant processBlock (Linux : interposition de malloc) ---
#if defined(__linux__) && ! defined (FUZZ_NO_HOOKS)
extern "C" void* __libc_malloc (size_t);
extern "C" void* __libc_calloc (size_t, size_t);
extern "C" void* __libc_realloc (void*, size_t);
extern "C" void __libc_free (void*);
#include <dlfcn.h>
#include <pthread.h>
namespace rt
{
thread_local bool inAudio = false;
std::atomic<long> allocs { 0 }, frees { 0 }, locks { 0 };
bool countOn = false, countAllocs = true;
int traceLeft = -1; // FUZZ_TRACE=n : affiche la pile des n premiers événements
}
#include <execinfo.h>
/** Vrai si l'événement vient du code du plug-in (pas de l'hôte ni de la couche VST3 de JUCE qui l'emballe). */
static bool fromPluginCode()
{
    if (! rt::countOn)
        return false;
    static void* selfBase = nullptr;
    if (selfBase == nullptr)
    {
        Dl_info di;
        dladdr ((void*) &fromPluginCode, &di);
        selfBase = di.dli_fbase;
    }
    void* frames[16];
    rt::inAudio = false; // pas de récursion : backtrace / dladdr allouent et verrouillent
    const int n = backtrace (frames, 16);
    struct Restore { ~Restore() { rt::inAudio = true; } } restore;
    int pluginFrames = 0;
    for (int i = 2; i < n; ++i) // 0 = cette fonction, 1 = le crochet malloc / pthread_mutex_lock
    {
        Dl_info di;
        if (dladdr (frames[i], &di) == 0 || di.dli_fname == nullptr)
            continue;
        const juce::String f (di.dli_fname);
        if (di.dli_fbase == selfBase)
            return pluginFrames >= 2; // l'hôte ; 1 seule image du plug-in juste dessous = la couche VST3 de JUCE
        if (f.contains (".vst3"))
            ++pluginFrames;
    }
    return false;
}
static void traceEvent (const char* what)
{
    if (rt::traceLeft == -1)
    {
        const char* e = getenv ("FUZZ_TRACE");
        rt::traceLeft = e != nullptr ? atoi (e) : 0;
    }
    if (rt::traceLeft <= 0 || (getenv ("FUZZ_ONLY_LOCKS") != nullptr && what[0] != 'l'))
        return;
    --rt::traceLeft;
    rt::inAudio = false;
    void* frames[24];
    const int n = backtrace (frames, 24);
    fprintf (stderr, "=== %s\n", what);
    backtrace_symbols_fd (frames, n, 2);
    rt::inAudio = true;
}
extern "C" void* malloc (size_t n) { if (rt::inAudio && rt::countAllocs && fromPluginCode()) { rt::allocs++; traceEvent ("malloc"); } return __libc_malloc (n); }
extern "C" void* calloc (size_t a, size_t b) { if (rt::inAudio && rt::countAllocs && fromPluginCode()) { rt::allocs++; traceEvent ("malloc (calloc)"); } return __libc_calloc (a, b); }
extern "C" void* realloc (void* p, size_t n) { if (rt::inAudio && rt::countAllocs && fromPluginCode()) { rt::allocs++; traceEvent ("malloc (realloc)"); } return __libc_realloc (p, n); }
extern "C" void free (void* p) { if (rt::inAudio && p != nullptr && rt::countAllocs && fromPluginCode()) rt::frees++; __libc_free (p); }
extern "C" int pthread_mutex_lock (pthread_mutex_t* m)
{
    using Fn = int (*) (pthread_mutex_t*);
    static Fn real = (Fn) dlsym (RTLD_NEXT, "pthread_mutex_lock");
    if (rt::inAudio && fromPluginCode()) { rt::locks++; traceEvent ("lock"); }
    return real (m);
}
#endif

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 128.0, ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        p.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
        p.setTimeInSamples ((juce::int64) (ppq * 60.0 / bpm * 48000.0));
        return p;
    }
};

int problems = 0;

/** Paramètres ajoutés par la couche VST3 de JUCE (programme, 2048 contrôleurs MIDI) : on n'y touche pas. */
bool isHostParam (juce::AudioProcessorParameter& p)
{
    const auto n = p.getName (32);
    return n == "Program" || n.startsWith ("MIDI CC ");
}
juce::String pluginName;

/** Les littéraux "é" passés à juce::String sont lus en Latin-1 : on les remet en UTF-8 pour l'affichage. */
std::string utf8 (const juce::String& s)
{
    std::string out;
    for (auto c : s)
    {
        if (c < 0x100)
            out.push_back ((char) c);
        else
            out += juce::String::charToString (c).toStdString();
    }
    return juce::CharPointer_UTF8::isValidString (out.c_str(), (int) out.size()) ? out : s.toStdString();
}

void report (const juce::String& what)
{
    ++problems;
    std::printf ("PROBLEME [%s] %s\n", pluginName.toRawUTF8(), utf8 (what).c_str());
    std::fflush (stdout);
}

void info (const juce::String& what)
{
    std::printf ("  info [%s] %s\n", pluginName.toRawUTF8(), utf8 (what).c_str());
    std::fflush (stdout);
}

/** Signal de test : kick 4/4 + basse + bruit filtré, assez riche pour réveiller tous les effets. */
float testSignal (double t, double bpm, int ch)
{
    const double beat = 60.0 / bpm;
    const double tb = std::fmod (t, beat);
    const double kick = std::sin (2.0 * juce::MathConstants<double>::pi * (50.0 * tb + 120.0 * (1.0 - std::exp (-tb * 30.0)) / 30.0)) * std::exp (-tb * 8.0);
    const double off = std::fmod (t + beat * 0.5, beat);
    const double bass = 0.35 * std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t) * std::exp (-off * 6.0);
    const double hat = 0.12 * std::sin (t * 91234.0 + ch * 3.0) * std::sin (t * 17771.0) * std::exp (-std::fmod (t, beat * 0.25) * 60.0);
    return (float) (0.8 * kick + bass + hat);
}

struct RenderStats
{
    bool finite = true;
    float peak = 0.0f;
    double maxBlockMs = 0.0, meanBlockMs = 0.0;
    float tailRms = 0.0f;
    float lastSample = 0.0f;
    double tailMeanMs = 0.0;
};

struct Runner
{
    juce::AudioPluginInstance& p;
    FakePlayHead head;
    std::mt19937 rng { 1234 };
    double sr = 48000.0;
    int maxBlock = 512;
    int numOut = 2, numIn = 2;
    bool synth = false;

    explicit Runner (juce::AudioPluginInstance& inst) : p (inst) { p.setPlayHead (&head); }

    void flush()
    {
        juce::AudioBuffer<float> b (juce::jmax (numIn, numOut, 2), juce::jlimit (1, 16, maxBlock));
        b.clear();
        juce::MidiBuffer m;
        p.processBlock (b, m);
    }

    void prepare (double rate, int block)
    {
        // les changements de paramètres faits depuis l'hôte n'arrivent au plug-in qu'au prochain bloc :
        // un petit bloc de silence les livre avant la remise à zéro
        {
            juce::AudioBuffer<float> b (juce::jmax (numIn, numOut, 2), juce::jlimit (1, 16, maxBlock));
            b.clear();
            juce::MidiBuffer m;
            p.processBlock (b, m);
        }
        p.releaseResources();
        sr = rate;
        maxBlock = block;
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        numOut = p.getTotalNumOutputChannels();
        numIn = p.getTotalNumInputChannels();
        head.ppq = 0.0;
    }

    /** Rend `seconds` secondes. inputOn : signal de test en entrée ; midiOn : accords + notes. */
    RenderStats render (double seconds, bool inputOn, bool midiOn, bool randomBlocks = false, bool bypass = false,
                        double silenceTail = 0.0, std::vector<float>* capture = nullptr)
    {
        RenderStats st;
        const int total = (int) (seconds * sr);
        const int tailStart = (int) ((seconds - silenceTail) * sr);
        juce::AudioBuffer<float> buf (juce::jmax (numIn, numOut), maxBlock);
        juce::MidiBuffer midi;
        std::uniform_int_distribution<int> bs (1, maxBlock);
        double sumMs = 0.0;
        int blocks = 0;
        double tailSq = 0.0, tailMs = 0.0;
        int tailN = 0, tailBlocks = 0;
        const double beatSamples = 60.0 / head.bpm * sr;
        for (int pos = 0; pos < total;)
        {
            const int n = juce::jmin (total - pos, randomBlocks ? bs (rng) : maxBlock);
            buf.setSize (buf.getNumChannels(), n, false, false, true);
            buf.clear();
            const bool inTail = pos >= tailStart;
            if (inputOn && ! inTail)
                for (int ch = 0; ch < numIn; ++ch)
                    for (int i = 0; i < n; ++i)
                        buf.setSample (ch, i, testSignal ((pos + i) / sr, head.bpm, ch));
            midi.clear();
            if (midiOn)
            {
                // un accord par temps (note-on au temps, note-off à 3/4 du temps) ; tout relâché pendant la queue
                for (int i = 0; i < n; ++i)
                {
                    const int s = pos + i;
                    const auto b = (long long) (s / beatSamples);
                    const int inBeat = s - (int) std::llround ((double) b * beatSamples);
                    const int chord = (int) (b % 4);
                    static const int roots[] = { 48, 53, 55, 50 };
                    if (inBeat == 0 && s < tailStart)
                        for (int k : { 0, 3, 7, 12 })
                            midi.addEvent (juce::MidiMessage::noteOn (1, roots[chord] + k, (juce::uint8) 100), i);
                    if (inBeat == (int) (beatSamples * 0.75))
                        for (int k : { 0, 3, 7, 12 })
                            midi.addEvent (juce::MidiMessage::noteOff (1, roots[chord] + k), i);
                }
                if (pos < tailStart && pos + n >= tailStart)
                    midi.addEvent (juce::MidiMessage::allNotesOff (1), juce::jmax (0, tailStart - pos - 1));
            }
            head.playing = ! inTail || silenceTail <= 0.0;
            const auto t0 = std::chrono::steady_clock::now();
            rt::inAudio = true;
            if (bypass)
                p.processBlockBypassed (buf, midi);
            else
                p.processBlock (buf, midi);
            rt::inAudio = false;
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            head.ppq += n / sr * head.bpm / 60.0;
            if (inTail && pos > tailStart + (int) sr)
            {
                tailMs += ms / n * 512.0;
                ++tailBlocks;
            }
            ++blocks;
            sumMs += ms;
            if (pos > (int) sr / 2) // on ignore la mise en route
                st.maxBlockMs = juce::jmax (st.maxBlockMs, ms / n * 512.0);
            for (int ch = 0; ch < numOut; ++ch)
            {
                const float* d = buf.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                {
                    if (! std::isfinite (d[i]))
                        st.finite = false;
                    else
                        st.peak = juce::jmax (st.peak, std::abs (d[i]));
                    if (inTail && pos + i > total - (int) (0.5 * sr))
                    {
                        tailSq += (double) d[i] * d[i];
                        ++tailN;
                    }
                }
            }
            if (capture != nullptr)
                for (int i = 0; i < n; ++i)
                    capture->push_back (buf.getSample (0, i));
            st.lastSample = buf.getSample (0, n - 1);
            pos += n;
        }
        st.meanBlockMs = sumMs / juce::jmax (1, blocks) * 512.0 / juce::jmax (1.0, total / (double) juce::jmax (1, blocks));
        st.tailMeanMs = tailBlocks > 0 ? tailMs / tailBlocks : 0.0;
        st.tailRms = tailN > 0 ? (float) std::sqrt (tailSq / tailN) : 0.0f;
        return st;
    }

    void setAll (const std::function<float (int, juce::AudioProcessorParameter&)>& f)
    {
        auto& params = p.getParameters();
        for (int i = 0; i < params.size(); ++i)
        {
            auto* prm = params[i];
            if (prm->isMetaParameter() || ! prm->isAutomatable())
                continue;
            if (prm == p.getBypassParameter() || isHostParam (*prm))
                continue;
            prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, f (i, *prm)));
        }
    }

    juce::String describeParams() const
    {
        juce::StringArray s;
        for (auto* prm : p.getParameters())
            if (prm != p.getBypassParameter() && ! isHostParam (*prm))
                s.add (prm->getName (24) + "=" + prm->getCurrentValueAsText());
        return s.joinIntoString (", ");
    }
};

bool sameParams (juce::AudioPluginInstance& a, juce::AudioPluginInstance& b, juce::String& diff)
{
    auto& pa = a.getParameters();
    auto& pb = b.getParameters();
    if (pa.size() != pb.size())
    {
        diff = "nombre de paramètres différent";
        return false;
    }
    for (int i = 0; i < pa.size(); ++i)
        if (! isHostParam (*pa[i]) && pa[i]->getCurrentValueAsText() != pb[i]->getCurrentValueAsText())
        {
            diff << pa[i]->getName (32) << " " << pa[i]->getCurrentValueAsText() << " -> " << pb[i]->getCurrentValueAsText() << "; ";
        }
    return diff.isEmpty();
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2)
    {
        std::printf ("usage : PluginFuzz <plugin.vst3> [--quick]\n");
        return 2;
    }
    const bool quick = argc > 2 && juce::String (argv[2]) == "--quick";
    const juce::String path (argv[1]);

    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());
    juce::OwnedArray<juce::PluginDescription> descs;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (descs, path);
    if (descs.isEmpty())
    {
        std::printf ("PROBLEME [?] impossible de charger %s\n", argv[1]);
        return 1;
    }
    const auto desc = *descs[0];
    pluginName = desc.name;
    auto make = [&]
    {
        juce::String err;
        auto inst = fm.createPluginInstance (desc, 48000.0, 512, err);
        if (inst == nullptr)
            report ("création impossible : " + err);
        return inst;
    };

    auto inst = make();
    if (inst == nullptr)
        return 1;
    const bool synth = desc.isInstrument;
    const bool hasInput = inst->getTotalNumInputChannels() > 0;
    const bool midiIn = inst->acceptsMidi();
    info (juce::String ("entrées ") + juce::String (inst->getTotalNumInputChannels()) + ", sorties " + juce::String (inst->getTotalNumOutputChannels())
          + ", params " + juce::String (inst->getParameters().size()) + ", latence " + juce::String (inst->getLatencySamples())
          + ", queue " + juce::String (inst->getTailLengthSeconds()) + " s");

    Runner r (*inst);
    r.synth = synth;
    auto check = [&] (const RenderStats& st, const juce::String& label, float peakLimit = 4.0f)
    {
        if (! st.finite)
            report (label + " : NaN / infini en sortie");
        else if (st.peak > peakLimit)
            report (label + " : crête " + juce::String (juce::Decibels::gainToDecibels (st.peak), 1) + " dBFS");
        return st;
    };

    // Mode enquête : PluginFuzz <vst3> --set "Nom=texte;Nom2=texte" [--wav fichier.wav] [--sec 4]
    for (int a = 2; a + 1 < argc; ++a)
        if (juce::String (argv[a]) == "--set")
        {
            juce::String wavPath;
            double secs = 4.0, tailSecs = 0.0;
            for (int b = 2; b + 1 < argc; ++b)
            {
                if (juce::String (argv[b]) == "--wav") wavPath = argv[b + 1];
                if (juce::String (argv[b]) == "--sec") secs = juce::String (argv[b + 1]).getDoubleValue();
                if (juce::String (argv[b]) == "--tail") tailSecs = juce::String (argv[b + 1]).getDoubleValue();
            }
            juce::String thenSet;
            for (int b = 2; b + 1 < argc; ++b)
                if (juce::String (argv[b]) == "--then") thenSet = argv[b + 1];
            auto applySet = [&] (const juce::String& setText)
            {
            for (auto& kv : juce::StringArray::fromTokens (setText, ";", ""))
            {
                const auto name = kv.upToFirstOccurrenceOf ("=", false, false).trim();
                const auto val = kv.fromFirstOccurrenceOf ("=", false, false).trim();
                bool found = false;
                for (auto* prm : inst->getParameters())
                    if (prm->getName (64) == name || (name == "*" && ! isHostParam (*prm) && prm != inst->getBypassParameter()))
                    {
                        prm->setValueNotifyingHost (val.startsWith ("#") ? val.substring (1).getFloatValue() : prm->getValueForText (val));
                        found = true;
                    }
                if (! found)
                    std::printf ("paramètre inconnu : %s\n", name.toRawUTF8());
            }
            };
            applySet (argv[a + 1]);
            r.prepare (48000.0, 512);
            std::vector<float> cap;
            auto st = r.render (secs, hasInput, midiIn, false, false, tailSecs, &cap);
            if (thenSet.isNotEmpty())
            {
                // Transition : réglages --set pendant --sec, puis --then sans réinitialiser
                float before = 0.0f;
                for (size_t i = cap.size() / 2; i < cap.size(); ++i)
                    before = juce::jmax (before, std::abs (cap[i]));
                applySet (thenSet);
                std::vector<float> c2;
                r.render (1.0, hasInput, midiIn, false, false, 0.0, &c2);
                float early = 0.0f, late = 0.0f;
                int at = 0;
                for (int i = 0; i < (int) c2.size(); ++i)
                    if (i < 4800) { if (std::abs (c2[(size_t) i]) > early) { early = std::abs (c2[(size_t) i]); at = i; } }
                    else if (i > 24000) late = juce::jmax (late, std::abs (c2[(size_t) i]));
                std::printf ("transition : avant %.1f dBFS, pic %.1f dBFS à %.1f ms, puis %.1f dBFS\n",
                             juce::Decibels::gainToDecibels (before), juce::Decibels::gainToDecibels (early), at / 48.0, juce::Decibels::gainToDecibels (late));
                cap.insert (cap.end(), c2.begin(), c2.end());
            }
            if (tailSecs > 0.0)
            {
                // niveau par seconde pendant la queue
                juce::String lv;
                const int start = (int) ((secs - tailSecs) * 48000.0);
                for (int sIdx = start; sIdx + 48000 <= (int) cap.size(); sIdx += 48000)
                {
                    double sq = 0.0;
                    for (int i = sIdx; i < sIdx + 48000; ++i) sq += cap[(size_t) i] * cap[(size_t) i];
                    lv << juce::String (juce::Decibels::gainToDecibels ((float) std::sqrt (sq / 48000.0)), 1) << " ";
                }
                std::printf ("queue, RMS par seconde : %s\n", lv.toRawUTF8());
            }
            int at = -1;
            for (int i = 0; i < (int) cap.size(); ++i)
                if (std::abs (cap[(size_t) i]) >= st.peak * 0.999f) { at = i; break; }
            std::printf ("crête %.1f dBFS à %.3f s, fini %d\n%s\n", juce::Decibels::gainToDecibels (st.peak), at / 48000.0, (int) st.finite, r.describeParams().toRawUTF8());
            if (wavPath.isNotEmpty())
            {
                juce::WavAudioFormat wav;
                juce::File f (wavPath);
                f.deleteFile();
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
                if (auto* w = wav.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0))
                {
                    os.release();
                    std::unique_ptr<juce::AudioFormatWriter> writer (w);
                    const float* d = cap.data();
                    writer->writeFromFloatArrays (&d, 1, (int) cap.size());
                }
            }
            return 0;
        }

    const bool stateOnly = argc > 2 && juce::String (argv[2]) == "--state-only";
    auto& params = inst->getParameters();
    std::vector<float> defaults;
    for (auto* prm : params)
        defaults.push_back (prm->getValue());
    auto restoreDefaults = [&] { r.setAll ([&] (int i, auto&) { return defaults[(size_t) i]; }); };
    if (stateOnly)
        goto stateTests;
    {
    // 1. Défauts
    r.prepare (48000.0, 512);
    r.render (0.5, hasInput, midiIn); // mise en route (premiers appels : initialisations paresseuses)
    rt::allocs = 0; rt::frees = 0; rt::locks = 0;
    rt::countOn = true;
    r.render (1.0, hasInput, midiIn);
    rt::countOn = false;
    if (rt::allocs > 0 || rt::frees > 0 || rt::locks > 0)
        report ("temps réel, réglages par défaut, 1 s (94 blocs) : " + juce::String ((int) rt::allocs) + " allocations, "
                + juce::String ((int) rt::frees) + " libérations, " + juce::String ((int) rt::locks) + " verrous dans processBlock");
    {
        auto st = check (r.render (4.0, hasInput, midiIn), "défauts");
        info ("défauts : crête " + juce::String (juce::Decibels::gainToDecibels (st.peak), 1) + " dBFS, " + juce::String (st.meanBlockMs, 3) + " ms/bloc de 512");
    }

    // 2. Extrêmes

    r.setAll ([] (int, auto&) { return 1.0f; });
    r.prepare (48000.0, 512);
    check (r.render (3.0, hasInput, midiIn), "tout au maximum");
    r.setAll ([] (int, auto&) { return 0.0f; });
    r.prepare (48000.0, 512);
    {
        std::vector<float> cap;
        auto st = check (r.render (3.0, hasInput, midiIn, false, false, 0.0, &cap), "tout au minimum");
        if (st.peak > 4.0f)
        {
            int at = 0;
            for (int i = 0; i < (int) cap.size(); ++i)
                if (std::abs (cap[(size_t) i]) > 4.0f) { at = i; break; }
            info ("   premier dépassement à " + juce::String (at) + " éch. (" + juce::String (at / 48000.0, 3) + " s)");
        }
    }

    // 3. Tirages au hasard
    const int trials = quick ? 8 : 40;
    rt::allocs = 0; rt::frees = 0; rt::locks = 0;
    rt::countOn = true;
    rt::countAllocs = false;
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    float prevLate = 0.0f;
    for (int t = 0; t < trials; ++t)
    {
        std::vector<float> prevValues;
        for (auto* prm : params)
            prevValues.push_back (prm->getValue());
        r.setAll ([&] (int, auto&) { const float x = u (r.rng); return x < 0.25f ? 0.0f : (x > 0.75f ? 1.0f : u (r.rng)); });
        std::vector<float> newValues;
        for (auto* prm : params)
            newValues.push_back (prm->getValue());
        std::vector<float> cap;
        auto st = r.render (2.0, hasInput, midiIn, t % 2 == 1, false, 0.0, &cap);
        float early = 0.0f, late = 0.0f;
        for (int i = 0; i < (int) cap.size(); ++i)
            if (i < 4800) early = juce::jmax (early, std::abs (cap[(size_t) i]));
            else if (i > 24000) late = juce::jmax (late, std::abs (cap[(size_t) i]));
        const float prevLateHere = prevLate;
        prevLate = late;
        if (! st.finite || st.peak > 4.0f)
        {
            const float prevLate = prevLateHere;
            if (st.finite && early > 2.0f * juce::jmax (late, prevLate))
            {
                check (st, "tirage " + juce::String (t) + " (pic dans les 100 ms qui suivent le changement de réglages, puis "
                               + juce::String (juce::Decibels::gainToDecibels (late), 1) + " dBFS stable)");
                // Coupable : on rejoue la transition en ne changeant qu'un paramètre à la fois
                juce::StringArray culprits;
                for (int k = 0; k < params.size(); ++k)
                {
                    if (std::abs (prevValues[(size_t) k] - newValues[(size_t) k]) < 1.0e-6f || isHostParam (*params[k]) || params[k] == inst->getBypassParameter())
                        continue;
                    r.setAll ([&] (int i, auto&) { return prevValues[(size_t) i]; });
                    r.prepare (48000.0, 512);
                    std::vector<float> c1;
                    r.render (1.0, hasInput, midiIn, false, false, 0.0, &c1);
                    float before = 0.0f;
                    for (size_t i = c1.size() / 2; i < c1.size(); ++i)
                        before = juce::jmax (before, std::abs (c1[i]));
                    params[k]->setValueNotifyingHost (newValues[(size_t) k]);
                    std::vector<float> c2;
                    r.render (1.0, hasInput, midiIn, false, false, 0.0, &c2);
                    float e2 = 0.0f, l2 = 1.0e-6f;
                    for (int i = 0; i < (int) c2.size(); ++i)
                        if (i < 4800) e2 = juce::jmax (e2, std::abs (c2[(size_t) i]));
                        else if (i > 24000) l2 = juce::jmax (l2, std::abs (c2[(size_t) i]));
                    if (e2 > 2.0f * juce::jmax (l2, before) && e2 > 1.0f)
                        culprits.add (params[k]->getName (32) + " " + params[k]->getText (prevValues[(size_t) k], 16) + " -> " + params[k]->getText (newValues[(size_t) k], 16)
                                      + " : " + juce::String (juce::Decibels::gainToDecibels (before), 1) + " dBFS avant, pic " + juce::String (juce::Decibels::gainToDecibels (e2), 1) + ", puis " + juce::String (juce::Decibels::gainToDecibels (l2), 1));
                }
                info ("   coupable(s) seul(s) : " + (culprits.isEmpty() ? juce::String ("aucun seul, c'est la combinaison") : culprits.joinIntoString (" | ")));
                r.setAll ([&] (int i, auto&) { return newValues[(size_t) i]; });
            }
            else if (! st.finite || late > 4.0f)
                check (st, "tirage " + juce::String (t));
            info ("   réglages : " + r.describeParams());
            r.prepare (48000.0, 512); // on repart propre
        }
    }

    rt::countOn = false;
    rt::countAllocs = true;
    // (les verrous vus ici viennent de la couche VST3 de JUCE qui applique les automations : normal)
    // 4. Fréquences d'échantillonnage et tailles de bloc
    restoreDefaults();
    for (double rate : { 44100.0, 96000.0, 192000.0 })
        for (int block : { 64, 2048 })
        {
            r.prepare (rate, block);
            check (r.render (2.0, hasInput, midiIn, true), "défauts à " + juce::String (rate / 1000.0, 1) + " kHz, blocs <= " + juce::String (block));
        }
    // tirages au hasard en 192 kHz / 44,1 kHz
    for (double rate : { 44100.0, 192000.0 })
    {
        r.prepare (rate, 256);
        for (int t = 0; t < (quick ? 3 : 10); ++t)
        {
            r.setAll ([&] (int, auto&) { return u (r.rng); });
            auto st = r.render (1.5, hasInput, midiIn, true);
            if (! st.finite || st.peak > 4.0f)
            {
                check (st, "tirage à " + juce::String (rate / 1000.0, 1) + " kHz");
                info ("   réglages : " + r.describeParams());
                r.prepare (rate, 256);
            }
        }
    }
    // blocs d'un seul échantillon
    restoreDefaults();
    r.prepare (48000.0, 1);
    check (r.render (0.5, hasInput, midiIn), "blocs d'1 échantillon");
    // bloc vide (certains hôtes envoient 0 échantillon pour vider les événements MIDI)
    {
        r.prepare (48000.0, 512);
        juce::AudioBuffer<float> empty (juce::jmax (r.numIn, r.numOut), 0);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        inst->processBlock (empty, m);
    }

    // 5. Silence après le son : queue qui s'éteint, CPU qui ne grimpe pas
    for (int pass = 0; pass < 2; ++pass)
    {
        if (pass == 0)
            restoreDefaults();
        else
            r.setAll ([] (int, auto&) { return 1.0f; });
        r.prepare (48000.0, 512);
        auto loud = r.render (3.0, hasInput, midiIn);
        const double tail = juce::jlimit (2.0, 45.0, inst->getTailLengthSeconds() + 2.0);
        auto st = r.render (tail + 1.0, hasInput, midiIn, false, false, tail);
        const juce::String lbl = pass == 0 ? "défauts" : "tout au maximum";
        if (st.tailRms > 1.0e-4f && inst->getTailLengthSeconds() < 40.0)
            report (lbl + " : la sortie ne s'éteint pas " + juce::String (tail, 0) + " s après la fin du son (RMS "
                    + juce::String (juce::Decibels::gainToDecibels (st.tailRms), 1) + " dBFS, queue déclarée " + juce::String (inst->getTailLengthSeconds()) + " s)");
        info (lbl + " : CPU moyen pendant la queue silencieuse " + juce::String (st.tailMeanMs, 3) + " ms/bloc, avec son " + juce::String (loud.meanBlockMs, 3));
        if (st.tailMeanMs > 2.0 * juce::jmax (0.02, loud.meanBlockMs))
            report (lbl + " : le CPU grimpe pendant la queue silencieuse (" + juce::String (st.tailMeanMs, 3) + " ms/bloc contre " + juce::String (loud.meanBlockMs, 3) + " avec son) : dénormaux ?");
        if (st.maxBlockMs > 3.0 * juce::jmax (0.05, loud.meanBlockMs) && st.maxBlockMs > 1.0)
            info (lbl + " : bloc le plus lent pendant la queue " + juce::String (st.maxBlockMs, 2) + " ms (moyenne avec son " + juce::String (loud.meanBlockMs, 3) + " ms)");
    }

    // 6. Mono
    {
        juce::AudioProcessor::BusesLayout mono;
        if (hasInput)
            mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        for (int b = 1; b < inst->getBusCount (false); ++b)
            mono.outputBuses.add (juce::AudioChannelSet::disabled());
        for (int b = 1; b < inst->getBusCount (true); ++b)
            mono.inputBuses.add (juce::AudioChannelSet::disabled());
        inst->releaseResources();
        if (inst->checkBusesLayoutSupported (mono) && inst->setBusesLayout (mono))
        {
            restoreDefaults();
            r.prepare (48000.0, 512);
            check (r.render (2.0, hasInput, midiIn), "mono, défauts");
            r.setAll ([] (int, auto&) { return 1.0f; });
            check (r.render (2.0, hasInput, midiIn), "mono, tout au maximum");
            info ("mono accepté");
            inst->releaseResources();
            inst->disableNonMainBuses();
            juce::AudioProcessor::BusesLayout st;
            if (hasInput)
                st.inputBuses.add (juce::AudioChannelSet::stereo());
            st.outputBuses.add (juce::AudioChannelSet::stereo());
            for (int b = 1; b < inst->getBusCount (false); ++b)
                st.outputBuses.add (juce::AudioChannelSet::disabled());
            for (int b = 1; b < inst->getBusCount (true); ++b)
                st.inputBuses.add (inst->getBus (true, b)->getCurrentLayout());
            inst->setBusesLayout (st);
        }
        else
            info ("mono refusé");
    }

    // 7. Bypass : doit laisser passer le son (effets) avec la latence déclarée
    restoreDefaults();
    r.prepare (48000.0, 512);
    if (hasInput)
    {
        std::vector<float> cap;
        auto st = r.render (1.0, true, midiIn, false, true, 0.0, &cap);
        if (! st.finite || st.peak < 0.1f)
            report ("bypass : le son ne passe pas (crête " + juce::String (juce::Decibels::gainToDecibels (st.peak), 1) + " dBFS)");
        else
        {
            const int lat = inst->getLatencySamples();
            double err = 0.0;
            for (int i = lat; i < (int) cap.size(); ++i)
                err = juce::jmax (err, (double) std::abs (cap[(size_t) i] - testSignal ((i - lat) / r.sr, r.head.bpm, 0)));
            if (err > 0.01)
                report ("bypass : le signal n'est pas le signal d'entrée retardé de la latence déclarée (" + juce::String (lat) + " éch., écart max " + juce::String (err, 3) + ")");
        }
    }

    // 8. Latence réelle (effets) : impulsion, réglages par défaut, MIX à 0 si le paramètre existe
    if (hasInput)
    {
        restoreDefaults();
        for (auto* prm : params)
            if (prm->getName (32).equalsIgnoreCase ("mix") || prm->getName (32).equalsIgnoreCase ("dry/wet"))
                prm->setValueNotifyingHost (0.0f);
        r.prepare (48000.0, 512);
        r.head.playing = false;
        juce::AudioBuffer<float> b (juce::jmax (r.numIn, r.numOut), 512);
        juce::MidiBuffer m;
        // on chauffe
        for (int k = 0; k < 20; ++k) { b.clear(); inst->processBlock (b, m); }
        b.clear();
        for (int ch = 0; ch < r.numIn; ++ch)
            b.setSample (ch, 0, 0.5f);
        std::vector<float> resp;
        for (int k = 0; k < 8; ++k)
        {
            inst->processBlock (b, m);
            for (int i = 0; i < 512; ++i)
                resp.push_back (b.getSample (0, i));
            b.clear();
        }
        int argmax = 0;
        for (int i = 0; i < (int) resp.size(); ++i)
            if (std::abs (resp[(size_t) i]) > std::abs (resp[(size_t) argmax]))
                argmax = i;
        info ("impulsion (MIX à 0 si dispo) : pic à " + juce::String (argmax) + " éch. (" + juce::String (resp[(size_t) argmax], 3) + "), latence déclarée " + juce::String (inst->getLatencySamples()));
    }

    }
stateTests:
    // 9. Sauvegarde / rappel d'état
    {
        std::uniform_real_distribution<float> uu (0.0f, 1.0f);
        for (int t = 0; t < 5; ++t)
        {
            r.setAll ([&] (int, auto&) { return uu (r.rng); });
            r.flush();
            juce::MemoryBlock mb;
            inst->getStateInformation (mb);
            auto other = make();
            if (other == nullptr)
                break;
            other->setStateInformation (mb.getData(), (int) mb.getSize());
            juce::String diff;
            if (! sameParams (*inst, *other, diff))
            {
                report ("rappel d'état (tirage " + juce::String (t) + ") : " + diff.substring (0, 600));
                break;
            }
            // deuxième aller-retour : l'état doit être stable
            juce::MemoryBlock mb2;
            other->getStateInformation (mb2);
            if (t == 0)
                info ("taille de l'état : " + juce::String ((int) mb.getSize()) + " octets");
        }
        // état corrompu / vide : ne doit pas planter
        juce::MemoryBlock junk (1000);
        for (size_t i = 0; i < junk.getSize(); ++i)
            ((char*) junk.getData())[i] = (char) (r.rng() & 0xff);
        inst->setStateInformation (junk.getData(), (int) junk.getSize());
        inst->setStateInformation (nullptr, 0);
        r.prepare (48000.0, 512);
        check (r.render (0.5, hasInput, midiIn), "après un état corrompu");
    }

    if (stateOnly)
    {
        inst.reset();
        std::printf ("FIN [%s] %d probleme(s)\n", pluginName.toRawUTF8(), problems);
        return problems > 0 ? 1 : 0;
    }
    // 10. Clics : chaque paramètre saute d'un bout à l'autre sur un son tenu
    if (! quick)
    {
        restoreDefaults();
        r.prepare (48000.0, 256);
        const int nParams = params.size();
        struct Click { juce::String name; float ratio; };
        float jumpPeakRatio = 0.0f, jumpPeakAbs = 0.0f;
        std::vector<Click> clicks;
        // référence : rendu sans saut
        auto measure = [&] (int paramIndex) -> float
        {
            restoreDefaults();
            r.prepare (48000.0, 256);
            r.head.playing = true;
            // son tenu : sinus 220 Hz en entrée (effets) ou note tenue (synthés)
            juce::AudioBuffer<float> b (juce::jmax (r.numIn, r.numOut), 256);
            juce::MidiBuffer m;
            std::vector<float> out;
            const int blocks = (int) (1.2 * 48000.0 / 256);
            for (int k = 0; k < blocks; ++k)
            {
                b.clear();
                for (int ch = 0; ch < r.numIn; ++ch)
                    for (int i = 0; i < 256; ++i)
                        b.setSample (ch, i, 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (k * 256 + i) / 48000.0));
                m.clear();
                if (k == 0 && midiIn)
                    m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
                if (paramIndex >= 0 && (k == blocks / 2 || k == blocks * 3 / 4))
                {
                    auto* prm = params[paramIndex];
                    const float v = prm->getValue();
                    prm->setValueNotifyingHost (v > 0.5f ? 0.0f : 1.0f);
                }
                inst->processBlock (b, m);
                r.head.ppq += 256.0 / 48000.0 * r.head.bpm / 60.0;
                for (int i = 0; i < 256; ++i)
                    out.push_back (b.getSample (0, i));
            }
            // énergie de la dérivée seconde autour des sauts, rapportée à celle d'avant
            auto d2 = [&] (int i) { return std::abs (out[(size_t) i] - 2.0f * out[(size_t) i - 1] + out[(size_t) i - 2]); };
            float before = 1.0e-6f;
            for (int i = (blocks / 4) * 256; i < (blocks / 2) * 256 - 10; ++i)
                before = juce::jmax (before, d2 (i));
            float at = 0.0f;
            for (int jump : { blocks / 2, blocks * 3 / 4 })
                for (int i = jump * 256; i < jump * 256 + 96; ++i)
                    at = juce::jmax (at, d2 (i));
            // crête juste après les sauts (50 ms) comparée à la crête stable après (dernier quart)
            float peakJump = 0.0f, peakAfter = 1.0e-6f;
            for (int jump : { blocks / 2, blocks * 3 / 4 })
                for (int i = jump * 256; i < jump * 256 + 2400; ++i)
                    peakJump = juce::jmax (peakJump, std::abs (out[(size_t) i]));
            for (int i = (blocks / 2) * 256 + 9600; i < (blocks * 3 / 4) * 256; ++i)
                peakAfter = juce::jmax (peakAfter, std::abs (out[(size_t) i]));
            for (int i = (blocks * 3 / 4) * 256 + 9600; i < blocks * 256; ++i)
                peakAfter = juce::jmax (peakAfter, std::abs (out[(size_t) i]));
            jumpPeakRatio = peakJump / peakAfter;
            jumpPeakAbs = peakJump;
            return at / before;
        };
        for (int i = 0; i < nParams; ++i)
        {
            auto* prm = params[i];
            if (prm == inst->getBypassParameter() || ! prm->isAutomatable() || isHostParam (*prm))
                continue;
            const float ratio = measure (i);
            if (ratio > 8.0f)
                clicks.push_back ({ prm->getName (32), ratio });
            if (jumpPeakRatio > 2.0f && jumpPeakAbs > 0.5f)
                report ("saut brusque de " + prm->getName (32) + " : pic de " + juce::String (juce::Decibels::gainToDecibels (jumpPeakAbs), 1)
                        + " dBFS juste après le changement (" + juce::String (juce::Decibels::gainToDecibels (jumpPeakRatio), 1) + " dB au-dessus du niveau stable)");
        }
        for (auto& c : clicks)
            info ("saut brusque de " + c.name + " : discontinuité x" + juce::String (c.ratio, 1) + " (possible clic)");
    }

    // 11. Interface : ouverture / redimensionnement / fermeture répétés
    if (inst->hasEditor())
    {
        for (int k = 0; k < 3; ++k)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            if (ed == nullptr)
            {
                report ("l'interface ne s'ouvre pas");
                break;
            }
            ed->setVisible (true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            if (ed->isResizable())
            {
                ed->setSize (ed->getWidth() * 2, ed->getHeight() * 2);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                ed->setSize (juce::jmax (100, ed->getWidth() / 3), juce::jmax (100, ed->getHeight() / 3));
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            }
            inst->editorBeingDeleted (ed.get());
            ed.reset();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
    }

    inst->releaseResources();
    inst.reset();
    std::printf ("FIN [%s] %d probleme(s)\n", pluginName.toRawUTF8(), problems);
    return problems > 0 ? 1 : 0;
}
