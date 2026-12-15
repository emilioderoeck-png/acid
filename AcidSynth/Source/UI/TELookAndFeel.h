#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

// Teenage Engineering-inspired look: warm off-white, black ink, one orange accent,
// small monospaced caps, flat knobs with a single pointer line, square-ish keys.
namespace TE
{
    inline const juce::Colour bg     { 0xffecebe6 };   // body
    inline const juce::Colour panel  { 0xfff8f7f3 };   // knob caps, inputs
    inline const juce::Colour ink    { 0xff161616 };
    inline const juce::Colour grey   { 0xff8d8c87 };   // secondary text
    inline const juce::Colour line   { 0xffcdccc6 };   // hairlines, tracks
    inline const juce::Colour key    { 0xffdad9d3 };   // idle keys
    inline const juce::Colour keyHi  { 0xffd0cfc8 };   // hovered keys
    inline const juce::Colour orange { 0xffff5a14 };

    inline juce::Font mono (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }
}

class TELookAndFeel : public juce::LookAndFeel_V4
{
public:
    TELookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, TE::ink);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, TE::orange.withAlpha (0.35f));
        setColour (juce::Label::textColourId, TE::ink);
        setColour (juce::ComboBox::textColourId, TE::ink);
        setColour (juce::ComboBox::backgroundColourId, TE::panel);
        setColour (juce::ComboBox::outlineColourId, TE::line);
        setColour (juce::ComboBox::arrowColourId, TE::ink);
        setColour (juce::PopupMenu::backgroundColourId, TE::panel);
        setColour (juce::PopupMenu::textColourId, TE::ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, TE::orange);
        setColour (juce::PopupMenu::highlightedTextColourId, TE::ink);
        setColour (juce::TextButton::buttonColourId, TE::key);
        setColour (juce::TextButton::textColourOffId, TE::ink);
        setColour (juce::TextButton::textColourOnId, TE::ink);
    }

    juce::Font getLabelFont (juce::Label& l) override
    {
        // value read-outs under sliders use the mono face; other labels keep their own font
        if (dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr)
            return TE::mono (11.0f);
        return l.getFont();
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override        { return TE::mono (11.0f, true); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return TE::mono (11.0f, true); }
    juce::Font getPopupMenuFont() override                       { return TE::mono (12.0f); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const auto c  = bounds.getCentre();
        const float r = d * 0.5f;
        const float a = startAngle + pos * (endAngle - startAngle);

        // thin track + orange value arc
        juce::Path track;
        track.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour (TE::line);
        g.strokePath (track, juce::PathStrokeType (2.0f));

        juce::Path val;
        val.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, a, true);
        g.setColour (TE::orange);
        g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        // flat cap with a single pointer line
        const float kr = r - 7.0f;
        g.setColour (TE::panel);
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (TE::ink);
        g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.2f);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (kr * 0.3f, a),
                                       c.getPointOnCircumference (kr - 2.5f, a)), 2.2f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float cx = b.getCentreX();

        // hairline track, orange from the zero position to the thumb
        g.setColour (TE::line);
        g.fillRect (juce::Rectangle<float> (cx - 1.0f, b.getY(), 2.0f, b.getHeight()));

        const double lo = s.getMinimum(), hi = s.getMaximum();
        const float zeroY = b.getBottom() - (float) ((0.0 - lo) / (hi - lo)) * b.getHeight();
        g.setColour (TE::orange);
        g.fillRect (juce::Rectangle<float> (cx - 1.0f, juce::jmin (zeroY, sliderPos), 2.0f, std::abs (zeroY - sliderPos)));

        const float tw = juce::jmin (20.0f, b.getWidth() - 4.0f);
        g.setColour (TE::ink);
        g.fillRoundedRectangle (cx - tw * 0.5f, sliderPos - 4.0f, tw, 8.0f, 1.5f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = b.getToggleState();

        // keys flagged "ink" light up black instead of orange (used for accent/slide/tie)
        const bool inkStyle = (bool) b.getProperties()["ink"];
        const auto onColour = inkStyle ? TE::ink : TE::orange;

        g.setColour (on ? onColour : (highlighted || down ? TE::keyHi : TE::key));
        g.fillRoundedRectangle (r, 4.0f);

        g.setColour (on && inkStyle ? TE::panel : TE::ink);
        g.setFont (TE::mono (10.0f, true));
        g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (down ? TE::orange : (highlighted ? TE::keyHi : TE::key));
        g.fillRoundedRectangle (r, 4.0f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (TE::panel);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (TE::line);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);

        juce::Path p;
        const float cx = (float) w - 11.0f, cy = (float) h * 0.5f;
        p.addTriangle (cx - 3.5f, cy - 2.0f, cx + 3.5f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (TE::ink);
        g.fillPath (p);
    }
};
