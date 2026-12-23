#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <vector>

// The little 5 x 7 pixel alphabet that the characters, their names, the captions and the logo are written in.
namespace Monsters
{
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
                { '!', { 4, 4, 4, 4, 4, 0, 4 } },        { '\'', { 4, 4, 8, 0, 0, 0, 0 } },        { '?', { 14, 17, 1, 2, 4, 0, 4 } },      { ':', { 0, 12, 12, 0, 12, 12, 0 } } };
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
}
