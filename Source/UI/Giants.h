#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// The giants: KRAKEN (a squid with huge arms), CTHULHU (rising from the bottom of the window, wings spread) and SERPENT
// (a sea serpent that snakes through the whole window with a glowing lure). They are drawn in pixels, in tones of the
// theme's own body colour so the controls on top stay readable, with glowing neon eyes. They swim about slowly, thrash
// with the level of the sound and flare when a note hits.
//
// The drawing is plain C++ on a small pixel canvas (245 x 185, shown at 4x), so it can be checked on its own.

namespace Giants
{
    constexpr int W = 245, H = 185;
    using u32 = std::uint32_t;

    struct Pt { float x, y; };

    inline u32 mix (u32 a, u32 b, float k)
    {
        auto ch = [&] (int sh) { return (u32) std::min (255.0f, std::max (0.0f, (float) ((a >> sh) & 255) * (1.0f - k) + (float) ((b >> sh) & 255) * k)); };
        return 0xff000000u | (ch (16) << 16) | (ch (8) << 8) | ch (0);
    }

    struct Pal { u32 bg, ink, accent, neon, body, shade, hi, edge, eyeRing; };

    inline Pal paletteFor (const Monsters::Theme& t)
    {
        Pal p;
        p.bg = t.bg; p.ink = t.ink; p.accent = t.accent; p.neon = t.neon;
        if (t.light)
        {
            p.body = mix (t.bg, t.ink, 0.20f); p.shade = mix (t.bg, t.ink, 0.36f); p.edge = mix (t.bg, t.ink, 0.62f);
        }
        else
        {
            p.body = mix (t.bg, 0xff000000, 0.30f); p.shade = mix (t.bg, 0xff000000, 0.48f); p.edge = mix (t.bg, 0xff000000, 0.72f);
        }
        p.hi = mix (t.bg, t.accent, 0.55f);
        p.eyeRing = mix (t.neon, 0xff000000, 0.55f);
        return p;
    }

    struct Canvas
    {
        std::vector<u32> p = std::vector<u32> ((size_t) (W * H), 0u);

        void clear() { std::fill (p.begin(), p.end(), 0u); }
        void put (int x, int y, u32 c) { if (x >= 0 && y >= 0 && x < W && y < H) p[(size_t) (y * W + x)] = c; }

        void disc (float cx, float cy, float r, u32 c)
        {
            const int x0 = std::max (0, (int) std::floor (cx - r)), x1 = std::min (W - 1, (int) std::ceil (cx + r));
            const int y0 = std::max (0, (int) std::floor (cy - r)), y1 = std::min (H - 1, (int) std::ceil (cy + r));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float dx = (float) x - cx, dy = (float) y - cy;
                    if (dx * dx + dy * dy <= r * r + 0.3f) p[(size_t) (y * W + x)] = c;
                }
        }

        void ell (float cx, float cy, float rx, float ry, float ang, u32 c)
        {
            const float m = std::max (rx, ry) + 1.0f, ca = std::cos (ang), sa = std::sin (ang);
            const int x0 = std::max (0, (int) std::floor (cx - m)), x1 = std::min (W - 1, (int) std::ceil (cx + m));
            const int y0 = std::max (0, (int) std::floor (cy - m)), y1 = std::min (H - 1, (int) std::ceil (cy + m));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float dx = (float) x - cx, dy = (float) y - cy;
                    const float u = (dx * ca + dy * sa) / rx, v = (-dx * sa + dy * ca) / ry;
                    if (u * u + v * v <= 1.0f) p[(size_t) (y * W + x)] = c;
                }
        }

        void tri (Pt a, Pt b, Pt c, u32 col)
        {
            const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (W - 1, (int) std::ceil (std::max ({ a.x, b.x, c.x })));
            const int y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (H - 1, (int) std::ceil (std::max ({ a.y, b.y, c.y })));
            auto s = [] (float px, float py, Pt q, Pt r) { return (px - r.x) * (q.y - r.y) - (q.x - r.x) * (py - r.y); };
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float fx = (float) x + 0.5f, fy = (float) y + 0.5f;
                    const float d1 = s (fx, fy, a, b), d2 = s (fx, fy, b, c), d3 = s (fx, fy, c, a);
                    if (! ((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0))) p[(size_t) (y * W + x)] = col;
                }
        }

        // a stroke that changes width from one end to the other
        void stroke (Pt a, Pt b, float r0, float r1, u32 c)
        {
            const float len = std::hypot (b.x - a.x, b.y - a.y);
            const int n = std::max (1, (int) std::ceil (len * 1.2f));
            for (int i = 0; i <= n; ++i)
            {
                const float t = (float) i / (float) n;
                disc (a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, r0 + (r1 - r0) * t, c);
            }
        }

        // a one-pixel outline round everything drawn
        void outline (u32 col)
        {
            std::vector<u32> o = p;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    if (p[(size_t) (y * W + x)] == 0)
                    {
                        const bool nb = (x + 1 < W && p[(size_t) (y * W + x + 1)]) || (x > 0 && p[(size_t) (y * W + x - 1)])
                                     || (y + 1 < H && p[(size_t) ((y + 1) * W + x)]) || (y > 0 && p[(size_t) ((y - 1) * W + x)]);
                        if (nb) o[(size_t) (y * W + x)] = col;
                    }
            p.swap (o);
        }

        void eye (float cx, float cy, float r, const Pal& P)
        {
            disc (cx, cy, r + 2.0f, P.eyeRing);
            disc (cx, cy, r, P.neon);
            disc (cx + 0.5f, cy + 0.5f, r * 0.42f, 0xff0e0d10);
        }
    };

    // an arm or tentacle: a wavy chain of discs that tapers, returns the tip position
    struct Chain
    {
        Pt tip; float tipAng;
    };

    inline Chain tentacle (Canvas& c, const Pal& P, Pt base, float baseAng, float length, int segs, float r0, float r1,
                           float t, float phase, float amp, float freq, u32 col, bool suckers, float curl = 0.0f)
    {
        Pt p = base;
        float ang = baseAng;
        const float seg = length / (float) segs;
        for (int i = 0; i < segs; ++i)
        {
            const float f = (float) (i + 1) / (float) segs;
            ang = baseAng + amp * std::sin (t * freq - (float) i * 0.32f + phase) * std::pow (f, 0.8f) + curl * f * f;
            const Pt q { p.x + std::cos (ang) * seg, p.y + std::sin (ang) * seg };
            const float ra = r0 + (r1 - r0) * ((float) i / (float) segs), rb = r0 + (r1 - r0) * f;
            c.stroke (p, q, ra, rb, col);
            if (suckers && i % 3 == 1 && ra > 1.4f)
                c.put ((int) (p.x - std::sin (ang) * ra * 0.5f), (int) (p.y + std::cos (ang) * ra * 0.5f), P.hi);
            p = q;
        }
        return { p, ang };
    }

    // ------------------------------------------------------------------------------------------------ KRAKEN
    inline void kraken (Canvas& c, const Pal& P, float t, float lvl, float hit)
    {
        const float cx = (float) W * 0.5f + (float) W * 0.30f * std::sin (t * 0.16f);
        const float cy = (float) H * 0.30f + (float) H * 0.10f * std::sin (t * 0.11f + 1.0f) - hit * 7.0f;
        const float tilt = 0.16f * std::cos (t * 0.16f);
        const float ct = std::cos (tilt), st = std::sin (tilt);
        auto R = [&] (float x, float y) { return Pt { cx + x * ct - y * st, cy + x * st + y * ct }; };
        const float amp = 0.45f + lvl * 0.9f + hit * 0.5f;
        const float flare = hit * 0.14f;

        // the long feeding tentacles, behind everything
        for (int side = -1; side <= 1; side += 2)
        {
            const Pt b = R ((float) side * 5.0f, 34.0f);
            const auto tip = tentacle (c, P, b, 1.5708f + (float) side * (0.30f + flare), 100.0f, 34, 3.0f, 1.5f, t, side > 0 ? 0.0f : 2.0f, amp * 0.9f, 1.15f, P.body, false);
            c.ell (tip.tip.x, tip.tip.y, 8.0f, 4.4f, tip.tipAng, P.body);                      // the club at the end
            c.ell (tip.tip.x, tip.tip.y, 4.6f, 2.0f, tip.tipAng, P.hi);
        }
        // eight arms
        for (int k = 0; k < 8; ++k)
        {
            const float kk = (float) k - 3.5f;
            const Pt b = R (kk * 3.0f, 36.0f);
            tentacle (c, P, b, 1.5708f + kk * (0.30f + flare), 62.0f + 8.0f * std::sin ((float) k * 1.3f), 24, 5.0f, 1.2f,
                      t, (float) k * 0.9f, amp, 1.7f, k % 2 ? P.body : P.shade, true);
        }

        // fins, mantle, head
        c.tri (R (0.0f, -50.0f), R (-27.0f, -20.0f), R (0.0f, -24.0f), P.shade);
        c.tri (R (0.0f, -50.0f), R (27.0f, -20.0f), R (0.0f, -24.0f), P.shade);
        c.ell (R (0.0f, -8.0f).x, R (0.0f, -8.0f).y, 17.0f * (1.0f + 0.08f * hit), 35.0f * (1.0f - 0.07f * hit), tilt, P.body);
        c.ell (R (0.0f, -4.0f).x, R (0.0f, -4.0f).y, 9.0f, 26.0f, tilt, P.shade);                // a darker stripe down the back
        for (int k = 0; k < 7; ++k)                                                           // spots
        {
            const Pt q = R (((k % 2) ? 6.0f : -6.0f), -30.0f + (float) k * 8.0f);
            c.disc (q.x, q.y, 1.6f, P.hi);
        }
        const Pt head = R (0.0f, 26.0f);
        c.disc (head.x, head.y, 14.0f, P.body);
        c.eye (R (-10.0f, 25.0f).x, R (-10.0f, 25.0f).y, 3.8f, P);
        c.eye (R (10.0f, 25.0f).x, R (10.0f, 25.0f).y, 3.8f, P);
    }

    // ------------------------------------------------------------------------------------------------ CTHULHU
    inline void cthulhu (Canvas& c, const Pal& P, float t, float lvl, float hit)
    {
        const float cx = (float) W * 0.5f + 16.0f * std::sin (t * 0.21f);
        const float rise = 0.5f + 0.5f * std::sin (t * 0.12f);
        const float cy = (float) H * (0.64f - 0.20f * rise) + 2.0f * std::sin (t * 1.3f) - hit * 3.0f;
        const float flap = std::sin (t * 0.9f) * 0.20f + 0.40f * hit + 0.10f * lvl;

        // wings
        for (int side = -1; side <= 1; side += 2)
        {
            const float sd = (float) side;
            auto X = [&] (float x) { return cx + sd * x; };
            const Pt root { X (24.0f), cy + 24.0f };
            const float a1 = -0.95f + flap;
            const Pt elbow { root.x + sd * std::cos (a1) * 52.0f * 1.0f, root.y + std::sin (a1) * 52.0f };
            Pt tip[4];
            const float len[4] { 82.0f, 88.0f, 78.0f, 62.0f };
            for (int j = 0; j < 4; ++j)
            {
                const float fa = -0.40f + flap * 0.9f + (float) j * 0.52f;
                tip[j] = { elbow.x + sd * std::cos (fa) * len[j], elbow.y + std::sin (fa) * len[j] };
            }
            c.tri (root, elbow, tip[0], P.body);
            for (int j = 0; j < 3; ++j)
            {
                Pt mid { (tip[j].x + tip[j + 1].x) * 0.5f, (tip[j].y + tip[j + 1].y) * 0.5f };
                mid.x += (root.x - mid.x) * 0.16f; mid.y += (root.y - mid.y) * 0.16f;     // the scalloped edge
                c.tri (root, tip[j], mid, P.body);
                c.tri (root, mid, tip[j + 1], P.body);
            }
            c.stroke (root, elbow, 2.4f, 1.8f, P.shade);
            for (int j = 0; j < 4; ++j) c.stroke (elbow, tip[j], 1.6f, 0.7f, P.shade);
            for (int j = 0; j < 4; ++j) c.disc (tip[j].x, tip[j].y, 1.6f, P.hi);
        }

        // body and head
        c.ell (cx, cy + 50.0f, 38.0f, 46.0f, 0.0f, P.body);
        c.ell (cx, cy + 62.0f, 22.0f, 30.0f, 0.0f, P.shade);
        for (int k = -2; k <= 2; ++k) c.disc (cx + (float) k * 8.0f, cy + 40.0f + std::abs ((float) k) * 3.0f, 1.4f, P.hi);
        c.ell (cx, cy, 25.0f, 22.0f, 0.0f, P.body);
        c.ell (cx, cy - 9.0f, 20.0f, 8.0f, 0.0f, P.shade);                                  // a heavy brow
        c.tri ({ cx - 14.0f, cy - 18.0f }, { cx - 10.0f, cy - 31.0f }, { cx - 6.0f, cy - 20.0f }, P.shade);   // two small horns
        c.tri ({ cx + 14.0f, cy - 18.0f }, { cx + 10.0f, cy - 31.0f }, { cx + 6.0f, cy - 20.0f }, P.shade);

        // the tentacles of its face
        const float amp = 0.40f + lvl * 0.8f + hit * 0.5f;
        for (int k = 0; k < 7; ++k)
        {
            const float kk = (float) k - 3.0f;
            tentacle (c, P, { cx + kk * 5.5f, cy + 10.0f }, 1.5708f + kk * 0.30f, 58.0f + 9.0f * (float) (k % 3), 22, 5.2f, 1.2f,
                      t, (float) k * 1.1f, amp, 1.9f, k % 2 ? mix (P.body, P.hi, 0.30f) : mix (P.shade, P.hi, 0.22f), true, kk * 0.22f);
        }

        // the eyes, slanted and glowing
        c.eye (cx - 11.0f, cy - 3.0f, 3.6f, P);
        c.eye (cx + 11.0f, cy - 3.0f, 3.6f, P);
    }

    // ------------------------------------------------------------------------------------------------ SERPENT
    struct Serpent
    {
        std::vector<Pt> trail;                       // where the head has been, newest last
        static Pt path (float t)
        {
            return { (float) W * 0.5f + (float) W * 0.40f * std::sin (t * 0.23f), (float) H * 0.5f + (float) H * 0.32f * std::sin (t * 0.37f + 0.8f) };
        }
        void prime (float t, float dt)
        {
            trail.clear();
            for (int i = 520; i >= 0; --i) trail.push_back (path (t - (float) i * dt));
        }
        void advance (float t)
        {
            trail.push_back (path (t));
            if (trail.size() > 700) trail.erase (trail.begin(), trail.begin() + 100);
        }
    };

    inline void serpent (Canvas& c, const Pal& P, Serpent& s, float t, float lvl, float hit)
    {
        constexpr int N = 66;
        constexpr float spacing = 3.6f;
        if (s.trail.size() < 2) return;

        // points along the trail at equal distances behind the head
        std::vector<Pt> pts;
        pts.push_back (s.trail.back());
        float want = spacing, acc = 0.0f;
        for (size_t i = s.trail.size() - 1; i > 0 && (int) pts.size() < N; --i)
        {
            const Pt a = s.trail[i], b = s.trail[i - 1];
            const float d = std::hypot (a.x - b.x, a.y - b.y);
            while (acc + d >= want && (int) pts.size() < N)
            {
                const float k = (want - acc) / std::max (0.0001f, d);
                pts.push_back ({ a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k });
                want += spacing;
            }
            acc += d;
        }
        while ((int) pts.size() < N) pts.push_back (pts.back());

        // sideways undulation, stronger further back
        std::vector<Pt> nrm (N), body (N);
        for (int i = 0; i < N; ++i)
        {
            const Pt a = pts[(size_t) std::max (0, i - 1)], b = pts[(size_t) std::min (N - 1, i + 1)];
            float dx = a.x - b.x, dy = a.y - b.y;
            const float l = std::max (0.001f, std::hypot (dx, dy));
            dx /= l; dy /= l;
            nrm[(size_t) i] = { -dy, dx };
            const float amp = (0.4f + 3.2f * std::min (1.0f, (float) i / 14.0f)) * (1.0f + lvl * 0.9f);
            const float off = std::sin (t * 2.6f - (float) i * 0.30f) * amp;
            body[(size_t) i] = { pts[(size_t) i].x + nrm[(size_t) i].x * off, pts[(size_t) i].y + nrm[(size_t) i].y * off };
        }
        auto rad = [&] (int i)
        {
            if (i < 6) return 7.6f + 2.6f * (float) i / 6.0f;
            const float f = (float) (i - 6) / (float) (N - 6);
            return 1.6f + 9.0f * std::pow (1.0f - f, 0.75f);
        };

        // fins and spikes first, then the body from the tail to the head
        for (int i = 8; i < N - 6; i += 3)
        {
            const float side = (i / 3) % 2 ? 1.0f : -1.0f;
            const Pt q = body[(size_t) i], n = nrm[(size_t) i];
            const float r = rad (i);
            c.tri ({ q.x + n.x * side * (r - 1.0f) - n.y * 1.8f, q.y + n.y * side * (r - 1.0f) + n.x * 1.8f },
                   { q.x + n.x * side * (r - 1.0f) + n.y * 1.8f, q.y + n.y * side * (r - 1.0f) - n.x * 1.8f },
                   { q.x + n.x * side * (r + 7.0f + 3.0f * hit), q.y + n.y * side * (r + 7.0f + 3.0f * hit) }, mix (P.body, P.accent, 0.45f));
        }
        {                                                                                    // tail flukes
            const Pt e = body[(size_t) (N - 1)], n = nrm[(size_t) (N - 1)], b2 = body[(size_t) (N - 4)];
            const float dx = e.x - b2.x, dy = e.y - b2.y, l = std::max (0.001f, std::hypot (dx, dy));
            const Pt f { e.x + dx / l * 9.0f, e.y + dy / l * 9.0f };
            c.tri (e, { f.x + n.x * 8.0f, f.y + n.y * 8.0f }, { e.x + dx / l * 2.0f, e.y + dy / l * 2.0f }, P.shade);
            c.tri (e, { f.x - n.x * 8.0f, f.y - n.y * 8.0f }, { e.x + dx / l * 2.0f, e.y + dy / l * 2.0f }, P.shade);
        }
        for (int i = N - 1; i >= 0; --i)
        {
            const float r = rad (i);
            c.disc (body[(size_t) i].x, body[(size_t) i].y, r, i % 2 ? P.body : mix (P.body, P.shade, 0.5f));
        }
        for (int i = 4; i < N - 4; i += 2)                                                    // belly marks
        {
            const float r = rad (i);
            const Pt q = body[(size_t) i], n = nrm[(size_t) i];
            c.disc (q.x + n.x * r * 0.15f, q.y + n.y * r * 0.15f, std::max (0.8f, r * 0.34f), P.hi);
        }

        // the head (bigger than the neck)
        const Pt h = body[0];
        float dx = pts[0].x - pts[4].x, dy = pts[0].y - pts[4].y;
        const float l = std::max (0.001f, std::hypot (dx, dy));
        dx /= l; dy /= l;
        const Pt n { -dy, dx };
        const float jaw = 0.20f + lvl * 0.4f + hit * 0.55f;
        const float ang = std::atan2 (dy, dx);
        c.ell (h.x + dx * 3.0f, h.y + dy * 3.0f, 14.0f, 10.0f, ang, P.body);
        c.tri ({ h.x + n.x * 7.0f + dx * 6.0f, h.y + n.y * 7.0f + dy * 6.0f }, { h.x - n.x * 7.0f + dx * 6.0f, h.y - n.y * 7.0f + dy * 6.0f },
              { h.x + dx * 27.0f, h.y + dy * 27.0f }, P.body);                                 // the snout
        {
            const float ja = ang + jaw;                                                       // the lower jaw hangs open
            const Pt tip { h.x + std::cos (ja) * 24.0f, h.y + std::sin (ja) * 24.0f };
            c.tri ({ h.x + n.x * 5.0f, h.y + n.y * 5.0f }, { h.x + n.x * 9.0f + dx * 6.0f, h.y + n.y * 9.0f + dy * 6.0f }, tip, P.shade);
            for (int k = 0; k < 4; ++k)
                c.put ((int) (h.x + dx * (13.0f + 3.2f * (float) k) + n.x * 5.0f), (int) (h.y + dy * (13.0f + 3.2f * (float) k) + n.y * 5.0f), P.hi);
        }
        for (int k = -1; k <= 1; k += 2)                                                      // frill
            for (int j = 0; j < 3; ++j)
            {
                const Pt b { h.x - dx * (4.0f + 4.5f * (float) j) + n.x * (float) k * 8.0f, h.y - dy * (4.0f + 4.5f * (float) j) + n.y * (float) k * 8.0f };
                c.tri (b, { b.x - dx * 9.0f + n.x * (float) k * 9.0f, b.y - dy * 9.0f + n.y * (float) k * 9.0f }, { b.x - dx * 4.0f, b.y - dy * 4.0f }, mix (P.body, P.accent, 0.55f));
            }
        c.eye (h.x + dx * 5.0f + n.x * 5.0f, h.y + dy * 5.0f + n.y * 5.0f, 2.2f, P);
        c.eye (h.x + dx * 5.0f - n.x * 5.0f, h.y + dy * 5.0f - n.y * 5.0f, 2.2f, P);

        // the lure: a lantern on a stalk that bobs over the snout
        const float bob = std::sin (t * 3.0f) * 4.0f;
        const Pt lureBase { h.x + dx * 6.0f, h.y + dy * 6.0f };
        const Pt lure { h.x + dx * 40.0f + n.x * bob, h.y + dy * 40.0f + n.y * bob };
        const Pt mid { (lureBase.x + lure.x) * 0.5f + n.x * 7.0f, (lureBase.y + lure.y) * 0.5f + n.y * 7.0f };
        c.stroke (lureBase, mid, 1.0f, 1.0f, P.shade);
        c.stroke (mid, lure, 1.0f, 1.0f, P.shade);
        c.disc (lure.x, lure.y, 6.0f + hit * 2.5f, P.eyeRing);
        c.disc (lure.x, lure.y, 3.8f + hit * 1.5f, P.neon);
    }

    // ------------------------------------------------------------------------------------------------ the stage
    class GiantStage
    {
    public:
        void setTheme (int i)
        {
            theme = juce::jlimit (0, Monsters::kCount - 1, i);
            pal = paletteFor (Monsters::kThemes[(size_t) theme]);
            time = 40.0f + (float) theme * 7.0f;
            serpentState.prime (time, 1.0f / 15.0f);
            image = {};
        }

        bool active() const { return theme >= Monsters::kFirstGiant; }

        // about 15 times a second (the pictures are stepped, like everything else here)
        void update (float dt, float level, float hit)
        {
            if (! active()) return;
            time += dt;
            lvl += (level - lvl) * 0.5f;
            hitEnv = std::max (hit, hitEnv * 0.8f);
            canvas.clear();
            switch (theme)
            {
                case Monsters::kFirstGiant:     kraken (canvas, pal, time, lvl, hitEnv); break;
                case Monsters::kFirstGiant + 1: cthulhu (canvas, pal, time, lvl, hitEnv); break;
                default:                        serpentState.advance (time); serpent (canvas, pal, serpentState, time, lvl, hitEnv); break;
            }
            canvas.outline (pal.edge);

            if (! image.isValid()) image = juce::Image (juce::Image::ARGB, W, H, true);
            juce::Image::BitmapData bd (image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    bd.setPixelColour (x, y, juce::Colour ((juce::uint32) canvas.p[(size_t) (y * W + x)]));
        }

        void draw (juce::Graphics& g, juce::Rectangle<int> area) const
        {
            if (! active() || ! image.isValid()) return;
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImage (image, area.getX(), area.getY(), area.getWidth(), area.getHeight(), 0, 0, W, H);
        }

    private:
        int theme = 0;
        float time = 0.0f, lvl = 0.0f, hitEnv = 0.0f;
        Pal pal {};
        Canvas canvas;
        Serpent serpentState;
        juce::Image image;
    };
}
