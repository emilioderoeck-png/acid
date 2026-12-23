#include "PluginProcessor.h"
#include "PluginEditor.h"

AcidSynthAudioProcessor::AcidSynthAudioProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", Params::createLayout())
{
    for (int i = 0; i < P_COUNT; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue (kSpecs[i].id);

#if ACID_HEARTBREAK
    drumPattern.assign (DrumPatternData{});
    for (int p = 0; p < kNumPads; ++p) drumPattern.setLength (p, 16);
#else
    pattern.assignAll (defaultPattern());
#endif
    formats.registerBasicFormats();
#if ! ACID_HEARTBREAK
    wt::prepare();                       // build the wavetable library now, not on the audio thread
#endif

    for (int i = 0; i < P_COUNT; ++i)
        if (auto* prm = apvts.getParameter (kSpecs[i].id)) prm->addListener (this);
}

void AcidSynthAudioProcessor::prepareToPlay (double sampleRate, int)
{
    for (int i = 0; i < P_COUNT; ++i) playing[(size_t) i] = raw[(size_t) i]->load();
    playSequence (readSequence());
    playingRate = sampleRate;
    cleanSwitch.prepare (sampleRate);
    quietSamples = 1 << 30;
    heldSamples = 0;
    numWaiting = 0;
#if ! ACID_HEARTBREAK
    if (isNonRealtime()) DrumLibrary::get();          // a bounce must have the sampler from its first note: wait here
#endif
#if ACID_HEARTBREAK
    engine.prepare (sampleRate, &playingSequence);
    attachUserSamples();
#else
    engine.prepare (sampleRate, &playingSequence);
    engine.setUserSample (synthSample.get());
    setLatencySamples (AcidVoice::kLatency);          // the voice's oversampling filters
#endif
}

bool AcidSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

AcidSynthAudioProcessor::SoundChange::SoundChange (AcidSynthAudioProcessor& p, bool alwaysClean) : proc (p), always (alwaysClean)
{
    proc.gate.begin();
    for (int i = 0; i < P_COUNT; ++i) before[(size_t) i] = proc.raw[(size_t) i]->load();
}

AcidSynthAudioProcessor::SoundChange::~SoundChange()
{
    // one changed setting is a knob turn: it is one step already, and must not cut the sound. More than one is a new sound.
    int changed = 0;
    for (int i = 0; i < P_COUNT; ++i) changed += proc.raw[(size_t) i]->load() != before[(size_t) i] ? 1 : 0;
    proc.gate.end (always || changed > 1);
}

// every parameter as a real-unit value, and the sequence, but never a half-changed set
void AcidSynthAudioProcessor::readSettings (int numSamples)
{
    float now[P_COUNT];
    Sequence sequence {};
    auto copy = [this, &now, &sequence] { for (int i = 0; i < P_COUNT; ++i) now[i] = raw[(size_t) i]->load(); sequence = readSequence(); };
    auto play = [this, &now, &sequence] { std::copy (now, now + P_COUNT, playing.begin()); playSequence (sequence); };
    uint32_t cleanNumber = 0;
    settled = false;

    if (gate.tryRead (copy, cleanNumber))
    {
        heldSamples = 0;
        if (cleanNumber == cleanDone)
        {
            play();                                          // the usual case: knobs and automation, at once
            settled = ! cleanSwitch.pending();
        }
        else
        {
            std::copy (now, now + P_COUNT, upNext.begin());
            upNextSequence = sequence;
            cleanNext = cleanNumber;
            cleanSwitch.request();
        }
    }
    else if ((heldSamples += numSamples) > (long long) (2.0 * playingRate))
    {
        copy();                          // (should never happen: a change that never finishes must not freeze the knobs)
        play();
    }
}

void AcidSynthAudioProcessor::switchSettings()
{
    playing = upNext;
    playSequence (upNextSequence);
    cleanDone = cleanNext;
    engine.flush();                      // the old sound's tails go before the new settings are applied
}

void AcidSynthAudioProcessor::handleMidi (const juce::MidiMessage& msg)
{
#if ACID_HEARTBREAK
    if (msg.isNoteOn())                                     engine.noteOn (msg.getNoteNumber(), msg.getVelocity());   // C1..G1 play the pads; other keys are ignored
#else
    if (msg.isNoteOn())                                   { engine.noteOn (msg.getNoteNumber(), msg.getVelocity()); uiNotes.fetch_add (1u); }
    else if (msg.isNoteOff())                               engine.noteOff (msg.getNoteNumber());
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())    engine.allNotesOff();
    else if (msg.isPitchWheel())                            engine.pitchBend (juce::jlimit (-1.0f, 1.0f, (float) (msg.getPitchWheelValue() - 8192) / 8191.0f));
    else if (msg.isControllerOfType (1))                    engine.modWheel ((float) msg.getControllerValue() / 127.0f);
    else if (msg.isResetAllControllers())                   engine.resetControllers();
    else if (msg.isChannelPressure())                       engine.aftertouch ((float) msg.getChannelPressureValue() / 127.0f);
#endif
}

void AcidSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    buffer.clear();

#if ! ACID_HEARTBREAK
    engine.setMayWaitForLibrary (isNonRealtime());       // live, the audio thread never builds or waits for the sample library
#endif

#if ACID_HEARTBREAK
    HbEngine::Transport tr;
#else
    AcidEngine::Transport tr;
#endif
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
            {
                tr.bpm = *bpm;
#if ! ACID_HEARTBREAK
                uiBpm.store ((float) *bpm);
#else
                hostBpm.store ((float) *bpm);
#endif
            }
            tr.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) { tr.ppq = *ppq; tr.havePpq = true; }
        }
    }

    readSettings (numSamples);

    // a new sound while nothing is sounding: switch right away, so the first note after it is on time
    bool switched = false;
    if (cleanSwitch.pending() && quietSamples >= 512)
    {
        switchSettings();
        cleanSwitch.switchedInSilence();
        switched = true;
    }
#if ! ACID_HEARTBREAK
    engine.setEvolveAlso (settled ? &pattern : nullptr);      // what EVOLVE changes is shown and saved (never over a new sound)
#endif

    // ---- macros and matrix -> engine settings (called again part-way through a block when the sound switches)
    auto beginEngineBlock = [this, &tr] (int atSample)
    {
        const float* live = playing.data();
        const float* sceneA = live;      // (the A/B scene morph is gone: both sides are simply the knobs)
        const float* sceneB = live;
        auto t = tr;
        if (atSample > 0 && t.playing)
            t.ppq += atSample * (t.bpm > 1.0 ? t.bpm : 120.0) / 60.0 / playingRate;
#if ACID_HEARTBREAK
        engine.beginBlock (buildHbParams (sceneA, sceneB, 0.0f, live), t);
#else
        engine.beginBlock (buildSynthParams (sceneA, sceneB, 0.0f, live), makeSeqParams (live), makeGenSettings (live), t);
#endif
    };
    beginEngineBlock (0);

    auto playWaiting = [this]
    {
        for (int i = 0; i < numWaiting; ++i)
            handleMidi (juce::MidiMessage (waiting[(size_t) i][0], waiting[(size_t) i][1], waiting[(size_t) i][2]));
        numWaiting = 0;
    };
    if (switched || ! cleanSwitch.pending()) playWaiting();

    // ---- render, splitting the block at each MIDI event for sample-accurate timing
    auto* left  = buffer.getWritePointer (0);
    auto* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    int pos = 0;

    auto renderTo = [&] (int end)
    {
        for (; pos < end; ++pos)
        {
            if (cleanSwitch.pending() && cleanSwitch.fadedOut())
            {
#if ! ACID_HEARTBREAK
                engine.endBlock();
#endif
                switchSettings();
                cleanSwitch.switched();
                beginEngineBlock (pos);
                playWaiting();
            }

            float l = 0.0f, r = 0.0f;
            engine.renderSample (l, r);
            if (! cleanSwitch.idle())
            {
                const float g = cleanSwitch.next();
                l *= g;  r *= g;
            }
            if (std::abs (l) + std::abs (r) > 2.0e-4f) quietSamples = 0;
            else if (quietSamples < (1 << 30))         ++quietSamples;

            if (right != nullptr) { left[pos] = l; right[pos] = r; }
            else                  { left[pos] = 0.5f * (l + r); }
        }
    };

    for (const auto metadata : midi)
    {
        renderTo (juce::jlimit (0, numSamples, metadata.samplePosition));

        const auto msg = metadata.getMessage();
        // during a fade-out the old sound is about to be cleared: hold the event back the few milliseconds, or a note
        // that arrives with a preset change would be lost
        if (cleanSwitch.pending() && numWaiting < kMaxWaitingEvents && msg.getRawDataSize() <= 3)
        {
            auto& w = waiting[(size_t) numWaiting++];
            w = { 0, 0, 0 };
            std::copy (msg.getRawData(), msg.getRawData() + msg.getRawDataSize(), w.begin());
        }
        else
            handleMidi (msg);
    }

    renderTo (numSamples);
#if ! ACID_HEARTBREAK
    engine.endBlock();

    // the loudest sample of this block, for the monster on the editor's stage
    {
        const float peak = buffer.getMagnitude (0, numSamples);          // all channels
        if (peak > uiPeak.load()) uiPeak.store (peak);
    }
#endif
}

// ---------------------------------------------------------------- parameter helpers

void AcidSynthAudioProcessor::setParam (int index, float realValue)
{
    if (auto* p = apvts.getParameter (kSpecs[index].id))
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
}

void AcidSynthAudioProcessor::beginGesture (int index)
{
    if (auto* p = apvts.getParameter (kSpecs[index].id)) p->beginChangeGesture();
}

void AcidSynthAudioProcessor::endGesture (int index)
{
    if (auto* p = apvts.getParameter (kSpecs[index].id)) p->endChangeGesture();
}

#if ! ACID_HEARTBREAK
GenSettings AcidSynthAudioProcessor::currentGenSettings() const
{
    float live[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) live[i] = raw[(size_t) i]->load();
    return makeGenSettings (live);
}

// ---------------------------------------------------------------- generator, randomiser, presets

void AcidSynthAudioProcessor::randomizePattern()
{
    beginUndoBatch();
    pattern.assignAll (generatePattern (rng, currentGenSettings()));      // the same bar everywhere; edit single bars afterwards
    endUndoBatch();
}

void AcidSynthAudioProcessor::mutatePattern()
{
    beginUndoBatch();
    const int bar = juce::jlimit (0, getBars() - 1, getViewBar());
    auto p = pattern.snapshot (bar);
    ::mutatePattern (rng, p, currentGenSettings());
    pattern.assign (p, bar);
    pattern.mirror (bar, getBars());
    endUndoBatch();
}

void AcidSynthAudioProcessor::clearPattern()
{
    beginUndoBatch();
    const int bar = juce::jlimit (0, getBars() - 1, getViewBar());
    pattern.assign (PatternData {}, bar);                  // every step: off, 0 semitones, no accent / slide / tie, no cutoff lock
    pattern.mirror (bar, getBars());
    endUndoBatch();
}

void AcidSynthAudioProcessor::editStep (int bar, int step, const Step& s)
{
    bar = juce::jlimit (0, kMaxBars - 1, bar);
    step = juce::jlimit (0, kNumSteps - 1, step);
    pattern.set (bar * kNumSteps + step, s);
    const int bars = getBars();
    for (int j = bars; j < kMaxBars; ++j)                    // the bars past the loop repeat it
        if (j % bars == bar) pattern.set (j * kNumSteps + step, s);
}

void AcidSynthAudioProcessor::copyBarToAll (int bar)
{
    beginUndoBatch();
    bar = juce::jlimit (0, kMaxBars - 1, bar);
    for (int b = 0; b < getBars(); ++b) pattern.copyBar (bar, b);
    pattern.mirror (0, getBars());
    endUndoBatch();
}

#endif

void AcidSynthAudioProcessor::randomizeSound()
{
    beginUndoBatch();
    float before[P_COUNT], after[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) before[i] = after[i] = raw[(size_t) i]->load();

#if ACID_HEARTBREAK
    randomizeKit (rng, after, before[RAND_AMT]);
#else
    randomizePatch (rng, after, before[RAND_AMT]);
#endif

    {
        const SoundChange change (*this);
        for (int i = 0; i < kSoundEnd; ++i)
            if (after[i] != before[i])
                setParam (i, after[i]);
    }
    endUndoBatch();
}

int AcidSynthAudioProcessor::getNumPrograms()
{
    return (int) factoryPresets().size();
}

const juce::String AcidSynthAudioProcessor::getProgramName (int index)
{
    const auto& ps = factoryPresets();
    if (index < 0 || index >= (int) ps.size())
        return {};

    const auto& p = ps[(size_t) index];
    return p.category == p.name ? juce::String (p.name) : juce::String (p.category + " / " + p.name);
}

void AcidSynthAudioProcessor::loadPreset (int index)
{
    const auto& ps = factoryPresets();
    const int n = (int) ps.size();
    index = ((index % n) + n) % n;

    beginUndoBatch();
    float vals[P_COUNT];
    presetToValues (ps[(size_t) index], vals);

    const SoundChange change (*this, true);
    for (int i = 0; i < kSeqEnd; ++i)
        setParam (i, vals[i]);

#if ! ACID_HEARTBREAK
    if (ps[(size_t) index].pattern >= 0)
        loadFactoryPattern (pattern, ps[(size_t) index].pattern);
#endif

    // macros start at zero and take the preset's own names
    for (int m = 0; m < kNumMacros; ++m)
    {
        setParam (MACRO1 + m, 0.0f);
        setMacroName (m, juce::String (ps[(size_t) index].macroName[m]));
    }

#if ACID_HEARTBREAK
    // a kit brings its own lanes
    if (ps[(size_t) index].hasDrums)
    {
        for (int p = 0; p < kNumPads; ++p)
        {
            const auto& lane = ps[(size_t) index].lane[p];
            if (lane.empty()) { drumPattern.clearLane (p); drumPattern.setLength (p, 16); }
            else              drumPattern.setLane (p, lane);
        }
    }
#endif

    currentProgram = index;
    endUndoBatch();
}

void AcidSynthAudioProcessor::stepPreset (int delta)
{
    loadPreset (currentProgram + delta);
}

// ---------------------------------------------------------------- macros

juce::String AcidSynthAudioProcessor::getMacroName (int index) const
{
    index = juce::jlimit (0, kNumMacros - 1, index);
    const juce::ScopedLock sl (nameLock);
    return macroNames[index].isNotEmpty() ? macroNames[index] : "MACRO " + juce::String (index + 1);
}

void AcidSynthAudioProcessor::setMacroName (int index, const juce::String& name)
{
    index = juce::jlimit (0, kNumMacros - 1, index);
    auto n = name.trim().toUpperCase().substring (0, 12);
    if (n == "MACRO " + juce::String (index + 1)) n = {};
    const juce::ScopedLock sl (nameLock);
    macroNames[index] = n;
}

// ---------------------------------------------------------------- undo / redo

AcidSynthAudioProcessor::UndoState AcidSynthAudioProcessor::captureUndo() const
{
    UndoState u;
    for (int i = 0; i < P_COUNT; ++i) u.params[(size_t) i] = raw[(size_t) i]->load();
    u.program = currentProgram;
    for (int m = 0; m < kNumMacros; ++m) u.names[(size_t) m] = getMacroName (m) == ("MACRO " + juce::String (m + 1)) ? juce::String() : getMacroName (m);
#if ACID_HEARTBREAK
    u.drums = drumPattern.snapshot();
#else
    for (int i = 0; i < kMaxSteps; ++i) u.steps[(size_t) i] = pattern.get (i);
#endif
    return u;
}

void AcidSynthAudioProcessor::applyUndo (const UndoState& u)
{
    ++undoSuppress;                                      // putting things back must not record new steps
    const SoundChange change (*this);
    for (int i = 0; i < P_COUNT; ++i)
        if (raw[(size_t) i]->load() != u.params[(size_t) i])
            setParam (i, u.params[(size_t) i]);
    for (int m = 0; m < kNumMacros; ++m) setMacroName (m, u.names[(size_t) m]);
    currentProgram = u.program;
#if ACID_HEARTBREAK
    drumPattern.assign (u.drums);
#else
    for (int i = 0; i < kMaxSteps; ++i) pattern.set (i, u.steps[(size_t) i]);
#endif
    --undoSuppress;
}

void AcidSynthAudioProcessor::pushUndo (int key)
{
    if (undoSuppress.load() > 0) return;
    const juce::ScopedLock sl (undoLock);
    const auto now = juce::Time::getMillisecondCounter();
    const bool repeat = key >= 0 && key == lastUndoKey && (juce::int64) now - lastUndoMs < 700;
    lastUndoMs = (juce::int64) now;
    lastUndoKey = key;
    if (repeat) return;                                  // the same thing being edited again and again is one step
    undoStack.push_back (captureUndo());
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void AcidSynthAudioProcessor::beginUndoBatch()
{
    pushUndo();
    ++undoSuppress;
}

void AcidSynthAudioProcessor::endUndoBatch()
{
    if (undoSuppress.load() > 0) --undoSuppress;
    lastUndoKey = -1;
}

void AcidSynthAudioProcessor::parameterGestureChanged (int, bool starting)
{
    if (starting) pushUndo();
}

bool AcidSynthAudioProcessor::undo()
{
    const juce::ScopedLock sl (undoLock);
    if (undoStack.empty()) return false;
    redoStack.push_back (captureUndo());
    const auto u = undoStack.back();
    undoStack.pop_back();
    applyUndo (u);
    lastUndoKey = -1;
    return true;
}

bool AcidSynthAudioProcessor::redo()
{
    const juce::ScopedLock sl (undoLock);
    if (redoStack.empty()) return false;
    undoStack.push_back (captureUndo());
    const auto u = redoStack.back();
    redoStack.pop_back();
    applyUndo (u);
    lastUndoKey = -1;
    return true;
}

bool AcidSynthAudioProcessor::canUndo() const { const juce::ScopedLock sl (undoLock); return ! undoStack.empty(); }
bool AcidSynthAudioProcessor::canRedo() const { const juce::ScopedLock sl (undoLock); return ! redoStack.empty(); }

// ---------------------------------------------------------------- HEARTBREAK: drum machine and sampler
#if ACID_HEARTBREAK

void AcidSynthAudioProcessor::triggerPad (int pad)
{
    if (pad >= 0 && pad < kNumPads)
        engine.getDrums().requestTrigger (pad, 1.0f);
}

void AcidSynthAudioProcessor::randomizeDrumLane (int pad)
{
    if (pad < 0 || pad >= kNumPads) return;
    beginUndoBatch();
    const int smp = juce::roundToInt (getParam (PAD1_SMP + pad * kPadStride));
    const std::string cat = smp >= 0 && smp < kNumDrumSamples ? drumSampleCategory (smp) : std::string ("PERC");
    std::array<uint8_t, kDrumSteps> lane;
    generateDrumLane (rng, cat.c_str(), lane, 0.5f);
    drumPattern.setLength (pad, 16);
    for (int i = 0; i < kDrumSteps; ++i) drumPattern.set (pad, i, lane[(size_t) i]);
    endUndoBatch();
}

void AcidSynthAudioProcessor::randomizeDrums()
{
    beginUndoBatch();
    for (int p = 0; p < kNumPads; ++p) randomizeDrumLane (p);
    endUndoBatch();
}

void AcidSynthAudioProcessor::clearDrums()
{
    beginUndoBatch();
    for (int p = 0; p < kNumPads; ++p) drumPattern.clearLane (p);
    endUndoBatch();
}

void AcidSynthAudioProcessor::attachUserSamples()
{
    for (int p = 0; p < kNumPads; ++p)
        engine.getDrums().setUserSample (p, userSamples[(size_t) p].get());
}
#endif

std::shared_ptr<UserSample> AcidSynthAudioProcessor::readSample (const juce::File& file)
{
    if (! file.existsAsFile())
        return nullptr;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return nullptr;

    const int n = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 20.0));   // keep it short: 20 s at most
    const int channels = juce::jmax (1, (int) reader->numChannels);
    juce::AudioBuffer<float> buf (juce::jmin (channels, 2), n);
    if (! reader->read (&buf, 0, n, 0, true, true))
        return nullptr;

    auto s = std::make_shared<UserSample>();
    s->sampleRate = reader->sampleRate;
    const float* l = buf.getReadPointer (0);
    const float* r = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
    s->l.assign (l, l + n);
    s->r.assign (r, r + n);

    // a short fade at the very end so a cut-off sample doesn't click
    const int fade = juce::jmin (n, (int) (s->sampleRate * 0.005));
    for (int i = 0; i < fade; ++i)
    {
        const float g = (float) i / (float) fade;
        s->l[(size_t) (n - 1 - i)] *= g;
        s->r[(size_t) (n - 1 - i)] *= g;
    }
    return s;
}

#if ACID_HEARTBREAK
bool AcidSynthAudioProcessor::loadUserSample (int pad, const juce::File& file)
{
    if (pad < 0 || pad >= kNumPads)
        return false;

    auto s = readSample (file);
    if (s == nullptr)
        return false;

    if (userSamples[(size_t) pad] != nullptr)
        retiredSamples.push_back (userSamples[(size_t) pad]);

    userSamples[(size_t) pad] = s;
    userPaths[(size_t) pad] = file.getFullPathName();
    engine.getDrums().setUserSample (pad, s.get());
    setParam (PAD1_SMP + pad * kPadStride, (float) kUserSample);
    return true;
}

void AcidSynthAudioProcessor::clearUserSample (int pad)
{
    if (pad < 0 || pad >= kNumPads) return;
    engine.getDrums().setUserSample (pad, nullptr);
    if (userSamples[(size_t) pad] != nullptr)
        retiredSamples.push_back (userSamples[(size_t) pad]);
    userSamples[(size_t) pad] = nullptr;
    userPaths[(size_t) pad] = {};
    if (juce::roundToInt (getParam (PAD1_SMP + pad * kPadStride)) >= kUserSample)
        setParam (PAD1_SMP + pad * kPadStride, (float) kDefaultPadSample[pad]);
}

bool AcidSynthAudioProcessor::hasUserSample (int pad) const
{
    return pad >= 0 && pad < kNumPads && userSamples[(size_t) pad] != nullptr;
}

juce::String AcidSynthAudioProcessor::getPadSoundName (int pad) const
{
    pad = juce::jlimit (0, kNumPads - 1, pad);
    const int smp = juce::roundToInt (getParam (PAD1_SMP + pad * kPadStride));
    if (smp >= kUserSample)
        return userPaths[(size_t) pad].isEmpty() ? juce::String ("EMPTY") : juce::File (userPaths[(size_t) pad]).getFileNameWithoutExtension().toUpperCase().substring (0, 14);
    const auto key = drumSampleKey (smp);
    return key.empty() ? juce::String (drumSampleName (smp)) : juce::String (drumSampleName (smp)) + "  " + key;
}
#else
// ---------------------------------------------------------------- ACIDsquared: the sampler source

bool AcidSynthAudioProcessor::loadSynthSample (const juce::File& file)
{
    auto s = readSample (file);
    if (s == nullptr)
        return false;

    if (synthSample != nullptr)
        retiredSamples.push_back (synthSample);

    synthSample = s;
    synthSamplePath = file.getFullPathName();
    engine.setUserSample (s.get());
    setParam (SMP_SND, (float) kUserSample);
    return true;
}

void AcidSynthAudioProcessor::clearSynthSample()
{
    engine.setUserSample (nullptr);
    if (synthSample != nullptr)
        retiredSamples.push_back (synthSample);
    synthSample = nullptr;
    synthSamplePath = {};
    if (juce::roundToInt (getParam (SMP_SND)) >= kUserSample)
        setParam (SMP_SND, 0.0f);
}

juce::String AcidSynthAudioProcessor::getSynthSampleName() const
{
    return synthSamplePath.isEmpty() ? juce::String ("NO FILE")
                                     : juce::File (synthSamplePath).getFileNameWithoutExtension().toUpperCase().substring (0, 16);
}
#endif

// ---------------------------------------------------------------- editor + state

juce::AudioProcessorEditor* AcidSynthAudioProcessor::createEditor()
{
    return new AcidSynthAudioProcessorEditor (*this);
}


void AcidSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

#if ! ACID_HEARTBREAK
    juce::ValueTree pt ("PATTERN");
    for (int i = 0; i < kMaxSteps; ++i)                  // all eight bars (older sessions hold only the first 16 steps)
    {
        const auto s = pattern.get (i);
        juce::ValueTree v ("STEP");
        v.setProperty ("o", s.offset, nullptr);
        v.setProperty ("g", s.gate,   nullptr);
        v.setProperty ("a", s.accent, nullptr);
        v.setProperty ("s", s.slide,  nullptr);
        v.setProperty ("t", s.tie,    nullptr);
        v.setProperty ("c", s.cut,    nullptr);
        pt.appendChild (v, nullptr);
    }
    state.appendChild (pt, nullptr);

    juce::ValueTree smp ("SAMPLE");
    smp.setProperty ("file", synthSamplePath, nullptr);
    state.appendChild (smp, nullptr);
#endif

    juce::ValueTree sc ("SCENES");                      // (the name is kept from older versions; it now only holds the preset number)
    sc.setProperty ("preset", currentProgram, nullptr);
    state.appendChild (sc, nullptr);

#if ACID_HEARTBREAK
    juce::ValueTree dr ("DRUMS");
    for (int p = 0; p < kNumPads; ++p)
    {
        juce::String steps;                                          // two hex digits per step: its velocity
        for (int i = 0; i < kDrumSteps; ++i) steps << juce::String::toHexString (drumPattern.get (p, i)).paddedLeft ('0', 2);
        juce::ValueTree lane ("LANE");
        lane.setProperty ("pad", p, nullptr);
        lane.setProperty ("len", drumPattern.length (p), nullptr);
        lane.setProperty ("vel", steps, nullptr);
        lane.setProperty ("file", userPaths[(size_t) p], nullptr);
        dr.appendChild (lane, nullptr);
    }
    state.appendChild (dr, nullptr);
#endif

    juce::ValueTree mc ("MACROS");
    for (int m = 0; m < kNumMacros; ++m)
        mc.setProperty ("n" + juce::String (m), getMacroName (m), nullptr);
    state.appendChild (mc, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AcidSynthAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    {
        const juce::ScopedLock sl (undoLock);           // a loaded session starts with a clean undo history
        undoStack.clear(); redoStack.clear();
    }
    const SoundChange change (*this);
    auto vt = juce::ValueTree::fromXml (*xml);
    auto sc = vt.getChildWithName ("SCENES");
#if ! ACID_HEARTBREAK
    auto pt = vt.getChildWithName ("PATTERN");
    auto smp = vt.getChildWithName ("SAMPLE");

    if (pt.isValid())
    {
        std::array<Step, kMaxSteps> pd;
        const auto def = defaultPattern();
        for (int i = 0; i < kMaxSteps; ++i) pd[(size_t) i] = def[(size_t) (i % kNumSteps)];
        const int saved = juce::jmin (pt.getNumChildren(), kMaxSteps);
        for (int i = 0; i < saved; ++i)
        {
            auto v = pt.getChild (i);
            Step s;
            s.offset = (int) v.getProperty ("o", 0);
            s.gate   = (bool) v.getProperty ("g", false);
            s.accent = (bool) v.getProperty ("a", false);
            s.slide  = (bool) v.getProperty ("s", false);
            s.tie    = (bool) v.getProperty ("t", false);
            s.cut    = (int) v.getProperty ("c", 0);
            pd[(size_t) i] = s;
        }
        if (saved <= kNumSteps)                          // an older session: its one bar is every bar
            for (int i = kNumSteps; i < kMaxSteps; ++i) pd[(size_t) i] = pd[(size_t) (i % kNumSteps)];
        for (int i = 0; i < kMaxSteps; ++i) pattern.set (i, pd[(size_t) i]);
        vt.removeChild (pt, nullptr);
    }
    if (smp.isValid())
        vt.removeChild (smp, nullptr);
#endif

    if (sc.isValid())
        vt.removeChild (sc, nullptr);

#if ACID_HEARTBREAK
    auto dr = vt.getChildWithName ("DRUMS");
    if (dr.isValid()) vt.removeChild (dr, nullptr);
#endif
    auto mc = vt.getChildWithName ("MACROS");
    if (mc.isValid()) vt.removeChild (mc, nullptr);

    apvts.replaceState (vt);

#if ! ACID_HEARTBREAK
    if (smp.isValid())
    {
        const juce::String file = smp.getProperty ("file").toString();
        if (file.isNotEmpty() && ! loadSynthSample (juce::File (file)))
            synthSamplePath = file;            // keep the path so the file can be found again if it reappears
    }
#endif

#if ACID_HEARTBREAK
    if (dr.isValid())
    {
        for (auto lane : dr)
        {
            const int p = (int) lane.getProperty ("pad", -1);
            if (p < 0 || p >= kNumPads) continue;
            const auto vel = lane.getProperty ("vel").toString();            // this version: two hex digits per step
            const auto steps = lane.getProperty ("steps").toString();        // older versions: one digit per step, 0 / 1 / 2
            for (int i = 0; i < kDrumSteps; ++i)
            {
                int v = 0;
                if (vel.length() >= (i + 1) * 2)  v = juce::jlimit (0, 127, vel.substring (i * 2, i * 2 + 2).getHexValue32());
                else if (i < steps.length())      v = velFromLegacy (juce::jlimit (0, 2, (int) (steps[i] - '0')));
                drumPattern.set (p, i, v);
            }
            drumPattern.setLength (p, juce::jlimit (1, kDrumSteps, (int) lane.getProperty ("len", 16)));

            const juce::String file = lane.getProperty ("file").toString();
            if (file.isNotEmpty() && ! loadUserSample (p, juce::File (file)))
                userPaths[(size_t) p] = file;      // keep the path so the sample can be found again if the file reappears
        }
    }
#endif

    if (mc.isValid())
        for (int m = 0; m < kNumMacros; ++m)
        {
            const auto n = mc.getProperty ("n" + juce::String (m)).toString();
            setMacroName (m, n);
        }

    if (sc.isValid())
    {
        const int preset = (int) sc.getProperty ("preset", 0);
        currentProgram = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), preset);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AcidSynthAudioProcessor();
}
