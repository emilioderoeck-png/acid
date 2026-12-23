#pragma once
#include "../../PluginProcessor.h"
#include "../Tips.h"
#include "Scene.h"

// What every page of the new look is built from: the invisible controls, and the drawings of them (knobs, pickers, titles).
namespace Look
{
    // what a page needs from the window
    struct Host
    {
        virtual ~Host() = default;
        virtual void addControl (juce::Component&) = 0;
        virtual void removeControl (juce::Component*) = 0;
        virtual int stateOf (const juce::Component&) const = 0;        // 0 idle, 1 hovered, 2 being moved
        virtual bool focusShown (const juce::Component&) const = 0;
        virtual void typeValue (int param, juce::Rectangle<int> area) = 0;     // a text field over `area` for this parameter
    };

    struct PageContext
    {
        PageContext (AcidSynthAudioProcessor& p, Host& h) : proc (p), host (h) {}
        AcidSynthAudioProcessor& proc;
        Host& host;
        juce::RangedAudioParameter& param (int i) const { return *proc.apvts.getParameter (kSpecs[i].id); }
    };

    // ---------------------------------------------------------------- controls that take the mouse and paint nothing
    struct Knob : juce::Slider
    {
        Knob (PageContext& c, int index) : ctx (c)
        {
            setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            setAlpha (0.0f);
            setWantsKeyboardFocus (true);
            setTooltip (Tips::forParam (index));
            getProperties().set ("param", index);
            attachment = std::make_unique<juce::SliderParameterAttachment> (c.param (index), *this);
            c.host.addControl (*this);
        }
        ~Knob() override { ctx.host.removeControl (this); }
        PageContext& ctx;
        std::unique_ptr<juce::SliderParameterAttachment> attachment;
    };

    struct Choice : juce::ComboBox
    {
        Choice (PageContext& c, int index) : ctx (c)
        {
            addItemList (c.param (index).getAllValueStrings(), 1);
            setAlpha (0.0f);
            setTooltip (Tips::forParam (index));
            attachment = std::make_unique<juce::ComboBoxParameterAttachment> (c.param (index), *this);
            c.host.addControl (*this);
        }
        ~Choice() override { ctx.host.removeControl (this); }
        PageContext& ctx;
        std::unique_ptr<juce::ComboBoxParameterAttachment> attachment;
    };

    // a button bound to a switch parameter, or just a button: drawn by the page
    struct Press : juce::TextButton
    {
        Press (PageContext& c, const juce::String& name, const juce::String& tip) : juce::TextButton (name), ctx (c)
        {
            setAlpha (0.0f);
            setTooltip (tip);
            c.host.addControl (*this);
        }
        ~Press() override { ctx.host.removeControl (this); }
        PageContext& ctx;
    };

    struct Switch : juce::ToggleButton
    {
        Switch (PageContext& c, int index, const juce::String& name) : juce::ToggleButton (name), ctx (c)
        {
            setAlpha (0.0f);
            setTooltip (Tips::forParam (index));
            getProperties().set ("switchParam", index);
            attachment = std::make_unique<juce::ButtonParameterAttachment> (c.param (index), *this);
            c.host.addControl (*this);
        }
        ~Switch() override { ctx.host.removeControl (this); }
        PageContext& ctx;
        std::unique_ptr<juce::ButtonParameterAttachment> attachment;
    };

    // ---------------------------------------------------------------- drawing
    struct Draw
    {
        List& list;
        PageContext& ctx;
        const Palette& pal;

        float norm (int i) const { return ctx.param (i).getValue(); }

        // a parameter's value as the design writes it: a number and its unit
        std::pair<juce::String, juce::String> parts (int i) const
        {
            const auto& spec = kSpecs[i];
            const float v = ctx.proc.getParam (i);
            const juce::String f (spec.fmt);
            if (spec.type == PType::Choice) return { juce::String (ctx.param (i).getCurrentValueAsText()).toUpperCase(), {} };
            if (f == "pct") return { juce::String (juce::roundToInt (v * 100.0f)) + "%", {} };
            if (f == "hz")
            {
                if (v >= 995.0f) return { juce::String (v / 1000.0f, 1), "KHZ" };
                if (v >= 100.0f) return { juce::String (juce::roundToInt (v / 10.0f) * 10), "HZ" };
                return { v >= 10.0f ? juce::String (juce::roundToInt (v)) : juce::String (v, 2), "HZ" };
            }
            if (f == "time") return v < 1.0f ? std::make_pair (juce::String (juce::roundToInt (v * 1000.0f)), juce::String ("MS")) : std::make_pair (juce::String (v, 2), juce::String ("S"));
            if (f == "ms") return { juce::String (juce::roundToInt (v)), "MS" };
            return { juce::String (ctx.param (i).getCurrentValueAsText()).toUpperCase(), {} };
        }
        // the short form, under the small knobs
        juce::String text (int i) const
        {
            auto p = parts (i);
            const juce::String f (kSpecs[i].fmt);
            if (f == "cents" || f == "st")      // under a small knob: just the signed number
            {
                const int v = juce::roundToInt (ctx.proc.getParam (i));
                return (v > 0 ? "+" : "") + juce::String (v);
            }
            if (p.second == "KHZ") return p.first + "K";
            if (p.second == "HZ") return p.first;
            return p.second.isEmpty() ? p.first : p.first + " " + p.second;
        }

        // the pointer of the knob family: black underneath, the signal colour on top
        void pointer (float x, float y, float from, float to, float v, float wide, float narrow)
        {
            const float a = List::angle (v);
            const auto p = List::polar (x, y, from, a), q = List::polar (x, y, to, a);
            list.line (p.x, p.y, q.x, q.y, wide, kBlack);
            list.line (p.x, p.y, q.x, q.y, narrow, pal.s);
        }

        struct Small
        {
            uint32_t ink = 0, lab = 0, track = 0xffffffffu, hot = 0;
            float trackAlpha = 0.14f, strength = 1.0f, nameWidth = 200.0f;
            bool bipolar = false, side = false, focus = false;
            int state = 0;
        };

        void small (float x, float y, float r, float v, const juce::String& name, const juce::String& value, const Small& o)
        {
            const uint32_t hot = o.hot != 0 ? o.hot : o.ink;
            list.object (Solid::ball, x, y, juce::roundToInt (r * 4.8f), 0.0f, opaque (pal.c), kBlack);
            if (o.ink == kBlack) list.circle (x, y, r * 1.08f, 2.5f, kBlack);
            list.arc (x, y, r + 6.0f, 0.0f, 1.0f, 4.0f, o.track, o.state > 0 ? juce::jmax (0.30f, o.trackAlpha * 2.0f) : o.trackAlpha);
            list.arc (x, y, r + 6.0f, o.bipolar ? juce::jmin (0.5f, v) : 0.0f, o.bipolar ? juce::jmax (0.5f, v) : v, 4.0f, hot, o.strength);
            pointer (x, y, r * 0.5f, r + 9.0f, v, 7.0f, 3.4f);
            if (o.focus) list.circle (x, y, r + 11.0f, 1.5f, o.lab);
            const uint32_t valueInk = o.state == 2 ? pal.s : o.lab;
            auto fit = [&] (const juce::String& s, float h, float width)
            {
                const float w = Letters::get().textWidth (s, h);
                return w <= width ? h : juce::jmax (5.4f, h * width / w);
            };
            const float nh = fit (name, 7.4f, o.nameWidth);
            const auto shown = fitText (name, o.nameWidth, [&] (const juce::String& s) { return Letters::get().textWidth (s, nh); });
            if (o.side)
            {
                list.cut (x + r + 13.0f, y - 3.0f, shown, nh, o.lab, -1, 0.8f * o.strength);
                list.cut (x + r + 13.0f, y + 11.0f, value, 9.2f, valueInk, -1, o.strength);
            }
            else
            {
                list.cut (x, y + r + 20.0f, shown, nh, o.lab, 0, 0.8f * o.strength);
                list.cut (x, y + r + 34.0f, value, 9.4f, valueInk, 0, o.strength);
            }
        }

        struct Big
        {
            uint32_t ink = 0, hot = 0, track = 0xffffffffu;
            float trackAlpha = 0.14f, valueHeight = 16.0f, strength = 1.0f;
            bool bipolar = false, focus = false;
            int state = 0;
        };

        // one of the patterned solids, with its ring, pointer, name and value
        void solid (Solid kind, float x, float y, float r, int n, float v, const juce::String& name, const std::pair<juce::String, juce::String>& value, const Big& o)
        {
            const uint32_t ink = o.ink != 0 ? o.ink : pal.p;
            if (ink == kBlack)
            {
                juce::Path under;
                under.addEllipse (x - r, y - r + 8.0f, r * 2.0f, r * 2.0f);
                list.shade (under, 0.45f, 0.0f);
            }
            list.object (kind, x, y, n, v, opaque (pal.c), kBlack);
            list.arc (x, y, r + 9.0f, 0.0f, 1.0f, 6.0f, o.track, o.state > 0 ? juce::jmax (0.30f, o.trackAlpha * 2.0f) : o.trackAlpha);
            list.arc (x, y, r + 9.0f, o.bipolar ? juce::jmin (0.5f, v) : 0.0f, o.bipolar ? juce::jmax (0.5f, v) : v, 6.0f, o.hot != 0 ? o.hot : pal.c, o.strength);
            pointer (x, y, r * 0.55f, r + 13.0f, v, 10.0f, 5.0f);
            if (o.focus) list.circle (x, y, r + 15.0f, 1.5f, ink);
            list.cut (x, y + r + 25.0f, name, 8.2f, ink, 0, 0.85f);
            const float vs = o.valueHeight;
            const float w = Letters::get().displayWidth (value.first, vs), uw = value.second.isEmpty() ? 0.0f : Letters::get().textWidth (value.second, vs * 0.55f) + 5.0f;
            const float x0 = x - (w + uw) * 0.5f;
            const uint32_t valueInk = o.state == 2 ? pal.s : ink;
            list.word (x0, y + r + 33.0f, vs, value.first, valueInk);
            if (value.second.isNotEmpty()) list.cut (x0 + w + 5.0f, y + r + 33.0f + vs, value.second, vs * 0.55f, valueInk);
        }

        // a named choice with its triangle; `y` is the value's base line
        void pick (float x, float y, const juce::String& label, const juce::String& value, uint32_t ink, uint32_t arrow, int state, bool focus, float maxWidth = 200.0f)
        {
            list.cut (x, y - 14.0f, label, 7.4f, ink, -1, 0.75f);
            // a long name first gets smaller, then loses its end
            const float full = Letters::get().textWidth (value, 9.6f), h = full <= maxWidth ? 9.6f : juce::jmax (7.4f, 9.6f * maxWidth / full);
            const auto shown = fitText (value, maxWidth, [h] (const juce::String& s) { return Letters::get().textWidth (s, h); });
            const float w = list.cut (x, y, shown, h, ink);
            juce::Path t;
            t.addTriangle (x + w + 7.0f, y - 8.0f, x + w + 16.0f, y - 8.0f, x + w + 11.5f, y - 0.5f);
            list.fill (t, arrow);
            if (state > 0 || focus) list.rect (x, y + 3.0f, w, 1.5f, arrow);
        }

        // a flat button: filled when on, outlined when not. Returns its width
        float button (float x, float y, const juce::String& s, bool on, uint32_t ink, uint32_t bg, int state, bool focus, float h = 8.4f, float alpha = 1.0f)
        {
            const float w = Letters::get().textWidth (s, h) + 18.0f;
            if (on) list.rect (x, y, w, 19.0f, ink, alpha);
            else    list.frame (x, y, w, 19.0f, 1.6f, ink, alpha);
            list.cut (x + 9.0f, y + 5.3f + h, s, h, on ? bg : ink, -1, alpha);
            if (state > 0 || focus) list.rect (x, y + 20.5f, w, 1.5f, ink);
            return w;
        }

        // a mass whose top edge is a curve: e (0..1 across) = pixels above y
        void panel (float x0, float x1, float y, uint32_t colour, float shadow, const std::function<float (float)>& e, int n = 420, float bottom = 740.0f)
        {
            juce::Path p;
            for (int i = 0; i <= n; ++i)
            {
                const float q = (float) i / (float) n, x = x0 + (x1 - x0) * q, at = y - e (juce::jmin (q, 0.99999f));
                if (i == 0) p.startNewSubPath (x, at); else p.lineTo (x, at);
            }
            p.lineTo (x1, bottom); p.lineTo (x0, bottom); p.closeSubPath();
            list.mass (p, colour, shadow);
        }

        void title (float x, float y, const juce::String& s, uint32_t colour) { list.word (x, y, 11.0f, s, colour); }
    };

    // ---------------------------------------------------------------- a page: its controls and its picture
    struct PageUi
    {
        explicit PageUi (PageContext& c) : ctx (c) {}
        virtual ~PageUi() = default;
        virtual void layout() = 0;
        virtual void describe (Draw&, Snapshot&) = 0;
        virtual float tabBandWidth() const { return 440.0f; }
        PageContext& ctx;
    };
}
