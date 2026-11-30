#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <atomic>
#include <vector>

/*
    Prise pour l'export vidéo : pendant la lecture (ou pendant « Exporter audio » d'Ableton),
    PRISM note tout ce dont les visuels dépendent, bloc audio par bloc audio :
    - le son qu'il reçoit (fichier WAV 32 bits flottants) ;
    - la position d'Ableton (noires, tempo, lecture) ;
    - la valeur de chaque paramètre (automation, gestes à la souris ou au clavier, LOOK) ;
    - la scène imposée par une note MIDI et les clics sur une vignette.
    L'export rejoue ensuite cette prise hors temps réel, image par image : aucune image sautée,
    calage exact sur le son, quelle que soit la vitesse du PC pendant la prise.
    Le thread audio ne touche jamais au disque : il remplit deux files sans verrou, vidées par
    un fil d'écriture (pendant un export d'Ableton, hors temps réel, il peut attendre ce fil).
*/
namespace prism::video
{
constexpr int maxParams = 48;

/** L'état de PRISM au début d'un bloc audio de la prise. */
struct Snapshot
{
    double ppq = 0.0;
    float bpm = 120.0f;
    int32_t numSamples = 0;
    int16_t midiScene = -1;   // scène imposée par une note MIDI (-1 = aucune)
    int16_t jump = -1;        // clic sur une vignette pendant ce bloc (-1 = aucun)
    uint8_t playing = 0;
    std::array<float, maxParams> params {}; // valeurs normalisées 0..1, dans l'ordre des identifiants de la prise
};

class TakeRecorder : private juce::Thread
{
public:
    enum class State
    {
        idle,       // rien en cours
        armed,      // attend la lecture
        recording,
        finishing,  // le fil d'écriture vide les files
        ready,      // une prise complète est sur le disque
        failed
    };

    TakeRecorder();
    ~TakeRecorder() override;

    // --- Fil des messages ---
    /** Prépare une nouvelle prise (efface la précédente) : elle démarre avec la lecture. */
    bool arm (const juce::StringArray& parameterIds);
    /** Armé : annule. En cours : termine la prise. */
    void stop();
    State getState() const noexcept { return state.load(); }
    bool hasTake() const noexcept { return state.load() == State::ready; }
    double getSeconds() const noexcept;
    juce::String getError() const;
    juce::File getFolder() const { return folder; }
    /** Durée maximale d'une prise (le WAV d'une heure pèse environ 1,4 Go). */
    static constexpr double maxSeconds = 3600.0;

    // --- Thread audio ---
    /** Appelé à chaque bloc. Ne fait rien quand la prise n'est ni armée ni en cours. */
    void process (const float* left, const float* right, int numSamples, double sampleRate, Snapshot& snapshot, bool nonRealtime) noexcept;
    bool wantsBlocks() const noexcept
    {
        const auto s = state.load (std::memory_order_relaxed);
        return s == State::armed || s == State::recording;
    }

    /** Pour les tests : force le dossier des prises. */
    void setFolder (const juce::File& f) { folder = f; }

private:
    void run() override;
    void finishFiles (bool ok, const juce::String& error);
    bool drain();

    std::atomic<State> state { State::idle };
    juce::File folder;
    juce::StringArray ids;
    std::atomic<double> sampleRate { 0.0 };
    std::atomic<int64_t> samplesRecorded { 0 };
    std::atomic<bool> overflow { false };

    // Files thread audio -> fil d'écriture
    static constexpr int audioCapacity = 1 << 21, snapshotCapacity = 1 << 14;
    juce::AbstractFifo audioFifo { audioCapacity }, snapshotFifo { snapshotCapacity };
    std::vector<float> audioL, audioR;
    std::vector<Snapshot> snapshots;

    std::unique_ptr<juce::AudioFormatWriter> wavWriter;
    std::unique_ptr<juce::FileOutputStream> timeline;
    juce::CriticalSection errorLock;
    juce::String error;

    JUCE_DECLARE_NON_COPYABLE (TakeRecorder)
};

/** Une prise relue depuis le disque, pour l'export. */
struct Take
{
    double sampleRate = 48000.0;
    juce::StringArray parameterIds;
    std::vector<Snapshot> snapshots;
    std::vector<int64_t> starts; // premier échantillon de chaque bloc
    int64_t totalSamples = 0;
    juce::File audioFile;

    bool load (const juce::File& folder, juce::String& error);
    double seconds() const noexcept { return (double) totalSamples / sampleRate; }
    /** Le bloc qui contient cet échantillon. */
    int blockAt (int64_t sample) const noexcept;
};
} // namespace prism::video
