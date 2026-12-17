#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// The background of the six small characters: circuit traces run across the whole synth, like the copper on a board.
// They only ever run horizontally or vertically and turn through 90 degrees, in different thicknesses and lengths, with
// a few T-junctions that split off short stubs ending in pads. Everything sits on a coarse pixel grid, hard-edged,
// like the rest of the interface. A note fires a bolt of light along a trace: it eases up to speed, surges and slows as
// it goes, leaves a smooth gradient of light behind it (brightest at the front, no leading dot), splits where there is
// a junction, and lights the pad at the end. The traces are laid out in the gaps between the controls: the editor passes
// in where the widgets are and each trace takes the candidate route that crosses the fewest of them. Which trace is chosen follows a fixed pattern (the pitch does not matter); a harder note is faster, with a
// longer trail, and sometimes fires two traces at once.
namespace Cables
{
    constexpr int G = 4;                                    // the pixel grid, in screen pixels

    class CableField
    {
    public:
        void setTheme (int i)
        {
            theme = juce::jlimit (0, Monsters::kCount - 1, i);
            pulses.clear();
            lastTriggers = 0xffffffffu;
            cursor = 0;
            cacheBounds = {};
        }

        // where the controls are (in the same coordinates as draw's area): the traces keep to the gaps between them
        void setObstacles (const std::vector<juce::Rectangle<int>>& r)
        {
            if (r == obstacles) return;
            obstacles = r;
            pulses.clear();
            cacheBounds = {};
        }

        void clear()
        {
            pulses.clear();
            for (auto& t : traces) { std::fill (t.level.begin(), t.level.end(), 0.0f); t.padFlash = 0.0f; }
        }

        // 15 times a second. Returns true when the picture changed (so the editor knows to repaint).
        bool update (float dt, float hit, unsigned triggers, float vel)
        {
            bool changed = false;
            if (lastTriggers == 0xffffffffu) lastTriggers = triggers;
            if (triggers != lastTriggers)
            {
                const unsigned fresh = std::min (2u, triggers - lastTriggers);
                lastTriggers = triggers;
                for (unsigned k = 0; k < fresh; ++k) launch (vel);
                sinceNote = 0.0f; changed = true;
            }
            sinceNote += dt;
            if (hit > 0.7f && sinceNote > 0.3f) { launch (0.5f + 0.5f * hit); sinceNote = 0.0f; changed = true; }

            // the bolts
            std::vector<Pulse> spawned;
            for (auto& p : pulses)
            {
                auto& t = traces[(size_t) p.trace];
                const int n = (int) t.cells.size();
                p.age += dt;
                const float ease = std::min (1.0f, 0.35f + p.age * 2.2f);                       // picks up speed
                const float surge = 1.0f + 0.38f * std::sin (p.age * 6.5f + p.phase);            // and surges and slows as it goes
                p.pos += p.speed * ease * surge * dt;
                if (p.pos < 0.0f || n == 0) continue;
                const int upto = std::min (n - 1, (int) p.pos);
                for (int i = p.head + 1; i <= upto; ++i)
                {
                    t.level[(size_t) i] = 1.0f;
                    t.col = p.col; t.decay = p.decay;
                    for (const auto& b : t.branches)
                        if (b.cell == i) spawned.push_back ({ b.trace, 0.0f, p.speed * 0.85f, 0.0f, p.phase + 1.7f, -1, p.col, p.decay, false });
                }
                p.head = std::max (p.head, upto);
                if (p.pos >= (float) n) { p.done = true; t.padFlash = 1.0f; }
            }
            pulses.erase (std::remove_if (pulses.begin(), pulses.end(), [] (const Pulse& p) { return p.done; }), pulses.end());
            for (auto& p : spawned) pulses.push_back (p);

            // the trails fade
            bool lit = ! pulses.empty();
            for (auto& t : traces)
            {
                const float k = std::exp (-dt * t.decay);
                for (auto& l : t.level)
                    if (l > 0.0f) { l *= k; if (l < 0.06f) l = 0.0f; else lit = true; }
                if (t.padFlash > 0.0f) { t.padFlash -= dt * 2.5f; if (t.padFlash > 0.0f) lit = true; else t.padFlash = 0.0f; }
            }
            return changed || lit;
        }

        void draw (juce::Graphics& g, juce::Rectangle<int> area)
        {
            if (cacheBounds != area) { layout (area); rebuildPaths (area); }
            const auto& th = Monsters::kThemes[(size_t) theme];
            const auto ink = juce::Colour (th.ink), bg = juce::Colour (th.bg);

            for (const auto& t : traces)                                                  // the copper
            {
                g.setColour (ink.withAlpha (0.13f));
                g.strokePath (t.path, juce::PathStrokeType ((float) t.w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
                for (const auto& b : t.branches)                                          // a square where a stub splits off
                    if (b.cell < (int) t.cells.size())
                    {
                        const auto c = t.cells[(size_t) b.cell];
                        g.fillRect (c.x - t.w / 2 - 2, c.y - t.w / 2 - 2, t.w + 4, t.w + 4);
                    }
                if (t.hasPad && ! t.cells.empty())                                        // and a pad at the end
                {
                    const auto c = t.cells.back();
                    const int s = t.w + 8;
                    g.setColour (ink.withAlpha (0.20f));
                    g.fillRect (c.x - s / 2, c.y - s / 2, s, s);
                    g.setColour (bg);
                    g.fillRect (c.x - 2, c.y - 2, 4, 4);
                    if (t.padFlash > 0.0f)
                    {
                        g.setColour (juce::Colour (t.col).withAlpha (0.15f + 0.8f * t.padFlash * t.padFlash));
                        g.fillRect (c.x - s / 2, c.y - s / 2, s, s);
                    }
                }
            }
            for (const auto& t : traces)                                                  // the light: a soft glow under a smooth gradient
            {
                const auto col = juce::Colour (t.col);
                for (size_t i = 0; i < t.cells.size(); ++i)
                {
                    const float l = t.level[i];
                    if (l <= 0.0f) continue;
                    const float e = l * l;                                                // eased, so the front is much brighter than the tail
                    g.setColour (col.withAlpha (0.20f * e));
                    g.fillRect (t.cells[i].x - t.w / 2 - 3, t.cells[i].y - t.w / 2 - 3, t.w + 6, t.w + 6);
                }
                for (size_t i = 0; i < t.cells.size(); ++i)
                {
                    const float l = t.level[i];
                    if (l <= 0.0f) continue;
                    const float e = l * l;
                    g.setColour (col.interpolatedWith (juce::Colours::white, 0.55f * e * e).withAlpha (0.12f + 0.85f * e));
                    g.fillRect (t.cells[i].x - t.w / 2, t.cells[i].y - t.w / 2, t.w, t.w);
                }
            }
        }

    private:
        struct Branch { int cell, trace; };
        struct Trace
        {
            std::vector<juce::Point<float>> corners;       // 0..1 window coordinates
            std::vector<int> cornerCell;                   // which cell each corner is at
            std::vector<juce::Point<int>> cells;           // the pixel grid cells along it, in pixels
            std::vector<float> level;                      // how lit each cell is
            std::vector<Branch> branches;
            std::vector<std::pair<int, int>> pendingBranch; // (corner index, branch trace), resolved on rebuild
            juce::Path path;
            int w = 6;
            bool hasPad = false;
            float padFlash = 0.0f, decay = 1.8f;
            juce::uint32 col = 0xffffffff;
        };
        struct Pulse { int trace; float pos, speed, age, phase; int head; juce::uint32 col; float decay; bool done; };

        static float clamp01 (float v, float lo, float hi) { return std::max (lo, std::min (hi, v)); }

        // a calm trace: long runs, few turns, and every turn only a small step to the next lane
        static Trace candidate (juce::Random& rnd, bool horiz, float laneLo, float laneHi)
        {
            Trace t;
            t.w = 4 + 2 * rnd.nextInt (3);                                              // 4, 6 or 8 pixels: not uniform
            float lane = laneLo + (laneHi - laneLo) * rnd.nextFloat();
            float along = -0.03f;
            auto put = [&] (float a, float c) { t.corners.push_back (horiz ? juce::Point<float> (a, c) : juce::Point<float> (c, a)); };
            put (along, lane);
            int turns = 0;
            while (along < 1.02f)
            {
                along += 0.28f + 0.30f * rnd.nextFloat();
                if (along >= 1.0f || turns >= 3) { put (1.03f, lane); break; }
                put (along, lane);                                                      // run, then turn through 90 degrees
                float next = lane + (rnd.nextBool() ? 1.0f : -1.0f) * (0.05f + 0.12f * rnd.nextFloat());
                if (next < laneLo || next > laneHi) next = lane + (next < laneLo ? 1.0f : -1.0f) * (0.05f + 0.1f * rnd.nextFloat());
                lane = clamp01 (next, 0.04f, 0.96f);
                put (along, lane);
                ++turns;
            }
            return t;
        }

        // how many pixels of a trace's corner polyline lie inside the obstacles (a little margin round each)
        float overlap (const std::vector<juce::Point<float>>& corners, juce::Rectangle<int> area) const
        {
            float total = 0.0f;
            for (size_t i = 1; i < corners.size(); ++i)
            {
                const auto a = corners[i - 1], b = corners[i];
                const float ax = (float) area.getX() + a.x * (float) area.getWidth(), ay = (float) area.getY() + a.y * (float) area.getHeight();
                const float bx = (float) area.getX() + b.x * (float) area.getWidth(), by = (float) area.getY() + b.y * (float) area.getHeight();
                const int steps = std::max (1, (int) (std::max (std::fabs (bx - ax), std::fabs (by - ay)) / 8.0f));
                for (int s = 0; s <= steps; ++s)                                         // sampled every 8 px along the segment
                {
                    const int x = (int) (ax + (bx - ax) * (float) s / (float) steps), y = (int) (ay + (by - ay) * (float) s / (float) steps);
                    for (const auto& o : obstacles)
                        if (o.expanded (5).contains (x, y)) { total += 8.0f; break; }
                }
            }
            return total;
        }

        void layout (juce::Rectangle<int> area)
        {
            traces.clear(); mains.clear();
            pulses.clear();
            juce::Random rnd (31000 + theme * 19);
            const int horizontal = 3, vertical = 2;
            for (int k = 0; k < horizontal + vertical; ++k)
            {
                const bool horiz = k < horizontal;
                const int nLane = horiz ? horizontal : vertical, idx = horiz ? k : k - horizontal;
                const float lo = 0.06f + 0.88f * (float) idx / (float) nLane, hi = 0.06f + 0.88f * (float) (idx + 1) / (float) nLane;
                Trace best;
                float bestScore = 1.0e9f;
                for (int c = 0; c < 70; ++c)                                            // the best of seventy tries
                {
                    auto cand = candidate (rnd, horiz, lo, hi);
                    const float s = overlap (cand.corners, area) + 14.0f * (float) cand.corners.size();
                    if (s < bestScore) { bestScore = s; best = std::move (cand); }
                }
                mains.push_back ((int) traces.size());
                traces.push_back (std::move (best));
            }
            // a couple of T-junctions: a short stub carries on from a bend, turns once and ends in a pad
            for (int b = 0; b < 2; ++b)
            {
                const int parent = mains[(size_t) ((b * 2 + 1) % (int) mains.size())];
                auto& pt = traces[(size_t) parent];
                if (pt.corners.size() < 4) continue;
                Trace bestStub; int bestC = -1; float bestScore = 1.0e9f;
                for (int attempt = 0; attempt < 40; ++attempt)
                {
                    const int c = 1 + rnd.nextInt ((int) pt.corners.size() - 2);
                    const auto p0 = pt.corners[(size_t) c], prev = pt.corners[(size_t) c - 1];
                    if (p0.x < 0.04f || p0.x > 0.96f || p0.y < 0.04f || p0.y > 0.96f) continue;
                    juce::Point<float> dir (p0.x > prev.x ? 1.0f : p0.x < prev.x ? -1.0f : 0.0f, p0.y > prev.y ? 1.0f : p0.y < prev.y ? -1.0f : 0.0f);
                    if (dir.x == 0.0f && dir.y == 0.0f) continue;
                    const juce::Point<float> perp (-dir.y, dir.x);
                    Trace s;
                    s.w = 4 + 2 * rnd.nextInt (2);
                    s.hasPad = true;
                    const float l1 = 0.06f + 0.10f * rnd.nextFloat(), l2 = 0.04f + 0.09f * rnd.nextFloat();
                    const float side = rnd.nextBool() ? 1.0f : -1.0f;
                    auto p1 = p0 + dir * l1;
                    auto p2 = p1 + perp * (side * l2);
                    p1 = { clamp01 (p1.x, 0.03f, 0.97f), clamp01 (p1.y, 0.03f, 0.97f) };
                    p2 = { clamp01 (p2.x, 0.03f, 0.97f), clamp01 (p2.y, 0.03f, 0.97f) };
                    if (std::fabs (dir.x) > 0.0f) { p1.y = p0.y; p2.x = p1.x; } else { p1.x = p0.x; p2.y = p1.y; }   // strictly horizontal / vertical
                    s.corners = { p0, p1, p2 };
                    const float score = overlap (s.corners, area) + 30.0f;
                    if (score < bestScore) { bestScore = score; bestStub = std::move (s); bestC = c; }
                }
                if (bestC < 0) continue;
                traces.push_back (std::move (bestStub));
                traces[(size_t) parent].pendingBranch.push_back ({ bestC, (int) traces.size() - 1 });
            }
            cursor = 0;
        }

        static int snap (float v, int origin) { return origin + (int) std::lround (v / (float) G) * G; }

        void rebuildPaths (juce::Rectangle<int> area)
        {
            cacheBounds = area;
            for (auto& t : traces)
            {
                t.cells.clear(); t.cornerCell.clear(); t.branches.clear(); t.path.clear();
                std::vector<juce::Point<int>> pts;
                for (const auto& c : t.corners)
                    pts.push_back ({ snap (c.x * (float) area.getWidth(), area.getX()), snap (c.y * (float) area.getHeight(), area.getY()) });
                for (size_t i = 0; i < pts.size(); ++i)
                {
                    if (i == 0) t.path.startNewSubPath ((float) pts[i].x, (float) pts[i].y); else t.path.lineTo ((float) pts[i].x, (float) pts[i].y);
                    if (i == 0) { t.cornerCell.push_back (0); t.cells.push_back (pts[0]); continue; }
                    const auto a = pts[i - 1], b = pts[i];
                    const int dx = b.x > a.x ? 1 : b.x < a.x ? -1 : 0, dy = b.y > a.y ? 1 : b.y < a.y ? -1 : 0;
                    const int steps = std::max (std::abs (b.x - a.x), std::abs (b.y - a.y)) / G;
                    for (int s = 1; s <= steps; ++s) t.cells.push_back ({ a.x + dx * G * s, a.y + dy * G * s });
                    t.cornerCell.push_back ((int) t.cells.size() - 1);
                }
                t.level.assign (t.cells.size(), 0.0f);
                for (const auto& pb : t.pendingBranch)
                    t.branches.push_back ({ t.cornerCell[(size_t) pb.first], pb.second });
            }
        }

        void launch (float vel)
        {
            if (mains.empty()) return;
            vel = juce::jlimit (0.0f, 1.0f, vel);
            static const int order[] { 0, 3, 1, 4, 2 };                                    // a fixed pattern over the traces
            const int count = vel > 0.78f ? 2 : 1;                                          // a hard note fires two at once
            const auto& th = Monsters::kThemes[(size_t) theme];
            for (int k = 0; k < count; ++k)
            {
                const int pick = order[(cursor++) % 5] % (int) mains.size();
                const juce::uint32 col = (pick & 1) ? th.neon : th.accent;
                pulses.push_back ({ mains[(size_t) pick], -9.0f * (float) k, 40.0f + 120.0f * vel, 0.0f, (float) pick * 1.3f, -1, col, 2.2f - 1.1f * vel, false });
            }
        }

        std::vector<Trace> traces;
        std::vector<int> mains;
        std::vector<Pulse> pulses;
        std::vector<juce::Rectangle<int>> obstacles;
        juce::Rectangle<int> cacheBounds;
        int theme = 0, cursor = 0;
        unsigned lastTriggers = 0xffffffffu;
        float sinceNote = 9.0f;
    };
}
