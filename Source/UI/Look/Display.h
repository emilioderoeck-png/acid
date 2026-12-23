#pragma once
#include "Letters.h"
#include "Objects.h"

// What a page puts on the screen: a list of simple things in logical (980 x 740) coordinates, in the order they are stacked.
// The message thread writes the list; the render thread compares it with the last one and redraws only what changed.
// Two layers: the masses and solid objects (they go through the engraved line screen), then lettering and flat marks on top.
namespace Look
{
    struct Prim
    {
        enum Type : uint8_t { mass, shadowOnly, object, fill, word, cut };
        Type type = fill;
        juce::Path path;                  // mass, shadowOnly, fill
        juce::String text;                // word, cut
        uint32_t colour = 0;              // mass: opaque. fill, word, cut: premultiplied
        float x = 0, y = 0, h = 0, gap = 8, shadow = 0, value = 0, width = 0;
        uint8_t level = 255;              // mass: the light on it
        Solid solid = Solid::ball;
        int n = 0;                        // object: its size in buffer pixels
        uint32_t fg = 0, dark = 0;        // object: its two colours
        Rect bounds;                      // buffer pixels
        uint64_t hash = 0;

        bool front() const { return type == mass || type == shadowOnly || type == object; }
    };

    class List
    {
    public:
        std::vector<Prim> prims;

        void clear() { prims.clear(); }

        void mass (juce::Path p, uint32_t colour, float shadow = 1.0f, uint8_t level = 255)
        {
            Prim q; q.type = Prim::mass; q.colour = opaque (colour); q.shadow = shadow; q.level = level; q.path = std::move (p);
            q.bounds = bounds2x (q.path, x2());
            if (shadow > 0) q.bounds = q.bounds.expanded (96).getIntersection ({ 0, 0, kW, kH });
            add (std::move (q));
        }
        // the soft shade a shape throws, without the shape (`dy` in logical px)
        void shade (juce::Path p, float opacity, float dy)
        {
            Prim q; q.type = Prim::shadowOnly; q.shadow = opacity; q.y = dy; q.path = std::move (p);
            q.bounds = bounds2x (q.path, x2()).expanded (96).getIntersection ({ 0, 0, kW, kH });
            add (std::move (q));
        }
        void object (Solid kind, float cx, float cy, int n, float value, uint32_t fg, uint32_t dark)
        {
            Prim q; q.type = Prim::object; q.solid = kind; q.x = cx; q.y = cy; q.n = n; q.value = (float) juce::roundToInt (value * 400.0f) / 400.0f; q.fg = fg; q.dark = dark;
            if (kind == Solid::ball || kind == Solid::torus) q.value = 0;          // nothing on them turns
            q.bounds = Rect ((int) (cx * 2.0f - (float) n * 0.5f), (int) (cy * 2.0f - (float) n * 0.5f), n, n);
            add (std::move (q));
        }

        void fill (juce::Path p, uint32_t colour, float alpha = 1.0f)
        {
            Prim q; q.type = Prim::fill; q.colour = premult (colour, alpha); q.path = std::move (p);
            q.bounds = bounds2x (q.path, x2());
            add (std::move (q));
        }
        void rect (float x, float y, float w, float h, uint32_t colour, float alpha = 1.0f)
        {
            juce::Path p; p.addRectangle (x, y, w, h); fill (std::move (p), colour, alpha);
        }
        void frame (float x, float y, float w, float h, float thickness, uint32_t colour, float alpha = 1.0f)     // a stroked rectangle
        {
            juce::Path p;
            p.addRectangle (x - thickness * 0.5f, y - thickness * 0.5f, w + thickness, h + thickness);
            p.addRectangle (x + thickness * 0.5f, y + thickness * 0.5f, w - thickness, h - thickness);
            p.setUsingNonZeroWinding (false);
            fill (std::move (p), colour, alpha);
        }
        void stroke (const juce::Path& line, float thickness, uint32_t colour, float alpha = 1.0f, bool round = false)
        {
            juce::Path out;
            juce::PathStrokeType (thickness, juce::PathStrokeType::curved, round ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt)
                .createStrokedPath (out, line, {}, 8.0f);
            fill (std::move (out), colour, alpha);
        }
        void line (float x1, float y1, float x3, float y3, float thickness, uint32_t colour, float alpha = 1.0f)
        {
            juce::Path p; p.startNewSubPath (x1, y1); p.lineTo (x3, y3); stroke (p, thickness, colour, alpha);
        }
        void circle (float cx, float cy, float r, float thickness, uint32_t colour, float alpha = 1.0f)
        {
            juce::Path p; p.addCentredArc (cx, cy, r, r, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true); p.closeSubPath();
            stroke (p, thickness, colour, alpha);
        }
        static float angle (float v) { return juce::degreesToRadians (-135.0f + 270.0f * v); }
        static juce::Point<float> polar (float cx, float cy, float r, float a) { return { cx + r * std::sin (a), cy - r * std::cos (a) }; }
        void arc (float cx, float cy, float r, float v0, float v1, float thickness, uint32_t colour, float alpha = 1.0f)
        {
            if (v1 - v0 < 0.004f) return;
            juce::Path p; p.addCentredArc (cx, cy, r, r, 0.0f, angle (v0), angle (v1), true);
            stroke (p, thickness, colour, alpha);
        }

        // display cut, `y` is the top
        float word (float x, float y, float h, const juce::String& s, uint32_t colour, float gap = 8.0f, float alpha = 1.0f)
        {
            const float w = Letters::get().displayWidth (s, h, gap);
            if (s.isEmpty()) return w;
            Prim q; q.type = Prim::word; q.x = x; q.y = y; q.h = h; q.gap = gap; q.text = s; q.colour = premult (colour, alpha); q.width = w;
            q.bounds = Rect ((int) std::floor (x * 2.0f) - 16, (int) std::floor (y * 2.0f) - 4, (int) std::ceil (w * 2.0f) + 34, (int) std::ceil (h * 2.2f) + 8).getIntersection ({ 0, 0, kW, kH });
            add (std::move (q));
            return w;
        }

        // text cut, `y` is the base line; anchor -1 left, 0 middle, 1 right
        float cut (float x, float y, const juce::String& s, float h, uint32_t colour, int anchor = -1, float alpha = 1.0f)
        {
            const float w = Letters::get().textWidth (s, h);
            if (s.isEmpty()) return w;
            Prim q; q.type = Prim::cut; q.x = anchor == 0 ? x - w * 0.5f : anchor > 0 ? x - w : x; q.y = y; q.h = h; q.text = s; q.colour = premult (colour, alpha); q.width = w;
            const int pad = (int) (h * 0.4f) + 4;
            q.bounds = Rect ((int) std::floor (q.x * 2.0f) - pad, (int) std::floor ((y - h) * 2.0f) - pad, (int) std::ceil (w * 2.0f) + 2 * pad, (int) std::ceil (h * 2.3f) + 2 * pad).getIntersection ({ 0, 0, kW, kH });
            add (std::move (q));
            return w;
        }

    private:
        static uint64_t mixHash (uint64_t h, uint64_t v) { return (h ^ (v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2))) * 0x100000001b3ull; }
        static uint64_t bits (float f) { uint32_t u; std::memcpy (&u, &f, 4); return u; }

        void add (Prim&& q)
        {
            uint64_t h = 1469598103934665603ull;
            h = mixHash (h, (uint64_t) q.type);
            h = mixHash (h, q.colour);
            for (float f : { q.x, q.y, q.h, q.gap, q.shadow, q.value }) h = mixHash (h, bits (f));
            h = mixHash (h, (uint64_t) q.level | ((uint64_t) q.solid << 8) | ((uint64_t) q.n << 16));
            h = mixHash (h, ((uint64_t) q.fg << 32) | q.dark);
            if (q.text.isNotEmpty()) h = mixHash (h, (uint64_t) q.text.hashCode64());
            if (! q.path.isEmpty())
            {
                juce::Path::Iterator it (q.path);
                while (it.next())
                {
                    h = mixHash (h, (uint64_t) it.elementType);
                    if (it.elementType != juce::Path::Iterator::closePath) h = mixHash (h, bits (it.x1) | (bits (it.y1) << 32));
                    if (it.elementType == juce::Path::Iterator::quadraticTo || it.elementType == juce::Path::Iterator::cubicTo) h = mixHash (h, bits (it.x2) | (bits (it.y2) << 32));
                    if (it.elementType == juce::Path::Iterator::cubicTo) h = mixHash (h, bits (it.x3) | (bits (it.y3) << 32));
                }
            }
            q.hash = h;
            prims.push_back (std::move (q));
        }
    };
}
