#pragma once
#include "../Widgets.h"
#include "Renderer.h"
#include "Skin.h"
#include "Pages.h"
#include <BinaryData.h>

// The message thread's half of the new look. The ordinary JUCE controls stay (sliders, buttons, menus, attachments, undo,
// tooltips) but paint nothing: this places them over the picture, reads them about 30 times a second, lets the current page
// describe what it looks like, and hands that to the render thread. The only painting done here is blitting its picture.
namespace Look
{
    inline constexpr bool kNewLook = true;          // false: the previous interface everywhere, for comparison

    // the characters that have art in the new look (by their index in the theme table)
    inline bool characterArt (int theme, const char*& data, int& size)
    {
        switch (theme)
        {
            case 0: data = BinaryData::skrim_chr;     size = BinaryData::skrim_chrSize;     return true;
            case 1: data = BinaryData::static_chr;    size = BinaryData::static_chrSize;    return true;
            case 2: data = BinaryData::maw_chr;       size = BinaryData::maw_chrSize;       return true;
            case 3: data = BinaryData::razor_chr;     size = BinaryData::razor_chrSize;     return true;
            case 4: data = BinaryData::agent_chr;     size = BinaryData::agent_chrSize;     return true;
            case 5: data = BinaryData::luna_chr;      size = BinaryData::luna_chrSize;      return true;
            case 6: data = BinaryData::kraken_chr;    size = BinaryData::kraken_chrSize;    return true;
            case 7: data = BinaryData::megalodon_chr; size = BinaryData::megalodon_chrSize; return true;
            case 8: data = BinaryData::ouroboros_chr; size = BinaryData::ouroboros_chrSize; return true;
            default: return false;
        }
    }

    class Front : public juce::Component,
                  public Host
    {
    public:
        // what the editor already has and the new look only moves about
        struct Shared
        {
            juce::Component& editor;
            AcidSynthAudioProcessor& proc;
            juce::Button &prev, &next, &preset, &random, &theme, &undo, &redo;
            juce::Component& amount;            // the previous look's randomise-amount bar
            std::vector<juce::ToggleButton*> tabs;
            std::vector<KnobWidget*> macros;
        };

        explicit Front (Shared s) : shared (std::move (s)), ctx (shared.proc, *this)
        {
            setInterceptsMouseClicks (false, true);
            setLookAndFeel (&skin);
            randomAmount.setSliderStyle (juce::Slider::LinearHorizontal);
            randomAmount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            randomAmount.setSliderSnapsToMousePosition (false);
            randomAmount.setMouseDragSensitivity (200);
            randomAmount.setAlpha (0.0f);
            randomAmount.setTooltip (Tips::forParam (RAND_AMT));
            addAndMakeVisible (randomAmount);
            randomAttachment = std::make_unique<juce::SliderParameterAttachment> (*shared.proc.apvts.getParameter (kSpecs[RAND_AMT].id), randomAmount);
            randomAmount.addMouseListener (this, false);
            for (int i = 0; i < (int) shared.macros.size(); ++i)
            {
                auto& n = macroNames[(size_t) i];
                n.onDoubleClick = [this, i] { renameMacro (i); };
                n.setTooltip ("Double-click to rename.");
                addAndMakeVisible (n);
            }
        }

        ~Front() override
        {
            renderer.reset();          // first: the render thread is gone before anything else is taken apart
            release();
            editorText.reset();
            setLookAndFeel (nullptr);
        }

        Skin& lookAndFeel() { return skin; }
        bool active() const { return isActive; }
        static bool covers (int theme, int page)
        {
            const char* d; int n;
            return kNewLook && characterArt (theme, d, n) && PageSet::has (page);
        }

        // ------------------------------------------------------------ taking over and handing back
        void arrange (int theme, int newPage)
        {
            const char* d = nullptr;
            int n = 0;
            if (! characterArt (theme, d, n)) return;
            if (d != characterData)
            {
                characterData = d;
                characterSize = n;
                header = CharacterData::parse (d, (size_t) n);
                skin.setPalette (header->pal);
            }
            if (! isActive || newPage != pageIndex)
            {
                pageIndex = newPage;
                pageUi.reset();
                pageUi = PageSet::make (pageIndex, ctx);
                pageUi->layout();
                for (auto* c : controls) c->addMouseListener (this, false);
            }
            isActive = true;
            setBounds (shared.editor.getLocalBounds());
            placeShared();
            editorText.reset();
        }

        void release()
        {
            if (! isActive) return;
            isActive = false;
            pageUi.reset();
            editorText.reset();
            for (auto* c : sharedComponents()) c->setAlpha (1.0f);
            for (auto* m : shared.macros) m->setBare (false);
            lastPosted = {};
        }

        // ------------------------------------------------------------ ~30 times a second
        void tick()
        {
            if (! isActive) return;
            const bool visible = shared.editor.isShowing();
            const float scale = (float) juce::Component::getApproximateScaleFactorForComponent (&shared.editor)
                              * (float) (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                                         ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale : 2.0);
            if (renderer == nullptr || renderer->isHiResolution() != (scale > 1.25f))
                {
                renderer.reset();                       // (the old thread is gone before the new one takes up its work)
                pickerArt->chosen.store (TE::monster);
                renderer = std::make_unique<Renderer> (scale > 1.25f, pickerArt);
            }

            juce::RectangleList<int> areas;
            if (renderer->take (areas))
                for (const auto& r : areas) shared.editor.repaint (r);

            if (! visible || covered) { setKick (0, 0); return; }     // hidden or covered: nothing is posted, the render thread sleeps
            auto s = snapshot();
            kick (s.triggers);
            const bool busy = s.active || s.page != lastPosted;
            if (s.active) stillFor = 0; else ++stillFor;
            // when nothing moves or changes: five times a second is plenty
            if (! busy && stillFor > 45 && (stillFor % 6) != 0) return;
            lastPosted = s.page;
            renderer->post (std::move (s));
        }

        void paintPicture (juce::Graphics& g)
        {
            if (renderer == nullptr || renderer->front().isNull()) { g.fillAll (colourOf (kBlack)); return; }
            const auto& img = renderer->front();
            auto blit = [&g, &img] (int x, int y)
            {
                if (img.getWidth() == kLogicalW) g.drawImageAt (img, x, y);
                else g.drawImageTransformed (img, juce::AffineTransform::scale (0.5f).translated ((float) x, (float) y));
            };
            blit (0, 0);                                        // (kicked: the shifted picture over the still one, so no edge shows)
            if (kickX != 0 || kickY != 0) blit (kickX, kickY);
        }

        // SHAKE: a hard hit knocks the drawn picture a few pixels aside; the controls stay where the pointer expects them
        void kick (unsigned triggers)
        {
            constexpr float dt = 1.0f / 30.0f;
            hitAge += dt;
            const bool note = triggers != kickTriggers;
            kickTriggers = triggers;
            if (note) { hitAge = 0.0f; hitStrength = 0.75f; }
            if (rawPeak > 0.03f && rawPeak > previousPeak * 1.45f + 0.015f && hitAge > 0.09f)
            {
                hitAge = 0.0f;
                hitStrength = juce::jlimit (0.45f, 1.0f, rawPeak * 4.0f);
            }
            previousPeak = rawPeak;
            kickLevel = juce::jmax (juce::jlimit (0.0f, 1.0f, rawPeak * 3.5f), kickLevel * 0.82f);
            const float e = juce::jmax (std::exp (-hitAge * 14.0f) * hitStrength, kickLevel * 0.35f);
            if (! TE::shake || e <= 0.16f) { setKick (0, 0); return; }
            auto j = [this, e] { return juce::roundToInt ((kickRnd.nextFloat() * 2.0f - 1.0f) * 4.0f * e); };
            const int x = j(), y = j();
            setKick (x, y);
        }
        void setKick (int x, int y)
        {
            if (x == kickX && y == kickY) return;
            kickX = x; kickY = y;
            shared.editor.repaint();
        }

        // something opaque lies over the whole window: no frames are asked for until it goes
        void setCovered (bool c) { covered = c; }

        // the head is loose in the window: a hole is left where it was, after it has pulled at the poster
        void setHole (bool h) { holeWanted = h; lastPosted = {}; stillFor = 0; }
        void setHeadShake (float amount) { headShake = amount; }
        float level() const { return juce::jlimit (0.0f, 1.0f, peakHold * 3.5f); }

        // where the page's controls are (for the loose character, which turns them)
        const std::vector<juce::Component*>& controlList() const { return controls; }

        // the picker's heads, if the screen thread has finished making them
        std::shared_ptr<PickerArt> readyPickerArt() const { return pickerArt->ready.load() ? pickerArt : nullptr; }

        // for tests
        bool caughtUp() const { return renderer != nullptr && renderer->caughtUp(); }
        float lastFrameMs() const { return renderer != nullptr ? renderer->lastFrameMs() : 0.0f; }
        Snapshot snapshot();

        void keyboardUsed (bool used) { keyboardFocus = used; }

        // ------------------------------------------------------------ for the pages
        void addControl (juce::Component& c) override { controls.push_back (&c); addAndMakeVisible (c); }
        void removeControl (juce::Component* c) override { controls.erase (std::remove (controls.begin(), controls.end(), c), controls.end()); }

        // 0 idle, 1 the pointer is on it, 2 a hand is moving it
        int stateOf (const juce::Component& c) const override
        {
            if (c.isMouseButtonDown (true)) return 2;
            return c.isMouseOver (true) ? 1 : 0;
        }
        bool focusShown (const juce::Component& c) const override { return keyboardFocus && c.hasKeyboardFocus (true); }

        // a text field in place, over whatever `area` shows
        void typeText (juce::Rectangle<int> area, const juce::String& initial, int maxLength, std::function<void (const juce::String&)> done)
        {
            editorText = std::make_unique<juce::TextEditor>();
            auto* e = editorText.get();
            e->setInputRestrictions (maxLength);
            e->setJustification (juce::Justification::centred);
            e->setIndents (2, 1);
            e->setText (initial, false);
            addAndMakeVisible (*e);
            e->setBounds (area.getIntersection (getLocalBounds()));
            e->selectAll();
            juce::Component::SafePointer<Front> self (this);
            auto finish = [self, done] (bool keep)
            {
                if (self == nullptr || self->editorText == nullptr) return;
                const auto text = self->editorText->getText();
                auto doomed = std::shared_ptr<juce::TextEditor> (std::move (self->editorText));
                doomed->setVisible (false);
                juce::MessageManager::callAsync ([doomed] {});          // not from inside its own callback
                if (keep && done) done (text);
            };
            e->onReturnKey = [finish] { finish (true); };
            e->onFocusLost = [finish] { finish (true); };
            e->onEscapeKey = [finish] { finish (false); };
            e->grabKeyboardFocus();
        }

        void typeValue (int param, juce::Rectangle<int> area) override
        {
            auto* p = shared.proc.apvts.getParameter (kSpecs[param].id);
            if (p == nullptr) return;
            const auto box = area.withSizeKeepingCentre (juce::jlimit (70, 120, area.getWidth()), 20);
            typeText (box, p->getCurrentValueAsText(), 16, [this, param] (const juce::String& text)
            {
                if (auto* q = shared.proc.apvts.getParameter (kSpecs[param].id))
                {
                    if (text.trim().isEmpty()) return;
                    shared.proc.beginGesture (param);
                    q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, q->getValueForText (text.trim())));
                    shared.proc.endGesture (param);
                }
            });
        }

    private:
        struct Label2 : juce::Component, juce::SettableTooltipClient
        {
            std::function<void()> onDoubleClick;
            void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
        };

        // right-click on a control types its value
        void mouseUp (const juce::MouseEvent& e) override
        {
            auto* c = e.eventComponent;
            const auto param = (int) c->getProperties().getWithDefault ("param", -1);
            const bool amount = c == &randomAmount;
            if (amount && ! e.mouseWasDraggedSinceMouseDown()) typeValue (RAND_AMT, c->getBounds().translated (0, 0));
            else if (param >= 0 && e.mods.isPopupMenu()) typeValue (param, getLocalArea (c->getParentComponent(), c->getBounds()));
        }

        void renameMacro (int i)
        {
            typeText (macroNames[(size_t) i].getBounds().withSizeKeepingCentre (90, 20), shared.proc.getMacroName (i), 12,
                      [this, i] (const juce::String& name) { shared.proc.setMacroName (i, name); });
        }

        std::vector<juce::Component*> sharedComponents()
        {
            std::vector<juce::Component*> v { &shared.prev, &shared.next, &shared.preset, &shared.random, &shared.theme, &shared.undo, &shared.redo, &shared.amount };
            for (auto* t : shared.tabs) v.push_back (t);
            for (auto* m : shared.macros) v.push_back (m);
            return v;
        }

        void placeShared();

        Shared shared;
        Skin skin;
        PageContext ctx;
        std::unique_ptr<PageUi> pageUi;
        std::vector<juce::Component*> controls;
        juce::Slider randomAmount;
        std::unique_ptr<juce::SliderParameterAttachment> randomAttachment;
        std::array<Label2, 4> macroNames;
        std::unique_ptr<juce::TextEditor> editorText;
        std::unique_ptr<CharacterData> header;
        const void* characterData = nullptr;
        int characterSize = 0;
        std::shared_ptr<PickerArt> pickerArt = std::make_shared<PickerArt>();
        std::unique_ptr<Renderer> renderer;
        std::shared_ptr<const List> lastPosted;
        std::shared_ptr<const List> lastList;
        bool covered = false, holeWanted = false;
        float headShake = 0;
        float rawPeak = 0, previousPeak = 0, hitAge = 9.0f, hitStrength = 0.7f, kickLevel = 0;
        int kickX = 0, kickY = 0;
        unsigned kickTriggers = 0;
        juce::Random kickRnd { 7 };
        bool isActive = false, keyboardFocus = false;
        int pageIndex = -1, stillFor = 0;
        unsigned lastTriggers = 0;
        float peakHold = 0;
    };

    // ---------------------------------------------------------------- where the things every page shares sit
    inline juce::String presetShown (const juce::String& full, float& height)
    {
        // (the header says the sound's name; its family is in the menu the name opens)
        const auto name = full.fromLastOccurrenceOf (" / ", false, false);
        const auto& letters = Letters::get();
        height = 18.0f;
        const float w = letters.displayWidth (name, height);
        if (w <= 229.0f) return name;
        height = juce::jmax (11.0f, 18.0f * 229.0f / w);
        return fitText (name, 229.0f, [&] (const juce::String& s) { return letters.displayWidth (s, height); });
    }

    inline void Front::placeShared()
    {
        const auto& letters = Letters::get();
        for (auto* c : sharedComponents()) { c->setAlpha (0.0f); c->setTransform ({}); }
        shared.amount.setBounds (0, 0, 0, 0);

        float h = 18.0f;
        const auto name = presetShown (shared.proc.getProgramName (shared.proc.getCurrentProgram()), h);
        const int x0 = juce::roundToInt (944.0f - letters.displayWidth (name, h));
        shared.prev.setBounds (x0 - 27, 14, 24, 27);
        shared.next.setBounds (948, 14, 24, 27);
        shared.preset.setBounds (x0 - 2, 14, 948 - x0, 27);
        const float rw = letters.textWidth ("Random", 8.0f);
        shared.random.setBounds (712, 44, juce::roundToInt (rw) + 6, 17);
        randomAmount.setBounds (juce::roundToInt (715.0f + rw + 3.0f), 44, juce::roundToInt (letters.textWidth ("100%", 8.0f)) + 8, 17);
        float e = 944.0f;
        for (auto item : { std::make_pair (&shared.redo, "Redo"), std::make_pair (&shared.undo, "Undo"), std::make_pair (&shared.theme, "Theme") })
        {
            const float w = letters.textWidth (item.second, 8.0f);
            item.first->setBounds (juce::roundToInt (e - w) - 5, 44, juce::roundToInt (w) + 10, 17);
            e -= w + 11.0f;
        }

        float x = 18.0f;
        const char* tabNames[] = { "OSC", "FILTER", "MOD", "FX", "SEQ" };
        const int tabOrder[] = { 0, 1, 2, 3, 4 };
        for (int i = 0; i < (int) shared.tabs.size() && i < 5; ++i)
        {
            const float w = letters.displayWidth (tabNames[i], 18.5f, 7.0f);
            shared.tabs[(size_t) tabOrder[i]]->setBounds (juce::roundToInt (x) - 11, 246, juce::roundToInt (w) + 22, 44);
            x += w + 23.0f;
        }

        for (int i = 0; i < (int) shared.macros.size() && i < 4; ++i)
        {
            auto* m = shared.macros[(size_t) i];
            m->setBare (true);
            m->setBounds (44 + i * 68 - 30, 122, 60, 66);
            macroNames[(size_t) i].setBounds (44 + i * 68 - 33, 177, 66, 12);
            macroNames[(size_t) i].toFront (false);
        }
    }

    inline Snapshot Front::snapshot()
    {
        auto& proc = shared.proc;
        Snapshot s;
        s.characterData = characterData;
        s.characterSize = (size_t) characterSize;
        s.hole = holeWanted;
        s.headShake = headShake;

        // ---- what the engine is doing
        const unsigned triggers = proc.getUiTriggers();
        const float peak = proc.takeUiPeak();
        rawPeak = peak;
        s.calm = ! TE::background;
        peakHold = juce::jmax (peak, peakHold * 0.7f);
        const int view = proc.getViewBar(), playingBar = proc.engine.getUiBar(), playing = proc.engine.getUiStep();
        const bool sequencing = playing >= 0;
        const int bar = sequencing ? juce::jlimit (0, kMaxBars - 1, playingBar) : view;
        const int length = juce::jlimit (1, kNumSteps, juce::roundToInt (proc.getParam (SEQ_LENGTH)));
        for (int i = 0; i < kNumSteps; ++i)
        {
            const auto step = proc.pattern.get (bar * kNumSteps + i);
            s.gate[(size_t) i] = step.gate && i < length;
            s.accent[(size_t) i] = step.accent;
            s.offset[(size_t) i] = step.offset;
        }
        s.step = sequencing ? playing % kNumSteps : -1;
        s.triggers = triggers;
        s.velocity = proc.getUiVel();
        s.peak = peakHold;
        s.bpm = proc.getUiBpm();
        s.filterEnv = proc.engine.getUiFilterEnv();
        s.ampEnv = proc.engine.getUiAmpEnv();

        const bool sounding = peakHold > 0.002f || s.ampEnv > 0.01f || sequencing || triggers != lastTriggers;
        lastTriggers = triggers;
        bool handled = false;
        for (auto* c : controls) handled = handled || c->isMouseButtonDown (true);
        for (auto* m : shared.macros) handled = handled || m->isMouseButtonDown (true);
        s.active = sounding || handled || headShake > 0.0f;

        s.cutoff = proc.getParam (CUTOFF);
        s.envAmt = proc.getParam (ENV_AMT);
        s.reso = proc.getParam (RESO);
        const int type = juce::roundToInt (proc.getParam (F_TYPE));
        s.response = type == 3 || type == 8 || type == 9 ? 1 : type == 2 || type == 10 || type == 11 ? 2 : type == 12 || type == 13 ? 3 : 0;

        // ---- what the page looks like
        auto list = std::make_shared<List>();
        Draw draw { *list, ctx, header->pal };

        // header
        const auto K = kBlack;
        const auto& letters = Letters::get();
        const auto pal = header->pal;
        const float acid = draw.list.word (20, 14, 68, "ACID", K, 6.0f);
        draw.list.word (20 + acid + 8, 14, 26, "2", K);
        float ph = 18.0f;
        const auto name = presetShown (proc.getProgramName (proc.getCurrentProgram()), ph);
        const float nw = letters.displayWidth (name, ph), x0 = 944.0f - nw;
        draw.list.word (x0, 18.0f + (18.0f - ph) * 0.5f, ph, name, K, 8.0f, shared.preset.isMouseOver() ? 0.75f : 1.0f);
        {
            juce::Path left, right;
            left.addTriangle (x0 - 10, 34.5f, x0 - 20, 27.0f, x0 - 10, 19.5f);
            right.addTriangle (954, 34.5f, 964, 27.0f, 954, 19.5f);
            draw.list.fill (left, K, shared.prev.isMouseOver() ? 0.6f : 1.0f);
            draw.list.fill (right, K, shared.next.isMouseOver() ? 0.6f : 1.0f);
        }
        auto word = [&] (const juce::Button& b, float x, const char* text, bool enabled)
        {
            const float w = draw.list.cut (x, 56, text, 8.0f, K, -1, enabled ? 1.0f : 0.4f);
            if (enabled && (b.isMouseOver() || focusShown (b))) draw.list.rect (x, 58.0f, w, 1.5f, K);
            return w;
        };
        const float rw = word (shared.random, 715.0f, "Random", true);
        {
            const auto amount = juce::String (juce::roundToInt (proc.getParam (RAND_AMT) * 100.0f)) + "%";
            const int st = stateOf (randomAmount);
            draw.list.cut (715.0f + rw + 6.0f, 56, amount, 8.0f, K, -1, st == 0 ? 0.55f : 1.0f);
        }
        float e = 944.0f;
        e -= letters.textWidth ("Redo", 8.0f);
        word (shared.redo, e, "Redo", shared.redo.isEnabled());
        e -= 11.0f + letters.textWidth ("Undo", 8.0f);
        word (shared.undo, e, "Undo", shared.undo.isEnabled());
        e -= 11.0f + letters.textWidth ("Theme", 8.0f);
        word (shared.theme, e, "Theme", true);

        // the character's name
        {
            const float h = header->nameHeight, w = letters.displayWidth (header->name, h, 7.0f);
            draw.list.word (960.0f - w, 214.0f + (58.0f - h), h, header->name, pal.c, 7.0f);
        }

        // macros
        for (int i = 0; i < (int) shared.macros.size() && i < 4; ++i)
        {
            const int param = MACRO1 + i;
            auto* m = shared.macros[(size_t) i];
            Draw::Small o;
            o.ink = pal.c; o.lab = pal.p;
            o.state = stateOf (*m);
            o.focus = focusShown (*m);
            o.nameWidth = 66.0f;
            draw.small (44.0f + (float) i * 68.0f, 150.0f, 18.0f, draw.norm (param), proc.getMacroName (i), draw.text (param), o);
        }

        // the pages: letters on the horizon, the open one stands on the floor
        {
            juce::Path band;
            band.addRectangle (0.0f, 246.0f, pageUi->tabBandWidth(), 44.0f);
            draw.list.mass (band, K, 0.8f);
            float x = 18.0f;
            const char* tabNames[] = { "OSC", "FILTER", "MOD", "FX", "SEQ" };
            for (int i = 0; i < 5 && i < (int) shared.tabs.size(); ++i)
            {
                const float h = 18.5f, w = letters.displayWidth (tabNames[i], h, 7.0f);
                const bool open = i == pageIndex;
                if (open) { juce::Path lit; lit.addRectangle (x - 11.0f, 246.0f, w + 22.0f, 44.0f); draw.list.mass (lit, pal.c, 0.0f); }
                draw.list.word (x, 259.0f, h, tabNames[i], open ? K : pal.p, 7.0f);
                if (! open && (shared.tabs[(size_t) i]->isMouseOver() || focusShown (*shared.tabs[(size_t) i]))) draw.list.rect (x, 281.0f, w, 2.0f, pal.c);
                x += w + 23.0f;
            }
        }

        pageUi->describe (draw, s);

        s.page = list;
        // the same picture as last time: keep the same list, so that nothing is compared or redrawn
        if (lastList != nullptr && lastList->prims.size() == list->prims.size()
            && std::equal (list->prims.begin(), list->prims.end(), lastList->prims.begin(), [] (const Prim& a, const Prim& b) { return a.hash == b.hash; }))
            s.page = lastList;
        else
            lastList = list;
        return s;
    }
}
