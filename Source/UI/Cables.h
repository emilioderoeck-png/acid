#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// The background of the six small characters: every note sends a bolt of light along a brand new route across the
// whole synth. Nothing is drawn when nothing plays: there are no fixed cables, only the light.
//
// A route is found fresh for each note. It runs from one edge of the window to the opposite one, only ever
// horizontally or vertically with 90 degree turns, in the gaps between the controls (the editor says where they are),
// and it keeps away from the routes that are still glowing. Sometimes a branch splits off and runs out to the edge.
// The light eases up to speed, surges and slows as it goes, and leaves a smooth gradient behind it that is brightest at
// the front. A harder note is faster, fatter and has a longer tail, and sometimes fires two routes at once.
namespace Cables
{
    constexpr int G = 4;                                    // the pixel grid, in screen pixels

    class CableField
    {
    public:
        void setTheme (int i)
        {
            theme = juce::jlimit (0, Monsters::kCount - 1, i);
            bolts.clear();
            lastTriggers = 0xffffffffu;
            rnd.setSeed (31000 + theme * 19);
        }

        // where the controls are (in the same coordinates as draw's area): the routes keep to the gaps between them
        void setObstacles (const std::vector<juce::Rectangle<int>>& r)
        {
            if (r == obstacles) return;
            obstacles = r;
            occArea = {};
        }

        void clear() { bolts.clear(); }

        // 30 times a second. Returns true when the picture changed (so the editor knows to repaint).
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

            for (auto& b : bolts)
            {
                const int n = (int) b.cells.size();
                if (b.wait > 0.0f) { b.wait -= dt; continue; }
                if (! b.arrived)
                {
                    b.age += dt;
                    const float ease = std::min (1.0f, 0.35f + b.age * 2.2f);                    // picks up speed
                    const float surge = 1.0f + 0.38f * std::sin (b.age * 6.5f + b.phase);         // and surges and slows as it goes
                    b.pos += b.speed * ease * surge * dt;
                    const int upto = std::min (n - 1, (int) b.pos);
                    for (int i = b.head + 1; i <= upto; ++i) b.level[(size_t) i] = 1.0f;
                    b.head = std::max (b.head, upto);
                    if (b.pos >= (float) n) b.arrived = true;
                }
                const float k = std::exp (-dt * b.decay * b.hurry);                                        // the trail fades
                bool lit = false;
                for (auto& l : b.level)
                    if (l > 0.0f) { l *= k; if (l < 0.02f) l = 0.0f; else lit = true; }
                b.dead = b.arrived && ! lit;
            }
            bolts.erase (std::remove_if (bolts.begin(), bolts.end(), [] (const Bolt& b) { return b.dead; }), bolts.end());
            return changed || ! bolts.empty();
        }

        void draw (juce::Graphics& g, juce::Rectangle<int> area)
        {
            area_ = area;
            for (const auto& b : bolts)                                                           // the glow under the light
            {
                const auto col = juce::Colour (b.col);
                for (size_t i = 0; i < b.cells.size(); ++i)
                {
                    const float l = b.level[i];
                    if (l <= 0.0f) continue;
                    g.setColour (col.withAlpha (0.20f * l * l));
                    g.fillRect (b.cells[i].x - b.w / 2 - 3, b.cells[i].y - b.w / 2 - 3, b.w + 6, b.w + 6);
                }
            }
            for (const auto& b : bolts)                                                           // the light: brightest at the front
            {
                const auto col = juce::Colour (b.col);
                for (size_t i = 0; i < b.cells.size(); ++i)
                {
                    const float l = b.level[i];
                    if (l <= 0.0f) continue;
                    const float e = l * l;
                    g.setColour (col.interpolatedWith (juce::Colours::white, 0.55f * e * e).withAlpha (0.97f * l * std::sqrt (l)));
                    g.fillRect (b.cells[i].x - b.w / 2, b.cells[i].y - b.w / 2, b.w, b.w);
                }
            }
        }

    private:
        struct Trace
        {
            std::vector<juce::Point<float>> corners;       // 0..1 window coordinates
            bool horiz = true;
            int w = 6;
        };
        struct Bolt
        {
            std::vector<juce::Point<int>> cells;           // the pixel grid cells along the route
            std::vector<float> level;                      // how lit each cell is
            Trace route;                                   // (kept so the next routes keep away from it)
            int w = 6, head = -1;
            float pos = 0.0f, speed = 100.0f, age = 0.0f, phase = 0.0f, decay = 1.8f, wait = 0.0f, hurry = 1.0f;
            bool arrived = false, dead = false;
            juce::uint32 col = 0xffffffff;
        };

        static float clamp01 (float v, float lo, float hi) { return std::max (lo, std::min (hi, v)); }
        static float alongOf (juce::Point<float> p, bool horiz) { return horiz ? p.x : p.y; }
        static float crossOf (juce::Point<float> p, bool horiz) { return horiz ? p.y : p.x; }
        static juce::Point<float> at (bool horiz, float a, float c) { return horiz ? juce::Point<float> (a, c) : juce::Point<float> (c, a); }

        // ---- where the controls are, as a 4 px occupancy grid (with a small margin round every control)
        void buildOcc (juce::Rectangle<int> area)
        {
            occArea = area;
            gw = area.getWidth() / 4 + 2; gh = area.getHeight() / 4 + 2;
            occ.assign ((size_t) (gw * gh), 0);
            for (auto o : obstacles)
            {
                o = o.expanded (3);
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

        // The route across the window, found with dynamic programming: the window is cut into columns of different
        // widths, every column picks a lane, and a change of lane costs a bend. A step through a control costs a lot,
        // being close to a route that is still glowing costs some, and a pull towards a random ideal lane (plus noise)
        // makes every route different.
        Trace route (bool horiz, float ideal, const std::vector<const Trace*>& placed)
        {
            const auto& area = area_;
            const float A = (float) (horiz ? area.getWidth() : area.getHeight()), C = (float) (horiz ? area.getHeight() : area.getWidth());
            std::vector<float> cuts { 0.0f };
            while (cuts.back() < 1.0f)
            {
                const float n = cuts.back() + 0.10f + 0.14f * rnd.nextFloat();
                cuts.push_back (n > 0.9f ? 1.0f : n);
            }
            constexpr int LN = 121;                                                                    // lanes about 6 px apart: even a narrow gap gets one
            const int NC = (int) cuts.size() - 1;
            auto lane = [] (int i) { return 0.02f + 0.96f * (float) i / (float) (LN - 1); };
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
                        for (const auto* o : placed)
                            if (o->horiz == horiz)
                            {
                                const float d = std::fabs (lane (i) - laneAt (*o, a)) * C;
                                if (d < 100.0f) s += (100.0f - d) * 0.35f;
                            }
                        s += 24.0f * std::fabs (lane (i) - ideal) + 4.0f * rnd.nextFloat();
                    }
                    cost[(size_t) j][(size_t) i] = s;
                }
            }
            std::vector<std::array<int, LN + 1>> pre ((size_t) NC);                                    // blocked lanes up to each lane, at each bend position
            for (int j = 1; j < NC; ++j)
            {
                pre[(size_t) j][0] = 0;
                for (int k = 0; k < LN; ++k)
                {
                    const auto p = px (cuts[(size_t) j], lane (k));
                    pre[(size_t) j][(size_t) k + 1] = pre[(size_t) j][(size_t) k] + (blockedAt (p.x, p.y) ? 1 : 0);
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
                            v += 32.0f + 110.0f * std::fabs (lane (i) - lane (i2));                    // a bend, and a long one costs more
                            v += 40.0f * (float) (pre[(size_t) j][(size_t) std::max (i, i2) + 1] - pre[(size_t) j][(size_t) std::min (i, i2)]);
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
            t.w = 4 + 2 * rnd.nextInt (2);                                                              // 4 or 6 pixels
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

        float blockedLength (const std::vector<juce::Point<float>>& corners) const
        {
            const auto& area = area_;
            float total = 0.0f;
            for (size_t i = 1; i < corners.size(); ++i)
            {
                const auto a = corners[i - 1], b = corners[i];
                const float ax = (float) area.getX() + a.x * (float) area.getWidth(), ay = (float) area.getY() + a.y * (float) area.getHeight();
                const float bx = (float) area.getX() + b.x * (float) area.getWidth(), by = (float) area.getY() + b.y * (float) area.getHeight();
                const int steps = std::max (1, (int) (std::max (std::fabs (bx - ax), std::fabs (by - ay)) / 8.0f));
                for (int s = 0; s < steps + 1; ++s)
                    if (blockedAt (ax + (bx - ax) * (float) s / (float) steps, ay + (by - ay) * (float) s / (float) steps)) total += 8.0f;
            }
            return total;
        }

        static int snap (float v, int origin) { return origin + (int) std::lround (v / (float) G) * G; }

        // the pixel grid cells along a route, and which cell each corner is at
        void cellsFor (const Trace& t, std::vector<juce::Point<int>>& cells, std::vector<int>& cornerCell) const
        {
            const auto& area = area_;
            std::vector<juce::Point<int>> pts;
            for (const auto& c : t.corners)
                pts.push_back ({ snap (c.x * (float) area.getWidth(), area.getX()), snap (c.y * (float) area.getHeight(), area.getY()) });
            for (size_t i = 0; i < pts.size(); ++i)
            {
                if (i == 0) { cornerCell.push_back (0); cells.push_back (pts[0]); continue; }
                const auto a = pts[i - 1], b = pts[i];
                const int dx = b.x > a.x ? 1 : b.x < a.x ? -1 : 0, dy = b.y > a.y ? 1 : b.y < a.y ? -1 : 0;
                const int steps = std::max (std::abs (b.x - a.x), std::abs (b.y - a.y)) / G;
                for (int s = 1; s <= steps; ++s) cells.push_back ({ a.x + dx * G * s, a.y + dy * G * s });
                cornerCell.push_back ((int) cells.size() - 1);
            }
        }

        // a new route for a note, found now: from one edge to the other, in the gaps, away from the light still glowing
        void launch (float vel)
        {
            if (area_.isEmpty()) return;
            if (occArea != area_) buildOcc (area_);
            vel = juce::jlimit (0.0f, 1.0f, vel);
            const int count = vel > 0.78f ? 2 : 1;                                          // a hard note fires two at once
            const auto& th = Monsters::kThemes[(size_t) theme];

            for (int k = 0; k < count; ++k)
            {
                std::vector<const Trace*> placed;
                for (const auto& b : bolts) placed.push_back (&b.route);
                const bool horiz = rnd.nextBool();
                const float ideal = 0.06f + 0.88f * rnd.nextFloat();
                Trace tr = route (horiz, ideal, placed);

                // sometimes a branch splits off: it steps aside once and runs out to the edge of the window
                Trace stub; int junction = -1; bool hasStub = false;
                if (rnd.nextFloat() < 0.45f)
                {
                    float bestScore = 1.0e9f, bestJa = 0.5f;
                    for (int attempt = 0; attempt < 40; ++attempt)
                    {
                        const float ja = 0.15f + 0.7f * rnd.nextFloat();
                        const float lane = laneAt (tr, ja);
                        const float side = rnd.nextBool() ? 1.0f : -1.0f, edge = rnd.nextBool() ? 1.03f : -0.03f;
                        const float lane2 = clamp01 (lane + side * (0.08f + 0.16f * rnd.nextFloat()), 0.03f, 0.97f);
                        Trace s;
                        s.horiz = horiz;
                        s.w = 4 + 2 * rnd.nextInt (2);
                        s.corners = { at (horiz, ja, lane), at (horiz, ja, lane2), at (horiz, edge, lane2) };
                        const float score = blockedLength (s.corners) + 10.0f * std::fabs (ja - 0.5f);
                        if (score < bestScore) { bestScore = score; stub = std::move (s); bestJa = ja; }
                    }
                    if (bestScore <= 60.0f)
                        for (size_t i = 1; i < tr.corners.size(); ++i)
                            if (alongOf (tr.corners[i - 1], horiz) <= bestJa && bestJa < alongOf (tr.corners[i], horiz)
                                && std::fabs (crossOf (tr.corners[i - 1], horiz) - crossOf (tr.corners[i], horiz)) < 1.0e-5f)
                            {
                                tr.corners.insert (tr.corners.begin() + (long) i, at (horiz, bestJa, crossOf (tr.corners[i], horiz)));
                                junction = (int) i; hasStub = true;
                                break;
                            }
                }

                Bolt b;
                std::vector<int> cc;
                cellsFor (tr, b.cells, cc);
                const bool reverse = rnd.nextBool();                                       // it can run either way
                if (reverse) std::reverse (b.cells.begin(), b.cells.end());
                b.level.assign (b.cells.size(), 0.0f);
                b.route = tr; b.w = tr.w;
                b.speed = 70.0f + 170.0f * vel;
                b.phase = rnd.nextFloat() * 6.0f;
                b.decay = 1.9f - 0.9f * vel;
                b.col = rnd.nextBool() ? th.neon : th.accent;
                b.wait = 0.045f * (float) k;

                Bolt sb;
                if (hasStub)
                {
                    std::vector<int> sc;
                    cellsFor (stub, sb.cells, sc);
                    sb.level.assign (sb.cells.size(), 0.0f);
                    sb.route = stub; sb.w = stub.w;
                    sb.speed = b.speed * 0.85f; sb.phase = b.phase + 1.7f; sb.decay = b.decay; sb.col = b.col;
                    const int jc = reverse ? (int) b.cells.size() - 1 - cc[(size_t) junction] : cc[(size_t) junction];
                    sb.wait = b.wait + (float) jc / std::max (1.0f, b.speed * 0.85f);   // it starts when the light reaches the junction
                }
                bolts.push_back (std::move (b));
                if (hasStub) bolts.push_back (std::move (sb));
            }
            // too much light on screen: the oldest cables are never cut off, they just fade out quickly
            int active = 0;
            for (const auto& b : bolts) if (b.hurry <= 1.0f) ++active;
            for (size_t i = 0; i < bolts.size() && active > 14; ++i)
            {
                auto& o = bolts[i];
                if (o.hurry > 1.0f) continue;
                o.hurry = 8.0f; o.arrived = true; --active;
                if (o.wait > 0.0f) o.dead = true;                                          // a branch that never started
            }
            if (bolts.size() > 40) bolts.erase (bolts.begin());
        }

        std::vector<Bolt> bolts;
        std::vector<juce::Rectangle<int>> obstacles;
        std::vector<unsigned char> occ;
        juce::Rectangle<int> occArea, area_;
        int gw = 0, gh = 0;
        int theme = 0;
        unsigned lastTriggers = 0xffffffffu;
        float sinceNote = 9.0f;
        juce::Random rnd { 31000 };
    };
}
