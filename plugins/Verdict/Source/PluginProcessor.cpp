#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

#include <ravie/ui/Controls.h>

juce::AudioProcessorValueTreeState::ParameterLayout VerdictAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    StringArray systemNames, soloNames;
    for (auto& s : verdict::systems()) systemNames.add (s.name);
    for (auto& b : verdict::soloBands()) soloNames.add (b.name);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "listen", 1 }, "Listen", StringArray { "MIX", "REF" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Level Match", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "mono", 1 }, "Mono", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Ref Sync", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "system", 1 }, "System", systemNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "solo", 1 }, "Band Solo", soloNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Target", StringArray { "REFERENCE", "PROFIL" }, 0));
    return layout;
}

VerdictAudioProcessor::VerdictAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    // Valeurs par défaut (sources 2026 ; SoundCloud est incertain → réglable)
    platforms = { { "SPOTIFY", -14.0f }, { "YOUTUBE", -14.0f }, { "APPLE MUSIC", -16.0f }, { "SOUNDCLOUD", -14.0f },
                  { "DEEZER", -15.0f }, { "TIDAL", -14.0f }, { "AMAZON MUSIC", -14.0f } };
    for (auto& h : shortTermHistory)
        h.store (-120.0f);
}

VerdictAudioProcessor::~VerdictAudioProcessor()
{
    floatingWindow.reset(); // avant les paramètres : ses contrôles y sont attachés
    alive->store (false);
    jobs.removeAllJobs (true, 5000);
    analyzer.stopThread (2000);
}

bool VerdictAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
}

void VerdictAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    const bool rateChanged = std::abs (sr - sampleRate) > 1.0;
    sampleRate = sr;
    maxBlock = juce::jmax (1, samplesPerBlock);
    meter.prepare (sr);
    monitor.prepare (sr);
    analyzer.prepare (sr, &integrated);
    masking.prepare (sr);
    tpOversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
    tpOversampler->initProcessing ((size_t) maxBlock);
    tpBuffer.setSize (2, maxBlock);
    resetRequested.store (true);

    // La référence doit être au même taux que l'hôte : on la recharge si le taux a changé
    if (rateChanged)
        for (int slot = 0; slot < numRefSlots; ++slot)
            if (slotTracks[(size_t) slot] != nullptr)
                loadReference (slotTracks[(size_t) slot]->file, slot);
}

//==============================================================================
void VerdictAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0)
        return;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    const auto host = ravie::ui::HostPosition::read (getPlayHead());

    if (resetRequested.exchange (false))
    {
        masking.reset();
        meter.reset();
        truePeak.store (-120.0f);
        samplePeak.store (-120.0f);
        for (auto& h : shortTermHistory)
            h.store (-120.0f);
        for (auto& h : songMap)
            h.store (-120.0f);
        punchPeaks.fill (0.0f);
        punchAcc = 0.0f;
        psr.store (-120.0f);
    }

    // Carte du morceau : short term rangé selon la position de lecture (1 case par seconde)
    const double hostSec = host.ppq * 60.0 / host.bpm;
    if (host.playing && hostSec >= 0.0)
    {
        const auto idx = (size_t) (hostSec);
        if (idx < songMap.size())
        {
            const float st = (float) meter.getShortTerm();
            if (st > -70.0f)
                songMap[idx].store (st);
            songLength.store (juce::jmax (songLength.load(), (int) idx + 1));
        }
    }

    // --- Mesures du mix (toujours sur le signal d'entrée, avant l'écoute) ---
    float sPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        punchAcc = juce::jmax (punchAcc, std::abs (left[i]), std::abs (right[i]));
        if (meter.process (left[i], right[i]))
        {
            // PUNCH (PSR) : écart entre les crêtes récentes et le volume court terme
            punchPeaks[(size_t) punchWrite] = punchAcc;
            punchWrite = (punchWrite + 1) % (int) punchPeaks.size();
            punchAcc = 0.0f;
            const float pk = *std::max_element (punchPeaks.begin(), punchPeaks.end());
            const double st = meter.getShortTerm();
            psr.store (st > -70.0 && pk > 0.0f ? juce::Decibels::gainToDecibels (pk) - (float) st : -120.0f);
            momentary.store ((float) meter.getMomentary());
            shortTerm.store ((float) meter.getShortTerm());
            integrated.store ((float) meter.getIntegrated());
            lra.store ((float) meter.getLRA());
            maxMomentary.store ((float) meter.getMaxMomentary());
            maxShortTerm.store ((float) meter.getMaxShortTerm());
            const int w = historyWrite.load();
            shortTermHistory[(size_t) w].store ((float) meter.getShortTerm());
            historyWrite.store ((w + 1) % (int) shortTermHistory.size());
        }
        sPeak = juce::jmax (sPeak, std::abs (left[i]), std::abs (right[i]));
    }
    samplePeak.store (juce::jmax (samplePeak.load(), juce::Decibels::gainToDecibels (sPeak, -120.0f)));

    // True peak : suréchantillonnage x4 (crêtes entre les échantillons)
    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        for (int ch = 0; ch < 2; ++ch)
            tpBuffer.copyFrom (ch, 0, buffer, ch, start, len);
        juce::dsp::AudioBlock<float> block (tpBuffer.getArrayOfWritePointers(), 2, (size_t) len);
        auto up = tpOversampler->processSamplesUp (block);
        float tp = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                tp = juce::jmax (tp, std::abs (up.getSample (ch, (int) i)));
        truePeak.store (juce::jmax (truePeak.load(), juce::Decibels::gainToDecibels (tp, -120.0f)));
    }

    analyzer.push (left, right, n, host.playing);

    // Masquage kick / basse : seulement si une piste arrive dans l'entrée sidechain
    {
        const float* scL = nullptr;
        const float* scR = nullptr;
        if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            if (sc.getNumChannels() > 0)
            {
                scL = sc.getReadPointer (0);
                scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : nullptr;
            }
        }
        masking.process (left, right, scL, scR, n);
    }

    // Alignement de volume de la référence : suit le mix en continu (quelle que soit la page affichée)
    if (refLufs.load() > -70.0f && integrated.load() > -70.0f)
        refGainDb.store (juce::jlimit (-24.0f, 24.0f, integrated.load() - refLufs.load()));

    // Vectorscope (1 échantillon sur 2)
    {
        const auto scope = scopeFifo.write (n / 2);
        int k = 0;
        for (int part = 0; part < 2; ++part)
        {
            const int size = part == 0 ? scope.blockSize1 : scope.blockSize2;
            const int startIdx = part == 0 ? scope.startIndex1 : scope.startIndex2;
            for (int i = 0; i < size; ++i, k += 2)
            {
                scopeData[0][(size_t) (startIdx + i)] = left[k];
                scopeData[1][(size_t) (startIdx + i)] = right[k];
            }
        }
    }

    // --- Pendant un export : la sortie reste STRICTEMENT le signal d'entrée ---
    exporting.store (isNonRealtime());
    if (isNonRealtime())
        return;

    // --- Écoute : MIX ou REF (avec alignement de volume) ---
    auto* ref = currentRef.load();
    const bool wantRef = apvts.getRawParameterValue ("listen")->load() > 0.5f && ref != nullptr && ref->audio.getNumSamples() > 0;
    const float targetGain = apvts.getRawParameterValue ("match")->load() > 0.5f ? juce::Decibels::decibelsToGain (refGainDb.load()) : 1.0f;
    const float fade = 1.0f - std::exp (-1.0f / (0.01f * (float) sampleRate));

    if (wantRef || listenMix > 0.001f)
    {
        const int total = ref != nullptr ? ref->audio.getNumSamples() : 0;
        const double rs = total * (double) regionStart.load(), re = juce::jmax (rs + 1024.0, total * (double) regionEnd.load());
        double pos = refPosition.load();
        // SYNC : la référence repart du début de la région quand Ableton lance la lecture
        // ou reboucle, et suit le transport (pause quand Ableton s'arrête).
        const bool sync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
        bool paused = false;
        if (sync && host.playing)
        {
            if (! wasPlaying || hostSec < lastHostSec - 0.05 || hostSec > lastHostSec + 1.0)
                syncAnchorSec = hostSec;
            const double len = re - rs;
            const double offset = std::fmod ((hostSec - syncAnchorSec) * sampleRate, len);
            pos = rs + juce::jmax (0.0, offset);
        }
        else if (sync && hostKnowsTransport)
            paused = true;
        if (pos < rs || pos >= re)
            pos = rs;
        const float* rl = ref != nullptr ? ref->audio.getReadPointer (0) : nullptr;
        const float* rr = ref != nullptr ? ref->audio.getReadPointer (ref->audio.getNumChannels() > 1 ? 1 : 0) : nullptr;

        for (int i = 0; i < n; ++i)
        {
            listenMix += ((wantRef ? 1.0f : 0.0f) - listenMix) * fade;
            refGainSmooth += (targetGain - refGainSmooth) * 0.001f;
            float sl = 0.0f, sr = 0.0f;
            if (rl != nullptr && total > 0 && ! paused)
            {
                const auto idx = juce::jlimit (0, total - 1, (int) pos);
                sl = rl[idx] * refGainSmooth;
                sr = rr[idx] * refGainSmooth;
                if (! paused)
                    pos += 1.0;
                if (pos >= re)
                    pos = rs; // boucle sur la région choisie
            }
            left[i] += (sl - left[i]) * listenMix;
            right[i] += (sr - right[i]) * listenMix;
        }
        refPosition.store (pos);
    }
    wasPlaying = host.playing;
    lastHostSec = hostSec;
    if (host.playing)
        hostKnowsTransport = true;

    // --- Mono, simulation de système, solo de bande ---
    monitor.configure ((int) apvts.getRawParameterValue ("system")->load(), (int) apvts.getRawParameterValue ("solo")->load());
    const bool mono = apvts.getRawParameterValue ("mono")->load() > 0.5f;
    for (int i = 0; i < n; ++i)
        monitor.process (left[i], right[i], mono);
}

//==============================================================================
std::unique_ptr<ReferenceTrack> VerdictAudioProcessor::readFile (const juce::File& file, double targetRate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return nullptr;

    const auto maxSamples = (juce::int64) (reader->sampleRate * 60.0 * 15.0); // 15 min max
    const int length = (int) juce::jmin (reader->lengthInSamples, maxSamples);
    juce::AudioBuffer<float> raw (2, length);
    reader->read (&raw, 0, length, 0, true, reader->numChannels > 1);
    if (reader->numChannels == 1)
        raw.copyFrom (1, 0, raw, 0, 0, length);

    auto ref = std::make_unique<ReferenceTrack>();
    ref->name = file.getFileNameWithoutExtension();
    ref->file = file;
    ref->sampleRate = targetRate;

    // Rééchantillonnage au taux de l'hôte
    const double ratio = reader->sampleRate / targetRate;
    const int outLength = (int) (length / ratio);
    ref->audio.setSize (2, outLength);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.process (ratio, raw.getReadPointer (ch), ref->audio.getWritePointer (ch), outLength);
    }

    ref->overview.assign (1000, 0.0f);
    for (int i = 0; i < outLength; ++i)
    {
        auto& o = ref->overview[(size_t) ((juce::int64) i * 1000 / outLength)];
        o = juce::jmax (o, std::abs (ref->audio.getSample (0, i)), std::abs (ref->audio.getSample (1, i)));
    }
    return ref;
}

void VerdictAudioProcessor::loadReference (const juce::File& file, int slot)
{
    if (slot < 0)
        slot = activeSlot.load();
    slot = juce::jlimit (0, numRefSlots - 1, slot);
    ++busyJobs;
    setStatus ("CHARGEMENT DE " + file.getFileName().toUpperCase() + "...");
    slotFiles[(size_t) slot] = file;
    const double rate = sampleRate;
    jobs.addJob ([this, file, rate, slot]
    {
        auto ref = readFile (file, rate);
        if (ref == nullptr)
        {
            setStatus ("IMPOSSIBLE DE LIRE " + file.getFileName().toUpperCase());
            --busyJobs;
            return;
        }
        juce::MessageManager::callAsync ([this, flag = alive, slot, r = std::shared_ptr<ReferenceTrack> (std::move (ref))]() mutable
        {
            if (! flag->load())
                return;
            // Le stockage et l'échange se font sur le thread de l'interface
            refStore.push_back (std::unique_ptr<ReferenceTrack> (new ReferenceTrack (std::move (*r))));
            slotTracks[(size_t) slot] = refStore.back().get();
            {
                const juce::ScopedLock sl (dataLock);
                slotNames[(size_t) slot] = slotTracks[(size_t) slot]->name;
            }
            // Les références qui ne sont plus dans un emplacement partent (en gardant les 2 dernières, peut-être encore lues)
            for (size_t i = 0; i < refStore.size() && refStore.size() > (size_t) numRefSlots + 2;)
            {
                auto* t = refStore[i].get();
                if (std::find (slotTracks.begin(), slotTracks.end(), t) == slotTracks.end() && t != currentRef.load())
                    refStore.erase (refStore.begin() + (std::ptrdiff_t) i);
                else
                    ++i;
            }
            if (slot == activeSlot.load())
            {
                currentRef.store (slotTracks[(size_t) slot]);
                refPosition.store (0.0);
                analyseRegion();
            }
            ++refVersion;
            --busyJobs;
        });
    });
}

void VerdictAudioProcessor::selectReference (int slot)
{
    slot = juce::jlimit (0, numRefSlots - 1, slot);
    const int old = activeSlot.load();
    if (slot == old)
        return;
    slotStart[(size_t) old] = regionStart.load();
    slotEnd[(size_t) old] = regionEnd.load();
    activeSlot.store (slot);
    regionStart.store (slotStart[(size_t) slot]);
    regionEnd.store (slotEnd[(size_t) slot]);
    currentRef.store (slotTracks[(size_t) slot]);
    refPosition.store (0.0);
    if (slotTracks[(size_t) slot] != nullptr)
        analyseRegion();
    else
    {
        const juce::ScopedLock sl (dataLock);
        refProfile = {};
        refLufs.store (-120.0f);
        status = "REFERENCE " + juce::String (slot + 1) + " : VIDE (CHARGE UN FICHIER)";
    }
    ++refVersion;
}

void VerdictAudioProcessor::analyseRegion()
{
    auto* ref = currentRef.load();
    if (ref == nullptr)
        return;
    ++busyJobs;
    setStatus ("ANALYSE DE LA REFERENCE...");
    const int total = ref->audio.getNumSamples();
    const int start = (int) (total * regionStart.load()), end = (int) (total * regionEnd.load());
    jobs.addJob ([this, ref, start, end]
    {
        auto profile = verdict::analyseBuffer (ref->audio, ref->sampleRate, start, end);
        {
            const juce::ScopedLock sl (dataLock);
            refProfile = profile;
            refLufs.store (profile.valid ? profile.lufs : -120.0f);
            status = profile.valid ? "REFERENCE : " + ref->name.toUpperCase() + "  (" + juce::String (profile.lufs, 1) + " LUFS)"
                                   : "REGION TROP COURTE";
        }
        ++refVersion;
        --busyJobs;
    });
}

verdict::TonalProfile VerdictAudioProcessor::getTarget() const
{
    const bool profile = apvts.getRawParameterValue ("target")->load() > 0.5f;
    return profile ? getGenreProfile() : getReferenceProfile();
}

//==============================================================================
juce::File VerdictAudioProcessor::snapshotMix()
{
    const auto mix = analyzer.getSnapshot().average;
    if (! mix.valid)
        return {};
    auto folder = profileFolder().getChildFile ("Versions");
    folder.createDirectory();
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %Hh%M");
    auto file = folder.getChildFile (trackName.trim() + " " + stamp + ".verdictprofile").getNonexistentSibling();
    auto profile = mix;
    profile.lufs = integrated.load();
    profile.truePeak = truePeak.load();
    profile.lra = lra.load();
    profile.numSources = 1;
    writeProfile (profile, file);
    return file;
}

juce::File VerdictAudioProcessor::profileFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Verdict Profiles");
}

namespace
{
juce::String join (const float* v, int n)
{
    juce::StringArray s;
    for (int i = 0; i < n; ++i)
        s.add (juce::String (v[i], 3));
    return s.joinIntoString (",");
}

void split (const juce::String& text, float* v, int n)
{
    juce::StringArray s;
    s.addTokens (text, ",", "");
    for (int i = 0; i < juce::jmin (n, s.size()); ++i)
        v[i] = s[i].getFloatValue();
}
} // namespace

void VerdictAudioProcessor::writeProfile (const verdict::TonalProfile& avg, const juce::File& saveTo)
{
    juce::XmlElement xml ("VERDICT_PROFILE");
    xml.setAttribute ("name", saveTo.getFileNameWithoutExtension());
    xml.setAttribute ("sources", avg.numSources);
    xml.setAttribute ("lufs", avg.lufs);
    xml.setAttribute ("truePeak", avg.truePeak);
    xml.setAttribute ("lra", avg.lra);
    xml.setAttribute ("thirds", join (avg.thirdsDb.data(), verdict::numThirds));
    xml.setAttribute ("thirdsStd", join (avg.thirdsStd.data(), verdict::numThirds));
    xml.setAttribute ("bands", join (avg.bandsDb.data(), verdict::numBands));
    xml.setAttribute ("side", join (avg.sideRatioDb.data(), verdict::numBands));
    xml.setAttribute ("curve", join (avg.curveDb.data(), verdict::numDisplayBins));
    saveTo.getParentDirectory().createDirectory();
    xml.writeTo (saveTo);
}

void VerdictAudioProcessor::buildProfile (const juce::Array<juce::File>& files, const juce::File& saveTo)
{
    ++busyJobs;
    setStatus ("CONSTRUCTION DU PROFIL (" + juce::String (files.size()) + " REFERENCES)...");
    jobs.addJob ([this, files, saveTo]
    {
        std::vector<verdict::TonalProfile> list;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        for (auto& f : files)
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
            if (reader == nullptr)
                continue;
            const int len = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0));
            juce::AudioBuffer<float> b (2, len);
            reader->read (&b, 0, len, 0, true, reader->numChannels > 1);
            if (reader->numChannels == 1)
                b.copyFrom (1, 0, b, 0, 0, len);
            list.push_back (verdict::analyseBuffer (b, reader->sampleRate, 0, len));
            setStatus ("PROFIL : " + juce::String ((int) list.size()) + " / " + juce::String (files.size()) + " ANALYSEES");
        }
        auto avg = verdict::averageProfiles (list);

        writeProfile (avg, saveTo);

        juce::MessageManager::callAsync ([this, flag = alive, saveTo] { if (flag->load()) { loadProfile (saveTo); --busyJobs; } });
    });
}

bool VerdictAudioProcessor::loadProfile (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("VERDICT_PROFILE"))
        return false;
    verdict::TonalProfile p;
    p.valid = true;
    p.numSources = xml->getIntAttribute ("sources", 1);
    p.lufs = (float) xml->getDoubleAttribute ("lufs");
    p.truePeak = (float) xml->getDoubleAttribute ("truePeak");
    p.lra = (float) xml->getDoubleAttribute ("lra");
    split (xml->getStringAttribute ("thirds"), p.thirdsDb.data(), verdict::numThirds);
    split (xml->getStringAttribute ("thirdsStd"), p.thirdsStd.data(), verdict::numThirds);
    split (xml->getStringAttribute ("bands"), p.bandsDb.data(), verdict::numBands);
    split (xml->getStringAttribute ("side"), p.sideRatioDb.data(), verdict::numBands);
    split (xml->getStringAttribute ("curve"), p.curveDb.data(), verdict::numDisplayBins);

    const juce::ScopedLock sl (dataLock);
    genreProfile = p;
    profileName = xml->getStringAttribute ("name", file.getFileNameWithoutExtension()).toUpperCase();
    profileFile = file;
    status = "PROFIL " + profileName + " (" + juce::String (p.numSources) + " REFERENCES)";
    ++refVersion;
    return true;
}

void VerdictAudioProcessor::setPlatformTarget (int index, float lufs)
{
    const juce::ScopedLock sl (dataLock);
    if (index >= 0 && index < (int) platforms.size())
        platforms[(size_t) index].target = juce::jlimit (-30.0f, 0.0f, lufs);
}

//==============================================================================
void VerdictAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto* ref = currentRef.load())
        state.setProperty ("refFile", ref->file.getFullPathName(), nullptr);
    state.setProperty ("refSlot", activeSlot.load(), nullptr);
    for (int slot = 0; slot < numRefSlots; ++slot)
    {
        const juce::String n (slot + 1);
        if (slotFiles[(size_t) slot] != juce::File())
            state.setProperty ("refFile" + n, slotFiles[(size_t) slot].getFullPathName(), nullptr);
        const bool active = slot == activeSlot.load();
        state.setProperty ("regionStart" + n, active ? regionStart.load() : slotStart[(size_t) slot], nullptr);
        state.setProperty ("regionEnd" + n, active ? regionEnd.load() : slotEnd[(size_t) slot], nullptr);
    }
    state.setProperty ("regionStart", regionStart.load(), nullptr);
    state.setProperty ("regionEnd", regionEnd.load(), nullptr);
    state.setProperty ("trackName", trackName, nullptr);
    {
        const juce::ScopedLock sl (dataLock);
        state.setProperty ("profileFile", profileFile.getFullPathName(), nullptr);
        juce::StringArray p;
        for (auto& pl : platforms)
            p.add (juce::String (pl.target, 1));
        state.setProperty ("platforms", p.joinIntoString (","), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VerdictAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    regionStart.store ((float) state.getProperty ("regionStart", 0.0f));
    regionEnd.store ((float) state.getProperty ("regionEnd", 1.0f));
    trackName = state.getProperty ("trackName", "MA TRACK").toString();
    {
        juce::StringArray p;
        p.addTokens (state.getProperty ("platforms").toString(), ",", "");
        const juce::ScopedLock sl (dataLock);
        for (int i = 0; i < juce::jmin (p.size(), (int) platforms.size()); ++i)
            platforms[(size_t) i].target = p[i].getFloatValue();
    }
    const int slotIndex = juce::jlimit (0, numRefSlots - 1, (int) state.getProperty ("refSlot", 0));
    if (! state.hasProperty ("refFile1")) // ancienne session : une seule référence, dans l'emplacement 1
    {
        if (state.hasProperty ("refFile"))
            state.setProperty ("refFile1", state.getProperty ("refFile"), nullptr);
        state.setProperty ("regionStart1", state.getProperty ("regionStart", 0.0f), nullptr);
        state.setProperty ("regionEnd1", state.getProperty ("regionEnd", 1.0f), nullptr);
    }
    activeSlot.store (slotIndex);
    for (int slot = 0; slot < numRefSlots; ++slot)
    {
        const juce::String n (slot + 1);
        slotStart[(size_t) slot] = (float) state.getProperty ("regionStart" + n, 0.0f);
        slotEnd[(size_t) slot] = (float) state.getProperty ("regionEnd" + n, 1.0f);
        const juce::String path = state.getProperty ("refFile" + n).toString();
        const juce::File f (path);
        const auto* loaded = slotTracks[(size_t) slot];
        const bool alreadyLoaded = loaded != nullptr && loaded->file == f; // undo / A-B : pas de rechargement inutile
        if (path.isNotEmpty() && f.existsAsFile() && ! alreadyLoaded)
            loadReference (f, slot);
    }
    regionStart.store (slotStart[(size_t) slotIndex]);
    regionEnd.store (slotEnd[(size_t) slotIndex]);
    if (currentRef.load() != slotTracks[(size_t) slotIndex])
        currentRef.store (slotTracks[(size_t) slotIndex]);
    const juce::File profFile (state.getProperty ("profileFile").toString());
    if (state.getProperty ("profileFile").toString().isNotEmpty() && profFile.existsAsFile())
        loadProfile (profFile);
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* VerdictAudioProcessor::createEditor() { return new ravie::ui::EditorShell<VerdictAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VerdictAudioProcessor(); }
