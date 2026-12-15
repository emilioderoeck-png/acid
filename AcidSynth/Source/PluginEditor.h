#pragma once
#include "PluginProcessor.h"
#include "UI/TELookAndFeel.h"

class AcidSynthAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit AcidSynthAudioProcessorEditor (AcidSynthAudioProcessor&);
    ~AcidSynthAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label caption;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };

    struct Choice
    {
        juce::ComboBox box;
        juce::Label caption;
        std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    };

    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<APVTS::ButtonAttachment> attachment;
    };

    struct StepColumn
    {
        juce::Slider offset { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
        juce::ToggleButton gate, accent, slide, tie;
    };

    void setupKnob (Knob&, const juce::String& text, const char* paramID);
    void setupChoice (Choice&, const juce::String& text, const char* paramID);
    void setupToggle (Toggle&, const juce::String& text, const char* paramID);
    void setupStepColumn (int index);

    void placeKnob (Knob&, juce::Rectangle<int>);
    void placeChoice (Choice&, juce::Rectangle<int>);
    void addLine (juce::Rectangle<int>& area);

    void writeStep (int index);
    void syncFromPattern();
    void timerCallback() override;

    AcidSynthAudioProcessor& proc;
    TELookAndFeel laf;

    // voice
    Choice waveform;
    Knob tune, cutoff, resonance, envMod, decay, accent, glide, drive, level;

    // sequencer
    Toggle seqOn, seqLatch, seqRetrig;
    Choice seqRate;
    Knob seqLength, seqSwing, seqGate;

    // generator
    Knob genDensity, genAccent, genSlide;
    Choice genScale, genRange;
    juce::TextButton randomBtn { "RANDOM" }, mutateBtn { "MUTATE" };

    // pattern grid
    std::array<StepColumn, kNumSteps> columns;
    std::array<juce::Rectangle<int>, kNumSteps> ledBounds;
    juce::Rectangle<int> ledStrip;

    // layout rectangles used by paint()
    juce::Rectangle<int> headerArea, voiceCaption, seqCaption, genCaption, patternCaption;
    std::vector<juce::Rectangle<int>> lines;

    std::atomic<float>* lengthParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidSynthAudioProcessorEditor)
};
