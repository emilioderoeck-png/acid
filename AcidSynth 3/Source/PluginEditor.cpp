#include "PluginEditor.h"

AcidSynthAudioProcessorEditor::AcidSynthAudioProcessorEditor (AcidSynthAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);

    // ---- header
    prevBtn.onClick = [this] { proc.stepPreset (-1); };
    nextBtn.onClick = [this] { proc.stepPreset (+1); };
    randBtn.onClick = [this] { proc.randomizeSound(); };
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);
    addAndMakeVisible (randBtn);

    presetBtn.getProperties().set ("presetTitle", true);
    presetBtn.setColour (juce::TextButton::textColourOffId, TE::onPanel);
    presetBtn.setColour (juce::TextButton::textColourOnId, TE::onPanel);
    presetBtn.setTooltip ("Click to choose a preset");
    presetBtn.onClick = [this] { showPresetMenu(); };
    addAndMakeVisible (presetBtn);

    randAmount = std::make_unique<BarWidget> (proc.apvts, (int) RAND_AMT, 44);
    addAndMakeVisible (*randAmount);

    // ---- scenes + morph + macros
    sceneA.setRadioGroupId (1002);
    sceneB.setRadioGroupId (1002);
    sceneA.setClickingTogglesState (true);
    sceneB.setClickingTogglesState (true);
    sceneA.onClick = [this] { if (sceneA.getToggleState()) proc.setEditScene (0); };
    sceneB.onClick = [this] { if (sceneB.getToggleState()) proc.setEditScene (1); };
    addAndMakeVisible (sceneA);
    addAndMakeVisible (sceneB);

    morphBar = std::make_unique<BarWidget> (proc.apvts, (int) MORPH, 44);
    addAndMakeVisible (*morphBar);

    for (int i = 0; i < kNumMacros; ++i)
    {
        macros[(size_t) i] = std::make_unique<KnobWidget> (proc.apvts, (int) MACRO1 + i, "MACRO " + juce::String (i + 1));
        addAndMakeVisible (*macros[(size_t) i]);
    }

    // ---- pages
    pages[0] = std::make_unique<OscPage> (proc);
    pages[1] = std::make_unique<FilterPage> (proc);
    pages[2] = std::make_unique<ModPage> (proc);
    pages[3] = std::make_unique<FxPage> (proc);
    pages[4] = std::make_unique<SeqPage> (proc);

    const char* names[5] = { "OSC", "FILTER", "MOD", "FX", "SEQ" };
    for (int i = 0; i < 5; ++i)
    {
        addChildComponent (*pages[(size_t) i]);

        auto& t = tabs[(size_t) i];
        t.setButtonText (names[i]);
        t.getProperties().set ("tab", true);
        t.setRadioGroupId (1001);
        t.setClickingTogglesState (true);
        t.onClick = [this, i] { if (tabs[(size_t) i].getToggleState()) showPage (i); };
        addAndMakeVisible (t);
    }
    tabs[0].setToggleState (true, juce::dontSendNotification);

    setResizable (false, false);
    setSize (980, 740);
    showPage (0);
    startTimerHz (30);
}

AcidSynthAudioProcessorEditor::~AcidSynthAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AcidSynthAudioProcessorEditor::showPage (int index)
{
    currentPage = index;
    for (int i = 0; i < 5; ++i)
        pages[(size_t) i]->setVisible (i == index);
    pages[(size_t) index]->refresh();
}

void AcidSynthAudioProcessorEditor::timerCallback()
{
    const bool editingB = proc.getEditScene() == 1;
    sceneA.setToggleState (! editingB, juce::dontSendNotification);
    sceneB.setToggleState (editingB,   juce::dontSendNotification);

    const auto title = proc.getProgramName (proc.getCurrentProgram());
    if (presetBtn.getButtonText() != title)
        presetBtn.setButtonText (title);
    pages[(size_t) currentPage]->refresh();
}

// ------------------------------------------------------------------ preset menu: one submenu per category

void AcidSynthAudioProcessorEditor::showPresetMenu()
{
    const auto& presets = factoryPresets();
    const int current = proc.getCurrentProgram();

    juce::PopupMenu menu;
    for (const auto& cat : presetCategories())
    {
        juce::PopupMenu sub;
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].category == cat)
                sub.addItem ((int) i + 1, presets[i].name, true, (int) i == current);

        // INIT is a category of one: show it as a plain item
        if (cat == "INIT")
            menu.addItem (1, "INIT", true, current == 0);
        else
            menu.addSubMenu (cat, sub);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (presetBtn.getWidth()),
                        [this] (int result)
                        {
                            if (result > 0)
                                proc.loadPreset (result - 1);
                        });
}

// ------------------------------------------------------------------ layout

void AcidSynthAudioProcessorEditor::resized()
{
    lines.clear();
    auto area = getLocalBounds().reduced (24, 18);

    // ---- header row
    headerArea = area.removeFromTop (40);
    {
        auto h = headerArea;
        h.removeFromLeft (270);                                  // logo + title are painted
        prevBtn.setBounds (h.removeFromLeft (34).reduced (0, 5));
        presetBtn.setBounds (h.removeFromLeft (230).reduced (0, 5));
        nextBtn.setBounds (h.removeFromLeft (34).reduced (0, 5));
        h.removeFromLeft (24);
        randBtn.setBounds (h.removeFromLeft (150).reduced (0, 5));
        h.removeFromLeft (14);
        randCaption = h.removeFromLeft (30);
        randAmount->setBounds (h.removeFromLeft (150).reduced (0, 8));
    }
    area.removeFromTop (6);
    lines.push_back (area.removeFromTop (1));
    area.removeFromTop (8);

    // ---- performance strip: scenes, morph, macros
    stripArea = area.removeFromTop (100);
    {
        auto s = stripArea;
        auto keys = s.removeFromLeft (110);
        keys.removeFromTop (22);
        sceneA.setBounds (keys.removeFromLeft (52).withHeight (40).reduced (2));
        sceneB.setBounds (keys.removeFromLeft (52).withHeight (40).reduced (2));

        s.removeFromLeft (14);
        auto morph = s.removeFromLeft (330);
        morphCaption = morph.removeFromTop (22);
        morphBar->setBounds (morph.removeFromTop (40).reduced (0, 8));

        // macros on the right
        auto m = s.removeFromRight (4 * 88);
        for (int i = 0; i < kNumMacros; ++i)
            macros[(size_t) i]->setBounds (m.removeFromLeft (88));
    }
    area.removeFromTop (4);
    lines.push_back (area.removeFromTop (1));
    area.removeFromTop (4);

    // ---- tabs
    tabArea = area.removeFromTop (30);
    {
        auto t = tabArea;
        for (auto& tab : tabs)
            tab.setBounds (t.removeFromLeft (92));
    }
    area.removeFromTop (6);

    // ---- page
    pageArea = area;
    for (auto& page : pages)
        page->setBounds (pageArea);
}

// ------------------------------------------------------------------ painting

void AcidSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (TE::bg);

    // logo: indigo square, name, subtitle
    {
        auto h = headerArea;
        auto logo = h.removeFromLeft (30).withSizeKeepingCentre (18, 18).toFloat();
        g.setColour (TE::accent);
        g.fillRoundedRectangle (logo, 3.0f);

        g.setColour (TE::num);
        g.setFont (TE::mono (18.0f, true));
        g.drawText ("ACID", h.removeFromLeft (70), juce::Justification::centredLeft, false);

        g.setColour (TE::grey);
        g.setFont (TE::mono (9.0f, true));
        g.drawText ("3 OSC / FM / UNISON", h.removeFromLeft (150).withTrimmedTop (2), juce::Justification::centredLeft, false);
    }

    g.setColour (TE::grey);
    g.setFont (TE::mono (10.0f, true));
    g.drawText ("AMT", randCaption, juce::Justification::centredRight, false);

    g.setColour (TE::line);
    for (const auto& l : lines)
        g.fillRect (l);

    // performance strip captions
    {
        auto s = stripArea;
        g.setColour (TE::grey);
        g.setFont (TE::mono (10.0f, true));
        g.drawText ("EDITING SCENE", s.removeFromLeft (120).removeFromTop (20), juce::Justification::centredLeft, false);
        g.drawText ("MORPH   A  >  B", morphCaption, juce::Justification::centredLeft, false);
    }
}
