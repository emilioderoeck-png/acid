#pragma once
#include "Raster.h"
#include "GlyphData.h"

// The two cuts of the plugin's own letters, as juce::Paths: the display cut (solids minus holes) and the text cut (an even
// pen along a skeleton). No system font is used anywhere. Coordinates are those of the design: glyphs are 100 high.
namespace Look
{
    // "M x y H x V y L .. Q .. C .. Z", absolute commands only: all the glyph tables hold
    inline juce::Path parsePath (const char* s)
    {
        juce::Path p;
        float cx = 0.0f, cy = 0.0f;
        char cmd = 'M';
        const char* c = s;
        auto skip = [&] { while (*c == ' ' || *c == ',') ++c; };
        auto num = [&]
        {
            skip();
            juce::CharPointer_ASCII at (c);
            const auto v = (float) juce::CharacterFunctions::readDoubleValue (at);     // (never follows the host's locale)
            c = at.getAddress();
            return v;
        };
        while (skip(), *c != 0)
        {
            if ((*c >= 'A' && *c <= 'Z')) cmd = *c++;
            switch (cmd)
            {
                case 'M': { cx = num(); cy = num(); p.startNewSubPath (cx, cy); cmd = 'L'; break; }
                case 'L': { cx = num(); cy = num(); p.lineTo (cx, cy); break; }
                case 'H': { cx = num(); p.lineTo (cx, cy); break; }
                case 'V': { cy = num(); p.lineTo (cx, cy); break; }
                case 'Q': { const float a = num(), b = num(); cx = num(); cy = num(); p.quadraticTo (a, b, cx, cy); break; }
                case 'C': { const float a = num(), b = num(), d = num(), e = num(); cx = num(); cy = num(); p.cubicTo (a, b, d, e, cx, cy); break; }
                case 'Z': { p.closeSubPath(); cmd = 'M'; break; }
                default:  return p;
            }
        }
        return p;
    }

    class Letters
    {
    public:
        static const Letters& get() { static const Letters l; return l; }

        // the character as the tables hold it: capitals, accents dropped, anything unknown as a question mark
        static int indexFor (juce::juce_wchar c)
        {
            if (c >= 'a' && c <= 'z') c -= 32;
            if (c >= 0xc0 && c <= 0xff)
            {
                static const char* plain = "AAAAAAACEEEEIIIIDNOOOOOXOUUUUYPSAAAAAAACEEEEIIIIDNOOOOO/OUUUUYPY";
                c = (juce::juce_wchar) plain[c - 0xc0];
            }
            if (c == 0x2019 || c == 0x2018) c = '\'';
            if (c == 0x201c || c == 0x201d) c = '"';
            if (c == 0x2013 || c == 0x2014) c = '-';
            if (c == '\n' || c == '\t') c = ' ';
            if (c < 32 || c > 126) c = '?';
            if (c == '[') c = '(';
            if (c == ']') c = ')';
            if (c == '|' || c == '\\') c = '/';
            if (c == '^' || c == '~' || c == '`') c = '-';
            if (c == '{') c = '(';
            if (c == '}') c = ')';
            if (c == '$' || c == '@') c = '?';
            return (int) c;
        }

        // ---- display cut
        float displayWidth (const juce::String& s, float h, float gap = 8.0f) const
        {
            float w = 0.0f;
            for (auto p = s.getCharPointer(); ! p.isEmpty();) w += display[(size_t) indexFor (p.getAndAdvance())].advance + gap;
            return juce::jmax (0.0f, w - gap) * h / 100.0f;
        }

        // coverage of a word, as 8-bit, in the box `area` (buffer pixels): `t` maps glyph units of the whole word to the buffer
        void renderDisplay (const juce::String& s, float gap, const juce::AffineTransform& t, Rect area, std::vector<uint8_t>& out, std::vector<uint8_t>& holes) const
        {
            const int W = area.getWidth(), H = area.getHeight();
            out.assign ((size_t) (W * H), 0);
            float x = 0.0f;
            for (auto p = s.getCharPointer(); ! p.isEmpty();)
            {
                const auto& g = display[(size_t) indexFor (p.getAndAdvance())];
                const auto tg = juce::AffineTransform::translation (x, 0.0f).followedBy (t);
                x += g.advance + gap;
                if (g.solid.isEmpty()) continue;
                const auto box = g.solid.getBoundsTransformed (tg).getSmallestIntegerContainer().expanded (1).getIntersection (area);
                if (box.isEmpty()) continue;
                holes.assign ((size_t) (box.getWidth() * box.getHeight()), 0);
                if (! g.holes.isEmpty())
                    scanPath (g.holes, tg, box, [&] (int yy, int xx, int n, int a) { std::memset (holes.data() + (yy - box.getY()) * box.getWidth() + (xx - box.getX()), a, (size_t) n); });
                scanPath (g.solid, tg, box, [&] (int yy, int xx, int n, int a)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        const auto cov = div255 ((uint32_t) a * (255u - holes[(size_t) ((yy - box.getY()) * box.getWidth() + (xx + i - box.getX()))]));
                        auto& d = out[(size_t) ((yy - area.getY()) * W + (xx + i - area.getX()))];
                        d = (uint8_t) juce::jmin (255u, d + cov);
                    }
                });
            }
        }

        // ---- text cut
        float textWidth (const juce::String& s, float h) const
        {
            float w = 0.0f;
            for (auto p = s.getCharPointer(); ! p.isEmpty();) w += text[(size_t) indexFor (p.getAndAdvance())].advance + 17.0f;
            return juce::jmax (0.0f, w - 17.0f) * h / 100.0f;
        }

        // the skeleton of a word, in glyph units (the pen is applied by the caller)
        juce::Path textSkeleton (const juce::String& s) const
        {
            juce::Path path;
            float x = 0.0f;
            for (auto p = s.getCharPointer(); ! p.isEmpty();)
            {
                const auto& g = text[(size_t) indexFor (p.getAndAdvance())];
                path.addPath (g.stroke, juce::AffineTransform::translation (x, 0.0f));
                x += g.advance + 17.0f;
            }
            return path;
        }

    private:
        struct Display { float advance = 34.0f; juce::Path solid, holes; };
        struct Text { float advance = 34.0f; juce::Path stroke; };
        std::array<Display, 128> display;
        std::array<Text, 128> text;

        Letters()
        {
            for (auto& d : display) d.advance = 38.0f;
            for (const auto& g : kDisplayGlyphs) display[(size_t) g.c] = { g.advance, parsePath (g.solid), parsePath (g.holes) };
            for (const auto& g : kTextGlyphs) text[(size_t) g.c] = { g.advance, parsePath (g.stroke) };
        }
    };

    // shorten a string to a width: cut with a full stop
    template <typename WidthFn> juce::String fitText (const juce::String& s, float maxW, WidthFn&& widthOf)
    {
        if (widthOf (s) <= maxW) return s;
        auto cut = s;
        while (cut.length() > 1 && widthOf (cut.trimEnd() + ".") > maxW) cut = cut.dropLastCharacters (1);
        return cut.trimEnd() + ".";
    }
}
