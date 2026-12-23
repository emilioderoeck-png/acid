#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../PluginProcessor.h"
#include "MonsterThemes.h"

// The acid line: the pattern as one continuous line that runs through the character's room, and the timing that lets the
// character live on it. Everything here runs on the message thread, about 30 times a second; it only reads the
// sequencer's atomics.
namespace Acid
{
    struct Cell { int offset = 0; bool gate = false, accent = false, slide = false, tie = false; };

    // ------------------------------------------------------------------------------------------ what is playing
    // Follows the sequencer (or, with the sequencer off, your playing): which step, how far through it we are, and what kind
    // of note it is. The length of a step is measured from the steps themselves (odd and even apart, so swing is right).
    class Groove
    {
    public:
        static constexpr int kSlots = kNumSteps;

        // the bar that is showing
        std::array<Cell, kSlots> cells {};
        Cell nextCell, prevCell;                     // the first step of the next bar, the last one of the bar before
        int length = 16, bars = 1, bar = 0, step = -1;
        int lo = 0, hi = 12;                         // the lowest and highest note of the whole loop
        bool seqOn = false, playing = false, keys = false;
        float frac = 0.0f, stepSecs = 0.12f;
        float slideIn = 0.0f;                        // keys: a new note pushes the line to the left (1 .. 0)

        // events: true for one tick
        bool stepped = false, struck = false, accent = false, slide = false, rest = false;
        int run = 0;                                 // how many accents in a row
        int note = 60, lastNote = 60;
        float vel = 0.7f;
        unsigned version = 0;

        bool active() const { return playing || keys; }
        const Cell& cell (int i) const { return i < 0 ? prevCell : (i >= length ? nextCell : cells[(size_t) i]); }
        const Cell& now() const { return cell (juce::jmax (0, step)); }

        void update (const AcidSynthAudioProcessor& proc, float dt)
        {
            stepped = struck = accent = slide = rest = false;
            seqOn = proc.getParam (SEQ_ON) > 0.5f;
            const int s = proc.engine.getUiStep(), b = proc.engine.getUiBar();
            playing = s >= 0;
            const unsigned trig = proc.getUiTriggers();
            if (! primed) { primed = true; triggers = trig; }
            const bool fresh = trig != triggers;
            triggers = trig;
            if (fresh) { lastNote = note; note = proc.getUiNote(); vel = proc.getUiVel(); }

            if (seqOn || playing) readPattern (proc, playing ? b : proc.getViewBar());

            elapsed += dt;
            if (playing)
            {
                keys = false; silence = 9.0f;
                if (s != step || b != heardBar || (fresh && length * bars == 1))
                {
                    if (step >= 0)
                    {
                        const int total = length * bars, was = heardBar * length + step, is = b * length + s;
                        const int d = ((is - was) % total + total) % total;
                        if (d > 0 && d < 5 && elapsed < 3.0f)
                        {
                            const float one = elapsed / (float) d;
                            if (d == 1) { auto& t = secs[(size_t) (step & 1)]; t += (one - t) * (std::abs (one - t) > 0.4f * t ? 1.0f : 0.3f); }
                            else secs[0] = secs[1] = one;
                        }
                    }
                    step = s; heardBar = b; elapsed = 0.0f; stepped = true;
                    const auto& c = now();
                    rest = ! c.gate;
                    if (c.gate && ! (c.tie && ! fresh))
                    {
                        struck = true; accent = c.accent; slide = c.slide;
                        run = c.accent ? run + 1 : 0;
                    }
                }
                else if (fresh) { struck = true; accent = vel > 0.95f; }
                stepSecs = juce::jmax (0.02f, secs[(size_t) (step & 1)]);
                frac = juce::jlimit (0.0f, 1.0f, elapsed / stepSecs);
                return;
            }

            // nothing sequenced: the line is what you play. Every note adds a step on the right and pushes the rest along
            step = -1; heardBar = 0;
            silence += dt;
            slideIn = juce::jmax (0.0f, slideIn - dt * 9.0f);
            frac = juce::jmin (1.0f, elapsed / 0.25f);
            if (fresh)
            {
                if (seqOn) { struck = true; accent = vel > 0.78f; }                       // (a key while the sequencer waits)
                else
                {
                    if (silence > 6.0f) played.fill ({});
                    std::rotate (played.begin(), played.begin() + 1, played.end());
                    accent = vel >= 0.78f;
                    slide = silence < 0.09f;
                    played.back() = { note, true, accent, false, false };
                    if (slide) played[(size_t) (kSlots - 2)].slide = true;
                    run = accent ? run + 1 : 0;
                    struck = true; slideIn = 1.0f; elapsed = 0.0f; silence = 0.0f;
                    ++version;
                }
            }
            keys = ! seqOn && silence < 4.0f;
            if (! seqOn)
            {
                cells = played; length = kSlots; bars = 1; bar = 0; prevCell = {}; nextCell = {};
                measure (cells.data(), kSlots);
            }
        }

    private:
        void readPattern (const AcidSynthAudioProcessor& proc, int b)
        {
            length = juce::jlimit (1, kSlots, juce::roundToInt (proc.getParam (SEQ_LENGTH)));
            bars = proc.getBars();
            bar = juce::jlimit (0, bars - 1, b);
            const int shift = juce::roundToInt (proc.getParam (SEQ_SHIFT));
            auto read = [&] (int bb, int i)
            {
                const auto st = proc.pattern.get (bb * kNumSteps + ((i - shift) % length + length) % length);
                return Cell { st.offset, st.gate, st.accent, st.slide, st.tie };
            };
            for (int i = 0; i < kSlots; ++i) cells[(size_t) i] = i < length ? read (bar, i) : Cell {};
            nextCell = read ((bar + 1) % bars, 0);
            prevCell = read ((bar + bars - 1) % bars, length - 1);
            bool any = false;
            int l = 0, h = 0;
            for (int bb = 0; bb < bars; ++bb)
                for (int i = 0; i < length; ++i)
                {
                    const auto c = read (bb, i);
                    if (! c.gate) continue;
                    l = any ? juce::jmin (l, c.offset) : c.offset; h = any ? juce::jmax (h, c.offset) : c.offset; any = true;
                }
            lo = l; hi = h;
        }

        void measure (const Cell* c, int n)
        {
            bool any = false;
            for (int i = 0; i < n; ++i)
                if (c[i].gate) { lo = any ? juce::jmin (lo, c[i].offset) : c[i].offset; hi = any ? juce::jmax (hi, c[i].offset) : c[i].offset; any = true; }
            if (! any) { lo = 0; hi = 12; }
        }

        std::array<Cell, kSlots> played {};
        std::array<float, 2> secs { 0.12f, 0.12f };
        float elapsed = 0.0f, silence = 9.0f;
        unsigned triggers = 0;
        int heardBar = 0;
        bool primed = false;
    };

    // ------------------------------------------------------------------------------------------ the shape of the line
    // One height per 2-pixel column across the stage. A note is a tread, a slide a ramp to the next note, a tie runs on, and a
    // rest lets the line drop to the floor.
    struct Shape
    {
        static constexpr int kCell = 2, kMaxCols = 300;
        int cols = 0, steps = 16;
        float x0 = 74.0f, dx = 25.0f, top = 70.0f, bottom = 106.0f, floor = 114.0f;
        std::array<float, kMaxCols> y {};
        std::array<signed char, kMaxCols> step {};           // the step a column belongs to (-1 before the first, `steps` after the last)
        std::array<float, kNumSteps + 2> level {};           // the height of every step (index + 1, so 0 is the step before)

        float stepX (int i) const { return x0 + (float) i * dx; }
        float levelAt (int i) const { return level[(size_t) juce::jlimit (0, steps + 1, i + 1)]; }

        void build (const Groove& g, int width, float leftY, float rightY, float shiftX)
        {
            cols = juce::jmin (kMaxCols, width / kCell);
            steps = g.length;
            const float span = (float) width - 148.0f;
            dx = juce::jmin (46.0f, span / (float) juce::jmax (1, steps - 1));
            x0 = ((float) width - dx * (float) (steps - 1)) * 0.5f + shiftX * dx;

            const float range = (float) juce::jmax (12, g.hi - g.lo);
            auto pitchY = [&] (int o) { return bottom - (float) (o - g.lo) / range * (bottom - top); };
            float sounding = floor;
            for (int i = -1; i <= steps; ++i)
            {
                const auto& c = g.cell (i);
                float v = floor;
                if (c.gate) v = c.tie && sounding < floor ? sounding : pitchY (c.offset);
                level[(size_t) (i + 1)] = v;
                sounding = v;
            }

            const float half = dx * 0.32f;
            for (int k = 0; k < cols; ++k)
            {
                const float x = (float) (k * kCell) + 1.0f, pos = (x - x0) / dx;
                const int i = (int) std::floor (pos + 0.5f);
                step[(size_t) k] = (signed char) juce::jlimit (-1, steps, i);
                const int a = (int) std::floor (pos);
                if (a < -1 || (a == -1 && x < x0 - half)) { y[(size_t) k] = blend (leftY, levelAt (0), x / juce::jmax (1.0f, x0 - half)); continue; }
                if (a >= steps - 1)
                {
                    const float from = x0 + (float) (steps - 1) * dx + half;
                    y[(size_t) k] = blend (levelAt (steps - 1), rightY, (x - from) / juce::jmax (1.0f, (float) width - from));
                    continue;
                }
                const bool ramp = g.cell (a).gate && g.cell (a).slide;
                const float t = (pos - (float) a) * dx;
                y[(size_t) k] = ramp ? blend (levelAt (a), levelAt (a + 1), (t - 3.0f) / juce::jmax (1.0f, dx - 6.0f), true)
                                     : blend (levelAt (a), levelAt (a + 1), (t - half) / juce::jmax (1.0f, dx - 2.0f * half));
            }
        }

        float at (float x) const { return y[(size_t) juce::jlimit (0, juce::jmax (0, cols - 1), (int) (x / (float) kCell))]; }

    private:
        static float blend (float a, float b, float t, bool straight = false)
        {
            t = juce::jlimit (0.0f, 1.0f, t);
            return a + (b - a) * (straight ? t : t * t * (3.0f - 2.0f * t));
        }
    };

    // ------------------------------------------------------------------------------------------ what the line is made of
    // SKRIM: the lead of his amp, taped down, with a can on every accent for him to flatten. LUNA: a road on stilts with cones.
    // KRAKEN: one of its own arms, with boats. The others: a plain bar of light with a block on the accents.
    class Line
    {
    public:
        std::array<float, kNumSteps> heat {};                // how hot each step still is from being played
        std::array<bool, kNumSteps> wrecked {};              // the thing that stood on an accent is flat until the bar comes round

        void clear() { heat.fill (0.0f); wrecked.fill (false); }

        void update (const Groove& g, float dt)
        {
            for (auto& h : heat) h = juce::jmax (0.0f, h - dt * 2.6f);
            if (g.playing && g.stepped)
            {
                if (g.step <= lastStep) wrecked.fill (false);
                lastStep = g.step;
                if (g.struck) heat[(size_t) g.step] = 1.0f;
                if (g.struck && g.accent) wrecked[(size_t) g.step] = true;
            }
            if (g.keys && g.struck)
            {
                std::rotate (heat.begin(), heat.begin() + 1, heat.end()); std::rotate (wrecked.begin(), wrecked.begin() + 1, wrecked.end());
                heat.back() = 1.0f; wrecked.back() = g.accent;
            }
            if (! g.active()) { wrecked.fill (false); lastStep = -1; }
        }

        void draw (juce::Graphics& g, const Shape& s, const Groove& gr, int theme, float time, float level, bool dim) const
        {
            const auto& th = Monsters::kThemes[(size_t) theme];
            const juce::Colour accent (th.accent), neon (th.neon), ink (0xff0e0d10);
            const float alpha = dim ? 0.55f : 1.0f;
            auto heatOf = [&] (int k) { const int i = s.step[(size_t) k]; return i >= 0 && i < s.steps ? heat[(size_t) i] : 0.0f; };
            auto cellOf = [&] (int k) { return gr.cell (s.step[(size_t) k]); };
            // one column of the line: from `up` pixels above it to `down` below, following steep parts without gaps
            auto col = [&] (int k, float up, float down, juce::Colour c, float wob = 0.0f)
            {
                const float y = s.y[(size_t) k] + wob, p = k > 0 ? s.y[(size_t) k - 1] + wob : y;
                const int y0 = snap (juce::jmin (y, p) - up), y1 = juce::jmax (y0 + 2, snap (juce::jmax (y, p) + down));
                g.setColour (c.withMultipliedAlpha (alpha));
                g.fillRect (k * 2, y0, 2, y1 - y0);
            };

            switch (theme)
            {
                case 0:                                                                       // SKRIM: a braided guitar lead
                {
                    for (int k = 0; k < s.cols; ++k)
                    {
                        const auto c = cellOf (k);
                        const float h = heatOf (k), wob = c.slide && c.gate ? ((k / 2) % 2 ? 1.0f : -1.0f) : 0.0f;
                        const bool stripe = (k / 2) % 3 == 0;
                        col (k, 4, 4, ink, wob);
                        col (k, 2, 4, (stripe ? accent : juce::Colour (0xff5a5560)).withMultipliedBrightness (c.gate ? 0.85f : 0.45f), wob);
                        col (k, 2, 0, (stripe ? accent : juce::Colour (0xffb9b2a4)).withMultipliedBrightness (c.gate ? 1.0f : 0.5f).interpolatedWith (neon, h), wob);
                        if (h > 0.3f) col (k, 4, -2, neon.withAlpha (h * 0.6f), wob);
                    }
                    for (int i = 0; i < s.steps; ++i)                                         // a strip of tape where a note is tied over
                        if (gr.cell (i).gate && gr.cell (i).tie) { g.setColour (juce::Colour (th.ink).withMultipliedAlpha (alpha)); const int x = snap (s.stepX (i) - s.dx * 0.5f); g.fillRect (x - 3, snap (s.at ((float) x)) - 6, 6, 14); }
                    break;
                }
                case 5:                                                                       // LUNA: a road on stilts
                {
                    const juce::Colour tar (0xff2a2342), kerb (th.accent);
                    for (int i = 0; i < s.steps; ++i)                                         // the stilts
                    {
                        const int x = snap (s.stepX (i)), y = snap (s.levelAt (i));
                        g.setColour (tar.withAlpha (0.30f * alpha));
                        if (gr.cell (i).gate) { g.fillRect (x - 1, y, 2, (int) s.floor + 4 - y); g.fillRect (x - 5, y + 8, 10, 2); }
                    }
                    for (int k = 0; k < s.cols; ++k)
                    {
                        const auto c = cellOf (k);
                        const float h = heatOf (k);
                        if (! c.gate && (k % 9) > 6 && s.y[(size_t) k] > s.floor - 1.0f) continue;                       // the road is broken where there is no note
                        col (k, 0, 8, tar);
                        col (k, 2, 0, kerb.interpolatedWith (neon, h));
                        if ((k % 6) < 3) col (k, -4, 6, (c.slide && c.gate ? neon : juce::Colour (0xfffdfcf8)).withMultipliedAlpha (c.gate ? 1.0f : 0.5f));
                        if (h > 0.0f) col (k, 4, -2, neon.withAlpha (0.75f * h));
                    }
                    break;
                }
                case 6:                                                                       // KRAKEN: an arm, thick at the porthole and thin at the wheel
                {
                    const juce::Colour body (0xff2d5fe0), shade (0xff17389c), edge (0xff071b52);
                    for (int k = 0; k < s.cols; ++k)
                    {
                        const float f = (float) k / (float) s.cols, r = 8.0f - 5.0f * f;
                        const float wob = std::sin (time * 3.0f - (float) k * 0.09f) * (1.0f + 2.0f * level);
                        const float h = heatOf (k);
                        col (k, r * 0.6f + 2, r * 1.2f + 2, edge, wob);
                        col (k, r * 0.6f, r * 1.2f, shade, wob);
                        col (k, r * 0.6f, r * 0.3f, body.interpolatedWith (neon, 0.55f * h), wob);
                        if (k % 9 == 4) col (k, r * 0.6f - 2, -r * 0.6f + 4, juce::Colour (0xff7fa2ff), wob);         // a wet shine
                        if (k % 5 < 2)                                                                              // suckers along the underside
                        {
                            const int y = snap (s.y[(size_t) k] + wob + r * 1.2f);
                            const auto c = cellOf (k);
                            g.setColour ((c.gate ? accent.interpolatedWith (juce::Colours::white, 0.6f * h) : juce::Colour (0xff8a7440)).withMultipliedAlpha (alpha));
                            g.fillRect (k * 2, y - 2, 2, c.gate && r > 4.0f ? 4 : 2);
                        }
                    }
                    break;
                }
                default:                                                                      // the plain line: a bar of the theme's own light
                {
                    for (int k = 0; k < s.cols; ++k)
                    {
                        const auto c = cellOf (k);
                        const float h = heatOf (k);
                        const auto base = th.light ? accent : accent.withMultipliedBrightness (0.9f);
                        if (c.slide && c.gate && (k % 4) == 3) continue;
                        col (k, 2, 4, th.light ? juce::Colour (th.ink).withAlpha (0.45f) : ink);
                        col (k, 2, 2, base.withMultipliedAlpha (c.gate ? 1.0f : 0.40f).interpolatedWith (neon, h));
                        if (h > 0.0f) col (k, 6, 6, neon.withAlpha (0.35f * h));
                    }
                    break;
                }
            }

            // what stands on the accents
            for (int i = 0; i < s.steps; ++i)
                if (gr.cell (i).gate && gr.cell (i).accent)
                    drawObstacle (g, theme, snap (s.stepX (i)), snap (s.levelAt (i)) - 2, wrecked[(size_t) i], alpha, th);
        }

        static int snap (float v) { return ((int) std::floor (v / 2.0f + 0.5f)) * 2; }

    private:
        static void drawObstacle (juce::Graphics& g, int theme, int x, int y, bool flat, float alpha, const Monsters::Theme& th)
        {
            auto put = [&] (int dx, int dy, int w, int h, juce::Colour c) { g.setColour (c.withMultipliedAlpha (alpha)); g.fillRect (x + dx, y + dy, w, h); };
            const juce::Colour accent (th.accent), neon (th.neon), paper (0xfff1ece0), ink (0xff0e0d10);
            switch (theme)
            {
                case 0:                                                                       // a can
                    if (flat) { put (-7, -4, 14, 4, ink); put (-6, -3, 12, 2, juce::Colour (0xffb8b4ac)); put (-2, -3, 4, 2, neon); return; }
                    put (-5, -14, 10, 14, ink); put (-4, -13, 8, 2, juce::Colour (0xffd8d2c0)); put (-4, -11, 8, 9, neon.withMultipliedBrightness (0.85f));
                    put (-4, -8, 8, 3, paper); put (-4, -2, 8, 1, juce::Colour (0xff8f8a80)); put (2, -11, 2, 9, neon.withMultipliedBrightness (0.6f));
                    return;
                case 5:                                                                       // a cone
                {
                    const juce::Colour cone (0xffff7a2e);
                    if (flat) { put (-8, -6, 4, 6, ink); put (-7, -5, 3, 4, cone); put (-4, -5, 4, 4, cone); put (0, -4, 4, 3, paper); put (4, -4, 4, 2, cone); return; }
                    put (-6, -2, 12, 2, ink); put (-4, -6, 8, 4, cone); put (-3, -9, 6, 3, paper); put (-2, -12, 4, 3, cone); put (-1, -14, 2, 2, cone);
                    return;
                }
                case 6:                                                                       // a little boat
                {
                    const juce::Colour wood (0xffa8632e), sail (th.ink);
                    if (flat) { put (-9, -4, 6, 2, wood); put (-1, -2, 7, 2, wood.darker (0.3f)); put (3, -7, 2, 5, wood); put (6, -4, 4, 3, sail); return; }
                    put (-7, -4, 14, 2, wood); put (-5, -2, 10, 2, wood.darker (0.35f)); put (0, -15, 2, 11, wood); put (2, -14, 4, 3, sail); put (2, -11, 6, 4, sail); put (-5, -12, 4, 6, sail.withMultipliedBrightness (0.8f)); put (0, -17, 4, 2, accent);
                    return;
                }
                default:
                    if (flat) put (-6, -2, 12, 2, neon);
                    else { put (-4, -10, 8, 8, th.light ? juce::Colour (th.ink) : ink); put (-3, -9, 6, 6, neon); }
                    return;
            }
        }

        int lastStep = -1;
    };
}
