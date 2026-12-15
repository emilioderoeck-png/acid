#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <random>
#include "Parameters.h"
#include "DSP/AcidEngine.h"
#include "DSP/Pattern.h"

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
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // called from the editor (message thread)
    void randomizePattern();
    void mutatePattern();

    juce::AudioProcessorValueTreeState apvts;
    AtomicPattern pattern;
    AcidEngine engine;

private:
    GenSettings currentGenSettings() const;

    std::mt19937 rng { std::random_device{}() };

    std::atomic<float>* pWaveform = nullptr;  std::atomic<float>* pTuning = nullptr;
    std::atomic<float>* pCutoff = nullptr;    std::atomic<float>* pResonance = nullptr;
    std::atomic<float>* pEnvMod = nullptr;    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pAccent = nullptr;    std::atomic<float>* pGlide = nullptr;
    std::atomic<float>* pDrive = nullptr;     std::atomic<float>* pVolume = nullptr;
    std::atomic<float>* pSeqOn = nullptr;     std::atomic<float>* pSeqLatch = nullptr;
    std::atomic<float>* pSeqRetrig = nullptr; std::atomic<float>* pSeqLength = nullptr;
    std::atomic<float>* pSeqRate = nullptr;   std::atomic<float>* pSeqSwing = nullptr;
    std::atomic<float>* pSeqGate = nullptr;
    std::atomic<float>* pGenDensity = nullptr; std::atomic<float>* pGenAccent = nullptr;
    std::atomic<float>* pGenSlide = nullptr;   std::atomic<float>* pGenScale = nullptr;
    std::atomic<float>* pGenRange = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidSynthAudioProcessor)
};
