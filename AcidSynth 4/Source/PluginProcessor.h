#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <memory>
#include <vector>
#include <atomic>
#include <random>
#include "Parameters.h"
#include "DSP/EngineGlue.h"
#include "DSP/Pattern.h"
#include "DSP/Drums.h"
#include "DSP/Presets.h"
#include "DSP/Randomizer.h"

class AcidSynthAudioProcessor : public juce::AudioProcessor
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
    void randomizePattern();
    void mutatePattern();
    void randomizeSound();
    void loadPreset (int index);
    void stepPreset (int delta);
    void setEditScene (int scene);          // 0 = A, 1 = B
    int  getEditScene() const { return editScene.load(); }

    // ---- macros: the names can be edited (and come with each preset)
    juce::String getMacroName (int index) const;
    void setMacroName (int index, const juce::String& name);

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

    float getParam (int index) const { return raw[(size_t) index]->load(); }
    void  setParam (int index, float realValue);                 // notifies the host (automation / undo)
    void  beginGesture (int index);
    void  endGesture (int index);

    juce::AudioProcessorValueTreeState apvts;
    AtomicPattern pattern;
    AtomicDrumPattern drumPattern;
    AcidEngine engine;

private:
    GenSettings currentGenSettings() const;

    std::mt19937 rng { std::random_device{}() };
    std::array<std::atomic<float>*, P_COUNT> raw {};

    // the two sound scenes; the knobs always show/edit the scene selected in editScene
    std::array<std::array<std::atomic<float>, kSoundEnd>, 2> scenes;
    std::atomic<int> editScene { 0 };
    std::atomic<bool> flushRequested { false };   // set when a preset loads; the audio thread clears the old sound's tails
    int currentProgram = 0;

    mutable juce::CriticalSection nameLock;
    juce::String macroNames[kNumMacros];       // empty = "MACRO n"

    juce::AudioFormatManager formats;
    std::array<std::shared_ptr<UserSample>, kNumPads> userSamples;
    std::array<juce::String, kNumPads> userPaths;
    std::vector<std::shared_ptr<UserSample>> retiredSamples;   // the audio thread may still be reading an old one, so they are kept until shutdown
    void attachUserSamples();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidSynthAudioProcessor)
};
