#pragma once
#include "PluginProcessor.h"
#include "UI/TELookAndFeel.h"
#include "UI/Widgets.h"
#include "UI/Pages.h"
#include "UI/DrumsPage.h"
#include "UI/ThemePanel.h"

class AcidSynthAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit AcidSynthAudioProcessorEditor (AcidSynthAudioProcessor&);
    ~AcidSynthAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showPage (int index);
    void timerCallback() override;
    void showPresetMenu();
    void openTheme();
    void closeTheme();
    void applyTheme (juce::Colour body, juce::Colour ink, bool finished);
    void refreshTheme();

    AcidSynthAudioProcessor& proc;
    TELookAndFeel laf;

    // header: preset browser + sound randomiser
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, randBtn { "RANDOM SOUND" }, themeBtn { "THEME" };
    juce::TextButton presetBtn;      // the title: click to pick a preset from the category menu
    std::unique_ptr<BarWidget> randAmount;

    // performance strip: scenes, morph, macros
    juce::ToggleButton sceneA { "A" }, sceneB { "B" };
    std::unique_ptr<BarWidget> morphBar;
    std::array<std::unique_ptr<KnobWidget>, kNumMacros> macros;

    // pages
    static constexpr int kNumPages = 6;
    std::array<juce::ToggleButton, kNumPages> tabs;
    std::array<std::unique_ptr<PageBase>, kNumPages> pages;
    int currentPage = 0;

    // colour theme: the panel is an overlay inside this window
    std::unique_ptr<ThemeOverlay> themeOverlay;
    bool themeDirty = false;
    int themeTicks = 0;

    juce::Rectangle<int> headerArea, stripArea, tabArea, pageArea, morphCaption, randCaption;
    std::vector<juce::Rectangle<int>> lines;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidSynthAudioProcessorEditor)
};
