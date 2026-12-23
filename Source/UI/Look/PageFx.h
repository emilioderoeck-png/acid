#pragma once
#include "Parts.h"
#include "../Widgets.h"

// FX. The floor's front edge is the distortion's transfer curve, the delay's edge is its echoes, and the rack is four
// steps the sound walks down.
namespace Look
{
    struct FxUi : PageUi
    {
        static constexpr int kRow = 106;

        struct Slot
        {
            Slot (PageContext& c, int k)
                : grip (c.proc.apvts, k, kRow), type (c, FX1_TYPE + k * kFxStride), mix (c, FX1_TYPE + k * kFxStride + 1),
                  p1 (c, FX1_TYPE + k * kFxStride + 2), p2 (c, FX1_TYPE + k * kFxStride + 3), p3 (c, FX1_TYPE + k * kFxStride + 4)
            {
                grip.setAlpha (0.0f);
                grip.setTooltip ("Drag up or down to reorder. The signal runs 1, 2, 3, 4.");
                c.host.addControl (grip);
            }
            SlotGrip grip;
            Choice type;
            Knob mix, p1, p2, p3;
        };

        explicit FxUi (PageContext& c)
            : PageUi (c), dtype (c, D_TYPE), dtime (c, DLY_TIME), drive (c, D_DRIVE), dmix (c, D_MIX),
              dlyMix (c, DLY_MIX), feedback (c, DLY_FB), tone (c, DLY_TONE),
              slot { { { c, 0 }, { c, 1 }, { c, 2 }, { c, 3 } } }
        {
        }
        ~FxUi() override { for (auto& s : slot) ctx.host.removeControl (&s.grip); }

        void layout() override
        {
            dtype.setBounds (16, 492, 96, 24);
            drive.setBounds (138, 458, 104, 144);
            dmix.setBounds (270, 468, 96, 130);
            dtime.setBounds (16, 656, 84, 24);
            Knob* dl[3] = { &dlyMix, &feedback, &tone };
            for (int i = 0; i < 3; ++i) dl[i]->setBounds (150 + i * 92 - 36, 642, 72, 66);
            for (int k = 0; k < kNumFxSlots; ++k)
            {
                auto& s = slot[(size_t) k];
                const int y = 318 + k * kRow;
                s.grip.setBounds (434, y + 58, 28, 26);
                s.type.setBounds (480, y + 34, 136, 24);
                Knob* four[4] = { &s.mix, &s.p1, &s.p2, &s.p3 };
                for (int j = 0; j < 4; ++j) four[j]->setBounds (646 + j * 84 - 32, y + 31 - 24, 64, 66);
            }
        }

        void describe (Draw& d, Snapshot& s) override
        {
            auto& L = d.list;
            const auto& pal = d.pal;
            const auto K = kBlack;
            auto& proc = ctx.proc;

            // ---- the floor: what the distortion does to a signal going from all the way down to all the way up
            {
                const int type = juce::roundToInt (proc.getParam (D_TYPE));
                const float dr = proc.getParam (D_DRIVE), mx = proc.getParam (D_MIX);
                const uint64_t key = (uint64_t) type * 1000003u * 1000003u + (uint64_t) juce::roundToInt (dr * 10000.0f) * 1000003u + (uint64_t) juce::roundToInt (mx * 10000.0f) + 1;
                if (key != shapeKey)
                {
                    shapeKey = key;
                    std::vector<float> v (1200);
                    for (int i = 0; i < 1200; ++i)
                    {
                        const float q = -0.4f + 1.8f * (float) i / 1199.0f, x = juce::jlimit (-1.0f, 1.0f, (q - 0.21f) / 0.21f);
                        const float wet = dsp::distortStatic (type, x, dr);
                        v[(size_t) i] = 52.0f + 44.0f * juce::jlimit (-1.15f, 1.15f, x + mx * (wet - x));
                    }
                    shape = std::make_shared<const std::vector<float>> (std::move (v));
                }
                s.floorSamples = shape;
                s.floorLo = -0.4f; s.floorHi = 1.4f;
                s.floorId = 5;
                s.floor.filterPage = false;
                s.floor.front = 438.0f; s.floor.horizon = 290.0f; s.floor.rows = 13; s.floor.columns = 40;
            }
            { juce::Path below; below.addRectangle (0.0f, 486.0f, 980.0f, 254.0f); L.mass (below, K, 0.0f); }

            auto big = [&] (Knob& k, float height)
            {
                Draw::Big o;
                o.valueHeight = height;
                o.state = ctx.host.stateOf (k);
                o.focus = ctx.host.focusShown (k);
                return o;
            };
            auto pick = [&] (Choice& c, int param, float x, float y, const juce::String& label, uint32_t ink, uint32_t arrow, float wide)
            {
                d.pick (x, y, label, d.parts (param).first, ink, arrow, ctx.host.stateOf (c), ctx.host.focusShown (c), wide);
            };

            d.title (18, 452, "DISTORTION", pal.c);
            pick (dtype, D_TYPE, 18, 512, "Type", pal.p, pal.c, 100);
            d.solid (Solid::burst, 190, 510, 44, 190, d.norm (D_DRIVE), "Drive", d.parts (D_DRIVE), big (drive, 16));
            d.solid (Solid::globe, 318, 510, 36, 156, d.norm (D_MIX), "Mix", d.parts (D_MIX), big (dmix, 14));
            if (juce::roundToInt (proc.getParam (D_TYPE)) == 0)      // nothing to drive: both sit back at 55%, like an empty slot
            {
                juce::Path veil;
                veil.addEllipse (190.0f - 58.0f, 510.0f - 58.0f, 116.0f, 116.0f);
                veil.addEllipse (318.0f - 50.0f, 510.0f - 50.0f, 100.0f, 100.0f);
                veil.addRectangle (140.0f, 569.0f, 100.0f, 36.0f);
                veil.addRectangle (275.0f, 561.0f, 86.0f, 34.0f);
                veil.setUsingNonZeroWinding (true);
                L.fill (veil, kBlack, 0.45f);
            }

            // ---- the delay: its edge is its echoes
            {
                const float mx = proc.getParam (DLY_MIX), fall = juce::jlimit (0.0f, 0.95f, proc.getParam (DLY_FB));
                const float gap = 0.05f + 0.048f * (float) juce::roundToInt (proc.getParam (DLY_TIME));
                const float first = mx > 0.0f ? juce::jmin (36.0f, 8.0f + 90.0f * mx) : 0.0f;
                d.panel (0.0f, 420.0f, 616.0f, pal.d, 0.9f, [gap, fall, first] (float q)
                {
                    float m = 0.0f, a = first;
                    for (float c = 0.05f; c < 1.0f; c += gap, a *= fall)
                        if (q >= c) m = juce::jmax (m, a * std::exp (-(q - c) * 26.0f));
                    return m;
                });
                d.title (18, 626, "DELAY", pal.c);
                pick (dtime, DLY_TIME, 18, 676, "Time", pal.p, pal.c, 88);
                Knob* dl[3] = { &dlyMix, &feedback, &tone };
                const int ids[3] = { DLY_MIX, DLY_FB, DLY_TONE };
                const char* names[3] = { "Mix", "Feedback", "Tone" };
                for (int i = 0; i < 3; ++i)
                {
                    Draw::Small o;
                    o.ink = pal.c; o.lab = pal.p;
                    o.state = ctx.host.stateOf (*dl[i]);
                    o.focus = ctx.host.focusShown (*dl[i]);
                    d.small (150.0f + (float) i * 92.0f, 668, 20, d.norm (ids[i]), names[i], d.text (ids[i]), o);
                }
            }

            // ---- the rack
            const bool sounding = s.peak > 0.002f;
            const float sway = sounding ? (float) ((juce::Time::getMillisecondCounter() / 100) % 64) * juce::MathConstants<float>::twoPi / 16.0f : 0.0f;
            for (int k = 0; k < kNumFxSlots; ++k)
            {
                auto& slotUi = slot[(size_t) k];
                const int base = FX1_TYPE + k * kFxStride;
                const int type = juce::roundToInt (proc.getParam (base));
                const float y = 318.0f + (float) (k * kRow), mixv = proc.getParam (base + 1);
                const bool odd = (k & 1) != 0, off = type == 0;
                const uint32_t bg = odd ? pal.d : pal.c, ink = odd ? pal.c : K, lab = odd ? pal.p : K;
                const float amp = off ? 0.0f : 14.0f * mixv, freq = 18.0f + (float) k * 9.0f;
                d.panel (420.0f, 980.0f, y, bg, 0.7f, [amp, freq, sway] (float q) { return q < 0.98f ? amp * (std::sin (q * freq + sway) * 0.5f + 0.5f) : 0.0f; }, 280);
                L.word (436, y + 14, 40, juce::String (k + 1), ink);
                pick (slotUi.type, base, 482, y + 52, "Slot " + juce::String (k + 1), lab, ink, 130);
                for (int g = 0; g < 3; ++g) L.rect (436, y + 66 + (float) g * 5.0f, 24, ctx.host.stateOf (slotUi.grip) > 0 ? 3.0f : 2.0f, ink);

                Knob* four[4] = { &slotUi.mix, &slotUi.p1, &slotUi.p2, &slotUi.p3 };
                for (int j = 0; j < 4; ++j)
                {
                    const juce::String name = j == 0 ? juce::String ("Mix") : off ? "P" + juce::String (j) : juce::String (dsp::fx::paramLabel (type, j - 1));
                    Draw::Small o;
                    o.ink = odd ? pal.c : K; o.lab = lab; o.strength = off ? 0.55f : 1.0f; o.nameWidth = 70.0f;
                    o.state = ctx.host.stateOf (*four[j]);
                    o.focus = ctx.host.focusShown (*four[j]);
                    if (! odd) { o.track = K; o.trackAlpha = 0.18f; }
                    d.small (646.0f + (float) j * 84.0f, y + 31.0f, j != 0 ? 16.0f : 20.0f, d.norm (base + 1 + j), name, d.text (base + 1 + j), o);
                }
            }
        }

        Choice dtype, dtime;
        Knob drive, dmix, dlyMix, feedback, tone;
        std::array<Slot, 4> slot;
        std::shared_ptr<const std::vector<float>> shape;
        uint64_t shapeKey = 0;
    };
}
