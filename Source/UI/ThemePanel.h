#pragma once
#include <array>
#include <functional>
#include <juce_audio_utils/juce_audio_utils.h>
#include "TELookAndFeel.h"

// The THEME panel: pick the body colour and the ink colour on two colour wheels (hue and saturation on the disc,
// brightness on the bar under it), type a hex code, or start from one of the ready-made pairs.

// ---------------------------------------------------------------------------------------------- one colour wheel
class ColourWheel : public juce::Component
{
public:
    std::function<void (juce::Colour)> onChange;        // while dragging
    std::function<void()> onFinished;                    // when the mouse is released

    void setColour (juce::Colour c)
    {
        float hh, ss, vv;
        c.getHSB (hh, ss, vv);
        // keep the hue of a grey (no hue information) so the wheel doesn't jump
        if (ss > 0.001f && vv > 0.001f) h = hh;
        s = ss;
        v = vv;
        rebuildDisc();
        repaint();
    }

    juce::Colour getColour() const { return juce::Colour::fromHSV (h, s, v, 1.0f); }

    void resized() override
    {
        auto r = getLocalBounds();
        bar = r.removeFromBottom (18).reduced (2, 2);
        r.removeFromBottom (6);
        const int d = juce::jmin (r.getWidth(), r.getHeight());
        disc = juce::Rectangle<int> (d, d).withCentre (r.getCentre());
        rebuildDisc();
    }

    void paint (juce::Graphics& g) override
    {
        if (discImage.isValid())
            g.drawImageAt (discImage, disc.getX(), disc.getY());

        // marker on the disc
        const auto m = markerPosition();
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (m.x - 7.0f, m.y - 7.0f, 14.0f, 14.0f, 3.0f);
        g.setColour (juce::Colours::white);
        g.drawEllipse (m.x - 7.0f, m.y - 7.0f, 14.0f, 14.0f, 1.6f);

        // brightness bar: black to the full colour
        const auto full = juce::Colour::fromHSV (h, s, 1.0f, 1.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black, (float) bar.getX(), 0.0f, full, (float) bar.getRight(), 0.0f, false));
        g.fillRoundedRectangle (bar.toFloat(), 4.0f);
        g.setColour (TE::ink);
        g.drawRoundedRectangle (bar.toFloat(), 4.0f, 1.4f);

        const float tx = (float) bar.getX() + v * (float) bar.getWidth();
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (tx - 3.0f, (float) bar.getY() - 2.0f, 6.0f, (float) bar.getHeight() + 4.0f, 2.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (tx - 3.0f, (float) bar.getY() - 2.0f, 6.0f, (float) bar.getHeight() + 4.0f, 2.0f, 1.2f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabbing = bar.expanded (4).contains (e.getPosition()) ? Bar : (disc.contains (e.getPosition()) ? Disc : None);
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (grabbing == Disc)
        {
            const auto c = disc.toFloat().getCentre();
            const float radius = (float) disc.getWidth() * 0.5f;
            const float dx = (float) e.x - c.x, dy = (float) e.y - c.y;
            const float dist = std::sqrt (dx * dx + dy * dy);
            s = juce::jlimit (0.0f, 1.0f, dist / radius);
            float angle = std::atan2 (dy, dx) / juce::MathConstants<float>::twoPi;     // -0.5 .. 0.5
            if (angle < 0.0f) angle += 1.0f;
            h = angle;
            changed();
        }
        else if (grabbing == Bar)
        {
            v = juce::jlimit (0.0f, 1.0f, (float) (e.x - bar.getX()) / (float) juce::jmax (1, bar.getWidth()));
            rebuildDisc();
            changed();
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (grabbing != None && onFinished) onFinished();
        grabbing = None;
    }

private:
    enum Grab { None, Disc, Bar };

    juce::Point<float> markerPosition() const
    {
        const auto c = disc.toFloat().getCentre();
        const float radius = (float) disc.getWidth() * 0.5f;
        const float a = h * juce::MathConstants<float>::twoPi;
        return { c.x + std::cos (a) * s * radius, c.y + std::sin (a) * s * radius };
    }

    void changed()
    {
        repaint();
        if (onChange) onChange (getColour());
    }

    void rebuildDisc()
    {
        const int d = disc.getWidth();
        if (d <= 2) return;
        discImage = juce::Image (juce::Image::ARGB, d, d, true);
        juce::Image::BitmapData data (discImage, juce::Image::BitmapData::writeOnly);
        const float radius = (float) d * 0.5f;
        for (int y = 0; y < d; ++y)
            for (int x = 0; x < d; ++x)
            {
                const float dx = (float) x + 0.5f - radius, dy = (float) y + 0.5f - radius;
                const float dist = std::sqrt (dx * dx + dy * dy);
                if (dist > radius + 0.5f) continue;
                float hue = std::atan2 (dy, dx) / juce::MathConstants<float>::twoPi;
                if (hue < 0.0f) hue += 1.0f;
                const float alpha = juce::jlimit (0.0f, 1.0f, radius + 0.5f - dist);       // soft edge
                data.setPixelColour (x, y, juce::Colour::fromHSV (hue, juce::jmin (1.0f, dist / radius), v, alpha));
            }
    }

    float h = 0.0f, s = 1.0f, v = 1.0f;
    juce::Rectangle<int> disc, bar;
    juce::Image discImage;
    Grab grabbing = None;
};

// ---------------------------------------------------------------------------------------------- the panel
class ThemePanel : public juce::Component
{
public:
    // called whenever a colour changes; `finished` is true when the change is done (mouse released, hex entered, swatch clicked)
    std::function<void (juce::Colour body, juce::Colour ink, bool finished)> onTheme;
    std::function<void()> onClose;

    ThemePanel()
    {
#if ACID_HEARTBREAK
        setSize (588, 480);                                      // room for the neon row
#else
        setSize (588, 424);
#endif

        for (auto* w : { &bodyWheel, &inkWheel })
            addAndMakeVisible (*w);

        bodyWheel.setColour (TE::orange);
        inkWheel.setColour (TE::indigo);

        bodyWheel.onChange   = [this] (juce::Colour c) { bodyHex.setText (hexOf (c), false); push (false); };
        inkWheel.onChange    = [this] (juce::Colour c) { inkHex.setText (hexOf (c), false);  push (false); };
        bodyWheel.onFinished = [this] { push (true); };
        inkWheel.onFinished  = [this] { push (true); };

        setupHex (bodyHex, bodyWheel, TE::orange);
        setupHex (inkHex,  inkWheel,  TE::indigo);

        swapBtn.onClick  = [this] { applyPair (inkWheel.getColour(), bodyWheel.getColour()); };
        resetBtn.onClick = [this]
        {
#if ACID_HEARTBREAK
            TE::setNeon (TE::defaultNeon);
#endif
            applyPair (TE::defaultBody, TE::defaultInk);
        };
        doneBtn.onClick  = [this] { if (onClose) onClose(); };
        for (auto* b : { &swapBtn, &resetBtn, &doneBtn })
            addAndMakeVisible (*b);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18, 14);
        r.removeFromTop (22);                                   // titles are painted
        auto top = r.removeFromTop (230);
        auto left = top.removeFromLeft (top.getWidth() / 2 - 8);
        top.removeFromLeft (16);
        auto right = top;

        bodyWheel.setBounds (left.removeFromTop (204).withTrimmedLeft (4).withTrimmedRight (4));
        bodyHex.setBounds (left.withSizeKeepingCentre (110, 22));
        inkWheel.setBounds (right.removeFromTop (204).withTrimmedLeft (4).withTrimmedRight (4));
        inkHex.setBounds (right.withSizeKeepingCentre (110, 22));

        r.removeFromTop (8);
        pairsArea = r.removeFromTop (74);
        r.removeFromTop (8);
#if ACID_HEARTBREAK
        neonArea = r.removeFromTop (48);
        r.removeFromTop (8);
        for (int i = 0; i < (int) kNeons.size(); ++i)
            neonTiles[(size_t) i] = juce::Rectangle<int> (neonArea.getX() + i * 44, neonArea.getY() + 18, 30, 26);
#endif
        auto buttons = r.removeFromTop (28);
        doneBtn.setBounds (buttons.removeFromRight (96));
        buttons.removeFromRight (8);
        resetBtn.setBounds (buttons.removeFromRight (96));
        buttons.removeFromRight (8);
        swapBtn.setBounds (buttons.removeFromRight (96));

        // swatch tiles: two rows of six
        const int cols = 6, tile = 42, gap = 6;
        const int x0 = pairsArea.getX();
        for (int i = 0; i < (int) kPairs.size(); ++i)
            tiles[(size_t) i] = juce::Rectangle<int> (x0 + (i % cols) * (tile + gap + 40), pairsArea.getY() + 14 + (i / cols) * 30, tile, 24);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (TE::bg);
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f);
        g.setColour (TE::ink);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 8.0f, 2.0f);

        g.setFont (TE::mono (11.0f, true));
        g.setColour (TE::grey);
        auto r = getLocalBounds().reduced (18, 14);
        auto titles = r.removeFromTop (22);
        auto a = titles.removeFromLeft (titles.getWidth() / 2);
        g.drawText ("BODY COLOUR", a, juce::Justification::centred, false);
        g.drawText ("INK COLOUR",  titles, juce::Justification::centred, false);

        auto pairsTitle = pairsArea.withHeight (14);
        g.drawText ("OR START FROM A PAIR", pairsTitle, juce::Justification::centredLeft, false);

#if ACID_HEARTBREAK
        g.setColour (TE::grey);
        g.setFont (TE::mono (11.0f, true));
        g.drawText ("NEON ACCENT  (DISPLAYS, KNOB POINTERS, VELOCITY BARS)", neonArea.withHeight (14), juce::Justification::centredLeft, false);
        for (int i = 0; i < (int) kNeons.size(); ++i)
        {
            const auto t = neonTiles[(size_t) i].toFloat();
            g.setColour (TE::panel);                                      // shown on a dark tile, like it appears in the plugin
            g.fillRoundedRectangle (t, 4.0f);
            g.setColour (juce::Colour (kNeons[(size_t) i]));
            g.fillRoundedRectangle (t.reduced (7.0f, 8.0f), 2.0f);
            if (juce::Colour (kNeons[(size_t) i]) == TE::neon)
            {
                g.setColour (TE::ink);
                g.drawRoundedRectangle (t.expanded (2.0f), 5.0f, 1.8f);
            }
        }
#endif

        // pairs: a tile in the body colour with the ink colour as a stripe, and its name
        for (int i = 0; i < (int) kPairs.size(); ++i)
        {
            const auto t = tiles[(size_t) i].toFloat();
            g.setColour (juce::Colour (kPairs[(size_t) i].body));
            g.fillRoundedRectangle (t, 4.0f);
            g.setColour (juce::Colour (kPairs[(size_t) i].ink));
            g.fillRoundedRectangle (t.withTrimmedLeft (t.getWidth() * 0.5f).reduced (0.0f, 0.0f), 4.0f);
            g.fillRect (t.withTrimmedLeft (t.getWidth() * 0.5f).withWidth (4.0f));
            g.setColour (TE::ink);
            g.drawRoundedRectangle (t, 4.0f, 1.4f);

            g.setColour (TE::num);
            g.setFont (TE::mono (9.0f, true));
            g.drawText (kPairs[(size_t) i].name, juce::Rectangle<float> (t.getRight() + 3.0f, t.getY(), 38.0f, t.getHeight()), juce::Justification::centredLeft, false);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
#if ACID_HEARTBREAK
        for (int i = 0; i < (int) kNeons.size(); ++i)
            if (neonTiles[(size_t) i].expanded (3).contains (e.getPosition()))
            {
                TE::setNeon (juce::Colour (kNeons[(size_t) i]));
                push (true);                                              // saves and repaints like any colour change
                repaint();
                return;
            }
#endif
        for (int i = 0; i < (int) kPairs.size(); ++i)
            if (tiles[(size_t) i].expanded (2).contains (e.getPosition()))
                applyPair (juce::Colour (kPairs[(size_t) i].body), juce::Colour (kPairs[(size_t) i].ink));
    }

    // let the host component know the theme was changed from outside (e.g. reset)
    void showColours (juce::Colour body, juce::Colour ink)
    {
        bodyWheel.setColour (body);
        inkWheel.setColour (ink);
        bodyHex.setText (hexOf (body), false);
        inkHex.setText (hexOf (ink), false);
    }

private:
    struct Pair { const char* name; juce::uint32 body, ink; };
    static inline const std::array<Pair, 12> kPairs { {
        { "ACID",    0xffff653f, 0xff3730aa },
        { "LEMON",   0xfff6e92b, 0xff1a1a1a },
        { "LIME",    0xffb6f500, 0xff2b0a57 },
        { "BUBBLE",  0xffff8fb1, 0xff1b2a6b },
        { "CREAM",   0xfff8e0a4, 0xff6c1a1a },
        { "LAGOON",  0xff31aaa9, 0xfff8e0a4 },
        { "MINT",    0xffbdf2d0, 0xff0e4d3a },
        { "SKY",     0xff8ec9ff, 0xffd4161c },
        { "PAPER",   0xffd9d9d9, 0xff111111 },
        { "SIGNAL",  0xffe0301e, 0xfffff1d6 },
        { "NIGHT",   0xff121212, 0xffff653f },
        { "LILAC",   0xffc9b6ff, 0xff2a1068 } } };

#if ACID_HEARTBREAK
    static inline const std::array<juce::uint32, 8> kNeons { { 0xffc6ff00, 0xff00f0ff, 0xffff2bd6, 0xffffe600, 0xff2bff9a, 0xfff4f4f4, 0xffff3b30, 0xff4d8bff } };
    std::array<juce::Rectangle<int>, 8> neonTiles {};
    juce::Rectangle<int> neonArea;
#endif

    static juce::String hexOf (juce::Colour c) { return "#" + c.toDisplayString (false).toUpperCase(); }

    void setupHex (juce::TextEditor& e, ColourWheel& wheel, juce::Colour initial)
    {
        e.setText (hexOf (initial), false);
        e.setJustification (juce::Justification::centred);
        e.setFont (TE::mono (12.0f, true));
        e.setInputRestrictions (7, "#0123456789abcdefABCDEF");
        e.setSelectAllWhenFocused (true);
        auto commit = [this, &e, &wheel]
        {
            auto t = e.getText().trim().removeCharacters ("#");
            if (t.length() == 6 && t.containsOnly ("0123456789abcdefABCDEF"))
            {
                wheel.setColour (juce::Colour::fromString ("ff" + t));
                push (true);
            }
            e.setText (hexOf (wheel.getColour()), false);
        };
        e.onReturnKey = commit;
        e.onFocusLost = commit;
        addAndMakeVisible (e);
    }

    void applyPair (juce::Colour body, juce::Colour ink)
    {
        showColours (body, ink);
        push (true);
    }

    void push (bool finished)
    {
        if (onTheme) onTheme (bodyWheel.getColour(), inkWheel.getColour(), finished);
    }

    ColourWheel bodyWheel, inkWheel;
    juce::TextEditor bodyHex, inkHex;
    juce::TextButton swapBtn { "SWAP" }, resetBtn { "RESET" }, doneBtn { "DONE" };
    juce::Rectangle<int> pairsArea;
    std::array<juce::Rectangle<int>, 12> tiles {};
};

// ---------------------------------------------------------------------------------------------- overlay inside the editor
// Shades the plugin and shows the panel in the middle; a click outside the panel closes it.
class ThemeOverlay : public juce::Component
{
public:
    std::function<void()> onClose;
    ThemePanel panel;

    ThemeOverlay()
    {
        addAndMakeVisible (panel);
        panel.onClose = [this] { if (onClose) onClose(); };
    }

    void resized() override
    {
        panel.setCentrePosition (getLocalBounds().getCentre());
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.35f));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! panel.getBounds().contains (e.getPosition()) && onClose)
            onClose();
    }
};
