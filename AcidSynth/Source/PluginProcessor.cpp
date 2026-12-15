#include "PluginProcessor.h"
#include "PluginEditor.h"

AcidSynthAudioProcessor::AcidSynthAudioProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createParameterLayout())
{
    pattern.assign (defaultPattern());

    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pWaveform = raw (ParamID::waveform);   pTuning = raw (ParamID::tuning);
    pCutoff = raw (ParamID::cutoff);       pResonance = raw (ParamID::resonance);
    pEnvMod = raw (ParamID::envMod);       pDecay = raw (ParamID::decay);
    pAccent = raw (ParamID::accent);       pGlide = raw (ParamID::glide);
    pDrive = raw (ParamID::drive);         pVolume = raw (ParamID::volume);
    pSeqOn = raw (ParamID::seqOn);         pSeqLatch = raw (ParamID::seqLatch);
    pSeqRetrig = raw (ParamID::seqRetrig); pSeqLength = raw (ParamID::seqLength);
    pSeqRate = raw (ParamID::seqRate);     pSeqSwing = raw (ParamID::seqSwing);
    pSeqGate = raw (ParamID::seqGate);
    pGenDensity = raw (ParamID::genDensity); pGenAccent = raw (ParamID::genAccent);
    pGenSlide = raw (ParamID::genSlide);     pGenScale = raw (ParamID::genScale);
    pGenRange = raw (ParamID::genRange);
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

    // ---- gather parameters for this block
    AcidVoice::Params vp;
    vp.square    = pWaveform->load() > 0.5f;
    vp.tuning    = pTuning->load();
    vp.cutoff    = pCutoff->load();
    vp.resonance = pResonance->load();
    vp.envMod    = pEnvMod->load();
    vp.decay     = pDecay->load();
    vp.accentAmt = pAccent->load();
    vp.glideMs   = pGlide->load();
    vp.drive     = pDrive->load();
    vp.volume    = pVolume->load();

    AcidEngine::SeqParams sp;
    sp.on        = pSeqOn->load() > 0.5f;
    sp.latch     = pSeqLatch->load() > 0.5f;
    sp.retrigger = pSeqRetrig->load() > 0.5f;
    sp.length    = juce::roundToInt (pSeqLength->load());
    sp.stepLenQ  = stepLengthQuarters (juce::roundToInt (pSeqRate->load()));
    sp.swing     = (double) pSeqSwing->load() * 0.5;
    sp.gateLen   = pSeqGate->load();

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

    engine.beginBlock (vp, sp, tr);

    // ---- render, splitting the block at each MIDI event for sample-accurate timing
    auto* left  = buffer.getWritePointer (0);
    auto* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    int pos = 0;

    auto renderTo = [&] (int end)
    {
        for (; pos < end; ++pos)
        {
            const float y = engine.renderSample();
            left[pos] = y;
            if (right != nullptr) right[pos] = y;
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
}

GenSettings AcidSynthAudioProcessor::currentGenSettings() const
{
    GenSettings g;
    g.density    = pGenDensity->load();
    g.accentProb = pGenAccent->load();
    g.slideProb  = pGenSlide->load();
    g.scale      = juce::roundToInt (pGenScale->load());
    g.octaves    = 1 + juce::roundToInt (pGenRange->load());
    g.length     = juce::roundToInt (pSeqLength->load());
    return g;
}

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

juce::AudioProcessorEditor* AcidSynthAudioProcessor::createEditor()
{
    return new AcidSynthAudioProcessorEditor (*this);
}

void AcidSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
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
        pt.appendChild (v, nullptr);
    }
    state.appendChild (pt, nullptr);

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

    if (pt.isValid())
    {
        PatternData pd = defaultPattern();
        for (int i = 0; i < juce::jmin (pt.getNumChildren(), kNumSteps); ++i)
        {
            auto v = pt.getChild (i);
            pd[(size_t) i] = { (int) v.getProperty ("o", 0), (bool) v.getProperty ("g", false), (bool) v.getProperty ("a", false),
                               (bool) v.getProperty ("s", false), (bool) v.getProperty ("t", false) };
        }
        pattern.assign (pd);
        vt.removeChild (pt, nullptr);
    }

    apvts.replaceState (vt);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AcidSynthAudioProcessor();
}
