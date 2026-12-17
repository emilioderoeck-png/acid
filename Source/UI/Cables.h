#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "MonsterThemes.h"

// The background of the six small characters: a tangle of patch cables run across the whole synth, a bit messy, with
// curves and loose sags. They are joined into chains by plugs, and every note sends a pulse of light along a chain,
// always in the same direction (left to right, or top to bottom), jumping from one cable to the next through the plugs
// as if they were really connected. Which chain lights up follows a fixed pattern, not the note: the notes only decide
// when, and a harder note sends the light faster (and sometimes two chains at once).
namespace Cables
{
    class CableField
    {
    public:
        void setTheme (int i)
        {
            theme = juce::jlimit (0, Monsters::kCount - 1, i);
            build();
            pulses.clear();
            lastTriggers = 0xffffffffu;
            cursor = 0;
            cacheBounds = {};
        }

        void clear() { pulses.clear(); for (auto& n : nodes) n.flash = 0.0f; }

        // 15 times a second. Returns true when the picture changed (so the editor knows to repaint).
        bool update (float dt, float hit, unsigned triggers, float vel)
        {
            bool changed = ! pulses.empty();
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

            for (auto& p : pulses)
            {
                const auto& c = cables[(size_t) p.cable];
                const float before = p.pos;
                p.pos += p.speed * dt / c.len;
                if (! p.passed && before < 1.0f && p.pos >= 1.0f)               // reached the plug: the light goes on into the next cable
                {
                    p.passed = true;
                    nodes[(size_t) c.toNode].flash = 1.0f;
                    if (c.next >= 0) newPulses.push_back ({ c.next, 0.0f, p.speed, p.tail, p.col, false });
                }
            }
            for (auto& p : newPulses) pulses.push_back (p);
            newPulses.clear();
            pulses.erase (std::remove_if (pulses.begin(), pulses.end(), [] (const Pulse& p) { return p.pos - p.tail > 1.0f; }), pulses.end());

            bool flashing = false;
            for (auto& n : nodes)
                if (n.flash > 0.0f) { n.flash -= dt * 3.0f; if (n.flash > 0.0f) flashing = true; else n.flash = 0.0f; }
            return changed || ! pulses.empty() || flashing;
        }

        void draw (juce::Graphics& g, juce::Rectangle<int> area)
        {
            if (cacheBounds != area) rebuildPaths (area);
            const auto& th = Monsters::kThemes[(size_t) theme];
            const auto ink = juce::Colour (th.ink);

            for (const auto& cb : cables)                                       // the cables themselves
            {
                g.setColour (ink.withAlpha (0.16f));
                g.strokePath (cb.path, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (juce::Colour (th.bg).withAlpha (0.9f));
                g.strokePath (cb.path, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            for (const auto& n : nodes)                                         // the plugs
            {
                if (! n.visible) continue;
                const auto c = pointOf (n.x, n.y, area);
                g.setColour (ink.withAlpha (0.28f));
                g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
                g.setColour (juce::Colour (th.bg));
                g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
                if (n.flash > 0.0f)
                {
                    g.setColour (juce::Colour (n.col).withAlpha (0.25f + 0.6f * std::ceil (n.flash * 3.0f) / 3.0f));
                    g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);
                }
            }
            for (const auto& p : pulses)                                        // the light travelling along
            {
                const auto& cb = cables[(size_t) p.cable];
                const float head = std::min (1.0f, p.pos), tail = std::max (0.0f, p.pos - p.tail);
                if (head <= 0.0f || head <= tail) continue;
                juce::Path seg;
                bool first = true;
                const int n = (int) cb.px.size();
                for (int i = 0; i < n; ++i)
                {
                    const float t = cb.cum[(size_t) i] / cb.len;
                    if (t < tail || t > head) continue;
                    if (first) { seg.startNewSubPath (cb.px[(size_t) i]); first = false; } else seg.lineTo (cb.px[(size_t) i]);
                }
                if (first) continue;
                const auto col = juce::Colour (p.col);
                g.setColour (col.withAlpha (0.20f));
                g.strokePath (seg, juce::PathStrokeType (11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (col.withAlpha (0.85f));
                g.strokePath (seg, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (juce::Colours::white.withAlpha (0.8f));
                g.strokePath (seg, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

    private:
        struct Node { float x, y; bool visible; float flash = 0.0f; juce::uint32 col = 0xffffffff; };
        struct Cable
        {
            std::vector<juce::Point<float>> pts;          // in 0..1 window coordinates
            std::vector<juce::Point<float>> px;           // in pixels, for the current size
            std::vector<float> cum;                        // length along the cable, in pixels
            float len = 1.0f;
            juce::Path path;
            int next = -1, fromNode = 0, toNode = 0, chain = 0;
        };
        struct Pulse { int cable; float pos, speed, tail; juce::uint32 col; bool passed; };

        static juce::Point<float> pointOf (float x, float y, juce::Rectangle<int> a)
        {
            return { (float) a.getX() + x * (float) a.getWidth(), (float) a.getY() + y * (float) a.getHeight() };
        }

        void build()
        {
            cables.clear(); nodes.clear(); chainFirst.clear();
            juce::Random rnd (9100 + theme * 17);
            const auto& th = Monsters::kThemes[(size_t) theme];
            const int horizontal = 5, vertical = 3;
            for (int ch = 0; ch < horizontal + vertical; ++ch)
            {
                const bool horiz = ch < horizontal;
                const float lane = horiz ? 0.08f + 0.84f * ((float) ch + rnd.nextFloat() * 0.5f) / (float) horizontal
                                         : 0.12f + 0.76f * ((float) (ch - horizontal) + rnd.nextFloat() * 0.5f) / (float) vertical;
                const int parts = 3 + rnd.nextInt (2);
                // the plugs along the chain
                std::vector<int> ids;
                for (int k = 0; k <= parts; ++k)
                {
                    const float along = k == 0 ? -0.04f : k == parts ? 1.04f : ((float) k + (rnd.nextFloat() - 0.5f) * 0.5f) / (float) parts;
                    const float across = lane + (rnd.nextFloat() - 0.5f) * 0.16f;
                    Node n { horiz ? along : across, horiz ? across : along, k > 0 && k < parts };
                    n.col = juce::Colour (th.accent).interpolatedWith (juce::Colour (th.neon), ((float) ch / 7.0f)).getARGB();
                    nodes.push_back (n);
                    ids.push_back ((int) nodes.size() - 1);
                }
                chainFirst.push_back ((int) cables.size());
                for (int k = 0; k < parts; ++k)
                {
                    Cable c;
                    c.chain = ch; c.fromNode = ids[(size_t) k]; c.toNode = ids[(size_t) k + 1];
                    const auto a = juce::Point<float> (nodes[(size_t) c.fromNode].x, nodes[(size_t) c.fromNode].y);
                    const auto b = juce::Point<float> (nodes[(size_t) c.toNode].x, nodes[(size_t) c.toNode].y);
                    // a few loose, wandering waypoints between the two plugs
                    std::vector<juce::Point<float>> way { a };
                    const int mids = 1 + rnd.nextInt (2);
                    for (int m = 1; m <= mids; ++m)
                    {
                        const float f = (float) m / (float) (mids + 1);
                        auto p = a + (b - a) * f;
                        const float wob = (rnd.nextFloat() - 0.5f) * 0.13f;
                        if (horiz) { p.y += wob; p.x += (rnd.nextFloat() - 0.5f) * 0.03f; } else { p.x += wob * 0.7f; p.y += (rnd.nextFloat() - 0.5f) * 0.03f; }
                        way.push_back (p);
                    }
                    way.push_back (b);
                    // smooth it (Catmull-Rom), so the cable curves instead of kinking
                    for (size_t i = 0; i + 1 < way.size(); ++i)
                    {
                        const auto p0 = way[i == 0 ? 0 : i - 1], p1 = way[i], p2 = way[i + 1], p3 = way[std::min (way.size() - 1, i + 2)];
                        for (int s = 0; s < 14; ++s)
                        {
                            const float t = (float) s / 14.0f, t2 = t * t, t3 = t2 * t;
                            c.pts.push_back ((p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f);
                        }
                    }
                    c.pts.push_back (b);
                    cables.push_back (std::move (c));
                    if (k > 0) cables[cables.size() - 2].next = (int) cables.size() - 1;
                }
            }
            cursor = 0;
        }

        void rebuildPaths (juce::Rectangle<int> area)
        {
            cacheBounds = area;
            for (auto& c : cables)
            {
                c.px.clear(); c.cum.clear(); c.path.clear();
                float acc = 0.0f;
                for (size_t i = 0; i < c.pts.size(); ++i)
                {
                    const auto p = pointOf (c.pts[i].x, c.pts[i].y, area);
                    if (i > 0) acc += p.getDistanceFrom (c.px.back());
                    c.px.push_back (p); c.cum.push_back (acc);
                    if (i == 0) c.path.startNewSubPath (p); else c.path.lineTo (p);
                }
                c.len = std::max (1.0f, acc);
            }
        }

        void launch (float vel)
        {
            vel = juce::jlimit (0.0f, 1.0f, vel);
            static const int order[] { 0, 5, 2, 6, 4, 1, 7, 3 };                        // a fixed pattern over the chains
            const int n = (int) chainFirst.size();
            const int count = vel > 0.78f ? 2 : 1;                                       // a hard note lights two chains
            for (int k = 0; k < count; ++k)
            {
                const int chain = order[(cursor++) % 8] % n;
                const int cable = chainFirst[(size_t) chain];
                const auto& th = Monsters::kThemes[(size_t) theme];
                const juce::uint32 col = (chain & 1) ? th.neon : th.accent;
                pulses.push_back ({ cable, -0.15f * (float) k, 260.0f + 620.0f * vel, 0.20f, col, false });   // velocity: how fast the light travels
            }
        }

        std::vector<Cable> cables;
        std::vector<Node> nodes;
        std::vector<int> chainFirst;
        std::vector<Pulse> pulses, newPulses;
        juce::Rectangle<int> cacheBounds;
        int theme = 0, cursor = 0;
        unsigned lastTriggers = 0xffffffffu;
        float sinceNote = 9.0f;
    };
}
