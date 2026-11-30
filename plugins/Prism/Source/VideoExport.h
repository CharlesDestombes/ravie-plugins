#pragma once

#include "PluginProcessor.h"
#include "VideoEncoder.h"
#include "Visuals.h"

#include <condition_variable>
#include <deque>
#include <mutex>

/*
    Export vidéo d'une prise (voir TakeRecorder.h).
    Un second PRISM, « fantôme », rejoue la prise : à chaque image (n / fps secondes), il reçoit le
    son de la prise jusqu'à cet instant avec les valeurs de paramètres et la position d'Ableton
    notées à ce moment-là, puis sa vue dessine l'image dans un tampon hors écran à la taille de la
    vidéo. L'image part vers l'encodeur (fil séparé : conversion NV12 + H.264), le son suit en AAC.
    Les looks, les textes et le dossier d'images sont ceux du moment de l'export : on peut corriger
    un texte ou un look après la prise sans rejouer le morceau.
*/
namespace prism::video
{
struct VideoFormat
{
    const char* name;
    int width, height;
};
inline constexpr std::array<VideoFormat, 5> videoFormats { {
    { "1920x1080  16:9 (YOUTUBE)", 1920, 1080 },
    { "1080x1920  9:16 (REELS, TIKTOK)", 1080, 1920 },
    { "1080x1080  1:1 (CARRE)", 1080, 1080 },
    { "3840x2160  16:9 (4K)", 3840, 2160 },
    { "1280x720  16:9 (LEGER)", 1280, 720 },
} };
inline constexpr std::array<int, 2> videoFrameRates { 60, 30 };

class ExportJob : private juce::Thread
{
public:
    struct Settings
    {
        int width = 1920, height = 1080, fps = 60;
        juce::File output;
    };

    ExportJob (PrismAudioProcessor& source, Settings settings);
    ~ExportJob() override;

    /** Fil des messages : lit la prise et prépare le PRISM qui va la rejouer. */
    bool prepare (juce::String& error);
    /** Vrai quand le PRISM fantôme a fini de charger les images du dossier. */
    bool imagesReady() const;
    PrismAudioProcessor& getShadow() { return *shadow; }
    const Settings& getSettings() const { return settings; }
    int getTotalFrames() const noexcept { return totalFrames; }
    double getSeconds() const noexcept { return take.seconds(); }
    /** Lance l'encodeur (son propre fil). */
    void start();

    // --- Fil du rendu OpenGL ---
    /** Fait avancer le son dans le PRISM fantôme jusqu'au moment de l'image n. */
    bool prepareFrame (int frame);
    /** Confie l'image à l'encodeur (attend s'il a du retard). Faux = arrêt. */
    bool deliver (const uint8_t* rgba, int frame);

    void cancel();
    void fail (const juce::String& message);
    enum class Status
    {
        waiting,
        running,
        done,
        failed,
        cancelled
    };
    Status getStatus() const noexcept { return status.load(); }
    juce::String getError() const;
    std::atomic<int> framesEncoded { 0 };
    /** Empreinte des images livrées (tests : deux exports de la même prise doivent être identiques). */
    uint64_t getFrameHash() const noexcept { return frameHash.load(); }

private:
    void run() override; // encodeur
    bool writeAudioUntil (Encoder& encoder, int64_t targetOut);
    void applySnapshot (const Snapshot& s);

    struct PlayHead : juce::AudioPlayHead
    {
        double ppq = 0.0, bpm = 120.0;
        bool playing = false;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (playing);
            return info;
        }
    };

    PrismAudioProcessor& source;
    Settings settings;
    Take take;
    int totalFrames = 0;

    // PRISM fantôme (fil du rendu)
    std::unique_ptr<PrismAudioProcessor> shadow;
    PlayHead playHead;
    std::unique_ptr<juce::AudioFormatReader> shadowReader;
    juce::AudioBuffer<float> shadowBuffer { 2, 512 };
    juce::MidiBuffer noMidi;
    std::vector<juce::AudioProcessorParameter*> paramMap;
    int64_t shadowPos = 0;
    int lastBlock = -1;

    // File d'images rendu -> encodeur
    std::mutex queueLock;
    std::condition_variable queueSignal;
    std::vector<std::vector<uint8_t>> buffers;
    std::deque<int> readyBuffers, freeBuffers;
    std::atomic<uint64_t> frameHash { 1469598103934665603ull };

    // Encodeur
    std::unique_ptr<juce::AudioFormatReader> audioReader;
    double outRate = 48000.0;
    int64_t inPos = 0, outPos = 0;
    std::array<juce::LagrangeInterpolator, 2> resamplers;
    std::atomic<Status> status { Status::waiting };
    std::atomic<bool> cancelled { false };
    mutable juce::CriticalSection errorLock;
    juce::String error;

    JUCE_DECLARE_NON_COPYABLE (ExportJob)
};

/** Contenu de la fenêtre d'export : aperçu, progression, annuler / ouvrir le dossier. */
class ExportPanel : public juce::Component, private juce::Timer
{
public:
    ExportPanel (PrismAudioProcessor& source, ExportJob::Settings settings, std::function<void()> onClose);
    ~ExportPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    ExportJob* getJob() { return job.get(); }
    prism::VisualView* getView() { return view.get(); }

private:
    void timerCallback() override;
    void begin();

    std::unique_ptr<ExportJob> job;
    std::unique_ptr<prism::VisualView> view;
    std::function<void()> closeCallback;
    double progress = 0.0, startMs = 0.0, endMs = 0.0;
    juce::ProgressBar bar { progress };
    juce::Label title, status;
    juce::TextButton cancelButton { "ANNULER" }, openButton { "OUVRIR LE DOSSIER" }, closeButton { "FERMER" };
    bool started = false;
    juce::String prepareError;
};

/** Ouvre (ou ramène devant) la fenêtre d'export de ce PRISM. */
void openExportWindow (PrismAudioProcessor& p, ExportJob::Settings settings);
/** Fenêtre d'export en cours (ou nullptr). */
ExportPanel* findExportPanel (PrismAudioProcessor& p);
} // namespace prism::video
