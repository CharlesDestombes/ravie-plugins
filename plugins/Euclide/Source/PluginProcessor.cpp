#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

#include <ravie/ui/Controls.h>
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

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
    // Tempo de l'horloge interne quand l'hôte n'en donne pas (Standalone) ; dans Ableton, c'est le tempo d'Ableton
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "Tempo", NormalisableRange<float> { 60.0f, 300.0f, 1.0f }, 150.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                                           return String (roundToInt (v)) + " BPM"; })));

    // Fills automatiques et sorties séparées
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "fill", 1 }, "Fill Every", StringArray { "OFF", "4 BARS", "8 BARS", "16 BARS" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "filllen", 1 }, "Fill Length", StringArray { "1 BEAT", "2 BEATS", "1 BAR" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "multiout", 1 }, "Separate Outputs", false));

    // Groupes de coupure : un coup sur une piste coupe les autres pistes du même groupe (ex. charley ouvert / fermé en samples)
    for (int t = 0; t < numTracks; ++t)
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { trackParam (t, "choke"), 1 }, "T" + String (t + 1) + " Choke Group",
                                                            StringArray { "OFF", "A", "B", "C" }, 0));
    return layout;
}

juce::AudioProcessor::BusesProperties EuclideAudioProcessor::makeBuses()
{
    auto buses = BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    for (int t = 0; t < numTracks; ++t) // une sortie stéréo par piste (MULTI OUT), désactivée tant qu'Ableton ne la demande pas
        buses = buses.withOutput ("Track " + juce::String (t + 1), juce::AudioChannelSet::stereo(), false);
    return buses;
}

EuclideAudioProcessor::EuclideAudioProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    kitName = kits()[0].name;
    static constexpr const char* fields[numTrackFields] = { "on", "sound", "steps", "hits", "rot", "acc", "rate", "note",
                                                             "chance", "tune", "decay", "drive", "level", "pan", "choke" };
    for (int t = 0; t < numTracks; ++t)
        for (int f = 0; f < numTrackFields; ++f)
            trackRaw[(size_t) t][(size_t) f] = apvts.getRawParameterValue (trackParam (t, fields[f]));
    pendingHits.reserve (64);
    pendingOffs.reserve (64);
    triggers.reserve (256);
    resetSequencer();
}

bool EuclideAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo() || layouts.inputBuses.size() > 0)
        return false;
    for (int b = 1; b < layouts.outputBuses.size(); ++b)
    {
        const auto set = layouts.getChannelSet (false, b);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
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
    for (auto& pair : sampleVoices)
        for (auto& v : pair)
            v.prepare ((float) (sr * 2.0));
    limiter.prepare (sr, 0.97f, 80.0f);
    for (int t = 0; t < numTracks; ++t)
    {
        auxOversampling[(size_t) t] = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        auxOversampling[(size_t) t]->initProcessing ((size_t) maxBlock);
        auxLimiters[(size_t) t].prepare (sr, 0.97f, 80.0f);
    }
    outGain.reset (sr, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    pendingHits.clear();
    pendingOffs.clear();
    midiOut.ensureSize (4096);
    lastQ = -1.0;
    resetSequencer();
}

void EuclideAudioProcessor::resetSequencer() noexcept
{
    lastStep.fill (std::numeric_limits<long long>::min());
}

EuclideAudioProcessor::TrackState EuclideAudioProcessor::readTrack (int t) const noexcept
{
    const auto& raw = trackRaw[(size_t) t];
    auto get = [&raw] (int f) { return raw[(size_t) f]->load (std::memory_order_relaxed); };
    TrackState s;
    s.on = get (0) > 0.5f;
    s.sound = juce::jlimit (0, numSounds - 1, (int) get (1));
    s.steps = juce::jlimit (1, maxSteps, (int) get (2));
    s.hits = juce::jlimit (0, s.steps, (int) get (3));
    s.rot = (int) get (4) % s.steps;
    s.acc = juce::jlimit (0, s.hits, (int) get (5));
    s.rate = (int) get (6);
    s.note = (int) get (7);
    s.chance = get (8);
    s.tune = get (9);
    s.decay = get (10);
    s.drive = get (11);
    s.levelDb = get (12);
    s.pan = get (13);
    s.choke = (int) get (14);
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
    auto get = [this] (const char* id) { return params (id); };
    const auto host = ravie::ui::HostPosition::read (getPlayHead());
    const double swing = get ("swing");
    const float human = get ("human"), busDrive = get ("drive");
    const bool soundOn = get ("sound") > 0.5f;
    outGain.setTargetValue (juce::Decibels::decibelsToGain (get ("output")));
    for (int t = 0; t < numTracks; ++t)
        blockTracks[(size_t) t] = readTrack (t);

    triggers.clear();
    auto& out = midiOut;
    out.clear();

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

    bool hasTempo = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            hasTempo = pos->getBpm().hasValue();
    const double bpm = hasTempo ? host.bpm : (double) juce::jlimit (60.0f, 300.0f, get ("tempo"));
    hostHasTempo.store (hasTempo);
    displayBpm.store ((float) bpm);

    auto stopHeads = [this]
    {
        resetSequencer();
        lastQ = -1.0;
        for (auto& p : playStep)
            p.store (-1);
    };
    if (host.playing && ! wasPlaying)
        freeRun = false; // Ableton reprend la main
    if (! host.playing && wasPlaying)
    {
        flushOffs (0);
        stopHeads();
        hostMuted = false;
        internalQ = 0.0;
    }
    wasPlaying = host.playing;

    // Bouton central : Play / Pause
    if (playToggleRequest.exchange (false))
    {
        if (host.playing)
            hostMuted = ! hostMuted;
        else
            freeRun = ! freeRun;
    }
    if (rewindRequest.exchange (false) && ! host.playing)
    {
        flushOffs (0);
        stopHeads();
        internalQ = 0.0;
    }
    const bool running = host.playing ? ! hostMuted : freeRun;
    if (wasRunning && ! running)
        flushOffs (0); // pause : on relâche les notes MIDI tenues
    wasRunning = running;

    int state = stopped;
    if (host.playing)
        state = hostMuted ? hostPaused : hostPlaying;
    else if (freeRun)
        state = internalPlaying;
    else if (internalQ > 0.0)
        state = internalPaused;
    transportState.store (state);
    transportPlaying.store (state != stopped);

    static constexpr int fillBars[] = { 0, 4, 8, 16 };
    static constexpr double fillBeats[] = { 1.0, 2.0, 4.0 };
    const int fillEvery = fillBars[juce::jlimit (0, 3, (int) get ("fill"))];
    const double fillLen = fillBeats[juce::jlimit (0, 2, (int) get ("filllen"))];
    bool anyFill = false;

    if (running)
    {
        // Horloge : celle d'Ableton en lecture, sinon l'horloge interne (lancée par le bouton central)
        const double qps = bpm / 60.0 / sampleRate;
        const double humanMaxQ = 12.0 * bpm / 60000.0; // 12 ms maximum de retard
        const double baseQ = host.playing ? host.ppq : internalQ;
        if (! host.playing)
            internalQ += n * qps;
        for (int i = 0; i < n; ++i)
        {
            const double q = baseQ + i * qps;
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
                // FILL : à la fin de chaque phrase (4/8/16 mesures), les pistes autres que les kicks
                // jouent deux fois plus de coups, avec une vélocité qui monte jusqu'au temps suivant.
                bool inFill = false;
                double fillProgress = 0.0;
                if (fillEvery > 0)
                {
                    const double bar = std::floor (q / 4.0), inBar = q - bar * 4.0;
                    const long long barIndex = (long long) bar;
                    if (((barIndex % fillEvery) + fillEvery) % fillEvery == fillEvery - 1 && inBar >= 4.0 - fillLen)
                    {
                        fillProgress = (inBar - (4.0 - fillLen)) / fillLen;
                        inFill = ts.sound > deepKick;
                        anyFill = true;
                    }
                }
                const bool hit = inFill ? euclidHit (ts.steps, juce::jmin (ts.steps, juce::jmax (ts.hits * 2, ts.hits + 2)), ts.rot, pos)
                                        : stepHit (t, ts, pos);
                static constexpr float stepChanceFactor[] = { 1.0f, 0.75f, 0.5f, 0.25f };
                const float chance = inFill ? ts.chance : ts.chance * stepChanceFactor[getStepChance (t, pos)];
                if (! ts.on || ! hit || rng.next01() >= chance)
                    continue;

                static constexpr int stepVelocities[] = { 0, 60, 92, 127 };
                const int stepVelocity = getStepVelocity (t, pos);
                int velocity = stepVelocity > 0 ? stepVelocities[stepVelocity] : (isAccent (ts.steps, ts.hits, ts.rot, ts.acc, pos) ? 127 : 92);
                if (inFill)
                    velocity = 78 + juce::roundToInt (49.0 * fillProgress);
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

    fillActive.store (anyFill);

    // --- Rendu audio (suréchantillonné ×2) -----------------------------------------
    // tri par insertion (stable, sans mémoire temporaire : std::stable_sort alloue)
    for (size_t a = 1; a < triggers.size(); ++a)
        for (size_t b = a; b > 0 && triggers[b].sample < triggers[b - 1].sample; --b)
            std::swap (triggers[b], triggers[b - 1]);
    for (int t = 0; t < numTracks; ++t)
    {
        const auto& ts = blockTracks[(size_t) t];
        const float g = ts.levelDb <= -39.9f ? 0.0f : juce::Decibels::decibelsToGain (ts.levelDb);
        const float angle = (ts.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        gainL[(size_t) t] = g * std::cos (angle) * 1.4142f;
        gainR[(size_t) t] = g * std::sin (angle) * 1.4142f;
    }
    this->busDrive = busDrive;
    this->soundOn = soundOn;
    driveGain = 1.0f + busDrive * busDrive * 12.0f;
    driveComp = 1.0f / std::pow (driveGain, 0.6f);

    // Samples de la piste pour ce bloc (jamais bloquant : si l'interface en charge un, on garde l'ancien)
    {
        const juce::SpinLock::ScopedTryLockType sl (sampleLock);
        if (sl.isLocked())
            for (int t = 0; t < numTracks; ++t)
                blockSamples[(size_t) t] = samples[(size_t) t].current;
    }

    // Sorties séparées : une piste dont la sortie est active dans Ableton y part, sinon elle reste sur la sortie principale
    const bool multi = get ("multiout") > 0.5f;
    for (int t = 0; t < numTracks; ++t)
    {
        trackDest[(size_t) t] = 0;
        if (multi && t + 1 < getBusCount (false))
            if (auto* bus = getBus (false, t + 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() >= 2)
                trackDest[(size_t) t] = t + 1;
    }

    renderTracks (0, buffer.getWritePointer (0), buffer.getWritePointer (1), n, *oversampling, true, 0);
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    const float gainNow = juce::Decibels::decibelsToGain (get ("output"));
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        float l = left[i] * g, r = right[i] * g;
        limiter.process (l, r);
        left[i] = l;
        right[i] = r;
    }
    for (int t = 0; t < numTracks; ++t)
        if (trackDest[(size_t) t] > 0)
        {
            auto aux = getBusBuffer (buffer, false, t + 1);
            float* al = aux.getWritePointer (0);
            float* ar = aux.getWritePointer (1);
            renderTracks (t + 1, al, ar, n, *auxOversampling[(size_t) t], false, 0);
            for (int i = 0; i < n; ++i)
            {
                float l = al[i] * gainNow, r = ar[i] * gainNow;
                auxLimiters[(size_t) t].process (l, r);
                al[i] = l;
                ar[i] = r;
            }
        }
    midi.swapWith (out);
}

void EuclideAudioProcessor::renderTracks (int dest, float* outL, float* outR, int n, juce::dsp::Oversampling<float>& os,
                                          bool applyBusDrive, int)
{
    auto doTrigger = [&] (const Trigger& tr)
    {
        if (! soundOn)
            return;
        const auto& ts = blockTracks[(size_t) tr.track];
        const float vel = std::pow (juce::jlimit (0.0f, 1.0f, tr.velocity), 1.3f);
        for (int o = 0; o < numTracks; ++o)
            if (o != tr.track
                && ((ts.sound == closedHat && blockTracks[(size_t) o].sound == openHat) // le charley fermé coupe le charley ouvert
                    || (ts.choke > 0 && blockTracks[(size_t) o].choke == ts.choke)))     // même groupe de coupure
                {
                    for (auto& v : voices[(size_t) o])
                        v.fadeOut();
                    for (auto& v : sampleVoices[(size_t) o])
                        v.fadeOut();
                }
        auto& slot = nextSlot[(size_t) tr.track];
        auto& pair = voices[(size_t) tr.track];
        auto& spair = sampleVoices[(size_t) tr.track];
        pair[(size_t) (1 - slot)].fadeOut();
        spair[(size_t) (1 - slot)].fadeOut();
        if (auto* smp = blockSamples[(size_t) tr.track].get())
            spair[(size_t) slot].trigger (smp, ts.tune, ts.decay, ts.drive, vel);
        else
        {
            VoiceSettings vs { ts.sound, ts.tune, ts.decay, ts.drive };
            pair[(size_t) slot].trigger (vs, vel, seedCounter++ * 2654435761u);
        }
        slot = 1 - slot;
    };

    const bool useDrive = applyBusDrive && busDrive > 0.005f;
    size_t ti = 0;
    auto nextTrigger = [&] (int at) -> const Trigger*
    {
        while (ti < triggers.size() && trackDest[(size_t) triggers[ti].track] != dest)
            ++ti;
        return (ti < triggers.size() && triggers[ti].sample <= at) ? &triggers[ti] : nullptr;
    };

    float* chans[] = { outL, outR };
    juce::dsp::AudioBlock<float> whole (chans, 2, (size_t) n);
    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        auto block = whole.getSubBlock ((size_t) start, (size_t) len);
        auto up = os.processSamplesUp (block);
        float* ul = up.getChannelPointer (0);
        float* ur = up.getChannelPointer (1);
        for (int j = 0; j < len * 2; ++j)
        {
            const int at = start + j / 2;
            while (auto* tr = nextTrigger (at))
            {
                doTrigger (*tr);
                ++ti;
            }
            float l = 0.0f, r = 0.0f;
            for (int t = 0; t < numTracks; ++t)
            {
                if (trackDest[(size_t) t] != dest)
                    continue;
                auto& pair = voices[(size_t) t];
                auto& spair = sampleVoices[(size_t) t];
                if (pair[0].isActive() || pair[1].isActive())
                {
                    const float s = pair[0].process() + pair[1].process();
                    l += s * gainL[(size_t) t];
                    r += s * gainR[(size_t) t];
                }
                for (auto& sv : spair)
                    if (sv.isActive())
                    {
                        float sl, sr;
                        sv.process (sl, sr);
                        l += sl * gainL[(size_t) t];
                        r += sr * gainR[(size_t) t];
                    }
            }
            if (useDrive)
            {
                l = std::tanh (l * driveGain) * driveComp;
                r = std::tanh (r * driveGain) * driveComp;
            }
            ul[j] = l;
            ur[j] = r;
        }
        os.processSamplesDown (block);
    }
    while (auto* tr = nextTrigger (std::numeric_limits<int>::max()))
    {
        doTrigger (*tr);
        ++ti;
    }
}

//==============================================================================
bool EuclideAudioProcessor::loadSampleFile (int track, const juce::File& file)
{
    juce::MemoryBlock mb;
    if (file.getSize() > 8 * 1024 * 1024 || ! file.loadFileAsData (mb))
        return false;
    return loadSampleData (track, mb, file.getFileNameWithoutExtension());
}

bool EuclideAudioProcessor::loadSampleData (int track, const juce::MemoryBlock& fileData, const juce::String& name)
{
    if (track < 0 || track >= numTracks)
        return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (fileData, false)));
    if (reader == nullptr || reader->lengthInSamples <= 1)
        return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 2.0)); // 2 s max (one-shots de batterie)
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), len);
    reader->read (&buf, 0, len, 0, true, true);
    euclide::SampleData::Ptr d = new euclide::SampleData();
    d->rate = reader->sampleRate;
    d->left.assign ((size_t) len + 1, 0.0f);
    d->right.assign ((size_t) len + 1, 0.0f);
    for (int i = 0; i < len; ++i)
    {
        d->left[(size_t) i] = buf.getSample (0, i);
        d->right[(size_t) i] = buf.getSample (juce::jmin (1, buf.getNumChannels() - 1), i);
    }
    float peak = 0.0f; // normalisé à -1 dBFS : LEVEL garde le même sens que pour les sons de synthèse
    for (int i = 0; i < len; ++i)
        peak = juce::jmax (peak, std::abs (d->left[(size_t) i]), std::abs (d->right[(size_t) i]));
    if (peak > 1.0e-5f)
        for (int i = 0; i < len; ++i)
        {
            d->left[(size_t) i] *= 0.89f / peak;
            d->right[(size_t) i] *= 0.89f / peak;
        }

    // Les anciens samples restent en vie tant qu'une voix les joue (jamais libérés sur le thread audio)
    for (int i = retiredSamples.size(); --i >= 0;)
        if (retiredSamples.getObjectPointerUnchecked (i)->getReferenceCount() == 1)
            retiredSamples.remove (i);
    {
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        if (samples[(size_t) track].current != nullptr)
            retiredSamples.add (samples[(size_t) track].current);
        samples[(size_t) track].current = d;
    }
    const juce::ScopedLock sl (sampleInfoLock);
    samples[(size_t) track].fileData = fileData;
    samples[(size_t) track].base64 = fileData.toBase64Encoding(); // calculé une fois : l'état est relu souvent (undo, A/B)
    samples[(size_t) track].name = name;
    return true;
}

void EuclideAudioProcessor::clearSample (int track)
{
    if (track < 0 || track >= numTracks)
        return;
    {
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        if (samples[(size_t) track].current != nullptr)
            retiredSamples.add (samples[(size_t) track].current);
        samples[(size_t) track].current = nullptr;
    }
    const juce::ScopedLock sl (sampleInfoLock);
    samples[(size_t) track].fileData.reset();
    samples[(size_t) track].base64.clear();
    samples[(size_t) track].name.clear();
}

juce::String EuclideAudioProcessor::getSampleName (int track) const
{
    const juce::ScopedLock sl (sampleInfoLock);
    return samples[(size_t) track].name;
}

bool EuclideAudioProcessor::hasSample (int track) const
{
    const juce::ScopedLock sl (sampleInfoLock);
    return samples[(size_t) track].fileData.getSize() > 0;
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
    juce::String flipText;
    for (int t = 0; t < numTracks; ++t)
        flipText << (t > 0 ? "," : "") << juce::String ((juce::int64) flips[(size_t) t].load());
    state.setProperty ("flips", flipText, nullptr);
    juce::String velText, chanceText;
    for (int t = 0; t < numTracks; ++t)
    {
        velText << (t > 0 ? "," : "") << juce::String::toHexString ((juce::int64) stepVel[(size_t) t].load());
        chanceText << (t > 0 ? "," : "") << juce::String::toHexString ((juce::int64) stepChance[(size_t) t].load());
    }
    state.setProperty ("stepvel", velText, nullptr);
    state.setProperty ("stepchance", chanceText, nullptr);
    {
        const juce::ScopedLock sl (sampleInfoLock);
        for (int t = 0; t < numTracks; ++t)
            if (samples[(size_t) t].fileData.getSize() > 0)
            {
                state.setProperty ("smp" + juce::String (t + 1), samples[(size_t) t].base64, nullptr);
                state.setProperty ("smpname" + juce::String (t + 1), samples[(size_t) t].name, nullptr);
            }
    }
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
    const auto flipText = juce::StringArray::fromTokens (state.getProperty ("flips").toString(), ",", "");
    for (int t = 0; t < numTracks; ++t)
        flips[(size_t) t].store (t < flipText.size() ? (uint32_t) flipText[t].getLargeIntValue() : 0u);
    const auto velText = juce::StringArray::fromTokens (state.getProperty ("stepvel").toString(), ",", "");
    const auto chanceText = juce::StringArray::fromTokens (state.getProperty ("stepchance").toString(), ",", "");
    for (int t = 0; t < numTracks; ++t)
    {
        stepVel[(size_t) t].store (t < velText.size() ? (uint64_t) velText[t].getHexValue64() : 0u);
        stepChance[(size_t) t].store (t < chanceText.size() ? (uint64_t) chanceText[t].getHexValue64() : 0u);
    }
    for (int t = 0; t < numTracks; ++t)
    {
        const auto key = "smp" + juce::String (t + 1);
        const auto b64 = state.getProperty (key).toString();
        juce::MemoryBlock mb;
        if (b64.isNotEmpty())
        {
            bool same = false;
            {
                const juce::ScopedLock sl (sampleInfoLock);
                same = b64 == samples[(size_t) t].base64;
            }
            if (! same && mb.fromBase64Encoding (b64)) // undo / A-B : on ne redécode pas le même fichier
                loadSampleData (t, mb, state.getProperty ("smpname" + juce::String (t + 1)).toString());
        }
        else if (hasSample (t))
            clearSample (t);
        state.removeProperty (key, nullptr);
        state.removeProperty ("smpname" + juce::String (t + 1), nullptr);
    }
    state.removeProperty ("flips", nullptr);
    state.removeProperty ("stepvel", nullptr);
    state.removeProperty ("stepchance", nullptr);
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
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
