#pragma once
#include "Raster.h"
#include "Simd.h"
#include <juce_core/juce_core.h>
#include <map>
#include <memory>

// A character is a data file (see tools/pack_character.py): its colours, where it stands, and tone maps for each pose.
// The tone maps are smooth; they are stretched first and thresholded afterwards, so the contours come out sharp, and the
// shading is engraved with the same line as everything else in the window.
namespace Look
{

    struct Palette { uint32_t c = 0xfff0382b, d = 0xff4a0d08, p = 0xffffd6ce, s = 0xffa9ebc8; };

    struct CharacterData
    {
        juce::String name;
        Palette pal;
        int w = 0, h = 0, phases = 1, mouths = 1, eyeScale = 1;
        float fx = 0, fy = 0, fw = 0, fh = 0, th = 0.33f, hi = 0.72f, rimWidth = 0.05f, nameHeight = 56.0f;
        float shadeY0 = 160, shadeY1 = 268, shadeEnd = 0, skyX = 541, skyY = 118;
        int behindX0 = 0, behindX1 = 980;       // where it is drawn again in front of the header (logical)
        bool ringed = false;
        float eyeX[2] { 0, 0 }, eyeY[2] { 0, 0 };
        std::vector<std::pair<const char*, size_t>> blocks;
        std::vector<std::vector<uint8_t>> poses;           // decoded as they are first needed: 5 planes of w x h

        static std::unique_ptr<CharacterData> parse (const void* data, size_t size)
        {
            auto c = std::make_unique<CharacterData>();
            const char* p = static_cast<const char*> (data);
            const char* end = p + size;
            if (size < 6 || std::memcmp (p, "ACHR1\n", 6) != 0) return nullptr;
            p += 6;
            juce::StringPairArray keys;
            while (p < end && *p != '\n')
            {
                const char* e = static_cast<const char*> (std::memchr (p, '\n', (size_t) (end - p)));
                if (e == nullptr) return nullptr;
                const juce::String line = juce::String::fromUTF8 (p, (int) (e - p));
                keys.set (line.upToFirstOccurrenceOf ("=", false, false), line.fromFirstOccurrenceOf ("=", false, false));
                p = e + 1;
            }
            ++p;
            auto nums = [&] (const char* key) { return juce::StringArray::fromTokens (keys[key], " ", ""); };
            auto num = [] (const juce::StringArray& a, int i) { return i < a.size() ? (float) a[i].getDoubleValue() : 0.0f; };
            auto colour = [&] (const char* key) { return 0xff000000u | (uint32_t) keys[key].getHexValue32(); };
            c->name = keys["name"];
            c->pal = { colour ("c"), colour ("d"), colour ("p"), colour ("s") };
            c->w = keys["w"].getIntValue();           c->h = keys["h"].getIntValue();
            c->phases = keys["phases"].getIntValue(); c->mouths = keys["mouths"].getIntValue();
            const auto dst = nums ("dst");
            c->fx = num (dst, 0); c->fy = num (dst, 1); c->fw = num (dst, 2); c->fh = num (dst, 3);
            c->th = num (nums ("th"), 0); c->hi = num (nums ("hi"), 0); c->rimWidth = num (nums ("rimwidth"), 0);
            c->nameHeight = num (nums ("nameheight"), 0);
            const auto sh = nums ("shade"), sky = nums ("sky"), bh = nums ("behind"), eyes = nums ("eyes");
            c->shadeY0 = num (sh, 0); c->shadeY1 = num (sh, 1); c->shadeEnd = num (sh, 2);
            c->skyX = num (sky, 0); c->skyY = num (sky, 1);
            c->behindX0 = (int) num (bh, 0); c->behindX1 = (int) num (bh, 1);
            c->ringed = eyes[0] == "ringed";
            c->eyeScale = juce::jmax (1, keys["eyescale"].getIntValue());
            for (int i = 0; i < 2; ++i) { c->eyeX[i] = num (eyes, 1 + 2 * i); c->eyeY[i] = num (eyes, 2 + 2 * i); }
            if (c->w < 8 || c->h < 8 || c->w > 4096 || c->h > 4096 || c->phases < 1 || c->mouths < 1) return nullptr;

            for (int i = 0; i < c->phases * c->mouths; ++i)
            {
                if (p + 4 > end) return nullptr;
                const auto len = (size_t) juce::ByteOrder::littleEndianInt (p);
                p += 4;
                if (len > (size_t) (end - p)) return nullptr;
                c->blocks.push_back ({ p, len });
                p += len;
            }
            c->poses.resize (c->blocks.size());
            return c;
        }

        const uint8_t* pose (int phase, int mouth)
        {
            const auto i = (size_t) (juce::jlimit (0, phases - 1, phase) * mouths + juce::jlimit (0, mouths - 1, mouth));
            auto& out = poses[i];
            if (out.empty())
            {
                const size_t n = (size_t) w * (size_t) h * 5;
                out.assign (n, 0);
                juce::MemoryInputStream in (blocks[i].first, blocks[i].second, false);
                juce::GZIPDecompressorInputStream z (&in, false, juce::GZIPDecompressorInputStream::zlibFormat);
                for (size_t got = 0; got < n;)
                {
                    const int r = z.read (out.data() + got, (int) (n - got));
                    if (r <= 0) break;
                    got += (size_t) r;
                }
                for (size_t y = 0; y < (size_t) h * 5; ++y)          // undo the row deltas
                {
                    uint8_t* row = out.data() + y * (size_t) w;
                    for (int x = 1; x < w; ++x) row[x] = (uint8_t) (row[x] + row[x - 1]);
                }
            }
            return out.data();
        }
    };

    struct FaceState
    {
        int phase = 0;
        float jaw = 0, gain = 1, lookX = 0, lookY = 0, bob = 0, scale = 1, blink = 0;
    };

    class Face
    {
    public:
        void setCharacter (CharacterData* d)
        {
            data = d;
            if (d == nullptr) return;
            const float sharp = juce::jmax (1.0f, d->fw / (float) d->w);
            lutTone.resize (256 * 256);
            for (int k = 0; k < 256; ++k)
            {
                const float kt = (float) k / 150.0f;
                auto sm = [] (float x, float q, float wd) { return juce::jlimit (0.0f, 1.0f, (x - q) / wd + 0.5f); };
                const float col = sm (kt, d->th, 0.03f), wv = juce::jlimit (0.0f, 1.0f, (kt - 0.07f) / (d->th - 0.05f));
                const bool hatched = kt < d->th + 0.01f && kt > 0.10f;
                for (int ln = 0; ln < 256; ++ln)
                {
                    const float hat = hatched ? juce::jlimit (0.0f, 1.0f, (wv - (float) ln / 255.0f) * 4.0f + 0.5f) : 0.0f;
                    lutTone[(size_t) (k * 256 + ln)] = (uint8_t) juce::roundToInt (juce::jmax (col, hat) * 255.0f);
                }
                lutHi[(size_t) k] = (uint8_t) juce::roundToInt (sm (kt, d->hi, 0.03f) * 255.0f);
                const float v = (float) k / 255.0f;
                lutRim[(size_t) k] = (uint8_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, (v - 0.5f) / (4.0f * d->rimWidth) + 0.5f) * 255.0f);
                lutMask[(size_t) k] = (uint8_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, (v - 0.5f) * sharp * 1.2f + 0.5f) * 255.0f);
            }
        }

        // draws this moment's face into its own buffer; rows outside [top, bottom) of the window are not needed
        void prepare (const FaceState& f, const Plane<uint8_t>& line, int top, int bottom, int coveredAbove, int openX0, int openX1)
        {
            rows = {};
            if (data == nullptr) return;
            const int w = data->w, h = data->h, n = w * h;
            const uint8_t* a = data->pose (f.phase, 0);
            const uint8_t* b = data->mouths > 1 ? data->pose (f.phase, 1) : a;
            const int j = data->mouths > 1 ? juce::jlimit (0, 256, juce::roundToInt (f.jaw * 256.0f)) : 0;
            const int gain = juce::roundToInt (f.gain * 256.0f);
            const uint8_t* m = (j > 128 ? b : a) + 2 * n;       // mask, eye, outline
            const uint8_t* e = m + n;
            const uint8_t* s = e + n;

            // outline, mask, tone and rim side by side in sixteen bits each, so that one multiply weighs all four;
            // and where each source row has anything in it
            packed.resize ((size_t) n);
            span0.assign ((size_t) h, w); span1.assign ((size_t) h, -1);
            eye0.assign ((size_t) h, w); eye1.assign ((size_t) h, -1);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const int i = y * w + x;
                    const int k = (a[i] * (256 - j) + b[i] * j) >> 8;
                    const auto t = (uint64_t) juce::jmin (255, (k * gain) >> 8);
                    const auto r = (uint64_t) ((a[n + i] * (256 - j) + b[n + i] * j) >> 8);
                    packed[(size_t) i] = (uint64_t) s[i] | ((uint64_t) m[i] << 16) | (t << 32) | (r << 48);
                    if (s[i] != 0) { span0[(size_t) y] = juce::jmin (span0[(size_t) y], x); span1[(size_t) y] = x; }
                    if (e[i] != 0) { eye0[(size_t) y] = juce::jmin (eye0[(size_t) y], x); eye1[(size_t) y] = x; }
                }
            mixed.resize ((size_t) w + 1);

            const int FX = juce::roundToInt (data->fx), FY = juce::roundToInt (data->fy), FW = juce::roundToInt (data->fw), FH = juce::roundToInt (data->fh);
            const float sc = f.scale;
            const float ox = data->fw * (1.0f - sc) * 0.49f, oy = data->fh * (1.0f - sc) * 0.35f + f.bob;
            const float sx = data->fw / (float) w * sc, sy = data->fh / (float) h * sc;

            bounds = Rect (FX, FY, FW, FH).getIntersection ({ 0, top, kW, bottom - top });
            if (bounds.isEmpty()) return;
            colour.resize (bounds.getWidth(), bounds.getHeight());
            cover.resize (bounds.getWidth(), bounds.getHeight());
            rows.assign ((size_t) bounds.getHeight(), { 0, 0 });

            const uint32_t cC = data->pal.c, cP = data->pal.p, cS = data->pal.s;
            std::array<uint32_t, 256> inkRamp;
            for (int i = 0; i < 256; ++i) inkRamp[(size_t) i] = scale (cC, 255u - (uint32_t) i) + scale (cP, (uint32_t) i);

            const int du = juce::roundToInt (65536.0f / sx);
            for (int Y = bounds.getY(); Y < bounds.getBottom(); ++Y)
            {
                const float v = ((float) (Y - FY) + 0.5f - oy) / sy - 0.5f;
                const int v0 = juce::jlimit (0, h - 1, (int) std::floor (v)), v1 = juce::jmin (h - 1, v0 + 1);
                const int tv = juce::jlimit (0, 255, (int) ((v - (float) v0) * 256.0f));
                const int lo = juce::jmin (span0[(size_t) v0], span0[(size_t) v1]) - 1, hi = juce::jmax (span1[(size_t) v0], span1[(size_t) v1]) + 1;
                if (hi < lo) continue;
                int x0 = juce::jmax (bounds.getX(), FX + (int) std::floor (ox + ((float) lo + 0.5f) * sx)),
                    x1 = juce::jmin (bounds.getRight(), FX + (int) std::ceil (ox + ((float) hi + 0.5f) * sx) + 1);
                if (Y < coveredAbove) { x0 = juce::jmax (x0, openX0); x1 = juce::jmin (x1, openX1); }     // under the header band
                if (x1 <= x0) continue;
                rows[(size_t) (Y - bounds.getY())] = { x0, x1 };
                int u = juce::roundToInt ((((float) (x0 - FX) + 0.5f - ox) / sx - 0.5f) * 65536.0f);
                const uint8_t* ln = line.row (Y);
                uint32_t* out = colour.row (Y - bounds.getY()) - bounds.getX();
                uint8_t* cov = cover.row (Y - bounds.getY()) - bounds.getX();
                const size_t r0 = (size_t) (v0 * w), r1 = (size_t) (v1 * w);
                constexpr uint64_t lanes = 0x00ff00ff00ff00ffull;
                {
                    const uint64_t* p = packed.data() + r0;
                    const uint64_t* q = packed.data() + r1;
                    const auto wq = (uint64_t) tv, wp = 256 - wq;
                    const int from = juce::jlimit (0, w - 1, lo), to = juce::jlimit (0, w - 1, hi + 2);
                    for (int i = from; i <= to; ++i) mixed[(size_t) i] = ((p[i] * wp + q[i] * wq) >> 8) & lanes;
                }
                const int eyeFrom = juce::jmin (eye0[(size_t) v0], eye0[(size_t) v1]) - 1, eyeTo = juce::jmax (eye1[(size_t) v0], eye1[(size_t) v1]) + 1;
                for (int X = x0; X < x1; ++X, u += du)
                {
                    const int ui = juce::jlimit (0, (w - 2) << 16, u);
                    const int u0 = ui >> 16, tu = (ui >> 8) & 255;
                    const uint64_t at = ((mixed[(size_t) u0] * (uint64_t) (256 - tu) + mixed[(size_t) u0 + 1] * (uint64_t) tu) >> 8) & lanes;
                    const uint32_t outline = lutMask[(size_t) (at & 255u)];
                    cov[X] = (uint8_t) outline;
                    if (outline == 0) { out[X] = 0; continue; }
                    const uint32_t mm = lutMask[(size_t) ((at >> 16) & 255u)];
                    uint32_t c = kBlack;
                    if (mm != 0)
                    {
                        const auto k = (size_t) ((at >> 32) & 255u);
                        const uint32_t A = div255 (juce::jmax ((uint32_t) lutTone[k * 256 + ln[X]], (uint32_t) lutRim[(size_t) (at >> 48)]) * mm);
                        if (A != 0)
                            c = scale (kBlack, 255u - A) + scale (inkRamp[(size_t) div255 (lutHi[k] * mm)], A);
                    }
                    if (u0 >= eyeFrom && u0 <= eyeTo)
                    {
                        const int w11 = (tu * tv) >> 8, w10 = tu - w11, w01 = tv - w11, w00 = 256 - tu - w01;
                        const uint32_t eye = lutMask[(size_t) ((e[r0 + (size_t) u0] * w00 + e[r0 + (size_t) u0 + 1] * w10 + e[r1 + (size_t) u0] * w01 + e[r1 + (size_t) u0 + 1] * w11) >> 8)];
                        if (eye != 0)
                            c = scale (c, 255u - eye) + scale (data->ringed ? kBlack : cS, eye);
                    }
                    out[X] = outline == 255u ? opaque (c) : scale (opaque (c), outline);
                }
            }

            if (data->ringed)                     // a black socket, an iris of rings, the brow's shadow engraved over it
            {
                const float srcW = (float) (w * data->eyeScale), srcH = (float) (h * data->eyeScale);
                const float jaw = f.jaw;
                for (int i = 0; i < 2; ++i)
                {
                    const float side = i == 0 ? -1.0f : 1.0f;
                    const float cx = data->eyeX[i] / srcW * data->fw * sc + ox, cy = data->eyeY[i] / srcH * data->fh * sc + oy;
                    const int hw = (int) (80.0f * sc), hh = (int) (62.0f * sc), bx = (int) (cx - (float) hw), by = (int) (cy - (float) hh);
                    for (int y = by; y < by + 2 * hh; ++y)
                    {
                        const int Y = y + FY;
                        if (Y < bounds.getY() || Y >= bounds.getBottom()) continue;
                        const auto row = rows[(size_t) (Y - bounds.getY())];
                        for (int x = bx; x < bx + 2 * hw; ++x)
                        {
                            const int X = x + FX;
                            if (X < row.first || X >= row.second) continue;
                            const int u0 = juce::jlimit (0, w - 1, (int) (((float) x + 0.5f - ox) / sx)), v0 = juce::jlimit (0, h - 1, (int) (((float) y + 0.5f - oy) / sy));
                            if (e[v0 * w + u0] == 0 && e[v0 * w + juce::jmin (w - 1, u0 + 1)] == 0) continue;
                            const float su = ((float) x + 0.5f - ox) / sx - 0.5f, sv = ((float) y + 0.5f - oy) / sy - 0.5f;
                            const int iu = juce::jlimit (0, w - 2, (int) su), iv = juce::jlimit (0, h - 2, (int) sv);
                            const float tu = juce::jlimit (0.0f, 1.0f, su - (float) iu), tv = juce::jlimit (0.0f, 1.0f, sv - (float) iv);
                            const float ev = ((float) e[iv * w + iu] * (1 - tu) + (float) e[iv * w + iu + 1] * tu) * (1 - tv)
                                           + ((float) e[(iv + 1) * w + iu] * (1 - tu) + (float) e[(iv + 1) * w + iu + 1] * tu) * tv;
                            const float socket = (float) lutMask[(size_t) juce::roundToInt (ev)] / 255.0f;
                            auto cl = [] (float q) { return juce::jlimit (0.0f, 1.0f, q); };
                            const float uu = ((float) x - cx) * side, vv = (float) y - cy;
                            const float topY = -13.0f - uu * 0.30f - 8.0f * jaw + 52.0f * f.blink, bot = 21.0f - uu * 0.16f + 8.0f * jaw;
                            const float mk = socket * cl ((vv - topY) / 2.0f + 0.5f) * cl ((bot - vv) / 2.0f + 0.5f);
                            if (mk <= 0.0f) continue;
                            const float px = cx + f.lookX * 17.0f, py = cy + 3.0f + f.lookY * 6.0f;
                            const float d = std::hypot ((float) x - px, (float) y - py), R = 33.0f + 4.0f * jaw;
                            const float frac = (d - 5.0f) / 14.0f - std::floor ((d - 5.0f) / 14.0f);
                            const float ring = d < 12.0f ? 1.0f : cl (std::abs (frac - 0.5f) * 14.0f - 2.9f + 0.5f);
                            const float iris = cl (R - d + 0.5f);
                            const float slit = cl ((1.0f - std::abs ((float) y - py) / (R + 3.0f)) * (6.5f - 2.0f * jaw) - std::abs ((float) x - px) + 0.5f);
                            const float glow = iris * ring * (1.0f - slit);
                            const float ink = cl (0.80f - (vv - topY) / (24.0f - 8.0f * jaw));
                            const float hat = ink > 0.05f ? cl ((ink - (float) line.row (Y)[X] / 255.0f) * 4.0f + 0.5f) : 0.0f;
                            const auto q = (uint32_t) juce::roundToInt (glow * (1.0f - hat) * mk * 255.0f);
                            if (q == 0) continue;
                            uint32_t& d0 = colour.row (Y - bounds.getY())[X - bounds.getX()];
                            const uint32_t al = d0 >> 24;
                            d0 = scale (d0, 255u - q) + scale (scale (opaque (cS), al), q);
                        }
                    }
                }
            }
        }

        // composites the prepared face into art and shade, inside `clip` (buffer pixels)
        void put (Plane<uint32_t>& art, Plane<uint8_t>& shade, Rect clip) const
        {
            if (data == nullptr || rows.empty()) return;
            const auto r = bounds.getIntersection (clip);
            for (int Y = r.getY(); Y < r.getBottom(); ++Y)
            {
                const auto row = rows[(size_t) (Y - bounds.getY())];
                const int x0 = juce::jmax (row.first, r.getX()), x1 = juce::jmin (row.second, r.getRight());
                if (x1 <= x0) continue;
                const float t = juce::jlimit (0.0f, 1.0f, ((float) Y * 0.5f - data->shadeY0) / juce::jmax (1.0f, data->shadeY1 - data->shadeY0));
                const auto sv = (uint32_t) juce::roundToInt (255.0f + (data->shadeEnd - 255.0f) * t);
                const uint8_t* a = cover.row (Y - bounds.getY()) - bounds.getX();
                uint8_t* s = shade.row (Y);
                overRow (art.row (Y) + x0, colour.row (Y - bounds.getY()) - bounds.getX() + x0, x1 - x0);
                for (int X = x0; X < x1; ++X)
                    s[X] = (uint8_t) div255 ((uint32_t) s[X] * (255u - a[X]) + sv * a[X]);
            }
        }

    private:
        CharacterData* data = nullptr;
        std::vector<uint8_t> lutTone;
        std::vector<uint64_t> packed, mixed;
        std::array<uint8_t, 256> lutHi {}, lutRim {}, lutMask {};
        std::vector<int> span0, span1, eye0, eye1;
        std::vector<std::pair<int, int>> rows;
        Plane<uint32_t> colour;
        Plane<uint8_t> cover;
        Rect bounds;
    };
}
