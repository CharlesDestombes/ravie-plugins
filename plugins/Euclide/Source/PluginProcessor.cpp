#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>

using namespace euclide;

juce::AudioProcessorValueTreeState::ParameterLayout EuclideAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto& defaults = kits()[0].tracks;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };

    for (int t = 0; t < numTracks; ++t)
    {
        const auto& d = defaults[(size_t) t];
        auto id = [t] (const char* name) { return ParameterID { trackParam (t, name), 1 }; };
        const String n = "T" + String (t + 1) + " ";
        layout.add (std::make_unique<AudioParameterBool> (id ("on"), n + "On", true));
        layout.add (std::make_unique<AudioParameterChoice> (id ("sound"), n + "Sound", soundNames(), d.sound));
        layout.add (std::make_unique<AudioParameterInt> (id ("steps"), n + "Steps", 1, maxSteps, d.steps));
        layout.add (std::make_unique<AudioParameterInt> (id ("hits"), n + "Hits", 0, maxSteps, d.hits));
        layout.add (std::make_unique<AudioParameterInt> (id ("rot"), n + "Rotate", 0, maxSteps - 1, d.rot));
        layout.add (std::make_unique<AudioParameterInt> (id ("acc"), n + "Accents", 0, maxSteps, d.acc));
        layout.add (std::make_unique<AudioParameterChoice> (id ("rate"), n + "Rate", rateNames(), d.rate));
        layout.add (std::make_unique<AudioParameterFloat> (id ("chance"), n + "Chance", NormalisableRange<float> { 0.0f, 1.0f }, d.chance,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        layout.add (std::make_unique<AudioParameterFloat> (id ("tune"), n + "Tune", NormalisableRange<float> { -24.0f, 24.0f, 0.1f }, d.tune,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                               return (v > 0.05f ? "+" : "") + String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1); })));
        NormalisableRange<float> decayRange { 0.1f, 4.0f };
        decayRange.setSkewForCentre (1.0f);
        layout.add (std::make_unique<AudioParameterFloat> (id ("decay"), n + "Decay", decayRange, d.decay,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                               return "x" + String (v, 2); })));
        layout.add (std::make_unique<AudioParameterFloat> (id ("drive"), n + "Drive", NormalisableRange<float> { 0.0f, 1.0f }, d.drive,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                               return v < 0.005f ? String ("-") : String (roundToInt (v * 100.0f)); })));
        layout.add (std::make_unique<AudioParameterFloat> (id ("level"), n + "Level", NormalisableRange<float> { -40.0f, 6.0f, 0.1f }, d.levelDb,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                               return v <= -39.9f ? String ("-INF") : String (v, 1); })));
        layout.add (std::make_unique<AudioParameterFloat> (id ("pan"), n + "Pan", NormalisableRange<float> { -1.0f, 1.0f, 0.01f }, d.pan,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                               const int i = roundToInt (v * 50.0f);
                                                               return i == 0 ? String ("C") : (i < 0 ? "L" + String (-i) : "R" + String (i)); })));
        layout.add (std::make_unique<AudioParameterInt> (id ("note"), n + "MIDI Note", 0, 127, d.note >= 0 ? d.note : defaultNote (d.sound),
                                                         AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
                                                             return MidiMessage::getMidiNoteName (v, true, true, 3); })));
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing", NormalisableRange<float> { 0.0f, 0.7f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.005f ? String ("OFF") : String (roundToInt (50.0f + v * 50.0f)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "human", 1 }, "Humanize", NormalisableRange<float> { 0.0f, 1.0f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Bus Drive", NormalisableRange<float> { 0.0f, 1.0f }, 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> { -24.0f, 6.0f, 0.1f }, -3.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return String (v, 1) + " dB"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sound", 1 }, "Internal Sounds", true));
    return layout;
}

EuclideAudioProcessor::EuclideAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    kitName = kits()[0].name;
    pendingHits.reserve (64);
    pendingOffs.reserve (64);
    triggers.reserve (256);
    resetSequencer();
}

bool EuclideAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void EuclideAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = juce::jmax (32, samplesPerBlock);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing ((size_t) maxBlock);
    for (auto& pair : voices)
        for (auto& v : pair)
            v.prepare ((float) (sr * 2.0));
    limiter.prepare (sr, 0.97f, 80.0f);
    outGain.reset (sr, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    pendingHits.clear();
    pendingOffs.clear();
    lastQ = -1.0;
    resetSequencer();
}

void EuclideAudioProcessor::resetSequencer() noexcept
{
    lastStep.fill (std::numeric_limits<long long>::min());
}

EuclideAudioProcessor::TrackState EuclideAudioProcessor::readTrack (int t) const noexcept
{
    auto get = [this, t] (const char* name) { return apvts.getRawParameterValue (trackParam (t, name))->load(); };
    TrackState s;
    s.on = get ("on") > 0.5f;
    s.sound = juce::jlimit (0, numSounds - 1, (int) get ("sound"));
    s.steps = juce::jlimit (1, maxSteps, (int) get ("steps"));
    s.hits = juce::jlimit (0, s.steps, (int) get ("hits"));
    s.rot = (int) get ("rot") % s.steps;
    s.acc = juce::jlimit (0, s.hits, (int) get ("acc"));
    s.rate = (int) get ("rate");
    s.note = (int) get ("note");
    s.chance = get ("chance");
    s.tune = get ("tune");
    s.decay = get ("decay");
    s.drive = get ("drive");
    s.levelDb = get ("level");
    s.pan = get ("pan");
    return s;
}

double EuclideAudioProcessor::swingWarp (double q, double pairQ, double swing) noexcept
{
    // Le 2e pas de chaque paire arrive en retard (même principe que le swing d'une MPC)
    if (swing <= 0.0)
        return q;
    const double s = pairQ * 0.5, base = std::floor (q / pairQ) * pairQ, t = q - base, split = s * (1.0 + swing);
    return base + (t < split ? t / (1.0 + swing) : s + (t - split) / (1.0 - swing));
}

void EuclideAudioProcessor::fireHit (juce::MidiBuffer& out, int sample, double q, int track, int velocity)
{
    const auto& ts = blockTracks[(size_t) track];
    velocity = juce::jlimit (1, 127, velocity);
    // une même note encore tenue : on la coupe avant de la rejouer
    for (auto it = pendingOffs.begin(); it != pendingOffs.end();)
        if (it->note == ts.note)
        {
            out.addEvent (juce::MidiMessage::noteOff (1, it->note), sample);
            it = pendingOffs.erase (it);
        }
        else
            ++it;
    out.addEvent (juce::MidiMessage::noteOn (1, ts.note, (juce::uint8) velocity), sample);
    pendingOffs.push_back ({ q + 0.5 / stepsPerQuarter (ts.rate), ts.note });
    triggers.push_back ({ sample, track, (float) velocity / 127.0f });
    hitCount[(size_t) track].fetch_add (1, std::memory_order_relaxed);
}

void EuclideAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const double swing = get ("swing");
    const float human = get ("human"), busDrive = get ("drive");
    const bool soundOn = get ("sound") > 0.5f;
    outGain.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    for (int t = 0; t < numTracks; ++t)
        blockTracks[(size_t) t] = readTrack (t);

    triggers.clear();
    juce::MidiBuffer out;

    // MIDI entrant : une note = la piste réglée sur cette note (jouer le kit au clavier / au pad)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            for (int t = 0; t < numTracks; ++t)
                if (blockTracks[(size_t) t].note == m.getNoteNumber())
                {
                    triggers.push_back ({ meta.samplePosition, t, m.getFloatVelocity() });
                    hitCount[(size_t) t].fetch_add (1, std::memory_order_relaxed);
                }
    }
    // Clic sur un numéro de piste dans l'interface
    if (const auto mask = auditionMask.exchange (0))
        for (int t = 0; t < numTracks; ++t)
            if (mask & (1u << (uint32_t) t))
            {
                triggers.push_back ({ 0, t, 0.85f });
                hitCount[(size_t) t].fetch_add (1, std::memory_order_relaxed);
            }

    auto flushOffs = [&] (int sample)
    {
        for (auto& o : pendingOffs)
            out.addEvent (juce::MidiMessage::noteOff (1, o.note), sample);
        pendingOffs.clear();
        pendingHits.clear();
    };

    if (! host.playing && wasPlaying)
    {
        flushOffs (0);
        resetSequencer();
        for (auto& p : playStep)
            p.store (-1);
    }
    wasPlaying = host.playing;
    transportPlaying.store (host.playing);

    if (host.playing)
    {
        const double qps = host.bpm / 60.0 / sampleRate;
        const double humanMaxQ = 12.0 * host.bpm / 60000.0; // 12 ms maximum de retard
        for (int i = 0; i < n; ++i)
        {
            const double q = host.ppq + i * qps;
            if (q + 1.0e-6 < lastQ) // boucle / saut en arrière : on repart proprement
            {
                flushOffs (i);
                resetSequencer();
            }
            lastQ = q;

            for (size_t k = 0; k < pendingHits.size();)
                if (pendingHits[k].atQ <= q)
                {
                    const auto h = pendingHits[k];
                    pendingHits.erase (pendingHits.begin() + (long) k);
                    fireHit (out, i, q, h.track, h.velocity);
                }
                else
                    ++k;
            for (size_t k = 0; k < pendingOffs.size();)
                if (pendingOffs[k].atQ <= q)
                {
                    out.addEvent (juce::MidiMessage::noteOff (1, pendingOffs[k].note), i);
                    pendingOffs.erase (pendingOffs.begin() + (long) k);
                }
                else
                    ++k;

            for (int t = 0; t < numTracks; ++t)
            {
                const auto& ts = blockTracks[(size_t) t];
                const double spq = stepsPerQuarter (ts.rate);
                const bool triplet = ts.rate >= 4;
                const double qs = triplet ? q : swingWarp (q, 2.0 / spq, swing);
                const double stepPos = qs * spq + 1.0e-9;
                const auto idx = (long long) std::floor (stepPos);
                if (idx == lastStep[(size_t) t])
                    continue;
                const bool first = lastStep[(size_t) t] == std::numeric_limits<long long>::min();
                lastStep[(size_t) t] = idx;
                const int pos = (int) (((idx % ts.steps) + ts.steps) % ts.steps);
                playStep[(size_t) t].store (pos, std::memory_order_relaxed);
                if (first && stepPos - (double) idx > 0.05) // lecture lancée au milieu d'un pas : on attend le suivant
                    continue;
                if (! ts.on || ! euclidHit (ts.steps, ts.hits, ts.rot, pos) || rng.next01() >= ts.chance)
                    continue;

                int velocity = isAccent (ts.steps, ts.hits, ts.rot, ts.acc, pos) ? 127 : 92;
                double delayQ = 0.0;
                if (human > 0.0f)
                {
                    velocity += juce::roundToInt (rng.nextBipolar() * human * 20.0f);
                    delayQ = rng.next01() * human * humanMaxQ;
                }
                if (delayQ <= 1.0e-9)
                    fireHit (out, i, q, t, velocity);
                else
                    pendingHits.push_back ({ q + delayQ, t, velocity });
            }
        }
    }

    // --- Rendu audio (suréchantillonné ×2) -----------------------------------------
    std::stable_sort (triggers.begin(), triggers.end(), [] (const Trigger& a, const Trigger& b) { return a.sample < b.sample; });
    std::array<float, numTracks> gainL {}, gainR {};
    for (int t = 0; t < numTracks; ++t)
    {
        const auto& ts = blockTracks[(size_t) t];
        const float g = ts.levelDb <= -39.9f ? 0.0f : juce::Decibels::decibelsToGain (ts.levelDb);
        const float angle = (ts.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        gainL[(size_t) t] = g * std::cos (angle) * 1.4142f;
        gainR[(size_t) t] = g * std::sin (angle) * 1.4142f;
    }
    const float driveGain = 1.0f + busDrive * busDrive * 12.0f;
    const float driveComp = 1.0f / std::pow (driveGain, 0.6f);

    auto doTrigger = [&] (const Trigger& tr)
    {
        if (! soundOn)
            return;
        const auto& ts = blockTracks[(size_t) tr.track];
        if (ts.sound == closedHat) // le charley fermé coupe le charley ouvert
            for (int o = 0; o < numTracks; ++o)
                if (o != tr.track && blockTracks[(size_t) o].sound == openHat)
                    for (auto& v : voices[(size_t) o])
                        v.fadeOut();
        auto& slot = nextSlot[(size_t) tr.track];
        auto& pair = voices[(size_t) tr.track];
        pair[(size_t) (1 - slot)].fadeOut();
        VoiceSettings vs { ts.sound, ts.tune, ts.decay, ts.drive };
        pair[(size_t) slot].trigger (vs, std::pow (juce::jlimit (0.0f, 1.0f, tr.velocity), 1.3f), seedCounter++ * 2654435761u);
        slot = 1 - slot;
    };

    size_t ti = 0;
    juce::dsp::AudioBlock<float> whole (buffer);
    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        auto block = whole.getSubBlock ((size_t) start, (size_t) len);
        auto up = oversampling->processSamplesUp (block);
        float* ul = up.getChannelPointer (0);
        float* ur = up.getChannelPointer (1);
        for (int j = 0; j < len * 2; ++j)
        {
            const int at = start + j / 2;
            while (ti < triggers.size() && triggers[ti].sample <= at)
                doTrigger (triggers[ti++]);
            float l = 0.0f, r = 0.0f;
            for (int t = 0; t < numTracks; ++t)
            {
                auto& pair = voices[(size_t) t];
                if (! pair[0].isActive() && ! pair[1].isActive())
                    continue;
                const float s = pair[0].process() + pair[1].process();
                l += s * gainL[(size_t) t];
                r += s * gainR[(size_t) t];
            }
            if (busDrive > 0.005f)
            {
                l = std::tanh (l * driveGain) * driveComp;
                r = std::tanh (r * driveGain) * driveComp;
            }
            ul[j] = l;
            ur[j] = r;
        }
        oversampling->processSamplesDown (block);
    }
    while (ti < triggers.size())
        doTrigger (triggers[ti++]);

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        float l = left[i] * g, r = right[i] * g;
        limiter.process (l, r);
        left[i] = l;
        right[i] = r;
    }
    midi.swapWith (out);
}

//==============================================================================
void EuclideAudioProcessor::loadKit (int index)
{
    if (index < 0 || index >= (int) kits().size())
        return;
    applyKit (apvts, index);
    kitIndex.store (index);
    const juce::ScopedLock sl (nameLock);
    kitName = kits()[(size_t) index].name;
}

void EuclideAudioProcessor::diceStyle (int style)
{
    const auto name = randomizeStyle (apvts, style, diceRng);
    kitIndex.store (-1);
    const juce::ScopedLock sl (nameLock);
    kitName = name;
}

void EuclideAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("kitName", getKitName(), nullptr);
    state.setProperty ("kitIndex", kitIndex.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void EuclideAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    {
        const juce::ScopedLock sl (nameLock);
        kitName = state.getProperty ("kitName", kits()[0].name).toString();
    }
    kitIndex.store ((int) state.getProperty ("kitIndex", -1));
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* EuclideAudioProcessor::createEditor() { return new ravie::ui::EditorShell<EuclideAudioProcessorEditor> (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EuclideAudioProcessor(); }

//==============================================================================
juce::File EuclideAudioProcessor::exportMidiClip (int bars)
{
    // On rejoue le motif hors temps réel dans une copie du plugin (sons coupés) et on enregistre son MIDI
    EuclideAudioProcessor copy;
    juce::MemoryBlock state;
    getStateInformation (state);
    copy.setStateInformation (state.getData(), (int) state.getSize());
    if (auto* p = copy.apvts.getParameter ("sound"))
        p->setValueNotifyingHost (0.0f);

    struct ClipHead : juce::AudioPlayHead
    {
        double ppq = 0.0;
        bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (120.0);
            info.setPpqPosition (ppq);
            info.setIsPlaying (playing);
            return info;
        }
    } head;

    constexpr double rate = 48000.0, samplesPerQuarter = rate * 60.0 / 120.0;
    constexpr int clipBlock = 480, ticks = 960;
    copy.setPlayHead (&head);
    copy.setPlayConfigDetails (0, 2, rate, clipBlock);
    copy.prepareToPlay (rate, clipBlock);

    const double totalQ = 4.0 * bars;
    juce::MidiMessageSequence seq;
    juce::AudioBuffer<float> buffer (2, clipBlock);
    juce::MidiBuffer midiBuf;
    auto run = [&] (double startSample)
    {
        head.ppq = startSample / samplesPerQuarter;
        midiBuf.clear();
        copy.processBlock (buffer, midiBuf);
        for (const auto meta : midiBuf)
        {
            auto m = meta.getMessage();
            m.setTimeStamp (juce::jmin (totalQ, (startSample + meta.samplePosition) / samplesPerQuarter) * ticks);
            seq.addEvent (m);
        }
    };
    const auto totalSamples = (juce::int64) (totalQ * samplesPerQuarter);
    for (juce::int64 pos = 0; pos < totalSamples; pos += clipBlock)
        run ((double) pos);
    head.playing = false;
    run ((double) totalSamples);
    seq.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticks);
    file.addTrack (seq);

    auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RAVIE").getChildFile ("Euclide MIDI");
    folder.createDirectory();
    auto outFile = folder.getChildFile (juce::File::createLegalFileName ("EUCLIDE " + getKitName().replaceCharacters ("()/", "  -").trim()) + ".mid");
    outFile.deleteFile();
    juce::FileOutputStream stream (outFile);
    if (! stream.openedOk() || ! file.writeTo (stream))
        return {};
    return outFile;
}
