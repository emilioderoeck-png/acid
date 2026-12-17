#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// The giants: KRAKEN (a squid with huge arms), MEGALODON (a giant shark) and OUROBOROS
// (a sea serpent that snakes through the whole window with a glowing lure). They are drawn in pixels, in tones of the
// theme's own body colour so the controls on top stay readable, with glowing neon eyes. They swim about slowly, thrash
// with the level of the sound and flare when a note hits.
//
// The drawing is plain C++ on a small pixel canvas (245 x 185, shown at 4x), so it can be checked on its own.

namespace Giants
{
    // The creatures are designed on a 245 x 185 grid (LW x LH) and drawn on a coarser 163 x 123 canvas, shown at 6x:
    // big, chunky arcade pixels.
    constexpr int LW = 245, LH = 185;
    constexpr int W = 163, H = 123;
    constexpr float GK = (float) W / (float) LW;
    using u32 = std::uint32_t;

    struct Pt { float x, y; };

    inline u32 mix (u32 a, u32 b, float k)
    {
        auto ch = [&] (int sh) { return (u32) std::min (255.0f, std::max (0.0f, (float) ((a >> sh) & 255) * (1.0f - k) + (float) ((b >> sh) & 255) * k)); };
        return 0xff000000u | (ch (16) << 16) | (ch (8) << 8) | ch (0);
    }

    struct Pal { u32 bg, ink, accent, neon, body, shade, lit, hi, edge, eyeRing; };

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
            p.body = mix (t.bg, 0xff000000, 0.34f); p.shade = mix (t.bg, 0xff000000, 0.52f); p.edge = mix (t.bg, 0xff000000, 0.78f);
        }
        p.hi = mix (t.bg, t.accent, 0.85f);                       // the bright details: nearly the pure accent colour
        p.lit = mix (p.body, p.hi, 0.22f);                        // the lit side of a shape
        p.eyeRing = mix (t.neon, 0xff000000, 0.55f);
        return p;
    }

    // How close the creature is: 0.75 (far away) up to about 2.8 (enormous, filling the window). It mostly stays near and
    // now and then lunges at you; the sound pushes it a little closer.
    inline float depth (float t, float seed, float hit, float lvl)
    {
        const float u = 0.5f + 0.5f * std::sin (t * 0.07f + seed);
        return (0.75f + 2.05f * u * u) * (1.0f + 0.07f * hit + 0.03f * lvl);
    }

    // A small pixel canvas. Everything is drawn in "nominal" coordinates and then zoomed about an anchor point, so a
    // creature can come towards you without any of the drawing code knowing about it.
    struct Canvas
    {
        std::vector<u32> p = std::vector<u32> ((size_t) (W * H), 0u);
        float zs = 1.0f, zax = 0.0f, zay = 0.0f, fx = 1.0f;       // zoom, its anchor, and a left-right flip about the anchor
        bool ditherOn = false;
        void px (int x, int y, u32 c) { if (! ditherOn || ((x + y) & 1) == 0) p[(size_t) (y * W + x)] = c; }

        void clear() { std::fill (p.begin(), p.end(), 0u); zs = 1.0f; fx = 1.0f; }
        void setZoom (float s, Pt anchor, float flip = 1.0f) { zs = s; zax = anchor.x; zay = anchor.y; fx = flip; }
        Pt M (Pt q) const { return { (zax + (q.x - zax) * zs * fx) * GK, (zay + (q.y - zay) * zs) * GK }; }

        // ---- raw drawing (already in canvas pixels)
        void discR (float cx, float cy, float r, u32 c)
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

        void ellR (float cx, float cy, float rx, float ry, float ang, u32 c)
        {
            const float m = std::max (rx, ry) + 1.0f, ca = std::cos (ang), sa = std::sin (ang);
            const int x0 = std::max (0, (int) std::floor (cx - m)), x1 = std::min (W - 1, (int) std::ceil (cx + m));
            const int y0 = std::max (0, (int) std::floor (cy - m)), y1 = std::min (H - 1, (int) std::ceil (cy + m));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float dx = (float) x - cx, dy = (float) y - cy;
                    const float u = (dx * ca + dy * sa) / rx, v = (-dx * sa + dy * ca) / ry;
                    if (u * u + v * v <= 1.0f) px (x, y, c);
                }
        }

        void triR (Pt a, Pt b, Pt c, u32 col)
        {
            const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (W - 1, (int) std::ceil (std::max ({ a.x, b.x, c.x })));
            const int y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (H - 1, (int) std::ceil (std::max ({ a.y, b.y, c.y })));
            auto s = [] (float px, float py, Pt q, Pt r) { return (px - r.x) * (q.y - r.y) - (q.x - r.x) * (py - r.y); };
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float fx = (float) x + 0.5f, fy = (float) y + 0.5f;
                    const float d1 = s (fx, fy, a, b), d2 = s (fx, fy, b, c), d3 = s (fx, fy, c, a);
                    if (! ((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0))) px (x, y, col);
                }
        }

        void strokeR (Pt a, Pt b, float r0, float r1, u32 c)
        {
            const float len = std::hypot (b.x - a.x, b.y - a.y);
            const int n = std::max (1, (int) std::ceil (len / std::max (0.7f, std::min (r0, r1) * 0.6f)));
            for (int i = 0; i <= n; ++i)
            {
                const float t = (float) i / (float) n;
                discR (a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, r0 + (r1 - r0) * t, c);
            }
        }

        // ---- zoomed drawing (nominal coordinates)
        void disc (float cx, float cy, float r, u32 c) { const Pt m = M ({ cx, cy }); discR (m.x, m.y, std::max (0.8f, r * zs * GK), c); }
        void ell (float cx, float cy, float rx, float ry, float ang, u32 c) { const Pt m = M ({ cx, cy }); ellR (m.x, m.y, std::max (0.9f, rx * zs * GK), std::max (0.9f, ry * zs * GK), ang, c); }
        void tri (Pt a, Pt b, Pt c, u32 col) { triR (M (a), M (b), M (c), col); }
        void stroke (Pt a, Pt b, float r0, float r1, u32 c) { strokeR (M (a), M (b), std::max (0.8f, r0 * zs * GK), std::max (0.8f, r1 * zs * GK), c); }
        // shading is done with a checkerboard of pixels, like old arcade art, not with smooth blends
        void ellDither (float cx, float cy, float rx, float ry, float ang, u32 c) { const Pt m = M ({ cx, cy }); ditherOn = true; ellR (m.x, m.y, std::max (0.9f, rx * zs * GK), std::max (0.9f, ry * zs * GK), ang, c); ditherOn = false; }
        void triDither (Pt a, Pt b, Pt cc, u32 col) { ditherOn = true; triR (M (a), M (b), M (cc), col); ditherOn = false; }
        void dot (float x, float y, u32 c)
        {
            const Pt m = M ({ x, y });
            const int sz = zs > 1.9f ? 2 : 1;
            for (int j = 0; j < sz; ++j)
                for (int i = 0; i < sz; ++i)
                {
                    const int px = (int) m.x + i, py = (int) m.y + j;
                    if (px >= 0 && py >= 0 && px < W && py < H) p[(size_t) (py * W + px)] = c;
                }
        }

        // a one-pixel (or, when it is huge, two-pixel) outline round everything drawn
        void outline (u32 col, int passes)
        {
            for (int k = 0; k < passes; ++k)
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
        }

        // a round glowing eye
        void eye (float cx, float cy, float r, const Pal& P)
        {
            disc (cx, cy, r + 2.0f, P.eyeRing);
            disc (cx, cy, r, P.neon);
            disc (cx + 0.5f, cy + 0.5f, r * 0.42f, 0xff0e0d10);
        }

        // A sharp, narrow, glowing blade of an eye: two points, a swept-back spike at the outer tip, a white-hot core, a dark
        // socket and a dithered glow. `sd` is which side of the face (+1 right, -1 left); `slant` tilts the outer tip up
        // (angry); `rot` turns the whole thing.
        void bladeEye (float cx, float cy, float sd, float len, float th, float slant, float rot, float flare, const Pal& P)
        {
            const float a = rot - slant * sd, ca = std::cos (a), sa = std::sin (a);
            auto R = [&] (float x, float y) { const float lx = x * sd; return Pt { cx + lx * ca - y * sa, cy + lx * sa + y * ca }; };
            const u32 hot = mix (P.neon, 0xffffffff, 0.75f);
            ellDither (cx, cy, len * 1.02f + 2.0f + flare * 4.0f, th * 1.5f + 2.0f + flare * 3.0f, a, P.eyeRing);                // the glow, wider with the sound
            if (flare > 0.35f) ellDither (cx, cy, len * 1.02f + 6.0f + flare * 4.0f, th * 1.5f + 5.0f + flare * 3.0f, a, P.eyeRing);
            tri (R (-len - 2.5f, 0.0f), R (0.0f, -th - 2.5f), R (len + 2.5f, 0.0f), P.edge);                             // the socket
            tri (R (-len - 2.5f, 0.0f), R (0.0f, th * 0.75f + 2.5f), R (len + 2.5f, 0.0f), P.edge);
            tri (R (len - 2.0f, -th * 0.2f), R (len + 7.0f + flare * 2.0f, -th * 1.5f), R (len + 1.0f, 0.5f), P.neon);   // the swept-back spike
            tri (R (-len, 0.0f), R (0.0f, -th), R (len, 0.0f), P.neon);                                                  // the blade
            tri (R (-len, 0.0f), R (0.0f, th * 0.70f), R (len, 0.0f), P.neon);
            const float k = 0.62f + 0.22f * std::min (1.0f, flare);                                                          // the white-hot core grows
            tri (R (-len * k, 0.0f), R (0.0f, -th * (0.42f + 0.2f * std::min (1.0f, flare))), R (len * k, 0.0f), hot);                // the white-hot core
            tri (R (-len * k, 0.0f), R (0.0f, th * (0.30f + 0.15f * std::min (1.0f, flare))), R (len * k, 0.0f), hot);
        }
    };

    // an arm or tentacle: a wavy chain of discs that tapers. `lash` sends a ripple down it (a hit makes it snap).
    // detail: 0 plain, 1 suckers, 2 hooks
    struct Chain { Pt tip; float tipAng; };

    inline Chain tentacle (Canvas& c, const Pal& P, Pt base, float baseAng, float length, int segs, float r0, float r1,
                           float t, float phase, float amp, float freq, u32 col, int detail, float curl, float lash, float glow)
    {
        Pt p = base;
        float ang = baseAng;
        const float seg = length / (float) segs;
        const u32 mark = mix (col, P.hi, glow);
        for (int i = 0; i < segs; ++i)
        {
            const float f = (float) (i + 1) / (float) segs;
            ang = baseAng + amp * std::sin (t * freq - (float) i * 0.32f + phase) * std::pow (f, 0.8f) + curl * f * f
                  + lash * std::sin ((float) i * 0.45f - t * 13.0f + phase) * f;
            const Pt q { p.x + std::cos (ang) * seg, p.y + std::sin (ang) * seg };
            const float ra = r1 + (r0 - r1) * std::pow (1.0f - (float) i / (float) segs, 0.7f), rb = r1 + (r0 - r1) * std::pow (1.0f - f, 0.7f);   // thick at the root, a long taper
            c.stroke (p, q, ra, rb, col);
            const Pt n { -std::sin (ang), std::cos (ang) };
            if (detail == 1 && i % 2 == 1 && ra > 1.6f)
                c.dot (p.x + n.x * ra * 0.45f, p.y + n.y * ra * 0.45f, mark);
            if (detail == 2 && i % 4 == 2 && ra > 1.8f)                                    // a cruel hook
            {
                const float sd = (i / 4) % 2 ? 1.0f : -1.0f;
                const Pt d { std::cos (ang), std::sin (ang) };
                c.tri ({ p.x + n.x * sd * ra * 0.7f - d.x * 1.5f, p.y + n.y * sd * ra * 0.7f - d.y * 1.5f },
                       { p.x + n.x * sd * ra * 0.7f + d.x * 1.5f, p.y + n.y * sd * ra * 0.7f + d.y * 1.5f },
                       { p.x + n.x * sd * (ra + 4.5f) + d.x * 3.0f, p.y + n.y * sd * (ra + 4.5f) + d.y * 3.0f }, P.hi);
                c.dot (p.x + n.x * ra * 0.35f, p.y + n.y * ra * 0.35f, mark);
            }
            p = q;
        }
        return { p, ang };
    }

    // ------------------------------------------------------------------------------------------------ KRAKEN
    // Seen head-on: a hooded mantle with glowing markings behind a wide, hard-browed face with a hooked beak, and a great
    // crown of hooked arms reaching across the window. The sound lights its markings and makes the arms lash.
    inline void kraken (Canvas& c, const Pal& P, float t, float lvl, float hit)
    {
        const float cx = (float) LW * 0.5f + (float) LW * 0.18f * std::sin (t * 0.13f);
        const float cy = (float) LH * 0.58f + (float) LH * 0.05f * std::sin (t * 0.10f + 1.0f) + 3.0f * std::sin (t * 0.9f);
        const float s = depth (t, 0.0f, hit, lvl);
        c.setZoom (s, { (float) LW * 0.5f + (cx - (float) LW * 0.5f) * 0.9f, (float) LH * 0.5f + (cy - (float) LH * 0.5f) * 0.9f });

        const float glow = 0.55f + 0.45f * std::min (1.0f, lvl * 1.3f + hit);
        const u32 mark = mix (P.body, P.hi, glow);
        const float amp = 0.16f + 0.28f * lvl;
        const float lash = hit * 0.55f;

        // the two long feeding tentacles, behind everything, reaching for the corners
        for (int side = -1; side <= 1; side += 2)
        {
            const float sd = (float) side;
            const auto tip = tentacle (c, P, { cx + sd * 16.0f, cy + 14.0f }, 1.5708f + sd * 1.05f, 150.0f, 40, 7.0f, 2.4f,
                                       t, sd > 0 ? 0.0f : 2.0f, amp * 1.2f, 0.9f, P.body, 1, sd * -0.5f, lash, glow);
            c.ell (tip.tip.x, tip.tip.y, 12.0f, 6.5f, tip.tipAng, P.body);                    // the club, studded with hooks
            c.ell (tip.tip.x, tip.tip.y, 7.0f, 3.0f, tip.tipAng, mark);
            for (int k = -1; k <= 1; ++k)
                c.tri ({ tip.tip.x + std::cos (tip.tipAng + 1.57f) * 5.0f * (float) k - 2.0f, tip.tip.y + std::sin (tip.tipAng + 1.57f) * 5.0f * (float) k },
                       { tip.tip.x + std::cos (tip.tipAng + 1.57f) * 5.0f * (float) k + 2.0f, tip.tip.y + std::sin (tip.tipAng + 1.57f) * 5.0f * (float) k },
                       { tip.tip.x + std::cos (tip.tipAng + 1.57f) * 9.0f * (float) k, tip.tip.y + std::sin (tip.tipAng + 1.57f) * 9.0f * (float) k - 6.0f }, P.hi);
        }

        // ten arms, outermost first so the middle ones sit on top
        for (int pass = 5; pass >= 0; --pass)
            for (int side = -1; side <= 1; side += 2)
            {
                const int k = side < 0 ? 4 - pass : 5 + pass;
                if (k < 0 || k > 9 || (pass == 0 && side > 0 && false)) continue;
                const float kk = (float) k - 4.5f;
                tentacle (c, P, { cx + kk * 5.0f, cy + 16.0f }, 1.5708f + kk * 0.33f, 82.0f + 14.0f * std::sin ((float) k * 1.7f), 26, 9.0f, 1.2f,
                          t, (float) k * 0.9f, amp, 1.2f, k % 2 ? P.body : mix (P.body, P.shade, 0.5f), 2, kk * 0.18f, lash, glow);
            }

        // the arrow-shaped fins at the tip of the hooded mantle
        for (int side = -1; side <= 1; side += 2)
        {
            const float sd = (float) side;
            c.tri ({ cx, cy - 112.0f }, { cx + sd * 40.0f, cy - 62.0f }, { cx + sd * 6.0f, cy - 70.0f }, P.shade);
            c.stroke ({ cx + sd * 2.0f, cy - 108.0f }, { cx + sd * 36.0f, cy - 63.0f }, 1.1f, 0.8f, mark);
        }
        c.tri ({ cx, cy - 104.0f }, { cx - 25.0f, cy - 32.0f }, { cx + 25.0f, cy - 32.0f }, P.body);
        c.ell (cx, cy - 32.0f, 27.0f, 17.0f, 0.0f, P.body);
        c.triDither ({ cx - 1.0f, cy - 98.0f }, { cx - 23.0f, cy - 34.0f }, { cx - 10.0f, cy - 34.0f }, P.lit);
        c.triDither ({ cx + 1.0f, cy - 98.0f }, { cx + 23.0f, cy - 34.0f }, { cx + 10.0f, cy - 34.0f }, P.shade);
        c.stroke ({ cx, cy - 100.0f }, { cx, cy - 32.0f }, 0.9f, 0.9f, mark);                  // the glowing markings
        for (int k = 0; k < 6; ++k)
        {
            const float y = cy - 40.0f - (float) k * 9.0f, w = 17.0f - (float) k * 2.5f;
            c.stroke ({ cx, y - 7.0f }, { cx - w, y }, 1.0f, 0.8f, mark);
            c.stroke ({ cx, y - 7.0f }, { cx + w, y }, 1.0f, 0.8f, mark);
        }

        // the head: a heavy dome, a hooked beak ringed with teeth
        c.ell (cx, cy, 35.0f, 26.0f, 0.0f, P.shade);
        c.ell (cx - 1.0f, cy - 2.0f, 33.0f, 24.0f, 0.0f, P.body);
        c.ellDither (cx - 11.0f, cy - 11.0f, 17.0f, 8.0f, -0.35f, P.lit);
        c.ellDither (cx + 9.0f, cy + 9.0f, 26.0f, 14.0f, 0.1f, P.shade);
        c.tri ({ cx - 10.0f, cy + 9.0f }, { cx + 10.0f, cy + 9.0f }, { cx + 1.0f, cy + 36.0f }, P.edge);
        c.tri ({ cx - 10.0f, cy + 9.0f }, { cx, cy + 9.0f }, { cx, cy + 32.0f }, mix (P.edge, P.hi, 0.25f));
        for (int k = -3; k <= 3; ++k)
            c.tri ({ cx + (float) k * 3.2f - 1.4f, cy + 11.0f }, { cx + (float) k * 3.2f + 1.4f, cy + 11.0f }, { cx + (float) k * 3.2f, cy + 17.0f - (float) std::abs (k) * 0.6f }, P.hi);

        // the eyes, with heavy angry brows: two blades, and two small ones lower down, like a spider's
        const float lower = hit * 1.5f;
        for (int side = -1; side <= 1; side += 2)
        {
            const float sd = (float) side;
            c.stroke ({ cx + sd * 3.0f, cy - 3.0f + lower }, { cx + sd * 31.0f, cy - 17.0f + lower }, 3.6f, 3.0f, P.edge);
            c.stroke ({ cx + sd * 3.0f, cy - 5.0f + lower }, { cx + sd * 30.0f, cy - 19.0f + lower }, 1.3f, 1.0f, mark);
            c.bladeEye (cx + sd * 17.0f, cy + 5.0f + lower, sd, 12.5f, 5.0f - hit * 0.8f, 0.46f, 0.0f, std::max (hit * 1.5f, lvl * 1.1f), P);
            c.bladeEye (cx + sd * 32.0f, cy + 15.0f, sd, 6.0f, 2.3f, 0.5f, 0.0f, std::max (hit, lvl * 0.9f), P);
        }
    }

    // ------------------------------------------------------------------------------------------------ MEGALODON
    // A colossal prehistoric shark in profile, patrolling the window and turning at each end. Dark purple, with a pale
    // belly, rows of huge triangular teeth, glowing green gills and dorsal markings, and a narrow green blade of an eye.
    // Its body does not follow the music (the background does); it just swims.
    inline void megalodon (Canvas& c, const Pal& P, float t, float lvl, float hit)
    {
        // It swims right across the window and out of sight, turns round where nobody can see, and swims back
        // the other way (at a different height, and at a different distance from you each time).
        const float period = 20.0f;
        const float pass = std::floor (t / period), u = t / period - pass;
        const float dir = std::fmod (pass, 2.0f) < 1.0f ? 1.0f : -1.0f;                  // +1 swims left to right, -1 right to left
        const float hsh = std::fabs (std::sin (pass * 12.9898f + 3.7f));
        const float s = depth (t, 2.2f, hit, lvl) * 1.3f;                                 // (a megalodon is big)
        const float R = (float) LW / (2.0f * s) + 135.0f;                                 // far enough that it is fully off-screen at either end
        const float cx = (float) LW * 0.5f + (2.0f * u - 1.0f) * R;                       // (drawn facing right; the flip makes it face and travel left)
        const float cy = (float) LH * (0.36f + 0.22f * hsh) + (float) LH * 0.06f * std::sin (t * 0.31f);
        c.setZoom (s, { (float) LW * 0.5f, (float) LH * 0.5f }, dir);

        const u32 belly = 0xffcdb8ff, tooth = 0xfff4eeff, mouth = 0xff160a2c;
        const u32 glow = P.hi;
        const u32 skin = 0xff6a3cc4, back = 0xff4a258f, fin = 0xff3c1d7a;
        const float jaw = 0.24f + 0.08f * std::sin (t * 0.7f);                           // the jaw hangs a little open, breathing

        // the spine, head to tail, swaying
        constexpr int N = 36;
        Pt sp[N + 1]; float hh[N + 1];
        for (int i = 0; i <= N; ++i)
        {
            const float u = (float) i / (float) N;
            const float sway = std::sin (t * 1.5f - u * 3.4f) * 11.0f * std::pow (u, 1.4f);
            sp[i] = { cx + 62.0f - (float) i * 4.1f, cy + sway };
            hh[i] = u < 0.30f ? 9.0f + 23.0f * std::sin (u / 0.30f * 1.5708f) : 5.0f + 27.0f * std::pow (1.0f - (u - 0.30f) / 0.70f, 1.35f);
        }

        // fins behind the body: the tail, a huge dorsal, the pectoral
        {
            const Pt T = sp[N], T2 = sp[N - 3];
            float dx = T.x - T2.x, dy = T.y - T2.y;
            const float l = std::max (0.001f, std::hypot (dx, dy)); dx /= l; dy /= l;
            const Pt n { -dy, dx };
            c.tri ({ T.x - dx * 2.0f, T.y - dy * 2.0f }, { T.x + dx * 26.0f - n.x * 50.0f, T.y + dy * 26.0f - n.y * 50.0f }, { T.x + dx * 4.0f - n.x * 6.0f, T.y + dy * 4.0f - n.y * 6.0f }, fin);
            c.tri ({ T.x - dx * 2.0f, T.y - dy * 2.0f }, { T.x + dx * 18.0f + n.x * 34.0f, T.y + dy * 18.0f + n.y * 34.0f }, { T.x + dx * 4.0f + n.x * 6.0f, T.y + dy * 4.0f + n.y * 6.0f }, fin);
            c.stroke ({ T.x, T.y }, { T.x + dx * 24.0f - n.x * 47.0f, T.y + dy * 24.0f - n.y * 47.0f }, 1.0f, 0.7f, glow);
        }
        {
            const Pt a = sp[10], b = sp[15];
            c.tri ({ a.x + 2.0f, a.y - hh[10] + 2.0f }, { b.x - 4.0f, b.y - hh[15] + 2.0f }, { b.x + 8.0f, a.y - hh[10] - 52.0f }, fin);
            c.tri ({ a.x + 2.0f, a.y - hh[10] + 2.0f }, { a.x + 16.0f, a.y - hh[10] - 50.0f }, { a.x + 7.0f, a.y - hh[10] - 6.0f }, fin);
            c.stroke ({ a.x + 14.0f, a.y - hh[10] - 46.0f }, { a.x + 3.0f, a.y - hh[10] + 2.0f }, 1.0f, 0.8f, glow);
        }
        {
            const Pt a = sp[9];
            c.tri ({ a.x + 4.0f, a.y + hh[9] * 0.5f }, { a.x - 12.0f, a.y + hh[9] * 0.8f }, { a.x - 38.0f, a.y + hh[9] + 36.0f }, fin);
            c.tri ({ a.x + 4.0f, a.y + hh[9] * 0.5f }, { a.x + 12.0f, a.y + hh[9] + 20.0f }, { a.x - 38.0f, a.y + hh[9] + 36.0f }, skin);
            c.stroke ({ a.x + 8.0f, a.y + hh[9] + 18.0f }, { a.x - 36.0f, a.y + hh[9] + 35.0f }, 1.0f, 0.7f, glow);
        }

        // the body, belly and shading
        for (int i = 0; i < N; ++i) c.stroke (sp[i], sp[i + 1], hh[i], hh[i + 1], skin);
        for (int i = 1; i < N; ++i)
        {
            c.ellDither (sp[i].x, sp[i].y - hh[i] * 0.45f, 3.6f, hh[i] * 0.55f, 0.0f, back);                // the darker back
            c.disc (sp[i].x, sp[i].y + hh[i] * 0.62f, hh[i] * 0.38f, belly);                                // the pale belly
            c.ellDither (sp[i].x, sp[i].y + hh[i] * 0.30f, 3.6f, hh[i] * 0.30f, 0.0f, belly);
        }
        for (int i = 2; i < N - 3; i += 2) c.dot (sp[i].x, sp[i].y - hh[i] * 0.78f, glow);        // the dotted green line down its back
        for (int k = 0; k < 4; ++k)                                                              // old scars across the flank
            c.stroke ({ sp[12 + k * 2].x + 4.0f, sp[12 + k * 2].y - 10.0f }, { sp[12 + k * 2].x - 4.0f, sp[12 + k * 2].y + 8.0f }, 0.9f, 0.7f, back);
        for (int k = 0; k < 5; ++k)                                                              // five glowing gill slits
            c.stroke ({ sp[5].x - (float) k * 4.2f, sp[5].y - 12.0f }, { sp[5].x - (float) k * 4.2f - 3.0f, sp[5].y + 6.0f }, 1.1f, 0.9f, glow);

        // the head: a cone of a snout, a dark mouth, two rows of huge teeth
        const Pt h = sp[0];
        c.tri ({ h.x + 20.0f, h.y + 4.0f }, { h.x - 6.0f, h.y - 11.0f }, { h.x - 6.0f, h.y + 11.0f }, skin);
        const Pt hinge { h.x - 24.0f, h.y + 11.0f }, upTip { h.x + 18.0f, h.y + 8.0f };
        const Pt lowTip { hinge.x + std::cos (jaw) * 46.0f, hinge.y + std::sin (jaw) * 46.0f };
        c.tri (hinge, upTip, lowTip, mouth);
        c.stroke (hinge, lowTip, 6.0f, 3.2f, skin);                                           // the lower jaw
        c.stroke ({ hinge.x + 2.0f, hinge.y + 3.0f }, { lowTip.x, lowTip.y + 2.0f }, 2.0f, 1.2f, belly);
        for (int k = 0; k < 9; ++k)                                                              // upper teeth
        {
            const float f = (float) k / 9.0f;
            const Pt q { hinge.x + (upTip.x - hinge.x) * f, hinge.y + (upTip.y - hinge.y) * f };
            c.tri ({ q.x - 2.6f, q.y }, { q.x + 2.6f, q.y }, { q.x + 0.8f, q.y + 7.5f - 2.0f * f }, tooth);
        }
        for (int k = 0; k < 8; ++k)                                                              // lower teeth
        {
            const float f = (float) (k + 1) / 9.0f;
            const Pt q { hinge.x + (lowTip.x - hinge.x) * f, hinge.y + (lowTip.y - hinge.y) * f };
            c.tri ({ q.x - 2.4f, q.y }, { q.x + 2.4f, q.y }, { q.x + 0.5f, q.y - 7.0f + 2.0f * f }, tooth);
        }
        c.bladeEye (h.x - 4.0f, h.y - 5.0f, 1.0f, 8.5f, 3.0f, -0.40f, 0.0f, std::max (hit, lvl * 0.9f), P);
        c.stroke ({ h.x - 14.0f, h.y - 12.0f }, { h.x + 8.0f, h.y - 6.0f }, 2.4f, 1.6f, P.edge);  // a brow
    }

    // ------------------------------------------------------------------------------------------------ OUROBOROS
    // A metallic, robotic serpent: a long chain of steel armour plates with glowing red joints, an angular head with a
    // visor, metal fangs and an antenna lure. It steers in wide, smooth arcs at a steady speed, so it never doubles back
    // on itself, and it is free to swim right out of the window and come back round.
    struct Serpent
    {
        std::vector<Pt> trail;                       // where the head has been, newest last (one point per step)
        Pt pos { (float) LW * 0.5f, (float) LH * 0.5f };
        float heading = 0.4f, tt = 0.0f;

        void prime (float t, float dt)
        {
            trail.clear();
            pos = { (float) LW * 0.5f + 80.0f, (float) LH * 0.5f };
            heading = 1.57f; tt = t;
            for (int i = 0; i < 700; ++i) advance (dt, 1.6f);
        }

        // s is how close the creature is (the zoom). It follows a big lazy orbit round the window, a little outside the
        // edges now and then, so the long body never has to cross itself; the orbit breathes in and out and drifts.
        void advance (float dt, float s)
        {
            tt += dt;
            const float speed = 34.0f / std::pow (std::max (1.0f, s), 0.6f);
            const float cx = (float) LW * 0.5f + 12.0f * std::sin (tt * 0.11f), cy = (float) LH * 0.5f + 9.0f * std::sin (tt * 0.07f + 1.0f);
            const float rx = std::max (60.0f, (float) LW * 0.5f / s * (0.98f + 0.20f * std::sin (tt * 0.17f)));
            const float ry = std::max (46.0f, (float) LH * 0.5f / s * (0.98f + 0.20f * std::sin (tt * 0.13f + 2.0f)));
            const float around = std::atan2 ((pos.y - cy) / ry, (pos.x - cx) / rx);
            const float lead = 0.6f;                                                                      // aim a little further round the orbit
            const Pt target { cx + rx * std::cos (around + lead), cy + ry * std::sin (around + lead) };
            const float want = std::atan2 (target.y - pos.y, target.x - pos.x);
            const float diff = std::atan2 (std::sin (want - heading), std::cos (want - heading));
            heading += std::max (-0.55f, std::min (0.55f, diff * 2.0f)) * dt;                             // never a sharp turn
            pos.x += std::cos (heading) * speed * dt; pos.y += std::sin (heading) * speed * dt;
            trail.push_back (pos);
            if (trail.size() > 900) trail.erase (trail.begin(), trail.begin() + 150);
        }
    };

    // OUROBOROS is always big: it breathes between a close and a very close view (never far away)
    inline float serpentDepth (float t, float hit, float lvl)
    {
        const float u = 0.5f + 0.5f * std::sin (t * 0.07f + 4.1f);
        return (1.35f + 0.5f * u * u) * (1.0f + 0.03f * hit + 0.01f * lvl);
    }

    inline void serpent (Canvas& c, const Pal& P, Serpent& s, float t, float lvl, float hit)
    {
        constexpr int N = 90;                                                                               // (three times as long as it was)
        constexpr float spacing = 3.6f;
        if (s.trail.size() < 2) return;
        c.setZoom (serpentDepth (t, hit, lvl), { (float) LW * 0.5f, (float) LH * 0.5f });                   // it comes and goes in depth too

        const u32 steel = 0xffa9b4b8, steelLite = 0xfff2f8f8, steelDark = 0xff5b676c, steelDeep = 0xff263034;
        const u32 glowC = P.neon, glowDim = mix (steelDeep, P.neon, 0.45f);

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

        // a gentle sideways undulation, stronger further back
        std::vector<Pt> nrm (N), body (N), tan (N);
        for (int i = 0; i < N; ++i)
        {
            const Pt a = pts[(size_t) std::max (0, i - 1)], b = pts[(size_t) std::min (N - 1, i + 1)];
            float dx = a.x - b.x, dy = a.y - b.y;
            const float l = std::max (0.001f, std::hypot (dx, dy));
            dx /= l; dy /= l;
            tan[(size_t) i] = { dx, dy };
            nrm[(size_t) i] = { -dy, dx };
            const float grow = std::min (1.0f, (float) i / 40.0f);
            const float amp = (0.4f + 3.2f * grow * grow) * (1.0f + lvl * 0.35f);                          // swims: the wave grows towards the tail
            const float off = std::sin (t * 1.7f - (float) i * 0.14f) * amp + std::sin (t * 0.8f - (float) i * 0.05f) * 1.6f * grow;
            body[(size_t) i] = { pts[(size_t) i].x + nrm[(size_t) i].x * off, pts[(size_t) i].y + nrm[(size_t) i].y * off };
        }
        auto rad = [&] (int i)
        {
            if (i < 6) return 7.4f + 2.4f * (float) i / 6.0f;
            const float f = (float) (i - 6) / (float) (N - 6);
            return 1.8f + 8.6f * std::pow (1.0f - f, 0.7f);
        };

        // blade fins along the back, then the tail blade
        for (int i = 8; i < N - 6; i += 3)
        {
            const float side = (i / 3) % 2 ? 1.0f : -1.0f;
            const Pt q = body[(size_t) i], n = nrm[(size_t) i], d = tan[(size_t) i];
            const float r = rad (i);
            const Pt base { q.x + n.x * side * (r - 1.0f), q.y + n.y * side * (r - 1.0f) };
            const float flap = 1.0f + 0.35f * std::sin (t * 3.2f - (float) i * 0.3f);
            const Pt tip { base.x + n.x * side * (6.0f * flap + 1.5f * hit) - d.x * 4.0f, base.y + n.y * side * (6.0f * flap + 1.5f * hit) - d.y * 4.0f };
            c.tri ({ base.x - d.x * 2.4f, base.y - d.y * 2.4f }, { base.x + d.x * 2.4f, base.y + d.y * 2.4f }, tip, steelDark);
            c.dot (tip.x, tip.y, glowC);
        }
        {
            const Pt e = body[(size_t) (N - 1)], n = nrm[(size_t) (N - 1)], d = tan[(size_t) (N - 1)];
            const Pt f { e.x - d.x * 12.0f, e.y - d.y * 12.0f };                                      // (the tail points away from the head)
            c.tri ({ e.x + n.x * 3.0f, e.y + n.y * 3.0f }, { e.x - n.x * 3.0f, e.y - n.y * 3.0f }, f, steel);
            c.tri ({ e.x + n.x * 2.0f, e.y + n.y * 2.0f }, { e.x - n.x * 5.0f - d.x * 5.0f, e.y - n.y * 5.0f - d.y * 5.0f }, { e.x + d.x * 3.0f, e.y + d.y * 3.0f }, steelDark);
            c.dot (f.x + d.x * 3.0f, f.y + d.y * 3.0f, glowC);
        }

        // the body: armour plates from the tail to the head, a dark glowing joint every third one
        const float pulse = 0.35f + 0.65f * std::min (1.0f, lvl * 1.4f + hit);
        for (int i = N - 1; i >= 0; --i)
        {
            const float r = rad (i);
            const Pt q = body[(size_t) i], n = nrm[(size_t) i];
            const float ang = std::atan2 (tan[(size_t) i].y, tan[(size_t) i].x);
            const bool joint = (i % 3) == 0;
            c.ell (q.x, q.y, joint ? 2.0f : 2.9f, r, ang, joint ? steelDeep : steel);
            if (joint)
            {
                const float run = std::pow (std::max (0.0f, std::sin ((float) i * 0.30f - t * 4.2f)), 6.0f);   // a pulse of light runs down the body
                c.disc (q.x, q.y, std::max (0.9f, r * (0.22f + 0.10f * run)), mix (glowDim, glowC, std::min (1.0f, pulse * 0.7f + run)));              // a glowing joint
            }
            else
            {
                c.ellDither (q.x + n.x * r * 0.42f, q.y + n.y * r * 0.42f, 2.6f, r * 0.55f, ang, steelDark);   // shaded underside
                c.ell (q.x - n.x * r * 0.46f, q.y - n.y * r * 0.46f, 2.2f, std::max (0.9f, r * 0.20f), ang, steelLite);   // a bright edge of light
                c.dot (q.x - n.x * r * 0.86f, q.y - n.y * r * 0.86f, steelDeep);                          // a rivet
            }
        }

        // the head: an angular steel wedge
        const Pt h = body[0];
        float dx = pts[0].x - pts[4].x, dy = pts[0].y - pts[4].y;
        const float l = std::max (0.001f, std::hypot (dx, dy));
        dx /= l; dy /= l;
        const Pt n { -dy, dx };
        const float chomp = std::pow (std::max (0.0f, std::sin (t * 0.9f)), 8.0f);                       // now and then it snaps at the air
        const float jaw = 0.14f + 0.30f * chomp + lvl * 0.25f + hit * 0.30f;
        const float ang = std::atan2 (dy, dx);
        auto at = [&] (float along, float across) { return Pt { h.x + dx * along + n.x * across, h.y + dy * along + n.y * across }; };

        c.tri (at (-6.0f, 9.5f), at (-12.0f, 16.0f), at (2.0f, 9.0f), steelDark);                          // thruster blades behind the head
        c.tri (at (-6.0f, -9.5f), at (-12.0f, -16.0f), at (2.0f, -9.0f), steelDark);
        c.dot (at (-11.0f, 15.0f).x, at (-11.0f, 15.0f).y, glowC); c.dot (at (-11.0f, -15.0f).x, at (-11.0f, -15.0f).y, glowC);
        c.ell (h.x + dx * 1.0f, h.y + dy * 1.0f, 11.5f, 9.0f, ang, steel);                                 // the skull
        c.ellDither (h.x + n.x * 3.5f, h.y + n.y * 3.5f, 9.0f, 5.5f, ang, steelDark);
        c.ell (at (0.0f, -5.0f).x, at (0.0f, -5.0f).y, 6.0f, 1.6f, ang, steelLite);
        c.stroke (at (-4.0f, 0.0f), at (3.0f, 0.0f), 0.8f, 0.8f, steelDeep);                               // panel lines
        c.tri (at (4.0f, 8.0f), at (4.0f, -8.0f), at (30.0f, 0.0f), steel);                                // the snout
        c.tri (at (4.0f, -8.0f), at (30.0f, 0.0f), at (4.0f, 0.0f), steelDark);                            // its shaded half
        c.stroke (at (6.0f, 0.0f), at (27.0f, 0.0f), 0.8f, 0.6f, steelLite);                               // a ridge down the middle
        {
            const float ja = ang + jaw;                                                                    // the lower jaw hangs open on a hinge
            const Pt hinge = at (2.0f, 6.0f);
            const Pt tip { hinge.x + std::cos (ja) * 26.0f, hinge.y + std::sin (ja) * 26.0f };
            c.tri (hinge, at (8.0f, 9.0f), tip, steelDeep);
            c.stroke (hinge, tip, 2.4f, 1.0f, steelDark);
            for (int k = 0; k < 4; ++k)                                                                    // metal fangs
            {
                const Pt q { hinge.x + (tip.x - hinge.x) * (0.30f + 0.17f * (float) k), hinge.y + (tip.y - hinge.y) * (0.30f + 0.17f * (float) k) };
                c.tri ({ q.x - dx * 1.6f, q.y - dy * 1.6f }, { q.x + dx * 1.6f, q.y + dy * 1.6f }, { q.x - n.x * 4.5f, q.y - n.y * 4.5f }, steelLite);
            }
            for (int k = 0; k < 3; ++k)                                                                    // and upper ones
            {
                const Pt q = at (12.0f + 5.5f * (float) k, 5.0f - 1.2f * (float) k);
                c.tri ({ q.x - dx * 1.7f, q.y - dy * 1.7f }, { q.x + dx * 1.7f, q.y + dy * 1.7f }, { q.x + n.x * 5.5f, q.y + n.y * 5.5f }, steelLite);
            }
        }
        c.stroke (at (12.0f, 0.0f), at (24.0f, 0.0f), 1.0f, 0.8f, glowDim);                                // the visor slit
        c.stroke (at (3.0f, 8.0f), at (13.0f, 3.2f), 1.5f, 1.0f, steelDeep);                               // heavy brow plates
        c.stroke (at (3.0f, -8.0f), at (13.0f, -3.2f), 1.5f, 1.0f, steelDeep);
        c.bladeEye (at (9.0f, 4.6f).x, at (9.0f, 4.6f).y, 1.0f, 4.4f, 1.6f, 0.55f, ang + 3.1416f, std::max (hit, lvl * 0.9f), P);
        c.bladeEye (at (9.0f, -4.6f).x, at (9.0f, -4.6f).y, 1.0f, 4.4f, 1.6f, -0.55f, ang + 3.1416f, std::max (hit, lvl * 0.9f), P);

        // the antenna: a lamp on a jointed mast that bobs over the snout
        const float bob = std::sin (t * 2.0f) * 4.0f;
        const Pt lureBase = at (6.0f, 0.0f), lure = at (40.0f, bob), mid = at (21.0f, 7.0f);
        c.stroke (lureBase, mid, 1.0f, 1.0f, steelDark);
        c.stroke (mid, lure, 1.0f, 1.0f, steelDark);
        c.disc (mid.x, mid.y, 1.6f, steelLite);
        c.disc (lure.x, lure.y, 6.0f + hit * 1.2f, steelDeep);
        c.disc (lure.x, lure.y, 3.8f + hit * 0.8f + 0.6f * std::sin (t * 5.0f), glowC);
    }

    // ------------------------------------------------------------------------------------------------ the backdrop
    // The background reacts to the music: every note sends a ripple and a beam of light across the window. The pitch decides
    // where (low notes from the bottom left, high notes from the top right), how big and how fast (low = wide and slow,
    // high = small and quick) and the colour (accent for low, neon for high). How hard the note was played decides how
    // bright and thick it is. The level keeps a glow rising from the floor. It is all dithered, never smooth.
    struct Backdrop
    {
        struct Ripple { float x, y, r, speed, life, age, thick, bright, rot, spin, n[6]; u32 col; };
        struct Beam   { float x, w, life, age, bright; u32 col; };
        std::vector<Ripple> ripples;
        std::vector<Beam> beams;
        std::vector<u32> px = std::vector<u32> ((size_t) (W * H), 0u);
        float wash = 0.0f;
        u32 washCol = 0;
        int shape = 0;                  // each giant has its own kind of blast: 0 rings (circles), 1 spirals, 2 triangles
        unsigned count = 0;

        void clear() { ripples.clear(); beams.clear(); std::fill (px.begin(), px.end(), 0u); wash = 0.0f; }

        void note (const Monsters::Theme& th, int note, float vel)
        {
            // where: the note name picks the column (C at the left edge, B at the right), the octave picks the row (low at
            // the bottom, high at the top), so neighbouring notes land well apart and a run of notes sweeps over the window.
            const float p = std::min (1.0f, std::max (0.0f, ((float) note - 24.0f) / 72.0f));
            const float pc = (float) (((note % 12) + 12) % 12) / 11.0f;
            const float px = (float) LW * (0.04f + 0.92f * pc), py = (float) LH * (0.95f - 0.88f * p);
            const u32 col = mix (th.accent, th.neon, p);
            vel = std::min (1.0f, std::max (0.0f, vel));
            Ripple r;
            r.x = px; r.y = py; r.r = 3.0f;
            r.speed = 45.0f + 330.0f * vel * vel;                                        // velocity: how fast the blast goes
            r.life = 0.55f + (1.0f - p) * 0.5f + 0.5f * (1.0f - vel); r.age = 0.0f;
            r.thick = 2.0f + vel * 3.0f + (1.0f - p) * 3.0f; r.bright = 0.5f + 0.5f * vel; r.col = col;
            const float h = std::fabs (std::sin ((float) (++count) * 12.9898f + (float) note * 4.1f)) * 43758.5453f;
            r.rot = (h - std::floor (h)) * 6.2832f;
            r.spin = ((count & 1u) ? 1.0f : -1.0f) * (1.5f + 4.0f * vel);
            ripples.push_back (r);
            washCol = col;
            if (ripples.size() > 14) ripples.erase (ripples.begin());
            if (shape != 0) return;                                                      // (only the rings come with beams of light)
            Beam b;
            b.x = px; b.w = 6.0f + (1.0f - p) * 20.0f; b.life = 0.35f + 0.5f * (1.0f - vel) + (1.0f - p) * 0.3f; b.age = 0.0f; b.bright = 0.45f + 0.55f * vel; b.col = col;
            beams.push_back (b);
            if (beams.size() > 10) beams.erase (beams.begin());
        }

        void render (const Monsters::Theme& th, float dt, float level)
        {
            for (auto& r : ripples) { r.age += dt; r.r += r.speed * dt; }
            for (auto& b : beams) b.age += dt;
            ripples.erase (std::remove_if (ripples.begin(), ripples.end(), [] (const Ripple& r) { return r.age > r.life; }), ripples.end());
            beams.erase (std::remove_if (beams.begin(), beams.end(), [] (const Beam& b) { return b.age > b.life; }), beams.end());
            wash += (level - wash) * 0.4f;
            for (auto& r : ripples)                                                       // a triangle's three edge normals
                for (int i = 0; i < 3; ++i)
                {
                    const float a = r.rot + r.spin * r.age * 0.25f + (float) i * 2.0944f;
                    r.n[i * 2] = std::cos (a); r.n[i * 2 + 1] = std::sin (a);
                }

            std::fill (px.begin(), px.end(), 0u);
            static const int bayer[4][4] { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
            auto put = [&] (int x, int y, float strength, u32 col)            // strength 0..1 becomes a dither pattern
            {
                if (strength * 16.0f > (float) bayer[y & 3][x & 3] + 0.5f) px[(size_t) (y * W + x)] = col;
            };
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    const float fx = (float) x / GK, fy = (float) y / GK;
                    float best = 0.0f; u32 bestCol = 0;
                    for (const auto& r : ripples)                              // the blasts
                    {
                        const float dx = fx - r.x, dy = fy - r.y;
                        float k = 0.0f;
                        if (shape == 0)                                        // a ring
                        {
                            k = 1.0f - std::fabs (std::hypot (dx, dy) - r.r) / (r.thick * 0.5f);
                        }
                        else if (shape == 1)                                   // a spiral galaxy that spins as it grows
                        {
                            const float d = std::hypot (dx, dy);
                            if (d < r.r + 5.0f)
                            {
                                const float phi = d * 0.34f - 1.0f * std::atan2 (dy, dx) - r.rot - r.spin * r.age;
                                const float arm = (std::cos (phi) - (0.86f - 0.05f * r.thick)) / (0.14f + 0.05f * r.thick);
                                const float front = d <= r.r ? 1.0f : std::max (0.0f, 1.0f - (d - r.r) / 5.0f);
                                k = arm * front * std::min (1.0f, d / 10.0f);
                            }
                        }
                        else                                                   // a triangle, turning as it grows
                        {
                            const float m = std::max ({ dx * r.n[0] + dy * r.n[1], dx * r.n[2] + dy * r.n[3], dx * r.n[4] + dy * r.n[5] });
                            k = 1.0f - std::fabs (m - r.r * 0.6f) / (r.thick * 0.5f);
                        }
                        if (k > 0.0f)
                        {
                            const float v = k * (1.0f - r.age / r.life) * r.bright * 1.6f;
                            if (v > best) { best = v; bestCol = mix (th.bg, r.col, 0.55f); }
                        }
                    }
                    for (const auto& b : beams)                                // beams from the top
                    {
                        const float k = 1.0f - std::fabs (fx - b.x) / (b.w * 0.5f);
                        if (k > 0.0f)
                        {
                            const float v = k * (1.0f - b.age / b.life) * b.bright * (1.0f - 0.75f * fy / (float) LH) * 0.8f;
                            if (v > best) { best = v; bestCol = mix (th.bg, b.col, 0.40f); }
                        }
                    }
                    if (wash > 0.04f)                                          // the glow rising from the floor
                    {
                        const float v = wash * 0.9f * std::max (0.0f, 1.0f - (1.0f - fy / (float) LH) / (0.20f + 0.45f * wash));
                        if (v > best) { best = v; bestCol = mix (th.bg, washCol ? washCol : th.accent, 0.35f); }
                    }
                    if (best > 0.0f) put (x, y, std::min (1.0f, best), bestCol);
                }
        }
    };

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
            backdrop = Backdrop();
            backdrop.shape = theme == Monsters::kFirstGiant ? 1 : theme == Monsters::kFirstGiant + 1 ? 2 : 0;
            lastTriggers = 0xffffffffu;
            image = {};
        }

        bool active() const { return theme >= Monsters::kFirstGiant; }

        // the note background can be switched off to save processor time
        void setBackground (bool on) { if (! on && backdropOn) backdrop.clear(); backdropOn = on; }

        // about 15 times a second (the pictures are stepped, like everything else here).
        // triggers counts the notes that have sounded; note and vel describe the last one.
        void update (float dt, float level, float hit, unsigned triggers, int note, float vel)
        {
            if (! active()) return;
            time += dt;
            lvl += (level - lvl) * 0.5f;
            hitEnv = std::max (hit, hitEnv * 0.8f);

            const auto& th = Monsters::kThemes[(size_t) theme];
            if (lastTriggers == 0xffffffffu) lastTriggers = triggers;
            if (! backdropOn) lastTriggers = triggers;
            if (backdropOn && triggers != lastTriggers)
            {
                const unsigned fresh = std::min (3u, triggers - lastTriggers);
                lastTriggers = triggers;
                for (unsigned k = 0; k < fresh; ++k) backdrop.note (th, note, vel);
                sinceNote = 0.0f;
            }
            sinceNote += dt;
            if (backdropOn && hit > 0.7f && sinceNote > 0.25f) { backdrop.note (th, note, 0.5f + 0.5f * hit); sinceNote = 0.0f; }     // a drum hit with no note
            if (backdropOn) backdrop.render (th, dt, level);

            canvas.clear();
            switch (theme)
            {
                case Monsters::kFirstGiant:     kraken (canvas, pal, time, 0.0f, 0.0f); break;           // the creatures just swim: the background does the dancing
                case Monsters::kFirstGiant + 1: megalodon (canvas, pal, time, 0.0f, 0.0f); break;
                default:                        serpentState.advance (dt, serpentDepth (time, hitEnv, lvl)); serpent (canvas, pal, serpentState, time, lvl, hitEnv); break;
            }
            canvas.outline (pal.edge, canvas.zs > 2.3f ? 2 : 1);

            if (! image.isValid()) image = juce::Image (juce::Image::ARGB, W, H, true);
            juce::Image::BitmapData bd (image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    u32 v = canvas.p[(size_t) (y * W + x)];
                    if (v == 0) v = backdrop.px[(size_t) (y * W + x)];
                    auto col = juce::Colour ((juce::uint32) v);
                    if ((y & 1) && col.getAlpha() > 0) col = col.interpolatedWith (juce::Colours::black, 0.10f);      // faint scanlines
                    bd.setPixelColour (x, y, col);
                }
        }

        void draw (juce::Graphics& g, juce::Rectangle<int> area) const
        {
            if (! active() || ! image.isValid()) return;
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImage (image, area.getX(), area.getY(), area.getWidth(), area.getHeight(), 0, 0, W, H);
        }

    private:
        int theme = 0;
        unsigned lastTriggers = 0xffffffffu;
        bool backdropOn = true;
        float time = 0.0f, lvl = 0.0f, hitEnv = 0.0f, sinceNote = 9.0f;
        Pal pal {};
        Canvas canvas;
        Backdrop backdrop;
        Serpent serpentState;
        juce::Image image;
    };
}
