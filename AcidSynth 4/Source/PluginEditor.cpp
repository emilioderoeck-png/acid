#include "PluginEditor.h"

AcidSynthAudioProcessorEditor::AcidSynthAudioProcessorEditor (AcidSynthAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    ThemeStore::load();            // the colours you left it on last time
    laf.applyColours();
    setLookAndFeel (&laf);

    // ---- header
    prevBtn.onClick = [this] { proc.stepPreset (-1); };
    nextBtn.onClick = [this] { proc.stepPreset (+1); };
    randBtn.onClick = [this] { proc.randomizeSound(); };
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);
    addAndMakeVisible (randBtn);

    themeBtn.onClick = [this] { openTheme(); };
    addAndMakeVisible (themeBtn);

    presetBtn.getProperties().set ("presetTitle", true);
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
        macros[(size_t) i] = std::make_unique<KnobWidget> (proc.apvts, (int) MACRO1 + i, proc.getMacroName (i));
        macros[(size_t) i]->makeCaptionEditable ([this, i] (const juce::String& name) { proc.setMacroName (i, name); });   // double-click to rename
        addAndMakeVisible (*macros[(size_t) i]);
    }

    // ---- pages
    pages[0] = std::make_unique<OscPage> (proc);
    pages[1] = std::make_unique<FilterPage> (proc);
    pages[2] = std::make_unique<ModPage> (proc);
    pages[3] = std::make_unique<FxPage> (proc);
    pages[4] = std::make_unique<DrumsPage> (proc);
    pages[5] = std::make_unique<SeqPage> (proc);

    const char* names[kNumPages] = { "OSC", "FILTER", "MOD", "FX", "DRUMS", "SEQ" };
    for (int i = 0; i < kNumPages; ++i)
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
    themeOverlay.reset();
    setLookAndFeel (nullptr);
}

void AcidSynthAudioProcessorEditor::showPage (int index)
{
    currentPage = index;
    for (int i = 0; i < kNumPages; ++i)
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

    // macro names change with presets and when you rename them
    for (int i = 0; i < kNumMacros; ++i)
        if (! macros[(size_t) i]->isCaptionBeingEdited())
            macros[(size_t) i]->setCaption (proc.getMacroName (i));

    pages[(size_t) currentPage]->refresh();

    // a colour wheel being dragged: refresh the whole look about ten times a second
    if (themeDirty && ++themeTicks >= 3)
        refreshTheme();
}

// ------------------------------------------------------------------ colour theme

void AcidSynthAudioProcessorEditor::openTheme()
{
    if (themeOverlay != nullptr) { closeTheme(); return; }

    themeOverlay = std::make_unique<ThemeOverlay>();
    themeOverlay->panel.showColours (TE::orange, TE::indigo);
    themeOverlay->panel.onTheme = [this] (juce::Colour body, juce::Colour ink, bool finished) { applyTheme (body, ink, finished); };
    themeOverlay->onClose = [safe = juce::Component::SafePointer<AcidSynthAudioProcessorEditor> (this)]
    {
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeTheme(); });
    };
    addAndMakeVisible (*themeOverlay);
    themeOverlay->setBounds (getLocalBounds());
    themeOverlay->toFront (false);
}

void AcidSynthAudioProcessorEditor::closeTheme()
{
    if (themeDirty) refreshTheme();
    themeOverlay.reset();
    repaint();
}

void AcidSynthAudioProcessorEditor::applyTheme (juce::Colour body, juce::Colour ink, bool finished)
{
    TE::setTheme (body, ink);
    laf.applyColours();
    themeDirty = true;
    repaint();                      // cheap and immediate: everything drawn in paint() follows at once
    if (finished)
    {
        ThemeStore::save();         // remembered for the next time the plugin opens
        refreshTheme();
    }
}

// the stock controls cache a few colours (slider read-outs, captions): tell them the look changed
void AcidSynthAudioProcessorEditor::refreshTheme()
{
    themeDirty = false;
    themeTicks = 0;
    sendLookAndFeelChange();
    Widgets::refreshCaptions (*this);
    repaint();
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
                        [safe = juce::Component::SafePointer<AcidSynthAudioProcessorEditor> (this)] (int result)
                        {
                            if (result > 0 && safe != nullptr)
                                safe->proc.loadPreset (result - 1);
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
        h.removeFromLeft (250);                                  // logo + title are painted
        prevBtn.setBounds (h.removeFromLeft (34).reduced (0, 5));
        presetBtn.setBounds (h.removeFromLeft (214).reduced (0, 5));
        nextBtn.setBounds (h.removeFromLeft (34).reduced (0, 5));
        h.removeFromLeft (14);
        randBtn.setBounds (h.removeFromLeft (138).reduced (0, 5));
        h.removeFromLeft (8);
        randCaption = h.removeFromLeft (28);
        randAmount->setBounds (h.removeFromLeft (104).reduced (0, 8));
        h.removeFromLeft (10);
        themeBtn.setBounds (h.removeFromLeft (84).reduced (0, 5));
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

    if (themeOverlay != nullptr)
        themeOverlay->setBounds (getLocalBounds());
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
