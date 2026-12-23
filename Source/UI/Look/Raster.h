#pragma once
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// The pixel buffers and the few hand-written loops everything in the new look is drawn with. Nothing here uses fonts,
// native images or the message thread: it is all plain memory, so the render thread can own it outright.
// Buffers are at 2x the window (1960 x 1480). Colours are 0xAARRGGBB, premultiplied wherever there is an alpha.
namespace Look
{
    inline constexpr int kLogicalW = 980, kLogicalH = 740;
    inline constexpr int kW = kLogicalW * 2, kH = kLogicalH * 2;

    using Rect = juce::Rectangle<int>;
    inline constexpr uint32_t kBlack = 0xff060607;

    // ---------------------------------------------------------------- pixel arithmetic
    inline uint32_t div255 (uint32_t v) { v += 128; return (v + (v >> 8)) >> 8; }

    inline uint32_t scale (uint32_t c, uint32_t a)        // every channel times a/255
    {
        uint32_t rb = (c & 0x00ff00ffu) * a + 0x00800080u;
        rb = ((rb + ((rb >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
        uint32_t ag = ((c >> 8) & 0x00ff00ffu) * a + 0x00800080u;
        ag = (ag + ((ag >> 8) & 0x00ff00ffu)) & 0xff00ff00u;
        return rb | ag;
    }

    inline uint32_t over (uint32_t dst, uint32_t srcPremult) { return srcPremult + scale (dst, 255u - (srcPremult >> 24)); }

    inline uint32_t opaque (uint32_t rgb) { return rgb | 0xff000000u; }
    inline uint32_t premult (uint32_t rgb, float alpha)
    {
        const auto a = (uint32_t) juce::jlimit (0, 255, juce::roundToInt (alpha * 255.0f));
        return (a << 24) | (scale (rgb, a) & 0x00ffffffu);
    }
    inline uint32_t mix (uint32_t a, uint32_t b, float t)
    {
        const auto w = (uint32_t) juce::jlimit (0, 255, juce::roundToInt (t * 255.0f));
        return scale (a, 255u - w) + scale (b, w);
    }

    template <typename T> struct Plane
    {
        std::vector<T> data;
        int w = 0, h = 0;
        void resize (int newW, int newH, T value = T()) { w = newW; h = newH; data.assign ((size_t) w * (size_t) h, value); }
        T* row (int y) { return data.data() + (size_t) y * (size_t) w; }
        const T* row (int y) const { return data.data() + (size_t) y * (size_t) w; }
        void fill (Rect r, T v)
        {
            r = r.getIntersection ({ 0, 0, w, h });
            for (int y = r.getY(); y < r.getBottom(); ++y) std::fill_n (row (y) + r.getX(), r.getWidth(), v);
        }
    };

    // ---------------------------------------------------------------- anti-aliased coverage of a path, a row span at a time
    template <typename F> struct SpanCallback
    {
        F& f;
        int y = 0;
        void setEdgeTableYPos (int newY) { y = newY; }
        void handleEdgeTablePixel (int x, int level) { f (y, x, 1, level); }
        void handleEdgeTablePixelFull (int x) { f (y, x, 1, 255); }
        void handleEdgeTableLine (int x, int width, int level) { f (y, x, width, level); }
        void handleEdgeTableLineFull (int x, int width) { f (y, x, width, 255); }
    };

    template <typename F> void scanPath (const juce::Path& p, const juce::AffineTransform& t, Rect clip, F&& f)
    {
        const auto box = p.getBoundsTransformed (t).getSmallestIntegerContainer().expanded (1).getIntersection (clip);
        if (box.isEmpty()) return;
        juce::EdgeTable et (box, p, t);
        SpanCallback<F> cb { f };
        et.iterate (cb);
    }

    // the logical (980 x 740) to buffer transform
    inline juce::AffineTransform x2() { return juce::AffineTransform::scale (2.0f); }

    inline Rect bounds2x (const juce::Path& p, const juce::AffineTransform& t)
    {
        return p.getBoundsTransformed (t).getSmallestIntegerContainer().expanded (2).getIntersection ({ 0, 0, kW, kH });
    }

    // ---------------------------------------------------------------- soft shadows: coverage at 1/8 size, blurred, stretched back
    struct Soft
    {
        static constexpr int kDown = 8, kMargin = 10;
        std::vector<float> v, tmp;
        int w = 0, h = 0, ox = 0, oy = 0;          // the small buffer's origin, in cells

        // the coverage of `p` (taken to buffer pixels by `to`, then shifted down by dy) around `area`, blurred by 3 cells
        void make (const juce::Path& p, float dy, Rect area, const juce::AffineTransform& to)
        {
            ox = area.getX() / kDown - kMargin;            oy = area.getY() / kDown - kMargin;
            w = (area.getRight() + kDown - 1) / kDown + kMargin - ox;
            h = (area.getBottom() + kDown - 1) / kDown + kMargin - oy;
            v.assign ((size_t) (w * h), 0.0f);
            const auto t = to.translated (0.0f, dy).scaled (1.0f / kDown).translated ((float) -ox, (float) -oy);
            scanPath (p, t, { 0, 0, w, h }, [this] (int y, int x, int n, int a) { for (int i = 0; i < n; ++i) v[(size_t) (y * w + x + i)] = (float) a / 255.0f; });
            blur();
        }

        void blur()
        {
            static const auto kernel = []
            {
                std::array<float, 19> k {};
                float sum = 0.0f;
                for (int i = 0; i < 19; ++i) { const float d = (float) (i - 9); k[(size_t) i] = std::exp (-d * d / 18.0f); sum += k[(size_t) i]; }
                for (auto& e : k) e /= sum;
                return k;
            }();
            // (one tap at a time over a whole row: plain loops the compiler can do several cells at once)
            tmp.assign (v.size(), 0.0f);
            for (int y = 0; y < h; ++y)
            {
                const float* from = v.data() + (size_t) y * (size_t) w;
                float* to = tmp.data() + (size_t) y * (size_t) w;
                for (int i = -9; i <= 9; ++i)
                {
                    const float k = kernel[(size_t) (i + 9)];
                    const int a = juce::jlimit (0, w, -i), b = juce::jlimit (0, w, w - i);
                    for (int x = 0; x < a; ++x) to[x] += k * from[0];
                    for (int x = a; x < b; ++x) to[x] += k * from[x + i];
                    for (int x = juce::jmax (a, b); x < w; ++x) to[x] += k * from[w - 1];
                }
            }
            std::fill (v.begin(), v.end(), 0.0f);
            for (int y = 0; y < h; ++y)
            {
                float* to = v.data() + (size_t) y * (size_t) w;
                for (int i = -9; i <= 9; ++i)
                {
                    const float k = kernel[(size_t) (i + 9)];
                    const float* from = tmp.data() + (size_t) juce::jlimit (0, h - 1, y + i) * (size_t) w;
                    for (int x = 0; x < w; ++x) to[x] += k * from[x];
                }
            }
        }

        // darkens a plane of light by the shadow, a row at a time (the same sum as apply(), for large areas)
        void darken (Plane<uint8_t>& light, Rect clip, float opacity) const
        {
            std::vector<int> line ((size_t) w);
            std::vector<uint8_t> alpha ((size_t) juce::jmax (0, clip.getWidth()));
            for (int y = clip.getY(); y < clip.getBottom(); ++y)
            {
                const float fy = ((float) y + 0.5f) / kDown - 0.5f - (float) oy;
                const int y0 = juce::jlimit (0, h - 1, (int) std::floor (fy)), y1 = juce::jmin (h - 1, y0 + 1);
                const float ty = juce::jlimit (0.0f, 1.0f, fy - (float) y0);
                int any = 0;
                for (int c = 0; c < w; ++c)
                {
                    const float a = v[(size_t) (y0 * w + c)], b = v[(size_t) (y1 * w + c)];
                    line[(size_t) c] = (int) ((a + (b - a) * ty) * opacity * 255.0f * 256.0f);
                    any |= line[(size_t) c] >> 8;
                }
                if (any == 0) continue;
                // one stretch per cell: between two cell values the alpha is a straight ramp
                for (int x = clip.getX(); x < clip.getRight();)
                {
                    const int fx = x * (256 / kDown) + 128 / kDown - 128 - ox * 256;
                    const int c0 = juce::jlimit (0, w - 1, fx >> 8), c1 = juce::jmin (w - 1, c0 + 1), t0 = juce::jlimit (0, 255, fx - c0 * 256);
                    const int count = juce::jmin (clip.getRight() - x, (256 - (fx & 255) + 256 / kDown - 1) / (256 / kDown));
                    const int from = line[(size_t) c0], step = line[(size_t) c1] - from;
                    uint8_t* to = alpha.data() + (x - clip.getX());
                    for (int i = 0; i < count; ++i) to[i] = (uint8_t) juce::jmin (255, (from + ((step * juce::jmin (255, t0 + i * (256 / kDown))) >> 8)) >> 8);
                    x += count;
                }
                uint8_t* d = light.row (y) + clip.getX();
                const uint8_t* a = alpha.data();
                for (int i = 0, n = clip.getWidth(); i < n; ++i)
                {
                    const auto m = (uint16_t) ((uint16_t) d[i] * (uint16_t) (255 - a[i]) + 128);
                    d[i] = (uint8_t) ((uint16_t) (m + (m >> 8)) >> 8);
                }
            }
        }

        // calls f (y, x, alpha 0..255) for every buffer pixel of `clip` the shadow reaches
        template <typename F> void apply (Rect clip, float opacity, F&& f) const
        {
            std::vector<int> line ((size_t) w);
            for (int y = clip.getY(); y < clip.getBottom(); ++y)
            {
                const float fy = ((float) y + 0.5f) / kDown - 0.5f - (float) oy;
                const int y0 = juce::jlimit (0, h - 1, (int) std::floor (fy)), y1 = juce::jmin (h - 1, y0 + 1);
                const float ty = juce::jlimit (0.0f, 1.0f, fy - (float) y0);
                int any = 0;
                for (int c = 0; c < w; ++c)
                {
                    const float a = v[(size_t) (y0 * w + c)], b = v[(size_t) (y1 * w + c)];
                    line[(size_t) c] = (int) ((a + (b - a) * ty) * opacity * 255.0f * 256.0f);
                    any |= line[(size_t) c] >> 8;
                }
                if (any == 0) continue;
                for (int x = clip.getX(); x < clip.getRight(); ++x)
                {
                    const int fx = ((x * 2 + 1) * 256 / (kDown * 2)) - 128 - ox * 256;
                    const int c0 = juce::jlimit (0, w - 1, fx >> 8), c1 = juce::jmin (w - 1, c0 + 1), t = juce::jlimit (0, 255, fx - c0 * 256);
                    const int a = (line[(size_t) c0] + (((line[(size_t) c1] - line[(size_t) c0]) * t) >> 8)) >> 8;
                    if (a > 0) f (y, x, juce::jmin (255, a));
                }
            }
        }
    };
}
