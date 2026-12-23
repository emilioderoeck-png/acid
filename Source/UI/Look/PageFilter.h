#pragma once
#include "Parts.h"

// FILTER. The floor's front edge is the filter; the two blocks of colour on the right are the envelopes (their top edges
// are the curves, with square handles to drag); filter 2's edge is its own notch.
namespace Look
{
    // ---------------------------------------------------------------- the envelopes' shapes, shared by drawing and dragging
    struct EnvShape
    {
        float x0 = 606, w = 374, y0 = 424, h = 102;
        float peak = 0.03f, decay = 0.5f, sustain = 0, hold = 0.6f, release = 0.2f, power = 2.6f;

        juce::Point<float> at (float q, float level) const { return { x0 + q * w, y0 - level * h }; }
        juce::Point<float> peakPoint() const { return at (peak, 1.0f); }
        juce::Point<float> decayPoint() const { return at (peak + decay, sustain); }
        juce::Point<float> holdPoint() const { return at (hold, sustain); }
        juce::Point<float> endPoint() const { return at (hold + release, 0.0f); }

        juce::Path mass() const
        {
            juce::Path p;
            p.startNewSubPath (at (0, 0));
            p.lineTo (peakPoint());
            for (int i = 1; i <= 24; ++i)
            {
                const float q = (float) i / 24.0f;
                p.lineTo (at (peak + q * decay, sustain + (1.0f - sustain) * std::pow (1.0f - q, power)));
            }
            if (sustain > 0.001f)
            {
                p.lineTo (holdPoint());
                for (int i = 1; i <= 14; ++i)
                {
                    const float q = (float) i / 14.0f;
                    p.lineTo (at (hold + q * release, sustain * std::pow (1.0f - q, 2.2f)));
                }
            }
            p.lineTo (x0 + w, y0);
            p.lineTo (x0 + w, 740.0f);
            p.lineTo (x0, 740.0f);
            p.closeSubPath();
            return p;
        }

        static EnvShape filter (float nA, float nD, float S, float nR)
        {
            EnvShape e;
            e.peak = 0.03f + 0.2f * nA;
            e.decay = juce::jmin (0.12f + 0.85f * nD, 0.97f - e.peak);
            e.sustain = S;
            e.hold = juce::jmin (juce::jmax (0.62f, e.peak + e.decay + 0.03f), 0.86f);
            e.decay = juce::jmin (e.decay, e.hold - e.peak);
            e.release = juce::jmin (0.04f + 0.5f * nR, 1.0f - e.hold);
            return e;
        }

        static EnvShape amp (float nA, float nD, float S, float nR)
        {
            EnvShape e;
            e.y0 = 652; e.h = 78; e.power = 2.2f;
            e.peak = 0.03f + 0.22f * juce::jmax (0.0f, nA - 0.081f);
            e.decay = 0.05f + 0.25f * nD;
            e.sustain = S;
            e.hold = juce::jmax (0.60f, e.peak + e.decay);
            e.release = juce::jmin (0.12f + nR, 1.0f - e.hold);
            return e;
        }
    };

    // the three square points of one envelope: attack, decay with sustain, release
    struct EnvHandles : juce::Component, juce::SettableTooltipClient
    {
        EnvHandles (PageContext& c, int a, int d, int s, int r, bool isAmp) : ctx (c), iA (a), iD (d), iS (s), iR (r), amp (isAmp)
        {
            setTooltip ("Drag the square points to shape how this changes over each note.");
            c.host.addControl (*this);
        }
        ~EnvHandles() override { ctx.host.removeControl (this); }

        EnvShape shape() const
        {
            auto n = [this] (int i) { return ctx.param (i).getValue(); };
            const float S = juce::jlimit (0.0f, 1.0f, ctx.proc.getParam (iS));
            return amp ? EnvShape::amp (n (iA), n (iD), S, n (iR)) : EnvShape::filter (n (iA), n (iD), S, n (iR));
        }
        // the points, in window coordinates, and which of them are shown
        std::array<std::pair<juce::Point<float>, bool>, 3> points() const
        {
            const auto e = shape();
            const bool full = e.sustain > 0.99f;
            return { { { e.peakPoint(), true },
                       { full ? e.holdPoint() : e.decayPoint(), true },
                       { e.sustain > 0.001f ? e.endPoint() : e.decayPoint(), e.sustain > 0.001f } } };
        }
        int handleAt (juce::Point<float> p) const
        {
            int best = -1;
            float d = 11.0f;
            const auto pts = points();
            for (int i = 0; i < 3; ++i)
                if (pts[(size_t) i].second && pts[(size_t) i].first.getDistanceFrom (p) < d) { d = pts[(size_t) i].first.getDistanceFrom (p); best = i; }
            return best;
        }
        bool hitTest (int x, int y) override { return handleAt (getPosition().toFloat() + juce::Point<float> ((float) x, (float) y)) >= 0; }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = handleAt (getPosition().toFloat() + e.position);
            if (dragging == 0) ctx.proc.beginGesture (iA);
            if (dragging == 1) { ctx.proc.beginGesture (iD); ctx.proc.beginGesture (iS); }
            if (dragging == 2) ctx.proc.beginGesture (iR);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging < 0) return;
            const auto p = getPosition().toFloat() + e.position;
            const auto s = shape();
            const float q = (p.x - s.x0) / s.w;
            auto set = [this] (int i, float n) { ctx.proc.setParam (i, ctx.param (i).convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n))); };
            if (dragging == 0) set (iA, amp ? 0.081f + (q - 0.03f) / 0.22f : (q - 0.03f) / 0.2f);
            else if (dragging == 1)
            {
                set (iD, amp ? (q - s.peak - 0.05f) / 0.25f : (q - s.peak - 0.12f) / 0.85f);
                ctx.proc.setParam (iS, juce::jlimit (0.0f, 1.0f, (s.y0 - p.y) / s.h));
            }
            else set (iR, amp ? q - s.hold - 0.12f : (q - s.hold - 0.04f) / 0.5f);
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging == 0) ctx.proc.endGesture (iA);
            if (dragging == 1) { ctx.proc.endGesture (iD); ctx.proc.endGesture (iS); }
            if (dragging == 2) ctx.proc.endGesture (iR);
            dragging = -1;
        }

        PageContext& ctx;
        int iA, iD, iS, iR;
        bool amp;
        int dragging = -1;
    };

    struct FilterUi : PageUi
    {
        explicit FilterUi (PageContext& c)
            : PageUi (c),
              type (c, F_TYPE), type2 (c, F2_TYPE), route (c, F2_ROUTE),
              cutoff (c, CUTOFF), reso (c, RESO), envAmt (c, ENV_AMT), accent (c, ACCENT), keyTrack (c, KEY_TRACK),
              cutoff2 (c, F2_CUTOFF), reso2 (c, F2_RESO), env2 (c, F2_ENV), mix2 (c, F2_MIX),
              fA (c, FE_A), fD (c, FE_D), fS (c, FE_S), fR (c, FE_R),
              aA (c, AE_A), aD (c, AE_D), aS (c, AE_S), aR (c, AE_R),
              filterHandles (c, FE_A, FE_D, FE_S, FE_R, false), ampHandles (c, AE_A, AE_D, AE_S, AE_R, true)
        {
        }

        float tabBandWidth() const override { return 412.0f; }

        void layout() override
        {
            cutoff.setBounds (26, 478, 132, 178);
            reso.setBounds (188, 478, 110, 150);
            envAmt.setBounds (319, 493, 96, 131);
            accent.setBounds (435, 478, 110, 150);
            keyTrack.setBounds (350, 635, 90, 30);
            type.setBounds (196, 634, 94, 28);
            type2.setBounds (16, 704, 88, 28);
            route.setBounds (522, 704, 80, 28);
            const int x2[4] = { 136, 226, 364, 460 };
            Knob* f2[4] = { &cutoff2, &reso2, &env2, &mix2 };
            for (int i = 0; i < 4; ++i) f2[i]->setBounds (x2[i] - 18, 694, 80, 36);
            fA.setBounds (622, 458, 48, 74);
            fS.setBounds (838, 458, 48, 74);
            fR.setBounds (914, 458, 52, 74);
            fD.setBounds (724, 432, 80, 122);
            Knob* a[4] = { &aA, &aD, &aS, &aR };
            for (int i = 0; i < 4; ++i) a[i]->setBounds (652 + i * 94 - 30, 663, 60, 72);
            filterHandles.setBounds (606, 300, 374, 134);
            ampHandles.setBounds (606, 560, 374, 100);
        }

        void describe (Draw& d, Snapshot& s) override
        {
            auto& L = d.list;
            const auto& pal = d.pal;
            const auto K = kBlack;
            auto& proc = ctx.proc;

            // ---- the floor's words
            d.title (18, 450, "FILTER 1", pal.c);
            for (auto [name, x] : { std::make_pair ("200", 162.0f), std::make_pair ("1k", 330.0f), std::make_pair ("5k", 498.0f) })
            {
                L.rect (x - 1, 446, 2, 6, pal.p);
                L.cut (x, 461, name, 7.5f, pal.p, 0, 0.8f);
            }

            // ---- the five that make the sound
            auto big = [&] (Knob& k, float height, bool bipolar)
            {
                Draw::Big o;
                o.valueHeight = height;
                o.bipolar = bipolar;
                o.state = ctx.host.stateOf (k);
                o.focus = ctx.host.focusShown (k);
                return o;
            };
            d.solid (Solid::burst, 92, 546, 56, 244, d.norm (CUTOFF), "Cutoff", d.parts (CUTOFF), big (cutoff, 19, false));
            d.solid (Solid::torus, 243, 534, 44, 190, d.norm (RESO), "Reso", d.parts (RESO), big (reso, 16, false));
            d.solid (Solid::globe, 367, 540, 36, 156, d.norm (ENV_AMT), "Env amt", d.parts (ENV_AMT), big (envAmt, 15, true));
            d.solid (Solid::ctorus, 490, 534, 44, 190, d.norm (ACCENT), "Accent", d.parts (ACCENT), big (accent, 16, false));

            d.pick (200, 658, "Type", d.parts (F_TYPE).first, pal.p, pal.c, ctx.host.stateOf (type), ctx.host.focusShown (type), 110);
            auto small = [&] (Knob& k, int param, float x, float y, float r, const char* name, uint32_t ink, uint32_t lab, bool side, bool bipolar, float strength)
            {
                Draw::Small o;
                o.ink = ink; o.lab = lab; o.side = side; o.bipolar = bipolar; o.strength = strength;
                o.state = ctx.host.stateOf (k);
                o.focus = ctx.host.focusShown (k);
                if (ink == kBlack) { o.track = kBlack; o.trackAlpha = 0.18f; }
                d.small (x, y, r, d.norm (param), name, d.text (param), o);
            };
            small (keyTrack, KEY_TRACK, 364, 650, 10, "Key track", pal.c, pal.p, true, false, 1.0f);

            // ---- filter 2: its edge is its own shape
            {
                const int type = juce::roundToInt (proc.getParam (F2_TYPE));
                const float at = juce::jlimit (0.05f, 0.95f, 0.555f + (d.norm (F2_CUTOFF) - 0.55f) * 0.8f);
                juce::Path p;
                for (int i = 0; i <= 200; ++i)
                {
                    const float q = (float) i / 200.0f, z = (q - at) * 26.0f, peak = 1.0f / (1.0f + z * z), step = 1.0f / (1.0f + std::exp (-z * 1.4f));
                    float dy = 17.0f * peak;                                           // notches, and anything with its own comb
                    if (type == 0 || type == 1 || (type >= 4 && type <= 7)) dy = 17.0f * step;                  // low pass: falls after the cutoff
                    else if (type == 3 || type == 8 || type == 9) dy = 17.0f * (1.0f - step);                   // high pass
                    else if (type == 2 || type == 10 || type == 11 || type == 14) dy = 12.0f - 16.0f * peak;    // band pass, peak
                    const juce::Point<float> pt (q * 606.0f, 676.0f + dy);
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                p.lineTo (606.0f, 740.0f);
                p.lineTo (0.0f, 740.0f);
                p.closeSubPath();
                L.mass (p, pal.d, 0.0f);
                d.title (18, 686, "FILTER 2", pal.c);
                d.pick (18, 728, "Type", d.parts (F2_TYPE).first, pal.p, pal.c, ctx.host.stateOf (type2), ctx.host.focusShown (type2), 76);
                d.pick (524, 728, "Routing", d.parts (F2_ROUTE).first, pal.p, pal.c, ctx.host.stateOf (route), ctx.host.focusShown (route), 70);
                const float strength = proc.getParam (F2_MIX) <= 0.0f ? 0.55f : 1.0f;     // filter 2 is bypassed
                const float st = strength < 1.0f ? 0.8f : 1.0f;
                small (cutoff2, F2_CUTOFF, 136, 712, 12, "Cutoff", pal.c, pal.p, true, false, st);
                small (reso2, F2_RESO, 226, 712, 12, "Reso", pal.c, pal.p, true, false, st);
                small (env2, F2_ENV, 364, 712, 12, "Env amt", pal.c, pal.p, true, true, st);
                small (mix2, F2_MIX, 460, 712, 12, "Mix", pal.c, pal.p, true, false, 1.0f);
            }

            // ---- the envelopes: each block of colour is its envelope
            const auto fe = filterHandles.shape();
            const auto ae = ampHandles.shape();
            L.mass (fe.mass(), pal.c);
            d.title (618, 424, "FILTER ENV", K);
            small (fA, FE_A, 646, 482, 15, "Attack", K, K, false, false, 1.0f);
            small (fS, FE_S, 862, 482, 15, "Sustain", K, K, false, false, 1.0f);
            small (fR, FE_R, 940, 482, 15, "Release", K, K, false, false, 1.0f);
            {
                auto o = big (fD, 13.5f, false);
                o.ink = K; o.hot = K; o.track = K; o.trackAlpha = 0.18f;
                d.solid (Solid::spiral, 764, 473, 31, 134, d.norm (FE_D), "Decay", d.parts (FE_D), o);
            }
            L.mass (ae.mass(), pal.d);
            d.title (624, 586, "AMP ENV", pal.c);
            const char* names[4] = { "Attack", "Decay", "Sustain", "Release" };
            Knob* ak[4] = { &aA, &aD, &aS, &aR };
            const int ap[4] = { AE_A, AE_D, AE_S, AE_R };
            for (int i = 0; i < 4; ++i) small (*ak[i], ap[i], 652.0f + (float) i * 94.0f, 684, 14, names[i], pal.c, pal.p, false, false, 1.0f);

            // the square points (over everything)
            auto handles = [&] (const EnvHandles& h, uint32_t fill, uint32_t edge)
            {
                for (const auto& [p, shown] : h.points())
                {
                    if (! shown) continue;
                    L.rect (p.x - 5, p.y - 5, 10, 10, fill);
                    L.frame (p.x - 5, p.y - 5, 10, 10, 3.5f, edge);
                }
            };
            handles (filterHandles, pal.c, K);
            handles (ampHandles, K, pal.c);

            s.envLines = true;
            s.fx0 = fe.x0; s.fw = fe.w; s.fy0 = fe.y0; s.fh = fe.h; s.fPeak = fe.peak; s.fDecay = fe.decay; s.fSustain = fe.sustain;
            s.ay0 = ae.y0; s.ah = ae.h; s.aPeak = ae.peak; s.aHold = ae.hold;
        }

        Choice type, type2, route;
        Knob cutoff, reso, envAmt, accent, keyTrack, cutoff2, reso2, env2, mix2, fA, fD, fS, fR, aA, aD, aS, aR;
        EnvHandles filterHandles, ampHandles;
    };
}
