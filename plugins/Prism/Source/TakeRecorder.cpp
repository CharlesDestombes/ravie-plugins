#include "TakeRecorder.h"

namespace prism::video
{
namespace
{
constexpr int timelineMagic = 0x544d5350; // "PSMT"
constexpr int timelineVersion = 1;

void writeSnapshot (juce::OutputStream& out, const Snapshot& s, int numParams)
{
    out.writeDouble (s.ppq);
    out.writeFloat (s.bpm);
    out.writeInt (s.numSamples);
    out.writeShort (s.midiScene);
    out.writeShort (s.jump);
    out.writeByte ((char) s.playing);
    for (int i = 0; i < numParams; ++i)
        out.writeFloat (s.params[(size_t) i]);
}

bool readSnapshot (juce::InputStream& in, Snapshot& s, int numParams)
{
    if (in.getNumBytesRemaining() < 8 + 4 + 4 + 2 + 2 + 1 + 4 * numParams)
        return false;
    s.ppq = in.readDouble();
    s.bpm = in.readFloat();
    s.numSamples = in.readInt();
    s.midiScene = in.readShort();
    s.jump = in.readShort();
    s.playing = (uint8_t) in.readByte();
    for (int i = 0; i < numParams; ++i)
        s.params[(size_t) i] = in.readFloat();
    return s.numSamples > 0;
}
} // namespace

TakeRecorder::TakeRecorder() : juce::Thread ("Prism take writer")
{
    // Un dossier par instance de PRISM : deux PRISM dans le même projet ne se marchent pas dessus
    folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                 .getChildFile ("RAVIE Prism")
                 .getChildFile ("take-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
}

TakeRecorder::~TakeRecorder()
{
    stopThread (4000);
    wavWriter.reset();
    timeline.reset();
    folder.deleteRecursively();
}

bool TakeRecorder::arm (const juce::StringArray& parameterIds)
{
    stopThread (4000);
    wavWriter.reset();
    timeline.reset();
    folder.deleteRecursively();
    // Ménage : prises d'anciennes sessions restées dans le dossier temporaire depuis plus de 2 jours
    for (const auto& old : folder.getParentDirectory().findChildFiles (juce::File::findDirectories, false, "take-*"))
        if (old.getLastModificationTime() < juce::Time::getCurrentTime() - juce::RelativeTime::days (2))
            old.deleteRecursively();

    if (parameterIds.size() > maxParams || ! folder.createDirectory())
    {
        const juce::ScopedLock sl (errorLock);
        error = "Impossible de creer le dossier de la prise : " + folder.getFullPathName();
        state.store (State::failed);
        return false;
    }
    ids = parameterIds;
    audioL.assign ((size_t) audioCapacity, 0.0f);
    audioR.assign ((size_t) audioCapacity, 0.0f);
    snapshots.assign ((size_t) snapshotCapacity, Snapshot {});
    audioFifo.reset();
    snapshotFifo.reset();
    samplesRecorded.store (0);
    overflow.store (false);
    {
        const juce::ScopedLock sl (errorLock);
        error.clear();
    }
    state.store (State::armed);
    startThread (juce::Thread::Priority::normal);
    return true;
}

void TakeRecorder::stop()
{
    auto s = state.load();
    if (s == State::armed)
    {
        // pas encore commencé : on annule simplement
        if (state.compare_exchange_strong (s, State::idle))
            signalThreadShouldExit();
    }
    else if (s == State::recording)
        state.compare_exchange_strong (s, State::finishing);
}

double TakeRecorder::getSeconds() const noexcept
{
    const double sr = sampleRate.load();
    return sr > 0.0 ? (double) samplesRecorded.load() / sr : 0.0;
}

juce::String TakeRecorder::getError() const
{
    const juce::ScopedLock sl (errorLock);
    return error;
}

void TakeRecorder::process (const float* left, const float* right, int numSamples, double sr, Snapshot& snapshot, bool nonRealtime) noexcept
{
    auto s = state.load (std::memory_order_acquire);
    if (s == State::armed)
    {
        if (! snapshot.playing)
            return;
        sampleRate.store (sr);
        state.store (State::recording, std::memory_order_release); // la prise démarre avec la lecture
        s = State::recording;
    }
    if (s != State::recording)
        return;
    if (! snapshot.playing || ! juce::exactlyEqual (sr, sampleRate.load()) || getSeconds() >= maxSeconds)
    {
        // Lecture arrêtée (ou fréquence changée en route) : fin de la prise
        state.compare_exchange_strong (s, State::finishing);
        return;
    }

    // Place dans les deux files ; hors temps réel (export d'Ableton) on peut attendre le fil d'écriture
    for (int tries = 0; audioFifo.getFreeSpace() < numSamples || snapshotFifo.getFreeSpace() < 1; ++tries)
    {
        if (! nonRealtime || tries > 5000)
        {
            overflow.store (true); // le disque n'a pas suivi : on arrête proprement plutôt que de décaler le son
            state.compare_exchange_strong (s, State::finishing);
            return;
        }
        juce::Thread::sleep (1);
    }

    snapshot.numSamples = numSamples;
    {
        const auto scope = snapshotFifo.write (1);
        if (scope.blockSize1 > 0)
            snapshots[(size_t) scope.startIndex1] = snapshot;
        else
            snapshots[(size_t) scope.startIndex2] = snapshot;
    }
    {
        const auto scope = audioFifo.write (numSamples);
        auto copy = [&] (int dst, int src, int n)
        {
            std::memcpy (audioL.data() + dst, left + src, sizeof (float) * (size_t) n);
            std::memcpy (audioR.data() + dst, (right != nullptr ? right : left) + src, sizeof (float) * (size_t) n);
        };
        if (scope.blockSize1 > 0)
            copy (scope.startIndex1, 0, scope.blockSize1);
        if (scope.blockSize2 > 0)
            copy (scope.startIndex2, scope.blockSize1, scope.blockSize2);
    }
    samplesRecorded.fetch_add (numSamples, std::memory_order_relaxed);
}

bool TakeRecorder::drain()
{
    // Les instantanés d'abord : chacun annonce un bloc dont le son est déjà dans la file
    const int numSnaps = snapshotFifo.getNumReady();
    const int numAudio = audioFifo.getNumReady();
    if (numSnaps == 0 && numAudio == 0)
        return true;
    if (wavWriter == nullptr)
    {
        auto file = std::make_unique<juce::FileOutputStream> (folder.getChildFile ("audio.wav"));
        if (file->failedToOpen())
            return false;
        std::unique_ptr<juce::OutputStream> stream (file.release());
        wavWriter = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                        .withSampleRate (sampleRate.load())
                                                                        .withNumChannels (2)
                                                                        .withBitsPerSample (32)
                                                                        .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (wavWriter == nullptr)
            return false;
        timeline = std::make_unique<juce::FileOutputStream> (folder.getChildFile ("timeline.bin"));
        if (timeline->failedToOpen())
            return false;
        timeline->writeInt (timelineMagic);
        timeline->writeInt (timelineVersion);
        timeline->writeDouble (sampleRate.load());
        timeline->writeInt (ids.size());
        for (const auto& id : ids)
            timeline->writeString (id);
    }
    {
        const auto scope = snapshotFifo.read (numSnaps);
        for (int i = 0; i < scope.blockSize1; ++i)
            writeSnapshot (*timeline, snapshots[(size_t) (scope.startIndex1 + i)], ids.size());
        for (int i = 0; i < scope.blockSize2; ++i)
            writeSnapshot (*timeline, snapshots[(size_t) (scope.startIndex2 + i)], ids.size());
    }
    {
        const auto scope = audioFifo.read (numAudio);
        auto write = [&] (int start, int n)
        {
            if (n <= 0)
                return true;
            const float* chans[] = { audioL.data() + start, audioR.data() + start };
            return wavWriter->writeFromFloatArrays (chans, 2, n);
        };
        if (! write (scope.startIndex1, scope.blockSize1) || ! write (scope.startIndex2, scope.blockSize2))
            return false;
    }
    return true;
}

void TakeRecorder::finishFiles (bool ok, const juce::String& message)
{
    wavWriter.reset();
    if (timeline != nullptr)
        timeline->flush();
    timeline.reset();
    audioL = {};
    audioR = {};
    snapshots = {};
    if (ok && samplesRecorded.load() > 0)
        state.store (State::ready);
    else if (ok)
        state.store (State::idle);
    else
    {
        const juce::ScopedLock sl (errorLock);
        error = message;
        state.store (State::failed);
    }
}

void TakeRecorder::run()
{
    while (! threadShouldExit())
    {
        wait (15);
        const auto s = state.load();
        if (s == State::idle)
            return; // armement annulé
        if (! drain())
        {
            finishFiles (false, "Ecriture impossible dans " + folder.getFullPathName() + " (disque plein ?)");
            return;
        }
        if (s == State::finishing && snapshotFifo.getNumReady() == 0 && audioFifo.getNumReady() == 0)
        {
            finishFiles (! overflow.load(), "Le disque n'a pas suivi pendant la prise : recommence (ferme d'autres programmes)");
            return;
        }
    }
    // Plugin fermé pendant la prise
    drain();
    wavWriter.reset();
    timeline.reset();
}

//==============================================================================
bool Take::load (const juce::File& takeFolder, juce::String& error)
{
    juce::FileInputStream in (takeFolder.getChildFile ("timeline.bin"));
    audioFile = takeFolder.getChildFile ("audio.wav");
    if (in.failedToOpen() || ! audioFile.existsAsFile() || in.readInt() != timelineMagic || in.readInt() != timelineVersion)
    {
        error = "Prise introuvable ou abimee";
        return false;
    }
    sampleRate = in.readDouble();
    const int numIds = in.readInt();
    if (sampleRate <= 0.0 || numIds < 0 || numIds > maxParams)
    {
        error = "Prise abimee";
        return false;
    }
    parameterIds.clear();
    for (int i = 0; i < numIds; ++i)
        parameterIds.add (in.readString());
    snapshots.clear();
    starts.clear();
    totalSamples = 0;
    Snapshot s;
    while (readSnapshot (in, s, numIds))
    {
        starts.push_back (totalSamples);
        snapshots.push_back (s);
        totalSamples += s.numSamples;
    }
    if (snapshots.empty())
    {
        error = "Prise vide";
        return false;
    }
    return true;
}

int Take::blockAt (int64_t sample) const noexcept
{
    const auto it = std::upper_bound (starts.begin(), starts.end(), sample);
    return juce::jlimit (0, (int) starts.size() - 1, (int) (it - starts.begin()) - 1);
}
} // namespace prism::video
