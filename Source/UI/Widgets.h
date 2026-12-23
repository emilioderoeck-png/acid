#pragma once
#include "../PluginProcessor.h"
#include "TELookAndFeel.h"
#include "Electric.h"
#include "Tips.h"

// Small reusable controls: a caption plus a control, bound to one parameter of the shared table.

namespace Widgets
{
    using APVTS = juce::AudioProcessorValueTreeState;

    inline void styleCaption (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (TE::mono (10.0f, true));
        l.setColour (juce::Label::textColourId, TE::grey);
        l.setJustificationType (juce::Justification::centred);
        l.setInterceptsMouseClicks (false, false);
        l.getProperties().set ("caption", true);           // so a theme change can find it again
    }

    // after a theme change: put the caption colour back on every caption label in the tree
    inline void refreshCaptions (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* l = dynamic_cast<juce::Label*> (child))
                if (l->getProperties().contains ("caption"))
                    l->setColour (juce::Label::textColourId, TE::grey);
            refreshCaptions (*child);
        }
    }
}

class KnobWidget : public juce::Component
{
public:
    KnobWidget (juce::AudioProcessorValueTreeState& state, int paramIndex, const juce::String& text, bool bipolar = false)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.getProperties().set ("bipolar", bipolar);
        addAndMakeVisible (slider);

        Widgets::styleCaption (caption, text);
        addAndMakeVisible (caption);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, kSpecs[paramIndex].id, slider);
        param = paramIndex;
        slider.setTooltip (Tips::forParam (paramIndex));
    }

    int getParamIndex() const { return param; }

    // one of the big knobs that matter most: a larger value under it
    void setStar (bool star)
    {
        slider.getProperties().set ("star", star);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, star ? 84 : 64, star ? 18 : 16);
    }

    // 1 = normal; lower for a knob that does nothing just now (it still works)
    void setStrength (float strength)
    {
        if (std::abs ((float) slider.getProperties().getWithDefault ("strength", 1.0f) - strength) < 0.01f) return;
        slider.getProperties().set ("strength", strength);
        slider.repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (! bare) caption.setBounds (r.removeFromTop (14));
        slider.setBounds (r);
    }

    // only the mouse handling, no caption and no value box: the new look draws the knob itself
    void setBare (bool shouldBeBare)
    {
        if (bare == shouldBeBare) return;
        bare = shouldBeBare;
        caption.setVisible (! bare);
        slider.setTextBoxStyle (bare ? juce::Slider::NoTextBox : juce::Slider::TextBoxBelow, false, 64, 16);
        slider.setWantsKeyboardFocus (bare);
        resized();
    }

    void setCaption (const juce::String& t)
    {
        if (caption.getText() != t)
            caption.setText (t, juce::dontSendNotification);
    }

    // double-click the caption to type a new name (used for the macro knobs)
    void makeCaptionEditable (std::function<void (const juce::String&)> onRename)
    {
        renameCallback = std::move (onRename);
        caption.setEditable (false, true, false);
        caption.setInterceptsMouseClicks (true, false);
        caption.onEditorShow = [this] { if (auto* e = caption.getCurrentTextEditor()) e->setInputRestrictions (12); };
        caption.onTextChange = [this] { if (renameCallback) renameCallback (caption.getText()); };
    }

    bool isCaptionBeingEdited() const { return caption.isBeingEdited(); }

private:
    ElectricSlider slider;
    juce::Label caption;
    int param = -1;
    bool bare = false;
    std::function<void (const juce::String&)> renameCallback;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// a small knob with no text: the value shows in a bubble while you hover or drag (used where space is tight)
class MiniKnob : public juce::Component
{
public:
    MiniKnob (juce::AudioProcessorValueTreeState& state, int paramIndex, bool bipolar = false)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.getProperties().set ("bipolar", bipolar);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, kSpecs[paramIndex].id, slider);
        param = paramIndex;
        slider.setTooltip (Tips::forParam (paramIndex));
    }

    int getParamIndex() const { return param; }
    void resized() override { slider.setBounds (getLocalBounds()); }

    // the value bubble lives inside the plugin window, not in a window of its own (extra transparent native windows
    // are fragile inside Logic's plugin host)
    void parentHierarchyChanged() override
    {
        if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())      // (not the top level: see TELookAndFeel.h)
            slider.setPopupDisplayEnabled (true, true, editor);
    }

private:
    ElectricSlider slider;
    int param = -1;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A parameter picked from a (grouped) pop-up menu. The menu is built by the caller; item ids are the parameter's value + 1,
// anything else (ids from 10000) goes to onSpecial. Used for the modulation matrix and the drum pad sounds.
class MenuParamButton : public juce::Component
{
public:
    using Builder = std::function<void (juce::PopupMenu&, int current)>;

    MenuParamButton (juce::AudioProcessorValueTreeState& state, int paramIndex, Builder build,
                     std::function<juce::String (int)> textFor, std::function<void (int)> onSpecial = {})
        : builder (std::move (build)), textOf (std::move (textFor)), special (std::move (onSpecial))
    {
        button.onClick = [this] { showMenu(); };
        addAndMakeVisible (button);
        auto* p = state.getParameter (kSpecs[paramIndex].id);
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { value = juce::roundToInt (v); refreshText(); }, nullptr);
        attachment->sendInitialUpdate();
        button.setTooltip (Tips::forParam (paramIndex));
    }

    void resized() override { button.setBounds (getLocalBounds()); }

    void refreshText()
    {
        const auto t = textOf (value);
        if (button.getButtonText() != t) button.setButtonText (t);
    }

private:
    void showMenu()
    {
        juce::PopupMenu m;
        builder (m, value);
        juce::Component::SafePointer<MenuParamButton> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&button).withParentComponent (findParentComponentOfClass<juce::AudioProcessorEditor>()).withMinimumWidth (juce::jmax (button.getWidth(), 120)),
                         [self] (int id)
                         {
                             if (self == nullptr || id <= 0) return;
                             if (id >= 10000) { if (self->special) self->special (id); }
                             else             self->attachment->setValueAsCompleteGesture ((float) (id - 1));
                         });
    }

    MenuButton button;
    int value = 0;
    Builder builder;
    std::function<juce::String (int)> textOf;
    std::function<void (int)> special;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// horizontal slider with the value to its right (used for MORPH, matrix amounts, randomise amount)
class BarWidget : public juce::Component
{
public:
    BarWidget (juce::AudioProcessorValueTreeState& state, int paramIndex, int textWidth = 48)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, textWidth, 18);
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, kSpecs[paramIndex].id, slider);
        param = paramIndex;
        slider.setTooltip (Tips::forParam (paramIndex));
    }

    int getParamIndex() const { return param; }
    void resized() override { slider.setBounds (getLocalBounds()); }

private:
    juce::Slider slider;
    int param = -1;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class ChoiceWidget : public juce::Component
{
public:
    ChoiceWidget (juce::AudioProcessorValueTreeState& state, int paramIndex, const juce::String& text)
        : hasCaption (text.isNotEmpty())
    {
        const auto names = state.getParameter (kSpecs[paramIndex].id)->getAllValueStrings();
        box.addItemList (names, 1);
#if ! ACID_HEARTBREAK
        if (paramIndex == O1_WAVE || paramIndex == O2_WAVE || paramIndex == O3_WAVE) buildWaveMenu (box, names);
#endif
        box.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (box);

        if (hasCaption)
        {
            Widgets::styleCaption (caption, text);
            addAndMakeVisible (caption);
        }

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, kSpecs[paramIndex].id, box);
        box.setTooltip (Tips::forParam (paramIndex));
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (hasCaption) caption.setBounds (r.removeFromTop (14));
        box.setBounds (r.removeFromTop (26).reduced (2, 0));
    }

#if ! ACID_HEARTBREAK
    // The oscillator's wave list is long: the four classic waves on top, then one submenu per group of the wavetable library
    // (and, inside a group with several families, one submenu per family). Items are added in list order, so item ids and indices stay in step.
    static void buildWaveMenu (juce::ComboBox& cb, const juce::StringArray& names)
    {
        auto* root = cb.getRootMenu();
        root->clear();
        for (int i = 0; i < wt::kFirstTable; ++i) root->addItem (i + 1, names[i]);
        root->addSeparator();

        const auto& fams = wt::families();
        int i = 0;
        while (i < wt::kNumFamilies)
        {
            const juce::String group (fams[(size_t) i].group);
            int j = i;
            while (j < wt::kNumFamilies && group == fams[(size_t) j].group) ++j;

            juce::PopupMenu gm;
            for (int f = i; f < j; ++f)
            {
                const auto& fam = fams[(size_t) f];
                juce::PopupMenu fm;
                for (int k = 0; k < fam.count; ++k)
                {
                    const int idx = wt::kFirstTable + fam.first + k;
                    (j - i > 1 ? fm : gm).addItem (idx + 1, names[idx]);
                }
                if (j - i > 1) gm.addSubMenu (juce::String (fam.prefix) + "  (" + juce::String (fam.count) + ")", fm);
            }
            root->addSubMenu (group, gm);
            i = j;
        }
    }
#endif

private:
    bool hasCaption;
    juce::ComboBox box;
    juce::Label caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

// ---------------------------------------------------------------------- a grip you drag up or down to reorder the effects rack.
// Dragging past a neighbouring row swaps the two slots' settings (type, mix and the three knobs), so the effect itself moves.
class SlotGrip : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    SlotGrip (juce::AudioProcessorValueTreeState& s, int slotIndex, int rowHeight) : state (s), slot (slotIndex), rowH (rowHeight)
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        if (TE::pixelUi) setTooltip ("Drag up or down to reorder. The signal runs 1, 2, 3, 4.");
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (dragging ? TE::ink : TE::grey);
        g.setFont (TE::mono (10.0f, true));
        g.drawText (juce::String (slot + 1), r.removeFromTop (16.0f), juce::Justification::centred, false);
        const float cx = r.getCentreX(), cy = r.getCentreY() + 2.0f;
        for (int i = -1; i <= 1; ++i)                 // a grip: two columns of three dots
            for (int c = -1; c <= 1; c += 2)
                g.fillEllipse (cx + (float) c * 3.0f - 1.25f, cy + (float) i * 6.0f - 1.25f, 2.5f, 2.5f);
    }

    void mouseDown (const juce::MouseEvent&) override { dragging = true; current = slot; repaint(); }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        // the effect follows the pointer one row at a time
        const int target = std::clamp (slot + (int) std::lround ((double) e.getDistanceFromDragStartY() / (double) rowH), 0, kNumFxSlots - 1);
        while (current != target)
        {
            const int next = current + (target > current ? 1 : -1);
            swapSlots (current, next);
            current = next;
        }
    }

    // exchange two slots' parameters (also usable from elsewhere)
    void swapSlots (int a, int b)
    {
        for (int j = 0; j < kFxStride; ++j)
        {
            auto* pa = state.getParameter (kSpecs[FX1_TYPE + a * kFxStride + j].id);
            auto* pb = state.getParameter (kSpecs[FX1_TYPE + b * kFxStride + j].id);
            const float va = pa->getValue(), vb = pb->getValue();
            pa->beginChangeGesture(); pb->beginChangeGesture();
            pa->setValueNotifyingHost (vb); pb->setValueNotifyingHost (va);
            pa->endChangeGesture(); pb->endChangeGesture();
        }
    }

private:
    juce::AudioProcessorValueTreeState& state;
    int slot, rowH, current = 0;
    bool dragging = false;
};

class ToggleWidget : public juce::Component
{
public:
    ToggleWidget (juce::AudioProcessorValueTreeState& state, int paramIndex, const juce::String& text, bool ink = false)
    {
        button.setButtonText (text);
        button.getProperties().set ("ink", ink);
        addAndMakeVisible (button);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, kSpecs[paramIndex].id, button);
        param = paramIndex;
        button.setTooltip (Tips::forParam (paramIndex));
    }

    int getParamIndex() const { return param; }
    void resized() override { button.setBounds (getLocalBounds()); }

private:
    juce::ToggleButton button;
    int param = -1;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};
