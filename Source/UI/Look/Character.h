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

    // an eye as found in a pose's eye plane (source pixels)
    struct EyeSpot { float cx, cy, x, y, w, h; };

    struct CharacterData
    {
        enum class Eyes { ringed, automatic, bars, none };
        enum class Move { sway, still, drift, slow, slices, drool, visor };
        juce::String name;
        Palette pal;
        int w = 0, h = 0, phases = 1, mouths = 1, eyeScale = 1;
        float fx = 0, fy = 0, fw = 0, fh = 0, th = 0.33f, hi = 0.72f, rimWidth = 0.05f, nameHeight = 56.0f;
        float shadeY0 = 160, shadeY1 = 268, shadeEnd = 0, skyX = 541, skyY = 118;
        int behindX0 = 0, behindX1 = 980;       // where it is drawn again in front of the header (logical)
        float hatFrom = 0.07f, hatSpan = 0.05f, hatMin = 0.10f;
        Eyes eyes = Eyes::none;
        Move move = Move::sway;
        bool scanGlass = false;
        float mouthX = 0, mouthY = 0;
        // planes of each pose after the first five (tone, rim, mask, eye, outline), or -1
        int planes = 5, glassPlane = -1, bandPlane = -1, solidPlane = -1, engravedPlane = -1;
        std::vector<std::vector<EyeSpot>> spots;           // per pose, found when it is decoded
        float eyeX[2] { 0, 0 }, eyeY[2] { 0, 0 };
        std::vector<std::pair<const char*, size_t>> blocks;
        std::vector<std::vector<uint8_t>> poses;           // decoded as they are first needed: `planes` of w x h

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
            c->eyes = eyes[0] == "ringed" ? Eyes::ringed : eyes[0] == "auto" ? Eyes::automatic : eyes[0] == "bars" ? Eyes::bars : Eyes::none;
            if (keys.containsKey ("hat"))
            {
                const auto hat = nums ("hat");
                c->hatFrom = num (hat, 0); c->hatSpan = num (hat, 1); c->hatMin = num (hat, 2);
            }
            const auto move = keys["move"];
            c->move = move == "still" ? Move::still : move == "drift" ? Move::drift : move == "slow" ? Move::slow
                    : move == "slices" ? Move::slices : move == "drool" ? Move::drool : move == "visor" ? Move::visor : Move::sway;
            c->scanGlass = keys["glass"] == "scan";
            c->mouthX = num (nums ("mouth"), 0); c->mouthY = num (nums ("mouth"), 1);
            for (const auto& extra : nums ("extra"))
            {
                int* slot = extra == "glass" ? &c->glassPlane : extra == "band" ? &c->bandPlane : extra == "solid" ? &c->solidPlane
                          : extra == "engraved" ? &c->engravedPlane : nullptr;
                if (slot != nullptr) *slot = c->planes;
                if (extra.isNotEmpty()) ++c->planes;
            }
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
            c->spots.resize (c->blocks.size());
            return c;
        }

        size_t poseIndex (int phase, int mouth) const { return (size_t) (juce::jlimit (0, phases - 1, phase) * mouths + juce::jlimit (0, mouths - 1, mouth)); }

        const uint8_t* pose (int phase, int mouth)
        {
            const auto i = poseIndex (phase, mouth);
            auto& out = poses[i];
            if (out.empty())
            {
                const size_t n = (size_t) w * (size_t) h * (size_t) planes;
                out.assign (n, 0);
                juce::MemoryInputStream in (blocks[i].first, blocks[i].second, false);
                juce::GZIPDecompressorInputStream z (&in, false, juce::GZIPDecompressorInputStream::zlibFormat);
                for (size_t got = 0; got < n;)
                {
                    const int r = z.read (out.data() + got, (int) (n - got));
                    if (r <= 0) break;
                    got += (size_t) r;
                }
                for (size_t y = 0; y < (size_t) h * (size_t) planes; ++y)          // undo the row deltas
                {
                    uint8_t* row = out.data() + y * (size_t) w;
                    for (int x = 1; x < w; ++x) row[x] = (uint8_t) (row[x] + row[x - 1]);
                }
                if (eyes == Eyes::automatic || eyes == Eyes::bars) findEyes (out.data() + 3 * (size_t) w * (size_t) h, spots[i]);
            }
            return out.data();
        }

        // the separate patches of the eye plane
        void findEyes (const uint8_t* e, std::vector<EyeSpot>& found) const
        {
            std::vector<uint8_t> seen ((size_t) w * (size_t) h, 0);
            std::vector<int> open;
            for (int start = 0; start < w * h; ++start)
            {
                if (e[start] < 128 || seen[(size_t) start] != 0) continue;
                int n = 0, x0 = w, y0 = h, x1 = 0, y1 = 0;
                double sx = 0, sy = 0;
                open.assign (1, start);
                seen[(size_t) start] = 1;
                while (! open.empty())
                {
                    const int at = open.back(); open.pop_back();
                    const int x = at % w, y = at / w;
                    ++n; sx += x; sy += y;
                    x0 = juce::jmin (x0, x); x1 = juce::jmax (x1, x); y0 = juce::jmin (y0, y); y1 = juce::jmax (y1, y);
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                        {
                            const int xx = x + dx, yy = y + dy;
                            if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                            const int to = yy * w + xx;
                            if (e[to] >= 128 && seen[(size_t) to] == 0) { seen[(size_t) to] = 1; open.push_back (to); }
                        }
                }
                if (n >= 17 && found.size() < 12)
                    found.push_back ({ (float) (sx / n), (float) (sy / n), (float) x0, (float) y0, (float) (x1 - x0 + 1), (float) (y1 - y0 + 1) });
            }
        }
    };

    struct FaceState
    {
        int phase = 0;
        float jaw = 0, gain = 1, lookX = 0, lookY = 0, bob = 0, scale = 1, blink = 0;
        float drift = 0;            // sideways, window px
        int slip = 0;               // which of the torn-picture moments this is, 0 for none
        float runner = -1;          // the light along the visor, 0..1 across it, or -1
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
                const float col = sm (kt, d->th, 0.03f), wv = juce::jlimit (0.0f, 1.0f, (kt - d->hatFrom) / (d->th - d->hatSpan));
                const bool hatched = kt < d->th + 0.01f && kt > d->hatMin;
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

            using Eyes = CharacterData::Eyes;
            auto plane = [&] (const uint8_t* from, int index) { return index >= 0 ? from + (size_t) index * (size_t) n : nullptr; };
            const uint8_t* pose = j > 128 ? b : a;
            const uint8_t* glass = plane (pose, data->glassPlane);
            const uint8_t* band = plane (pose, data->bandPlane);
            const uint8_t* solid = plane (pose, data->solidPlane);
            const uint8_t* cut = plane (pose, data->engravedPlane);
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
                    if (e[i] != 0 || (glass != nullptr && glass[i] != 0) || (solid != nullptr && solid[i] != 0) || (cut != nullptr && cut[i] != 0))
                    { eye0[(size_t) y] = juce::jmin (eye0[(size_t) y], x); eye1[(size_t) y] = x; }
                }
            mixed.resize ((size_t) w + 1);

            const int FX = juce::roundToInt (data->fx), FY = juce::roundToInt (data->fy), FW = juce::roundToInt (data->fw), FH = juce::roundToInt (data->fh);
            const float sc = f.scale;
            const float ox = data->fw * (1.0f - sc) * 0.49f + f.drift * 2.0f, oy = data->fh * (1.0f - sc) * 0.35f + f.bob;
            const float sx = data->fw / (float) w * sc, sy = data->fh / (float) h * sc;

            bounds = Rect (FX - 40, FY, FW + 80, FH).getIntersection ({ 0, top, kW, bottom - top });
            if (bounds.isEmpty()) return;
            colour.resize (bounds.getWidth(), bounds.getHeight());
            cover.resize (bounds.getWidth(), bounds.getHeight());
            rows.assign ((size_t) bounds.getHeight(), { 0, 0 });

            const uint32_t cC = opaque (data->pal.c), cP = opaque (data->pal.p), cS = opaque (data->pal.s);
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
                    if (u0 >= eyeFrom && u0 <= eyeTo)      // glass, signal colour and eyes: only where a row has any
                    {
                        const int w11 = (tu * tv) >> 8, w10 = tu - w11, w01 = tv - w11, w00 = 256 - tu - w01;
                        auto four = [&] (const uint8_t* q) { return (size_t) ((q[r0 + (size_t) u0] * w00 + q[r0 + (size_t) u0 + 1] * w10 + q[r1 + (size_t) u0] * w01 + q[r1 + (size_t) u0 + 1] * w11) >> 8); };
                        if (glass != nullptr)
                        {
                            const uint32_t g = lutMask[four (glass)];
                            if (g != 0)            // black glass: engraved glare, nothing else
                            {
                                float q = 0.0f;
                                if (data->scanGlass)
                                {
                                    const float ph = (float) (Y - FY) / 11.0f;
                                    q = 0.558f * juce::jlimit (0.0f, 1.0f, (std::abs (ph - std::floor (ph) - 0.5f) - 0.33f) * 10.0f);
                                }
                                else if (band != nullptr)
                                    q = 0.945f * ((float) four (band) / 255.0f) * juce::jlimit (0.0f, 1.0f, (0.78f - (float) ln[X] / 255.0f) * 4.0f + 0.5f);
                                uint32_t lit = kBlack + (scale (cC, (uint32_t) (q * 255.0f)) & 0x00ffffffu);
                                if (f.runner >= 0.0f)
                                {
                                    const float d = std::abs ((float) (X - FX) / (float) FW - (0.3f + 0.4f * f.runner));
                                    if (d < 0.013f) lit = mix (lit, cP, 0.75f);
                                }
                                c = scale (c, 255u - g) + scale (lit, g);
                            }
                        }
                        if (solid != nullptr)
                        {
                            const uint32_t t = lutMask[four (solid)];
                            if (t != 0)
                            {
                                uint32_t lit = cS;
                                if (f.runner >= 0.0f && std::abs ((float) (X - FX) / (float) FW - (0.3f + 0.4f * f.runner)) < 0.013f) lit = cP;
                                c = scale (c, 255u - t) + scale (lit, t);
                            }
                        }
                        if (cut != nullptr)
                        {
                            const uint32_t t = lutMask[four (cut)];
                            if (t != 0)
                            {
                                const float k = (float) ((at >> 32) & 255u) / 150.0f;
                                const float q = juce::jlimit (0.0f, 1.0f, (juce::jlimit (0.25f, 1.0f, k / 0.34f) - (float) ln[X] / 255.0f * 0.9f) * 4.0f + 0.5f);
                                c = scale (c, 255u - t) + scale (mix (kBlack, cS, q), t);
                            }
                        }
                        if (data->eyes != Eyes::none)
                        {
                            const uint32_t eye = lutMask[four (e)];
                            if (eye != 0)          // the socket is black; what glows in it is drawn after
                                c = scale (c, 255u - eye) + scale (kBlack, eye);
                        }
                    }
                    out[X] = outline == 255u ? opaque (c) : scale (opaque (c), outline);
                }
            }

            if (data->eyes == Eyes::automatic || data->eyes == Eyes::bars)
                drawEyes (f, e, data->spots[data->poseIndex (f.phase, j > 128 ? 1 : 0)], line, ox, oy, sx, sy, cS);

            if (data->eyes == Eyes::ringed)       // a black socket, an iris of rings, the brow's shadow engraved over it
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

        // the torn picture: three slices of the head slip sideways for a moment (accents)
        void slipRows (int which)
        {
            if (which == 0 || rows.empty()) return;
            const int H = (int) rows.size(), W = bounds.getWidth();
            std::vector<uint32_t> c ((size_t) W);
            std::vector<uint8_t> a ((size_t) W);
            static const int shifts[2][3] = { { 22, -12, 16 }, { -10, 28, -8 } };
            for (int i = 0; i < 3; ++i)
            {
                const int top = H * (22 + i * 23) / 100, height = H * (which == 1 ? 9 : 6) / 100, dx = shifts[(which - 1) & 1][i];
                for (int y = top; y < juce::jmin (H, top + height); ++y)
                {
                    auto& row = rows[(size_t) y];
                    const int x0 = row.first - bounds.getX(), x1 = row.second - bounds.getX();
                    const int to0 = juce::jlimit (0, W, x0 + dx), to1 = juce::jlimit (0, W, x1 + dx);
                    if (to1 <= to0) continue;
                    std::copy (colour.row (y), colour.row (y) + W, c.begin());
                    std::copy (cover.row (y), cover.row (y) + W, a.begin());
                    for (int x = to0; x < to1; ++x) { colour.row (y)[x] = c[(size_t) (x - dx)]; cover.row (y)[x] = a[(size_t) (x - dx)]; }
                    row = { bounds.getX() + to0, bounds.getX() + to1 };
                }
            }
        }

        // copies the prepared rows [top, bottom) into a picture of their own (premultiplied colour and coverage), whose
        // corner is at (left, 0) of the buffer
        void keep (Plane<uint32_t>& c, Plane<uint8_t>& a, int left, int top, int bottom) const
        {
            for (int Y = juce::jmax (0, top); Y < juce::jmin (c.h, bottom); ++Y)
            {
                std::fill_n (c.row (Y), (size_t) c.w, 0u);
                std::fill_n (a.row (Y), (size_t) a.w, (uint8_t) 0);
                const int i = Y - bounds.getY();
                if (i < 0 || i >= (int) rows.size()) continue;
                const int x0 = juce::jmax (rows[(size_t) i].first, left), x1 = juce::jmin (rows[(size_t) i].second, left + c.w);
                if (x1 <= x0) continue;
                std::copy_n (colour.row (i) + (x0 - bounds.getX()), x1 - x0, c.row (Y) + (x0 - left));
                std::copy_n (cover.row (i) + (x0 - bounds.getX()), x1 - x0, a.row (Y) + (x0 - left));
            }
        }

        // the prepared face as one picture whose corner is at (left, originY) of the window (it may stick out of it)
        void keepAt (uint32_t* to, int stride, int width, int height, int left, int originY) const
        {
            for (int y = 0; y < height; ++y)
            {
                const int i = originY + y - bounds.getY();
                if (i < 0 || i >= (int) rows.size()) continue;
                const int x0 = juce::jmax (rows[(size_t) i].first, left), x1 = juce::jmin (rows[(size_t) i].second, left + width);
                if (x1 > x0) std::copy_n (colour.row (i) + (x0 - bounds.getX()), x1 - x0, to + (size_t) y * (size_t) stride + (x0 - left));
            }
        }

        // nothing left but the hole the head tore itself out of: black, in its exact outline, edged in the pale colour
        void makeHole()
        {
            if (data == nullptr || rows.empty()) return;
            const int H = (int) rows.size(), W = bounds.getWidth();
            auto inside = [&] (int X, int y) { return y >= 0 && y < H && X >= rows[(size_t) y].first && X < rows[(size_t) y].second && cover.row (y)[X - bounds.getX()] >= 128; };
            const uint32_t pale = opaque (data->pal.p);
            constexpr int e = 3;                       // the edge, buffer pixels
            for (int y = 0; y < H; ++y)
                for (int X = rows[(size_t) y].first; X < rows[(size_t) y].second; ++X)
                {
                    const uint32_t a = cover.row (y)[X - bounds.getX()];
                    uint32_t& c = colour.row (y)[X - bounds.getX()];
                    if (a == 0) continue;
                    const bool edge = a >= 128 && ! (inside (X - e, y) && inside (X + e, y) && inside (X, y - e) && inside (X, y + e));
                    c = scale (edge ? pale : opaque (kBlack), a);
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
        // eyes found in the pose: rings and a slit (or horizontal bars cut by the slit), the brow's shadow engraved over them
        void drawEyes (const FaceState& f, const uint8_t* e, const std::vector<EyeSpot>& spots, const Plane<uint8_t>& line,
                       float ox, float oy, float sx, float sy, uint32_t cS)
        {
            const int w = data->w, h = data->h;
            const int FX = juce::roundToInt (data->fx), FY = juce::roundToInt (data->fy);
            auto cl = [] (float q) { return juce::jlimit (0.0f, 1.0f, q); };
            auto frac = [] (float v) { return v - std::floor (v); };
            std::vector<float> cov, top;
            for (const auto& spot : spots)
            {
                const float bw = spot.w * sx, bh = spot.h * sy;
                const float cx = ox + (spot.cx + 0.5f) * sx + f.lookX * bw * 0.12f, cy = oy + (spot.cy + 0.5f) * sy + f.lookY * 4.0f;
                const float Rr = juce::jmax (bh * 0.62f, 16.0f), st = juce::jmax (4.2f, Rr / 3.0f);
                const int x0 = (int) std::floor (ox + spot.x * sx) - 2, x1 = (int) std::ceil (ox + (spot.x + spot.w) * sx) + 2;
                const int y0 = (int) std::floor (oy + spot.y * sy) - 2, y1 = (int) std::ceil (oy + (spot.y + spot.h) * sy) + 2;
                const int W = x1 - x0, H = y1 - y0;
                if (W <= 0 || H <= 0 || W > 600 || H > 400) continue;
                cov.assign ((size_t) (W * H), 0.0f);
                top.assign ((size_t) W, (float) y0);
                for (int x = 0; x < W; ++x)
                {
                    bool found = false;
                    for (int y = 0; y < H; ++y)
                    {
                        const float su = ((float) (x0 + x) + 0.5f - ox) / sx - 0.5f, sv = ((float) (y0 + y) + 0.5f - oy) / sy - 0.5f;
                        const int iu = juce::jlimit (0, w - 2, (int) su), iv = juce::jlimit (0, h - 2, (int) sv);
                        const float tu = cl (su - (float) iu), tv = cl (sv - (float) iv);
                        const float ev = ((float) e[iv * w + iu] * (1 - tu) + (float) e[iv * w + iu + 1] * tu) * (1 - tv)
                                       + ((float) e[(iv + 1) * w + iu] * (1 - tu) + (float) e[(iv + 1) * w + iu + 1] * tu) * tv;
                        const float m = (float) lutMask[(size_t) juce::roundToInt (ev)] / 255.0f;
                        cov[(size_t) (y * W + x)] = m;
                        if (! found && m > 0.5f) { found = true; top[(size_t) x] = (float) (y0 + y); }
                    }
                }
                const float lid = oy + spot.y * sy + f.blink * bh * 1.15f;
                for (int y = 0; y < H; ++y)
                {
                    const int Y = y0 + y + FY;
                    if (Y < bounds.getY() || Y >= bounds.getBottom()) continue;
                    const auto row = rows[(size_t) (Y - bounds.getY())];
                    for (int x = 0; x < W; ++x)
                    {
                        const int X = x0 + x + FX;
                        float m = cov[(size_t) (y * W + x)];
                        if (m <= 0.0f || X < row.first || X >= row.second) continue;
                        const float yy = (float) (y0 + y), xx = (float) (x0 + x);
                        m *= cl ((yy - lid) / 2.0f + 0.5f);
                        const float brow = top[(size_t) x];
                        float q;
                        if (data->eyes == CharacterData::Eyes::bars)
                            q = cl (std::abs (frac ((yy - brow) / st) - 0.5f) * st - st * 0.16f + 0.5f) * (1.0f - cl (Rr * 0.16f - std::abs (xx - cx) + 0.5f)) * m;
                        else
                        {
                            const float d = std::hypot (xx - cx, yy - cy);
                            const float ring = d < st * 0.9f ? 1.0f : cl (std::abs (frac ((d - st * 0.42f) / st) - 0.5f) * st - st * 0.21f + 0.5f);
                            const float slit = cl ((1.0f - std::abs (yy - cy) / (Rr + 3.0f)) * (Rr * 0.19f) - std::abs (xx - cx) + 0.5f);
                            const float ink = cl (0.85f - (yy - brow) / (bh * 0.42f));
                            const float hat = ink > 0.05f ? cl ((ink - (float) line.row (Y)[X] / 255.0f) * 4.0f + 0.5f) : 0.0f;
                            q = cl (Rr - d + 0.5f) * ring * (1.0f - slit) * (1.0f - hat) * m;
                        }
                        const auto a = (uint32_t) juce::roundToInt (q * 255.0f);
                        if (a == 0) continue;
                        uint32_t& d0 = colour.row (Y - bounds.getY())[X - bounds.getX()];
                        const uint32_t al = d0 >> 24;
                        d0 = scale (d0, 255u - a) + scale (scale (cS, al), a);
                    }
                }
            }
        }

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
