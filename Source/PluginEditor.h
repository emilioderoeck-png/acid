#pragma once
#include "PluginProcessor.h"
#include "UI/TELookAndFeel.h"
#include "UI/Widgets.h"
#include "UI/Pages.h"
#if ACID_HEARTBREAK
 #include "UI/DrumsPage.h"
#endif
#include "UI/ThemePanel.h"
#if ! ACID_HEARTBREAK
 #include "UI/Monsters.h"
 #include "UI/Stage.h"
 #include "UI/Giants.h"
 #include "UI/Cables.h"
 #include "UI/Assistant.h"
 #include "UI/Look/Front.h"
 #include "UI/Look/Picker.h"
 #include "UI/Look/Poster.h"
 #include "UI/Look/Arms.h"
#endif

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
    void dismissOwnMenus();
    void timerCallback() override;
    bool keyPressed (const juce::KeyPress&) override;
    void showPresetMenu();
    void openTheme();
    void closeTheme();
    void applyTheme (juce::Colour body, juce::Colour ink, bool finished);
#if ! ACID_HEARTBREAK
    void applyMonster (int index);
    void applyShake();              // the sound rattles the panels (whole pixels only, so text stays sharp)
    void applyLook();               // the new look takes over the pages it covers, the previous one keeps the rest
#endif
    void refreshTheme();

    AcidSynthAudioProcessor& proc;
    TELookAndFeel laf;
    std::unique_ptr<juce::TooltipWindow> tips;       // hover help, drawn inside this window

    // header: preset browser + sound randomiser
#if ACID_HEARTBREAK
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, randBtn { "RANDOM KIT" }, themeBtn { "THEME" };
#else
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, randBtn { "RANDOM SOUND" }, themeBtn { "THEME" };
#endif
#if ACID_HEARTBREAK
    juce::Image grain;                // the paper texture behind HEARTBREAK, rebuilt when the colours change
    juce::String grainKey;
#endif
    juce::TextButton undoBtn { "UNDO" }, redoBtn { "REDO" };
    juce::TextButton presetBtn;      // the title: click to pick a preset from the category menu
    std::unique_ptr<BarWidget> randAmount;

    // macro strip
    std::array<std::unique_ptr<KnobWidget>, kNumMacros> macros;

    // pages
#if ACID_HEARTBREAK
    static constexpr int kNumPages = 4;      // PADS, FILTER, MOD, FX
#else
    static constexpr int kNumPages = 5;      // OSC (with the sampler), FILTER, MOD, FX, SEQ
#endif
    std::array<juce::ToggleButton, kNumPages> tabs;
    std::array<std::unique_ptr<PageBase>, kNumPages> pages;
    int currentPage = 0;
    ElectricLayer electric;                                     // the crackle that jumps off a knob while you turn it

    // colour theme: the panel is an overlay inside this window
#if ACID_HEARTBREAK
    std::unique_ptr<ThemeOverlay> themeOverlay;
#else
    std::unique_ptr<Monsters::MonsterOverlay> themeOverlay;     // ACIDsquared: pick a monster
    Acid::Groove groove;                                        // what the sequencer (or your hands) are doing right now
    Monsters::MonsterStage stage;                               // the monster that walks, idles and dances in the macro strip
    Giants::GiantStage giants;                                  // KRAKEN, MEGALODON and OUROBOROS swim about behind the whole window
    void updateCableObstacles();
    void setupAssistant();
    void placeAssistantOnPoster();
    void syncAssistant (bool instant);
    std::vector<Assistant::Target> collectAssistantTargets();
    Assistant::Layer assistant;                                 // ASSISTANT mode: the character climbs out and plays with the controls
    Cables::CableField cables;                                  // the small characters: patch cables that light up with the notes
    int giantTick = 0, logoTick = 0;
    Monsters::Flyer flyer;                                      // the winged eyeball that follows the mouse
    juce::Image halftone;                                       // the dotted corner, rebuilt when the theme changes
    juce::String halftoneKey;
    juce::Random shakeRnd { 99 };
    bool shaking = false;
    int decoDx = 0, decoDy = 0;                                 // how far the logo and the halftone corner are knocked about
    std::unique_ptr<Look::Front> look;                          // the new look (its renderer draws on a thread of its own)
    std::unique_ptr<Look::PosterPainter> posterPainter;         // draws the loose character for the assistant (after `look`: it uses it)
    Look::Arms arms;                                            // KRAKEN's way out: only his arms come in
    unsigned posterTriggers = 0;
    float posterHit = 0;
#endif
    bool themeDirty = false;
    int themeTicks = 0;

    juce::Rectangle<int> headerArea, stripArea, tabArea, pageArea, macroHint, randCaption;
    std::vector<juce::Rectangle<int>> lines, decks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcidSynthAudioProcessorEditor)
};
