#include "VideoExport.h"

#include <ravie/ui/RavieLookAndFeel.h>

namespace prism::video
{
namespace
{
constexpr int numFrameBuffers = 3;
constexpr int maxShadowBlock = 512;
} // namespace

ExportJob::ExportJob (PrismAudioProcessor& src, Settings s) : juce::Thread ("Prism video encoder"), source (src), settings (std::move (s)) {}

ExportJob::~ExportJob()
{
    cancel();
    stopThread (20000);
    shadowReader.reset();
    audioReader.reset();
    // Export interrompu : on ne laisse pas un fichier à moitié écrit
    if (status.load() != Status::done)
        settings.output.deleteFile();
}

bool ExportJob::prepare (juce::String& err)
{
    if (! source.recorder.hasTake() || ! take.load (source.recorder.getFolder(), err))
    {
        if (err.isEmpty())
            err = "Aucune prise : arme REC puis lance la lecture dans Ableton";
        return false;
    }
    totalFrames = (int) std::ceil (take.seconds() * settings.fps);
    if (totalFrames <= 0)
    {
        err = "Prise trop courte";
        return false;
    }

    // Le PRISM fantôme : mêmes textes, looks et images qu'en ce moment
    shadow = std::make_unique<PrismAudioProcessor>();
    shadow->fixedClock = true;
    shadow->setPlayHead (&playHead);
    shadow->setPlayConfigDetails (2, 2, take.sampleRate, maxShadowBlock);
    shadow->prepareToPlay (take.sampleRate, maxShadowBlock);
    shadow->setText (source.getText());
    shadow->copyLooksFrom (source);
    shadow->setImageFolder (source.getImageFolder());
    for (const auto& id : take.parameterIds)
        paramMap.push_back (shadow->apvts.getParameter (id)); // nullptr : paramètre inconnu (prise d'une autre version)

    juce::WavAudioFormat wav;
    shadowReader.reset (wav.createReaderFor (new juce::FileInputStream (take.audioFile), true));
    audioReader.reset (wav.createReaderFor (new juce::FileInputStream (take.audioFile), true));
    if (shadowReader == nullptr || audioReader == nullptr)
    {
        err = "Son de la prise illisible";
        return false;
    }

    // Échauffement de l'analyse (son contrôle de gain apprend le niveau) sur le début de la prise
    applySnapshot (take.snapshots.front());
    const int warm = (int) juce::jmin<int64_t> (take.totalSamples, (int64_t) (0.3 * take.sampleRate));
    for (int pos = 0; pos < warm; pos += maxShadowBlock)
    {
        const int n = juce::jmin (maxShadowBlock, warm - pos);
        shadowReader->read (&shadowBuffer, 0, n, pos, true, true);
        juce::AudioBuffer<float> block (shadowBuffer.getArrayOfWritePointers(), 2, n);
        playHead.playing = false;
        shadow->processBlock (block, noMidi);
    }
    lastBlock = -1;

    // L'encodeur AAC n'accepte que 44,1 ou 48 kHz
    outRate = (juce::exactlyEqual (take.sampleRate, 44100.0) || juce::exactlyEqual (take.sampleRate, 48000.0)) ? take.sampleRate : 48000.0;
    buffers.assign ((size_t) numFrameBuffers, std::vector<uint8_t> ((size_t) settings.width * (size_t) settings.height * 4));
    for (int i = 0; i < numFrameBuffers; ++i)
        freeBuffers.push_back (i);
    return true;
}

bool ExportJob::imagesReady() const
{
    return shadow != nullptr && shadow->folderStatus.load() != PrismAudioProcessor::FolderStatus::loading;
}

void ExportJob::start()
{
    status.store (Status::running);
    startThread (juce::Thread::Priority::normal);
}

void ExportJob::cancel()
{
    {
        std::lock_guard<std::mutex> lock (queueLock);
        cancelled.store (true);
    }
    queueSignal.notify_all();
}

juce::String ExportJob::getError() const
{
    const juce::ScopedLock sl (errorLock);
    return error;
}

void ExportJob::fail (const juce::String& message)
{
    {
        const juce::ScopedLock sl (errorLock);
        error = message;
    }
    status.store (Status::failed);
    cancel();
}

void ExportJob::applySnapshot (const Snapshot& s)
{
    for (size_t i = 0; i < paramMap.size(); ++i)
        if (auto* p = paramMap[i])
            if (std::abs (p->getValue() - s.params[i]) > 1.0e-7f)
                p->setValueNotifyingHost (s.params[i]);
}

bool ExportJob::prepareFrame (int frame)
{
    if (cancelled.load())
        return false;
    // Image n = instant n / fps : le PRISM fantôme a entendu tout le son jusque-là
    const int64_t target = juce::jmin (take.totalSamples, (int64_t) std::floor ((double) frame * take.sampleRate / settings.fps));
    while (shadowPos < target)
    {
        const int b = take.blockAt (shadowPos);
        const auto& snap = take.snapshots[(size_t) b];
        int64_t blockEnd = take.starts[(size_t) b] + snap.numSamples;
        if (blockEnd <= shadowPos)
            blockEnd = target;
        const int n = (int) std::min ({ target - shadowPos, blockEnd - shadowPos, (int64_t) maxShadowBlock });
        if (b != lastBlock)
        {
            lastBlock = b;
            applySnapshot (snap);
            if (snap.jump >= 0)
                shadow->jumpToImage.store (snap.jump);
        }
        shadow->midiScene.store (snap.midiScene);
        playHead.playing = snap.playing != 0;
        playHead.bpm = snap.bpm;
        playHead.ppq = snap.ppq + (playHead.playing ? (double) (shadowPos - take.starts[(size_t) b]) / take.sampleRate * snap.bpm / 60.0 : 0.0);
        shadowReader->read (&shadowBuffer, 0, n, shadowPos, true, true);
        juce::AudioBuffer<float> block (shadowBuffer.getArrayOfWritePointers(), 2, n);
        shadow->processBlock (block, noMidi);
        shadowPos += n;
    }
    return true;
}

bool ExportJob::deliver (const uint8_t* rgba, int frame)
{
    juce::ignoreUnused (frame);
    int index = -1;
    {
        std::unique_lock<std::mutex> lock (queueLock);
        queueSignal.wait (lock, [this] { return cancelled.load() || ! freeBuffers.empty(); });
        if (cancelled.load())
            return false;
        index = freeBuffers.front();
        freeBuffers.pop_front();
    }
    auto& buf = buffers[(size_t) index];
    std::memcpy (buf.data(), rgba, buf.size());
    // Empreinte (un octet sur 61 suffit à voir une différence)
    uint64_t h = frameHash.load();
    for (size_t i = 0; i < buf.size(); i += 61)
        h = (h ^ buf[i]) * 1099511628211ull;
    frameHash.store (h);
    {
        std::lock_guard<std::mutex> lock (queueLock);
        readyBuffers.push_back (index);
    }
    queueSignal.notify_all();
    return true;
}

bool ExportJob::writeAudioUntil (Encoder& encoder, int64_t targetOut)
{
    constexpr int chunk = 4096;
    juce::AudioBuffer<float> in (2, chunk + 64), out (2, chunk);
    std::vector<int16_t> pcm ((size_t) chunk * 2);
    const bool resample = ! juce::exactlyEqual (outRate, take.sampleRate);
    const double ratio = take.sampleRate / outRate;
    while (outPos < targetOut)
    {
        const int n = (int) juce::jmin<int64_t> (chunk, targetOut - outPos);
        if (! resample)
        {
            audioReader->read (&out, 0, n, inPos, true, true);
            inPos += n;
        }
        else
        {
            const int needIn = juce::jmin (in.getNumSamples(), (int) std::ceil (n * ratio) + 8);
            audioReader->read (&in, 0, needIn, inPos, true, true);
            int used = 0;
            for (int c = 0; c < 2; ++c)
                used = resamplers[(size_t) c].process (ratio, in.getReadPointer (c), out.getWritePointer (c), n);
            inPos += used;
        }
        const float* l = out.getReadPointer (0);
        const float* r = out.getReadPointer (1);
        for (int i = 0; i < n; ++i)
        {
            pcm[(size_t) i * 2] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, l[i]) * 32767.0f);
            pcm[(size_t) i * 2 + 1] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, r[i]) * 32767.0f);
        }
        if (! encoder.writeAudio (pcm.data(), n))
            return false;
        outPos += n;
    }
    return true;
}

void ExportJob::run()
{
    auto encoder = createEncoder();
    EncoderSettings es;
    es.path = settings.output.getFullPathName().toStdString();
    es.width = settings.width;
    es.height = settings.height;
    es.fps = settings.fps;
    es.sampleRate = (int) outRate;
    es.channels = 2;
    es.videoBitrate = recommendedBitrate (settings.width, settings.height, settings.fps);
    settings.output.deleteFile();
    std::string err;
    if (! encoder->open (es, err))
    {
        fail (err);
        return;
    }
    std::vector<uint8_t> nv12 ((size_t) settings.width * (size_t) settings.height * 3 / 2);
    const int64_t totalOut = (int64_t) std::llround ((double) take.totalSamples * outRate / take.sampleRate);
    for (int frame = 0; frame < totalFrames; ++frame)
    {
        int index = -1;
        {
            std::unique_lock<std::mutex> lock (queueLock);
            queueSignal.wait (lock, [this] { return cancelled.load() || ! readyBuffers.empty(); });
            if (cancelled.load())
            {
                std::string ignored;
                encoder->finish (ignored);
                if (status.load() == Status::running)
                    status.store (Status::cancelled);
                return;
            }
            index = readyBuffers.front();
            readyBuffers.pop_front();
        }
        rgbaToNv12 (buffers[(size_t) index].data(), settings.width, settings.height, nv12.data());
        {
            std::lock_guard<std::mutex> lock (queueLock);
            freeBuffers.push_back (index);
        }
        queueSignal.notify_all();
        if (! encoder->writeFrame (nv12.data()))
        {
            std::string ignored;
            encoder->finish (ignored);
            fail ("L'encodeur video a refuse une image");
            return;
        }
        // Le son qui va avec cette image
        const int64_t audioTarget = juce::jmin (totalOut, (int64_t) std::llround ((double) (frame + 1) * outRate / settings.fps));
        if (! writeAudioUntil (*encoder, audioTarget))
        {
            std::string ignored;
            encoder->finish (ignored);
            fail ("L'encodeur audio a refuse le son");
            return;
        }
        framesEncoded.store (frame + 1);
    }
    if (! writeAudioUntil (*encoder, totalOut) || ! encoder->finish (err))
    {
        fail (err.empty() ? juce::String ("Finalisation impossible") : juce::String (err));
        return;
    }
    status.store (Status::done);
}

//==============================================================================
ExportPanel::ExportPanel (PrismAudioProcessor& source, ExportJob::Settings settings, std::function<void()> onClose)
    : job (std::make_unique<ExportJob> (source, settings)), closeCallback (std::move (onClose))
{
    using namespace ravie::ui;
    setOpaque (true);
    title.setText ("EXPORT  " + settings.output.getFileName().toUpperCase(), juce::dontSendNotification);
    title.setFont (monoFont (13.0f, true));
    title.setColour (juce::Label::textColourId, colours::accentBright);
    status.setFont (monoFont (12.0f, true));
    status.setColour (juce::Label::textColourId, colours::text);
    status.setJustificationType (juce::Justification::centredLeft);
    bar.setColour (juce::ProgressBar::foregroundColourId, colours::accent);
    bar.setColour (juce::ProgressBar::backgroundColourId, colours::panelLight);
    for (auto* c : std::initializer_list<juce::Component*> { &title, &status, &bar, &cancelButton, &closeButton })
        addAndMakeVisible (c);
    addChildComponent (openButton);
    cancelButton.onClick = [this] { if (job != nullptr) job->cancel(); };
    closeButton.onClick = [this] { if (closeCallback) closeCallback(); };
    openButton.onClick = [this] { if (job != nullptr) job->getSettings().output.revealToUser(); };
    closeButton.setVisible (false);

    if (! job->prepare (prepareError))
    {
        job->fail (prepareError);
        status.setText ("ERREUR : " + prepareError.toUpperCase(), juce::dontSendNotification);
        cancelButton.setVisible (false);
        closeButton.setVisible (true);
    }
    else
        status.setText ("CHARGEMENT DES IMAGES...", juce::dontSendNotification);
    setSize (760, 560);
    startTimerHz (5);
}

ExportPanel::~ExportPanel()
{
    stopTimer();
    if (job != nullptr)
        job->cancel(); // débloque le rendu s'il attend l'encodeur
    view.reset();
    job.reset();
}

void ExportPanel::begin()
{
    started = true;
    view = std::make_unique<prism::VisualView> (job->getShadow());
    prism::VisualView::ExportTarget target;
    target.width = job->getSettings().width;
    target.height = job->getSettings().height;
    target.fps = job->getSettings().fps;
    target.totalFrames = job->getTotalFrames();
    target.prepareFrame = [j = job.get()] (int frame) { return j->prepareFrame (frame); };
    target.deliver = [j = job.get()] (const uint8_t* rgba, int frame) { return j->deliver (rgba, frame); };
    view->startExport (std::move (target));
    job->start();
    startMs = juce::Time::getMillisecondCounterHiRes();
    addAndMakeVisible (*view);
    resized();
}

void ExportPanel::timerCallback()
{
    if (job == nullptr)
        return;
    if (! started)
    {
        if (prepareError.isEmpty() && job->imagesReady())
            begin();
        return;
    }
    const auto st = job->getStatus();
    const int total = job->getTotalFrames(), done = job->framesEncoded.load();
    progress = total > 0 ? (double) done / total : 0.0;
    const double elapsed = (juce::Time::getMillisecondCounterHiRes() - startMs) * 0.001;
    if (st == ExportJob::Status::running)
    {
        const double videoSeconds = (double) done / job->getSettings().fps;
        const double speed = elapsed > 0.5 ? videoSeconds / elapsed : 0.0;
        juce::String text = "IMAGE " + juce::String (done) + " / " + juce::String (total);
        if (speed > 0.0)
        {
            const int left = juce::roundToInt ((job->getSeconds() - videoSeconds) / speed);
            text << "   " << juce::String (speed, 1) << "x TEMPS REEL   RESTE " << (left >= 60 ? juce::String (left / 60) + " MIN " : juce::String())
                 << juce::String (left % 60) << " S";
        }
        status.setText (text, juce::dontSendNotification);
        return;
    }
    stopTimer();
    cancelButton.setVisible (false);
    closeButton.setVisible (true);
    if (st == ExportJob::Status::done)
    {
        const auto file = job->getSettings().output;
        status.setText ("TERMINE EN " + juce::String (juce::roundToInt (elapsed)) + " S : " + file.getFileName() + "  ("
                            + juce::String (file.getSize() / 1048576.0, 1) + " MO)",
                        juce::dontSendNotification);
        openButton.setVisible (true);
        progress = 1.0;
    }
    else if (st == ExportJob::Status::failed)
        status.setText ("ERREUR : " + job->getError(), juce::dontSendNotification);
    else
        status.setText ("EXPORT ANNULE", juce::dontSendNotification);
}

void ExportPanel::paint (juce::Graphics& g)
{
    using namespace ravie::ui;
    g.fillAll (colours::background);
    g.setColour (juce::Colours::black);
    g.fillRect (getLocalBounds().reduced (16).withTrimmedTop (30).withTrimmedBottom (96));
}

void ExportPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    title.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (90);
    if (view != nullptr)
        view->setBounds (r);
    bottom.removeFromTop (10);
    bar.setBounds (bottom.removeFromTop (22));
    bottom.removeFromTop (8);
    status.setBounds (bottom.removeFromTop (22));
    bottom.removeFromTop (6);
    auto buttons = bottom.removeFromTop (26);
    closeButton.setBounds (buttons.removeFromRight (110));
    cancelButton.setBounds (closeButton.getBounds());
    buttons.removeFromRight (10);
    openButton.setBounds (buttons.removeFromRight (180));
}

//==============================================================================
namespace
{
class ExportWindow : public juce::DocumentWindow
{
public:
    ExportWindow (PrismAudioProcessor& p, ExportJob::Settings settings)
        : juce::DocumentWindow ("RAVIE PRISM - EXPORT VIDEO", ravie::ui::colours::background, juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton),
          processor (p)
    {
        panel = new ExportPanel (p, std::move (settings), [this] { closeButtonPressed(); });
        setUsingNativeTitleBar (true);
        setContentOwned (panel, true);
        setResizable (true, false);
        setAlwaysOnTop (true); // sinon Ableton la recouvre
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }

    void closeButtonPressed() override
    {
        // Détruite au prochain passage de la boucle : on peut être appelé depuis un bouton de la fenêtre
        auto* self = processor.exportWindow.release();
        if (self == nullptr)
            return;
        self->setVisible (false);
        juce::MessageManager::callAsync ([self] { delete self; });
    }

    ExportPanel* panel = nullptr;

private:
    PrismAudioProcessor& processor;
};
} // namespace

void openExportWindow (PrismAudioProcessor& p, ExportJob::Settings settings)
{
    if (auto* existing = dynamic_cast<ExportWindow*> (p.exportWindow.get()))
    {
        const auto st = existing->panel->getJob()->getStatus();
        if (st == ExportJob::Status::running || st == ExportJob::Status::waiting)
        {
            existing->toFront (true); // un export à la fois
            return;
        }
    }
    p.exportWindow.reset();
    p.exportWindow = std::make_unique<ExportWindow> (p, std::move (settings));
}

ExportPanel* findExportPanel (PrismAudioProcessor& p)
{
    if (auto* w = dynamic_cast<ExportWindow*> (p.exportWindow.get()))
        return w->panel;
    return nullptr;
}
} // namespace prism::video
