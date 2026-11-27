#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <ravie/ui/EditorShell.h>
#include <ravie/ui/FactoryPresets.h>

namespace
{
const double ticksPerQuarter[] = { 1.0, 2.0, 4.0, 8.0 };            // 1/4, 1/8, 1/16, 1/32
const double delayBeats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };       // 1/16 ... 1/2

/** Transparent jusqu'à ±1,5, puis tend doucement vers ±2. */
inline float boundCapture (float x) noexcept
{
    const float a = std::abs (x);
    return a <= 1.5f ? x : std::copysign (1.5f + 0.5f * std::tanh ((a - 1.5f) * 2.0f), x);
}
} // namespace

const char* const RiftAudioProcessor::morphIds[numMorphParams] = { "size", "density", "spray", "pitch", "spread", "reverse",
                                                                    "width", "shape", "stutter", "chaos", "dfb", "dmix",
                                                                    "rsize", "rmix", "tone", "feedback", "cloud", "mix" };

const juce::StringArray RiftAudioProcessor::rateChoices { "1/4", "1/8", "1/16", "1/32" };
const juce::StringArray RiftAudioProcessor::delayChoices { "1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
const juce::StringArray RiftAudioProcessor::scaleChoices { "FREE", "MAJOR", "MINOR", "PENTA MAJ", "PENTA MIN", "OCT + 5TH" };

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout RiftAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto floatParam = [&] (const char* id, const char* name, NormalisableRange<float> range, float def,
                           std::function<String (float)> toText)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([toText] (float v, int) { return toText (v); })));
    };
    auto percent = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };

    // --- GRAIN ---
    NormalisableRange<float> sizeRange { 10.0f, 1000.0f };
    sizeRange.setSkewForCentre (120.0f);
    floatParam ("size", "Grain Size", sizeRange, 140.0f, [] (float v) { return String (roundToInt (v)) + " ms"; });
    NormalisableRange<float> densityRange { 1.0f, 60.0f };
    densityRange.setSkewForCentre (10.0f);
    floatParam ("density", "Density", densityRange, 14.0f, [] (float v) { return String (v, 1) + " /s"; });
    floatParam ("spray", "Spray", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("pitch", "Pitch", { -24.0f, 24.0f, 1.0f }, 0.0f,
                [] (float v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; });
    floatParam ("spread", "Pitch Spread", { 0.0f, 1.0f }, 0.25f, percent);
    floatParam ("reverse", "Reverse", { 0.0f, 1.0f }, 0.35f, percent);
    floatParam ("width", "Width", { 0.0f, 1.0f }, 0.75f, percent);
    floatParam ("shape", "Shape", { 0.0f, 1.0f }, 0.25f, [] (float v) {
        return v < 0.15f ? String ("SOFT") : (v > 0.85f ? String ("HARD") : String (roundToInt (v * 100.0f)) + " %");
    });

    // --- GLITCH ---
    floatParam ("stutter", "Stutter", { 0.0f, 1.0f }, 0.2f, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 }, "Rate", rateChoices, 2));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Grain Sync", false));
    floatParam ("chaos", "Chaos", { 0.0f, 1.0f }, 0.3f, percent);

    // --- SPACE ---
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "dtime", 1 }, "Delay Time", delayChoices, 2));
    floatParam ("dfb", "Delay Feedback", { 0.0f, 0.95f }, 0.45f, percent);
    floatParam ("dmix", "Delay Level", { 0.0f, 1.0f }, 0.35f, percent);
    floatParam ("rsize", "Reverb Size", { 0.0f, 1.0f }, 0.75f, percent);
    floatParam ("rmix", "Reverb Level", { 0.0f, 1.0f }, 0.4f, percent);
    floatParam ("tone", "Tone", { -1.0f, 1.0f }, 0.0f, [] (float v) {
        return std::abs (v) < 0.03f ? String ("FLAT") : (v < 0 ? "DARK " : "BRIGHT ") + String (roundToInt (std::abs (v) * 100.0f));
    });
    floatParam ("feedback", "Cloud Feedback", { 0.0f, 0.9f }, 0.2f, percent);

    // --- MASTER ---
    floatParam ("cloud", "Cloud", { 0.0f, 1.0f }, 0.85f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    floatParam ("mix", "Mix", { 0.0f, 1.0f }, 0.5f, percent);
    floatParam ("output", "Output", { -24.0f, 12.0f }, 0.0f, [] (float v) { return String (v, 1) + " dB"; });

    // Jeu au clavier, gamme, freeze calé, pad X/Y, ducking
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "keys", 1 }, "Keys Mode", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scaleChoices, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "fsync", 1 }, "Freeze Sync", StringArray { "FREE", "BEAT", "BAR" }, 0));
    floatParam ("macrox", "Pad X", { 0.0f, 1.0f }, 0.5f, [] (float v) { return v < 0.48f ? "FIN " + String (roundToInt ((0.5f - v) * 200.0f)) + " %" : (v > 0.52f ? "LARGE " + String (roundToInt ((v - 0.5f) * 200.0f)) + " %" : String ("CENTRE")); });
    floatParam ("macroy", "Pad Y", { 0.0f, 1.0f }, 0.5f, [] (float v) { return v < 0.48f ? "CALME " + String (roundToInt ((0.5f - v) * 200.0f)) + " %" : (v > 0.52f ? "CHAOS " + String (roundToInt ((v - 0.5f) * 200.0f)) + " %" : String ("CENTRE")); });
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "morphon", 1 }, "Morph On", false));
    floatParam ("morph", "Morph", { 0.0f, 1.0f }, 0.0f, [] (float v) { return "A " + String (roundToInt ((1.0f - v) * 100.0f)) + " / B " + String (roundToInt (v * 100.0f)); });
    floatParam ("duck", "Duck", { 0.0f, 1.0f }, 0.0f, [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100.0f)) + " %"; });

    return layout;
}

//==============================================================================
RiftAudioProcessor::RiftAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pSize = get ("size");         pDensity = get ("density");   pSpray = get ("spray");
    pPitch = get ("pitch");       pSpread = get ("spread");     pReverse = get ("reverse");
    pWidth = get ("width");       pShape = get ("shape");       pStutter = get ("stutter");
    pRate = get ("rate");         pSync = get ("sync");         pChaos = get ("chaos");
    pDelayTime = get ("dtime");   pDelayFb = get ("dfb");       pDelayMix = get ("dmix");
    pReverbSize = get ("rsize");  pReverbMix = get ("rmix");    pTone = get ("tone");
    pFeedback = get ("feedback"); pCloud = get ("cloud");       pFreeze = get ("freeze");
    pMix = get ("mix");           pOutput = get ("output");
    pKeys = get ("keys");         pScale = get ("scale");
    pFreezeSync = get ("fsync");  pMacroX = get ("macrox");
    pMacroY = get ("macroy");     pDuck = get ("duck");

    pMorph = get ("morph");       pMorphOn = get ("morphon");
    for (int i = 0; i < numMorphParams; ++i)
        morphPtrs[(size_t) i] = get (morphIds[i]);

    for (auto& p : peaks)
        p.store (0.0f);
}

void RiftAudioProcessor::storeSnapshot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    for (int i = 0; i < numMorphParams; ++i)
        snapshots[(size_t) slot][(size_t) i].store (morphPtrs[(size_t) i]->load());
    snapValid[(size_t) slot].store (true);
}

float RiftAudioProcessor::eff (const std::atomic<float>* p) const noexcept
{
    if (morphing)
        for (int i = 0; i < numMorphParams; ++i)
            if (morphPtrs[(size_t) i] == p)
            {
                const float a = snapshots[0][(size_t) i].load (std::memory_order_relaxed);
                const float b = snapshots[1][(size_t) i].load (std::memory_order_relaxed);
                return a + (b - a) * morphPos;
            }
    return p->load();
}

bool RiftAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void RiftAudioProcessor::prepareToPlay (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    capture.prepare (sampleRate);
    grains.prepare (sampleRate);
    delay.prepare (sampleRate, 4.0);
    delay.setDamping (5500.0f);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    wetLimiter.prepare (sampleRate, 0.89f, 200.0f);
    for (auto& d : drift)
        d.prepare (sampleRate);

    for (auto* s : { &mixSmooth, &outputSmooth, &cloudSmooth, &delayMixSmooth, &reverbMixSmooth, &feedbackSmooth })
        s->reset (sampleRate, 0.05);
    mixSmooth.setCurrentAndTargetValue (pMix->load());
    outputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    cloudSmooth.setCurrentAndTargetValue (pCloud->load());
    delayMixSmooth.setCurrentAndTargetValue (pDelayMix->load());
    reverbMixSmooth.setCurrentAndTargetValue (pReverbMix->load());
    feedbackSmooth.setCurrentAndTargetValue (pFeedback->load());

    grainCountdown = 0.0f;
    grainNorm = 1.0f;
    duckEnv = 0.0f;
    numHeld = 0;
    frozen = pFreeze->load() > 0.5f;
    lastFreezeGrid = -1.0e9;
    lastTick = LLONG_MIN;
    fbL = fbR = stutterGain = 0.0f;
    toneLpL = toneLpR = toneHpL = toneHpR = 0.0f;
    peakBin = 0;
    peakAccum = 0.0f;
    visBufferSize.store (capture.getSize());
    setLatencySamples (0);
}

void RiftAudioProcessor::updatePeaks (float l, float r) noexcept
{
    const int bin = (int) ((long long) capture.getWritePos() * numPeakBins / capture.getSize());
    if (bin != peakBin)
    {
        peaks[(size_t) peakBin].store (peakAccum, std::memory_order_relaxed);
        peakBin = bin;
        peakAccum = 0.0f;
    }
    peakAccum = juce::jmax (peakAccum, std::abs (l), std::abs (r));
}

//==============================================================================
void RiftAudioProcessor::handleMidi (const juce::MidiMessage& m) noexcept
{
    if (m.isNoteOn())
    {
        // pile des notes tenues (8 max) : chaque grain pioche l'une d'elles -> accords
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i] == m.getNoteNumber())
                return;
        if (numHeld < (int) held.size())
            held[(size_t) numHeld++] = m.getNoteNumber();
    }
    else if (m.isNoteOff())
    {
        int w = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i] != m.getNoteNumber())
                held[(size_t) w++] = held[(size_t) i];
        numHeld = w;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        numHeld = 0;
    else if (m.isSustainPedalOn())
        pedalFreeze = true;
    else if (m.isSustainPedalOff())
        pedalFreeze = false;
}

void RiftAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    auto midiIt = midi.cbegin();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, getTotalNumOutputChannels());
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numSamples == 0 || numChannels == 0)
        return;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numChannels > 1 ? 1 : 0);

    // MORPH : les réglages de son glissent du snapshot A au snapshot B (les deux doivent être mémorisés)
    morphing = pMorphOn->load() > 0.5f && snapValid[0].load() && snapValid[1].load();
    morphPos = juce::jlimit (0.0f, 1.0f, pMorph->load());

    // --- Paramètres du bloc ---
    rift::GrainSettings base;
    base.sizeMs = eff (pSize);
    base.density = eff (pDensity);
    base.spray = eff (pSpray);
    base.pitch = std::round (eff (pPitch));
    base.spread = eff (pSpread);
    base.reverse = eff (pReverse);
    base.width = eff (pWidth);
    base.shape = eff (pShape);
    base.scale = juce::jlimit (0, 5, (int) pScale->load());

    // Pad X/Y : X = grains fins et serrés <-> larges et espacés, Y = calme <-> chaos
    const float mx = (pMacroX->load() - 0.5f) * 2.0f, my = (pMacroY->load() - 0.5f) * 2.0f;
    base.sizeMs = juce::jlimit (10.0f, 2000.0f, base.sizeMs * std::exp2 (mx * 1.6f));
    base.density = juce::jlimit (0.5f, 120.0f, base.density * std::exp2 (-mx * 1.4f));
    base.spray = juce::jlimit (0.0f, 1.0f, base.spray + my * (my > 0.0f ? 0.45f : 0.3f));
    base.spread = juce::jlimit (0.0f, 1.0f, base.spread + my * 0.4f);
    base.reverse = juce::jlimit (0.0f, 1.0f, base.reverse + juce::jmax (0.0f, my) * 0.3f);

    const float chaos = juce::jlimit (0.0f, 1.0f, eff (pChaos) + my * 0.5f);
    const bool keysMode = pKeys->load() > 0.5f;
    const float duck = pDuck->load();
    const float duckAttack = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    const float duckRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sampleRate));
    const float stutterChance = eff (pStutter);
    const bool sync = pSync->load() > 0.5f;
    // FREEZE (bouton ou pédale de sustain) ; en BEAT / BAR il ne bascule que sur le prochain temps / la prochaine mesure
    const bool freezeRequest = pFreeze->load() > 0.5f || pedalFreeze;
    const int freezeSync = juce::jlimit (0, 2, (int) pFreezeSync->load());
    for (auto& d : drift)
        d.setRate (0.12f + chaos * 2.5f);

    mixSmooth.setTargetValue (eff (pMix));
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    cloudSmooth.setTargetValue (eff (pCloud));
    delayMixSmooth.setTargetValue (eff (pDelayMix));
    reverbMixSmooth.setTargetValue (eff (pReverbMix));
    feedbackSmooth.setTargetValue (eff (pFeedback));

    // Position de l'hôte
    bool playing = false;
    double bpm = 120.0, ppq = 0.0;
    if (auto* hostPlayHead = getPlayHead())
    {
        if (auto pos = hostPlayHead->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    }
    bpm = juce::jlimit (20.0, 400.0, bpm);
    {
        bool switchNow = freezeSync == 0 || ! playing;
        if (! switchNow && freezeRequest != frozen)
        {
            const double grid = freezeSync == 1 ? 1.0 : 4.0;
            const double next = std::floor (ppq / grid + 1.0e-9) * grid;
            switchNow = next > lastFreezeGrid + 1.0e-6 && lastFreezeGrid > -1.0e8;
        }
        if (playing)
            lastFreezeGrid = std::floor (ppq / (freezeSync == 1 ? 1.0 : 4.0) + 1.0e-9) * (freezeSync == 1 ? 1.0 : 4.0);
        else
            lastFreezeGrid = -1.0e9;
        if (switchNow)
            frozen = freezeRequest;
    }
    const bool freeze = frozen;
    visFrozen.store (freeze, std::memory_order_relaxed);

    const double tpq = ticksPerQuarter[juce::jlimit (0, 3, (int) pRate->load())];
    const double quartersPerSample = bpm / 60.0 / sampleRate;
    const int divisionSamples = (int) (sampleRate * 60.0 / bpm / tpq);

    // Delay et reverb
    delay.setDelaySamples ((float) (delayBeats[juce::jlimit (0, 5, (int) pDelayTime->load())] * 60.0 / bpm * sampleRate));
    delay.setFeedback (eff (pDelayFb));

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.55f + 0.44f * eff (pReverbSize);
    rp.damping = 0.45f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    rp.freezeMode = freeze ? 1.0f : 0.0f;
    reverb.setParameters (rp);

    // Tonalité : sombre (passe-bas) ↔ brillant (passe-haut)
    const float tone = eff (pTone);
    const float lpHz = tone < 0.0f ? 18000.0f * std::exp2 (tone * 5.0f) : 20000.0f;
    const float hpHz = tone > 0.0f ? 20.0f * std::exp2 (tone * 5.5f) : 15.0f;
    const float lpA = 1.0f - std::exp (-6.2831853f * juce::jmin (lpHz, (float) sampleRate * 0.45f) / (float) sampleRate);
    const float hpA = 1.0f - std::exp (-6.2831853f * hpHz / (float) sampleRate);

    const float stutterFadeCoef = 1.0f - std::exp (-1.0f / (0.003f * (float) sampleRate));

    for (int i = 0; i < numSamples; ++i)
    {
        for (; midiIt != midi.cend() && (*midiIt).samplePosition <= i; ++midiIt)
            handleMidi ((*midiIt).getMessage());

        const float inL = left[i];
        const float inR = right[i];
        const float level = juce::jmax (std::abs (inL), std::abs (inR));
        duckEnv += (level - duckEnv) * (level > duckEnv ? duckAttack : duckRelease);

        // Dérives aléatoires (chaos)
        const float d0 = drift[0].next (rng) * chaos;
        const float d1 = drift[1].next (rng) * chaos;
        const float d2 = drift[2].next (rng) * chaos;
        const float d3 = drift[3].next (rng) * chaos;

        rift::GrainSettings s = base;
        s.sizeMs *= std::exp2 (d0 * 1.2f);
        s.spray = juce::jlimit (0.0f, 1.0f, s.spray + d1 * 0.35f);
        s.detuneCents = d2 * 40.0f;
        s.density *= std::exp2 (d3);

        // --- Grille de tempo : stutter + grains synchronisés ---
        bool tick = false;
        if (playing)
        {
            const auto t = (long long) std::floor ((ppq + i * quartersPerSample) * tpq);
            if (t != lastTick)
            {
                tick = lastTick != LLONG_MIN || t == 0;
                lastTick = t;
            }
        }
        else
        {
            lastTick = LLONG_MIN;
        }

        if (tick && ! stutter.isActive() && rng.chance (stutterChance))
        {
            const float r = rng.next01();
            const int repeats = r < 0.3f ? 2 : (r < 0.6f ? 4 : (r < 0.8f ? 8 : 1));
            const bool rev = rng.chance (base.reverse * 0.7f);
            float speed = 1.0f;
            if (rng.chance (0.15f + 0.35f * chaos))
                speed = rng.chance (0.5f) ? 2.0f : 0.5f;
            stutter.start (capture.getWritePos(), divisionSamples, repeats, rev, speed);
            visStutter.fetch_add (1, std::memory_order_relaxed);
        }

        // --- Stutter (insert sur le signal d'entrée) ---
        float sL = 0.0f, sR = 0.0f;
        const bool stutterOn = stutter.isActive();
        if (stutterOn)
            stutter.process (capture, sL, sR);
        stutterGain += ((stutterOn ? 1.0f : 0.0f) - stutterGain) * stutterFadeCoef;
        const float xL = inL + (sL - inL) * stutterGain;
        const float xR = inR + (sR - inR) * stutterGain;

        // --- Capture (avec réinjection du nuage) ---
        const float fbAmount = feedbackSmooth.getNextValue();
        if (! freeze)
        {
            // Bornée (saturation douce au-delà de ±1,5) : stutter + réinjection ne peuvent plus s'auto-alimenter
            const float cl = boundCapture (xL + std::tanh (fbAmount * fbL));
            const float cr = boundCapture (xR + std::tanh (fbAmount * fbR));
            capture.write (cl, cr);
            updatePeaks (cl, cr);
        }

        // --- Naissance des grains ---
        // KEYS : les grains ne naissent que pendant qu'une note est tenue, à la hauteur de cette note (C3 = hauteur d'origine)
        const bool canSpawn = ! keysMode || numHeld > 0;
        auto spawnOne = [&]
        {
            auto gs = s;
            if (keysMode && numHeld > 0)
                gs.pitch += (float) (held[(size_t) (rng.nextInt() % (unsigned) numHeld)] - 60);
            grains.spawn (gs, capture, rng);
        };
        if (sync && playing)
        {
            if (tick && canSpawn)
            {
                const int count = 1 + (int) (s.density / 15.0f);
                for (int g = 0; g < count; ++g)
                    spawnOne();
            }
        }
        else if ((grainCountdown -= 1.0f) <= 0.0f)
        {
            if (canSpawn)
                spawnOne();
            grainCountdown = (float) sampleRate / s.density * (0.5f + rng.next01());
        }

        // --- Nuage de grains ---
        // Normalisation selon le nombre de grains qui jouent réellement (lissée)
        float gL, gR;
        const int playingGrains = grains.render (capture, base.shape, gL, gR);
        const float targetNorm = 1.0f / std::sqrt ((float) juce::jmax (1, playingGrains));
        grainNorm += (targetNorm - grainNorm) * (targetNorm < grainNorm ? 0.01f : 0.0005f);
        gL *= grainNorm;
        gR *= grainNorm;

        const float cloud = cloudSmooth.getNextValue();
        float wL = xL + (gL - xL) * cloud;
        float wR = xR + (gR - xR) * cloud;

        // --- Delay ping-pong ---
        float dL, dR;
        delay.process (wL, wR, dL, dR);
        const float dm = delayMixSmooth.getNextValue();
        wL += dL * dm;
        wR += dR * dm;
        fbL = wL;
        fbR = wR;

        // --- Réverbération ---
        float rL = std::tanh (wL), rR = std::tanh (wR); // entrée de la reverb bornée
        reverb.processStereo (&rL, &rR, 1);
        const float rm = reverbMixSmooth.getNextValue();
        wL = wL * (1.0f - 0.5f * rm) + rL * rm;
        wR = wR * (1.0f - 0.5f * rm) + rR * rm;

        // --- Tonalité ---
        toneLpL += (wL - toneLpL) * lpA;
        toneLpR += (wR - toneLpR) * lpA;
        toneHpL += (toneLpL - toneHpL) * hpA;
        toneHpR += (toneLpR - toneHpR) * hpA;
        wL = toneLpL - toneHpL;
        wR = toneLpR - toneHpR;

        // Gain du nuage, puis sécurité : réinjections extrêmes → pas d'explosion de niveau
        wL *= 1.25f;
        wR *= 1.25f;
        wetLimiter.process (wL, wR);

        // --- Sortie ---
        // Mélange à puissance constante (le nuage est décorrélé du signal sec)
        const float mix = mixSmooth.getNextValue();
        const float out = outputSmooth.getNextValue();
        const float dryGain = std::cos (mix * 1.5707963f) * out;
        // DUCK : l'effet s'efface quand le son sec joue, et remonte dans les silences
        const float duckGain = 1.0f - duck * juce::jlimit (0.0f, 1.0f, duckEnv * 4.0f);
        const float wetGain = std::sin (mix * 1.5707963f) * out * duckGain;
        left[i] = xL * dryGain + wL * wetGain;
        if (numChannels > 1)
            right[i] = xR * dryGain + wR * wetGain;
    }

    for (; midiIt != midi.cend(); ++midiIt)
        handleMidi ((*midiIt).getMessage());
    midi.clear();
    grains.publish (visGrains, capture);
    visWritePos.store (capture.getWritePos(), std::memory_order_relaxed);
}

//==============================================================================
void RiftAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    for (int slot = 0; slot < 2; ++slot)
    {
        if (! snapValid[(size_t) slot].load())
            continue;
        juce::StringArray values;
        for (int i = 0; i < numMorphParams; ++i)
            values.add (juce::String (snapshots[(size_t) slot][(size_t) i].load(), 5));
        state.setProperty (slot == 0 ? "snapA" : "snapB", values.joinIntoString (" "), nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void RiftAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    for (int slot = 0; slot < 2; ++slot)
    {
        const juce::Identifier id (slot == 0 ? "snapA" : "snapB");
        const auto values = juce::StringArray::fromTokens (state.getProperty (id).toString(), " ", "");
        const bool valid = values.size() == numMorphParams;
        for (int i = 0; valid && i < numMorphParams; ++i)
            snapshots[(size_t) slot][(size_t) i].store (values[i].getFloatValue());
        snapValid[(size_t) slot].store (valid);
        state.removeProperty (id, nullptr);
    }
    apvts.replaceState (state);
    ravie::ui::syncParametersToState (apvts);
}

juce::AudioProcessorEditor* RiftAudioProcessor::createEditor()
{
    return new ravie::ui::EditorShell<RiftAudioProcessorEditor> (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RiftAudioProcessor();
}
