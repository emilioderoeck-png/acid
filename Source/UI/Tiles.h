#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// The background of the six small characters: a wall of tiles of mixed random shapes (squares, circles, diamonds,
// triangles and crosses) that light up when a note is played. Where they light up uses the whole window: the note
// name picks the column (C at the left edge, B at the right) and the octave picks the row (low at the bottom, high
// at the top). Hard notes light a bigger, scattered cluster. The lights fade in steps, like everything else here.
namespace Tiles
{
    constexpr int kCols = 18, kRows = 12;

    class TileField
    {
    public:
        void setTheme (int i)
        {
            theme = juce::jlimit (0, Monsters::kCount - 1, i);
            juce::Random rnd (4242 + theme * 31);
            for (auto& c : cells)
            {
                c.shape = rnd.nextInt (6);
                c.size = 0.58f + 0.30f * rnd.nextFloat();
                c.lit = 0.0f;
            }
            lastTriggers = 0xffffffffu;
            anyLit = false;
        }

        void clear() { for (auto& c : cells) c.lit = 0.0f; anyLit = false; }

        // 15 times a second. Returns true when the picture changed (so the editor knows to repaint).
        bool update (float dt, float level, float hit, unsigned triggers, int note, float vel)
        {
            bool changed = anyLit;
            if (lastTriggers == 0xffffffffu) lastTriggers = triggers;
            if (triggers != lastTriggers)
            {
                const unsigned fresh = std::min (3u, triggers - lastTriggers);
                lastTriggers = triggers;
                for (unsigned k = 0; k < fresh; ++k) light (note, vel);
                sinceNote = 0.0f; changed = true;
            }
            sinceNote += dt;
            if (hit > 0.7f && sinceNote > 0.25f) { light (note, 0.5f + 0.5f * hit); sinceNote = 0.0f; changed = true; }
            (void) level;

            anyLit = false;
            for (auto& c : cells)
                if (c.lit > 0.0f)
                {
                    c.lit -= dt * c.fade;
                    if (c.lit <= 0.02f) c.lit = 0.0f; else anyLit = true;
                }
            return changed || anyLit;
        }

        void draw (juce::Graphics& g, juce::Rectangle<int> area) const
        {
            const float cw = (float) area.getWidth() / (float) kCols, ch = (float) area.getHeight() / (float) kRows;
            const auto& th = Monsters::kThemes[(size_t) theme];
            const auto ink = juce::Colour (th.ink);
            juce::Path path;
            for (int r = 0; r < kRows; ++r)
                for (int c = 0; c < kCols; ++c)
                {
                    const auto& cell = cells[(size_t) (r * kCols + c)];
                    const float s = std::min (cw, ch) * cell.size;
                    const float cx = (float) area.getX() + ((float) c + 0.5f) * cw, cy = (float) area.getY() + ((float) r + 0.5f) * ch;
                    const float step = std::ceil (cell.lit * 4.0f) / 4.0f;             // lights fade in four steps
                    shapePath (path, cell.shape, cx, cy, s * (1.0f + 0.12f * step));
                    if (step > 0.0f)
                    {
                        g.setColour (juce::Colour (cell.col).withAlpha (0.14f + 0.46f * step));
                        g.fillPath (path);
                    }
                    else
                    {
                        g.setColour (ink.withAlpha (0.07f));
                        g.strokePath (path, juce::PathStrokeType (1.0f));
                    }
                }
        }

    private:
        struct Cell { int shape = 0; float size = 0.7f, lit = 0.0f, fade = 2.0f; juce::uint32 col = 0; };

        static void shapePath (juce::Path& p, int shape, float cx, float cy, float s)
        {
            p.clear();
            const float h = s * 0.5f;
            switch (shape)
            {
                case 0: p.addRectangle (cx - h, cy - h, s, s); break;
                case 1: p.addEllipse (cx - h, cy - h, s, s); break;
                case 2: p.addQuadrilateral (cx, cy - h * 1.15f, cx + h * 1.15f, cy, cx, cy + h * 1.15f, cx - h * 1.15f, cy); break;
                case 3: p.addTriangle (cx, cy - h, cx + h, cy + h, cx - h, cy + h); break;
                case 4: p.addTriangle (cx - h, cy - h, cx + h, cy - h, cx, cy + h); break;
                default:
                    p.addRectangle (cx - h * 0.3f, cy - h, h * 0.6f, s);
                    p.addRectangle (cx - h, cy - h * 0.3f, s, h * 0.6f);
                    break;
            }
        }

        void light (int note, float vel)
        {
            vel = juce::jlimit (0.0f, 1.0f, vel);
            const float p = juce::jlimit (0.0f, 1.0f, ((float) note - 24.0f) / 72.0f);
            const float pc = (float) (((note % 12) + 12) % 12) / 11.0f;
            const int cx = juce::roundToInt (pc * (float) (kCols - 1)), cy = juce::roundToInt ((1.0f - p) * (float) (kRows - 1));
            const auto& th = Monsters::kThemes[(size_t) theme];
            const juce::uint32 col = juce::Colour (th.accent).interpolatedWith (juce::Colour (th.neon), p).getARGB();
            const int count = 1 + juce::roundToInt (vel * 6.0f);                  // harder: more tiles
            const int reach = 1 + juce::roundToInt (vel * 2.0f);
            for (int k = 0; k < count; ++k)
            {
                const int x = juce::jlimit (0, kCols - 1, cx + (k == 0 ? 0 : rnd.nextInt (reach * 2 + 1) - reach));
                const int y = juce::jlimit (0, kRows - 1, cy + (k == 0 ? 0 : rnd.nextInt (reach * 2 + 1) - reach));
                auto& c = cells[(size_t) (y * kCols + x)];
                c.lit = 1.0f; c.col = col;
                c.fade = 1.1f + 1.4f * (1.0f - vel) + 0.6f * rnd.nextFloat();
            }
        }

        std::array<Cell, (size_t) (kCols * kRows)> cells;
        int theme = 0;
        unsigned lastTriggers = 0xffffffffu;
        float sinceNote = 9.0f;
        bool anyLit = false;
        juce::Random rnd { 7 };
    };
}
