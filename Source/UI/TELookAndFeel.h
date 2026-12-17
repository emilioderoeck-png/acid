#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// Teenage Engineering-inspired look, strictly two colours chosen by the user (default orange + indigo):
//   the BODY colour is the background
//   the INK colour is all text, keys and controls, and the dark display panels
// Everything else is a blend of those two. Controls sit on the body in ink; the live displays and knob caps are solid ink
// with body-coloured drawing on them. The two colours can be changed in the plugin (THEME) and are remembered.
namespace TE
{
    inline const juce::Colour defaultBody { 0xffff653f };
    inline const juce::Colour defaultInk  { 0xff3730aa };

    inline juce::Colour orange { 0xffff653f };     // the body colour (the name is kept from the first version)
    inline juce::Colour indigo { 0xff3730aa };     // the ink colour

    // on the body
    inline juce::Colour bg { 0xffff653f }, ink { 0xff3730aa }, num { 0xff3730aa }, accent { 0xff3730aa };
    inline juce::Colour grey { 0xff3730aa }, line { 0xff3730aa }, key { 0xff3730aa }, keyHi { 0xff3730aa };   // captions, hairlines, idle and hovered keys
    // on the dark panels (displays, knob caps, menus)
    inline juce::Colour panel { 0xff3730aa }, onPanel { 0xffff653f }, panelLine { 0xff3730aa }, panelGrey { 0xff3730aa };

    // The neon accent (HEARTBREAK): the colour of everything that is "lit" on the dark panels. ACIDsquared has no neon;
    // there the lit colour is simply the body colour.
    inline const juce::Colour defaultNeon { 0xffc6ff00 };
    inline juce::Colour neon { 0xffc6ff00 };
    inline juce::Colour glow { 0xffff653f };

    inline void updateGlow()
    {
#if ACID_HEARTBREAK
        glow = neon;
#else
        glow = accent;
#endif
    }

    inline void setNeon (juce::Colour c) { neon = c.withAlpha (1.0f); updateGlow(); }

    // ACIDsquared: the colours come from the chosen monster. Near-black body, paper-coloured ink, dark display panels,
    // the monster's flat accent for knobs and sliders (glow) and its neon for the few lit details (neon).
    inline int monster = 0;
    inline bool flyer = true;          // the little winged eyeball that flies about (and runs from the mouse pointer)
    inline bool shake = true;          // the window rattles a little with the sound

    inline void setMonster (int index)
    {
        monster = juce::jlimit (0, Monsters::kCount - 1, index);
        const auto& t = Monsters::kThemes[(size_t) monster];
        const juce::Colour back (t.bg), inkColour (t.ink);

        orange = back;  indigo = inkColour;
        bg = back;  ink = inkColour;  num = inkColour;  accent = juce::Colour (t.accent);
        grey  = back.interpolatedWith (inkColour, t.light ? 0.80f : 0.62f);
        line  = back.interpolatedWith (inkColour, t.light ? 0.30f : 0.20f);
        key   = back.interpolatedWith (inkColour, t.light ? 0.10f : 0.07f);
        keyHi = back.interpolatedWith (inkColour, t.light ? 0.20f : 0.17f);

        if (t.light)                                    // light body, but the displays stay dark with pastel writing on them
        {
            panel     = inkColour.interpolatedWith (juce::Colours::black, 0.45f);
            onPanel   = back;
            panelLine = panel.interpolatedWith (back, 0.28f);
            panelGrey = panel.interpolatedWith (back, 0.72f);
            neon = juce::Colour (t.neon);
            glow = neon;                                // lit things on the dark displays are neon
        }
        else
        {
            panel     = juce::Colour (0xff050506);
            onPanel   = inkColour;
            panelLine = back.interpolatedWith (inkColour, 0.18f);
            panelGrey = back.interpolatedWith (inkColour, 0.58f);
            neon = juce::Colour (t.neon);
            glow = accent;
        }
    }

    inline void setTheme (juce::Colour body, juce::Colour inkColour)
    {
        orange = body.withAlpha (1.0f);
        indigo = inkColour.withAlpha (1.0f);

        bg = orange;  ink = indigo;  num = indigo;  accent = indigo;
        grey  = orange.interpolatedWith (indigo, 0.92f);
        line  = orange.interpolatedWith (indigo, 0.32f);
        key   = orange.interpolatedWith (indigo, 0.10f);
        keyHi = orange.interpolatedWith (indigo, 0.22f);

        panel     = indigo;
        onPanel   = orange;
        panelLine = indigo.interpolatedWith (orange, 0.28f);
        panelGrey = indigo.interpolatedWith (orange, 0.72f);
        updateGlow();
    }

    inline void resetTheme() { setTheme (defaultBody, defaultInk); }
#if ACID_HEARTBREAK
    inline const bool themeInitialised = (resetTheme(), true);
#else
    inline const bool themeInitialised = (setMonster (0), true);
#endif

    // HEARTBREAK keeps softly rounded keys; the monsters are hard-edged, like cut paper
    inline constexpr float radius = ACID_HEARTBREAK ? 3.0f : 0.0f;
    inline constexpr float radiusBig = ACID_HEARTBREAK ? 4.0f : 0.0f;

    inline juce::Font mono (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }
}


// The chosen colours are kept in a small settings file, so every new window opens with the last theme.
namespace ThemeStore
{
    inline juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options o;
#if ACID_HEARTBREAK
        o.applicationName = "HeartbreakTheme";    // each plugin keeps its own colours
#else
        o.applicationName = "ACIDsquaredTheme";
#endif
        o.filenameSuffix = ".settings";
        o.folderName = "AcidLab";
        o.osxLibrarySubFolder = "Application Support";
        o.commonToAllUsers = false;
        o.ignoreCaseOfKeyNames = true;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        return o;
    }

    inline void load()
    {
        juce::PropertiesFile f (options());
#if ! ACID_HEARTBREAK
        if (f.containsKey ("monster"))
            TE::setMonster (f.getIntValue ("monster", 0));
        TE::flyer = f.getBoolValue ("flyer", true);
        TE::shake = f.getBoolValue ("shake", true);
        return;
#endif
        if (f.containsKey ("body") && f.containsKey ("ink"))
        {
            const auto body = juce::Colour::fromString (f.getValue ("body"));
            const auto ink  = juce::Colour::fromString (f.getValue ("ink"));
            if (body != ink)
                TE::setTheme (body, ink);
        }
        if (f.containsKey ("neon"))
            TE::setNeon (juce::Colour::fromString (f.getValue ("neon")));
    }

    inline void save()
    {
        juce::PropertiesFile f (options());
#if ! ACID_HEARTBREAK
        f.setValue ("monster", TE::monster);
        f.setValue ("flyer", TE::flyer);
        f.setValue ("shake", TE::shake);
        f.saveIfNeeded();
        return;
#endif
        f.setValue ("body", TE::orange.toString());
        f.setValue ("ink",  TE::indigo.toString());
        f.setValue ("neon", TE::neon.toString());
        f.saveIfNeeded();
    }
}

// a button that opens a menu: a dark field with a drop arrow, text on the left
class MenuButton : public juce::TextButton
{
public:
    MenuButton() { getProperties().set ("menuButton", true); }
};

class TELookAndFeel : public juce::LookAndFeel_V4
{
public:
    TELookAndFeel() { applyColours(); }

    // set (and re-set after a theme change) every colour the stock components read from the look-and-feel
    void applyColours()
    {
        setColour (juce::Slider::textBoxTextColourId, TE::num);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, TE::accent.withAlpha (0.35f));
        setColour (juce::Label::textColourId, TE::num);
        setColour (juce::Label::backgroundWhenEditingColourId, TE::panel);
        setColour (juce::Label::textWhenEditingColourId, TE::onPanel);
        setColour (juce::Label::outlineWhenEditingColourId, TE::onPanel);
        setColour (juce::TextEditor::backgroundColourId, TE::panel);
        setColour (juce::TextEditor::textColourId, TE::onPanel);
        setColour (juce::TextEditor::highlightColourId, TE::onPanel.withAlpha (0.4f));
        setColour (juce::TextEditor::highlightedTextColourId, TE::onPanel);
        setColour (juce::TextEditor::outlineColourId, TE::panelLine);
        setColour (juce::TextEditor::focusedOutlineColourId, TE::onPanel);
        setColour (juce::CaretComponent::caretColourId, TE::onPanel);
        setColour (juce::ComboBox::textColourId, TE::onPanel);
        setColour (juce::ComboBox::backgroundColourId, TE::panel);
        setColour (juce::ComboBox::outlineColourId, TE::panelLine);
        setColour (juce::ComboBox::arrowColourId, TE::onPanel);
        setColour (juce::PopupMenu::backgroundColourId, TE::panel);
        setColour (juce::PopupMenu::textColourId, TE::onPanel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, TE::onPanel);
        setColour (juce::PopupMenu::highlightedTextColourId, TE::panel);
        setColour (juce::PopupMenu::headerTextColourId, TE::panelGrey);
        setColour (juce::TooltipWindow::backgroundColourId, TE::panel);
        setColour (juce::TooltipWindow::textColourId, TE::onPanel);
        setColour (juce::TooltipWindow::outlineColourId, TE::onPanel);
        setColour (juce::BubbleComponent::backgroundColourId, TE::panel);
        setColour (juce::BubbleComponent::outlineColourId, TE::onPanel);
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

        // a hairline track, a ring of tick marks outside it, and the value arc on top (from the centre for bipolar knobs)
        const float tr = r - 1.0f;
        juce::Path track;
        track.addCentredArc (c.x, c.y, tr, tr, 0.0f, startAngle, endAngle, true);
        g.setColour (TE::line);
        g.strokePath (track, juce::PathStrokeType (1.0f));

        for (int i = 0; i <= 10; ++i)                                   // 11 ticks; the ends and the middle are longer
        {
            const float ta = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const float len = (i == 0 || i == 5 || i == 10) ? 3.5f : 2.0f;
            g.setColour (TE::line);
            g.drawLine (juce::Line<float> (c.getPointOnCircumference (r + 1.5f, ta), c.getPointOnCircumference (r + 1.5f + len, ta)), 1.0f);
        }

        juce::Path val;
        val.addCentredArc (c.x, c.y, tr, tr, 0.0f, juce::jmin (from, a), juce::jmax (from, a), true);
        g.setColour (TE::accent);
        g.strokePath (val, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        // the cap: a dark disc with a fine inner ring and one pointer line
        const float kr = r - 6.0f;
        g.setColour (TE::panel);
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (TE::glow.withAlpha (0.22f));
        g.drawEllipse (c.x - kr + 3.0f, c.y - kr + 3.0f, (kr - 3.0f) * 2.0f, (kr - 3.0f) * 2.0f, 0.8f);
        g.setColour (TE::glow);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (kr * 0.38f, a),
                                       c.getPointOnCircumference (kr - 2.0f, a)), 1.8f);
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
            g.fillRoundedRectangle (sliderPos - 4.0f, cy - th * 0.5f, 8.0f, th, TE::radius * 0.5f);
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
        g.fillRoundedRectangle (cx - tw * 0.5f, sliderPos - 4.0f, tw, 8.0f, TE::radius * 0.5f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = b.getToggleState();

        // page tabs: text with a teal underline, no key background
        if ((bool) b.getProperties()["tab"])
        {
            g.setColour (on ? TE::num : (highlighted ? TE::ink : TE::grey));
            g.setFont (TE::mono (11.0f, true));
            g.drawText (b.getButtonText(), r.withTrimmedBottom (3.0f), juce::Justification::centredLeft, false);
            if (on)
            {
                g.setColour (TE::accent);
                g.fillRect (juce::Rectangle<float> (r.getX(), r.getBottom() - 2.0f, r.getWidth() - 10.0f, 2.0f));
            }
            return;
        }

        // lit keys are solid indigo with orange text; idle keys are tinted and outlined
        g.setColour (on ? TE::ink : (highlighted || down ? TE::keyHi : TE::key));
        g.fillRoundedRectangle (r, TE::radius);
        if (! on)
        {
            g.setColour (TE::ink.withAlpha (0.85f));
            g.drawRoundedRectangle (r, TE::radius, 1.0f);
        }

        g.setColour (on ? TE::bg : TE::num);
        g.setFont (TE::mono (10.0f, true));
        g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.5f);

        // the preset title in the header: a dark input-style field with a drop arrow
        if ((bool) b.getProperties()["presetTitle"] || (bool) b.getProperties()["menuButton"])
        {
            g.setColour (down ? TE::onPanel : (highlighted ? TE::panelLine : TE::panel));
            g.fillRoundedRectangle (r, TE::radiusBig);
            juce::Path p;
            const float cx = r.getRight() - 14.0f, cy = r.getCentreY();
            p.addTriangle (cx - 4.0f, cy - 2.5f, cx + 4.0f, cy - 2.5f, cx, cy + 3.0f);
            g.setColour (down ? TE::panel : TE::onPanel);
            g.fillPath (p);
            return;
        }

        g.setColour (down ? TE::ink : (highlighted ? TE::keyHi : TE::key));
        g.fillRoundedRectangle (r, TE::radius);
        g.setColour (TE::ink.withAlpha (0.85f));
        g.drawRoundedRectangle (r, TE::radius, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool down) override
    {
        const bool title = (bool) b.getProperties()["presetTitle"], menu = (bool) b.getProperties()["menuButton"];
        if (title || menu)
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.setColour ((down ? TE::panel : TE::onPanel).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
            auto r = b.getLocalBounds().reduced (9, 2);
            r.removeFromRight (14);
            g.drawText (b.getButtonText(), r, title ? juce::Justification::centred : juce::Justification::centredLeft, true);
            return;
        }
        juce::LookAndFeel_V4::drawButtonText (g, b, highlighted, down);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (TE::panel);
        g.fillRoundedRectangle (r, TE::radius);

        juce::Path p;
        const float cx = (float) w - 11.0f, cy = (float) h * 0.5f;
        p.addTriangle (cx - 3.5f, cy - 2.0f, cx + 3.5f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (TE::onPanel);
        g.fillPath (p);
    }
};
