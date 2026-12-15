#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

// Teenage Engineering-inspired look, strictly two colours:
//   orange #FF653F  the body
//   indigo #3730AA  all text, keys and controls, and the dark display panels
// Everything else is a blend of those two. Controls sit on the orange body in indigo; the live displays and knob caps
// are solid indigo with orange drawing on them.
namespace TE
{
    inline const juce::Colour orange { 0xffff653f };
    inline const juce::Colour indigo { 0xff3730aa };

    // on the body
    inline const juce::Colour bg     = orange;
    inline const juce::Colour ink    = indigo;
    inline const juce::Colour num    = indigo;                                    // numbers and labels
    inline const juce::Colour accent = indigo;                                    // value arcs, lit keys, current step
    inline const juce::Colour grey   = orange.interpolatedWith (indigo, 0.92f);   // captions
    inline const juce::Colour line   = orange.interpolatedWith (indigo, 0.32f);   // hairlines, tracks
    inline const juce::Colour key    = orange.interpolatedWith (indigo, 0.10f);   // idle keys
    inline const juce::Colour keyHi  = orange.interpolatedWith (indigo, 0.22f);   // hovered keys

    // on the dark panels (displays, knob caps, menus)
    inline const juce::Colour panel     = indigo;
    inline const juce::Colour onPanel   = orange;
    inline const juce::Colour panelLine = indigo.interpolatedWith (orange, 0.28f);
    inline const juce::Colour panelGrey = indigo.interpolatedWith (orange, 0.72f);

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
        setColour (juce::Slider::textBoxTextColourId, TE::num);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, TE::accent.withAlpha (0.35f));
        setColour (juce::Label::textColourId, TE::num);
        setColour (juce::ComboBox::textColourId, TE::onPanel);
        setColour (juce::ComboBox::backgroundColourId, TE::panel);
        setColour (juce::ComboBox::outlineColourId, TE::panelLine);
        setColour (juce::ComboBox::arrowColourId, TE::onPanel);
        setColour (juce::PopupMenu::backgroundColourId, TE::panel);
        setColour (juce::PopupMenu::textColourId, TE::onPanel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, TE::onPanel);
        setColour (juce::PopupMenu::highlightedTextColourId, TE::panel);
        setColour (juce::PopupMenu::headerTextColourId, TE::panelGrey);
        setColour (juce::TextButton::buttonColourId, TE::key);
        setColour (juce::TextButton::textColourOffId, TE::num);
        setColour (juce::TextButton::textColourOnId, TE::num);
    }

    juce::Font getLabelFont (juce::Label& l) override
    {
        // value read-outs next to sliders: bold, larger, black
        if (dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr)
            return TE::mono (12.0f, true);
        return l.getFont();
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override        { return TE::mono (11.0f, true); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return TE::mono (11.0f, true); }
    juce::Font getPopupMenuFont() override                       { return TE::mono (12.0f, true); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const auto c  = bounds.getCentre();
        const float r = d * 0.5f;
        const float a = startAngle + pos * (endAngle - startAngle);
        const bool bipolar = (bool) s.getProperties()["bipolar"];
        const float from = bipolar ? startAngle + 0.5f * (endAngle - startAngle) : startAngle;

        // thin track + teal value arc (from the centre for bipolar knobs)
        juce::Path track;
        track.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour (TE::line);
        g.strokePath (track, juce::PathStrokeType (2.0f));

        juce::Path val;
        val.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (from, a), juce::jmax (from, a), true);
        g.setColour (TE::accent);
        g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        // flat cap with a single pointer line
        const float kr = r - 7.0f;
        g.setColour (TE::panel);
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (TE::onPanel);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (kr * 0.3f, a),
                                       c.getPointOnCircumference (kr - 2.5f, a)), 2.2f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const double lo = s.getMinimum(), hi = s.getMaximum();
        const bool bipolar = lo < 0.0 && hi > 0.0;
        const float zeroFrac = bipolar ? (float) ((0.0 - lo) / (hi - lo)) : 0.0f;

        if (style == juce::Slider::LinearHorizontal)
        {
            const float cy = b.getCentreY();
            g.setColour (TE::line);
            g.fillRect (juce::Rectangle<float> (b.getX(), cy - 1.0f, b.getWidth(), 2.0f));

            const float zeroX = b.getX() + zeroFrac * b.getWidth();
            g.setColour (TE::accent);
            g.fillRect (juce::Rectangle<float> (juce::jmin (zeroX, sliderPos), cy - 1.0f, std::abs (zeroX - sliderPos), 2.0f));

            if (bipolar)
            {
                g.setColour (TE::grey);
                g.fillRect (juce::Rectangle<float> (zeroX - 0.5f, cy - 4.0f, 1.0f, 8.0f));
            }

            const float th = juce::jmin (16.0f, b.getHeight() - 2.0f);
            g.setColour (TE::ink);
            g.fillRoundedRectangle (sliderPos - 4.0f, cy - th * 0.5f, 8.0f, th, 1.5f);
            return;
        }

        // vertical: hairline track, teal from the zero position to the thumb
        const float cx = b.getCentreX();
        g.setColour (TE::line);
        g.fillRect (juce::Rectangle<float> (cx - 1.0f, b.getY(), 2.0f, b.getHeight()));

        const float zeroY = b.getBottom() - (float) ((0.0 - lo) / (hi - lo)) * b.getHeight();
        g.setColour (TE::accent);
        g.fillRect (juce::Rectangle<float> (cx - 1.0f, juce::jmin (zeroY, sliderPos), 2.0f, std::abs (zeroY - sliderPos)));

        const float tw = juce::jmin (20.0f, b.getWidth() - 4.0f);
        g.setColour (TE::ink);
        g.fillRoundedRectangle (cx - tw * 0.5f, sliderPos - 4.0f, tw, 8.0f, 1.5f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = b.getToggleState();

        // page tabs: text with a teal underline, no key background
        if ((bool) b.getProperties()["tab"])
        {
            g.setColour (on ? TE::num : (highlighted ? TE::ink : TE::grey));
            g.setFont (TE::mono (12.0f, true));
            g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
            if (on)
            {
                g.setColour (TE::accent);
                g.fillRect (juce::Rectangle<float> (r.getX() + 6.0f, r.getBottom() - 3.0f, r.getWidth() - 12.0f, 3.0f));
            }
            return;
        }

        // lit keys are solid indigo with orange text; idle keys are tinted and outlined
        g.setColour (on ? TE::ink : (highlighted || down ? TE::keyHi : TE::key));
        g.fillRoundedRectangle (r, 4.0f);
        if (! on)
        {
            g.setColour (TE::ink);
            g.drawRoundedRectangle (r, 4.0f, 1.4f);
        }

        g.setColour (on ? TE::bg : TE::num);
        g.setFont (TE::mono (10.0f, true));
        g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);

        // the preset title in the header: a dark input-style field with a drop arrow
        if ((bool) b.getProperties()["presetTitle"])
        {
            g.setColour (down ? TE::onPanel : (highlighted ? TE::panelLine : TE::panel));
            g.fillRoundedRectangle (r, 4.0f);
            juce::Path p;
            const float cx = r.getRight() - 14.0f, cy = r.getCentreY();
            p.addTriangle (cx - 4.0f, cy - 2.5f, cx + 4.0f, cy - 2.5f, cx, cy + 3.0f);
            g.setColour (down ? TE::panel : TE::onPanel);
            g.fillPath (p);
            return;
        }

        g.setColour (down ? TE::ink : (highlighted ? TE::keyHi : TE::key));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (TE::ink);
        g.drawRoundedRectangle (r, 4.0f, 1.4f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (TE::panel);
        g.fillRoundedRectangle (r, 3.0f);

        juce::Path p;
        const float cx = (float) w - 11.0f, cy = (float) h * 0.5f;
        p.addTriangle (cx - 3.5f, cy - 2.0f, cx + 3.5f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (TE::onPanel);
        g.fillPath (p);
    }
};
