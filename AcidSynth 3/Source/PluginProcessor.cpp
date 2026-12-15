#include "PluginProcessor.h"
#include "PluginEditor.h"

AcidSynthAudioProcessor::AcidSynthAudioProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", Params::createLayout())
{
    pattern.assign (defaultPattern());

    for (int i = 0; i < P_COUNT; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue (kSpecs[i].id);

    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < kSoundEnd; ++i)
            scenes[(size_t) s][(size_t) i].store (kSpecs[i].def);
}

void AcidSynthAudioProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, &pattern);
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

    // scenes -> morph -> macros and matrix -> synth settings
    const SynthParams synth = buildSynthParams (sceneA, sceneB, live[MORPH], live);
    const AcidEngine::SeqParams seq = makeSeqParams (live);
    const GenSettings gen = makeGenSettings (live);

    AcidEngine::Transport tr;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) tr.bpm = *bpm;
            tr.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) { tr.ppq = *ppq; tr.havePpq = true; }
        }
    }

    engine.beginBlock (synth, seq, gen, tr);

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
        if (msg.isNoteOn())                                     engine.noteOn (msg.getNoteNumber(), msg.getVelocity());
        else if (msg.isNoteOff())                               engine.noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())    engine.allNotesOff();
    }

    renderTo (numSamples);
    engine.endBlock();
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

void AcidSynthAudioProcessor::randomizeSound()
{
    float before[P_COUNT], after[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) before[i] = after[i] = raw[(size_t) i]->load();

    randomizePatch (rng, after, before[RAND_AMT]);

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

    if (ps[(size_t) index].pattern >= 0)
        pattern.assign (factoryPattern (ps[(size_t) index].pattern));

    currentProgram = index;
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

    juce::ValueTree sc ("SCENES");
    sc.setProperty ("edit", edit, nullptr);
    sc.setProperty ("A", joinFloats (scenes[0]), nullptr);
    sc.setProperty ("B", joinFloats (scenes[1]), nullptr);
    sc.setProperty ("preset", currentProgram, nullptr);
    state.appendChild (sc, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AcidSynthAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto vt = juce::ValueTree::fromXml (*xml);
    auto pt = vt.getChildWithName ("PATTERN");
    auto sc = vt.getChildWithName ("SCENES");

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

    if (sc.isValid())
        vt.removeChild (sc, nullptr);

    apvts.replaceState (vt);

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
