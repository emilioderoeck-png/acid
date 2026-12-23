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

#if ! ACID_HEARTBREAK
    stage.setTheme (TE::monster);
    stage.onClick = [this] { openTheme(); };
    addAndMakeVisible (stage);
#endif

    undoBtn.onClick = [this] { proc.undo(); pages[(size_t) currentPage]->refresh(); };
    redoBtn.onClick = [this] { proc.redo(); pages[(size_t) currentPage]->refresh(); };
    addAndMakeVisible (undoBtn);
    addAndMakeVisible (redoBtn);
    setWantsKeyboardFocus (true);

    presetBtn.getProperties().set ("presetTitle", true);
    presetBtn.onClick = [this] { showPresetMenu(); };
    addAndMakeVisible (presetBtn);

    randAmount = std::make_unique<BarWidget> (proc.apvts, (int) RAND_AMT, 44);
    addAndMakeVisible (*randAmount);

    // ---- macros
    for (int i = 0; i < kNumMacros; ++i)
    {
        macros[(size_t) i] = std::make_unique<KnobWidget> (proc.apvts, (int) MACRO1 + i, proc.getMacroName (i));
        macros[(size_t) i]->makeCaptionEditable ([this, i] (const juce::String& name) { proc.setMacroName (i, name); });   // double-click to rename
        addAndMakeVisible (*macros[(size_t) i]);
    }

    // ---- pages
#if ACID_HEARTBREAK
    pages[0] = std::make_unique<DrumsPage> (proc);
    pages[1] = std::make_unique<FilterPage> (proc);
    pages[2] = std::make_unique<ModPage> (proc);
    pages[3] = std::make_unique<FxPage> (proc);
    const char* names[kNumPages] = { "PADS", "FILTER", "MOD", "FX" };
#else
    pages[0] = std::make_unique<OscPage> (proc);
    pages[1] = std::make_unique<FilterPage> (proc);
    pages[2] = std::make_unique<ModPage> (proc);
    pages[3] = std::make_unique<FxPage> (proc);
    pages[4] = std::make_unique<SeqPage> (proc);
    const char* names[kNumPages] = { "OSC + SAMPLER", "FILTER", "MOD", "FX", "SEQ" };
#endif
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

    addAndMakeVisible (electric);                   // over the pages, under the critters

#if ! ACID_HEARTBREAK
    giants.setTheme (TE::monster);
    cables.setTheme (TE::monster);
    giants.setBackground (TE::background);
    setupAssistant();
    addAndMakeVisible (assistant);                  // over the controls, under the critters
    addAndMakeVisible (arms);
    flyer.setTheme (TE::monster);                   // added last, so it flies over everything and never takes a click
    addAndMakeVisible (flyer);
    flyer.setVisible (TE::flyer);
#endif

    if (TE::pixelUi)
    {
        tips = std::make_unique<juce::TooltipWindow> (this, 600);       // the editor is its parent: never a window of its own
        prevBtn.setTooltip ("The previous preset.");
        nextBtn.setTooltip ("The next preset.");
        presetBtn.setTooltip ("Pick a sound by category.");
        randBtn.setTooltip ("A new random sound. AMT sets how far it strays.");
        themeBtn.setTooltip ("Pick your character.");
        undoBtn.setTooltip ("Take back the last change.");
        redoBtn.setTooltip ("Put it back again.");
    }

#if ! ACID_HEARTBREAK
    if (Look::kNewLook)
    {
        std::vector<juce::ToggleButton*> tabPointers;
        for (auto& t : tabs) tabPointers.push_back (&t);
        std::vector<KnobWidget*> macroPointers;
        for (auto& m : macros) macroPointers.push_back (m.get());
        look = std::make_unique<Look::Front> (Look::Front::Shared { *this, proc, prevBtn, nextBtn, presetBtn, randBtn, themeBtn, undoBtn, redoBtn, *randAmount, tabPointers, macroPointers });
        addChildComponent (*look);
        posterPainter = std::make_unique<Look::PosterPainter> (*look);
    }
#endif

    setResizable (false, false);
    setSize (980, 740);
    showPage (0);
    // every control was built before it could see our look-and-feel (the value boxes under the knobs copy their colours when
    // they are made): tell them all now, so the first paint is right in every theme
    refreshTheme();
#if ! ACID_HEARTBREAK
    syncAssistant (true);                           // (the window was closed and reopened with ASSISTANT on: it is already out)
#endif
    startTimerHz (30);
}

AcidSynthAudioProcessorEditor::~AcidSynthAudioProcessorEditor()
{
    stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();       // nothing may stay open on a window that is going away
#if ! ACID_HEARTBREAK
    arms.restoreNow();
    assistant.restoreNow();                         // the knobs it turned go back
    assistant.setPoster (nullptr);
#endif
    themeOverlay.reset();
    setLookAndFeel (nullptr);
#if ! ACID_HEARTBREAK
    look.reset();                                   // waits for the render thread
#endif
}

// close a menu of this window (not another instance's) before what it belongs to is hidden or covered. Our menus are
// children of the editor, and an open one is modal.
void AcidSynthAudioProcessorEditor::dismissOwnMenus()
{
    for (auto* c : getChildren())
        if (c->isCurrentlyModal (false))
        {
            juce::PopupMenu::dismissAllActiveMenus();
            return;
        }
}

void AcidSynthAudioProcessorEditor::showPage (int index)
{
    dismissOwnMenus();
    currentPage = index;
    for (int i = 0; i < kNumPages; ++i)
        pages[(size_t) i]->setVisible (i == index);
    pages[(size_t) index]->refresh();
#if ! ACID_HEARTBREAK
    updateCableObstacles();
    assistant.pageChanged();
    arms.pageChanged();
    applyLook();
#endif
}

#if ! ACID_HEARTBREAK
// ASSISTANT: the hooks that let the character find the controls and move them through the parameters
void AcidSynthAudioProcessorEditor::setupAssistant()
{
    assistant.getNorm = [this] (int i) { auto* p = proc.apvts.getParameter (kSpecs[i].id); return p != nullptr ? p->getValue() : 0.0f; };
    assistant.getReal = [this] (int i) { return proc.getParam (i); };
    assistant.setNorm = [this] (int i, float v)
    {
        if (auto* p = proc.apvts.getParameter (kSpecs[i].id)) p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
    };
    assistant.gesture = [this] (int i, bool begin) { if (begin) proc.beginGesture (i); else proc.endGesture (i); };
    assistant.textOf = [this] (int i, float v)
    {
        auto* p = proc.apvts.getParameter (kSpecs[i].id);
        return juce::String (kSpecs[i].name).toUpperCase() + "  " + (p != nullptr ? p->getText (v, 14) : juce::String());
    };
    assistant.clickTab = [this] (int i)
    {
        if (i < 0 || i >= kNumPages) return;
        tabs[(size_t) i].setToggleState (true, juce::dontSendNotification);
        showPage (i);
    };
    assistant.onAway = [this] (bool away) { stage.setAway (away); };
    assistant.onPlace = [this] (float x, int face) { stage.placeMonster (x, face); };
    assistant.monsterX = [this] { return stage.getMonsterX(); };
    assistant.monsterFacing = [this] { return stage.getMonsterFacing(); };
    assistant.onHome = [this] { TE::assistant = false; if (themeOverlay != nullptr) themeOverlay->repaint(); };      // dropped back in his room
    assistant.findTargets = [this] { return collectAssistantTargets(); };
    assistant.logoBounds = [this]
    {
        if (look != nullptr && look->active()) return juce::Rectangle<int> (16, 10, 190, 60);
        const auto area = headerArea.withWidth (128);                          // (the neon sign is painted in the first 128 px of the header)
        return juce::Rectangle<int> (106, 37).withCentre (area.getCentre()).withX (area.getX() + 4);
    };
    assistant.batch = [this] (bool begin) { if (begin) proc.beginUndoBatch(); else proc.endUndoBatch(); };
    assistant.setTheme (TE::monster);

    arms.findTargets = assistant.findTargets;
    arms.getNorm = assistant.getNorm;
    arms.getReal = assistant.getReal;
    arms.setNorm = assistant.setNorm;
    arms.gesture = assistant.gesture;
}

// in the new look he lives on the poster: the hole is where the big head was, and everything else is where it is drawn now
void AcidSynthAudioProcessorEditor::placeAssistantOnPoster()
{
    if (look == nullptr || ! look->active() || posterPainter == nullptr) return;
    assistant.setBounds (getLocalBounds());
    assistant.setStageRect ({ 429, 20, 224, 230 });
    std::vector<juce::Rectangle<int>> tr;
    for (auto& t : tabs) tr.push_back (t.getBounds());
    assistant.setTabRects (std::move (tr));
    assistant.setPoster (posterPainter.get());
    assistant.setVisible (true);
    assistant.toFront (false);
    assistant.pageChanged();
}

void AcidSynthAudioProcessorEditor::syncAssistant (bool instant)
{
    assistant.setWanted (TE::assistant && TE::monster < Monsters::kFirstGiant, instant);
    arms.setWanted (TE::assistant && TE::monster == Monsters::kFirstGiant && look != nullptr && look->active());     // KRAKEN
}

// every knob, slider and button on the page that is showing (and the macros): where they are and where a hand goes
std::vector<Assistant::Target> AcidSynthAudioProcessorEditor::collectAssistantTargets()
{
    std::vector<Assistant::Target> out;
    const auto inside = getLocalBounds().reduced (30, 60);
    const bool poster = look != nullptr && look->active();
    auto add = [&] (juce::Rectangle<int> b, int param, int kind, juce::Point<int> aim)
    {
        if (param < 0 || b.getWidth() < 12 || b.getHeight() < 12 || ! inside.contains (aim)) return;
        out.push_back ({ b, aim, param, kind });
    };
    auto consider = [&] (juce::Component* c, juce::Rectangle<int> b)
    {
        if (auto* k = dynamic_cast<KnobWidget*> (c))   { add (b, k->getParamIndex(), Assistant::kKnob, { b.getCentreX(), b.getY() + 14 + (b.getHeight() - 14 - 16) / 2 }); return true; }
        if (auto* m = dynamic_cast<MiniKnob*> (c))     { add (b, m->getParamIndex(), Assistant::kKnob, b.getCentre()); return true; }
        if (auto* t = dynamic_cast<ToggleWidget*> (c)) { add (b, t->getParamIndex(), Assistant::kToggle, b.getCentre()); return true; }
        if (auto* r = dynamic_cast<BarWidget*> (c))    { add (b, r->getParamIndex(), Assistant::kBar, { b.getX() + juce::jmax (10, (b.getWidth() - 50) / 2), b.getCentreY() }); return true; }
        return false;
    };
    for (auto& m : macros)
        if (m != nullptr && m->isVisible()) consider (m.get(), m->getBounds());

    if (poster)                                                     // the new look's own controls
    {
        for (auto* c : look->controlList())
        {
            if (c == nullptr || ! c->isVisible()) continue;
            const auto b = c->getBounds();
            const auto param = (int) c->getProperties().getWithDefault ("param", -1);
            const auto toggle = (int) c->getProperties().getWithDefault ("switchParam", -1);
            if (param >= 0)                                             // (a knob sits at the top of its control, or at its left)
            {
                const bool bar = b.getWidth() > 180 || dynamic_cast<Look::AmountBar*> (c) != nullptr;
                const bool side = b.getWidth() * 5 > b.getHeight() * 8;
                add (b, param, Assistant::kKnob, bar ? b.getCentre() : side ? juce::Point<int> (b.getX() + b.getHeight() / 2, b.getCentreY())
                                                                              : juce::Point<int> (b.getCentreX(), b.getY() + juce::jmin (b.getWidth(), b.getHeight()) / 2));
            }
            if (toggle >= 0) add (b, toggle, Assistant::kToggle, b.getCentre());
        }
        return out;
    }

    std::function<void (juce::Component&)> walk = [&] (juce::Component& parent)
    {
        for (auto* c : parent.getChildren())
        {
            if (c == nullptr || ! c->isVisible()) continue;
            const auto b = getLocalArea (&parent, c->getBounds());
            if (! consider (c, b)) walk (*c);
        }
    };
    walk (*pages[(size_t) currentPage]);
    return out;
}

// the patch cables run in the gaps: tell them where the controls are (the header, macros, tabs, the stage and every
// widget on the page that is showing)
void AcidSynthAudioProcessorEditor::updateCableObstacles()
{
    std::vector<juce::Rectangle<int>> r;
    auto add = [&] (juce::Rectangle<int> b) { if (! b.isEmpty()) r.push_back (b); };
    // (the neon sign is painted over the cables, so they may run behind it: the top left must not be empty)
    for (auto* c : { (juce::Component*) &prevBtn, (juce::Component*) &presetBtn, (juce::Component*) &nextBtn, (juce::Component*) &randBtn,
                     (juce::Component*) randAmount.get(), (juce::Component*) &themeBtn, (juce::Component*) &undoBtn, (juce::Component*) &redoBtn })
        if (c != nullptr) add (c->getBounds());
    for (auto& m : macros) if (m != nullptr) add (m->getBounds().reduced (14, 0));      // (the gaps between the macros are free)
    for (auto& tab : tabs) add (tab.getBounds());
    add (stage.getBounds());

    for (const auto& d : decks) add (d);
    for (const auto& d : pages[(size_t) currentPage]->getDecks()) add (d.translated (pageArea.getX(), pageArea.getY()).reduced (2));

    std::function<void (juce::Component&)> collect = [&] (juce::Component& parent)
    {
        for (auto* c : parent.getChildren())
        {
            if (c == nullptr || ! c->isVisible()) continue;
            bool hasKids = false;
            for (auto* k : c->getChildren()) if (k != nullptr && k->isVisible()) { hasKids = true; break; }
            if (hasKids && (c->getWidth() > 320 || c->getHeight() > 190)) collect (*c);
            else add (getLocalArea (&parent, c->getBounds()));
        }
    };
    collect (*pages[(size_t) currentPage]);
    cables.setObstacles (r);
}
#endif

#if ! ACID_HEARTBREAK
void AcidSynthAudioProcessorEditor::applyLook()
{
    if (look == nullptr) return;
    const bool want = Look::Front::covers (TE::monster, currentPage);
    if (want)
    {
        if (! look->active())
        {
            for (auto* c : std::initializer_list<juce::Component*> { &stage, &electric }) c->setVisible (false);
            shaking = false;
            decoDx = decoDy = 0;
            for (auto& page : pages) page->setTransform ({});
        }
        pages[(size_t) currentPage]->setVisible (false);
        look->arrange (TE::monster, currentPage);
        look->setVisible (true);
        setLookAndFeel (&look->lookAndFeel());
        placeAssistantOnPoster();
        const auto colours = posterPainter->colours (TE::monster);
        flyer.setPosterStyle (juce::Colour (0xff060607), juce::Colour (colours.p), juce::Colour (colours.s));
        flyer.setVisible (TE::flyer);
        arms.setColours (juce::Colour (0xff060607), juce::Colour (colours.c), juce::Colour (colours.p), juce::Colour (colours.s));
        arms.toFront (false);
        arms.setWanted (TE::assistant && TE::monster == Monsters::kFirstGiant);
        flyer.toFront (false);                                      // over everything, him included
        if (themeOverlay != nullptr) themeOverlay->toFront (false);
        sendLookAndFeelChange();
        repaint();
    }
    else if (look->active())
    {
        arms.restoreNow();
        assistant.setPoster (nullptr);
        look->release();
        look->setVisible (false);
        setLookAndFeel (&laf);
        stage.setVisible (true);
        electric.setVisible (true);
        assistant.setVisible (true);
        flyer.clearPosterStyle();
        flyer.setVisible (TE::flyer);
        resized();
        refreshTheme();
        syncAssistant (true);
    }
}
#endif

bool AcidSynthAudioProcessorEditor::keyPressed (const juce::KeyPress& k)
{
#if ! ACID_HEARTBREAK
    if (look != nullptr && k.getKeyCode() == juce::KeyPress::tabKey) look->keyboardUsed (true);
#endif
#if ! ACID_HEARTBREAK
    if (k == juce::KeyPress::escapeKey)
        if (auto* picker = dynamic_cast<Look::Picker*> (themeOverlay.get()))
        {
            picker->requestClose();
            return true;
        }
#endif
    // Cmd-Z / Cmd-Shift-Z (the host may keep these keys for itself; the buttons always work)
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (k.getModifiers().isShiftDown()) proc.redo(); else proc.undo();
        pages[(size_t) currentPage]->refresh();
        return true;
    }
    return false;
}

void AcidSynthAudioProcessorEditor::timerCallback()
{
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());

    const auto title = proc.getProgramName (proc.getCurrentProgram());
    if (presetBtn.getButtonText() != title)
        presetBtn.setButtonText (title);

    // macro names change with presets and when you rename them
    for (int i = 0; i < kNumMacros; ++i)
        if (! macros[(size_t) i]->isCaptionBeingEdited())
            macros[(size_t) i]->setCaption (proc.getMacroName (i));

#if ! ACID_HEARTBREAK
    if (look != nullptr && look->active())
    {
        look->tick();
        const auto triggers = proc.getUiTriggers();                 // the loose character hops to the music
        if (triggers != posterTriggers) posterHit = 1.0f;
        posterTriggers = triggers;
        assistant.update (look->level(), posterHit);
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
        arms.update (mouse.isDragging() && getScreenBounds().contains (mouse.getScreenPosition().toInt()));
        posterHit *= 0.72f;
        if (themeDirty && ++themeTicks >= 3) refreshTheme();
        return;
    }
#endif
    pages[(size_t) currentPage]->refresh();

#if ! ACID_HEARTBREAK
    groove.update (proc, 1.0f / 30.0f);
    stage.update (proc.takeUiPeak(), proc.getUiTriggers(), proc.getUiBpm(), groove);
    assistant.update (stage.getLevel(), stage.getHit());
    applyShake();
    if (giants.active())
    {
        if ((++giantTick % 2) == 0)                                   // the giants move in steps, 15 times a second
        {
            giants.update (1.0f / 15.0f, stage.getLevel(), stage.getHit(), proc.getUiTriggers(), proc.getUiNote(), proc.getUiVel());
            repaint();
        }
    }
    else if (TE::background && cables.update (1.0f / 30.0f, stage.getHit(), proc.getUiTriggers(), proc.getUiVel()))
        repaint();                                                    // the cables run at the full 30 a second so the light flows
#endif

#if ! ACID_HEARTBREAK
    if ((++logoTick & 3) == 0)                                        // the neon sign flickers and breathes with the sound
        repaint (juce::Rectangle<int> (headerArea.getX(), headerArea.getY(), 150, headerArea.getHeight()).expanded (10, 6));
#endif

    // a colour wheel being dragged: refresh the whole look about ten times a second
    if (themeDirty && ++themeTicks >= 3)
        refreshTheme();
}

// ------------------------------------------------------------------ colour theme

void AcidSynthAudioProcessorEditor::openTheme()
{
    if (themeOverlay != nullptr) { closeTheme(); return; }
    dismissOwnMenus();

#if ACID_HEARTBREAK
    themeOverlay = std::make_unique<ThemeOverlay>();
    themeOverlay->panel.showColours (TE::orange, TE::indigo);
    themeOverlay->panel.onTheme = [this] (juce::Colour body, juce::Colour ink, bool finished) { applyTheme (body, ink, finished); };
#else
    if (look != nullptr && look->active())
    {
        auto picker = std::make_unique<Look::Picker> (look->readyPickerArt());                 // the same overlay, drawn as the nine slices
        picker->onLeaving = [this] { if (look != nullptr) look->setCovered (false); };
        themeOverlay = std::move (picker);
        look->setCovered (true);                                        // nothing of the page can be seen: it rests
    }
    else
        themeOverlay = std::make_unique<Monsters::MonsterOverlay>();
    themeOverlay->onPick = [this] (int index) { applyMonster (index); };
    themeOverlay->onAssistant = [this] (bool) { syncAssistant (false); };
    themeOverlay->onFlyer = [this] (bool on)
    {
        flyer.setVisible (on);
        ThemeStore::save();
        giants.setBackground (TE::background);
        if (! TE::background) cables.clear();
        repaint();
    };
#endif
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
#if ! ACID_HEARTBREAK
    if (look != nullptr) look->setCovered (false);
#endif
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

#if ! ACID_HEARTBREAK
// The sound shakes the synth. How hard it hits (0..1) knocks each group of controls about by a pixel or two, every
// group in its own direction; the logo and the dotted corner get a bigger knock. Whole pixels only, so text stays sharp
// and everything can still be read and clicked. The page you are working in moves least.
void AcidSynthAudioProcessorEditor::applyShake()
{
    const float e = TE::shake ? stage.getShake() : 0.0f;
    const bool active = e > 0.16f;
    if (! active && ! shaking) return;
    shaking = active;

    auto jit = [this, e, active] (float amp)
    {
        if (! active) return juce::AffineTransform();
        auto j = [this, e, amp] { return (float) juce::roundToInt ((shakeRnd.nextFloat() * 2.0f - 1.0f) * amp * e); };
        const float dx = j(), dy = j();
        return juce::AffineTransform::translation (dx, dy);
    };

    for (auto* b : { &prevBtn, &nextBtn, &randBtn, &themeBtn, &undoBtn, &redoBtn, &presetBtn })
        b->setTransform (jit (2.0f));
    for (auto& m : macros)
        m->setTransform (jit (2.0f));
    for (auto& t : tabs)
        t.setTransform (jit (2.0f));
    const auto pageJitter = jit (1.5f);
    for (auto& page : pages)
        page->setTransform (pageJitter);

    decoDx = active ? juce::roundToInt ((shakeRnd.nextFloat() * 2.0f - 1.0f) * 5.0f * e) : 0;
    decoDy = active ? juce::roundToInt ((shakeRnd.nextFloat() * 2.0f - 1.0f) * 4.0f * e) : 0;
    repaint (0, 0, getWidth(), 200);
}

void AcidSynthAudioProcessorEditor::applyMonster (int index)
{
    TE::setMonster (index);
    laf.applyColours();
    stage.setTheme (TE::monster);
    assistant.setTheme (TE::monster);
    syncAssistant (false);
    giants.setTheme (TE::monster);
    cables.setTheme (TE::monster);
    giants.update (1.0f / 15.0f, 0.0f, 0.0f, proc.getUiTriggers(), proc.getUiNote(), proc.getUiVel());
    flyer.setTheme (TE::monster);
    ThemeStore::save();
    resized();
    refreshTheme();
}
#endif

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

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withParentComponent (this).withMinimumWidth (presetBtn.getWidth()),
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
    decks.clear();
    auto area = getLocalBounds().reduced (24, 18);

    // ---- header row
    headerArea = area.removeFromTop (40);
    {
        auto h = headerArea;
        h.removeFromLeft (250);                                  // logo + title are painted
        prevBtn.setBounds (h.removeFromLeft (34).reduced (0, 5));
        presetBtn.setBounds (h.removeFromLeft (190).reduced (0, 5));
        nextBtn.setBounds (h.removeFromLeft (34).reduced (0, 5));
        h.removeFromLeft (14);
        randBtn.setBounds (h.removeFromLeft (126).reduced (0, 5));
        h.removeFromLeft (8);
        randCaption = h.removeFromLeft (28);
        randAmount->setBounds (h.removeFromLeft (70).reduced (0, 8));
        h.removeFromLeft (10);
        themeBtn.setBounds (h.removeFromLeft (70).reduced (0, 5));
        if (TE::pixelUi)
        {
            decks.push_back ({ headerArea.getX() + 126, headerArea.getY() + 5, 122, 30 });                                   // the small print
            decks.push_back (juce::Rectangle<int> (randCaption.getX() - 2, headerArea.getY() + 5, randCaption.getWidth() + 76, 30));    // AMT
        }
        h.removeFromLeft (12);
        undoBtn.setBounds (h.removeFromLeft (40).reduced (0, 5));
        h.removeFromLeft (4);
        redoBtn.setBounds (h.removeFromLeft (40).reduced (0, 5));
    }
    area.removeFromTop (6);
    lines.push_back (area.removeFromTop (1));
    area.removeFromTop (8);

    // ---- macro strip: four macros on the left, a hint on the right
    stripArea = area.removeFromTop (100);
    {
        auto m = stripArea.withTrimmedLeft (4);
        for (int i = 0; i < kNumMacros; ++i)
            macros[(size_t) i]->setBounds (m.removeFromLeft (96));
        macroHint = m.withTrimmedLeft (24);
        if (TE::pixelUi) decks.push_back ({ stripArea.getX(), stripArea.getY() - 2, kNumMacros * 96 + 8, stripArea.getHeight() + 2 });
    }
    area.removeFromTop (4);
    lines.push_back (area.removeFromTop (1));
    area.removeFromTop (4);

    // ---- tabs
    tabArea = area.removeFromTop (30);
    {
        auto t = tabArea;
#if ACID_HEARTBREAK
        for (auto& tab : tabs)
            tab.setBounds (t.removeFromLeft (&tab == &tabs[0] ? 132 : 92));
#else
        static const int widths[kNumPages] { 126, 76, 64, 58, 64 };            // they fit under the macros, so the stage can have the height beside them
        for (int i = 0; i < kNumPages; ++i) tabs[(size_t) i].setBounds (t.removeFromLeft (widths[i]));
        lines.back().setWidth (tabs[kNumPages - 1].getRight() - lines.back().getX());
#endif
    }
    area.removeFromTop (6);

    // ---- page
    pageArea = area;
    for (auto& page : pages)
        page->setBounds (pageArea);

    electric.setBounds (getLocalBounds());

#if ! ACID_HEARTBREAK
    stage.setBounds (macroHint.withTrimmedTop (2).withBottom (tabArea.getBottom() - 2));
    arms.setBounds (getLocalBounds());
    flyer.setBounds (getLocalBounds());
    updateCableObstacles();
    assistant.setBounds (getLocalBounds());
    assistant.setStageRect (stage.getBounds());
    {
        std::vector<juce::Rectangle<int>> tr;
        for (auto& t : tabs) tr.push_back (t.getBounds());
        assistant.setTabRects (std::move (tr));
    }
    assistant.pageChanged();
    placeAssistantOnPoster();
#endif

    if (themeOverlay != nullptr)
        themeOverlay->setBounds (getLocalBounds());
#if ! ACID_HEARTBREAK
    applyLook();
#endif
}

// ------------------------------------------------------------------ painting

void AcidSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
#if ! ACID_HEARTBREAK
    if (look != nullptr && look->active())
    {
        look->paintPicture (g);
        return;
    }
#endif
    g.fillAll (TE::bg);

#if ! ACID_HEARTBREAK
    giants.draw (g, getLocalBounds());               // a giant swims about behind everything
    if (TE::background && ! giants.active())
        cables.draw (g, getLocalBounds());           // the small characters get patch cables that light up with the notes
#endif

#if ACID_HEARTBREAK
    // retro: a printed-paper grain over the body colour (redrawn when the colours change), a double hairline frame with corner ticks
    {
        const auto key = TE::bg.toString() + TE::ink.toString();
        if (! grain.isValid() || grainKey != key)
        {
            grainKey = key;
            grain = juce::Image (juce::Image::ARGB, 128, 128, true);
            juce::Image::BitmapData d (grain, juce::Image::BitmapData::writeOnly);
            juce::Random rnd (20260);
            for (int y = 0; y < 128; ++y)
                for (int x = 0; x < 128; ++x)
                {
                    const float n = rnd.nextFloat();
                    d.setPixelColour (x, y, n < 0.5f ? TE::ink.withAlpha ((0.5f - n) * 0.16f) : juce::Colours::white.withAlpha ((n - 0.5f) * 0.12f));
                }
        }
        g.setTiledImageFill (grain, 0, 0, 1.0f);
        g.fillAll();

        const auto f = getLocalBounds().toFloat().reduced (8.0f);
        g.setColour (TE::ink.withAlpha (0.55f));
        g.drawRoundedRectangle (f, 6.0f, 1.2f);
        g.setColour (TE::ink.withAlpha (0.25f));
        g.drawRoundedRectangle (f.reduced (4.0f), 4.0f, 0.8f);
        g.setColour (TE::ink.withAlpha (0.55f));
        for (auto corner : { f.getTopLeft(), f.getTopRight(), f.getBottomLeft(), f.getBottomRight() })
        {
            g.fillEllipse (corner.x - 2.0f + (corner.x < 100.0f ? 8.0f : -8.0f), corner.y - 2.0f + (corner.y < 100.0f ? 8.0f : -8.0f), 4.0f, 4.0f);   // four little screws
        }
    }
#endif

    for (size_t i = 0; i < decks.size(); ++i)
        Skins::current().drawDeck (g, decks[i], 100 + (int) i);

#if ! ACID_HEARTBREAK
    // the monsters' look: a halftone corner in the theme's accent, a paper-coloured frame, the pixel ACID-squared logo
    {
        const auto key = TE::accent.toString();
        if (! halftone.isValid() || halftoneKey != key)
        {
            halftoneKey = key;
            constexpr int size = 190;
            halftone = juce::Image (juce::Image::ARGB, size, size, true);
            juce::Graphics hg (halftone);
            for (int y = 4; y < size; y += 9)
                for (int x = 4; x < size; x += 9)
                {
                    const float dist = std::hypot ((float) (size - x), (float) y) / (float) size;      // from the top-right corner
                    if (dist >= 1.0f) continue;
                    hg.setColour (TE::accent.withAlpha (0.34f * (1.0f - dist)));
                    hg.fillEllipse ((float) x - 1.6f, (float) y - 1.6f, 3.2f, 3.2f);
                }
        }
        g.drawImageAt (halftone, getWidth() - halftone.getWidth() + decoDx * 2, decoDy * 2);

        g.setColour (TE::ink);
        g.drawRect (getLocalBounds(), 3);

        auto h = headerArea;
        const auto logoArea = h.removeFromLeft (128);
        const float logoTime = (float) (juce::Time::getMillisecondCounterHiRes() * 0.001), logoLevel = stage.getLevel();
        if (shaking)                                                                        // a split image while it is being hit
        {
            g.saveState();
            g.addTransform (juce::AffineTransform::translation ((float) (-decoDx * 2), (float) (-decoDy * 2)));
            Monsters::drawNeonLogo (g, logoArea, TE::neon, TE::neon, logoTime, logoLevel, 0.35f);
            g.restoreState();
        }
        g.saveState();
        g.addTransform (juce::AffineTransform::translation ((float) decoDx, (float) decoDy));
        Monsters::drawNeonLogo (g, logoArea, TE::neon, TE::accent, logoTime, logoLevel);
        g.restoreState();
        g.setColour (TE::grey);
        g.setFont (TE::mono (8.0f, true));
        auto sub = h.removeFromLeft (120).withSizeKeepingCentre (118, 24);
        g.drawText ("ACID SYNTH / 3 OSC", sub.removeFromTop (12), juce::Justification::centredLeft, false);
        g.drawText ("SAMPLER + SEQUENCER", sub, juce::Justification::centredLeft, false);
    }
#else
    // mark + wordmark, with a one-line description under it. The two plugins share this shape and differ in the mark.
    {
        auto h = headerArea;
        auto mark = h.removeFromLeft (34).withSizeKeepingCentre (22, 22).toFloat();
        g.setColour (TE::accent);
#if ACID_HEARTBREAK
        // a dark badge with the mark in neon: a square split by a break, the right half dropped a little
        {
            g.setColour (TE::panel);
            g.fillRoundedRectangle (mark.expanded (5.0f), 5.0f);
            g.setColour (TE::glow);
            juce::Path left, right;
            left.addRoundedRectangle (mark.getX(), mark.getY(), mark.getWidth() * 0.5f - 1.0f, mark.getHeight(), 2.5f);
            right.addRoundedRectangle (mark.getCentreX() + 1.0f, mark.getY() + 3.0f, mark.getWidth() * 0.5f - 1.0f, mark.getHeight() - 3.0f, 2.5f);
            g.fillPath (left); g.fillPath (right);
        }
#else
        // a square inside a square: "squared"
        g.fillRoundedRectangle (mark, 3.0f);
        g.setColour (TE::bg);
        g.fillRoundedRectangle (mark.reduced (6.0f), 1.5f);
#endif
        g.setColour (TE::num);
        g.setFont (TE::mono (19.0f, true));
#if ACID_HEARTBREAK
        const juce::String word = "HEARTBREAK", sub = "DRUM MACHINE / 8 PADS / 280+ SOUNDS";
#else
        const juce::String word = "ACIDsquared", sub = "ACID SYNTH / 3 OSC + SAMPLER / SEQUENCER";
#endif
        auto wordArea = h.removeFromLeft (216);
        g.drawText (word, wordArea.removeFromTop (24), juce::Justification::bottomLeft, false);
        g.setColour (TE::grey);
        g.setFont (TE::mono (8.0f, true));
        g.drawText (sub, wordArea.withTrimmedTop (1), juce::Justification::topLeft, false);
    }

#endif

    g.setColour (TE::grey);
    g.setFont (TE::mono (10.0f, true));
    g.drawText ("AMT", randCaption, juce::Justification::centredRight, false);

    g.setColour (TE::line);
    for (const auto& l : lines)
        g.fillRect (l);

#if ACID_HEARTBREAK
    // the macro strip's hint
    {
        g.setColour (TE::grey);
        g.setFont (TE::mono (10.0f, true));
        auto h = macroHint;
        g.drawText ("PRESETS SET UP MACROS 1 AND 2. MACROS 3 AND 4 ARE ALWAYS YOURS. DOUBLE-CLICK A NAME TO RENAME IT.", h.removeFromTop (30).withTrimmedTop (14), juce::Justification::centredLeft, false);
        g.drawText ("CONNECT ANY MACRO TO ANYTHING ON THE MOD PAGE: IT USES A FREE SLOT AND NEVER TOUCHES THE PRESET'S.", h.removeFromTop (16), juce::Justification::centredLeft, false);
    }
#endif
}
