#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"
#include "TELookAndFeel.h"

// ACIDsquared's monsters: six little pixel creatures on a 28 x 28 grid, a small pixel font for the logo and the
// names, the stage that shows the chosen monster dancing to the sound, and the picker that opens from THEME.
namespace Monsters
{
    constexpr int N = 28;
    constexpr juce::uint32 kPaper = 0xfff1ece0, kInk = 0xff0e0d10;

    // ------------------------------------------------------------------------------------------ a pixel grid
    struct Sprite
    {
        juce::uint32 c[N][N] {};                    // 0 = empty, otherwise ARGB

        void px (int x, int y, juce::uint32 col)
        {
            if (x >= 0 && x < N && y >= 0 && y < N) c[y][x] = col;
        }

        void rect (int x0, int y0, int x1, int y1, juce::uint32 col)
        {
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                    px (x, y, col);
        }

        void disc (float cx, float cy, float r, juce::uint32 col)
        {
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                    if (((float) x - cx) * ((float) x - cx) + ((float) y - cy) * ((float) y - cy) <= r * r + 0.5f)
                        c[y][x] = col;
        }

        void ell (float cx, float cy, float rx, float ry, juce::uint32 col)
        {
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                {
                    const float dx = ((float) x - cx) / rx, dy = ((float) y - cy) / ry;
                    if (dx * dx + dy * dy <= 1.0f) c[y][x] = col;
                }
        }

        void line (int x0, int y0, int x1, int y1, juce::uint32 col)
        {
            const int n = juce::jmax (std::abs (x1 - x0), std::abs (y1 - y0));
            if (n == 0) { px (x0, y0, col); return; }
            for (int i = 0; i <= n; ++i)
                px ((int) std::lround ((float) x0 + (float) (x1 - x0) * (float) i / (float) n),
                    (int) std::lround ((float) y0 + (float) (y1 - y0) * (float) i / (float) n), col);
        }

        void tri (float ax, float ay, float bx, float by, float cx, float cy, juce::uint32 col)
        {
            auto s = [] (float px_, float py_, float qx, float qy, float rx, float ry)
            {
                return (px_ - rx) * (qy - ry) - (qx - rx) * (py_ - ry);
            };
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                {
                    const float fx = (float) x, fy = (float) y;
                    const float d1 = s (fx, fy, ax, ay, bx, by), d2 = s (fx, fy, bx, by, cx, cy), d3 = s (fx, fy, cx, cy, ax, ay);
                    const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
                    if (! (neg && pos)) c[y][x] = col;
                }
        }

        // a one-pixel outline round everything that is filled
        Sprite outlined (juce::uint32 col) const
        {
            Sprite o = *this;
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                    if (c[y][x] == 0)
                    {
                        const bool nb = (x + 1 < N && c[y][x + 1] != 0) || (x > 0 && c[y][x - 1] != 0)
                                     || (y + 1 < N && c[y + 1][x] != 0) || (y > 0 && c[y - 1][x] != 0);
                        if (nb) o.c[y][x] = col;
                    }
            return o;
        }
    };

    // ------------------------------------------------------------------------------------------ the six creatures
    inline Sprite skrim (const Theme& t, bool pose)
    {
        const juce::uint32 sk = 0xffd8d2c0, sh = 0xffa9a38f, a = t.accent, nn = t.neon;
        Sprite g;
        g.rect (10, 21, 18, 26, 0xff1c1c22); g.rect (8, 22, 9, 26, sk); g.rect (19, 22, 20, 26, sk);
        g.rect (11, 27, 12, 27, sk); g.rect (16, 27, 17, 27, sk);
        g.disc (14, 13, 8, sk); g.disc (5, 13, 2, sk); g.disc (23, 13, 2, sk);
        g.px (3, 10, sk); g.px (25, 10, sk); g.px (4, 11, sk); g.px (24, 11, sk);
        const int mo[5][2] { { 9, 2 }, { 11, 4 }, { 13, 5 }, { 15, 4 }, { 17, 2 } };           // the mohawk
        for (auto& m : mo) g.rect (m[0], 5 - m[1], m[0] + 1, 6, a);

        Sprite o = g.outlined (kInk);
        for (int x = 8; x <= 20; ++x)
            for (int y = 19; y <= 21; ++y)
                if (o.c[y][x] == sk) o.c[y][x] = sh;
        o.px (5, 15, a); o.px (23, 15, a); o.px (24, 15, a);
        if (pose)                                                                              // blinking: both eyes shut
        {
            o.disc (10, 12, 3, sk); o.line (8, 12, 12, 12, kInk);
            o.rect (16, 10, 20, 14, sk); o.line (16, 12, 20, 12, kInk);
        }
        else
        {
            o.disc (10, 12, 3, kPaper); o.rect (10, 12, 11, 13, kInk); o.px (9, 11, kPaper);   // the big eye
            o.rect (16, 10, 20, 14, kPaper);                                                   // the X eye, in neon
            const int xs[5][2] { { 17, 11 }, { 19, 11 }, { 18, 12 }, { 17, 13 }, { 19, 13 } };
            for (auto& p : xs) o.px (p[0], p[1], nn);
        }
        o.rect (8, 16, 20, 19, kInk);                                                          // stitched teeth
        for (int x = 8; x <= 20; x += 2) o.rect (x, 16, x, 17, kPaper);
        for (int x = 9; x <= 19; x += 2) o.px (x, 19, kPaper);
        o.line (6, 17, 8, 17, kInk); o.line (20, 17, 22, 17, kInk);
        o.px (15, 24, a); o.px (16, 25, a); o.px (15, 26, a); o.rect (10, 23, 18, 23, a);      // safety pin
        return o;
    }

    inline Sprite staticTv (const Theme& t, unsigned seed, bool pose)
    {
        const juce::uint32 bz = 0xff2a2a30, gy = 0xff8a8a92, a = t.accent, nn = t.neon;
        Sprite g;
        g.rect (5, 6, 23, 18, bz); g.rect (12, 19, 16, 20, 0xff16161a); g.rect (9, 21, 19, 25, 0xff1c1c22);
        g.rect (7, 21, 8, 24, gy); g.rect (20, 21, 21, 24, gy); g.rect (10, 26, 11, 27, gy); g.rect (17, 26, 18, 27, gy);
        g.line (11, 5, 6, 0, gy); g.line (16, 5, 21, 0, gy);                                   // rabbit ears

        Sprite o = g.outlined (kInk);
        o.rect (7, 8, 21, 16, 0xff071418);                                                     // the screen
        if (pose)                                                                              // flipping channels: colour bars
        {
            const juce::uint32 bars[4] { a, nn, kPaper, 0xff071418 };
            for (int y = 8; y <= 16; ++y)
                for (int x = 7; x <= 21; ++x)
                    o.c[y][x] = bars[(size_t) (((x - 7) / 3 + (y > 12 ? 1 : 0)) % 4)];
        }
        else
        {
            juce::uint64 s = seed == 0 ? 1u : seed;
            auto rnd = [&s] { s = (s * 16807ull) % 2147483647ull; return (float) s / 2147483647.0f; };
            for (int y = 8; y <= 16; ++y)
                for (int x = 7; x <= 21; ++x)
                    if (rnd() < 0.2f) o.c[y][x] = rnd() < 0.5f ? a : gy;                       // snow
            const int eyes[8][2] { { 9, 10 }, { 10, 10 }, { 11, 11 }, { 12, 11 }, { 18, 10 }, { 17, 10 }, { 16, 11 }, { 15, 11 } };
            for (auto& e : eyes) { o.px (e[0], e[1] - 1, kInk); o.px (e[0], e[1], nn); }       // angry neon eyes
            for (int x = 9; x <= 19; ++x) { o.px (x, 14 + (x % 2), kInk); o.px (x, 13 + (x % 2), a); }
        }
        o.px (22, 17, a); o.px (21, 17, gy); o.rect (9, 23, 19, 23, a); o.line (19, 26, 23, 27, a);
        return o;
    }

    inline Sprite tangle (const Theme& t, bool pose)
    {
        const juce::uint32 tp = 0xff3a2a22, lt = 0xff7a5a44, a = t.accent, nn = t.neon;
        Sprite g;
        g.disc (14, 14, 9, tp);
        g.line (20, 21, 25, 25, a); g.line (25, 25, 22, 27, a); g.line (8, 22, 4, 26, a); g.line (4, 26, 8, 27, a); g.line (3, 12, 0, 8, a);   // loose tape
        g.rect (10, 23, 11, 26, tp); g.rect (17, 23, 18, 26, tp);

        Sprite o = g.outlined (kInk);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
            {
                const float d = std::hypot ((float) x - 14.0f, (float) y - 14.0f);
                if (o.c[y][x] == tp && ((d > 5.6f && d < 6.6f) || (d > 2.2f && d < 3.0f))) o.c[y][x] = lt;     // wound tape
            }
        o.disc (10, 11, 3, kPaper); o.rect (pose ? 11 : 9, 11, pose ? 12 : 10, 12, nn);        // pose: a sideways glance
        o.disc (18, 8, 2, kPaper); o.px (pose ? 19 : 18, 8, nn);
        o.disc (19, 15, 2, kPaper); o.px (20, 15, kInk);
        o.disc (6, 15, 1, kPaper); o.disc (14, 5, 1, kPaper); o.px (14, 5, kInk);
        o.rect (9, 18, 19, 20, kInk);
        for (int x = 9; x <= 19; x += 2) o.px (x, 18, kPaper);
        for (int x = 10; x <= 18; x += 2) o.px (x, 20, kPaper);
        o.px (14, 19, a);
        return o;
    }

    inline Sprite maw (const Theme& t, bool open)
    {
        const juce::uint32 bd = 0xff3d2f4a, gy = 0xff8a8a92, a = t.accent, nn = t.neon;
        Sprite g;
        g.ell (14, 17, 12, 9, bd);
        g.line (8, 9, 6, 3, gy); g.line (20, 9, 22, 2, gy); g.line (9, 9, 7, 4, gy); g.line (19, 9, 21, 3, gy);   // eye stalks
        g.disc (6, 3, 2, kPaper); g.disc (22, 2, 2, kPaper);
        g.rect (7, 25, 9, 27, bd); g.rect (19, 25, 21, 27, bd);

        Sprite o = g.outlined (kInk);
        const int r = open ? 6 : 3;                                                            // the mouth opens on a hit
        o.ell (14, 17, 10, (float) r, kInk);
        auto inside = [r] (int x, int y)
        {
            const float dx = ((float) x - 14.0f) / 10.0f, dy = ((float) y - 17.0f) / (float) r;
            return dx * dx + dy * dy <= 1.0f;
        };
        for (int x = 5; x <= 23; x += 2)
        {
            if (inside (x, 17 - r + 1)) o.rect (x, 17 - r + 1, x, 17 - r + 2, kPaper);
            if (inside (x, 17 + r - 1)) o.rect (x, 17 + r - 2, x, 17 + r - 1, kPaper);
        }
        for (int y = 0; y < N; ++y)                                                            // the tongue
            for (int x = 0; x < N; ++x)
            {
                const float dx = ((float) x - 14.0f) / 3.2f, dy = ((float) y - (float) (17 + r - 1)) / 1.6f;
                if (o.c[y][x] == kInk && std::abs (x - 14) < 4 && y >= 17 + r - 2 && y <= 17 + r && dx * dx + dy * dy <= 1.0f)
                    o.c[y][x] = a;
            }
        o.px (6, 3, nn); o.px (7, 3, nn); o.px (22, 2, nn); o.px (22, 3, nn);
        o.px (4, 14, a); o.px (24, 14, a);
        return o;
    }

    inline Sprite molar (const Theme& t, bool pose)
    {
        const juce::uint32 bn = 0xffe8e0c8, sh = 0xffbdb597, a = t.accent, nn = t.neon;
        Sprite g;
        g.rect (7, 7, 21, 17, bn); g.tri (7, 8, 12, 8, 9, 3, bn); g.tri (16, 8, 21, 8, 19, 3, bn);
        g.rect (8, 18, 12, 26, bn); g.rect (16, 18, 20, 26, bn); g.rect (10, 26, 11, 27, bn); g.rect (17, 26, 18, 27, bn);
        g.rect (13, 18, 15, 19, bn);
        g.line (7, 12, 2, 16, bn); g.line (21, 12, 26, 9, bn); g.disc (2, 16, 1, bn); g.disc (26, 9, 1, bn);

        Sprite o = g.outlined (kInk);
        for (int y = 8; y <= 26; ++y)
            for (int x : { 19, 20, 21 })
                if (o.c[y][x] == bn) o.c[y][x] = sh;
        for (int y = 19; y <= 26; ++y)
            for (int x : { 11, 12, 19, 20 })
                if (o.c[y][x] == bn) o.c[y][x] = sh;
        if (pose) { o.disc (14, 11, 4, bn); o.line (10, 11, 18, 11, kInk); }                                // blink
        else      { o.disc (14, 11, 4, kPaper); o.rect (13, 10, 15, 12, kInk); o.px (14, 11, nn); o.px (13, 10, nn); }   // one big eye
        o.line (8, 15, 11, 17, kInk); o.line (11, 17, 14, 15, kInk); o.line (14, 15, 17, 17, kInk); o.line (17, 17, 20, 15, kInk);   // cracked grin
        o.rect (9, 13, 10, 14, kInk); o.rect (18, 8, 20, 8, a); o.rect (19, 7, 19, 9, a);                // cavity and a plaster
        const int flies[4][2] { { 3, 4 }, { 24, 3 }, { 5, 1 }, { 25, 6 } };
        for (auto& f : flies) o.px (f[0], f[1], kPaper);
        return o;
    }

    inline Sprite crate (const Theme& t, bool pose)
    {
        const juce::uint32 cb = 0xffb88a55, a = t.accent, nn = t.neon;
        Sprite g;
        g.rect (5, 9, 23, 25, cb);
        g.tri (5, 9, 1, 3, 10, 9, cb); g.tri (23, 9, 27, 4, 18, 9, cb);                          // open flaps
        g.rect (6, 26, 9, 27, cb); g.rect (19, 26, 22, 27, cb);
        g.line (5, 18, 1, 22, cb); g.line (23, 18, 27, 22, cb); g.disc (1, 22, 1, cb); g.disc (27, 22, 1, cb);

        Sprite o = g.outlined (kInk);
        o.rect (7, 10, 21, 16, kInk);                                                          // the dark gap
        o.rect (13, 17, 15, 25, 0xffd9c9a0);                                                   // tape
        const int eyes[4][2] { { 8, 12 }, { 11, 14 }, { 17, 12 }, { 20, 14 } };
        if (! pose)                                                                            // (they shut while it blinks)
            for (int i = 0; i < 4; ++i) o.rect (eyes[i][0], eyes[i][1], eyes[i][0] + 1, eyes[i][1] + (i % 2 ? 0 : 1), nn);   // four neon eyes
        o.rect (12, 10, 16, 11, 0xff3b2a18);
        o.rect (7, 19, 11, 23, kPaper); o.px (8, 20, a); o.px (10, 21, a); o.px (9, 22, a);   // a FRAGILE label
        o.tri (18, 24, 22, 24, 20, 19, kInk);                                                  // an arrow: this way up
        return o;
    }


    // a mix of two ARGB colours, for lighter and darker tints
    inline juce::uint32 mixc (juce::uint32 a, juce::uint32 b, float t)
    {
        auto ch = [&] (int sh) { return (juce::uint32) juce::jlimit (0, 255, (int) std::lround ((float) ((a >> sh) & 255u) * (1.0f - t) + (float) ((b >> sh) & 255u) * t)); };
        return 0xff000000u | (ch (16) << 16) | (ch (8) << 8) | ch (0);
    }

    // ---- the light, cute and cool ones
    inline Sprite nimbus (const Theme& t, bool pose)                      // a sleepy cloud with sparkles
    {
        const juce::uint32 cl = 0xfff7fbff, sd = 0xffcfe0f2, a = t.accent, nn = t.neon;
        Sprite g;
        g.disc (9, 16, 5, cl); g.disc (14, 12, 6, cl); g.disc (19, 16, 5, cl); g.rect (9, 17, 19, 21, cl);
        g.rect (10, 22, 12, 23, cl); g.rect (16, 22, 18, 23, cl);
        Sprite o = g.outlined (kInk);
        for (int y = 19; y <= 23; ++y)
            for (int x = 0; x < N; ++x)
                if (o.c[y][x] == cl) o.c[y][x] = sd;
        o.rect (8, 17, 9, 18, a); o.rect (19, 17, 20, 18, a);                                      // blush
        if (pose)                                                                                  // happy closed eyes
        {
            o.line (9, 15, 10, 14, kInk); o.line (10, 14, 11, 15, kInk); o.line (17, 15, 18, 14, kInk); o.line (18, 14, 19, 15, kInk);
        }
        else
        {
            o.rect (10, 14, 11, 16, kInk); o.rect (17, 14, 18, 16, kInk); o.px (10, 14, nn); o.px (17, 14, nn);
        }
        o.px (13, 18, kInk); o.px (14, 19, kInk); o.px (15, 19, kInk); o.px (16, 18, kInk);
        auto star = [&o, nn] (int x, int y) { o.px (x, y, nn); o.px (x - 1, y, nn); o.px (x + 1, y, nn); o.px (x, y - 1, nn); o.px (x, y + 1, nn); };
        star (24, 5); star (4, 8);
        return o;
    }

    inline Sprite ori (const Theme& t, bool pose)                         // a paper crane; the second picture is the wing flap
    {
        const juce::uint32 wh = 0xfffdfcf8, sh = 0xffe4dfd0, a = t.accent, nn = t.neon;
        Sprite g;
        g.ell (14, 17, 8, 4, wh);                                                                  // body
        g.tri (21, 15, 27, 10, 22, 19, wh);                                                        // tail
        g.tri (8, 17, 4, 7, 11, 16, wh);                                                           // neck
        g.disc (5, 6, 2, wh); g.tri (3, 6, 0, 8, 3, 8, wh);                                        // head and beak
        g.line (12, 20, 12, 26, kInk); g.line (16, 20, 16, 26, kInk);                              // legs
        if (! pose) { g.tri (11, 15, 16, 5, 20, 15, a); g.tri (11, 15, 16, 5, 14, 14, mixc (a, 0xffffffff, 0.4f)); }   // wing up
        else        { g.tri (11, 17, 22, 23, 17, 18, a); g.tri (11, 17, 22, 23, 15, 19, mixc (a, 0xffffffff, 0.4f)); } // wing down
        Sprite o = g.outlined (kInk);
        for (int y = 18; y <= 21; ++y)
            for (int x = 7; x <= 22; ++x)
                if (o.c[y][x] == wh) o.c[y][x] = sh;                                               // the underside
        o.px (5, 5, nn);                                                                           // the neon eye
        return o;
    }

    inline Sprite shade (const Theme& t, bool pose)                       // a cat in sunglasses; the second picture pushes them up
    {
        const juce::uint32 fur = 0xfff6e7cf, lens = 0xff1d1b2e, pink = 0xffff8fa8, nn = t.neon;
        Sprite g;
        g.tri (5, 11, 6, 2, 13, 8, fur); g.tri (23, 11, 22, 2, 15, 8, fur);
        g.disc (14, 15, 9, fur); g.rect (9, 22, 19, 26, fur); g.rect (8, 26, 11, 27, fur); g.rect (17, 26, 20, 27, fur);
        g.line (22, 25, 26, 20, fur); g.line (23, 25, 27, 21, fur);
        Sprite o = g.outlined (kInk);
        o.tri (7, 9, 7, 5, 10, 8, pink); o.tri (21, 9, 21, 5, 18, 8, pink);                        // inner ears
        o.px (14, 18, pink); o.px (13, 20, kInk); o.px (14, 19, kInk); o.px (15, 19, kInk); o.px (16, 20, kInk);
        o.line (2, 17, 6, 16, kInk); o.line (2, 19, 6, 19, kInk); o.line (22, 16, 26, 17, kInk); o.line (22, 19, 26, 19, kInk);
        if (! pose)
        {
            o.rect (5, 12, 12, 16, lens); o.rect (16, 12, 23, 16, lens); o.rect (12, 13, 15, 13, lens);
            o.px (7, 13, nn); o.px (8, 14, nn); o.px (18, 13, nn); o.px (19, 14, nn);              // glints
        }
        else
        {
            o.rect (8, 8, 12, 10, lens); o.rect (16, 8, 20, 10, lens); o.rect (12, 9, 15, 9, lens);
            o.rect (9, 13, 10, 15, kInk); o.rect (18, 13, 19, 15, kInk); o.px (9, 13, nn); o.px (18, 13, nn);
        }
        return o;
    }

    inline Sprite sprout (const Theme& t, bool pose)                      // a seedling in a pot; the leaves wiggle
    {
        const juce::uint32 pot = 0xffd9825b, ps = 0xffb8643f, gr = t.accent, nn = t.neon, pink = 0xffffb3c7;
        Sprite g;
        g.rect (7, 18, 21, 19, pot); g.rect (8, 20, 20, 25, pot); g.rect (9, 26, 11, 27, ps); g.rect (17, 26, 19, 27, ps);
        g.line (14, 17, 14, 9, gr);
        if (! pose) { g.ell (10, 10, 4, 2, gr); g.ell (18, 8, 4, 2, gr); }
        else        { g.ell (9, 12, 4, 2, gr);  g.ell (19, 11, 4, 2, gr); }
        Sprite o = g.outlined (kInk);
        for (int y = 20; y <= 25; ++y)
            for (int x = 17; x <= 20; ++x)
                if (o.c[y][x] == pot) o.c[y][x] = ps;
        o.disc (14, 7, 2, nn);                                                                     // a neon bud
        o.rect (11, 21, 11, 22, kInk); o.rect (17, 21, 17, 22, kInk);
        o.rect (9, 23, 10, 23, pink); o.rect (18, 23, 19, 23, pink);
        o.px (13, 23, kInk); o.px (14, 24, kInk); o.px (15, 24, kInk); o.px (16, 23, kInk);
        return o;
    }

    inline Sprite dial (const Theme& t, bool pose)                        // a retro radio; the second picture is a glance and a sweep of the needle
    {
        const juce::uint32 bd = 0xff9fd8c8, bs = 0xff7fbfae, wh = 0xfffdfcf8, pk = 0xffffb3c7, nn = t.neon;
        Sprite g;
        g.rect (5, 9, 23, 24, bd); g.rect (9, 6, 19, 6, bd); g.rect (9, 6, 10, 8, bd); g.rect (18, 6, 19, 8, bd);
        g.line (20, 9, 25, 2, 0xff555555); g.rect (7, 25, 9, 27, bs); g.rect (19, 25, 21, 27, bs);
        Sprite o = g.outlined (kInk);
        for (int y = 22; y <= 24; ++y)
            for (int x = 0; x < N; ++x)
                if (o.c[y][x] == bd) o.c[y][x] = bs;
        o.disc (10, 13, 2.3f, wh); o.disc (18, 13, 2.3f, wh);
        const int p0 = pose ? 11 : 10, p1 = pose ? 19 : 18;
        o.rect (p0 - 1, 13, p0, 14, kInk); o.rect (p1 - 1, 13, p1, 14, kInk);
        o.px (9, 12, nn); o.px (17, 12, nn);
        o.rect (7, 16, 8, 16, pk); o.rect (20, 16, 21, 16, pk);                                    // blush
        o.px (12, 16, kInk); o.px (13, 17, kInk); o.px (14, 17, kInk); o.px (15, 17, kInk); o.px (16, 16, kInk);   // a smile
        o.rect (8, 21, 20, 22, kInk);                                                              // the tuning strip
        const int nx = pose ? 17 : 12;
        o.rect (nx, 20, nx, 23, nn);                                                               // the neon needle
        o.disc (25, 2, 1, nn);                                                                     // the antenna tip
        return o;
    }

    inline Sprite luna (const Theme& t, bool pose)                        // an astronaut bunny
    {
        const juce::uint32 wh = 0xfffdfcf8, pk = 0xffffb3c7, gl = 0xffdff3ff, rim = 0xffb8c4d4, a = t.accent, nn = t.neon;
        Sprite g;
        g.ell (10, 5, 2, 5, wh); g.ell (18, 5, 2, 5, wh);
        g.disc (14, 15, 8, gl);
        g.rect (9, 23, 19, 27, wh); g.rect (7, 24, 8, 26, wh); g.rect (20, 24, 21, 26, wh);
        Sprite o = g.outlined (kInk);
        o.rect (10, 2, 10, 6, pk); o.rect (18, 2, 18, 6, pk);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
            {
                const float d = std::hypot ((float) x - 14.0f, (float) y - 15.0f);
                if (o.c[y][x] == gl && d > 6.8f && d < 8.2f) o.c[y][x] = rim;                       // the helmet's rim
            }
        if (pose) { o.line (10, 15, 12, 15, kInk); o.line (16, 15, 18, 15, kInk); }                 // blink
        else      { o.rect (11, 14, 11, 16, kInk); o.rect (17, 14, 17, 16, kInk); o.px (11, 14, nn); o.px (17, 14, nn); }
        o.px (14, 17, 0xffff8fa8); o.px (13, 18, kInk); o.px (15, 18, kInk); o.px (14, 18, kInk);
        o.px (9, 17, pk); o.px (19, 17, pk);
        o.px (18, 9, nn); o.px (19, 9, nn); o.px (18, 10, nn);                                      // a neon shine on the glass
        o.rect (9, 25, 19, 25, a);
        return o;
    }

    // `pose` is the second picture of each creature's idle gag (a blink, a glance, the channel flip); MAW yawns with `open`
    inline Sprite build (int which, bool open, unsigned seed, bool pose = false)
    {
        const auto& t = kThemes[(size_t) juce::jlimit (0, kCount - 1, which)];
        switch (which)
        {
            case 0:  return skrim (t, pose);
            case 1:  return staticTv (t, seed, pose);
            case 2:  return tangle (t, pose);
            case 3:  return maw (t, open);
            case 4:  return molar (t, pose);
            case 5:  return crate (t, pose);
            case 6:  return nimbus (t, pose);
            case 7:  return ori (t, pose);
            case 8:  return shade (t, pose);
            case 9:  return sprout (t, pose);
            case 10: return dial (t, pose);
            default: return luna (t, pose);
        }
    }

    // a sprite as an image, with the neon pixels glowing (the glow is blocky on purpose)
    constexpr int kPad = 12;
    inline juce::Image render (int which, bool open, unsigned seed, int scale, bool pose = false)
    {
        const auto sprite = build (which, open, seed, pose);
        const juce::Colour neon (kThemes[(size_t) juce::jlimit (0, kCount - 1, which)].neon);
        const int size = N * scale + 2 * kPad;
        juce::Image img (juce::Image::ARGB, size, size, true);
        juce::Graphics g (img);

        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
            {
                const auto col = juce::Colour (sprite.c[y][x]);
                if (sprite.c[y][x] != 0 && col != neon)
                {
                    g.setColour (col);
                    g.fillRect (kPad + x * scale, kPad + y * scale, scale, scale);
                }
            }
        for (int pass = 0; pass < 3; ++pass)
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                    if (sprite.c[y][x] != 0 && juce::Colour (sprite.c[y][x]) == neon)
                    {
                        const int grow = pass == 0 ? 6 : (pass == 1 ? 3 : 0);
                        g.setColour (pass == 0 ? neon.withAlpha (0.10f) : (pass == 1 ? neon.withAlpha (0.22f) : neon));
                        g.fillRect (kPad + x * scale - grow, kPad + y * scale - grow, scale + 2 * grow, scale + 2 * grow);
                    }
        return img;
    }

    // ------------------------------------------------------------------------------------------ a pixel font (5 x 7)
    namespace Font
    {
        struct Glyph { char ch; juce::uint8 rows[7]; };

        inline const Glyph* find (char ch)
        {
            static const Glyph table[] = {
                { 'A', { 14, 17, 17, 31, 17, 17, 17 } }, { 'B', { 30, 17, 17, 30, 17, 17, 30 } }, { 'C', { 14, 17, 16, 16, 16, 17, 14 } },
                { 'D', { 30, 17, 17, 17, 17, 17, 30 } }, { 'E', { 31, 16, 16, 30, 16, 16, 31 } }, { 'F', { 31, 16, 16, 30, 16, 16, 16 } },
                { 'G', { 14, 17, 16, 23, 17, 17, 15 } }, { 'H', { 17, 17, 17, 31, 17, 17, 17 } }, { 'I', { 14, 4, 4, 4, 4, 4, 14 } },
                { 'J', { 7, 2, 2, 2, 2, 18, 12 } },      { 'K', { 17, 18, 20, 24, 20, 18, 17 } }, { 'L', { 16, 16, 16, 16, 16, 16, 31 } },
                { 'M', { 17, 27, 21, 21, 17, 17, 17 } }, { 'N', { 17, 25, 21, 19, 17, 17, 17 } }, { 'O', { 14, 17, 17, 17, 17, 17, 14 } },
                { 'P', { 30, 17, 17, 30, 16, 16, 16 } }, { 'Q', { 14, 17, 17, 17, 21, 18, 13 } }, { 'R', { 30, 17, 17, 30, 20, 18, 17 } },
                { 'S', { 15, 16, 16, 14, 1, 1, 30 } },   { 'T', { 31, 4, 4, 4, 4, 4, 4 } },       { 'U', { 17, 17, 17, 17, 17, 17, 14 } },
                { 'V', { 17, 17, 17, 17, 17, 10, 4 } },  { 'W', { 17, 17, 17, 21, 21, 27, 17 } }, { 'X', { 17, 17, 10, 4, 10, 17, 17 } },
                { 'Y', { 17, 17, 10, 4, 4, 4, 4 } },     { 'Z', { 31, 1, 2, 4, 8, 16, 31 } },
                { '0', { 14, 17, 19, 21, 25, 17, 14 } }, { '1', { 4, 12, 4, 4, 4, 4, 14 } },      { '2', { 14, 17, 1, 2, 4, 8, 31 } },
                { '3', { 30, 1, 1, 14, 1, 1, 30 } },     { '4', { 2, 6, 10, 18, 31, 2, 2 } },     { '5', { 31, 16, 30, 1, 1, 17, 14 } },
                { '6', { 6, 8, 16, 30, 17, 17, 14 } },   { '7', { 31, 1, 2, 4, 8, 8, 8 } },       { '8', { 14, 17, 17, 14, 17, 17, 14 } },
                { '9', { 14, 17, 17, 15, 1, 2, 12 } },
                { '-', { 0, 0, 0, 31, 0, 0, 0 } },       { '*', { 0, 21, 14, 31, 14, 21, 0 } },   { '/', { 1, 2, 2, 4, 8, 8, 16 } },
                { '<', { 2, 4, 8, 16, 8, 4, 2 } },       { '>', { 8, 4, 2, 1, 2, 4, 8 } },        { '.', { 0, 0, 0, 0, 0, 12, 12 } },
                { '!', { 4, 4, 4, 4, 4, 0, 4 } },        { '?', { 14, 17, 1, 2, 4, 0, 4 } },      { ':', { 0, 12, 12, 0, 12, 12, 0 } } };
            for (const auto& g : table)
                if (g.ch == ch) return &g;
            return nullptr;
        }

        struct Bitmap
        {
            int w = 0, h = 7;
            std::vector<juce::uint8> bits;
            bool at (int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h && bits[(size_t) (y * w + x)] != 0; }
        };

        inline Bitmap bitmap (const juce::String& text)
        {
            Bitmap b;
            b.w = text.isEmpty() ? 0 : text.length() * 6 - 1;
            b.bits.assign ((size_t) (b.w * b.h), 0);
            for (int i = 0; i < text.length(); ++i)
                if (const auto* gl = find ((char) juce::CharacterFunctions::toUpperCase (text[i])))
                    for (int r = 0; r < 7; ++r)
                        for (int cx = 0; cx < 5; ++cx)
                            if ((gl->rows[r] >> (4 - cx)) & 1)
                                b.bits[(size_t) (r * b.w + i * 6 + cx)] = 1;
            return b;
        }

        inline int width (const juce::String& text, int scale) { return juce::jmax (0, text.length() * 6 - 1) * scale; }

        inline void fill (juce::Graphics& g, const Bitmap& b, int x, int y, int scale)
        {
            for (int py = 0; py < b.h; ++py)
                for (int px = 0; px < b.w; ++px)
                    if (b.at (px, py))
                        g.fillRect (x + px * scale, y + py * scale, scale, scale);
        }

        // only the outline of the letters: a line on every edge that borders an empty cell
        inline void outline (juce::Graphics& g, const Bitmap& b, int x, int y, int scale, float thickness)
        {
            const float s = (float) scale, t = thickness;
            for (int py = 0; py < b.h; ++py)
                for (int px = 0; px < b.w; ++px)
                {
                    if (! b.at (px, py)) continue;
                    const float fx = (float) (x + px * scale), fy = (float) (y + py * scale);
                    if (! b.at (px, py - 1)) g.fillRect (fx - t * 0.5f, fy - t * 0.5f, s + t, t);
                    if (! b.at (px, py + 1)) g.fillRect (fx - t * 0.5f, fy + s - t * 0.5f, s + t, t);
                    if (! b.at (px - 1, py)) g.fillRect (fx - t * 0.5f, fy - t * 0.5f, t, s + t);
                    if (! b.at (px + 1, py)) g.fillRect (fx + s - t * 0.5f, fy - t * 0.5f, t, s + t);
                }
        }

        inline void draw (juce::Graphics& g, const juce::String& text, int x, int y, int scale, juce::Colour col)
        {
            g.setColour (col);
            fill (g, bitmap (text), x, y, scale);
        }
    }

    // ------------------------------------------------------------------------------------------ the logo: ACID and a small raised 2
    inline void drawLogo (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour boxColour, juce::Colour ghost = juce::Colours::transparentBlack)
    {
        const int sc = 3;
        const int textW = Font::width ("ACID", sc), twoW = Font::width ("2", 2);
        const int padX = 9, padY = 6;
        const int w = padX + textW + 4 + twoW + padX, h = 7 * sc + 2 * padY;
        const auto box = juce::Rectangle<int> (w, h).withCentre (area.getCentre()).withX (area.getX() + 4);

        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-0.035f, (float) box.getCentreX(), (float) box.getCentreY()));
        g.setColour (boxColour);
        g.fillRect (box);
        g.setColour (ghost.isTransparent() ? (boxColour.getPerceivedBrightness() > 0.5f ? juce::Colour (kInk) : juce::Colour (kPaper)) : ghost);
        Font::fill (g, Font::bitmap ("ACID"), box.getX() + padX, box.getY() + padY, sc);
        Font::fill (g, Font::bitmap ("2"), box.getX() + padX + textW + 4, box.getY() + padY - 4, 2);
        g.restoreState();
    }

    // ------------------------------------------------------------------------------------------ the stage
    // Shows the chosen monster. It wanders along the stage with its own way of walking, plays its own idle gag when it
    // stands still, and dances to the real sound: the plugin reports its output peak and every note played from the
    // keyboard, and the stage turns a jump in the peak (a note, a sequencer step) into a hit.
    class MonsterStage : public juce::Component
    {
    public:
        std::function<void()> onClick;

        MonsterStage() { setTheme (0); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        void setTheme (int i)
        {
            theme = juce::jlimit (0, kCount - 1, i);
            open = false; pose = false;
            rot = 0.0f; walkRot = 0.0f;
            hitCount = 0;
            hitAge = 9.0f;
            walking = false; idleTimer = 1.0f; gagT = -1.0f; nextGag = 1.5f;
            particles.clear();
            rebuild();
            repaint();
        }

        // called about 30 times a second from the editor
        void update (float peak, unsigned notes, float hostBpm)
        {
            constexpr float dt = 1.0f / 30.0f;
            time += dt;
            hitAge += dt;
            ++frame;
            bpm = hostBpm;
            const float w = (float) getWidth();
            if (x <= 0.0f) x = w * 0.5f;

            // ---- the sound
            bool hit = false;
            float strength = 0.75f;
            if (! started) { lastNotes = notes; started = true; }
            if (notes != lastNotes) { lastNotes = notes; hit = true; }
            if (peak > 0.03f && peak > prevPeak * 1.45f + 0.015f && hitAge > 0.09f)
            {
                hit = true;
                strength = juce::jlimit (0.45f, 1.0f, peak * 4.0f);
            }
            prevPeak = peak;
            lvl = juce::jmax (juce::jlimit (0.0f, 1.0f, peak * 3.5f), lvl * 0.82f);
            shakeE = juce::jmax (std::exp (-hitAge * 14.0f) * hitStr, lvl * 0.35f);

            bool redraw = false;
            if (hit)
            {
                hitAge = 0.0f;
                hitStr = strength;
                ++hitCount;
                spawnParticle();
                if (theme == 1) { seed = (unsigned) hitCount * 977u + 3u; redraw = true; }
            }

            // ---- walking about, and standing still
            const float minX = 64.0f, maxX = juce::jmax (minX + 1.0f, w - 64.0f);
            if (walking)
            {
                static const float speeds[kCount] { 40.0f, 36.0f, 46.0f, 22.0f, 30.0f, 26.0f, 24.0f, 34.0f, 30.0f, 20.0f, 28.0f, 26.0f };   // pixels per second
                float step = speeds[theme] * dt;
                if (theme == 1) step = (frame % 3 == 0) ? step * 3.0f : 0.0f;                     // STATIC moves in glitchy bursts
                const float d = targetX - x;
                if (std::abs (d) <= step)
                {
                    x = targetX;
                    walking = false;
                    idleTimer = 1.5f + rnd.nextFloat() * 3.0f;
                }
                else
                {
                    const float mv = d > 0.0f ? step : -step;
                    x += mv;
                    facing = d > 0.0f ? 1 : -1;
                    walkRot += mv / 27.0f;                                                        // TANGLE rolls
                }
                walkPhase += dt * (theme == 0 ? 18.0f : (theme == 4 ? 9.0f : 11.0f));
                gagT = -1.0f;
            }
            else
            {
                idleTimer -= dt;
                if (idleTimer <= 0.0f)
                {
                    targetX = minX + rnd.nextFloat() * (maxX - minX);
                    if (std::abs (targetX - x) < 50.0f)
                        targetX = juce::jlimit (minX, maxX, x + (rnd.nextBool() ? -90.0f : 90.0f));
                    walking = true;
                }
                nextGag -= dt;
                if (gagT < 0.0f && nextGag <= 0.0f) { gagT = 0.0f; nextGag = 2.0f + rnd.nextFloat() * 3.0f; }
            }

            // ---- the idle gag, and the sprite's second picture for it
            bool wantPose = false, wantOpen = hitAge < 0.14f && theme == 3;
            if (gagT >= 0.0f)
            {
                gagT += dt;
                if (gagT > gagLen (theme)) gagT = -1.0f;
                else
                {
                    const bool flicker = theme == 0 || theme == 4 || theme == 5 || theme == 7 || theme == 9 || theme == 10 || theme == 11;
                    if (flicker) wantPose = ((int) (gagT * 8.0f) % 2) == 0;                                   // blink, blink (or flap, wiggle, sweep)
                    else wantPose = true;                                                                       // glance, channel flip
                    if (theme == 3) wantOpen = true;                                                            // yawn
                }
            }
            if ((theme == 7 || theme == 10) && hitAge < 0.15f) wantPose = true;                              // the crane flaps and the needle sweeps on a hit
            if (wantPose != pose) { pose = wantPose; redraw = true; }
            if (wantOpen != open) { open = wantOpen; redraw = true; }
            if (theme == 1 && lvl > 0.06f && (frame % 2) == 0 && ! pose)      // the screen keeps crackling while it plays
            {
                seed = seed * 1664525u + 1013904223u;
                redraw = true;
            }
            if (redraw) rebuild();

            if (theme == 2)
                rot += ((float) hitCount * juce::MathConstants<float>::pi * 0.25f - rot) * 0.35f;

            // the level meter: bars quantised in steps, each with its own random height
            for (size_t i = 0; i < bars.size(); ++i)
            {
                const float target = lvl * (0.35f + 0.65f * std::abs (std::sin ((float) i * 0.45f))) * rnd.nextFloat();
                bars[i] = std::round (target * 100.0f / 6.0f) * 6.0f / 100.0f;
            }

            for (auto& p : particles) { p.y -= 2.0f; p.life -= 0.05f; }
            particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& p) { return p.life <= 0.0f; }), particles.end());

            repaint();
        }

        // 0..1: how hard the sound is hitting right now (the editor shakes its panels with it)
        float getShake() const { return shakeE; }

        void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds();
            const int w = b.getWidth(), h = b.getHeight();
            const int floorH = 10;
            const auto& th = kThemes[(size_t) theme];
            const juce::Colour paper (th.ink), accent (th.accent), neon (th.neon);                    // `paper` is the theme's ink
            const juce::Colour stageBg = th.light ? juce::Colour (th.bg).interpolatedWith (juce::Colours::white, 0.5f) : juce::Colour (0xff050506);

            g.fillAll (stageBg);

            // the name, huge and outlined, behind everything
            {
                const auto bm = Font::bitmap (th.name);
                const int sc = 4;
                g.setColour (paper.withAlpha (0.20f));
                Font::outline (g, bm, (w - bm.w * sc) / 2, 14, sc, 1.5f);
            }

            // level meter
            {
                const float x0 = 14.0f, x1 = (float) w - 14.0f, base = (float) (h - floorH - 2), maxH = 58.0f;
                const float bw = (x1 - x0) / (float) bars.size();
                g.setColour (accent.withAlpha (0.55f));
                for (size_t i = 0; i < bars.size(); ++i)
                {
                    const float bh = juce::jmax (2.0f, bars[i] * maxH);
                    g.fillRect (x0 + (float) i * bw, base - bh, juce::jmax (1.0f, bw - 2.0f), bh);
                }
            }

            // hazard floor
            {
                g.setColour (paper.withAlpha (0.9f));
                for (int fx = -h; fx < w; fx += 16)
                {
                    juce::Path p;
                    p.addQuadrilateral ((float) fx, (float) h, (float) fx + 8.0f, (float) h, (float) fx + 8.0f + (float) floorH, (float) (h - floorH), (float) fx + (float) floorH, (float) (h - floorH));
                    g.fillPath (p);
                }
                g.setColour (paper);
                g.fillRect (0, h - floorH - 2, w, 2);
            }

            // the monster
            if (img.isValid())
            {
                const float s = hitStr;
                float p = std::exp (-hitAge * 9.0f);
                p = std::floor (p * 4.0f) / 4.0f;                                      // stepped, like a sprite animation
                const float sway = std::floor (juce::jmin (2.0f, lvl * 3.0f) * std::sin (time * 9.0f) + 0.5f);
                const float lift = 5.0f + 7.0f * s;
                const float hop = std::floor (std::abs (std::sin (walkPhase)) * 3.0f + 0.5f) / 3.0f;     // 0..1 in three steps
                const float tilt = std::sin (walkPhase);
                const bool gag = gagT >= 0.0f;

                float dx = 0, dy = sway, rotation = 0, sx = 1, sy = 1, shear = 0;

                // dancing: what each one does when it is hit
                switch (theme)
                {
                    case 0:  dy -= lift * p; rotation = (hitCount % 2 ? 0.19f : -0.19f) * p; sx = 1.0f + 0.05f * s * p; sy = 1.0f - 0.04f * s * p; break;
                    case 1:  dx = std::floor ((rnd.nextFloat() * 2.0f - 1.0f) * 7.0f * p); dy -= 3.0f * p + 3.0f * s * p; shear = (rnd.nextFloat() * 2.0f - 1.0f) * 0.15f * p; break;
                    case 2:  dy -= lift * 0.8f * p; break;
                    case 3:  dy -= 2.0f * p; sx = 1.0f - 0.08f * p; sy = 1.0f + 0.14f * p; break;
                    case 4:  dx = std::sin (time * 60.0f) * 4.0f * p; dy -= lift * 0.7f * p; rotation = std::sin (time * 50.0f) * 0.1f * p; break;
                    case 5:  dy -= (7.0f + 9.0f * s) * p; rotation = (hitCount % 2 ? 0.09f : -0.09f) * p; break;
                    case 6:  dy -= lift * 0.9f * p; sx = 1.0f + 0.10f * p; sy = 1.0f - 0.08f * p; break;                  // the cloud bounces
                    case 7:  dy -= (3.0f + 5.0f * s) * p; break;                                                          // the crane hops and flaps
                    case 8:  rotation = (hitCount % 2 ? 0.08f : -0.08f) * p; dy -= 3.0f * s * p; break;                   // the cat nods along, cool
                    case 9:  rotation = (hitCount % 2 ? 0.15f : -0.15f) * p; dy -= 2.0f * p; break;                       // the seedling sways
                    case 10: dx = std::floor (std::sin (time * 80.0f) * 2.0f * p); sy = 1.0f + 0.10f * p; dy -= 2.0f * p; break;   // the radio vibrates
                    default: dy -= (9.0f + 10.0f * s) * p; rotation = std::sin (time * 8.0f) * 0.1f * p; break;           // the bunny floats up
                }

                // walking: a gait of its own
                if (walking)
                    switch (theme)
                    {
                        case 0:  dy -= 4.0f * hop; rotation += 0.05f * tilt; break;                               // scurries
                        case 1:  dx += std::floor ((rnd.nextFloat() - 0.5f) * 4.0f); shear += (rnd.nextFloat() - 0.5f) * 0.12f; break;   // glitches along
                        case 2:  break;                                                                           // rolls (see below)
                        case 3:  rotation += 0.10f * tilt; sy *= 1.0f - 0.06f * (1.0f - hop); dy -= 2.0f * hop; break;   // waddles
                        case 4:  dy -= 9.0f * hop; rotation += 0.06f * (float) facing; break;                     // hops on its roots
                        case 5:  rotation += 0.07f * std::sin (walkPhase * 1.2f); dy -= 1.5f * hop; break;        // shuffles, tilting
                        case 6:  dy -= 2.0f + 2.0f * std::sin (walkPhase * 0.5f); break;                          // floats along
                        case 7:  dy -= 3.0f * hop; break;                                                         // little crane hops
                        case 8:  rotation += 0.03f * tilt; dy -= hop; break;                                      // struts
                        case 9:  rotation += 0.12f * tilt; break;                                                 // waddles in its pot
                        case 10: rotation += 0.04f * tilt; dy -= 2.0f * hop; break;                               // stiff little steps
                        default: dy -= 8.0f * hop; break;                                                         // low-gravity bounds
                    }
                else if (gag)                                                                                      // its idle gag
                {
                    const float k = gagT / gagLen (theme);
                    switch (theme)
                    {
                        case 0:  rotation += 0.12f * std::sin (gagT * 50.0f); break;                              // a head shake and a blink
                        case 1:  dx += std::floor ((rnd.nextFloat() * 2.0f - 1.0f) * 4.0f); break;                // flipping channels
                        case 2:  rotation += 0.15f * std::sin (gagT * 6.0f); break;                               // looks around, wobbling
                        case 3:  sy *= 1.0f + 0.12f * std::sin (juce::jmin (1.0f, k) * juce::MathConstants<float>::pi); break;   // a big yawn
                        case 4:  dx += std::sin (gagT * 70.0f) * 3.0f; break;                                     // teeth chattering
                        case 5:  rotation += 0.06f * std::sin (gagT * 30.0f); dy -= 2.0f * std::abs (std::sin (gagT * 20.0f)); break;   // peeks about
                        case 6:  rotation += 0.05f * std::sin (gagT * 10.0f); dy -= 1.5f * std::abs (std::sin (gagT * 8.0f)); break;   // a happy wiggle
                        case 7:  dy -= 2.0f * std::abs (std::sin (gagT * 12.0f)); break;                          // flaps
                        case 8:  rotation += 0.05f * std::sin (gagT * 8.0f); break;                               // pushes its shades up
                        case 9:  rotation += 0.12f * std::sin (gagT * 25.0f); break;                              // wiggles its leaves
                        case 10: dx += std::floor (std::sin (gagT * 60.0f) * 1.5f); break;                        // tunes in
                        default: dy -= 5.0f * std::sin (juce::jmin (1.0f, k) * juce::MathConstants<float>::pi); break;   // floats up
                    }
                }

                if (theme == 2)
                    rotation += std::fmod (walkRot + rot, juce::MathConstants<float>::twoPi);

                const float iw = (float) img.getWidth();
                const float pvx = iw * 0.5f;
                const float pvy = theme == 2 ? (float) kPad + 17.0f * 3.0f : (float) kPad + 28.0f * 3.0f;        // feet, or the middle of the tape ball
                const float imgX = x - iw * 0.5f;
                const float imgY = (float) (h - floorH) - ((float) kPad + 28.0f * 3.0f) + 2.0f;

                auto tf = juce::AffineTransform::translation (-pvx, -pvy)
                              .scaled (sx * (float) facing, sy)
                              .sheared (shear, 0.0f)
                              .rotated (rotation)
                              .translated (pvx + imgX + dx, pvy + imgY + dy);
                g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
                g.drawImageTransformed (img, tf, false);
            }

            // little stars thrown off by each hit
            for (const auto& pt : particles)
            {
                g.setColour (accent.withAlpha (juce::jlimit (0.0f, 1.0f, pt.life)));
                Font::fill (g, Font::bitmap ("*"), (int) pt.x, (int) pt.y, 2);
            }

            // the neon corners, with a soft halo
            {
                const float len = 12.0f, in = 5.0f, top = in, bot = (float) (h - floorH - 2) - in;
                // an L-shaped corner: one horizontal and one vertical arm, drawn twice (soft halo, then solid)
                auto lshape = [&] (float cx, float cy, bool right, bool below)
                {
                    for (int pass = 0; pass < 2; ++pass)
                    {
                        g.setColour (pass == 0 ? neon.withAlpha (0.25f) : neon);
                        const float t = pass == 0 ? 6.0f : 3.0f, o = (6.0f - t) * 0.5f;
                        const float hx = right ? cx - len : cx, vy = below ? cy - len : cy;
                        g.fillRect (hx - o, (below ? cy - t : cy) - o, len + 2 * o, t);               // the horizontal arm
                        g.fillRect ((right ? cx - t : cx) - o, vy - o, t, len + 2 * o);               // the vertical arm
                    }
                };
                lshape (in, top, false, false);
                lshape ((float) w - in, top, true, false);
                lshape (in, bot, false, true);
                lshape ((float) w - in, bot, true, true);
            }

            if (bpm > 1.0f)
            {
                g.setColour (paper.withAlpha (0.7f));
                g.setFont (TE::mono (10.0f, true));
                g.drawText (juce::String (juce::roundToInt (bpm)) + " BPM", juce::Rectangle<int> (w - 90, 12, 76, 14), juce::Justification::centredRight, false);
            }

            g.setColour (paper);
            g.drawRect (b, 2);
        }

    private:
        struct Particle { float x, y, life; };

        static float gagLen (int theme)
        {
            static const float len[kCount] { 0.6f, 0.6f, 1.0f, 1.1f, 0.8f, 0.7f, 0.9f, 0.8f, 1.0f, 1.0f, 1.0f, 0.9f };
            return len[juce::jlimit (0, kCount - 1, theme)];
        }

        void rebuild() { img = render (theme, open, seed, 3, pose); }

        void spawnParticle()
        {
            particles.push_back ({ x + (rnd.nextFloat() * 2.0f - 1.0f) * 34.0f, (float) getHeight() * 0.55f, 1.0f });
            if (particles.size() > 8) particles.erase (particles.begin());
        }

        int theme = 0;
        bool open = false, pose = false, started = false, walking = false;
        unsigned seed = 1, lastNotes = 0;
        int hitCount = 0, frame = 0, facing = 1;
        float x = 0.0f, targetX = 0.0f, idleTimer = 1.0f, nextGag = 1.5f, gagT = -1.0f, walkPhase = 0.0f, walkRot = 0.0f;
        float hitAge = 9.0f, hitStr = 0.7f, lvl = 0.0f, prevPeak = 0.0f, time = 0.0f, rot = 0.0f, bpm = 0.0f, shakeE = 0.0f;
        std::array<float, 56> bars {};
        std::vector<Particle> particles;
        juce::Image img;
        juce::Random rnd { 4242 };
    };

    // ------------------------------------------------------------------------------------------ the fly
    // A small winged eyeball. It flies about on its own, panics and bolts when the mouse pointer comes near, and if you
    // click on it you swat it: it dies and leaves a splatter that slowly fades. A new one arrives a few seconds later.
    // It never takes a click itself (the click goes through to whatever is underneath).
    class Flyer : public juce::Component, private juce::Timer
    {
    public:
        Flyer()
        {
            setInterceptsMouseClicks (false, false);
            setOpaque (false);
            startTimerHz (60);
            setTheme (0);
        }

        void setTheme (int i)
        {
            theme = juce::jlimit (0, kCount - 1, i);
            for (int f = 0; f < 2; ++f) frames[(size_t) f] = renderFrame (theme, f);
        }

        void timerCallback() override
        {
            auto* parent = getParentComponent();
            if (parent == nullptr || ! isVisible()) return;

            constexpr float dt = 1.0f / 60.0f;
            time += dt;
            const auto whole = parent->getLocalBounds().toFloat();
            const auto area = whole.reduced (18.0f);
            const auto mouse = parent->getLocalPoint (nullptr, juce::Desktop::getInstance().getMainMouseSource().getScreenPosition());
            const bool inWindow = whole.contains (mouse) && parent->isMouseOver (true);
            const bool down = juce::ModifierKeys::getCurrentModifiersRealtime().isLeftButtonDown();
            const bool clicked = down && ! wasDown;
            wasDown = down;

            ageSplats (dt);
            tickDrops (dt);

            if (dead)
            {
                deadT += dt;
                if (deadT > 8.0f) spawn (area);
                return;
            }
            if (! placed) spawn (area);

            const auto old = pos;
            const float dist = inWindow ? mouse.getDistanceFrom (pos) : 9999.0f;

            // ---- a swat: a click that lands on it
            if (clicked && inWindow && dist < 26.0f)
            {
                kill();
                return;
            }

            // ---- the mouse comes near: a moment of startle ("!"), then it bolts
            const float panicRadius = resting ? 80.0f : 150.0f;
            if (inWindow && dist < panicRadius)
            {
                if (! alarmed) { alarmed = true; reactT = 0.10f + rnd.nextFloat() * 0.16f; resting = false; }
            }
            else if (dist > panicRadius * 1.7f)
                alarmed = false;

            juce::Point<float> desired;
            float k = 0.04f;
            if (alarmed && reactT > 0.0f)                                       // frozen for a beat
            {
                reactT -= dt;
                desired = {};
                k = 0.5f;
            }
            else if (alarmed)                                                   // running for its life
            {
                fleeT -= dt;
                if (fleeT <= 0.0f)
                {
                    fleeT = 0.22f;
                    fleeTarget = pickEscape (area, mouse);
                }
                auto dir = fleeTarget - pos;
                const float len = juce::jmax (1.0f, dir.getDistanceFromOrigin());
                dir = dir / len;
                const juce::Point<float> side (-dir.y, dir.x);
                desired = dir * 470.0f + side * std::sin (time * 34.0f) * 140.0f;   // fast, zig-zagging
                k = 0.30f;
            }
            else if (resting)                                                    // perched somewhere, twitching
            {
                restT -= dt;
                desired = {};
                k = 0.2f;
                if (restT <= 0.0f) resting = false;
            }
            else                                                                 // wandering of its own accord
            {
                wanderT -= dt;
                if (wanderT <= 0.0f)
                {
                    if (rnd.nextFloat() < 0.14f) { resting = true; restT = 1.0f + rnd.nextFloat() * 1.8f; }
                    wanderT = 0.6f + rnd.nextFloat() * 1.8f;
                    wanderTarget = { area.getX() + rnd.nextFloat() * area.getWidth(), area.getY() + rnd.nextFloat() * area.getHeight() };
                }
                auto dir = wanderTarget - pos;
                const float len = juce::jmax (1.0f, dir.getDistanceFromOrigin());
                dir = dir / len;
                const juce::Point<float> side (-dir.y, dir.x);
                desired = dir * 95.0f + side * std::sin (time * 9.0f + phase) * 70.0f;    // a fly's loopy flight
                desired.y += std::sin (time * 15.0f) * 30.0f;
            }

            vel += (desired - vel) * k;
            pos += vel * dt;

            // bounce off the edges of the window
            if (pos.x < area.getX())      { pos.x = area.getX();      vel.x = std::abs (vel.x); }
            if (pos.x > area.getRight())  { pos.x = area.getRight();  vel.x = -std::abs (vel.x); }
            if (pos.y < area.getY())      { pos.y = area.getY();      vel.y = std::abs (vel.y); }
            if (pos.y > area.getBottom()) { pos.y = area.getBottom(); vel.y = -std::abs (vel.y); }

            if (std::abs (vel.x) > 12.0f) facing = vel.x > 0 ? 1 : -1;
            tilt = juce::jlimit (-0.5f, 0.5f, vel.x * (alarmed ? 0.0012f : 0.002f));
            const float flapHz = alarmed ? 36.0f : (resting ? 6.0f : 18.0f);
            flap = ((int) (time * flapHz)) % 2;
            panicShown = alarmed;

            const int r = 56;
            repaint (juce::Rectangle<int> ((int) old.x - r, (int) old.y - r, 2 * r, 2 * r)
                         .getUnion (juce::Rectangle<int> ((int) pos.x - r, (int) pos.y - r, 2 * r, 2 * r)));
        }

        void paint (juce::Graphics& g) override
        {
            for (const auto& sp : splats)
            {
                g.setOpacity (sp.alpha);
                g.drawImageAt (sp.img, (int) sp.pos.x - sp.img.getWidth() / 2, (int) sp.pos.y - sp.img.getHeight() / 2);
            }
            g.setOpacity (1.0f);

            for (const auto& d : drops)
            {
                g.setColour (d.bright ? juce::Colour (0xffe0243f) : juce::Colour (0xff9c1126));
                g.fillRect ((int) d.p.x, (int) d.p.y, 3, 3);
            }

            if (dead || ! placed) return;
            const auto& im = frames[(size_t) flap];
            const float cx = (float) im.getWidth() * 0.5f, cy = (float) im.getHeight() * 0.5f;
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImageTransformed (im, juce::AffineTransform::translation (-cx, -cy)
                                            .scaled ((float) facing, 1.0f)
                                            .rotated (tilt)
                                            .translated (pos.x, pos.y), false);

            if (panicShown && ((int) (time * 12.0f) % 2 == 0))                                  // "!" over its head
            {
                g.setColour (juce::Colour (0xffe0243f));
                Font::fill (g, Font::bitmap ("!"), (int) pos.x - 3, (int) pos.y - 36, 3);
            }
        }

    private:
        struct Splat { juce::Image img; juce::Point<float> pos; float age = 0.0f, alpha = 1.0f; };
        struct Drop  { juce::Point<float> p, v; float life; bool bright; };

        juce::Point<float> pickEscape (juce::Rectangle<float> area, juce::Point<float> mouse)
        {
            // eight places a good jump away; take the one furthest from the pointer
            juce::Point<float> best = pos;
            float bestScore = -1.0f;
            for (int i = 0; i < 8; ++i)
            {
                const float a = (float) i * juce::MathConstants<float>::twoPi / 8.0f + rnd.nextFloat() * 0.4f;
                juce::Point<float> c (pos.x + std::cos (a) * 340.0f, pos.y + std::sin (a) * 340.0f);
                c = { juce::jlimit (area.getX(), area.getRight(), c.x), juce::jlimit (area.getY(), area.getBottom(), c.y) };
                const float score = c.getDistanceFrom (mouse) + rnd.nextFloat() * 40.0f;
                if (score > bestScore) { bestScore = score; best = c; }
            }
            return best;
        }

        void spawn (juce::Rectangle<float> area)
        {
            dead = false; placed = true; alarmed = false; resting = false;
            const int edge = rnd.nextInt (4);                                    // it flies in from a random edge
            pos = edge == 0 ? juce::Point<float> (area.getX(), area.getY() + rnd.nextFloat() * area.getHeight())
                : edge == 1 ? juce::Point<float> (area.getRight(), area.getY() + rnd.nextFloat() * area.getHeight())
                : edge == 2 ? juce::Point<float> (area.getX() + rnd.nextFloat() * area.getWidth(), area.getY())
                            : juce::Point<float> (area.getX() + rnd.nextFloat() * area.getWidth(), area.getBottom());
            vel = {};
            wanderT = 0.0f;
            phase = rnd.nextFloat() * 6.0f;
            repaint();
        }

        void kill()
        {
            dead = true; deadT = 0.0f;
            // the splatter: a dark centre, bright rim, streaks and flung drops, in pixels
            const int scale = 3, cells = 22;
            Splat sp;
            sp.img = juce::Image (juce::Image::ARGB, cells * scale, cells * scale, true);
            juce::Graphics sg (sp.img);
            auto cell = [&] (int x, int y, juce::uint32 col) { sg.setColour (juce::Colour (col)); sg.fillRect (x * scale, y * scale, scale, scale); };
            const float c = (float) cells * 0.5f;
            for (int y = 0; y < cells; ++y)
                for (int x = 0; x < cells; ++x)
                {
                    const float d = std::hypot ((float) x - c, (float) y - c);
                    const float wob = 4.2f + std::sin ((float) x * 1.7f + (float) y * 0.9f) * 1.3f;
                    if (d < wob) cell (x, y, d < wob - 1.6f ? 0xff9c1126 : 0xffe0243f);
                }
            for (int i = 0; i < 12; ++i)                                           // streaks and flecks flung outward
            {
                const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
                const int len = 3 + rnd.nextInt (6);
                for (int s = 5; s < 5 + len; ++s)
                {
                    const int x = (int) std::lround (c + std::cos (a) * (float) s), y = (int) std::lround (c + std::sin (a) * (float) s);
                    if (x >= 0 && y >= 0 && x < cells && y < cells)
                        cell (x, y, (s - 5) < len - 2 ? 0xffe0243f : 0xff9c1126);
                }
            }
            sp.pos = pos;
            splats.push_back (std::move (sp));
            if (splats.size() > 6) splats.erase (splats.begin());

            for (int i = 0; i < 14; ++i)                                           // drops that fly off and fall
            {
                const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, sp2 = 60.0f + rnd.nextFloat() * 190.0f;
                drops.push_back ({ pos, { std::cos (a) * sp2, std::sin (a) * sp2 - 60.0f }, 0.35f + rnd.nextFloat() * 0.3f, rnd.nextBool() });
            }
            repaint();
        }

        void tickDrops (float dt)
        {
            if (drops.empty()) return;
            for (auto& d : drops) { d.p += d.v * dt; d.v.y += 520.0f * dt; d.life -= dt; }
            drops.erase (std::remove_if (drops.begin(), drops.end(), [] (const Drop& d) { return d.life <= 0.0f; }), drops.end());
            repaint();
        }

        void ageSplats (float dt)
        {
            bool changed = false;
            for (auto& sp : splats)
            {
                sp.age += dt;
                const float a = sp.age < 30.0f ? 1.0f : juce::jmax (0.0f, 1.0f - (sp.age - 30.0f) / 8.0f);     // stays 30 s, then fades
                const float q = std::round (a * 16.0f) / 16.0f;
                if (q != sp.alpha) { sp.alpha = q; changed = true; }
            }
            const auto before = splats.size();
            splats.erase (std::remove_if (splats.begin(), splats.end(), [] (const Splat& sp) { return sp.age > 38.0f; }), splats.end());
            if (changed || splats.size() != before) repaint();
        }

        // 16 x 16 pixels cut from the middle of a 28 x 28 grid, drawn at 2x
        static juce::Image renderFrame (int which, int frame)
        {
            const auto& t = kThemes[(size_t) which];
            const juce::uint32 wing = t.accent, nn = t.neon;
            Sprite g;
            if (frame == 0)                                                                // wings up
            {
                g.tri (10, 14, 3, 5, 9, 10, wing);  g.tri (18, 14, 25, 5, 19, 10, wing);
                g.tri (10, 15, 5, 11, 9, 11, wing); g.tri (18, 15, 23, 11, 19, 11, wing);
            }
            else                                                                           // wings down
            {
                g.tri (10, 15, 3, 22, 9, 18, wing); g.tri (18, 15, 25, 22, 19, 18, wing);
                g.tri (10, 14, 4, 16, 9, 12, wing); g.tri (18, 14, 24, 16, 19, 12, wing);
            }
            g.disc (14, 15, 4, kPaper);
            g.px (12, 10, kPaper); g.px (16, 10, kPaper);                                  // two little horns
            g.line (14, 19, 15, 22, kPaper);                                               // a tail
            Sprite o = g.outlined (kInk);
            o.disc (14, 15, 2, nn);                                                        // the neon iris
            o.px (14, 15, kInk); o.px (15, 15, kInk);
            o.line (11, 18, 17, 18, kInk);                                                 // a tiny grin
            o.px (12, 19, kPaper); o.px (14, 19, kPaper); o.px (16, 19, kPaper);

            constexpr int x0 = 6, y0 = 6, cells = 16, scale = 2, pad = 6;
            juce::Image img (juce::Image::ARGB, cells * scale + 2 * pad, cells * scale + 2 * pad, true);
            juce::Graphics gr (img);
            const juce::Colour neon (nn);
            for (int pass = 0; pass < 4; ++pass)
                for (int y = 0; y < cells; ++y)
                    for (int x = 0; x < cells; ++x)
                    {
                        const auto c = o.c[y0 + y][x0 + x];
                        if (c == 0) continue;
                        const bool isNeon = juce::Colour (c) == neon;
                        if (pass == 0 && ! isNeon)      { gr.setColour (juce::Colour (c)); gr.fillRect (pad + x * scale, pad + y * scale, scale, scale); }
                        else if (pass == 1 && isNeon)   { gr.setColour (neon.withAlpha (0.12f)); gr.fillRect (pad + x * scale - 4, pad + y * scale - 4, scale + 8, scale + 8); }
                        else if (pass == 2 && isNeon)   { gr.setColour (neon.withAlpha (0.25f)); gr.fillRect (pad + x * scale - 2, pad + y * scale - 2, scale + 4, scale + 4); }
                        else if (pass == 3 && isNeon)   { gr.setColour (neon); gr.fillRect (pad + x * scale, pad + y * scale, scale, scale); }
                    }
            return img;
        }

        int theme = 0, facing = 1, flap = 0;
        bool placed = false, dead = false, alarmed = false, resting = false, wasDown = false, panicShown = false;
        float time = 0.0f, tilt = 0.0f, deadT = 0.0f, reactT = 0.0f, fleeT = 0.0f, wanderT = 0.0f, restT = 0.0f, phase = 0.0f;
        juce::Point<float> pos, vel, wanderTarget, fleeTarget;
        std::array<juce::Image, 2> frames;
        std::vector<Splat> splats;
        std::vector<Drop> drops;
        juce::Random rnd { 777 };
    };

    // ------------------------------------------------------------------------------------------ the picker (opens from THEME)
    class MonsterOverlay : public juce::Component
    {
    public:
        std::function<void (int)> onPick;
        std::function<void (bool)> onFlyer;
        std::function<void()> onClose;

        MonsterOverlay()
        {
            for (int i = 0; i < kCount; ++i)
                images[(size_t) i] = render (i, false, 1u, 2);
        }

        void resized() override
        {
            panelBounds = juce::Rectangle<int> (704, 410).withCentre (getLocalBounds().getCentre());
            auto area = panelBounds.reduced (24, 20);
            area.removeFromTop (40);
            auto bottom = area.removeFromBottom (34);
            flyerBox = bottom.removeFromLeft (168).withHeight (24).withY (bottom.getY() + 6);
            bottom.removeFromLeft (12);
            shakeBox = bottom.removeFromLeft (168).withHeight (24).withY (bottom.getY() + 6);

            const int gap = 12, tw = (area.getWidth() - 5 * gap) / 6, th = (area.getHeight() - 2 * 16 - 14) / 2;
            for (int row = 0; row < 2; ++row)
            {
                const int y = area.getY() + row * (16 + th + 14);
                labels[(size_t) row] = juce::Rectangle<int> (area.getX(), y, 200, 14);
                for (int k = 0; k < 6; ++k)
                    tiles[(size_t) (row * 6 + k)] = juce::Rectangle<int> (area.getX() + k * (tw + gap), y + 16, tw, th);
            }
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colours::black.withAlpha (0.6f));

            g.setColour (TE::bg);
            g.fillRect (panelBounds);
            g.setColour (TE::ink);
            g.drawRect (panelBounds, 3);

            Font::draw (g, "PICK YOUR CHARACTER", panelBounds.getX() + 24, panelBounds.getY() + 20, 3, TE::ink);
            g.setColour (TE::grey);
            g.setFont (TE::mono (10.0f, true));
            g.drawText ("DARK / MONSTERS", labels[0], juce::Justification::centredLeft, false);
            g.drawText ("LIGHT / CUTE AND COOL", labels[1], juce::Justification::centredLeft, false);

            for (int i = 0; i < kCount; ++i)
            {
                const auto& th = kThemes[(size_t) i];
                const bool on = i == TE::monster;
                const auto r = tiles[(size_t) i];
                const juce::Colour ink (th.ink), accent (th.accent), neon (th.neon);
                const juce::Colour tileBg = th.light ? juce::Colour (th.bg).interpolatedWith (juce::Colours::white, 0.5f) : juce::Colour (0xff17151b);

                g.saveState();
                g.addTransform (juce::AffineTransform::rotation ((i % 2 ? 0.02f : -0.02f), (float) r.getCentreX(), (float) r.getCentreY()));
                if (on)                                                                         // the neon glow round the chosen one
                    for (int k = 3; k >= 1; --k)
                    {
                        g.setColour (neon.withAlpha (0.12f * (float) (4 - k)));
                        g.drawRect (r.expanded (2 + k * 3), 3);
                    }
                g.setColour (on ? accent : tileBg);
                g.fillRect (r);
                g.setColour (on ? neon : (th.light ? ink : juce::Colour (kPaper)));
                g.drawRect (r, 2);
                g.setColour (TE::ink.withAlpha (0.5f));                                         // a strip of tape
                g.fillRect (r.getCentreX() - 15, r.getY() - 6, 30, 10);

                const auto& im = images[(size_t) i];
                g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
                g.drawImageAt (im, r.getCentreX() - im.getWidth() / 2, r.getY() + 2);
                const juce::Colour nameCol = on ? (accent.getPerceivedBrightness() > 0.55f ? juce::Colour (kInk) : juce::Colour (kPaper))
                                                : (th.light ? ink : juce::Colour (kPaper));
                Font::draw (g, th.name, r.getCentreX() - Font::width (th.name, 2) / 2, r.getBottom() - 19, 2, nameCol);
                g.restoreState();
            }

            auto sw = [&] (juce::Rectangle<int> box, const char* on, const char* off, bool state)
            {
                g.setColour (state ? TE::ink : TE::key);
                g.fillRect (box);
                g.setColour (TE::ink);
                g.drawRect (box, 2);
                Font::draw (g, state ? on : off, box.getX() + 10, box.getCentreY() - 7, 2, state ? TE::bg : TE::ink);
            };
            sw (flyerBox, "FLY: ON", "FLY: OFF", TE::flyer);
            sw (shakeBox, "SHAKE: ON", "SHAKE: OFF", TE::shake);

            g.setColour (TE::grey);
            g.setFont (TE::mono (10.0f, true));
            g.drawText ("CLICK A CHARACTER. CLICK OUTSIDE TO CLOSE.", panelBounds.withTrimmedTop (panelBounds.getHeight() - 36).withTrimmedLeft (380).withTrimmedBottom (6).withTrimmedRight (20), juce::Justification::centredRight, false);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (flyerBox.contains (e.getPosition()))
            {
                TE::flyer = ! TE::flyer;
                if (onFlyer) onFlyer (TE::flyer);
                repaint();
                return;
            }
            if (shakeBox.contains (e.getPosition()))
            {
                TE::shake = ! TE::shake;
                if (onFlyer) onFlyer (TE::flyer);              // (saves the settings)
                repaint();
                return;
            }
            for (int i = 0; i < kCount; ++i)
                if (tiles[(size_t) i].contains (e.getPosition()))
                {
                    if (onPick) onPick (i);
                    repaint();
                    return;
                }
            if (! panelBounds.contains (e.getPosition()) && onClose)
                onClose();
        }

    private:
        std::array<juce::Image, kCount> images;
        std::array<juce::Rectangle<int>, kCount> tiles {};
        std::array<juce::Rectangle<int>, 2> labels {};
        juce::Rectangle<int> panelBounds, flyerBox, shakeBox;
    };
}
