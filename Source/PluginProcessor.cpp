#include "PluginProcessor.h"
#include "PluginEditor.h"

AcidSynthAudioProcessor::AcidSynthAudioProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", Params::createLayout())
{
    for (int i = 0; i < P_COUNT; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue (kSpecs[i].id);

    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < kSoundEnd; ++i)
            scenes[(size_t) s][(size_t) i].store (kSpecs[i].def);

#if ACID_HEARTBREAK
    drumPattern.assign (DrumPatternData{});
    for (int p = 0; p < kNumPads; ++p) drumPattern.setLength (p, 16);
#else
    pattern.assign (defaultPattern());
#endif
    formats.registerBasicFormats();
}

void AcidSynthAudioProcessor::prepareToPlay (double sampleRate, int)
{
#if ACID_HEARTBREAK
    engine.prepare (sampleRate, &drumPattern);
    attachUserSamples();
#else
    engine.prepare (sampleRate, &pattern);
    engine.setUserSample (synthSample.get());
#endif
}

bool AcidSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void AcidSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    buffer.clear();

    // ---- every parameter as a real-unit value
    float live[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) live[i] = raw[(size_t) i]->load();

    // ---- scenes: the knobs hold the scene being edited, the other scene is stored
    float sceneA[P_COUNT], sceneB[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) { sceneA[i] = live[i]; sceneB[i] = live[i]; }

    const int edit = editScene.load();
    for (int i = 0; i < kSoundEnd; ++i)
    {
        if (edit == 0) sceneB[i] = scenes[1][(size_t) i].load();
        else           sceneA[i] = scenes[0][(size_t) i].load();
    }

    // scenes -> morph -> macros and matrix -> engine settings
#if ACID_HEARTBREAK
    const HbParams hbParams = buildHbParams (sceneA, sceneB, live[MORPH], live);
    HbEngine::Transport tr;
#else
    const SynthParams synth = buildSynthParams (sceneA, sceneB, live[MORPH], live);
    const AcidEngine::SeqParams seq = makeSeqParams (live);
    const GenSettings gen = makeGenSettings (live);
    AcidEngine::Transport tr;
#endif
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) tr.bpm = *bpm;
            tr.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) { tr.ppq = *ppq; tr.havePpq = true; }
        }
    }

    // a preset was just loaded: clear the old sound's tails before the new settings are applied
    if (flushRequested.exchange (false))
        engine.flush();

#if ACID_HEARTBREAK
    engine.beginBlock (hbParams, tr);
#else
    engine.beginBlock (synth, seq, gen, tr);
#endif

    // ---- render, splitting the block at each MIDI event for sample-accurate timing
    auto* left  = buffer.getWritePointer (0);
    auto* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    int pos = 0;

    auto renderTo = [&] (int end)
    {
        for (; pos < end; ++pos)
        {
            float l = 0.0f, r = 0.0f;
            engine.renderSample (l, r);
            if (right != nullptr) { left[pos] = l; right[pos] = r; }
            else                  { left[pos] = 0.5f * (l + r); }
        }
    };

    for (const auto metadata : midi)
    {
        renderTo (juce::jlimit (0, numSamples, metadata.samplePosition));

        const auto msg = metadata.getMessage();
#if ACID_HEARTBREAK
        if (msg.isNoteOn())                                     engine.noteOn (msg.getNoteNumber(), msg.getVelocity());   // C1..G1 play the pads; other keys are ignored
#else
        if (msg.isNoteOn())                                     engine.noteOn (msg.getNoteNumber(), msg.getVelocity());
        else if (msg.isNoteOff())                               engine.noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())    engine.allNotesOff();
#endif
    }

    renderTo (numSamples);
#if ! ACID_HEARTBREAK
    engine.endBlock();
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
    pattern.assign (generatePattern (rng, currentGenSettings()));
}

void AcidSynthAudioProcessor::mutatePattern()
{
    auto p = pattern.snapshot();
    ::mutatePattern (rng, p, currentGenSettings());
    pattern.assign (p);
}

#endif

void AcidSynthAudioProcessor::randomizeSound()
{
    float before[P_COUNT], after[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) before[i] = after[i] = raw[(size_t) i]->load();

#if ACID_HEARTBREAK
    randomizeKit (rng, after, before[RAND_AMT]);
#else
    randomizePatch (rng, after, before[RAND_AMT]);
#endif

    for (int i = 0; i < kSoundEnd; ++i)
        if (after[i] != before[i])
            setParam (i, after[i]);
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

    float vals[P_COUNT];
    presetToValues (ps[(size_t) index], vals);

    editScene.store (0);
    for (int i = 0; i < kSoundEnd; ++i)
    {
        scenes[0][(size_t) i].store (vals[i]);
        scenes[1][(size_t) i].store (vals[i]);
    }

    for (int i = 0; i < kSeqEnd; ++i)
        setParam (i, vals[i]);
    setParam (MORPH, 0.0f);

#if ! ACID_HEARTBREAK
    if (ps[(size_t) index].pattern >= 0)
        pattern.assign (factoryPattern (ps[(size_t) index].pattern));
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
    flushRequested.store (true);
}

void AcidSynthAudioProcessor::stepPreset (int delta)
{
    loadPreset (currentProgram + delta);
}

void AcidSynthAudioProcessor::setEditScene (int scene)
{
    scene = juce::jlimit (0, 1, scene);
    const int current = editScene.load();

    if (scene != current)
    {
        for (int i = 0; i < kSoundEnd; ++i)
            scenes[(size_t) current][(size_t) i].store (raw[(size_t) i]->load());

        editScene.store (scene);

        for (int i = 0; i < kSoundEnd; ++i)
            setParam (i, scenes[(size_t) scene][(size_t) i].load());
    }

    setParam (MORPH, (float) scene);     // so you hear the scene you are editing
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
    const int smp = juce::roundToInt (getParam (PAD1_SMP + pad * kPadStride));
    const std::string cat = smp >= 0 && smp < kNumDrumSamples ? drumSampleCategory (smp) : std::string ("PERC");
    std::array<uint8_t, kDrumSteps> lane;
    generateDrumLane (rng, cat.c_str(), lane, 0.5f);
    drumPattern.setLength (pad, 16);
    for (int i = 0; i < kDrumSteps; ++i) drumPattern.set (pad, i, lane[(size_t) i]);
}

void AcidSynthAudioProcessor::randomizeDrums()
{
    for (int p = 0; p < kNumPads; ++p) randomizeDrumLane (p);
}

void AcidSynthAudioProcessor::clearDrums()
{
    for (int p = 0; p < kNumPads; ++p) drumPattern.clearLane (p);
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
    return drumSampleName (smp);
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

static juce::String joinFloats (const std::array<std::atomic<float>, kSoundEnd>& a)
{
    juce::String s;
    for (int i = 0; i < kSoundEnd; ++i)
        s << juce::String (a[(size_t) i].load(), 6) << ",";
    return s;
}

void AcidSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // keep the stored copy of the scene being edited in step with the knobs
    const int edit = editScene.load();
    for (int i = 0; i < kSoundEnd; ++i)
        scenes[(size_t) edit][(size_t) i].store (raw[(size_t) i]->load());

    auto state = apvts.copyState();

#if ! ACID_HEARTBREAK
    juce::ValueTree pt ("PATTERN");
    for (int i = 0; i < kNumSteps; ++i)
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

    juce::ValueTree sc ("SCENES");
    sc.setProperty ("edit", edit, nullptr);
    sc.setProperty ("A", joinFloats (scenes[0]), nullptr);
    sc.setProperty ("B", joinFloats (scenes[1]), nullptr);
    sc.setProperty ("preset", currentProgram, nullptr);
    state.appendChild (sc, nullptr);

#if ACID_HEARTBREAK
    juce::ValueTree dr ("DRUMS");
    for (int p = 0; p < kNumPads; ++p)
    {
        juce::String steps;
        for (int i = 0; i < kDrumSteps; ++i) steps << (char) ('0' + drumPattern.get (p, i));
        juce::ValueTree lane ("LANE");
        lane.setProperty ("pad", p, nullptr);
        lane.setProperty ("len", drumPattern.length (p), nullptr);
        lane.setProperty ("steps", steps, nullptr);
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

    auto vt = juce::ValueTree::fromXml (*xml);
    auto sc = vt.getChildWithName ("SCENES");
#if ! ACID_HEARTBREAK
    auto pt = vt.getChildWithName ("PATTERN");
    auto smp = vt.getChildWithName ("SAMPLE");

    if (pt.isValid())
    {
        PatternData pd = defaultPattern();
        for (int i = 0; i < juce::jmin (pt.getNumChildren(), kNumSteps); ++i)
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
        pattern.assign (pd);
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
            const auto steps = lane.getProperty ("steps").toString();
            for (int i = 0; i < kDrumSteps; ++i)
                drumPattern.set (p, i, i < steps.length() ? juce::jlimit (0, 2, (int) (steps[i] - '0')) : 0);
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

    // scenes: default to "both scenes equal the knobs", then restore what was saved
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < kSoundEnd; ++i)
            scenes[(size_t) s][(size_t) i].store (raw[(size_t) i]->load());
    editScene.store (0);

    if (sc.isValid())
    {
        const int edit = juce::jlimit (0, 1, (int) sc.getProperty ("edit", 0));
        const auto a = juce::StringArray::fromTokens (sc.getProperty ("A").toString(), ",", "");
        const auto b = juce::StringArray::fromTokens (sc.getProperty ("B").toString(), ",", "");

        if (a.size() >= kSoundEnd && b.size() >= kSoundEnd)
        {
            for (int i = 0; i < kSoundEnd; ++i)
            {
                scenes[0][(size_t) i].store (a[i].getFloatValue());
                scenes[1][(size_t) i].store (b[i].getFloatValue());
            }
        }
        editScene.store (edit);

        const int preset = (int) sc.getProperty ("preset", 0);
        currentProgram = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), preset);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AcidSynthAudioProcessor();
}
