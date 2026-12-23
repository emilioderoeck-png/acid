#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <memory>
#include <vector>
#include <atomic>
#include <random>
#include <thread>
#include "Parameters.h"
#include "DSP/ChangeGate.h"
#include "DSP/Presets.h"
#if ACID_HEARTBREAK
 #include "DSP/HbEngine.h"          // HEARTBREAK: the drum machine and its bus effects
 #include "DSP/HbRandomizer.h"
#else
 #include "DSP/EngineGlue.h"        // ACIDsquared: the acid synth
 #include "DSP/Pattern.h"
 #include "DSP/Randomizer.h"
#endif

#if ! ACID_HEARTBREAK
// Builds the sampler's sound library (about half a second) on a thread of its own, so neither opening the plugin nor the
// audio thread has to wait for it. Shared by every instance in the process; the last one to go waits for the thread, so
// the host never unloads the plugin under it.
struct DrumLibraryLoader
{
    DrumLibraryLoader()  { if (DrumLibrary::ready() == nullptr) thread = std::thread ([] { DrumLibrary::get(); }); }
    ~DrumLibraryLoader() { if (thread.joinable()) thread.join(); }
    std::thread thread;
};
#endif

class AcidSynthAudioProcessor : public juce::AudioProcessor,
                                private juce::AudioProcessorParameter::Listener
{
public:
    AcidSynthAudioProcessor();
    ~AcidSynthAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    // factory presets show up in the host's preset menu
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- called from the editor (message thread)
    void randomizeSound();
    void loadPreset (int index);
    void stepPreset (int delta);

    // ---- undo / redo (message thread). One step is one knob gesture, one random sound, one preset load, one pattern edit.
    // Call pushUndo() just BEFORE a change you make yourself; a key lets quick repeated edits of the same thing count as one step.
    void pushUndo (int coalesceKey = -1);
    void beginUndoBatch();                               // everything until endUndoBatch() is a single step (gestures inside it add no more)
    void endUndoBatch();
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;

    // ---- macros: the names can be edited (and come with each preset)
    juce::String getMacroName (int index) const;
    void setMacroName (int index, const juce::String& name);

#if ACID_HEARTBREAK
    // ---- drum machine / sampler (message thread)
    void triggerPad (int pad);                          // audition a pad
    void randomizeDrums();
    void randomizeDrumLane (int pad);
    void clearDrums();
    bool loadUserSample (int pad, const juce::File& file);   // load a wav/aiff/flac/mp3 into a pad
    void clearUserSample (int pad);
    bool hasUserSample (int pad) const;
    juce::String getPadSoundName (int pad) const;       // library name or the loaded file's name
    int  getDrumStepPlaying (int pad) const { return engine.getDrums().uiStep (pad); }
    float getPadFlash (int pad) const { return engine.getDrums().uiPadFlash (pad); }
    const UserSample* getUserSample (int pad) const { return pad >= 0 && pad < kNumPads ? userSamples[(size_t) pad].get() : nullptr; }
    float getHostBpm() const { return hostBpm.load(); }      // the tempo the host last told us (0 when it does not say): the stems are rendered at it
#else
    // ---- step sequencer
    void randomizePattern();            // a new pattern, the same in every bar
    void mutatePattern();               // varies the bar you are looking at
    void clearPattern();                // empties the bar you are looking at
    void editStep (int bar, int step, const Step& s);        // one step of one bar (keeps the bars after the loop in step)
    void copyBarToAll (int bar);
    int  getViewBar() const { return viewBar.load(); }

    // ---- what the editor's monster dances to (written by the audio thread, read by the editor ~30 times a second)
    float    takeUiPeak()   { return uiPeak.exchange (0.0f); }       // the loudest sample since the last call
    unsigned getUiNotes() const { return uiNotes.load(); }           // counts every note played from the keyboard
#if ! ACID_HEARTBREAK
    unsigned getUiTriggers() const { return engine.uiTriggers.load(); }   // every note that sounds, keyboard or sequencer
    int      getUiNote() const { return engine.uiNote.load(); }           // the pitch of the last one
    float    getUiVel() const { return engine.uiVel.load(); }             // and how hard it was played (0..1)
#endif
    float    getUiBpm()   const { return uiBpm.load(); }             // 0 when the host does not say
    void setViewBar (int bar) { viewBar.store (juce::jlimit (0, kMaxBars - 1, bar)); }
    int  getBars() const { return 1 << juce::jlimit (0, 3, juce::roundToInt (getParam (SEQ_BARS))); }

    // ---- the sampler source that sits beside the oscillators: one sample, played from the keyboard or the sequencer
    bool loadSynthSample (const juce::File& file);
    void clearSynthSample();
    bool hasSynthSample() const { return synthSample != nullptr; }
    juce::String getSynthSampleName() const;            // the loaded file's name, or "NO FILE"
    const UserSample* getSynthSampleData() const { return synthSample.get(); }
#endif

    float getParam (int index) const { return raw[(size_t) index]->load(); }
    void  setParam (int index, float realValue);                 // notifies the host (automation / undo)
    void  beginGesture (int index);
    void  endGesture (int index);

    juce::AudioProcessorValueTreeState apvts;
#if ACID_HEARTBREAK
    AtomicDrumPattern drumPattern;
    HbEngine engine;
#else
    AtomicPattern pattern;
    AcidEngine engine;
#endif

private:
#if ! ACID_HEARTBREAK
    GenSettings currentGenSettings() const;
    std::atomic<int> viewBar { 0 };
    std::atomic<float> uiPeak { 0.0f };
    std::atomic<unsigned> uiNotes { 0 };
    std::atomic<float> uiBpm { 0.0f };
#endif

    // undo: whole snapshots of the parameters, the names and the pattern
    struct UndoState
    {
        std::array<float, P_COUNT> params {};
        std::array<juce::String, kNumMacros> names;
        int program = 0;
#if ACID_HEARTBREAK
        DrumPatternData drums;
#else
        std::array<Step, kMaxSteps> steps {};
#endif
    };
    UndoState captureUndo() const;
    void applyUndo (const UndoState& s);
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override;
    mutable juce::CriticalSection undoLock;
    std::vector<UndoState> undoStack, redoStack;
    std::atomic<int> undoSuppress { 0 };
#if ACID_HEARTBREAK
    std::atomic<float> hostBpm { 0.0f };
#endif
    int lastUndoKey = -1;
    juce::int64 lastUndoMs = 0;

    std::mt19937 rng { std::random_device{}() };
    std::array<std::atomic<float>*, P_COUNT> raw {};

    // A whole new sound goes in behind the gate: the audio thread keeps playing the old settings until all of it is in,
    // fades out, clears the old sound's tails, and fades the new one in. Make one of these around any bulk change.
    class SoundChange
    {
    public:
        SoundChange (AcidSynthAudioProcessor&, bool alwaysClean = false);
        ~SoundChange();
    private:
        AcidSynthAudioProcessor& proc;
        const bool always;
        std::array<float, P_COUNT> before {};
        JUCE_DECLARE_NON_COPYABLE (SoundChange)
    };
    ChangeGate gate;

    // ---- audio thread
    void readSettings (int numSamples);
    void switchSettings();                                // the new settings become the ones being played
    // the sequence switches with the sound, so the engine plays a copy of its own (the editor keeps editing the shared one)
#if ACID_HEARTBREAK
    using Sequence = DrumPatternData;
    AtomicDrumPattern playingSequence;
    Sequence readSequence() const { return drumPattern.snapshot(); }
    void playSequence (const Sequence& s) { playingSequence.assign (s); }
#else
    using Sequence = std::array<Step, kMaxSteps>;
    AtomicPattern playingSequence;
    Sequence readSequence() const { Sequence s; for (int i = 0; i < kMaxSteps; ++i) s[(size_t) i] = pattern.get (i); return s; }
    void playSequence (const Sequence& s) { for (int i = 0; i < kMaxSteps; ++i) playingSequence.set (i, s[(size_t) i]); }
#endif
    Sequence upNextSequence {};
    bool settled = true;                                  // this block plays the current settings: no change under way
    std::array<float, P_COUNT> playing {}, upNext {};     // what is being played, and what will be once the old sound has faded
    uint32_t cleanDone = 0, cleanNext = 0;
    CleanSwitch cleanSwitch;
    double playingRate = 44100.0;                         // as given to prepareToPlay
    long long heldSamples = 0;                            // how long the gate has been shut
    int quietSamples = 1 << 30;                           // how long the output has been silent
    static constexpr int kMaxWaitingEvents = 128;
    std::array<std::array<juce::uint8, 3>, kMaxWaitingEvents> waiting {};   // MIDI that arrived during a fade-out
    int numWaiting = 0;
    void handleMidi (const juce::MidiMessage&);
#if ! ACID_HEARTBREAK
    juce::SharedResourcePointer<DrumLibraryLoader> libraryLoader;
#endif
    int currentProgram = 0;

    mutable juce::CriticalSection nameLock;
    juce::String macroNames[kNumMacros];       // empty = "MACRO n"

    juce::AudioFormatManager formats;
    std::vector<std::shared_ptr<UserSample>> retiredSamples;   // the audio thread may still be reading an old one, so they are kept until shutdown
    std::shared_ptr<UserSample> readSample (const juce::File& file);
#if ACID_HEARTBREAK
    std::array<std::shared_ptr<UserSample>, kNumPads> userSamples;
    std::array<juce::String, kNumPads> userPaths;
    void attachUserSamples();
#else
    std::shared_ptr<UserSample> synthSample;
    juce::String synthSamplePath;
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidSynthAudioProcessor)
};
