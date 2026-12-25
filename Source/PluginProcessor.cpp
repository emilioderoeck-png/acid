#include "PluginProcessor.h"

#if __has_include("PluginEditor.h")
 #include "PluginEditor.h"
 #define VISOR_HAS_EDITOR 1
#endif

namespace
{
constexpr int maxEngineBlock = 4096;
constexpr float signalThreshold = 1.0e-4f;   // -80 dBFS
}

juce::AudioProcessor::BusesProperties VisorProcessor::makeBuses()
{
    auto buses = BusesProperties()
                     .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    if (isKeys)
        buses = buses.withInput ("Sidechain", juce::AudioChannelSet::stereo(), true);
    return buses;
}

VisorProcessor::VisorProcessor()
    : juce::AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "VISOR", visorparams::createLayout())
{
    reader.attach (apvts);
    loadPreset (0);
}

const juce::String VisorProcessor::getName() const
{
    return isKeys ? "VISOR Keys" : "VISOR";
}

bool VisorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (isKeys)
    {
        if (out != stereo || (in != mono && in != stereo))
            return false;
        if (layouts.inputBuses.size() > 1)
        {
            const auto side = layouts.getChannelSet (true, 1);
            if (! side.isDisabled() && side != mono && side != stereo)
                return false;
        }
        return true;
    }

    if (in == mono)
        return out == mono || out == stereo;
    return in == stereo && out == stereo;
}

void VisorProcessor::prepareToPlay (double sampleRate, int maxBlock)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    maxSlice = juce::jlimit (1, maxEngineBlock, maxBlock);
    inScratch.setSize (2, maxSlice);
    outScratch.setSize (2, maxSlice);
    engine->prepare (sr, maxSlice);
    engine->setParams (reader.read());
    setLatencySamples (0);
    releaseAllNotes();
    sideChainActive = false;
    sideChainHold = 0;
}

void VisorProcessor::releaseResources() {}

void VisorProcessor::reset()
{
    releaseAllNotes();
    engine->reset();
}

void VisorProcessor::releaseAllNotes()
{
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    std::fill (std::begin (sustained), std::end (sustained), false);
    pedal = false;
    engine->setPitchBend (0.0f);
    engine->allNotesOff();
}

void VisorProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        if (sustained[n])
            engine->noteOff (n);
        keyDown[n] = true;
        sustained[n] = false;
        engine->noteOn (n, m.getFloatVelocity());
    }
    else if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        if (! keyDown[n])
            return;
        keyDown[n] = false;
        if (pedal)
            sustained[n] = true;
        else
            engine->noteOff (n);
    }
    else if (m.isController() && m.getControllerNumber() == 64)
    {
        pedal = m.getControllerValue() >= 64;
        if (! pedal)
            for (int n = 0; n < 128; ++n)
                if (sustained[n])
                {
                    sustained[n] = false;
                    engine->noteOff (n);
                }
    }
    else if (m.isPitchWheel())
    {
        engine->setPitchBend (2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        releaseAllNotes();
    }
}

/** Chooses the voice input (never a sum) and copies it into inScratch. */
void VisorProcessor::pickInput (juce::AudioBuffer<float>& buffer, int start, int num)
{
    int bus = 0;

    if (isKeys && getBusCount (true) > 1 && getChannelCountOfBus (true, 1) > 0)
    {
        auto side = getBusBuffer (buffer, true, 1);
        auto main = getBusBuffer (buffer, true, 0);
        auto peak = [start, num] (const juce::AudioBuffer<float>& b)
        {
            float p = 0.0f;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                p = juce::jmax (p, b.getMagnitude (ch, start, num));
            return p;
        };

        if (peak (side) > signalThreshold)
        {
            sideChainActive = true;
            sideChainHold = (int) (sr * 0.5);
        }
        else
        {
            sideChainHold = juce::jmax (0, sideChainHold - num);
            if (sideChainHold == 0 && peak (main) > signalThreshold)
                sideChainActive = false;
        }
        bus = sideChainActive ? 1 : 0;
    }

    const int channels = getChannelCountOfBus (true, bus);
    if (channels <= 0)
    {
        inScratch.clear();
        return;
    }

    auto source = getBusBuffer (buffer, true, bus);
    for (int ch = 0; ch < 2; ++ch)
        inScratch.copyFrom (ch, 0, source, juce::jmin (ch, channels - 1), start, num);
}

void VisorProcessor::renderSlice (juce::AudioBuffer<float>& buffer, int start, int num,
                                  const Transport& transport)
{
    pickInput (buffer, start, num);

    engine->setTransport (transport.playing,
                          transport.ppq + (transport.playing ? start * transport.bpm / (60.0 * sr) : 0.0),
                          transport.bpm, transport.beatsPerBar);
    engine->process (inScratch.getReadPointer (0), inScratch.getReadPointer (1),
                     outScratch.getWritePointer (0), outScratch.getWritePointer (1), num);

    // Writing the output only now is safe: later slices read input samples after this one.
    auto out = getBusBuffer (buffer, false, 0);
    if (out.getNumChannels() == 1)
    {
        out.copyFrom (0, start, outScratch, 0, 0, num);
        out.applyGain (0, start, num, 0.5f);
        out.addFrom (0, start, outScratch, 1, 0, num, 0.5f);
    }
    else
    {
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, start, outScratch, ch, 0, num);
    }
}

VisorProcessor::Transport VisorProcessor::readTransport() const
{
    Transport t;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm && *bpm > 1.0)
                t.bpm = *bpm;
            if (const auto sig = position->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
                t.beatsPerBar = sig->numerator * 4.0 / sig->denominator;
            if (const auto ppq = position->getPpqPosition())
            {
                t.ppq = *ppq;
                t.playing = position->getIsPlaying();
            }
        }
    return t;
}

void VisorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();

    if (maxSlice <= 0)
    {
        buffer.clear();
        return;
    }

    if (keyResetPending.exchange (false))
        engine->resetKeyDetection();

    engine->setParams (reader.read());
    const auto transport = readTransport();

    auto event = midi.cbegin();
    const auto end = midi.cend();
    int start = 0;

    while (start < total)
    {
        int num = juce::jmin (maxSlice, total - start);

        if (isKeys)
        {
            for (; event != end && (*event).samplePosition <= start; ++event)
                handleMidi ((*event).getMessage());
            if (event != end)
                num = juce::jmin (num, (*event).samplePosition - start);
        }

        renderSlice (buffer, start, num, transport);
        start += num;
    }

    if (isKeys)
        for (; event != end; ++event)
            handleMidi ((*event).getMessage());

    // silence any channel that is not part of the output bus
    for (int ch = getTotalNumOutputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, total);
    midi.clear();
}

void VisorProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const int total = buffer.getNumSamples();

    if (isKeys)
        for (const auto metadata : midi)
            handleMidi (metadata.getMessage());

    if (maxSlice > 0)
        for (int start = 0; start < total; start += maxSlice)
        {
            const int num = juce::jmin (maxSlice, total - start);
            pickInput (buffer, start, num);
            auto out = getBusBuffer (buffer, false, 0);
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
                out.copyFrom (ch, start, inScratch, juce::jmin (ch, 1), 0, num);
        }

    for (int ch = getTotalNumOutputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, total);
    midi.clear();
}

void VisorProcessor::loadPreset (int index)
{
    index = juce::jlimit (0, numVisorPresets - 1, index);
    const juce::ScopedLock lock (stateLock);
    presetIndex.store (index);

    auto values = visorPresets[index].p;
    auto apply = [this] (const char* id, float value)
    {
        if (visorparams::isNoteOrSetupId (id))
            return;
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    };
    visorparams::forEachField (values, [&] (const char* id, float& v) { apply (id, v); },
                                       [&] (const char* id, int& v)   { apply (id, (float) v); });

    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool VisorProcessor::presetModified() const
{
    auto values = visorPresets[juce::jlimit (0, numVisorPresets - 1, currentPreset())].p;
    bool modified = false;
    auto check = [&] (const char* id, float value)
    {
        if (modified || visorparams::isNoteOrSetupId (id))
            return;
        if (auto* p = apvts.getParameter (id))
            modified = std::abs (p->getValue() - p->convertTo0to1 (value)) > 0.002f;
    };
    visorparams::forEachField (values, [&] (const char* id, float& v) { check (id, v); },
                                       [&] (const char* id, int& v)   { check (id, (float) v); });
    return modified;
}

void VisorProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= numVisorPresets)
        return;
    // VST3 hosts re-send the current program after restoring a project; that must not undo tweaks.
    if (wrapperType == wrapperType_VST3 && index == currentPreset())
        return;
    loadPreset (index);
}

const juce::String VisorProcessor::getProgramName (int index)
{
    if (index < 0 || index >= numVisorPresets)
        return {};
    return visorPresets[index].name;
}

void VisorProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    const juce::ScopedLock lock (stateLock);
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset(), nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destination);
}

void VisorProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    const juce::ScopedLock lock (stateLock);
    const auto state = juce::ValueTree::fromXml (*xml);
    presetIndex.store (juce::jlimit (0, numVisorPresets - 1, (int) state.getProperty ("preset", 0)));
    const float scale = (float) state.getProperty ("uiScale", 1.0f);
    uiScale = std::isfinite (scale) ? juce::jlimit (0.6f, 2.0f, scale) : 1.0f;
    apvts.replaceState (state);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::AudioProcessorEditor* VisorProcessor::createEditor()
{
   #if VISOR_HAS_EDITOR
    return new VisorEditor (*this);
   #else
    return new juce::GenericAudioProcessorEditor (*this);
   #endif
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VisorProcessor();
}
