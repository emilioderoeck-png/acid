#pragma once
// A Skin draws the parts of the instrument: the deck behind each section, the knobs, keys, tabs, sequencer steps, sliders,
// choice boxes, graphs and hover help, and it can replace what a note does to the background. The base class is the look
// the plugin has always had; a character gets its own by overriding the parts it wants and returning itself from current().
// Pages and views only ever talk to Skins::current(): they never test for a theme themselves.
//
// Included from TELookAndFeel.h, after namespace TE (it needs the theme colours).

namespace Skins
{
    // ------------------------------------------------------------------------------------------ what a skin is told
    struct KnobLook
    {
        juce::Rectangle<int> area;                  // the room the dial has
        float pos = 0.0f;                           // 0..1
        float a0 = 0.0f, a1 = 1.0f;                 // JUCE angles (0 = up, clockwise)
        bool bipolar = false, star = false, dragging = false;
        int key = 0;                                // fixed for a control's position: any irregularity comes from it

        float angle() const { return a0 + pos * (a1 - a0); }
        float from() const { return bipolar ? a0 + 0.5f * (a1 - a0) : a0; }
    };

    // a switch (on/off), a button you press (momentary) or a page tab
    struct KeyLook { juce::Rectangle<int> bounds; bool on = false, hover = false, down = false, momentary = false; int key = 0; };

    enum StepKind { kGate = 0, kAccent, kSlide, kTie };
    struct StepLook { juce::Rectangle<int> bounds; int kind = kGate; bool on = false, hover = false, down = false; int key = 0; };

    struct GraphColours { juce::Colour title, grid, line, second, handle; };
    enum GraphLine { kMainLine = 0, kGhostLine, kSecondLine };

    struct NoteEvent { int note = 60; float vel = 0.7f; bool accent = false, slide = false, rest = false; };

    // dark or pale writing on a lit key, whichever reads better on that colour
    inline juce::Colour litText (juce::Colour on)
    {
        auto lum = [] (juce::Colour c)
        {
            auto f = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
            return 0.2126f * f (c.getFloatRed()) + 0.7152f * f (c.getFloatGreen()) + 0.0722f * f (c.getFloatBlue());
        };
        const juce::Colour dark (0xff050506), pale (0xfff1ece0);
        const float l = lum (on) + 0.05f;
        return l / (lum (dark) + 0.05f) > (lum (pale) + 0.05f) / l ? dark : pale;
    }

    // ------------------------------------------------------------------------------------------ the default skin
    struct Skin
    {
        virtual ~Skin() = default;

        // ---- decks: one quiet, plain shape behind each section, so words never sit on the background
        virtual juce::Colour deckFill() const
        {
            const bool light = Monsters::kThemes[(size_t) TE::monster].light;
            return (light ? TE::bg.interpolatedWith (juce::Colours::white, 0.45f) : TE::bg.interpolatedWith (juce::Colours::black, 0.10f)).withAlpha (0.90f);
        }
        virtual void drawDeck (juce::Graphics& g, juce::Rectangle<int> r, int /*key*/)
        {
            g.setColour (deckFill());
            g.fillRect (r.getX() + 4, r.getY(), r.getWidth() - 8, 2);
            g.fillRect (r.getX() + 2, r.getY() + 2, r.getWidth() - 4, 2);
            g.fillRect (r.getX(), r.getY() + 4, r.getWidth(), r.getHeight() - 8);
            g.fillRect (r.getX() + 2, r.getBottom() - 4, r.getWidth() - 4, 2);
            g.fillRect (r.getX() + 4, r.getBottom() - 2, r.getWidth() - 8, 2);
        }

        // ---- knobs: a ring of LED segments round a chunky pixel cap
        virtual void drawKnob (juce::Graphics& g, const KnobLook& k)
        {
            const int d = juce::jmin (k.area.getWidth(), k.area.getHeight()) - 6;
            const juce::Point<int> c (k.area.getX() + k.area.getWidth() / 2, k.area.getY() + k.area.getHeight() / 2);
            const int r = juce::jmax (8, d / 2);
            const float a = k.angle(), from = k.from();
            const float lo = juce::jmin (from, a), hi = juce::jmax (from, a);

            // lit segments in the accent colour, unlit ones as dim dots
            const int n = 24, seg = r >= 22 ? 4 : 3;
            const float step = (k.a1 - k.a0) / (float) (n - 1);
            const float rr = (float) r - 1.5f;
            for (int i = 0; i < n; ++i)
            {
                const float ang = k.a0 + (float) i * step;
                const bool lit = k.bipolar ? (ang >= lo - step * 0.5f && ang <= hi + step * 0.5f && std::abs (a - from) > step * 0.4f)
                                           : ang <= a + step * 0.5f && k.pos > 0.001f;
                const int px = c.x + juce::roundToInt (std::sin (ang) * rr), py = c.y - juce::roundToInt (std::cos (ang) * rr);     // JUCE angles start at the top
                if (lit) { g.setColour (TE::accent); g.fillRect (px - seg / 2, py - seg / 2, seg, seg); }
                else     { g.setColour (TE::line);   g.fillRect (px - 1, py - 1, 2, 2); }
            }

            // the cap: a chunky pixel disc with a hard shadow, a bevel glint and a blocky pointer
            const int kr = juce::jmax (5, r - 7);
            TE::Pixel::disc (g, c.x + 2, c.y + 2, kr + 1, TE::line);
            TE::Pixel::disc (g, c.x, c.y, kr + 1, TE::ink);
            TE::Pixel::disc (g, c.x, c.y, kr, TE::panel);
            g.setColour (TE::panelGrey.withAlpha (0.8f));
            const int gx = c.x - (int) ((float) kr * 0.55f) - 1, gy = c.y - (int) ((float) kr * 0.55f) - 1;
            g.fillRect (gx, gy, 3, 2);
            g.fillRect (gx - 1, gy + 2, 2, 2);

            const float t0 = (float) kr * 0.25f, t1 = (float) kr - 1.0f;
            g.setColour (TE::glow);
            for (float t = t0; t <= t1; t += 1.0f)
                g.fillRect (c.x + juce::roundToInt (std::sin (a) * t) - 1, c.y - juce::roundToInt (std::cos (a) * t) - 1, 2, 2);
            g.setColour (TE::onPanel);
            g.fillRect (c.x + juce::roundToInt (std::sin (a) * t1) - 1, c.y - juce::roundToInt (std::cos (a) * t1) - 1, 2, 2);
        }

        // ---- keys
        virtual void drawKey (juce::Graphics& g, const KeyLook& k)
        {
            auto body = k.bounds.withTrimmedRight (2).withTrimmedBottom (2);
            if (k.down) body.translate (2, 2);
            else        TE::Pixel::notched (g, body.translated (2, 2), 2, k.on && ! k.momentary ? TE::ink : TE::line);
            const auto fill = k.momentary ? (k.down || k.hover ? TE::keyHi : TE::key)
                                          : (k.on ? TE::accent : (k.hover ? TE::keyHi : TE::key));
            TE::Pixel::box (g, body, fill, TE::ink);
        }
        virtual juce::Colour keyText (const KeyLook& k) const { return k.on && ! k.momentary ? litText (TE::accent) : TE::num; }

        // ---- page tabs: real keys; the open page is lit, each has a small stepped arrow
        virtual void drawTab (juce::Graphics& g, const KeyLook& k, const juce::String& text)
        {
            auto body = k.bounds.withTrimmedRight (6).withTrimmedBottom (4).withTrimmedTop (1);
            if (k.down) body.translate (2, 2);
            else        TE::Pixel::notched (g, body.translated (3, 3), 2, k.on ? TE::ink : TE::line);
            TE::Pixel::box (g, body, k.on ? TE::accent : (k.hover ? TE::keyHi : TE::key), TE::ink);

            const auto col = k.on ? litText (TE::accent) : (k.hover ? TE::ink : TE::num);
            g.setColour (col);
            g.setFont (TE::mono (12.0f, true));
            g.drawText (text, body.withTrimmedLeft (16).withTrimmedRight (4), juce::Justification::centredLeft, false);

            const int ax = body.getX() + 7, ay = body.getCentreY();
            g.setColour (col);
            if (k.on) for (int i = 0; i < 3; ++i) g.fillRect (ax - 3 + i, ay - 1 + i, 7 - 2 * i, 1);
            else      for (int i = 0; i < 3; ++i) g.fillRect (ax - 1 + i, ay - 3 + i, 1, 7 - 2 * i);
        }

        // ---- sequencer steps
        virtual void drawStep (juce::Graphics& g, const StepLook& s)
        {
            KeyLook k; k.bounds = s.bounds; k.on = s.on; k.hover = s.hover; k.down = s.down; k.key = s.key;
            drawKey (g, k);
        }

        // ---- sliders: a dashed track, lit from the zero point to the thumb
        virtual void drawSlider (juce::Graphics& g, juce::Rectangle<int> r, int pos, int zero, bool horizontal, bool bipolar, int /*key*/)
        {
            const int a = juce::jmin (zero, pos), b = juce::jmax (zero, pos);
            auto put = [&g] (int x, int y, int w, int h, juce::Colour c) { g.setColour (c); g.fillRect (x, y, w, h); };
            if (horizontal)
            {
                const int cy = r.getY() + r.getHeight() / 2;
                for (int xx = r.getX(); xx + 4 <= r.getRight(); xx += 6)
                    put (xx, cy - 1, 4, 3, xx + 4 > a && xx < b ? TE::accent : TE::line);
                if (bipolar) put (zero - 1, cy - 5, 2, 10, TE::grey);
                const int th = juce::jmin (18, r.getHeight() - 2);
                const juce::Rectangle<int> thumb (pos - 4, cy - th / 2, 8, th);
                put (thumb.getX() + 2, thumb.getY() + 2, 8, th, TE::line);
                put (thumb.getX(), thumb.getY(), 8, th, TE::ink);
                put (thumb.getX() + 2, thumb.getY() + 3, 2, th - 6, TE::bg.withAlpha (0.55f));
            }
            else
            {
                const int cx = r.getX() + r.getWidth() / 2;
                for (int yy = r.getY(); yy + 4 <= r.getBottom(); yy += 6)
                    put (cx - 1, yy, 3, 4, yy + 4 > a && yy < b ? TE::accent : TE::line);
                const int tw = juce::jmin (22, r.getWidth() - 4);
                const juce::Rectangle<int> thumb (cx - tw / 2, pos - 4, tw, 8);
                put (thumb.getX() + 2, thumb.getY() + 2, tw, 8, TE::line);
                put (thumb.getX(), thumb.getY(), tw, 8, TE::ink);
                put (thumb.getX() + 3, thumb.getY() + 3, tw - 6, 2, TE::bg.withAlpha (0.55f));
            }
        }

        // ---- choice boxes, the preset title and the menu buttons: a dark field with a stepped drop arrow
        virtual void drawBox (juce::Graphics& g, juce::Rectangle<int> r, bool hover, bool down, int arrowInset)
        {
            TE::Pixel::box (g, r, down ? TE::onPanel : (hover ? TE::panelLine : TE::panel), down ? TE::onPanel : TE::panelLine);
            TE::Pixel::arrowDown (g, r.getRight() - arrowInset, r.getCentreY() - 2, down ? TE::panel : TE::onPanel);
        }
        virtual juce::Colour boxText (bool down) const { return down ? TE::panel : TE::onPanel; }

        // ---- the displays
        virtual GraphColours graphColours() const { return { TE::panelGrey, TE::panelLine, TE::glow, TE::glow.withAlpha (0.55f), TE::panel }; }
        virtual void drawGraphFrame (juce::Graphics& g, juce::Rectangle<int> b)
        {
            g.setColour (TE::panel);
            g.fillRoundedRectangle (b.toFloat(), 3.0f);
            g.setColour (TE::onPanel.withAlpha (0.10f));                        // a fine inner edge, like a bezel
            g.drawRoundedRectangle (b.toFloat().reduced (0.5f), 3.0f, 1.0f);
        }
        virtual void strokeGraph (juce::Graphics& g, const juce::Path& p, int line, float thickness)
        {
            const auto cols = graphColours();
            if (line == kGhostLine)
            {
                juce::Path dashed;
                const float dashes[] = { 3.0f, 4.0f };
                juce::PathStrokeType (thickness).createDashedStroke (dashed, p, dashes, 2);
                g.setColour (cols.line);
                g.fillPath (dashed);
                return;
            }
            g.setColour (line == kSecondLine ? cols.second : cols.line);
            g.strokePath (p, juce::PathStrokeType (thickness));
        }

        // ---- the square points you drag on a graph
        virtual void drawHandle (juce::Graphics& g, juce::Point<float> p, bool /*held*/)
        {
            const auto cols = graphColours();
            g.setColour (cols.handle);
            g.fillRect (juce::Rectangle<float> (7.0f, 7.0f).withCentre (p));
            g.setColour (cols.line);
            g.drawRect (juce::Rectangle<float> (7.0f, 7.0f).withCentre (p), 1.5f);
        }

        // ---- hover help
        virtual void drawTooltip (juce::Graphics& g, int w, int h)
        {
            g.setColour (deckFill().withAlpha (1.0f));
            g.fillRect (0, 0, w, h);
            g.setColour (TE::ink);
            g.drawRect (0, 0, w, h, 2);
        }
        virtual juce::Colour tooltipText() const { return TE::ink; }

        // ---- the background. A skin that says ownsBackground() replaces the shared beams of light with its own.
        virtual bool ownsBackground() const { return false; }
        virtual void note (const NoteEvent&) {}
        virtual bool update (float /*dt*/, float /*level*/) { return false; }       // true: the background changed
        virtual void drawBehind (juce::Graphics&, juce::Rectangle<int> /*area*/, const std::vector<juce::Rectangle<int>>& /*decks*/) {}
    };

    inline Skin& current()
    {
        static Skin plain;                                  // every character wears the default one until it has its own
        return plain;
    }
}
