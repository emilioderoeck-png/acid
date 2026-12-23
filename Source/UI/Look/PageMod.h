#pragma once
#include "Parts.h"
#include "../Widgets.h"

// MOD. The floor's front edge is LFO 1 running, LFO 2 is the edge of its own block, and the matrix is a wall of sixteen
// rows whose top edge shows how hard each one pulls.
namespace Look
{
    // a value bar: dragged sideways, drawn by the page
    struct AmountBar : Knob
    {
        AmountBar (PageContext& c, int index) : Knob (c, index)
        {
            setSliderStyle (juce::Slider::RotaryHorizontalDrag);
            setMouseDragSensitivity (150);
            setDoubleClickReturnValue (true, 0.0);        // double-click empties the connection
        }
    };

    struct ModUi : PageUi
    {
        static constexpr int kStep = L2_SHAPE - L1_SHAPE;
        static constexpr float kNow = 226.0f;           // where on the floor's line "now" is
        juce::uint32 heldAt = 0;
        float held = 0;

        struct Lfo
        {
            Lfo (PageContext& c, int i)
                : shape (c, L1_SHAPE + i * kStep), dest (c, L1_DEST + i * kStep), div (c, L1_DIV + i * kStep),
                  rate (c, L1_RATE + i * kStep), depth (c, L1_DEPTH + i * kStep), sync (c, L1_SYNC + i * kStep, "TEMPO SYNC") {}
            Choice shape, dest, div;
            Knob rate, depth;
            Switch sync;
        };

        struct Row
        {
            std::unique_ptr<MenuParamButton> src, dst;
            std::unique_ptr<AmountBar> amt;
            std::unique_ptr<Press> value;
        };

        explicit ModUi (PageContext& c) : PageUi (c), lfo { { { c, 0 }, { c, 1 } } }
        {
            for (int m = 0; m < kNumMatrixSlots; ++m)
            {
                const int b = MX1_SRC + m * 3;
                auto& r = rows[(size_t) m];
                r.src = std::make_unique<MenuParamButton> (c.proc.apvts, b,
                                                           [this] (juce::PopupMenu& menu, int cur) { matrixMenu (menu, true, cur); },
                                                           [this] (int v) { return matrixText (v, true); });
                r.dst = std::make_unique<MenuParamButton> (c.proc.apvts, b + 1,
                                                           [this] (juce::PopupMenu& menu, int cur) { matrixMenu (menu, false, cur); },
                                                           [this] (int v) { return matrixText (v, false); });
                for (auto* button : { r.src.get(), r.dst.get() }) { button->setAlpha (0.0f); c.host.addControl (*button); }
                r.amt = std::make_unique<AmountBar> (c, b + 2);
                r.value = std::make_unique<Press> (c, "AMOUNT " + juce::String (m + 1), "Click to type the amount.");
                auto* number = r.value.get();
                r.value->onClick = [this, number, b] { ctx.host.typeValue (b + 2, number->getBounds()); };
            }
        }
        ~ModUi() override
        {
            for (auto& r : rows) { ctx.host.removeControl (r.src.get()); ctx.host.removeControl (r.dst.get()); }
        }

        void layout() override
        {
            const int top[2] = { 0, 164 };
            for (int i = 0; i < 2; ++i)
            {
                auto& l = lfo[(size_t) i];
                const int y = top[i];
                l.shape.setBounds (16, 464 + y + (i == 1 ? 2 : 0), 96, 24);
                l.dest.setBounds (16, 504 + y + (i == 1 ? 2 : 0), 110, 24);
                l.rate.setBounds (144, 434 + y, 88, 122);
                l.depth.setBounds (246, 434 + y, 88, 122);
                l.div.setBounds (350, 464 + y + (i == 1 ? 2 : 0), 70, 24);
                l.sync.setBounds (352, 500 + y + (i == 1 ? 2 : 0), 62, 19);
            }
            for (int m = 0; m < kNumMatrixSlots; ++m)
            {
                auto& r = rows[(size_t) m];
                const int y = juce::roundToInt (357.0f + (float) m * 23.6f);
                r.src->setBounds (482, y - 1, 158, 22);
                r.dst->setBounds (646, y - 1, 138, 22);
                r.amt->setBounds (790, y - 1, 154, 22);
                r.value->setBounds (945, y - 1, 30, 22);
            }
        }

        void describe (Draw& d, Snapshot& s) override
        {
            auto& L = d.list;
            const auto& pal = d.pal;
            const auto K = kBlack;
            auto& proc = ctx.proc;

            const float phase[2] = { proc.engine.getUiLfoPhase (0), proc.engine.getUiLfoPhase (1) };
            int shape[2];
            for (int i = 0; i < 2; ++i)
            {
                shape[i] = juce::roundToInt (proc.getParam (L1_SHAPE + i * kStep));
            }
            auto wave = [] (int kind, float ph)
            {
                ph -= std::floor (ph);
                if (kind == 4)
                {
                    static const float steps[8] = { 0.7f, -0.3f, 0.95f, -0.8f, 0.2f, -0.55f, 0.5f, -1.0f };
                    return steps[juce::jlimit (0, 7, (int) (ph * 8.0f))];
                }
                return dsp::lfoShapeValue (kind, ph);
            };

            // ---- the floor: LFO 1 running
            const float a1 = 34.0f;
            auto h1 = [&] (float q) { return 34.0f + a1 * wave (shape[0], phase[0] + (q - kNow / 980.0f) * 2.2f); };
            {
                auto v = std::make_shared<std::vector<float>> ((size_t) 900);
                for (int i = 0; i < 900; ++i) (*v)[(size_t) i] = h1 (-0.4f + 1.8f * (float) i / 899.0f);
                s.floorSamples = std::move (v);
                s.floorLo = -0.4f; s.floorHi = 1.4f;
                s.floorId = 3;
                s.floor.filterPage = false;
                s.floor.front = 420.0f; s.floor.horizon = 290.0f; s.floor.rows = 13; s.floor.columns = 40;
            }
            { juce::Path below; below.addRectangle (0.0f, 468.0f, 980.0f, 272.0f); L.mass (below, K, 0.0f); }
            L.rect (kNow - 4.5f, 420.0f - h1 (kNow / 980.0f) - 4.5f, 9, 9, pal.s);

            // ---- LFO 2's block: its own shape, moving
            // (the block is a large thing to paint: its edge moves ten times a second)
            const auto now = juce::Time::getMillisecondCounter();
            if (now - heldAt >= 100) { heldAt = now; held = phase[1]; }
            const float a2 = 11.0f, at2 = held;
            auto h2 = [&] (float q) { return 13.0f + a2 * wave (shape[1], at2 + (q - kNow / 452.0f) * 2.0f); };
            d.panel (0.0f, 452.0f, 598.0f, pal.d, 0.9f, h2, 300);
            L.rect (kNow - 4.5f, 598.0f - h2 (kNow / 452.0f) - 4.5f, 9, 9, pal.s);

            for (int i = 0; i < 2; ++i)
            {
                auto& l = lfo[(size_t) i];
                const float y = (float) i * 164.0f, dy = i == 1 ? 2.0f : 0.0f;
                const int base = i * kStep;
                d.title (18, i == 0 ? 436.0f : 606.0f, "LFO " + juce::String (i + 1), pal.c);
                auto pick = [&] (Choice& c, int param, float x, float py, const char* label, float wide)
                {
                    d.pick (x, py, label, d.parts (param).first, pal.p, pal.c, ctx.host.stateOf (c), ctx.host.focusShown (c), wide);
                };
                pick (l.shape, L1_SHAPE + base, 18, 484 + y + dy, "Shape", 100);
                pick (l.dest, L1_DEST + base, 18, 524 + y + dy, "Target", 118);
                pick (l.div, L1_DIV + base, 352, 484 + y + dy, "Sync", 60);
                auto big = [&] (Knob& k)
                {
                    Draw::Big o;
                    o.valueHeight = 14.0f;
                    o.state = ctx.host.stateOf (k);
                    o.focus = ctx.host.focusShown (k);
                    return o;
                };
                const float r = i == 0 ? 33.0f : 34.0f;
                d.solid (i == 0 ? Solid::burst : Solid::globe, 188, 480 + y, r, juce::roundToInt (r * 4.32f), d.norm (L1_RATE + base), "Rate", std::make_pair (d.parts (L1_RATE + base).first, juce::String()), big (l.rate));
                d.solid (i == 0 ? Solid::ctorus : Solid::torus, 290, 480 + y, r, juce::roundToInt (r * 4.32f), d.norm (L1_DEPTH + base), "Depth", d.parts (L1_DEPTH + base), big (l.depth));
                d.button (352, 500 + y + dy, "Tempo", l.sync.getToggleState(), pal.c, i == 0 ? K : pal.d, ctx.host.stateOf (l.sync), ctx.host.focusShown (l.sync));
            }

            // ---- the matrix
            std::array<float, kNumMatrixSlots> amount, tower;                  // a cable pulls only with both ends plugged in
            for (int m = 0; m < kNumMatrixSlots; ++m)
            {
                amount[(size_t) m] = proc.getParam (MX1_SRC + m * 3 + 2);
                const bool live = juce::roundToInt (proc.getParam (MX1_SRC + m * 3)) > 0 && juce::roundToInt (proc.getParam (MX1_SRC + m * 3 + 1)) > 0;
                tower[(size_t) m] = live ? amount[(size_t) m] : 0.0f;
            }
            d.panel (452.0f, 980.0f, 330.0f, pal.c, 1.0f, [tower] (float q)
            {
                const float u = q * 16.0f;
                const int i = juce::jmin (15, (int) u);
                return u - (float) i < 0.86f ? juce::jmin (1.0f, std::abs (tower[(size_t) i])) * 46.0f : 0.0f;
            }, 640);
            d.title (468, 336, "MATRIX", K);
            L.cut (648, 346, "Target", 7, K, -1, 0.7f);
            L.cut (792, 346, "Amount", 7, K, -1, 0.7f);
            for (int m = 0; m < kNumMatrixSlots; ++m)
            {
                auto& r = rows[(size_t) m];
                const float y = 357.0f + (float) m * 23.6f;
                const int b = MX1_SRC + m * 3;
                const int from = juce::roundToInt (proc.getParam (b)), to = juce::roundToInt (proc.getParam (b + 1));
                const float v = amount[(size_t) m];
                const bool used = from > 0 && to > 0;
                if (m % 2 == 0) L.rect (452, y - 3, 528, 23.6f, K, 0.11f);
                auto name = [&] (const juce::String& text, float x, float wide, bool on, MenuParamButton& button)
                {
                    const float full = Letters::get().textWidth (text, 8.8f), h = full <= wide ? 8.8f : juce::jmax (7.0f, 8.8f * wide / full);
                    const auto shown = fitText (text, wide, [h] (const juce::String& t) { return Letters::get().textWidth (t, h); });
                    const float w = L.cut (x, y + 13, shown, h, K, -1, on ? 1.0f : 0.4f);
                    if (ctx.host.stateOf (button) > 0 || ctx.host.focusShown (button)) L.rect (x, y + 16, w, 1.5f, K);
                };
                name (matrixText (from, true).toUpperCase(), 486, 150, from > 0, *r.src);
                name (matrixText (to, false).toUpperCase(), 648, 132, to > 0, *r.dst);
                L.cut (468, y + 13, juce::String (m + 1), 7, K, -1, 0.55f);
                if (used || std::abs (v) > 0.001f) L.cut (966, y + 13, juce::String (juce::roundToInt (v * 100.0f)), 8.8f, K, 1, used ? 1.0f : 0.4f);
                if (ctx.host.stateOf (*r.value) > 0 || ctx.host.focusShown (*r.value)) L.rect (946, y + 16, 20, 1.5f, K);
                L.rect (792, y + 7, 150, 3, K, 0.2f);
                if (used)
                {
                    const float w = juce::jlimit (-1.0f, 1.0f, v) * 75.0f;
                    L.rect (867 + juce::jmin (0.0f, w), y + 3.5f, std::abs (w), 10, K);
                    L.rect (867 + w - 2, y, 5, 17, pal.s);
                }
                else L.rect (865 + juce::jlimit (-1.0f, 1.0f, v) * 75.0f, y + 4, 4, 9, K, 0.33f);     // where it would start from
                if (ctx.host.stateOf (*r.amt) == 2 || ctx.host.focusShown (*r.amt)) L.frame (790, y - 2, 154, 21, 1.2f, K);
            }
        }

    private:
        // choice list of the source parameter: OFF, the macros, then the knob names (the target list is the same without the macros)
        static const juce::StringArray& matrixNames()
        {
            static const juce::StringArray n = juce::StringArray::fromTokens (kSpecs[MX1_SRC].choices, "|", "");
            return n;
        }

        void matrixMenu (juce::PopupMenu& menu, bool source, int cur)
        {
            const auto& n = matrixNames();
            const int first = source ? 1 + kNumMacros : 1;
            menu.addItem (1, "OFF", true, cur == 0);
            if (source)
            {
                juce::PopupMenu macros;
                for (int k = 1; k <= kNumMacros; ++k)
                    macros.addItem (k + 1, "MACRO " + juce::String (k) + "   " + ctx.proc.getMacroName (k - 1), true, cur == k);
                menu.addSubMenu ("MACROS", macros);
            }
            int pos = 0;
            for (const auto& grp : kMapGroups)
            {
                juce::PopupMenu sub;
                for (int i = 0; i < grp.count; ++i, ++pos)
                    sub.addItem (first + pos + 1, n[1 + kNumMacros + pos], true, cur == first + pos);
                menu.addSubMenu (grp.name, sub);
            }
            if (source)
            {
                juce::PopupMenu live;                                   // these move while you play
                for (int k = 0; k < kNumLiveSources; ++k)
                    live.addItem (kFirstLiveSrc + k + 1, n[kFirstLiveSrc + k], true, cur == kFirstLiveSrc + k);
                menu.addSubMenu ("LIVE", live);
            }
        }

        juce::String matrixText (int v, bool source) const
        {
            const auto& n = matrixNames();
            if (v <= 0) return "OFF";
            if (source && v <= kNumMacros) return ctx.proc.getMacroName (v - 1);
            return n[juce::jlimit (1 + kNumMacros, n.size() - 1, source ? v : v + kNumMacros)];
        }

        std::array<Lfo, 2> lfo;
        std::array<Row, kNumMatrixSlots> rows;
    };
}
