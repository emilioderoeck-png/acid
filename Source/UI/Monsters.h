#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"
#include "TELookAndFeel.h"
#include "PixelFont.h"
#include "Critters.h"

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
        bool eye[N][N] {};                          // the pixels that are eyes: they light up with the sound (see render)

        // marks the pixels of one or two colours inside a box as eyes
        void markEye (int x0, int y0, int x1, int y1, juce::uint32 c1, juce::uint32 c2 = 0)
        {
            for (int y = juce::jmax (0, y0); y <= juce::jmin (N - 1, y1); ++y)
                for (int x = juce::jmax (0, x0); x <= juce::jmin (N - 1, x1); ++x)
                    if (c[y][x] != 0 && (c[y][x] == c1 || (c2 != 0 && c[y][x] == c2))) eye[y][x] = true;
        }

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
            o.markEye (7, 9, 13, 15, kPaper); o.markEye (16, 10, 20, 14, kPaper, nn);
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
            for (auto& e : eyes) { o.px (e[0], e[1] - 1, kInk); o.px (e[0], e[1], nn); o.eye[e[1]][e[0]] = true; }       // angry neon eyes
            for (int x = 9; x <= 19; ++x) { o.px (x, 14 + (x % 2), kInk); o.px (x, 13 + (x % 2), a); }
        }
        o.px (22, 17, a); o.px (21, 17, gy); o.rect (9, 23, 19, 23, a); o.line (19, 26, 23, 27, a);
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
        o.markEye (3, 0, 9, 6, kPaper, nn); o.markEye (19, 0, 25, 5, kPaper, nn);
        o.px (4, 14, a); o.px (24, 14, a);
        return o;
    }

    // a mix of two ARGB colours, for lighter and darker tints
    inline juce::uint32 mixc (juce::uint32 a, juce::uint32 b, float t)
    {
        auto ch = [&] (int sh) { return (juce::uint32) juce::jlimit (0, 255, (int) std::lround ((float) ((a >> sh) & 255u) * (1.0f - t) + (float) ((b >> sh) & 255u) * t)); };
        return 0xff000000u | (ch (16) << 16) | (ch (8) << 8) | ch (0);
    }

    // RAZOR: a cyberpunk tiger. A magenta mohawk, a wraparound visor with glowing slits for eyes, a chrome jaw plate with
    // a status light, a scar, and a black high-collar jacket with neon trim. The second picture runs a scan line across
    // the visor and flips the lights.
    inline Sprite ori (const Theme& t, bool pose)
    {
        const juce::uint32 fur = 0xffff8a1c, furD = 0xffd9620c, cream = 0xfff7e6c4, chrome = 0xffb9c4d0, chromeD = 0xff6a7686,
                           jacket = 0xff15131f, jacketL = 0xff2e2a48, visor = 0xff0b0a18, a = t.accent, nn = t.neon;
        Sprite g;
        g.tri (5, 10, 5, 4, 11, 7, fur); g.tri (23, 10, 23, 4, 17, 7, fur);                         // ears
        g.tri (11, 6, 12, 2, 13, 6, a); g.tri (13, 6, 14, 1, 15, 6, a); g.tri (15, 6, 16, 2, 17, 6, a);   // the mohawk
        g.disc (14, 13, 8, fur);                                                                    // head
        g.ell (14, 18, 4.6f, 2.8f, cream);                                                          // muzzle
        g.rect (7, 21, 21, 27, jacket);                                                             // jacket
        g.rect (6, 19, 9, 22, jacket); g.rect (19, 19, 22, 22, jacket);                             // the high collar
        g.rect (3, 22, 6, 27, jacket); g.rect (22, 22, 25, 27, chromeD);                            // arms: one of them is chrome
        g.rect (3, 27, 6, 27, cream); g.rect (22, 27, 25, 27, chrome);
        g.line (21, 26, 26, 24, fur); g.line (22, 27, 27, 25, furD); g.line (26, 24, 27, 20, fur);   // the striped tail
        Sprite o = g.outlined (kInk);
        o.tri (6, 9, 6, 6, 9, 7, nn); o.tri (22, 9, 22, 6, 19, 7, nn);                              // neon inner ears
        o.line (10, 7, 11, 9, kInk); o.line (18, 7, 17, 9, kInk); o.line (14, 7, 14, 8, kInk);       // forehead stripes
        o.line (5, 14, 7, 14, kInk); o.line (5, 17, 7, 16, kInk); o.line (23, 14, 21, 14, kInk); o.line (23, 17, 21, 16, kInk);
        o.line (8, 15, 10, 18, cream);                                                              // a scar
        // the visor
        o.rect (5, 10, 23, 12, visor); o.px (5, 10, a); o.px (23, 10, a); o.px (5, 12, a); o.px (23, 12, a);
        for (int x = 8; x <= 11; ++x) { o.px (x, 11, nn); o.eye[11][x] = true; }                    // glowing slit eyes
        for (int x = 17; x <= 20; ++x) { o.px (x, 11, nn); o.eye[11][x] = true; }
        if (pose) { o.px (14, 10, a); o.px (14, 11, a); o.px (14, 12, a); o.px (12, 11, nn); o.px (16, 11, nn); }
        else      { o.px (9, 10, jacketL); o.px (19, 10, jacketL); o.px (13, 12, jacketL); o.px (15, 12, jacketL); }
        // the face below
        o.px (14, 16, a); o.px (13, 16, a); o.px (15, 16, a);                                       // a pink nose
        o.line (12, 19, 13, 20, kInk); o.line (16, 19, 15, 20, kInk); o.px (14, 20, kInk);
        o.px (13, 21, kPaper); o.px (15, 21, kPaper);                                               // little fangs
        o.rect (18, 17, 21, 20, chrome); o.rect (18, 17, 21, 17, chromeD); o.px (20, 18, pose ? a : nn);   // the jaw plate and its light
        // the jacket
        o.line (14, 22, 14, 27, nn);                                                                // a neon zip
        o.rect (7, 20, 9, 20, a); o.rect (19, 20, 21, 20, a);                                       // collar trim
        o.rect (3, 22, 6, 22, chrome); o.rect (3, 23, 3, 26, a);                                    // a shoulder plate and a stripe
        o.px (10, 24, pose ? nn : a); o.px (11, 25, pose ? a : nn);                                 // lights on the chest
        o.px (23, 23, nn); o.px (23, 25, nn);                                                       // the chrome arm's joints
        return o;
    }

    // AGENT: a black-and-white cat who is a special agent: a black suit, white shirt, red tie, shades, an earpiece and a
    // pistol. The second picture slides the shades up for a look, and fires a flash.
    inline Sprite shade (const Theme& t, bool pose)
    {
        const juce::uint32 fur = 0xfff4f4f4, furD = 0xffd2d2da, suit = 0xff17171d, grey = 0xffb9b9c4, red = 0xffd01f2e,
                           metal = 0xff4a4a56, lens = 0xff0c0c12, nn = t.neon;
        Sprite g;
        g.tri (5, 10, 6, 1, 12, 6, suit); g.tri (23, 10, 22, 1, 16, 6, suit);                       // black ears
        g.disc (14, 10, 6.6f, fur);                                                                 // head
        g.ell (14, 6.0f, 6.0f, 2.2f, suit);                                                         // a black cap of fur
        g.rect (7, 16, 21, 24, suit);                                                               // jacket
        g.rect (3, 17, 6, 25, suit); g.rect (22, 17, 24, 20, suit);                                 // arms
        g.rect (9, 25, 13, 27, suit); g.rect (15, 25, 19, 27, suit);                                // trousers
        g.rect (3, 26, 5, 27, fur);                                                                 // a paw
        g.rect (22, 21, 24, 22, fur);                                                               // the gun paw
        g.line (20, 26, 24, 27, suit); g.line (24, 27, 26, 24, suit); g.line (25, 27, 27, 24, suit);   // the tail, curling out behind
        Sprite o = g.outlined (kInk);
        o.tri (7, 9, 7, 5, 10, 7, red); o.tri (21, 9, 21, 5, 18, 7, red);                           // red inner ears
        o.tri (11, 16, 17, 16, 14, 22, fur);                                                        // the white shirt
        o.tri (7, 16, 11, 16, 9, 22, grey); o.tri (21, 16, 17, 16, 19, 22, grey);                   // lapels
        o.tri (13, 16, 15, 16, 14, 17, red); o.line (14, 17, 14, 21, red); o.px (13, 21, red); o.px (15, 21, red);   // a red tie
        o.px (18, 19, fur); o.px (19, 19, fur);                                                     // a pocket square
        o.rect (8, 27, 13, 27, fur); o.rect (15, 27, 20, 27, fur);                                  // shoes
        o.px (14, 12, red);                                                                         // a red nose
        o.line (12, 14, 14, 14, kInk); o.line (14, 14, 16, 14, kInk); o.px (13, 13, kInk); o.px (15, 13, kInk);   // the cat's mouth
        o.line (2, 11, 6, 12, kInk); o.line (2, 14, 6, 13, kInk); o.line (26, 11, 22, 12, kInk); o.line (26, 14, 22, 13, kInk);   // whiskers
        o.px (8, 12, red); o.line (7, 13, 7, 15, furD);                                             // the earpiece and its wire
        // the pistol, held out to the right
        o.rect (24, 20, 27, 21, metal); o.rect (24, 22, 25, 23, metal); o.px (27, 20, kInk);
        if (! pose)
        {
            o.rect (8, 8, 12, 10, lens); o.rect (16, 8, 20, 10, lens); o.rect (13, 8, 15, 8, lens);    // sunglasses
            o.px (9, 8, nn); o.px (17, 8, nn); o.px (10, 9, 0xff3a3a48); o.px (18, 9, 0xff3a3a48);   // a red glint on each lens
            o.eye[8][9] = o.eye[8][17] = true; o.eye[9][11] = o.eye[9][19] = true;
        }
        else
        {
            o.rect (8, 4, 12, 5, lens); o.rect (16, 4, 20, 5, lens); o.rect (13, 4, 15, 4, lens);      // shades pushed up
            o.rect (9, 9, 11, 10, kInk); o.rect (17, 9, 19, 10, kInk);                                 // looking over the top
            o.px (10, 9, nn); o.px (18, 9, nn); o.eye[9][10] = o.eye[9][18] = true;
            o.px (27, 20, nn); o.px (27, 19, nn); o.px (27, 22, nn);                                   // muzzle flash
        }
        return o;
    }

    // LUNA: a biker bunny. Standing she has goggles pushed up, a bandana and a studded leather jacket; `ride` puts her on
    // a little chopper (`pose` then turns the wheels over).
    inline Sprite luna (const Theme& t, bool pose, bool ride)
    {
        const juce::uint32 wh = 0xfffdfcf8, pk = 0xffffb3c7, jk = 0xff2b2b36, jl = 0xff4a4a62, met = 0xffd8d8e8, a = t.accent, nn = t.neon;
        if (! ride)
        {
            Sprite g;
            g.ell (10, 5, 2, 5, wh); g.ell (18, 5, 2, 5, wh);                                        // ears
            g.disc (14, 13, 6, wh);                                                                  // head
            g.rect (8, 19, 20, 26, jk); g.rect (6, 20, 7, 25, jk); g.rect (21, 20, 22, 25, jk);      // jacket and sleeves
            g.rect (9, 27, 12, 27, jk); g.rect (16, 27, 19, 27, jk);                                 // boots
            Sprite o = g.outlined (kInk);
            o.rect (10, 2, 10, 6, pk); o.rect (18, 2, 18, 6, pk);                                    // inner ears
            o.px (9, 6, nn);                                                                         // an ear stud
            o.tri (8, 19, 13, 19, 10, 23, jl); o.tri (20, 19, 15, 19, 18, 23, jl);                   // lapels
            o.rect (14, 19, 14, 26, a);                                                              // zipper
            o.px (10, 22, met); o.px (18, 22, met); o.px (11, 25, met); o.px (17, 25, met);          // studs
            o.rect (10, 18, 18, 18, a);                                                              // bandana
            o.rect (6, 26, 7, 26, wh); o.rect (21, 26, 22, 26, wh);                                  // hands
            o.rect (9, 8, 19, 8, kInk);                                                              // goggle strap
            o.disc (11, 9, 2, kInk); o.disc (17, 9, 2, kInk); o.px (11, 9, nn); o.px (17, 9, nn);    // lenses, pushed up
            o.eye[9][11] = o.eye[9][17] = true;
            o.rect (9, 12, 12, 12, kInk); o.rect (16, 12, 19, 12, kInk);                             // half-lidded eyes
            if (pose) o.line (9, 13, 12, 13, kInk); else o.rect (10, 13, 11, 14, kInk);              // (a wink)
            o.rect (17, 13, 18, 14, kInk);
            o.px (14, 15, pk);
            o.px (13, 16, kInk); o.px (14, 17, kInk); o.px (15, 17, kInk); o.px (16, 16, kInk);      // a smirk
            return o;
        }

        // on the bike, facing right
        Sprite g;
        const juce::uint32 tyre = 0xff222230;
        auto wheel = [&g, tyre, met, pose] (int cx, int cy)
        {
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                {
                    const float d = std::hypot ((float) (x - cx), (float) (y - cy));
                    if (d <= 4.4f && d >= 2.7f) g.c[y][x] = tyre;
                }
            g.disc ((float) cx, (float) cy, 1.0f, met);
            if (pose) { g.line (cx - 2, cy - 2, cx + 2, cy + 2, met); g.line (cx - 2, cy + 2, cx + 2, cy - 2, met); }
            else      { g.line (cx - 2, cy, cx + 2, cy, met);         g.line (cx, cy - 2, cx, cy + 2, met); }
        };
        wheel (6, 22); wheel (22, 22);
        g.line (6, 22, 12, 19, 0xff8a8a98);                                                           // swing arm
        g.rect (11, 19, 16, 22, 0xff6a6a78);                                                          // engine
        g.ell (15, 16, 4, 2, a);                                                                      // fuel tank
        g.rect (8, 16, 12, 17, kInk);                                                                 // seat
        g.line (22, 22, 19, 14, met); g.line (19, 14, 17, 13, met);                                   // fork and handlebar
        g.line (5, 23, 1, 24, 0xff8a8a98);                                                            // exhaust
        g.rect (12, 24, 13, 24, kInk);
        g.disc (13, 9, 4, wh);                                                                        // her head, leaning in
        g.line (10, 6, 3, 5, wh); g.line (11, 7, 4, 7, wh);                                           // ears streaming back
        g.rect (9, 12, 14, 16, jk);                                                                   // jacket
        g.line (14, 13, 18, 14, jk);                                                                  // arm to the handlebar
        g.tri (9, 12, 3, 11, 5, 15, a);                                                               // bandana tail streaming back
        Sprite o = g.outlined (kInk);
        o.disc (23, 17, 1, nn);                                                                       // neon headlight
        o.rect (14, 8, 16, 9, kInk); o.px (15, 9, nn); o.eye[9][15] = true;                           // goggles on, neon lens
        o.px (17, 10, pk);
        o.line (7, 25, 3, 27, 0xffb8b8c8);                                                            // exhaust smoke hint
        return o;
    }

    // The three giants as small icons (the big versions swim about behind the window, see Giants.h)
    inline Sprite kraken (const Theme& t, bool pose)
    {
        const juce::uint32 body = 0xff2d5fe0, hi = 0xffffc83a, a = t.accent, nn = t.neon;
        Sprite g;
        g.ell (14, 8, 5, 7, body);                                                                  // the mantle
        g.tri (14, 0, 6, 8, 14, 7, body); g.tri (14, 0, 22, 8, 14, 7, body);                        // fins
        g.disc (14, 16, 5, body);                                                                   // head
        for (int k = 0; k < 6; ++k)                                                                 // arms
        {
            const int bx = 9 + k * 2, sway = pose ? ((k % 2) ? 2 : -2) : ((k % 2) ? -2 : 2);
            g.line (bx, 19, bx + sway / 2, 23, body); g.line (bx + sway / 2, 23, bx + sway, 27, body);
        }
        Sprite o = g.outlined (kInk);
        o.rect (10, 15, 12, 17, kPaper); o.rect (16, 15, 18, 17, kPaper);                           // eyes
        o.px (11, 16, nn); o.px (17, 16, nn); o.px (12, 16, kInk); o.px (18, 16, kInk);
        o.markEye (9, 14, 19, 18, kPaper, nn);
        o.px (12, 5, hi); o.px (15, 8, hi); o.px (13, 11, hi); o.px (16, 4, a);                     // spots
        return o;
    }

    inline Sprite megalodon (const Theme& t, bool pose)
    {
        const juce::uint32 body = 0xff6a3cc0, belly = 0xffd9c8ff, tooth = 0xfff3ecff, a = t.accent, nn = t.neon;
        Sprite g;
        g.ell (13, 14, 12, 6, body);                                                                // the body
        g.tri (24, 12, 27, 14, 22, 16, body);                                                       // snout
        g.tri (2, 14, 0, 6, 6, 12, body); g.tri (2, 14, 0, 22, 6, 16, body);                        // tail flukes
        g.tri (12, 8, 17, 8, 14, 0, body);                                                          // dorsal fin
        g.tri (11, 18, 16, 18, 9, 25, body);                                                        // pectoral fin
        const int open = pose ? 3 : 1;
        g.tri (21, 15, 27, 15 + open, 18, 18 + open, 0xff22103e);                                   // the open mouth
        Sprite o = g.outlined (kInk);
        for (int x = 8; x <= 22; ++x) if (o.c[16][x] == body) o.c[16][x] = belly;                   // the pale belly
        for (int x = 20; x <= 25; x += 2) { o.px (x, 15, tooth); o.px (x, 17 + open, tooth); }      // teeth
        o.rect (18, 11, 21, 12, nn); o.px (22, 10, nn);                                             // a blade of an eye
        o.markEye (17, 9, 23, 13, nn);
        o.px (14, 13, a); o.px (15, 15, a); o.px (16, 13, a);                                       // glowing gill marks
        return o;
    }

    inline Sprite serpent (const Theme& t, bool pose)
    {
        const juce::uint32 body = 0xff2faa4a, hi = 0xffff5a4a, a = t.accent, nn = t.neon;
        Sprite g;
        const int w = pose ? 1 : -1;
        const int pts[8][2] { { 6, 24 }, { 5 + w, 19 }, { 8, 15 }, { 12, 14 }, { 17, 16 }, { 19, 20 }, { 16 + w, 24 }, { 22, 25 } };
        for (int i = 0; i < 7; ++i) { g.line (pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], body); g.line (pts[i][0], pts[i][1] + 1, pts[i + 1][0], pts[i + 1][1] + 1, body); }
        g.disc (20, 9, 5, body);                                                                    // the head
        g.tri (22, 8, 27, 10, 22, 12, body);                                                        // snout
        g.tri (21, 12, 27, 12 + (pose ? 3 : 1), 20, 14, body);                                      // jaw
        g.tri (15, 5, 17, 1, 18, 5, a); g.tri (19, 3, 22, 0, 22, 4, a);                             // frill
        Sprite o = g.outlined (kInk);
        o.disc (21, 8, 1, nn);                                                                      // the eye
        o.markEye (19, 6, 23, 10, nn);
        o.px (24, 11, hi); o.px (26, 11, hi); o.px (23, 12, hi);                                    // teeth
        for (int i = 0; i < 7; i += 2) o.px (pts[i][0], pts[i][1] - 1, hi);                         // belly marks
        o.px (5, 4, nn); o.px (6, 5, nn);                                                           // the lure's light
        return o;
    }

    // `pose` is the second picture of each creature's idle gag (a blink, a glance, the channel flip); MAW yawns with `open`
    inline Sprite build (int which, bool open, unsigned seed, bool pose = false, bool ride = false)
    {
        const auto& t = kThemes[(size_t) juce::jlimit (0, kCount - 1, which)];
        switch (which)
        {
            case 0:  return skrim (t, pose);
            case 1:  return staticTv (t, seed, pose);
            case 2:  return maw (t, open);
            case 3:  return ori (t, pose);
            case 4:  return shade (t, pose);
            case 5:  return luna (t, pose, ride);
            case 6:  return kraken (t, pose);
            case 7:  return megalodon (t, pose);
            default: return serpent (t, pose);
        }
    }

    // A sprite as an image, with its neon glowing. The light sits BEHIND the creature: a blocky halo in rings round the
    // silhouette that grows with the sound. On the face itself only the eyes burn and the cells beside them take a tint;
    // outlines, teeth and pupils are never painted over, so the face stays the face at full level.
    constexpr int kPad = 12;
    inline juce::Image render (int which, bool open, unsigned seed, int scale, bool pose = false, bool ride = false, float glow = 0.0f)
    {
        const auto sprite = build (which, open, seed, pose, ride);
        const juce::uint32 nn = kThemes[(size_t) juce::jlimit (0, kCount - 1, which)].neon;
        const juce::Colour neon (nn);
        const int size = N * scale + 2 * kPad, m = kPad / scale;                       // m: cells of margin round the grid
        juce::Image img (juce::Image::ARGB, size, size, true);
        juce::Graphics g (img);

        std::vector<juce::Point<int>> eyes, lamps;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
                if (sprite.eye[y][x]) eyes.push_back ({ x, y });
                else if (sprite.c[y][x] == nn) lamps.push_back ({ x, y });
        auto nearest = [] (const std::vector<juce::Point<int>>& v, int x, int y)
        {
            int best = 9999;
            for (const auto& p : v) best = juce::jmin (best, (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y));
            return std::sqrt ((float) best);
        };
        auto dark = [] (juce::uint32 c) { return ((c >> 16) & 255) + ((c >> 8) & 255) + (c & 255) < 150; };

        const float reach = 3.0f + 5.0f * glow;                                         // how far the halo gets, in cells
        for (int y = -m; y < N + m; ++y)
            for (int x = -m; x < N + m; ++x)
            {
                const bool in = x >= 0 && y >= 0 && x < N && y < N;
                const juce::uint32 c = in ? sprite.c[y][x] : 0;
                const auto cell = juce::Rectangle<int> (kPad + x * scale, kPad + y * scale, scale, scale);
                const float de = nearest (eyes, x, y);
                if (c == 0)                                                             // the air: the halo, in three hard rings
                {
                    float a = nearest (lamps, x, y) < 1.6f ? 0.20f : 0.0f;
                    if (de < 1.6f) a = juce::jmax (a, 0.22f);
                    if (glow > 0.0f && de < reach) a = juce::jmax (a, glow * (de < reach * 0.55f ? 0.50f : (de < reach * 0.8f ? 0.30f : 0.15f)));
                    if (a <= 0.0f) continue;
                    g.setColour (neon.withAlpha (a));
                    g.fillRect (cell);
                    continue;
                }
                juce::Colour col (c);
                if (in && sprite.eye[y][x] && glow > 0.0f)
                    col = c == nn ? neon.interpolatedWith (juce::Colours::white, 0.75f * glow)                    // what was neon goes white-hot
                        : dark (c) ? col : col.interpolatedWith (neon.withMultipliedBrightness (0.85f), 0.80f * glow);   // the white of the eye fills with colour
                else if (glow > 0.0f && ! dark (c) && de < 2.3f)
                    col = col.interpolatedWith (neon, glow * (de < 1.5f ? 0.34f : 0.16f));                        // light on the skin right beside it
                g.setColour (col);
                g.fillRect (cell);
            }
        return img;
    }

    // ------------------------------------------------------------------------------------------ the logo: a neon sign
    // ACID and a small raised 2, as glowing tubes on a dark plate: blocky halos like the critters' eyes, a hot core in
    // every block, a thin tube frame and four bolts. Now and then one letter flickers; the glow follows the sound.
    inline void drawNeonLogo (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour neon, juce::Colour accent, float time, float level, float alpha = 1.0f)
    {
        const int sc = 3;
        const int textW = Font::width ("ACID", sc), twoW = Font::width ("2", 2);
        const int padX = 11, padY = 8;
        const int w = padX + textW + 5 + twoW + padX, h = 7 * sc + 2 * padY;
        const auto box = juce::Rectangle<int> (w, h).withCentre (area.getCentre()).withX (area.getX() + 4);
        const float live = 0.7f + 0.3f * juce::jmin (1.0f, level * 1.6f);

        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-0.02f, (float) box.getCentreX(), (float) box.getCentreY()));

        g.setColour (juce::Colour (0xff0b0a12).withAlpha (alpha));                                  // the plate
        g.fillRect (box);
        g.setColour (juce::Colour (kPaper).withAlpha (0.55f * alpha));
        g.drawRect (box, 2);
        for (int k = 0; k < 4; ++k)                                                                 // bolts
            g.fillRect ((k & 1 ? box.getRight() - 6 : box.getX() + 4), (k & 2 ? box.getBottom() - 6 : box.getY() + 4), 2, 2);
        g.fillRect (box.getX() - 5, box.getCentreY() - 1, 5, 2);                                    // the mount
        g.fillRect (box.getRight(), box.getCentreY() - 1, 5, 2);

        // a thin tube frame just inside the plate
        {
            const auto fr = box.reduced (7, 4);
            for (int pass = 0; pass < 2; ++pass)
            {
                g.setColour (accent.withAlpha ((pass == 0 ? 0.16f : 0.55f) * live * alpha));
                g.drawRect (fr, pass == 0 ? 3 : 1);
            }
        }

        auto tube = [&] (const Font::Bitmap& bm, int x, int y, int scale, juce::Colour col, float on)
        {
            const float a = on * alpha;
            for (int pass = 0; pass < 4; ++pass)
                for (int py = 0; py < bm.h; ++py)
                    for (int px = 0; px < bm.w; ++px)
                    {
                        if (! bm.at (px, py)) continue;
                        const int cx = x + px * scale, cy = y + py * scale;
                        if (pass == 0)      { g.setColour (col.withAlpha (0.10f * live * a)); g.fillRect (cx - 6, cy - 6, scale + 12, scale + 12); }
                        else if (pass == 1) { g.setColour (col.withAlpha (0.22f * live * a)); g.fillRect (cx - 3, cy - 3, scale + 6, scale + 6); }
                        else if (pass == 2) { g.setColour (col.withAlpha (a)); g.fillRect (cx, cy, scale, scale); }
                        else                { g.setColour (juce::Colours::white.withAlpha (0.75f * a)); g.fillRect (cx + scale / 2, cy + scale / 2, 1, 1); }
                    }
        };

        const char* letters[4] { "A", "C", "I", "D" };
        for (int i = 0; i < 4; ++i)
        {
            const float period = 6.5f + 1.7f * (float) i;                                           // one letter at a time stutters
            const float ph = std::fmod (time + (float) i * 2.3f, period);
            const float on = ph < 0.4f ? (((int) (ph * 28.0f)) % 2 ? 0.30f : 1.0f) : 1.0f;
            tube (Font::bitmap (letters[i]), box.getX() + padX + i * 6 * sc, box.getY() + padY, sc, neon, on);
        }
        const float ph2 = std::fmod (time + 4.0f, 9.0f);
        tube (Font::bitmap ("2"), box.getX() + padX + textW + 5, box.getY() + padY - 4, 2, accent, ph2 < 0.25f ? 0.35f : 1.0f);
        g.restoreState();
    }

    // ------------------------------------------------------------------------------------------ the critters
    // Little animals that live in the window. Each character has its own species (SKRIM a bat, STATIC a firefly, MAW an
    // eyeball on spider legs, RAZOR a ladybug, AGENT an ant, LUNA a caterpillar). The bugs all crawl; only the bat and the
    // firefly fly,
    // but any species can turn up on any theme. They wander on their own, panic and bolt when the pointer comes near, and
    // if you click one you swat it: it leaves a splat that reacts to what it died on (a knob, a button, a slider) and
    // slowly fades. Two can live at once, but the second one takes a while to show up. They never take a click themselves.
    class Flyer : public juce::Component, private juce::Timer
    {
    public:
        enum Species { kSpider = 0, kBat, kFirefly, kSalamander, kBeetle, kParrot, kLadybug, kAnt, kCaterpillar, kSpecies };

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
            static const int own[kCount] { kBat, kFirefly, kSpider, kLadybug, kAnt, kCaterpillar, kAnt, kBat, kBeetle };
            ownSpecies = own[theme];
            for (int s = 0; s < kSpecies; ++s)
                for (int f = 0; f < 2; ++f)
                    frames[(size_t) s][(size_t) f] = renderFrame (s, theme, f);
        }

        // the new look: drawn as black shapes in the poster's colours (black, pale edge, the signal colour alive)
        void setPosterStyle (juce::Colour black, juce::Colour pale, juce::Colour signal)
        {
            if (! poster) { splats.clear(); drops.clear(); }
            poster = true; posterK = black; posterP = pale; posterS = signal;
            repaint();
        }
        // for tests: one critter of a kind at a spot, and a swat
        void testPlace (int species, juce::Point<float> at)
        {
            Critter c; c.species = species; c.pos = at; c.resting = true; c.restT = 1000.0f;
            critters.push_back (c); pending = false; repaint();
        }
        void testSwat (int index) { if (index >= 0 && index < (int) critters.size()) kill (index); }
        void testAge (float seconds) { for (int i = 0; i < (int) (seconds * 60.0f); ++i) { ageSplats (1.0f / 60.0f); tickDrops (1.0f / 60.0f); } }

        void clearPosterStyle()
        {
            if (! poster) return;
            poster = false; splats.clear(); drops.clear();
            repaint();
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

            // ---- arrivals: the first at once, the second only after a good wait, a replacement a few seconds after a kill
            if (pending)
            {
                spawnIn -= dt;
                if (spawnIn <= 0.0f)
                {
                    spawn (area);
                    if ((int) critters.size() < 2) spawnIn = 22.0f + rnd.nextFloat() * 14.0f;
                    else pending = false;
                }
            }

            // ---- a swat: a click that lands on one of them
            if (clicked && inWindow)
            {
                int hit = -1;
                float best = 1.0e9f;
                for (int i = 0; i < (int) critters.size(); ++i)
                {
                    const float d = mouse.getDistanceFrom (critters[(size_t) i].pos);
                    if (d < (spec (critters[(size_t) i].species).crawler ? 22.0f : 26.0f) && d < best) { best = d; hit = i; }
                }
                if (hit >= 0) kill (hit);
            }

            for (auto& c : critters)
            {
                const auto old = c.pos;
                step (c, dt, area, mouse, inWindow);
                const int r = 60;
                repaint (juce::Rectangle<int> ((int) old.x - r, (int) old.y - r, 2 * r, 2 * r)
                             .getUnion (juce::Rectangle<int> ((int) c.pos.x - r, (int) c.pos.y - r, 2 * r, 2 * r)));
            }
        }

        void paint (juce::Graphics& g) override
        {
            if (poster) { paintPoster (g); return; }
            for (const auto& sp : splats)
            {
                g.setOpacity (sp.alpha);
                g.drawImageAt (sp.img, sp.origin.x, sp.origin.y);
            }
            g.setOpacity (1.0f);

            for (const auto& d : drops)
            {
                g.setColour (d.col);
                g.fillRect ((int) d.p.x, (int) d.p.y, 3, 3);
            }

            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            for (const auto& c : critters)
            {
                const auto& im = frames[(size_t) c.species][(size_t) c.flap];
                const float cx = (float) im.getWidth() * 0.5f, cy = (float) im.getHeight() * 0.5f;
                auto tf = juce::AffineTransform::translation (-cx, -cy);
                if (spec (c.species).rotate) tf = tf.rotated (c.heading);
                else                         tf = tf.scaled ((float) c.facing, 1.0f).rotated (c.tilt);
                g.drawImageTransformed (im, tf.translated (c.pos.x, c.pos.y), false);

                if (c.alarmed && ((int) (time * 12.0f) % 2 == 0))                               // "!" over its head
                {
                    g.setColour (juce::Colour (0xffe0243f));
                    Font::fill (g, Font::bitmap ("!"), (int) c.pos.x - 3, (int) c.pos.y - 38, 3);
                }
            }
        }

    private:
        bool poster = false;
        juce::Colour posterK, posterP, posterS;

        void paintPoster (juce::Graphics& g)
        {
            for (const auto& sp : splats)
            {
                juce::Graphics::ScopedSaveState save (g);
                if (sp.surf.kind == 1) { juce::Path c; c.addEllipse (sp.surf.c.x - sp.surf.r, sp.surf.c.y - sp.surf.r, sp.surf.r * 2, sp.surf.r * 2); g.reduceClipRegion (c); }
                else if (sp.surf.kind == 2) g.reduceClipRegion (sp.surf.rect.getSmallestIntegerContainer());
                const float q = sp.alpha;                                   // it goes by getting thinner, never see-through
                g.setColour (posterS);
                if (q > 0.0f)
                    g.fillPath (sp.blob, juce::AffineTransform::scale (q, q, sp.centre.x, sp.centre.y));
                for (const auto& d : sp.spots)
                    g.fillEllipse (d.x - d.r * q, d.y - d.r * q, 2 * d.r * q, 2 * d.r * q);
            }
            for (const auto& sp : splats)                                   // what has run goes past the edge of what it hit
            {
                const float q = sp.alpha;
                g.setColour (posterS);
                for (const auto& r : sp.runners)
                {
                    const float w = (float) r.w * q;
                    if (w <= 0.05f) continue;
                    if (! r.trail.isEmpty())
                        g.strokePath (r.trail, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    if (r.mode == 2)
                        g.fillEllipse (r.p.x - w, r.p.y - w * 0.5f, 2 * w, w * 1.6f + juce::jmin (5.0f, r.hangT * 12.0f) * q);
                }
            }
            g.setColour (posterS);
            for (const auto& d : drops)
                g.fillEllipse (d.p.x, d.p.y, 3.5f, 4.5f);

            static constexpr int shapeOf[kSpecies] { Critters::kEye, Critters::kBat, Critters::kFly, Critters::kWorm, Critters::kBug,
                                                     Critters::kBat, Critters::kBug, Critters::kAnt, Critters::kWorm };
            for (const auto& c : critters)
            {
                auto t = juce::AffineTransform::scale (1.1f);
                t = spec (c.species).rotate ? t.rotated (c.heading) : t.scaled ((float) c.facing, 1.0f).rotated (c.tilt);
                Critters::draw (g, shapeOf[c.species], c.flap, t.translated (c.pos.x, c.pos.y), posterK, posterP, posterS);

                if (c.alarmed && ((int) (time * 12.0f) % 2 == 0))
                {
                    juce::Path mark;
                    mark.addQuadrilateral (c.pos.x - 3.5f, c.pos.y - 39.0f, c.pos.x + 3.5f, c.pos.y - 39.0f,
                                           c.pos.x + 1.3f, c.pos.y - 27.0f, c.pos.x - 1.3f, c.pos.y - 27.0f);
                    mark.addEllipse (c.pos.x - 2.3f, c.pos.y - 24.0f, 4.6f, 4.6f);
                    g.setColour (posterK); g.strokePath (mark, juce::PathStrokeType (3.0f));
                    g.setColour (posterS); g.fillPath (mark);
                }
            }
        }

        struct Spec { bool crawler, rotate; float wander, flee, zig, flapCalm, flapPanic; };
        static const Spec& spec (int s)
        {
            static const Spec specs[kSpecies] {
                { true,  true,   52.0f, 340.0f,  26.0f,  8.0f, 18.0f },    // the eyeball spider: skitters
                { false, false, 110.0f, 380.0f, 150.0f, 10.0f, 20.0f },    // bat: erratic
                { false, false,  55.0f, 330.0f,  90.0f, 12.0f, 24.0f },    // firefly: dreamy, then not
                { true,  true,   42.0f, 330.0f,  30.0f,  6.0f, 15.0f },    // salamander: scurries
                { true,  true,   34.0f, 300.0f,  20.0f,  6.0f, 15.0f },    // beetle
                { false, false,  85.0f, 370.0f,  80.0f, 10.0f, 22.0f },    // parrot
                { true,  true,   30.0f, 280.0f,  14.0f,  5.0f, 12.0f },    // ladybug: ambles
                { true,  true,   66.0f, 380.0f,  34.0f, 11.0f, 24.0f },    // ant: quick and busy
                { true,  true,   22.0f, 240.0f,  10.0f,  4.0f,  9.0f }     // caterpillar: inches along
            };
            return specs[juce::jlimit (0, (int) kSpecies - 1, s)];
        }

        struct Critter
        {
            int species = 0, facing = 1, flap = 0;
            juce::Point<float> pos, vel, wanderTarget, fleeTarget;
            bool alarmed = false, resting = false;
            float reactT = 0.0f, fleeT = 0.0f, wanderT = 0.0f, restT = 0.0f, phase = 0.0f, tilt = 0.0f, heading = 0.0f;
        };

        struct Surface { int kind = 0; juce::Point<float> c; float r = 0.0f; juce::Rectangle<float> rect; };   // 0 air, 1 knob, 2 box

        struct Runner                                                           // a trickle of blood on a surface
        {
            juce::Point<float> p;
            int mode = 0;
            float ang = 0.0f, speed = 40.0f, delay = 0.0f, hang = 0.0f, hangT = 0.0f, drift = 0.0f;
            int w = 2;
            bool alive = true;
            juce::Path trail;                                                   // (new look: where it has run)
        };

        struct Splat
        {
            juce::Image img;
            juce::Point<int> origin;
            Surface surf;
            std::vector<Runner> runners;
            juce::Colour dark, bright;
            float age = 0.0f, alpha = 1.0f;
            juce::Path blob;                                                    // (new look: drawn, not painted into img)
            struct Spot { float x, y, r; };
            std::vector<Spot> spots;
            juce::Point<float> centre;
        };

        struct Drop { juce::Point<float> p, v; float life; juce::Colour col; };

        void splatPoster (Splat& sp, juce::Point<float> at)
        {
            sp.centre = at;
            const int points = 18;
            for (int i = 0; i < points; ++i)                                // a flat, ragged blot
            {
                const float a = (float) i * juce::MathConstants<float>::twoPi / (float) points;
                const float r = (i % 2 == 0 ? 13.0f + rnd.nextFloat() * 9.0f : 7.0f + rnd.nextFloat() * 4.0f);
                const juce::Point<float> p (at.x + std::cos (a) * r, at.y + std::sin (a) * r);
                if (i == 0) sp.blob.startNewSubPath (p); else sp.blob.lineTo (p);
            }
            sp.blob.closeSubPath();
            const int n = 5 + rnd.nextInt (5);                              // hard drops thrown round it
            for (int i = 0; i < n; ++i)
            {
                const float a = ((float) i + rnd.nextFloat() * 0.6f) * juce::MathConstants<float>::twoPi / (float) n;
                const float r = 21.0f + rnd.nextFloat() * 12.0f;
                sp.spots.push_back ({ at.x + std::cos (a) * r, at.y + std::sin (a) * r, 1.8f + rnd.nextFloat() * 2.4f });
            }
        }

        // ------------------------------------------------------------------ movement
        void step (Critter& c, float dt, juce::Rectangle<float> area, juce::Point<float> mouse, bool inWindow)
        {
            const auto& sp = spec (c.species);
            const float dist = inWindow ? mouse.getDistanceFrom (c.pos) : 9999.0f;

            // the mouse comes near: a moment of startle ("!"), then it bolts
            const float panicRadius = c.resting ? 80.0f : 150.0f;
            if (inWindow && dist < panicRadius)
            {
                if (! c.alarmed) { c.alarmed = true; c.reactT = 0.10f + rnd.nextFloat() * 0.16f; c.resting = false; }
            }
            else if (dist > panicRadius * 1.7f)
                c.alarmed = false;

            juce::Point<float> desired;
            float k = 0.04f;
            if (c.alarmed && c.reactT > 0.0f)                                   // frozen for a beat
            {
                c.reactT -= dt;
                k = 0.5f;
            }
            else if (c.alarmed)                                                 // running for its life
            {
                c.fleeT -= dt;
                if (c.fleeT <= 0.0f) { c.fleeT = 0.22f; c.fleeTarget = pickEscape (c, area, mouse); }
                auto dir = c.fleeTarget - c.pos;
                dir = dir / juce::jmax (1.0f, dir.getDistanceFromOrigin());
                const juce::Point<float> side (-dir.y, dir.x);
                desired = dir * sp.flee + side * std::sin (time * 34.0f + c.phase) * sp.zig;
                k = 0.30f;
            }
            else if (c.resting)                                                 // perched or sitting still, twitching
            {
                c.restT -= dt;
                k = 0.2f;
                if (c.restT <= 0.0f) c.resting = false;
            }
            else                                                                // wandering of its own accord
            {
                c.wanderT -= dt;
                if (c.wanderT <= 0.0f)
                {
                    if (rnd.nextFloat() < (sp.crawler ? 0.30f : 0.14f)) { c.resting = true; c.restT = 1.0f + rnd.nextFloat() * 2.0f; }
                    c.wanderT = 0.6f + rnd.nextFloat() * 1.8f;
                    c.wanderTarget = { area.getX() + rnd.nextFloat() * area.getWidth(), area.getY() + rnd.nextFloat() * area.getHeight() };
                }
                auto dir = c.wanderTarget - c.pos;
                dir = dir / juce::jmax (1.0f, dir.getDistanceFromOrigin());
                const juce::Point<float> side (-dir.y, dir.x);
                if (sp.crawler)
                    desired = dir * sp.wander + side * std::sin (time * 7.0f + c.phase) * 8.0f;
                else
                {
                    desired = dir * sp.wander + side * std::sin (time * 9.0f + c.phase) * (sp.wander * 0.7f);    // loopy flight
                    desired.y += std::sin (time * 15.0f) * 30.0f;
                }
            }

            c.vel += (desired - c.vel) * k;
            c.pos += c.vel * dt;

            if (c.pos.x < area.getX())      { c.pos.x = area.getX();      c.vel.x = std::abs (c.vel.x); }
            if (c.pos.x > area.getRight())  { c.pos.x = area.getRight();  c.vel.x = -std::abs (c.vel.x); }
            if (c.pos.y < area.getY())      { c.pos.y = area.getY();      c.vel.y = std::abs (c.vel.y); }
            if (c.pos.y > area.getBottom()) { c.pos.y = area.getBottom(); c.vel.y = -std::abs (c.vel.y); }

            if (std::abs (c.vel.x) > 12.0f) c.facing = c.vel.x > 0 ? 1 : -1;
            c.tilt = juce::jlimit (-0.5f, 0.5f, c.vel.x * (c.alarmed ? 0.0012f : 0.002f));
            if (sp.rotate && c.vel.getDistanceFromOrigin() > 8.0f)
            {
                const float target = std::atan2 (c.vel.y, c.vel.x);
                c.heading += (float) std::remainder ((double) (target - c.heading), (double) juce::MathConstants<float>::twoPi) * 0.2f;
            }

            const float hz = c.alarmed ? sp.flapPanic : (c.resting ? sp.flapCalm * 0.35f : sp.flapCalm);
            c.flap = sp.crawler && c.vel.getDistanceFromOrigin() < 6.0f ? 0 : ((int) (time * hz)) % 2;
        }

        juce::Point<float> pickEscape (const Critter& c, juce::Rectangle<float> area, juce::Point<float> mouse)
        {
            // eight places a good jump away; take the one furthest from the pointer
            juce::Point<float> best = c.pos;
            float bestScore = -1.0f;
            for (int i = 0; i < 8; ++i)
            {
                const float a = (float) i * juce::MathConstants<float>::twoPi / 8.0f + rnd.nextFloat() * 0.4f;
                juce::Point<float> p (c.pos.x + std::cos (a) * 340.0f, c.pos.y + std::sin (a) * 340.0f);
                p = { juce::jlimit (area.getX(), area.getRight(), p.x), juce::jlimit (area.getY(), area.getBottom(), p.y) };
                const float score = p.getDistanceFrom (mouse) + rnd.nextFloat() * 40.0f;
                if (score > bestScore) { bestScore = score; best = p; }
            }
            return best;
        }

        void spawn (juce::Rectangle<float> area)
        {
            Critter c;
            c.species = rnd.nextFloat() < 0.55f ? ownSpecies : rnd.nextInt (kSpecies);    // mostly its own, sometimes anyone
            const int edge = rnd.nextInt (4);                                    // it comes in from a random edge
            c.pos = edge == 0 ? juce::Point<float> (area.getX(), area.getY() + rnd.nextFloat() * area.getHeight())
                  : edge == 1 ? juce::Point<float> (area.getRight(), area.getY() + rnd.nextFloat() * area.getHeight())
                  : edge == 2 ? juce::Point<float> (area.getX() + rnd.nextFloat() * area.getWidth(), area.getY())
                              : juce::Point<float> (area.getX() + rnd.nextFloat() * area.getWidth(), area.getBottom());
            c.phase = rnd.nextFloat() * 6.0f;
            c.heading = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
            critters.push_back (c);
            repaint();
        }

        // ------------------------------------------------------------------ what is it standing on?
        Surface findSurface (juce::Point<float> p)
        {
            Surface s;
            auto* parent = getParentComponent();
            if (parent == nullptr) return s;
            auto* c = parent->getComponentAt (p.roundToInt());           // (we ignore the mouse, so we are never the answer)
            if (c == nullptr || c == parent || c == this) return s;

            auto toParent = [parent] (juce::Component* src, juce::Rectangle<float> r)
            {
                return juce::Rectangle<float> (parent->getLocalPoint (src, r.getTopLeft()), parent->getLocalPoint (src, r.getBottomRight()));
            };

            if (auto* sl = dynamic_cast<juce::Slider*> (c))
            {
                const auto b = toParent (sl, sl->getLookAndFeel().getSliderLayout (*sl).sliderBounds.toFloat());
                if (poster && b.getWidth() <= 180.0f)                  // new look: the knob sits at the top (or left) of its control
                {
                    const auto whole = toParent (sl, sl->getLocalBounds().toFloat());
                    const bool side = whole.getWidth() > whole.getHeight() * 1.6f;
                    s.r = side ? juce::jmax (8.0f, whole.getHeight() * 0.5f - 2.0f) : juce::jmax (10.0f, whole.getWidth() * 0.5f - 9.0f);
                    const float half = side ? whole.getHeight() * 0.5f : whole.getWidth() * 0.5f;
                    s.c = { whole.getX() + half, whole.getY() + half };
                    if (p.getDistanceFrom (s.c) > s.r + 1.0f) return Surface();
                    s.kind = 1;
                }
                else if (sl->isRotary())
                {
                    s.c = b.getCentre();
                    s.r = juce::jmax (8.0f, juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 3.0f);
                    if (p.getDistanceFrom (s.c) > s.r + 1.0f) return Surface();      // the corner beside a knob is just air
                    s.kind = 1;
                }
                else { s.kind = 2; s.rect = b; }
                return s;
            }
            if (dynamic_cast<juce::Button*> (c) != nullptr || dynamic_cast<juce::ComboBox*> (c) != nullptr
                || dynamic_cast<juce::Label*> (c) != nullptr || dynamic_cast<juce::TextEditor*> (c) != nullptr
                || (c->getWidth() <= 240 && c->getHeight() <= 110))
            {
                s.kind = 2;
                s.rect = toParent (c, c->getLocalBounds().toFloat());
                return s;
            }
            return s;                                                          // a big panel: treat as air
        }

        // ------------------------------------------------------------------ death
        void kill (int index)
        {
            const auto c = critters[(size_t) index];
            critters.erase (critters.begin() + index);
            if (! pending) { pending = true; spawnIn = 7.0f + rnd.nextFloat() * 3.0f; }          // a replacement turns up soon
            else if (critters.empty()) spawnIn = juce::jmin (spawnIn, 7.0f + rnd.nextFloat() * 3.0f);

            const bool goo = c.species == kFirefly;                                              // fireflies bleed light
            const juce::Colour nn (kThemes[(size_t) theme].neon);

            Splat sp;
            sp.dark   = goo ? nn.darker (0.5f) : juce::Colour (0xff9c1126);
            sp.bright = goo ? nn               : juce::Colour (0xffe0243f);
            sp.surf = findSurface (c.pos);

            juce::Rectangle<int> b;
            if (sp.surf.kind == 0)      b = juce::Rectangle<int> (66, 66).withCentre (c.pos.roundToInt());
            else if (sp.surf.kind == 1) b = juce::Rectangle<float> (sp.surf.c.x - sp.surf.r, sp.surf.c.y - sp.surf.r, sp.surf.r * 2.0f, sp.surf.r * 2.0f).getSmallestIntegerContainer().expanded (8);
            else                        b = sp.surf.rect.getSmallestIntegerContainer().expanded (8);
            b = b.getIntersection (getLocalBounds().expanded (40));
            if (b.isEmpty()) return;
            auto inside = [&sp] (float x, float y)                                               // (window coordinates)
            {
                if (sp.surf.kind == 1) return std::hypot (x - sp.surf.c.x, y - sp.surf.c.y) <= sp.surf.r;
                if (sp.surf.kind == 2) return sp.surf.rect.contains (x, y);
                return true;
            };

            sp.origin = b.getPosition();
            if (poster)
                splatPoster (sp, c.pos);
            else
            {
            sp.img = juce::Image (juce::Image::ARGB, b.getWidth(), b.getHeight(), true);

            // the splat itself, in 3 px cells, clipped to what it landed on
            constexpr int scale = 3;
            const int cw = b.getWidth() / scale, ch = b.getHeight() / scale;
            const float ix = (c.pos.x - (float) sp.origin.x) / (float) scale, iy = (c.pos.y - (float) sp.origin.y) / (float) scale;
            {
                juce::Graphics sg (sp.img);
                auto cell = [&] (int x, int y, juce::Colour col)
                {
                    if (x < 0 || y < 0 || x >= cw || y >= ch) return;
                    if (! inside ((float) sp.origin.x + ((float) x + 0.5f) * scale, (float) sp.origin.y + ((float) y + 0.5f) * scale)) return;
                    sg.setColour (col);
                    sg.fillRect (x * scale, y * scale, scale, scale);
                };
                for (int y = 0; y < ch; ++y)
                    for (int x = 0; x < cw; ++x)
                    {
                        const float d = std::hypot ((float) x + 0.5f - ix, (float) y + 0.5f - iy);
                        const float wob = 4.2f + std::sin ((float) x * 1.7f + (float) y * 0.9f) * 1.3f;
                        if (d < wob) cell (x, y, d < wob - 1.6f ? sp.dark : sp.bright);
                    }
                const int streaks = sp.surf.kind == 0 ? 12 : 6;
                for (int i = 0; i < streaks; ++i)                                                // streaks and flecks flung outward
                {
                    const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
                    const int len = 3 + rnd.nextInt (6);
                    for (int s = 5; s < 5 + len; ++s)
                        cell ((int) std::lround (ix + std::cos (a) * (float) s), (int) std::lround (iy + std::sin (a) * (float) s),
                              (s - 5) < len - 2 ? sp.bright : sp.dark);
                }
            }

            }

            // on a surface the blood runs: round the rim of a knob, down the face of a box, and off the bottom
            if (sp.surf.kind != 0)
            {
                const int n = 5 + rnd.nextInt (4);
                for (int i = 0; i < n; ++i)
                {
                    Runner r;
                    const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, rad = rnd.nextFloat() * 9.0f;
                    r.p = { c.pos.x + std::cos (a) * rad, c.pos.y + std::sin (a) * rad };
                    if (! inside (r.p.x, r.p.y)) r.p = c.pos;
                    r.delay = rnd.nextFloat() * 0.5f;
                    r.speed = 35.0f + rnd.nextFloat() * 40.0f;
                    r.w = 2 + rnd.nextInt (2);
                    r.drift = (rnd.nextFloat() - 0.5f) * 10.0f + (r.p.x > sp.surf.rect.getCentreX() ? 6.0f : -6.0f);
                    if (sp.surf.kind == 1)
                    {
                        auto d = r.p - sp.surf.c;
                        if (d.getDistanceFromOrigin() < 0.5f) d = { 0.0f, 1.0f };
                        r.ang = std::atan2 (d.y, d.x);
                    }
                    sp.runners.push_back (r);
                }
            }

            splats.push_back (std::move (sp));
            if (splats.size() > 6) splats.erase (splats.begin());

            // flung droplets (on a surface they are few and short: the rest runs)
            const int count = splats.back().surf.kind == 0 ? 14 : 5;
            for (int i = 0; i < count; ++i)
            {
                const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
                const bool air = splats.back().surf.kind == 0;
                const float sp2 = (air ? 60.0f : 30.0f) + rnd.nextFloat() * (air ? 190.0f : 80.0f);
                drops.push_back ({ c.pos, { std::cos (a) * sp2, std::sin (a) * sp2 - 60.0f },
                                   air ? 0.35f + rnd.nextFloat() * 0.3f : 0.10f + rnd.nextFloat() * 0.12f,
                                   rnd.nextBool() ? splats.back().bright : splats.back().dark });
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

        void tickRunners (Splat& sp, float dt)
        {
            bool any = false;
            for (const auto& r : sp.runners) any = any || r.alive;
            if (! any) return;

            std::unique_ptr<juce::Graphics> g;
            if (! poster) g = std::make_unique<juce::Graphics> (sp.img);
            auto put = [&] (juce::Point<float> p, int w, juce::Colour col)
            {
                if (g == nullptr) return;
                g->setColour (col);
                g->fillRect ((int) p.x - sp.origin.x - w / 2, (int) p.y - sp.origin.y - w / 2, w, w);
            };

            for (auto& r : sp.runners)
            {
                if (! r.alive) continue;
                if (r.delay > 0.0f) { r.delay -= dt; continue; }
                if (poster && r.trail.isEmpty()) r.trail.startNewSubPath (r.p);
                const auto before = r.p;

                if (r.mode == 0)
                {
                    if (sp.surf.kind == 1)                                         // spread out to the rim of the knob
                    {
                        auto d = r.p - sp.surf.c;
                        const float len = juce::jmax (0.5f, d.getDistanceFromOrigin());
                        r.p += d * (r.speed * 0.8f * dt / len);
                        if (len >= sp.surf.r - 1.5f) { r.ang = std::atan2 (d.y, d.x); r.mode = 1; }
                    }
                    else                                                           // run down the face of the box
                    {
                        r.p.y += r.speed * dt;
                        r.p.x += r.drift * dt;
                        r.p.x = juce::jlimit (sp.surf.rect.getX() + 1.0f, sp.surf.rect.getRight() - 1.0f, r.p.x);
                        if (r.p.y >= sp.surf.rect.getBottom() - 1.5f) { r.p.y = sp.surf.rect.getBottom() - 1.5f; r.mode = 2; r.hang = 0.25f + rnd.nextFloat() * 0.3f; }
                    }
                    put (r.p, r.w, sp.dark);
                    if (poster && r.p.getDistanceFrom (before) > 0.01f) r.trail.lineTo (r.p);
                }
                else if (r.mode == 1)                                              // round the rim, the short way to the bottom
                {
                    const float diff = (float) std::remainder ((double) (juce::MathConstants<float>::halfPi - r.ang), (double) juce::MathConstants<float>::twoPi);
                    const float stepA = r.speed * dt / sp.surf.r;
                    if (std::abs (diff) <= stepA) { r.ang = juce::MathConstants<float>::halfPi; r.mode = 2; r.hang = 0.25f + rnd.nextFloat() * 0.3f; }
                    else r.ang += diff > 0.0f ? stepA : -stepA;
                    r.p = { sp.surf.c.x + std::cos (r.ang) * (sp.surf.r - 1.5f), sp.surf.c.y + std::sin (r.ang) * (sp.surf.r - 1.5f) };
                    put (r.p, r.w, sp.dark);
                    if (poster) r.trail.lineTo (r.p);
                }
                else                                                               // a drop swells at the lowest point, then falls
                {
                    r.hang -= dt; r.hangT += dt;
                    if (g != nullptr)
                    {
                        g->setColour (sp.bright);
                        g->fillRect ((int) r.p.x - sp.origin.x - 1, (int) r.p.y - sp.origin.y, 3, 2 + juce::jmin (7, (int) (r.hangT * 16.0f)));
                    }
                    if (r.hang <= 0.0f)
                    {
                        drops.push_back ({ r.p + juce::Point<float> (-1.0f, 6.0f), { 0.0f, 15.0f }, 0.9f, sp.bright });
                        r.alive = false;
                    }
                }
            }
            if (poster) repaint();
            else repaint (juce::Rectangle<int> (sp.origin.x, sp.origin.y, sp.img.getWidth(), sp.img.getHeight()));
        }

        void ageSplats (float dt)
        {
            bool changed = false;
            for (auto& sp : splats)
            {
                sp.age += dt;
                tickRunners (sp, dt);
                const float a = sp.age < 30.0f ? 1.0f : juce::jmax (0.0f, 1.0f - (sp.age - 30.0f) / 8.0f);     // stays 30 s, then fades
                const float q = std::round (a * 16.0f) / 16.0f;
                if (q != sp.alpha) { sp.alpha = q; changed = true; }
            }
            const auto before = splats.size();
            splats.erase (std::remove_if (splats.begin(), splats.end(), [] (const Splat& sp) { return sp.age > 38.0f; }), splats.end());
            if (changed || splats.size() != before) repaint();
        }

        // ------------------------------------------------------------------ the pictures
        // Drawn on the 28 x 28 grid, facing right, then the middle 20 x 20 is cut out and drawn at 2x with a glow on the neon
        static Sprite critterSprite (int species, int theme, int f)
        {
            const auto& t = kThemes[(size_t) theme];
            const juce::uint32 a = t.accent, nn = t.neon, P = kPaper, I = kInk;
            auto mix = [] (juce::uint32 c1, juce::uint32 c2, float k)
            {
                auto ch = [&] (int sh) { return (juce::uint32) juce::jlimit (0.0f, 255.0f, (float) ((c1 >> sh) & 255) * (1.0f - k) + (float) ((c2 >> sh) & 255) * k); };
                return 0xff000000u | (ch (16) << 16) | (ch (8) << 8) | ch (0);
            };
            const juce::uint32 aDark = mix (a, I, 0.4f);
            Sprite g;
            switch (species)
            {
                case kBat:
                {
                    const juce::uint32 body = 0xff6a5a7a;
                    if (f == 0)                                                            // wings up
                    {
                        g.tri (12, 15, 4, 5, 9, 14, a);   g.tri (15, 15, 23, 5, 18, 14, a);
                        g.tri (12, 16, 4, 11, 10, 19, a); g.tri (15, 16, 23, 11, 17, 19, a);
                    }
                    else                                                                   // wings down
                    {
                        g.tri (12, 14, 4, 21, 9, 15, a);  g.tri (15, 14, 23, 21, 18, 15, a);
                        g.tri (12, 13, 5, 15, 9, 10, a);  g.tri (15, 13, 22, 15, 18, 10, a);
                    }
                    g.ell (13.5f, 15.5f, 2.6f, 3.6f, body);
                    g.disc (13.5f, 12.0f, 2.3f, body);
                    g.tri (11, 11, 11, 7, 13, 10, body); g.tri (16, 11, 16, 7, 14, 10, body);      // ears
                    Sprite o = g.outlined (I);
                    o.px (12, 12, nn); o.px (15, 12, nn);                                          // glowing eyes
                    o.px (12, 14, P);  o.px (15, 14, P);                                           // fangs
                    return o;
                }
                case kFirefly:
                {
                    const juce::uint32 shell = 0xff857868, head = 0xff5c5163, pron = 0xffff6b3a, wing = 0xffd9e6ee;
                    if (f == 0) g.tri (13, 12, 6, 5, 12, 11, wing); else g.tri (13, 12, 5, 12, 11, 15, wing);
                    g.ell (14.0f, 14.0f, 4.5f, 2.4f, shell);
                    g.ell (8.5f, 15.5f, 3.2f, 2.4f, nn);                                           // the glowing tail
                    g.rect (17, 12, 18, 15, pron);
                    g.disc (20.0f, 14.0f, 1.6f, head);
                    g.line (13, 17, f ? 11 : 12, 21, P); g.line (15, 17, f ? 17 : 15, 21, P); g.line (17, 16, f ? 19 : 18, 20, P);
                    g.line (20, 12, 22, 8, P);
                    Sprite o = g.outlined (I);
                    o.px (20, 13, P);
                    o.px (7, 15, P);                                                               // a hot white spot in the glow
                    return o;
                }
                case kSalamander:
                {
                    g.ell (13.5f, 14.0f, 4.6f, 2.1f, a);
                    g.disc (19.0f, 14.0f, 2.1f, a);
                    g.tri (9, 12, 9, 16, 5, 14, a);
                    const juce::uint32 leg = aDark;
                    if (f == 0) { g.line (17, 12, 20, 9, leg); g.line (17, 16, 15, 20, leg); g.line (11, 16, 14, 19, leg); g.line (11, 12, 8, 9, leg); }
                    else        { g.line (17, 12, 15, 8, leg); g.line (17, 16, 20, 19, leg); g.line (11, 16, 8, 19, leg); g.line (11, 12, 14, 9, leg); }
                    Sprite o = g.outlined (I);
                    o.px (12, 13, nn); o.px (15, 15, nn); o.px (14, 13, nn); o.px (10, 15, nn);    // neon spots
                    o.px (20, 13, I); o.px (20, 15, I);
                    return o;
                }
                case kBeetle:
                {
                    g.ell (12.5f, 14.0f, 4.8f, 3.9f, a);
                    g.ell (17.5f, 14.0f, 1.6f, 3.0f, aDark);
                    g.disc (19.5f, 14.0f, 1.6f, 0xff4a4252);
                    const juce::uint32 leg = P;
                    for (int i = 0; i < 3; ++i)
                    {
                        const int x = 9 + i * 3, sw = ((i + f) % 2) ? 1 : -1;
                        g.line (x, 10, x + sw, 6, leg); g.line (x, 18, x + sw, 22, leg);
                    }
                    g.line (20, 13, 23, 10, leg); g.line (20, 15, 23, 18, leg);
                    Sprite o = g.outlined (I);
                    for (int y = 11; y <= 17; ++y) if (o.c[y][12] == a || o.c[y][13] == a) o.c[y][12] = I;     // the wing-case seam
                    o.px (10, 12, P); o.px (10, 11, P);                                            // a shine
                    o.px (14, 12, nn); o.px (14, 16, nn);                                          // two neon dots
                    return o;
                }
                case kParrot:
                {
                    const juce::uint32 beak = 0xffffc02a, wing = aDark;
                    g.tri (11, 17, 13, 20, 5, 22, nn);                                             // long tail feathers
                    g.ell (13.0f, 15.5f, 3.2f, 4.2f, a);
                    g.disc (15.5f, 10.5f, 2.7f, a);
                    g.tri (17, 9, 22, 11, 17, 13, beak);
                    g.rect (12, 20, 12, 22, beak); g.rect (15, 20, 15, 22, beak);
                    if (f == 0) g.tri (11, 14, 6, 6, 13, 12, wing); else g.tri (11, 14, 5, 20, 13, 18, wing);
                    Sprite o = g.outlined (I);
                    o.px (16, 9, P); o.px (17, 9, I);                                              // an eye
                    o.px (15, 6, nn); o.px (14, 7, nn);                                            // a neon crest
                    return o;
                }
                case kLadybug:
                {
                    const juce::uint32 red = 0xffe0301f;
                    const juce::uint32 leg = P;
                    for (int i = 0; i < 3; ++i)
                    {
                        const int x = 10 + i * 3, sw = ((i + f) % 2) ? 1 : -1;
                        g.line (x, 10, x + sw, 7, leg); g.line (x, 18, x + sw, 21, leg);
                    }
                    g.ell (12.5f, 14.0f, 5.0f, 4.3f, red);
                    g.disc (18.6f, 14.0f, 1.9f, 0xff6a5a7a);
                    g.line (19, 12, 22, 9, leg); g.line (19, 16, 22, 19, leg);                     // feelers
                    Sprite o = g.outlined (I);
                    for (int x = 8; x <= 17; ++x) if (o.c[14][x] == red) o.c[14][x] = I;           // the wing seam, along the back
                    o.px (10, 12, I); o.px (11, 12, I); o.px (10, 16, I); o.px (14, 11, I); o.px (15, 17, I); o.px (14, 12, I);   // spots
                    o.px (9, 11, P); o.px (10, 11, P);                                             // a shine
                    o.px (13, 16, nn); o.px (16, 12, nn);                                          // neon dots
                    o.px (19, 13, P); o.px (19, 15, P);
                    return o;
                }
                case kAnt:
                {
                    const juce::uint32 body = a, hi = mix (a, P, 0.55f);
                    const juce::uint32 leg = P;
                    for (int i = 0; i < 3; ++i)
                    {
                        const int x = 12 + i * 2, sw = ((i + f) % 2) ? 2 : -2;
                        g.line (x, 13, x + sw, 8, leg); g.line (x, 15, x + sw, 20, leg);
                    }
                    g.ell (7.5f, 14.0f, 3.4f, 2.7f, body);                                         // abdomen
                    g.ell (12.5f, 14.0f, 2.0f, 1.7f, body);                                        // thorax
                    g.ell (16.0f, 14.0f, 0.9f, 0.9f, body);                                        // the waist
                    g.disc (18.5f, 14.0f, 2.2f, body);                                             // head
                    g.line (19, 12, 22, 9, leg); g.line (19, 16, 22, 19, leg);                     // feelers
                    Sprite o = g.outlined (I);
                    o.px (6, 12, hi); o.px (7, 12, hi); o.px (12, 13, hi);                         // a shine
                    o.px (5, 14, nn);                                                              // a neon tip on the abdomen
                    o.px (19, 13, P); o.px (19, 15, P);
                    return o;
                }
                case kCaterpillar:
                {
                    const juce::uint32 a2 = mix (a, nn, 0.4f), leg = P;
                    for (int i = 0; i < 5; ++i)
                    {
                        const int x = 6 + i * 3;
                        const int y = 14 + ((i + f) % 2 ? 1 : -1);                                 // a wave runs down the body
                        g.disc ((float) x, (float) y, i == 4 ? 2.4f : 2.1f, i == 4 ? 0xff4a4252 : (i % 2 ? a2 : a));
                        g.px (x, y + 3, leg); g.px (x + 1, y + 3, leg);
                    }
                    g.line (22, 12, 23, 9, leg); g.line (23, 13, 24, 10, leg);
                    Sprite o = g.outlined (I);
                    o.px (21, 13, P); o.px (21, 15, P);                                            // eyes
                    o.px (9, 13, nn); o.px (15, 13, nn);                                           // neon spots down the back
                    return o;
                }
                default:                                                                           // the eyeball spider
                {
                    const juce::uint32 leg = a;
                    for (int i = 0; i < 4; ++i)
                    {
                        const int x = 9 + i * 2, sw = ((i + f) % 2) ? 2 : -2;
                        g.line (x, 12, x + sw, 7, leg); g.line (x + sw, 7, x + sw + 1, 5, leg);
                        g.line (x, 16, x + sw, 21, leg); g.line (x + sw, 21, x + sw + 1, 23, leg);
                    }
                    g.disc (14.0f, 14.0f, 4.6f, P);
                    Sprite o = g.outlined (I);
                    o.disc (16, 14, 2, nn);                                                        // the neon iris, looking ahead
                    o.px (16, 14, I); o.px (17, 14, I);
                    o.px (11, 11, I); o.px (12, 10, I);                                            // heavy brow
                    return o;
                }
            }
        }

        static juce::Image renderFrame (int species, int which, int frame)
        {
            const Sprite o = critterSprite (species, which, frame);
            constexpr int x0 = 4, y0 = 4, cells = 20, scale = 2, pad = 6;
            juce::Image img (juce::Image::ARGB, cells * scale + 2 * pad, cells * scale + 2 * pad, true);
            juce::Graphics gr (img);
            const juce::Colour neon (kThemes[(size_t) which].neon);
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

        int theme = 0, ownSpecies = 0;
        bool wasDown = false, pending = true;
        float time = 0.0f, spawnIn = 0.0f;
        std::array<std::array<juce::Image, 2>, kSpecies> frames;
        std::vector<Critter> critters;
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
        std::function<void (bool)> onAssistant;
        std::function<void()> onClose;

        explicit MonsterOverlay (bool withPictures = true)          // (the new look draws its own)
        {
            for (int i = 0; i < kCount && withPictures; ++i)
                images[(size_t) i] = render (i, false, 1u, 2);
        }

        void resized() override
        {
            // three rows of three, one row for each family: the layout is symmetrical about the panel's centre line
            panelBounds = juce::Rectangle<int> (704, 506).withCentre (getLocalBounds().getCentre());
            auto area = panelBounds.reduced (24, 20);
            area.removeFromTop (40);
            auto bottom = area.removeFromBottom (34);
            const int btnW = 132, btnGap = 10, assistW = Font::width ("PLEASE LET ME OUT", 2) + 20, rowW = 3 * btnW + assistW + 3 * btnGap;
            const int bx = panelBounds.getCentreX() - rowW / 2;
            flyerBox = juce::Rectangle<int> (bx, bottom.getY() + 6, btnW, 24);
            shakeBox = flyerBox.translated (btnW + btnGap, 0);
            bgBox = shakeBox.translated (btnW + btnGap, 0);
            assistBox = juce::Rectangle<int> (bgBox.getRight() + btnGap, bgBox.getY(), assistW, 24);

            const int gap = 18, tw = 176, th = 98, rowH = 16 + th + 14;
            const int x0 = panelBounds.getCentreX() - (3 * tw + 2 * gap) / 2;
            for (int row = 0; row < 3; ++row)
            {
                const int y = area.getY() + row * rowH;
                labels[(size_t) row] = juce::Rectangle<int> (x0, y, 3 * tw + 2 * gap, 14);
                for (int k = 0; k < 3; ++k)
                    tiles[(size_t) (row * 3 + k)] = juce::Rectangle<int> (x0 + k * (tw + gap), y + 18, tw, th);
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
            static const char* const kFamilies[3] = { "DARK", "LIGHT", "TITANS" };
            for (int row = 0; row < 3; ++row)
            {
                const auto lr = labels[(size_t) row];
                g.setColour (TE::grey.withAlpha (0.45f));                                      // a rule either side of the family name
                const int tw2 = Font::width (kFamilies[row], 2);
                g.fillRect (lr.getX(), lr.getCentreY(), lr.getWidth() / 2 - tw2 / 2 - 10, 2);
                g.fillRect (lr.getCentreX() + tw2 / 2 + 10, lr.getCentreY(), lr.getWidth() / 2 - tw2 / 2 - 10, 2);
                Font::draw (g, kFamilies[row], lr.getCentreX() - tw2 / 2, lr.getCentreY() - 7, 2, TE::grey);
            }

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
                g.drawImageAt (im, r.getCentreX() - im.getWidth() / 2, r.getY() + 4);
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
            sw (bgBox, "BG: ON", "BG: OFF", TE::background);
            if (TE::monster >= kFirstGiant)
            {
                g.setColour (TE::key);                                                          // the titans are too big to climb out
                g.fillRect (assistBox);
                g.setColour (TE::grey);
                g.drawRect (assistBox, 2);
                Font::draw (g, "TOO BIG TO EXIT", assistBox.getX() + 10, assistBox.getCentreY() - 7, 2, TE::grey);
            }
            else
                sw (assistBox, "YOU LIL' FUCKER", "PLEASE LET ME OUT", TE::assistant);

            g.setColour (TE::grey);
            g.setFont (TE::mono (10.0f, true));
            g.drawText ("CLICK OUTSIDE TO CLOSE.", panelBounds.withTrimmedTop (panelBounds.getHeight() - 22).withTrimmedBottom (4), juce::Justification::centred, false);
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
            if (assistBox.contains (e.getPosition()))
            {
                if (TE::monster < kFirstGiant)
                {
                    TE::assistant = ! TE::assistant;
                    if (onAssistant) onAssistant (TE::assistant);
                    repaint();
                }
                return;
            }
            if (bgBox.contains (e.getPosition()))
            {
                TE::background = ! TE::background;
                if (onFlyer) onFlyer (TE::flyer);              // (saves the settings and refreshes the background)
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
        std::array<juce::Rectangle<int>, 3> labels {};
        juce::Rectangle<int> panelBounds, flyerBox, shakeBox, bgBox, assistBox;
    };
}
