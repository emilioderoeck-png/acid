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
            bool horiz = true, hasPad = false;
            float padFlash = 0.0f, decay = 1.8f;
            juce::uint32 col = 0xffffffff;
        };
        struct Pulse { int trace; float pos, speed, age, phase; int head; juce::uint32 col; float decay; bool done; };

        static float clamp01 (float v, float lo, float hi) { return std::max (lo, std::min (hi, v)); }

        // ---- where the controls are, as a 4 px occupancy grid (with a small margin round every control)
        void buildOcc (juce::Rectangle<int> area)
        {
            occArea = area;
            gw = area.getWidth() / 4 + 2; gh = area.getHeight() / 4 + 2;
            occ.assign ((size_t) (gw * gh), 0);
            for (auto o : obstacles)
            {
                o = o.expanded (4);
                for (int y = (o.getY() - area.getY()) / 4; y <= (o.getBottom() - area.getY()) / 4; ++y)
                    for (int x = (o.getX() - area.getX()) / 4; x <= (o.getRight() - area.getX()) / 4; ++x)
                        if (x >= 0 && x < gw && y >= 0 && y < gh) occ[(size_t) (y * gw + x)] = 1;
            }
        }

        bool blockedAt (float px, float py) const
        {
            const int x = (int) std::floor ((px - (float) occArea.getX()) / 4.0f), y = (int) std::floor ((py - (float) occArea.getY()) / 4.0f);
            return x >= 0 && x < gw && y >= 0 && y < gh && occ[(size_t) (y * gw + x)] != 0;
        }

        static float alongOf (juce::Point<float> p, bool horiz) { return horiz ? p.x : p.y; }
        static float crossOf (juce::Point<float> p, bool horiz) { return horiz ? p.y : p.x; }
        static juce::Point<float> at (bool horiz, float a, float c) { return horiz ? juce::Point<float> (a, c) : juce::Point<float> (c, a); }

        // the lane a trace is in at a given position along it
        static float laneAt (const Trace& t, float a)
        {
            float lane = crossOf (t.corners.front(), t.horiz);
            for (const auto& c : t.corners)
            {
                if (alongOf (c, t.horiz) > a) break;
                lane = crossOf (c, t.horiz);
            }
            return lane;
        }

        // The best route across the window for one trace, found with dynamic programming: the window is cut into a few
        // columns of different widths, every column picks a lane, and a change of lane costs a bend. A step through a
        // control costs a lot, being close to a trace that is already there costs some, and a pull towards its own
        // ideal lane (plus a little noise) keeps the traces spread out while every layout still comes out different.
        Trace route (juce::Random& rnd, juce::Rectangle<int> area, bool horiz, float ideal, const std::vector<Trace>& placed)
        {
            const float A = (float) (horiz ? area.getWidth() : area.getHeight()), C = (float) (horiz ? area.getHeight() : area.getWidth());
            std::vector<float> cuts { 0.0f };
            while (cuts.back() < 1.0f)
            {
                float n = cuts.back() + 0.15f + 0.17f * rnd.nextFloat();
                cuts.push_back (n > 0.88f ? 1.0f : n);
            }
            constexpr int LN = 41;
            const int NC = (int) cuts.size() - 1;
            auto lane = [] (int i) { return 0.03f + 0.94f * (float) i / (float) (LN - 1); };
            auto px = [&] (float a, float c)
            {
                return horiz ? juce::Point<float> ((float) area.getX() + a * A, (float) area.getY() + c * C)
                             : juce::Point<float> ((float) area.getX() + c * C, (float) area.getY() + a * A);
            };
            std::vector<std::array<float, LN>> cost ((size_t) NC), dp ((size_t) NC);
            std::vector<std::array<int, LN>> from ((size_t) NC);
            for (int j = 0; j < NC; ++j)
            {
                const float a0 = cuts[(size_t) j], a1 = cuts[(size_t) j + 1];
                const int steps = std::max (1, (int) ((a1 - a0) * A / 6.0f));
                for (int i = 0; i < LN; ++i)
                {
                    float s = 0.0f;
                    for (int k = 0; k <= steps; ++k)
                    {
                        const float a = a0 + (a1 - a0) * (float) k / (float) steps;
                        const auto p = px (a, lane (i));
                        if (blockedAt (p.x, p.y)) s += 40.0f;
                        for (const auto& o : placed)
                            if (o.horiz == horiz)
                            {
                                const float d = std::fabs (lane (i) - laneAt (o, a)) * C;
                                if (d < 100.0f) s += (100.0f - d) * 0.35f;
                            }
                        s += 30.0f * std::fabs (lane (i) - ideal) + 1.5f * rnd.nextFloat();
                    }
                    cost[(size_t) j][(size_t) i] = s;
                }
            }
            for (int i = 0; i < LN; ++i) { dp[0][(size_t) i] = cost[0][(size_t) i]; from[0][(size_t) i] = i; }
            for (int j = 1; j < NC; ++j)
                for (int i2 = 0; i2 < LN; ++i2)
                {
                    float bestV = 1.0e30f; int bestI = i2;
                    for (int i = 0; i < LN; ++i)
                    {
                        float v = dp[(size_t) j - 1][(size_t) i];
                        if (i != i2)
                        {
                            v += 70.0f + 260.0f * std::fabs (lane (i) - lane (i2));                       // a bend, and a long one costs more
                            for (int k = std::min (i, i2); k <= std::max (i, i2); ++k)
                            {
                                const auto p = px (cuts[(size_t) j], lane (k));
                                if (blockedAt (p.x, p.y)) v += 40.0f;
                            }
                        }
                        if (v < bestV) { bestV = v; bestI = i; }
                    }
                    dp[(size_t) j][(size_t) i2] = bestV + cost[(size_t) j][(size_t) i2];
                    from[(size_t) j][(size_t) i2] = bestI;
                }
            int cur = 0; float bv = 1.0e30f;
            for (int i = 0; i < LN; ++i) if (dp[(size_t) NC - 1][(size_t) i] < bv) { bv = dp[(size_t) NC - 1][(size_t) i]; cur = i; }
            std::vector<int> pick ((size_t) NC);
            for (int j = NC - 1; j >= 0; --j) { pick[(size_t) j] = cur; cur = from[(size_t) j][(size_t) cur]; }

            Trace t;
            t.horiz = horiz;
            t.w = 4 + 2 * rnd.nextInt (3);                                                              // 4, 6 or 8 pixels: not uniform
            t.corners.push_back (at (horiz, -0.03f, lane (pick[0])));
            for (int j = 1; j < NC; ++j)
                if (pick[(size_t) j] != pick[(size_t) j - 1])
                {
                    t.corners.push_back (at (horiz, cuts[(size_t) j], lane (pick[(size_t) j - 1])));       // run, then turn through 90 degrees
                    t.corners.push_back (at (horiz, cuts[(size_t) j], lane (pick[(size_t) j])));
                }
            t.corners.push_back (at (horiz, 1.03f, lane (pick[(size_t) NC - 1])));                     // both ends run off the window
            return t;
        }

        float blockedLength (const std::vector<juce::Point<float>>& corners, juce::Rectangle<int> area) const
        {
            float total = 0.0f;
            for (size_t i = 1; i < corners.size(); ++i)
            {
                const auto a = corners[i - 1], b = corners[i];
                const float ax = (float) area.getX() + a.x * (float) area.getWidth(), ay = (float) area.getY() + a.y * (float) area.getHeight();
                const float bx = (float) area.getX() + b.x * (float) area.getWidth(), by = (float) area.getY() + b.y * (float) area.getHeight();
                const int steps = std::max (1, (int) (std::max (std::fabs (bx - ax), std::fabs (by - ay)) / 8.0f));
                for (int s = 0; s <= steps; ++s)
                    if (blockedAt (ax + (bx - ax) * (float) s / (float) steps, ay + (by - ay) * (float) s / (float) steps)) total += 8.0f;
            }
            return total;
        }

        void layout (juce::Rectangle<int> area)
        {
            traces.clear(); mains.clear();
            pulses.clear();
            buildOcc (area);
            juce::Random rnd (31000 + theme * 19);
            // three across and two down, in an interleaved order; each aims at the middle of its own band, a little off
            struct Slot { bool horiz; float ideal; };
            const float hj = 0.07f * (rnd.nextFloat() - 0.5f), vj = 0.10f * (rnd.nextFloat() - 0.5f);
            const Slot slots[5] { { true, 0.17f + hj + 0.03f * rnd.nextFloat() }, { false, 0.25f + vj }, { true, 0.50f + hj }, { false, 0.75f + vj },
                                  { true, 0.83f + hj - 0.03f * rnd.nextFloat() } };
            for (const auto& s : slots)
            {
                auto tr = route (rnd, area, s.horiz, s.ideal, traces);
                mains.push_back ((int) traces.size());
                traces.push_back (std::move (tr));
            }

            // two T-junctions: a branch splits off a trace, steps aside once and runs out to the edge of the window
            for (int b = 0; b < 2; ++b)
            {
                const int parent = mains[(size_t) ((b * 2 + 1) % (int) mains.size())];
                const bool horiz = traces[(size_t) parent].horiz;
                Trace bestStub; float bestJa = 0.5f, bestScore = 1.0e9f;
                for (int attempt = 0; attempt < 60; ++attempt)
                {
                    const float ja = 0.2f + 0.6f * rnd.nextFloat();
                    const float lane = laneAt (traces[(size_t) parent], ja);
                    const float side = rnd.nextBool() ? 1.0f : -1.0f, edge = rnd.nextBool() ? 1.03f : -0.03f;
                    const float step = 0.08f + 0.14f * rnd.nextFloat();
                    const float lane2 = clamp01 (lane + side * step, 0.03f, 0.97f);
                    Trace s;
                    s.horiz = horiz;
                    s.w = 4 + 2 * rnd.nextInt (2);
                    s.corners = { at (horiz, ja, lane), at (horiz, ja, lane2), at (horiz, edge, lane2) };
                    const float score = blockedLength (s.corners, area) + 20.0f * std::fabs (ja - 0.5f);
                    if (score < bestScore) { bestScore = score; bestStub = std::move (s); bestJa = ja; }
                }
                if (bestScore > 90.0f) continue;                                                         // nowhere clean to put it: leave it out
                auto& pt = traces[(size_t) parent];
                int idx = -1;                                                                            // a corner on the parent where the branch leaves
                for (size_t i = 1; i < pt.corners.size(); ++i)
                    if (alongOf (pt.corners[i - 1], horiz) <= bestJa && bestJa < alongOf (pt.corners[i], horiz)
                        && std::fabs (crossOf (pt.corners[i - 1], horiz) - crossOf (pt.corners[i], horiz)) < 1.0e-5f)
                    {
                        pt.corners.insert (pt.corners.begin() + (long) i, at (horiz, bestJa, crossOf (pt.corners[i], horiz)));
                        idx = (int) i;
                        break;
                    }
                if (idx < 0) continue;
                traces.push_back (std::move (bestStub));
                traces[(size_t) parent].pendingBranch.push_back ({ idx, (int) traces.size() - 1 });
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
        std::vector<unsigned char> occ;
        juce::Rectangle<int> occArea;
        int gw = 0, gh = 0;
        juce::Rectangle<int> cacheBounds;
        int theme = 0, cursor = 0;
        unsigned lastTriggers = 0xffffffffu;
        float sinceNote = 9.0f;
    };
}
