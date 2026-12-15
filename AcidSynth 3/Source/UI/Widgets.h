#pragma once
#include "../PluginProcessor.h"
#include "TELookAndFeel.h"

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
    }

    void resized() override
    {
        auto r = getLocalBounds();
        caption.setBounds (r.removeFromTop (14));
        slider.setBounds (r);
    }

private:
    juce::Slider slider;
    juce::Label caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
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
    }

    void resized() override { slider.setBounds (getLocalBounds()); }

private:
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class ChoiceWidget : public juce::Component
{
public:
    ChoiceWidget (juce::AudioProcessorValueTreeState& state, int paramIndex, const juce::String& text)
        : hasCaption (text.isNotEmpty())
    {
        box.addItemList (state.getParameter (kSpecs[paramIndex].id)->getAllValueStrings(), 1);
        box.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (box);

        if (hasCaption)
        {
            Widgets::styleCaption (caption, text);
            addAndMakeVisible (caption);
        }

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, kSpecs[paramIndex].id, box);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (hasCaption) caption.setBounds (r.removeFromTop (14));
        box.setBounds (r.removeFromTop (26).reduced (2, 0));
    }

private:
    bool hasCaption;
    juce::ComboBox box;
    juce::Label caption;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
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
    }

    void resized() override { button.setBounds (getLocalBounds()); }

private:
    juce::ToggleButton button;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};
