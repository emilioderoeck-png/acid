#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>
#include "DSP/VisorEngine.h"
#include "DSP/VisorPresets.h"
#include "Parameters.h"

class VisorProcessor : public juce::AudioProcessor
{
public:
    VisorProcessor();
    ~VisorProcessor() override = default;

    // ---- interface used by the editor ----
    juce::AudioProcessorValueTreeState apvts;   // ids = VisorParams field names; pads padRoot1..4, padType1..4
    VisorMeters& meters()                       { return engine->meters; }
    int  currentPreset() const                  { return presetIndex.load(); }
    void loadPreset (int index);                // sound params only; never notes, inDb or mix
    bool presetModified() const;
    void resetKeyDetection()                    { keyResetPending.store (true); }
    static constexpr bool isKeys = (VISOR_KEYS != 0);
    float uiScale = 1.0f;                       // saved with the state

    // ---- juce::AudioProcessor ----
    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override             { return true; }
    const juce::String getName() const override;
    bool acceptsMidi() const override           { return isKeys; }
    bool producesMidi() const override          { return false; }
    bool isMidiEffect() const override          { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override               { return numVisorPresets; }
    int getCurrentProgram() override            { return currentPreset(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    struct Transport { bool playing = false; double ppq = 0.0, bpm = 120.0, beatsPerBar = 4.0; };

    static BusesProperties makeBuses();
    void handleMidi (const juce::MidiMessage&);
    void releaseAllNotes();
    Transport readTransport() const;
    void pickInput (juce::AudioBuffer<float>&, int start, int num);
    void renderSlice (juce::AudioBuffer<float>&, int start, int num, const Transport&);

    std::unique_ptr<VisorEngine> engine = std::make_unique<VisorEngine>();
    visorparams::Reader reader;
    std::atomic<int> presetIndex { 0 };
    std::atomic<bool> keyResetPending { false };

    juce::CriticalSection stateLock;            // presets and state (never taken on the audio thread)
    juce::AudioBuffer<float> inScratch, outScratch;   // 2 channels
    int maxSlice = 0;
    double sr = 44100.0;

    // note state (audio thread)
    bool keyDown[128] {}, sustained[128] {};
    bool pedal = false;
    bool sideChainActive = false;
    int sideChainHold = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisorProcessor)
};
