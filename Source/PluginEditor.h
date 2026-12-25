#pragma once
#include "PluginProcessor.h"
#include <memory>

class VisorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VisorEditor(VisorProcessor&);
    ~VisorEditor() override;

    void openPresetBrowser(bool shouldOpen);
    void showDetails(bool shouldShow);
    void tick(double seconds);   // advances animation without a timer, for screenshots

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VisorEditor)
};
