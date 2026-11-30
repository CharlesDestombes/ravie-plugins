#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

juce::AudioProcessorValueTreeState::ParameterLayout PrismAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto number = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> { 0.0f, 1.0f }, def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    };
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scene", 1 }, "Scene", StringArray { "TUNNEL", "PARTICLES", "KALEIDO", "SCOPE", "TERRAIN", "LASERS", "GLITCH", "IMAGE", "RETRO", "TEXT", "AUTO" }, autoScene));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "autobars", 1 }, "Auto Every", StringArray { "4 BARS", "8 BARS", "16 BARS", "32 BARS", "ON DROP" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "palette", 1 }, "Palette",
                                                        StringArray { "RAVIE", "ACID", "ICE", "FIRE", "TOXIC", "MONO", "MULTI" }, 0));
    number ("sens", "Sensitivity", 0.5f);
    number ("speed", "Speed", 0.5f);
    number ("trails", "Trails", 0.5f);
    number ("intensity", "Intensity", 0.7f);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "safe", 1 }, "Flash Safe", true));

    // Images
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgfx", 1 }, "Image FX",
                                                        StringArray { "PULSE", "LIQUID", "KALEIDO", "GLITCH", "HALFTONE", "MIX" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgchange", 1 }, "Image Change",
                                                        StringArray { "4 BARS", "8 BARS", "16 BARS", "ON DROP" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "imgfit", 1 }, "Image Fit", StringArray { "COVER", "FIT" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "overlay", 1 }, "Overlay", false));
    number ("ovsize", "Overlay Size", 0.35f);
    number ("ovopacity", "Overlay Opacity", 0.85f);

    // Texte libre (le texte lui-même est gardé dans la session, pas dans un paramètre)
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "textover", 1 }, "Text Overlay", false));
    return layout;
}

PrismAudioProcessor::PrismAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Prism images"),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
}

PrismAudioProcessor::~PrismAudioProcessor() { stopThread (4000); }

bool PrismAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && layouts.getMainInputChannelSet() == out;
}

void PrismAudioProcessor::prepareToPlay (double sampleRate, int)
{
    analyzer.prepare (sampleRate);
    currentSampleRate.store (sampleRate);
}

void PrismAudioProcessor::copyRecent (float* left, float* right, int n) const noexcept
{
    n = juce::jlimit (1, ringSize, n);
    const int w = ringWrite.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
    {
        const int idx = (w - n + i + ringSize) % ringSize;
        left[i] = ringL[(size_t) idx];
        right[i] = ringR[(size_t) idx];
    }
}

double PrismAudioProcessor::currentPpq() const noexcept
{
    const double ppq = hostPpq.load();
    if (! hostPlaying.load())
        return ppq;
    const double elapsedMs = juce::jlimit (0.0, 500.0, juce::Time::getMillisecondCounterHiRes() - hostStampMs.load());
    return ppq + elapsedMs / 60000.0 * hostBpm.load();
}

void PrismAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // Notes MIDI (toutes octaves) : C..G choisissent la scène, G# rend la main au réglage SCENE
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isNoteOn())
            continue;
        const int pc = m.getNoteNumber() % 12;
        if (pc <= imageScene)
            midiScene.store (pc);
        else if (pc == 8)
            midiScene.store (-1);
        else if (pc == 9)
            midiScene.store (retroScene);
        else if (pc == 10)
            midiScene.store (textScene);
    }
    midi.clear();
    // Le son n'est jamais modifié : on l'analyse seulement.
    const int n = buffer.getNumSamples();
    const float* left = buffer.getReadPointer (0);
    const float* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr;
    analyzer.process (left, right, n, apvts.getRawParameterValue ("sens")->load(), features);

    int w = ringWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        ringL[(size_t) w] = left[i];
        ringR[(size_t) w] = right != nullptr ? right[i] : left[i];
        w = (w + 1) % ringSize;
    }
    ringWrite.store (w, std::memory_order_release);

    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    hostPpq.store (host.ppq);
    hostBpm.store (host.bpm);
    hostPlaying.store (host.playing);
    hostStampMs.store (juce::Time::getMillisecondCounterHiRes());
}

//==============================================================================
bool PrismAudioProcessor::isImageFile (const juce::File& f)
{
    return f.hasFileExtension ("png;jpg;jpeg;gif;bmp");
}

std::shared_ptr<PrismImage> PrismAudioProcessor::loadImageFile (const juce::File& f)
{
    auto img = juce::ImageFileFormat::loadFrom (f);
    if (! img.isValid())
        return nullptr;
    img = img.convertedToFormat (juce::Image::ARGB);
    // On réduit les grandes photos : la mémoire et la carte graphique restent tranquilles
    const int longest = juce::jmax (img.getWidth(), img.getHeight());
    if (longest > maxImageSide)
    {
        const double k = (double) maxImageSide / longest;
        img = img.rescaled (juce::jmax (1, juce::roundToInt (img.getWidth() * k)), juce::jmax (1, juce::roundToInt (img.getHeight() * k)),
                            juce::Graphics::highResamplingQuality);
    }
    auto entry = std::make_shared<PrismImage>();
    entry->id = f.getFullPathName() + "@" + juce::String (f.getLastModificationTime().toMilliseconds());
    entry->name = f.getFileNameWithoutExtension();
    entry->image = img;
    const double tk = 160.0 / juce::jmax (img.getWidth(), img.getHeight());
    entry->thumbnail = img.rescaled (juce::jmax (1, juce::roundToInt (img.getWidth() * tk)), juce::jmax (1, juce::roundToInt (img.getHeight() * tk)),
                                     juce::Graphics::mediumResamplingQuality);
    return entry;
}

void PrismAudioProcessor::setImageFolder (const juce::String& path)
{
    apvts.state.setProperty ("imageFolder", path, nullptr);
    reloadImages();
}

juce::String PrismAudioProcessor::getImageFolder() const
{
    return apvts.state.getProperty ("imageFolder").toString();
}

void PrismAudioProcessor::reloadImages()
{
    stopThread (4000);
    {
        const juce::ScopedLock sl (imageLock);
        loadingFolder = getImageFolder();
    }
    if (loadingFolder.isEmpty())
    {
        const juce::ScopedLock sl (imageLock);
        images.clear();
        folderStatus.store (FolderStatus::none);
        imageVersion.fetch_add (1);
        return;
    }
    folderStatus.store (FolderStatus::loading);
    startThread (juce::Thread::Priority::low);
}

void PrismAudioProcessor::run()
{
    juce::String path;
    {
        const juce::ScopedLock sl (imageLock);
        path = loadingFolder;
    }
    const juce::File folder (path);
    if (! folder.isDirectory())
    {
        const juce::ScopedLock sl (imageLock);
        images.clear();
        folderStatus.store (FolderStatus::missing);
        imageVersion.fetch_add (1);
        return;
    }
    auto files = folder.findChildFiles (juce::File::findFiles, false);
    files.removeIf ([] (const juce::File& f) { return ! isImageFile (f) || f.isHidden(); });
    files.sort(); // ordre alphabétique : 01-..., 02-... pour choisir l'ordre du diaporama

    std::vector<std::shared_ptr<const PrismImage>> loaded;
    std::map<juce::String, std::shared_ptr<const PrismImage>> cache;
    {
        const juce::ScopedLock sl (imageLock);
        cache = imageCache;
    }
    for (const auto& f : files)
    {
        if (threadShouldExit())
            return;
        if ((int) loaded.size() >= maxImages)
            break;
        const auto id = f.getFullPathName() + "@" + juce::String (f.getLastModificationTime().toMilliseconds());
        if (auto it = cache.find (id); it != cache.end())
        {
            loaded.push_back (it->second);
            continue;
        }
        if (auto entry = loadImageFile (f))
            loaded.push_back (entry);
    }
    const juce::ScopedLock sl (imageLock);
    imageCache.clear();
    for (auto& e : loaded)
        imageCache[e->id] = e;
    images = std::move (loaded);
    folderStatus.store (images.empty() ? FolderStatus::empty : FolderStatus::ready);
    imageVersion.fetch_add (1);
}

std::vector<std::shared_ptr<const PrismImage>> PrismAudioProcessor::getImages() const
{
    const juce::ScopedLock sl (imageLock);
    return images;
}

//==============================================================================
void PrismAudioProcessor::setText (const juce::String& text)
{
    const auto clean = text.replaceCharacters ("\r\n\t", "   ").substring (0, maxTextLength);
    if (clean == getText())
        return;
    apvts.state.setProperty ("text", clean, nullptr);
    textVersion.fetch_add (1);
}

juce::String PrismAudioProcessor::getText() const
{
    return apvts.state.getProperty ("text").toString();
}

//==============================================================================
void PrismAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState(); // contient aussi le chemin du dossier d'images
    state.setProperty ("version", 4, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    // Anciennes versions : AUTO était l'index 3 (v1), 7 (v2) puis 8 (v3), il est maintenant à 10
    const int version = (int) state.getProperty ("version", 1);
    if (version < 4)
        for (auto child : state)
            if (child.getProperty ("id").toString() == "scene")
            {
                const int v = (int) child.getProperty ("value");
                if ((version < 2 && v == 3) || (version == 2 && v == 7) || (version == 3 && v == 8))
                    child.setProperty ("value", autoScene, nullptr);
            }
    const auto previousFolder = getImageFolder();
    const auto previousText = getText();
    apvts.replaceState (state);
    if (getText() != previousText)
        textVersion.fetch_add (1);
    ravie::ui::syncParametersToState (apvts);
    if (getImageFolder() != previousFolder || folderStatus.load() == FolderStatus::none)
        reloadImages();
}

juce::AudioProcessorEditor* PrismAudioProcessor::createEditor() { return new ravie::ui::EditorShell<PrismAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismAudioProcessor(); }
