// Draggable parameter controls: the talk lens, the four emblem dials, the faders and the details rows.
#pragma once
#include "Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <functional>

namespace visor
{
/** Smoothed copy of the engine meters, refreshed on every animation tick. */
struct Live
{
    float band[32] = {};
    float level = 0.f, outLevel = 0.f;
    double silentFor = 100.0;
    int notes[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    float pitch = 0.f, keyConfidence = 0.f;
    int activePad = 0, detKey = -1, detScale = -1;
    double time = 0.0;
};

using HelpFn = std::function<void (const juce::String&)>;

class ParamControl : public juce::Component
{
public:
    ParamControl (juce::RangedAudioParameter& p, const juce::String& title, const juce::String& helpText, HelpFn h)
        : param (p), name (title), help (helpText), showHelp (std::move (h))
    {
        setTitle (title);
        setDescription (helpText);
        setHelpText (helpText);
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        setRepaintsOnMouseActivity (true);
    }

    float norm() const                 { return param.getValue(); }
    float real() const                 { return param.convertFrom0to1 (param.getValue()); }
    juce::String valueText() const     { return format ? format (real()) : param.getCurrentValueAsText(); }
    std::function<juce::String (float)> format;

    virtual void poll (const Live&)
    {
        if (! juce::exactlyEqual (norm(), shown)) { shown = norm(); repaint(); }
    }

    void set (float n)
    {
        param.beginChangeGesture();
        param.setValueNotifyingHost (juce::jlimit (0.f, 1.f, n));
        param.endChangeGesture();
        poll (lastLive);
        repaint();
    }

    void mouseEnter (const juce::MouseEvent&) override { if (showHelp) showHelp (name + ". " + help); }
    void mouseExit  (const juce::MouseEvent&) override { if (showHelp) showHelp ({}); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        dragging = true;
        dragNorm = norm();
        lastY = e.position.y;
        param.beginChangeGesture();
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float step = (lastY - e.position.y) / (e.mods.isShiftDown() ? 2000.0f : dragRange());
        lastY = e.position.y;
        dragNorm = juce::jlimit (0.f, 1.f, dragNorm + step);
        param.setValueNotifyingHost (dragNorm);
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging) param.endChangeGesture();
        dragging = false;
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        param.setValueNotifyingHost (param.getDefaultValue());
        dragNorm = param.getDefaultValue();
        repaint();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (dragging || w.isInertial) return;
        const float d = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.f : 1.f);
        if (juce::exactlyEqual (d, 0.f)) return;
        if (isStepped()) set (norm() + (d > 0 ? 1.f : -1.f) / (float) (param.getNumSteps() - 1));
        else             set (norm() + d * (e.mods.isShiftDown() ? 0.03f : 0.25f));
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        const float s = isStepped() ? 1.f / (float) (param.getNumSteps() - 1) : (k.getModifiers().isShiftDown() ? 0.005f : 0.05f);
        const int c = k.getKeyCode();
        if (c == juce::KeyPress::upKey   || c == juce::KeyPress::rightKey) { set (norm() + s); return true; }
        if (c == juce::KeyPress::downKey || c == juce::KeyPress::leftKey)  { set (norm() - s); return true; }
        if (c == juce::KeyPress::homeKey || c == juce::KeyPress::backspaceKey) { set (param.getDefaultValue()); return true; }
        return false;
    }
    void focusGained (FocusChangeType) override { if (showHelp) showHelp (name + ". " + help); repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

    bool isStepped() const { return param.getNumSteps() > 1 && param.getNumSteps() <= 16; }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Value : juce::AccessibilityValueInterface
        {
            explicit Value (ParamControl& c) : o (c) {}
            bool isReadOnly() const override                  { return false; }
            double getCurrentValue() const override           { return o.real(); }
            juce::String getCurrentValueAsString() const override { return o.valueText(); }
            void setValue (double v) override                 { o.set (o.param.convertTo0to1 ((float) v)); }
            void setValueAsString (const juce::String& s) override { o.set (o.param.getValueForText (s)); }
            AccessibleValueRange getRange() const override
            {
                const auto r = o.param.getNormalisableRange();
                return { { r.start, r.end }, juce::jmax (0.01f, r.interval) };
            }
            ParamControl& o;
        };
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
    }

protected:
    virtual float dragRange() const { return isStepped() ? 22.0f * (float) (param.getNumSteps() - 1) : 200.0f; }
    bool hot() const { return dragging || isMouseOver() || hasKeyboardFocus (false); }

    juce::RangedAudioParameter& param;
    juce::String name, help;
    HelpFn showHelp;
    float shown = -1.f;
    Live lastLive;

private:
    bool dragging = false;
    float dragNorm = 0.f, lastY = 0.f;
};

// ================================================================ value and name under a dial
/** The figure big in the display face, its unit small; the name underneath. y is the top of the figure. */
inline void valueAndName (juce::Graphics& g, float cx, float y, const juce::String& name, const juce::String& value, bool hot)
{
    const int space = value.lastIndexOfChar (' ');
    auto number = space > 0 ? value.substring (0, space) : value;
    auto unit   = space > 0 ? value.substring (space + 1) : juce::String();
    const auto small = label (15.0f);
    const float room = 96.0f - (unit.isEmpty() ? 0.0f : textWidth (small, unit) + 4.0f);
    const auto big = fit (number, 34.0f, room);
    const float nw = textWidth (big, number), uw = unit.isEmpty() ? 0.0f : textWidth (small, unit) + 4.0f;
    const float x = cx - (nw + uw) * 0.5f;
    text (g, number, { x, y, nw + 2, 28 }, big, col::bright);
    if (unit.isNotEmpty())
        text (g, unit, { x + nw + 4, y + 8, uw, 18 }, small, col::silver);
    text (g, name, { cx - 75, y + 31, 150, 22 }, display (18.0f), hot ? col::bright : col::silver, juce::Justification::horizontallyCentred);
}

// ================================================================ TALK: the glass lens
class TalkLens : public ParamControl
{
public:
    // component is 260 x 262, lens centred at (130, 122)
    static constexpr float cx = 130.f, cy = 122.f, radius = 118.f;
    using ParamControl::ParamControl;

    bool hitTest (int x, int y) override { return juce::Point<float> ((float) x, (float) y).getDistanceFrom ({ cx, cy }) <= radius + 6.f; }

    void poll (const Live& live) override
    {
        float diff = 0.f;
        for (int i = 0; i < 32; ++i) diff += std::abs (live.band[i] - lastLive.band[i]);
        const bool moved = diff > 0.04f || std::abs (live.level - lastLive.level) > 0.01f;
        if (moved) lastLive = live;
        if (moved || ! juce::exactlyEqual (norm(), shown)) { shown = norm(); repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Point<float> c (cx, cy);
        const juce::Rectangle<float> disc (cx - radius, cy - radius, radius * 2, radius * 2);
        const float t = norm(), lv = lastLive.level;

        // dark glass
        juce::ColourGradient glass (juce::Colour (0xf80b0d0f), cx + 14, cy + 20, juce::Colour (0xc4171b1e), cx - radius, cy - radius, true);
        glass.addColour (0.7, juce::Colour (0xf4101316));
        g.setGradientFill (glass);
        g.fillEllipse (disc);

        // halftone picture of the sound source: filter-bank columns -> an open mouth with a wave in it
        const float pitch = 9.6f, mouthY = -34.f;
        for (int iy = -11; iy <= 2; ++iy)
            for (int ix = -11; ix <= 11; ++ix)
            {
                const float dx = (float) ix * pitch, dy = (float) iy * pitch;
                if (dx * dx + dy * dy > 106.f * 106.f) continue;

                // A: seven columns, two dots wide, one dot gap
                float a = 0.f;
                const int k = ix + 10;
                if (k >= 0 && k <= 20 && k % 3 != 2)
                {
                    static const float prof[7] = { 34, 58, 88, 68, 92, 62, 38 };
                    const int col = k / 3;
                    float h = prof[col];
                    float e = 0.f;
                    for (int b = col * 4; b < col * 4 + 4; ++b) e = juce::jmax (e, lastLive.band[b]);
                    h = h * (1.0f - 0.5f * juce::jmin (1.f, lv * 2.f)) + e * 100.f * juce::jmin (1.f, lv * 2.f);
                    a = juce::jlimit (0.f, 1.f, (dy - (20.f - h)) / pitch + 0.5f);
                    if (dy > 20.f) a = 0.f;
                }

                // B: lips around a wave
                const float rx = 82.f, ry = 36.f + 14.f * lv;
                const float py = dy - mouthY;
                const float q = std::sqrt (dx * dx / (rx * rx) + py * py / (ry * ry));
                // upper lip dips in the middle
                const float dip = py < 0 ? 9.f * std::exp (-dx * dx / 260.f) : 0.f;
                const float ringD = std::abs (q - 1.f) * ry + (std::abs (dx) < 30.f ? std::abs (dip) * 0.3f : 0.f);
                float b = juce::jlimit (0.f, 1.f, (12.f - ringD) / 6.f);
                const float wave = std::abs (py - (9.f + 10.f * lv) * std::sin (dx * 0.105f + (float) lastLive.time * 6.0f * (lv > 0.02f)));
                if (q < 0.72f) b = juce::jmax (b, juce::jlimit (0.f, 1.f, (10.f - wave) / 5.f));

                const float m = a + (b - a) * t;
                const float r = 1.05f + m * (3.5f + 0.9f * lv);
                auto colour = col::silver.withAlpha (0.20f + 0.80f * m);
                if (m > 0.05f && lv > 0.01f)
                {
                    const float where = 0.25f + 0.75f * juce::jlimit (0.f, 1.f, 0.5f - dy / 150.f + dx / 400.f);
                    colour = colour.interpolatedWith (heat (where), juce::jmin (1.f, lv * 2.4f) * juce::jmin (1.f, m * 1.6f));
                }
                g.setColour (colour);
                g.fillEllipse (cx + dx - r, cy + dy - r, r * 2, r * 2);
            }

        // value
        const auto number = juce::String (juce::roundToInt (t * 100.f));
        text (g, number, { cx - 100, cy + 30, 200, 50 }, display (58.0f), col::bright, juce::Justification::horizontallyCentred);
        text (g, "Talk", { cx - 60, cy + 82, 120, 22 }, display (20.0f), col::silver, juce::Justification::horizontallyCentred);

        // thin bright rim, and the value as a heat arc just inside it
        g.setColour (hot() ? col::bright : col::silver);
        g.drawEllipse (disc.reduced (1.0f), stroke);
        const float ar = radius - 7.f;
        if (t > 0.005f)
        {
            const int n = juce::jmax (1, (int) (t * 40.f));
            for (int i = 0; i < n; ++i)
            {
                const float s0 = -2.356f + 4.712f * t * (float) i / (float) n, s1 = -2.356f + 4.712f * t * (float) (i + 1) / (float) n;
                juce::Path seg;
                seg.addCentredArc (cx, cy, ar, ar, 0, s0, s1 + 0.012f, true);
                g.setColour (heat (0.2f + 0.8f * t * ((float) i + 0.5f) / (float) n));
                strokePath (g, seg, 5.0f);
            }
        }
        {
            const float a = -2.356f + 4.712f * t;
            g.setColour (col::bright);
            g.drawLine (cx + std::sin (a) * (ar - 6.f), cy - std::cos (a) * (ar - 6.f),
                        cx + std::sin (a) * (ar + 5.f), cy - std::cos (a) * (ar + 5.f), 3.0f);
        }

        // end labels
        text (g, "Vocoder", { 12, 237, 90, 20 }, label (14.0f), t < 0.5f ? col::bright : col::dim);
        text (g, "Talkbox", { 158, 237, 90, 20 }, label (14.0f), t > 0.5f ? col::bright : col::dim, juce::Justification::right);
        const float x0 = 80.f, x1 = 180.f, y = 247.f;
        g.setColour (col::line);
        g.fillRect (x0, y - 1, x1 - x0, stroke);
        g.setColour (col::bright);
        g.fillEllipse (x0 + (x1 - x0) * t - 4.5f, y - 4.5f, 9.f, 9.f);
    }
};

// ================================================================ the four emblem dials
/** Each dial is its emblem: the silhouette itself changes with the value and carries the heat. */
class Emblem : public ParamControl
{
public:
    enum Kind { formant, clarity, heatDial, space };
    // component is 170 x 204, emblem centred at (85, 80), about 150 across
    static constexpr float cx = 85.f, cy = 86.f, weight = 5.f;
    static constexpr float inkTop = 12.f;    // nothing is drawn above this

    Emblem (Kind k, juce::RangedAudioParameter& p, const juce::String& title, const juce::String& helpText, HelpFn h)
        : ParamControl (p, title, helpText, std::move (h)), kind (k) {}

    void paint (juce::Graphics& g) override
    {
        const float v = norm();
        switch (kind)
        {
            case formant:  globe (g, v * 2.f - 1.f); break;
            case clarity:  star (g, v); break;
            case heatDial: sun (g, v); break;
            case space:    rings (g, v); break;
        }
        valueAndName (g, cx, 150.f, name, valueText(), hot());
    }

private:
    juce::Colour ink() const { return hot() ? col::bright : col::silver; }

    /** A heat arc along an ellipse, from angle a0 to a1 (0 = up, clockwise). */
    static void heatArc (juce::Graphics& g, float x, float y, float rx, float ry, float a0, float a1, float width, float t0, float t1)
    {
        const float lo = juce::jmin (a0, a1), hi = juce::jmax (a0, a1);
        if (hi - lo < 0.01f) return;
        const int n = juce::jmax (1, (int) ((hi - lo) / 0.12f));
        for (int i = 0; i < n; ++i)
        {
            const float s = lo + (hi - lo) * (float) i / (float) n, e = lo + (hi - lo) * (float) (i + 1) / (float) n;
            const float at = a1 >= a0 ? ((float) i + 0.5f) / (float) n : 1.0f - ((float) i + 0.5f) / (float) n;
            juce::Path seg;
            seg.addCentredArc (x, y, rx, ry, 0, s, juce::jmin (hi, e + 0.015f), true);
            g.setColour (heat (t0 + (t1 - t0) * at));
            strokePath (g, seg, width);
        }
    }

    // Formant: a globe. Down squashes it wide, up pulls it tall and narrow.
    void globe (juce::Graphics& g, float f)
    {
        const float gy = cy - 4.f;
        const float rx = f < 0 ? 56.f - f * 23.f : 56.f - f * 23.f;
        const float ry = f < 0 ? 56.f + f * 10.f : 56.f + f * 2.f;
        juce::Path inner;
        inner.addEllipse (cx - rx * 0.48f, gy - ry, rx * 0.96f, ry * 2);
        inner.startNewSubPath (cx, gy - ry); inner.lineTo (cx, gy + ry);
        for (float k : { -0.52f, 0.f, 0.52f })
        {
            const float w = rx * std::sqrt (1.f - k * k);
            inner.startNewSubPath (cx - w, gy + ry * k); inner.lineTo (cx + w, gy + ry * k);
        }
        g.setColour (ink());
        strokePath (g, inner, 3.0f);
        juce::Path outline;
        outline.addEllipse (cx - rx, gy - ry, rx * 2, ry * 2);
        strokePath (g, outline, weight);
        // the outline heats up from the top, clockwise for up, the other way for down
        heatArc (g, cx, gy, rx, ry, 0.f, f * juce::MathConstants<float>::pi, weight + 2.f, 0.3f, 0.3f + 0.7f * std::abs (f));
        g.setColour (col::bright);
        g.fillRect (cx - 2.f, gy - ry - 8.f, 4.f, 13.f);
    }

    // Clarity: a star that grows from a gem into long spikes, which pierce its own track.
    void star (juce::Graphics& g, float v)
    {
        const float track = 44.f;
        g.setColour (col::line);
        juce::Path t;
        t.addCentredArc (cx, cy, track, track, 0, -2.356f, 2.356f, true);
        strokePath (g, t, weight);
        heatArc (g, cx, cy, track, track, -2.356f, -2.356f + 4.712f * v, weight, 0.25f, 0.25f + 0.75f * v);

        const float longR = 24.f + 38.f * v, shortR = 19.f + 17.f * v, inner = 14.f;
        juce::Path p;
        for (int i = 0; i < 16; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 16.f;
            // the foot spike stays clear of the figure underneath
            const float r = (i % 2) ? inner : i == 8 ? juce::jmin (longR, 50.f) : ((i % 4 == 0) ? longR : shortR);
            const juce::Point<float> q (cx + std::sin (a) * r, cy - std::cos (a) * r);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        juce::ColourGradient fill (heat (1.f), cx, cy, ink(), cx + 8.f + longR * v, cy, true);
        fill.addColour (0.3, heat (0.45f + 0.5f * v));
        fill.addColour (0.62, heat (0.32f));
        fill.addColour (0.82, ink());
        g.setGradientFill (fill);
        g.fillPath (p);
    }

    // Heat: a sunburst. Its rays are the scale: they light up round the dial and grow; the core fills.
    void sun (juce::Graphics& g, float v)
    {
        const int n = 16;
        const float r0 = 36.f, len = 18.f + 20.f * v;
        for (int i = 0; i < n; ++i)
        {
            float a = juce::MathConstants<float>::twoPi * (float) i / n;
            if (a > juce::MathConstants<float>::pi + 0.01f) a -= juce::MathConstants<float>::twoPi;
            const float at = (a + 2.356f) / 4.712f;              // 0 at seven o'clock, 1 at five
            const bool lit = at >= -0.01f && at <= v + 0.005f && v > 0.005f;
            // unlit rays at the foot stay short, so the figure underneath has air
            const float l = lit ? len : juce::jmin (len * 0.66f, std::abs (a) > 2.5f ? 16.f : 24.f);
            juce::Path ray;
            ray.addQuadrilateral (-3.0f, -r0, -6.6f, -(r0 + l), 6.6f, -(r0 + l), 3.0f, -r0);
            g.setColour (lit ? heat (0.25f + 0.75f * at) : ink());
            g.fillPath (ray, juce::AffineTransform::rotation (a).translated (cx, cy));
        }
        const float disc = 27.f;
        g.setColour (ink());
        g.drawEllipse (cx - disc, cy - disc, disc * 2, disc * 2, weight);
        if (v > 0.005f)
        {
            const float r = 5.f + (disc - 5.f - 5.f) * v;
            g.setGradientFill (juce::ColourGradient (heat (1.f), cx, cy, heat (0.3f + 0.4f * (1.f - v)), cx + r, cy, true));
            g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
        }
    }

    // Space: three heavy rings that travel apart from one.
    void rings (juce::Graphics& g, float v)
    {
        const float r = 38.f, d = 43.f * v;
        juce::Path p;
        for (int i = -1; i <= 1; i += 2)
            p.addEllipse (cx + (float) i * d - r, cy - r, r * 2, r * 2);
        g.setColour (ink());
        strokePath (g, p, weight);
        juce::Path mid;
        mid.addEllipse (cx - r, cy - r, r * 2, r * 2);
        strokePath (g, mid, weight);
        // the middle ring is the scale
        heatArc (g, cx, cy, r, r, -2.356f, -2.356f + 4.712f * v, weight + 2.f, 0.25f, 0.25f + 0.75f * v);
    }

    Kind kind;
};

// ================================================================ Mix and Out
class Fader : public ParamControl
{
public:
    // component is 90 x 222: track from y 10 to 154
    static constexpr float top = 12.f, bottom = 154.f;
    static constexpr float inkTop = top - 7.f;

    Fader (bool withMeter, juce::RangedAudioParameter& p, const juce::String& title, const juce::String& helpText, HelpFn h)
        : ParamControl (p, title, helpText, std::move (h)), meter (withMeter) {}

    void poll (const Live& live) override
    {
        const bool m = meter && std::abs (live.outLevel - lastLive.outLevel) > 0.004f;
        if (m) lastLive.outLevel = live.outLevel;
        if (m || ! juce::exactlyEqual (norm(), shown)) { shown = norm(); repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const float x = 45.f, v = norm(), y = bottom - (bottom - top) * v;
        g.setColour (col::line);
        g.fillRect (x - 1.f, top, stroke, bottom - top);

        // colour only for what is turned up: Mix from the bottom, Out above unity
        const float zero = meter ? bottom - (bottom - top) * param.convertTo0to1 (0.f) : bottom;
        if (meter)
        {
            g.setColour (col::silver);
            g.fillRect (x - 7.f, zero - 1.f, 14.f, stroke);
        }
        if (y < zero - 0.5f)
        {
            g.setGradientFill (juce::ColourGradient (heat (0.25f), x, bottom, heat (1.f), x, top, false));
            g.fillRect (x - 3.f, y, 6.f, zero - y);
        }
        else if (y > zero + 0.5f)
        {
            g.setColour (col::silver);
            g.fillRect (x - 3.f, zero, 6.f, y - zero);
        }

        if (meter)   // output level in heat colours, segment by segment
        {
            const int n = 26;
            const float h = (bottom - top) / n;
            for (int i = 0; i < n; ++i)
            {
                const float at = (float) i / (n - 1);
                const bool on = lastLive.outLevel > at * 0.98f + 0.02f;
                g.setColour (on ? heat (at) : col::plate.brighter (0.12f));
                g.fillRect (x + 22.f, bottom - h * (float) (i + 1) + 1.f, 7.f, h - 2.f);
            }
        }

        const auto thumb = juce::Rectangle<float> (x - 17.f, y - 7.f, 34.f, 14.f);
        g.setColour (col::ground);
        g.fillRect (thumb.expanded (0, 3.f));
        g.setColour (hot() ? col::bright : col::silver);
        g.fillPath (cut (thumb, 0, 7, 0, 0));

        valueAndName (g, x, 170.f, name, valueText(), hot());
    }

private:
    float dragRange() const override { return bottom - top; }
    bool meter;
};

// ================================================================ one compact control in the details view
class Detail : public ParamControl
{
public:
    // component is 108 x 48
    using ParamControl::ParamControl;
    juce::StringArray choices;   // non-empty: a click opens the list
    juce::Component* menuHost = nullptr;

    void mouseUp (const juce::MouseEvent& e) override
    {
        ParamControl::mouseUp (e);
        if (choices.isEmpty() || e.mouseWasDraggedSinceMouseDown() || e.getNumberOfClicks() > 1 || ! getLocalBounds().contains (e.getPosition()))
            return;
        openMenu();
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (! choices.isEmpty() && (k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey)) { openMenu(); return true; }
        return ParamControl::keyPressed (k);
    }

    void openMenu()
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        const int current = juce::roundToInt (norm() * (float) (choices.size() - 1));
        for (int i = 0; i < choices.size(); ++i) m.addItem (i + 1, choices[i], true, i == current);
        juce::Component::SafePointer<Detail> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (menuHost),
                         [safe] (int r) { if (safe != nullptr && r > 0) safe->set ((float) (r - 1) / (float) (safe->choices.size() - 1)); });
    }

    void paint (juce::Graphics& g) override
    {
        const float v = norm();
        text (g, name, { 0, -1, 108, 15 }, label (12.5f), hot() ? col::bright : col::dim);
        const auto value = valueText();
        text (g, value, { 0, 15, 108, 22 }, fit (value, 19.0f, 104.0f), col::bright);

        const juce::Rectangle<float> bar (0.f, 41.f, 88.f, 4.f);
        if (! choices.isEmpty())        // one tick per choice
        {
            const int n = choices.size(), current = juce::roundToInt (v * (float) (n - 1));
            const float w = (bar.getWidth() - (float) (n - 1) * 3.f) / (float) n;
            for (int i = 0; i < n; ++i)
            {
                g.setColour (i == current ? col::bright : col::line.withAlpha (0.7f));
                g.fillRect (bar.getX() + (float) i * (w + 3.f), bar.getY(), w, bar.getHeight());
            }
            return;
        }
        g.setColour (col::line.withAlpha (0.7f));
        g.fillRect (bar);
        const bool bipolar = param.getNormalisableRange().start < 0.f;
        const float from = bipolar ? param.convertTo0to1 (0.f) : 0.f;
        const float a = bar.getX() + bar.getWidth() * juce::jmin (from, v), b = bar.getX() + bar.getWidth() * juce::jmax (from, v);
        if (b - a > 0.5f)
        {
            g.setGradientFill (juce::ColourGradient (heat (0.25f), bar.getX(), 0, heat (1.f), bar.getRight(), 0, false));
            g.fillRect (a, bar.getY(), b - a, bar.getHeight());
        }
        g.setColour (col::bright);
        g.fillRect (bar.getX() + bar.getWidth() * v - 1.5f, bar.getY() - 3.f, 3.f, 10.f);
    }
};
} // namespace visor
