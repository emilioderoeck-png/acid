#pragma once
#include "Parts.h"
#include "../MidiExport.h"

// SEQ. The floor's front edge is the bar in view, a block a note: taller is higher, a spike is an accent, a ramp is a slide,
// no gap is a tie. Under it the same bar as rows that can be painted; the two colours at the bottom are the sequencer (its
// edge swings) and the generator (its edge is the rhythm it would write).
namespace Look
{
    // a step's pitch or cutoff lock: dragged, never drawn by itself
    struct StepDrag : juce::Slider
    {
        StepDrag (PageContext& c, SliderStyle style, int lo, int hi, int pixelsPerStep, const juce::String& tip) : ctx (c)
        {
            setSliderStyle (style);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setRange (lo, hi, 1.0);
            setDoubleClickReturnValue (true, 0.0);
            setMouseDragSensitivity ((hi - lo) * pixelsPerStep);
            setVelocityModeParameters (0.25, 1, 0.0, false, juce::ModifierKeys::shiftModifier);
            setAlpha (0.0f);
            setWantsKeyboardFocus (true);
            setTooltip (tip);
            c.host.addControl (*this);
        }
        ~StepDrag() override { ctx.host.removeControl (this); }
        PageContext& ctx;
    };

    // one mark of one step: pressing flips it, and dragging on along the row paints the same
    struct StepMark : juce::ToggleButton
    {
        StepMark (PageContext& c, const juce::String& tip) : ctx (c)
        {
            setTriggeredOnMouseDown (true);
            setAlpha (0.0f);
            setTooltip (tip);
            c.host.addControl (*this);
        }
        ~StepMark() override { ctx.host.removeControl (this); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (painted) painted (e.getEventRelativeTo (getParentComponent()).x, getToggleState());
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            juce::ToggleButton::mouseUp (e);
        }
        PageContext& ctx;
        std::function<void (int windowX, bool on)> painted;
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
            attachment = std::make_unique<juce::ButtonParameterAttachment> (c.param (index), *this);
            c.host.addControl (*this);
        }
        ~Switch() override { ctx.host.removeControl (this); }
        PageContext& ctx;
        std::unique_ptr<juce::ButtonParameterAttachment> attachment;
    };

    struct SeqUi : PageUi
    {
        static constexpr float X0 = 62.0f, DX = 56.6f, CW = DX - 9.0f;
        static constexpr int kSamples = 1961;

        explicit SeqUi (PageContext& c)
            : PageUi (c),
              seqOn (c, SEQ_ON, "ON"), latch (c, SEQ_LATCH, "LATCH"), retrig (c, SEQ_RETRIG, "RETRIG"),
              rate (c, SEQ_RATE), bars (c, SEQ_BARS), mode (c, GEN_MODE), scale (c, GEN_SCALE), range (c, GEN_RANGE),
              shift (c, SEQ_SHIFT), length (c, SEQ_LENGTH), swing (c, SEQ_SWING), gate (c, SEQ_GATE), evolve (c, SEQ_EVOLVE),
              hits (c, GEN_HITS), rot (c, GEN_ROT), density (c, GEN_DENSITY), accents (c, GEN_ACCENT), slides (c, GEN_SLIDE), locks (c, GEN_LOCKS),
              clear (c, "CLEAR", "Empty the bar you are looking at: every step off, 0 semitones, no accent, slide, tie or cutoff lock"),
              copy (c, "COPY TO ALL", "Copy the bar you see to every bar."),
              random (c, "RANDOM", "Write a new pattern with the generator's settings."),
              mutate (c, "MUTATE", "Change a few things in the pattern, keeping its character."),
              midi (c.proc)
        {
            shift.setSliderStyle (juce::Slider::RotaryHorizontalDrag);
            midi.setAlpha (0.0f);
            c.host.addControl (midi);
            random.onClick = [this] { ctx.proc.randomizePattern(); };
            clear.onClick  = [this] { ctx.proc.clearPattern(); };
            mutate.onClick = [this] { ctx.proc.mutatePattern(); };
            copy.onClick   = [this] { ctx.proc.copyBarToAll (ctx.proc.getViewBar()); };

            for (int b = 0; b < kMaxBars; ++b)
            {
                barBtns[(size_t) b] = std::make_unique<Press> (c, juce::String (b + 1), "Show and edit this bar.");
                barBtns[(size_t) b]->onClick = [this, b] { ctx.proc.setViewBar (b); };
            }

            const char* tips[4] = { "Gate: this step plays a note.", "Accent: this step hits harder and brighter.",
                                    "Slide: glide from this note into the next.", "Tie: hold the note on through this step." };
            for (int i = 0; i < kNumSteps; ++i)
            {
                pitch[(size_t) i] = std::make_unique<StepDrag> (c, juce::Slider::RotaryVerticalDrag, -12, 36, 4, "Semitones above the root note. Drag up or down (shift: fine). Double-click for zero.");
                lock[(size_t) i]  = std::make_unique<StepDrag> (c, juce::Slider::RotaryHorizontalDrag, -12, 12, 4, "Cutoff offset for this step only. Drag sideways. Double-click for zero.");
                pitch[(size_t) i]->onValueChange = [this, i] { write (i); };
                lock[(size_t) i]->onValueChange  = [this, i] { write (i); };
                for (int k = 0; k < 4; ++k)
                {
                    marks[(size_t) k][(size_t) i] = std::make_unique<StepMark> (c, tips[k]);
                    auto& m = *marks[(size_t) k][(size_t) i];
                    m.setTitle (juce::String (k == 0 ? "Gate " : k == 1 ? "Accent " : k == 2 ? "Slide " : "Tie ") + juce::String (i + 1));
                    m.onClick = [this, i] { write (i); };
                    m.painted = [this, k] (int x, bool on)
                    {
                        const int at = (int) std::floor (((float) x - (X0 - 4.5f)) / DX);
                        if (at < 0 || at >= kNumSteps) return;
                        auto& other = *marks[(size_t) k][(size_t) at];
                        if (other.getToggleState() != on) { other.setToggleState (on, juce::dontSendNotification); write (at); }
                    };
                }
            }
            sync();
        }
        ~SeqUi() override { ctx.host.removeControl (&midi); }

        void layout() override
        {
            for (int i = 0; i < kNumSteps; ++i)
            {
                const int x = juce::roundToInt (X0 + DX * (float) i - 4.0f), w = juce::roundToInt (DX) - 1;
                pitch[(size_t) i]->setBounds (x, 292, w, 171);
                const int y[4] = { 463, 481, 499, 518 }, h[4] = { 17, 17, 18, 19 };
                for (int k = 0; k < 4; ++k) marks[(size_t) k][(size_t) i]->setBounds (x, y[k], w, h[k]);
                lock[(size_t) i]->setBounds (x, 540, w, 20);
            }
            for (int b = 0; b < kMaxBars; ++b) barBtns[(size_t) b]->setBounds (62 + b * 30, 565, 27, 20);
            shift.setBounds (356, 563, 214, 23);
            float r = 966.0f;
            for (auto* b : { static_cast<juce::Component*> (&midi), static_cast<juce::Component*> (&copy), static_cast<juce::Component*> (&clear) })
            {
                const float w = Letters::get().textWidth (b == &midi ? "Drag MIDI" : b == &copy ? "Copy to all" : "Clear", 8.4f) + 18.0f;
                r -= w;
                b->setBounds (juce::roundToInt (r), 565, juce::roundToInt (w), 19);
                r -= 7.0f;
            }
            seqOn.setBounds (18, 634, 62, 20);
            latch.setBounds (18, 658, 62, 20);
            retrig.setBounds (18, 682, 62, 20);
            rate.setBounds (90, 636, 66, 25);
            bars.setBounds (90, 674, 66, 25);
            mode.setBounds (434, 636, 92, 25);
            scale.setBounds (434, 674, 100, 25);
            range.setBounds (434, 708, 92, 25);
            Knob* a[4] = { &length, &swing, &gate, &evolve };
            for (int i = 0; i < 4; ++i) a[i]->setBounds (190 + i * 62 - 30, 640, 60, 62);
            Knob* g[6] = { &hits, &rot, &density, &accents, &slides, &locks };
            for (int i = 0; i < 6; ++i) g[i]->setBounds (566 + i * 62 - 30, 640, 60, 62);
            random.setBounds (909, 642, 62, 19);
            mutate.setBounds (909, 668, 62, 19);
        }

        void describe (Draw& d, Snapshot& s) override
        {
            auto& L = d.list;
            const auto& pal = d.pal;
            const auto K = kBlack;
            auto& proc = ctx.proc;

            const int nb = proc.getBars();
            if (proc.getViewBar() >= nb) proc.setViewBar (nb - 1);
            sync();
            const int view = proc.getViewBar();
            const int playing = proc.engine.getUiBar() == view ? proc.engine.getUiStep() : -1;     // lit only in its own bar
            const int len = juce::jlimit (1, kNumSteps, juce::roundToInt (proc.getParam (SEQ_LENGTH)));
            std::array<Step, kNumSteps> st;
            for (int i = 0; i < kNumSteps; ++i) st[(size_t) i] = proc.pattern.get (view * kNumSteps + slotFor (i));

            // ---- the floor: the bar as blocks
            {
                uint64_t key = (uint64_t) len + 1;
                for (int i = 0; i < kNumSteps; ++i)
                {
                    const auto& q = st[(size_t) i];
                    key = key * 1000003u + (uint64_t) ((q.offset + 64) * 16 + (q.gate ? 1 : 0) + (q.accent ? 2 : 0) + (q.slide ? 4 : 0) + (q.tie ? 8 : 0));
                }
                if (key != shapeKey)
                {
                    shapeKey = key;
                    auto v = std::make_shared<std::vector<float>> ((size_t) kSamples);
                    for (int i = 0; i < kSamples; ++i) (*v)[(size_t) i] = heightAt ((float) i * 0.5f, st, len);
                    shape = std::move (v);
                }
                s.floorSamples = shape;
                s.floorId = 4;
                s.floor.filterPage = false;
                s.floor.front = 436.0f; s.floor.horizon = 292.0f; s.floor.rows = 13; s.floor.columns = 58; s.floor.wide = 1.5f;
            }
            // the playing note is lit
            if (playing >= 0 && playing < len && st[(size_t) playing].gate)
            {
                juce::Path p;
                const float from = X0 + DX * (float) playing;
                p.startNewSubPath (from + 0.6f, 440.0f);
                for (int k = 0; k <= 24; ++k)
                {
                    const float x = from + DX * 0.86f * (float) k / 24.0f + 0.6f;
                    p.lineTo (x, 436.0f - heightAt (x, st, len));
                }
                p.lineTo (from + DX * 0.86f + 0.6f, 440.0f);
                p.closeSubPath();
                L.fill (p, pal.s);
            }

            // ---- black under the floor's front, then the two colours at the bottom
            {
                juce::Path below; below.addRectangle (0.0f, 484.0f, 980.0f, 256.0f);
                L.mass (below, K, 0.0f);
            }
            auto panel = [&] (float x0, float x1, uint32_t colour, const std::function<float (float)>& edge)
            {
                juce::Path p;
                for (int i = 0; i <= 420; ++i)
                {
                    const float q = (float) i / 420.0f, x = x0 + (x1 - x0) * q, y = 606.0f - edge (juce::jmin (q, 0.99999f));
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                p.lineTo (x1, 740.0f); p.lineTo (x0, 740.0f); p.closeSubPath();
                L.mass (p, colour, 0.8f);
            };
            const float sw = juce::jlimit (0.0f, 1.0f, proc.getParam (SEQ_SWING));
            panel (0.0f, 420.0f, pal.c, [sw] (float q)
            {
                const float u = q * 8.0f, t = u - std::floor (u);
                float m = juce::jmax (0.0f, 1.0f - std::abs (t - 0.06f) * 14.0f) * 7.0f;
                return juce::jmax (m, juce::jmax (0.0f, 1.0f - std::abs (t - (0.5f + sw * 0.5f) - 0.06f) * 14.0f) * 12.0f);
            });
            const int nHits = juce::roundToInt (proc.getParam (GEN_HITS)), nRot = juce::roundToInt (proc.getParam (GEN_ROT));
            panel (420.0f, 980.0f, pal.d, [nHits, nRot, len] (float q)
            {
                const float u = q * 16.0f;
                const int i = juce::jmin (15, (int) u);
                const float t = u - (float) i;
                if (i >= len || ! euclidGate (i, nHits, len, nRot)) return 0.0f;
                return std::sqrt (juce::jmax (0.0f, std::sin (juce::jmin (1.0f, t / 0.7f) * juce::MathConstants<float>::pi))) * 11.0f;
            });

            // ---- the rows
            const char* rowName[5] = { "Gate", "Accent", "Slide", "Tie", "Cutoff" };
            const float rowY[5] = { 475, 494, 513, 532, 553 };
            for (int i = 0; i < 5; ++i) L.cut (14, rowY[i], rowName[i], 6.8f, pal.p, -1, 0.8f);
            for (int i = 0; i < kNumSteps; ++i)
            {
                const auto& q = st[(size_t) i];
                const float x = X0 + DX * (float) i, w = CW;
                const bool on = i == playing, live = i < len;
                const uint32_t c = on ? pal.s : pal.c;
                const float a = live ? 1.0f : 0.25f;
                const bool pitched = ctx.host.stateOf (*pitch[(size_t) i]) > 0 || ctx.host.focusShown (*pitch[(size_t) i]);
                L.cut (x + w * 0.5f, 457, juce::String (q.offset), 9.2f, pitched || (on && q.gate) ? pal.s : pal.p, 0, pitched ? 1.0f : q.gate && live ? 1.0f : 0.35f);
                auto draw = [&] (juce::Path p, bool set) { L.fill (std::move (p), set ? c : pal.d, a); };
                { juce::Path p; p.addRectangle (x, 466.0f, w, 10.0f); draw (p, q.gate && live); }
                { juce::Path p; p.addTriangle (x, 495.0f, x + w * 0.5f, 482.0f, x + w, 495.0f); draw (p, q.accent && live); }
                {
                    juce::Path p;
                    p.startNewSubPath (x, 514); p.lineTo (x, 508);
                    if (q.slide && live) { p.lineTo (x + DX + w * 0.2f, 501); p.lineTo (x + DX + w * 0.2f, 508); }
                    else                 { p.lineTo (x + w, 503); p.lineTo (x + w, 509); }
                    p.closeSubPath();
                    draw (p, q.slide && live);
                }
                {
                    juce::Path p;
                    if (q.tie && live && i > 0) p.addRectangle (x - DX + w * 0.5f, 527.0f, DX, 5.0f);
                    else p.addRectangle (x, 527.0f, w, 5.0f);
                    draw (p, q.tie && live);
                }
                for (int k = 0; k < 4; ++k)
                    if (ctx.host.stateOf (*marks[(size_t) k][(size_t) i]) == 1 || ctx.host.focusShown (*marks[(size_t) k][(size_t) i]))
                        L.rect (x, rowY[k] + 4.0f, w, 1.0f, pal.p);
                // the cutoff lock: a mark out from the middle
                L.rect (x, 548, w, 3, pal.d, a);
                const float v = (float) q.cut / 12.0f * w * 0.5f;
                L.rect (x + w * 0.5f + juce::jmin (0.0f, v), 546, juce::jmax (3.0f, std::abs (v)), 7, q.cut != 0 ? c : pal.d, a);
                if (ctx.host.stateOf (*lock[(size_t) i]) > 0 || ctx.host.focusShown (*lock[(size_t) i]))
                    L.cut (x + w * 0.5f, 562.0f, juce::String (q.cut), 6.8f, pal.s, 0);
            }
            for (int i : { 4, 8, 12 }) L.rect (X0 + DX * (float) i - 5.5f, 466, 2, 87, 0xff3a3a3a);

            // ---- bars, shift, tools
            L.cut (14, 579, "Bars", 6.8f, pal.p, -1, 0.8f);
            for (int b = 0; b < kMaxBars; ++b)
            {
                const float x = 62.0f + (float) b * 30.0f;
                const bool exists = b < nb, shown = b == view;
                barBtns[(size_t) b]->setEnabled (exists);
                L.rect (x, 565, 26, 19, shown ? pal.c : exists ? pal.d : 0xff141414);
                L.cut (x + 13, 579.5f, juce::String (b + 1), 9, shown ? K : pal.p, 0, exists ? 1.0f : 0.3f);
                if (exists && (ctx.host.stateOf (*barBtns[(size_t) b]) > 0 || ctx.host.focusShown (*barBtns[(size_t) b]))) L.rect (x, 585.5f, 26, 1.5f, pal.c);
            }
            {
                L.cut (322, 579, "Shift", 6.8f, pal.p, -1, 0.8f);
                const float n = d.norm (SEQ_SHIFT), mid = 452.0f, at = 362.0f + n * 180.0f;
                L.rect (362, 573, 180, 3, pal.d);
                L.rect (juce::jmin (mid, at), 570, juce::jmax (2.0f, std::abs (at - mid)), 9, pal.c);
                L.rect (at - 2.5f, 565, 5, 19, pal.s);
                const int v = juce::roundToInt (proc.getParam (SEQ_SHIFT));
                L.cut (552, 579, (v > 0 ? "+" : "") + juce::String (v), 9, ctx.host.stateOf (shift) == 2 ? pal.s : pal.p);
                if (ctx.host.stateOf (shift) > 0 || ctx.host.focusShown (shift)) L.rect (362, 585.5f, 180, 1.0f, pal.c);
            }
            copy.setEnabled (nb > 1);
            auto tool = [&] (juce::Component& b, const juce::String& name, float alpha)
            {
                d.button ((float) b.getX(), 565, name, false, pal.c, K, ctx.host.stateOf (b), ctx.host.focusShown (b), 8.4f, alpha);
            };
            tool (midi, "Drag MIDI", 1.0f);
            tool (copy, "Copy to all", nb > 1 ? 1.0f : 0.35f);
            tool (clear, "Clear", 1.0f);

            // ---- the sequencer
            d.title (18, 613, "SEQUENCER", K);
            {
                Switch* sws[3] = { &seqOn, &latch, &retrig };
                for (int i = 0; i < 3; ++i)
                    d.button (18, 634.0f + (float) i * 24.0f, sws[i]->getButtonText(), sws[i]->getToggleState(), K, pal.c,
                              ctx.host.stateOf (*sws[i]), ctx.host.focusShown (*sws[i]));
            }
            auto pick = [&] (Choice& c, int param, float x, float y, const char* label, uint32_t ink, uint32_t arrow, float wide)
            {
                d.pick (x, y, label, d.parts (param).first, ink, arrow, ctx.host.stateOf (c), ctx.host.focusShown (c), wide);
            };
            pick (rate, SEQ_RATE, 92, 656, "Rate", K, K, 56);
            pick (bars, SEQ_BARS, 92, 694, "Bars", K, K, 56);
            auto knob = [&] (Knob& k, int param, float x, const char* name, uint32_t ink, uint32_t lab)
            {
                Draw::Small o;
                o.ink = ink; o.lab = lab; o.nameWidth = 58.0f;
                o.state = ctx.host.stateOf (k);
                o.focus = ctx.host.focusShown (k);
                if (ink == K) { o.track = K; o.trackAlpha = 0.18f; }
                d.small (x, 664, 16, d.norm (param), name, d.text (param), o);
            };
            knob (length, SEQ_LENGTH, 190, "Length", K, K);
            knob (swing, SEQ_SWING, 252, "Swing", K, K);
            knob (gate, SEQ_GATE, 314, "Gate", K, K);
            knob (evolve, SEQ_EVOLVE, 376, "Evolve", K, K);

            // ---- the generator
            d.title (436, 613, "GENERATOR", pal.c);
            pick (mode, GEN_MODE, 436, 656, "Mode", pal.p, pal.c, 84);
            pick (scale, GEN_SCALE, 436, 694, "Scale", pal.p, pal.c, 92);
            pick (range, GEN_RANGE, 436, 728, "Range", pal.p, pal.c, 84);
            knob (hits, GEN_HITS, 566, "Hits", pal.c, pal.p);
            knob (rot, GEN_ROT, 628, "Rotate", pal.c, pal.p);
            knob (density, GEN_DENSITY, 690, "Density", pal.c, pal.p);
            knob (accents, GEN_ACCENT, 752, "Accents", pal.c, pal.p);
            knob (slides, GEN_SLIDE, 814, "Slides", pal.c, pal.p);
            knob (locks, GEN_LOCKS, 876, "Locks", pal.c, pal.p);
            d.button (909, 642, "Random", true, pal.c, K, ctx.host.stateOf (random), ctx.host.focusShown (random), 8.0f);
            d.button (909, 668, "Mutate", false, pal.c, K, ctx.host.stateOf (mutate), ctx.host.focusShown (mutate), 8.0f);
        }

    private:
        // the height of the front line at x (window pixels), above its base
        static float heightAt (float x, const std::array<Step, kNumSteps>& st, int len)
        {
            const float u = (x - X0) / DX;
            const int i = (int) std::floor (u);
            if (u < 0.0f || i >= len) return 0.0f;
            const float t = u - (float) i;
            const auto& q = st[(size_t) i];
            const auto& next = st[(size_t) ((i + 1) % len)];
            auto tall = [] (const Step& p) { return p.gate ? juce::jlimit (4.0f, 150.0f, 26.0f + (float) p.offset * (p.offset >= 0 ? 3.3f : 1.6f)) : 0.0f; };
            const float a = tall (q), b = tall (next);
            if (! q.gate) return 0.0f;
            if (q.slide && next.gate) return t < 0.45f ? a : a + (b - a) * (t - 0.45f) / 0.55f;
            const bool tied = next.gate && next.tie;
            if (! tied && t > 0.86f) return 0.0f;
            const float spike = q.accent && t < 0.86f ? juce::jmax (0.0f, 1.0f - std::abs (t - 0.43f) * 7.0f) * 17.0f : 0.0f;
            return a + spike;
        }

        // the column at position i of the bar shows the step of the pattern that plays there (SHIFT moves the pattern under the columns)
        int slotFor (int i) const
        {
            const int len = juce::jmax (1, juce::roundToInt (ctx.proc.getParam (SEQ_LENGTH)));
            if (i >= len) return i;
            return ((i - juce::roundToInt (ctx.proc.getParam (SEQ_SHIFT))) % len + len) % len;
        }

        void write (int i)
        {
            if (updating) return;
            Step s;
            s.offset = juce::roundToInt (pitch[(size_t) i]->getValue());
            s.gate   = marks[0][(size_t) i]->getToggleState();
            s.accent = marks[1][(size_t) i]->getToggleState();
            s.slide  = marks[2][(size_t) i]->getToggleState();
            s.tie    = marks[3][(size_t) i]->getToggleState();
            s.cut    = juce::roundToInt (lock[(size_t) i]->getValue());
            const int bar = ctx.proc.getViewBar();
            ctx.proc.pushUndo (3000 + bar * kNumSteps + i);            // dragging one step is a single undo step
            ctx.proc.editStep (bar, slotFor (i), s);
        }

        // the controls follow the pattern (generator, evolve, undo, a preset)
        void sync()
        {
            updating = true;
            for (int i = 0; i < kNumSteps; ++i)
            {
                const auto s = ctx.proc.pattern.get (ctx.proc.getViewBar() * kNumSteps + slotFor (i));
                if (! pitch[(size_t) i]->isMouseButtonDown()) pitch[(size_t) i]->setValue ((double) s.offset, juce::dontSendNotification);
                if (! lock[(size_t) i]->isMouseButtonDown())  lock[(size_t) i]->setValue ((double) s.cut, juce::dontSendNotification);
                const bool on[4] = { s.gate, s.accent, s.slide, s.tie };
                for (int k = 0; k < 4; ++k) marks[(size_t) k][(size_t) i]->setToggleState (on[k], juce::dontSendNotification);
            }
            updating = false;
        }

        Switch seqOn, latch, retrig;
        Choice rate, bars, mode, scale, range;
        Knob shift, length, swing, gate, evolve, hits, rot, density, accents, slides, locks;
        Press clear, copy, random, mutate;
        MidiDragButton midi;
        std::array<std::unique_ptr<Press>, kMaxBars> barBtns;
        std::array<std::unique_ptr<StepDrag>, kNumSteps> pitch, lock;
        std::array<std::array<std::unique_ptr<StepMark>, kNumSteps>, 4> marks;
        std::shared_ptr<const std::vector<float>> shape;
        uint64_t shapeKey = 0;
        bool updating = false;
    };
}
