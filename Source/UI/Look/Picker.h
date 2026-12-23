#pragma once
#include "../Widgets.h"
#include "../Monsters.h"
#include "Scene.h"
#include <BinaryData.h>

// The character picker of the new look: nine slanted slices of the window, one per character, each a still head in its own
// five colours. It is the old overlay with other layout, painting and hit testing; its callbacks are the same. Everything
// happens on the message thread (it is a still picture that only changes while you use it), so nothing can outlive it.
namespace Look
{
    class Picker : public Monsters::MonsterOverlay,
                   private juce::Timer
    {
    public:
        static constexpr int kSlices = 9;
        static constexpr float SL = 88.0f, BH = 668.0f, OW = 308.0f;

        std::function<void()> onLeaving;      // the page behind is about to be seen again

        Picker()
        {
            static const struct { const char* data; int size; int cx; } kHeads[kSlices] {
                { BinaryData::tall_skrim_chr,     BinaryData::tall_skrim_chrSize,     372 },
                { BinaryData::tall_static_chr,    BinaryData::tall_static_chrSize,    361 },
                { BinaryData::tall_maw_chr,       BinaryData::tall_maw_chrSize,       366 },
                { BinaryData::tall_razor_chr,     BinaryData::tall_razor_chrSize,     352 },
                { BinaryData::tall_agent_chr,     BinaryData::tall_agent_chrSize,     366 },
                { BinaryData::tall_luna_chr,      BinaryData::tall_luna_chrSize,      362 },
                { BinaryData::tall_kraken_chr,    BinaryData::tall_kraken_chrSize,    361 },
                { BinaryData::tall_megalodon_chr, BinaryData::tall_megalodon_chrSize, 372 },
                { BinaryData::tall_ouroboros_chr, BinaryData::tall_ouroboros_chrSize, 342 } };
            for (int k = 0; k < kSlices; ++k)
            {
                head[(size_t) k] = CharacterData::parse (kHeads[k].data, (size_t) kHeads[k].size);
                centre[(size_t) k] = (float) kHeads[k].cx;
            }
            openedWith = shown = TE::monster;
            for (int k = 0; k < kSlices; ++k) amount[(size_t) k] = k == shown ? 1.0f : 0.0f;
            target (shown, amount, edge);
            fromAmount = amount;
            fromEdge = edge;
            Scene::makeLine (line);
            picture = juce::Image (juce::Image::ARGB, kW, kH, true, juce::SoftwareImageType());
            setWantsKeyboardFocus (true);
            setOpaque (true);
        }

        ~Picker() override { stopTimer(); }

        bool leaving() const { return leaveStart >= 0.0; }
        bool moving() const { return isTimerRunning(); }

        // close: straight away, or after the chosen slice has opened over the whole window if the character changed
        void requestClose()
        {
            if (leaving()) return;
            if (TE::monster == openedWith) { if (onClose) onClose(); return; }
            leaveStart = now();
            fromEdge = edge;
            fromAmount = amount;
            shown = TE::monster;
            setInterceptsMouseClicks (false, false);       // never in the way: clicks go to the page at once
            setOpaque (false);
            if (onLeaving) onLeaving();
            startTimerHz (60);
        }

        // where things are (for tests)
        juce::Point<int> sliceCentre (int k, int y = 400) const
        {
            return { juce::roundToInt ((edge[(size_t) k] + edge[(size_t) k + 1]) * 0.5f - SL * (float) y / BH), y };
        }
        juce::Rectangle<int> button (int i) const { return buttons[(size_t) i]; }

        void resized() override {}

        void paint (juce::Graphics& g) override
        {
            const int state = stateNow();
            if (state != drawnState)
            {
                drawnState = state;
                compose ({ 0, 0, kW, kH });
            }
            if (getWidth() == kW) g.drawImageAt (picture, 0, 0);
            else g.drawImageTransformed (picture, juce::AffineTransform::scale (0.5f));
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            pointer = e.position;
            const int k = sliceAt (e.position);
            show (k >= 0 ? k : TE::monster);
            if (! isTimerRunning()) lookAround();
        }
        void mouseDrag (const juce::MouseEvent& e) override { mouseMove (e); }

        void mouseExit (const juce::MouseEvent&) override
        {
            pointer = { -1.0f, -1.0f };
            show (TE::monster);
            if (! isTimerRunning()) lookAround();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (leaving()) return;
            const auto p = e.getPosition();
            if ((float) p.y >= BH)
            {
                if (buttons[0].contains (p))      { TE::flyer = ! TE::flyer; if (onFlyer) onFlyer (TE::flyer); }
                else if (buttons[1].contains (p)) { TE::shake = ! TE::shake; if (onFlyer) onFlyer (TE::flyer); }          // (saves the settings)
                else if (buttons[2].contains (p)) { TE::background = ! TE::background; if (onFlyer) onFlyer (TE::flyer); }
                else if (buttons[3].contains (p))
                {
                    if (TE::monster < Monsters::kFirstGiant)                          // the titans are too big to climb out
                    {
                        TE::assistant = ! TE::assistant;
                        if (onAssistant) onAssistant (TE::assistant);
                    }
                }
                else { requestClose(); return; }
                repaint();
                return;
            }
            const int k = sliceAt (e.position);
            if (k < 0) return;
            if (k == TE::monster) { requestClose(); return; }
            show (k);
            if (onPick) onPick (k);
            repaint();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k != juce::KeyPress::escapeKey) return false;
            requestClose();
            return true;
        }

        void visibilityChanged() override { if (isShowing()) grabKeyboardFocus(); }
        void parentHierarchyChanged() override { if (isShowing()) grabKeyboardFocus(); }

    private:
        using Nine = std::array<float, kSlices>;
        using Ten = std::array<float, kSlices + 1>;

        struct Sprite
        {
            Plane<uint32_t> colour;
            Plane<uint8_t> cover;
            float lookX = 0, lookY = 0;
            int eyeTop = 0, eyeBottom = 0;
        };

        static double now() { return juce::Time::getMillisecondCounterHiRes(); }
        static float ease (float t) { const float u = 1.0f - juce::jlimit (0.0f, 1.0f, t); return 1.0f - u * u * u; }
        static float lerp (float a, float b, float t) { return a + (b - a) * t; }
        static float scaleOf (bool open) { return open ? 1.25f : 0.98f; }

        // widths and openness when slice `op` is the open one
        static void target (int op, Nine& amounts, Ten& edges)
        {
            const float ends = (op == 0 ? 0.0f : SL * 0.55f) + (op == 8 ? 0.0f : SL * 0.55f);
            const float narrow = (980.0f + SL - OW - ends) / 8.0f;
            float x = 0.0f;
            edges[0] = 0.0f;
            for (int k = 0; k < kSlices; ++k)
            {
                amounts[(size_t) k] = k == op ? 1.0f : 0.0f;
                x += k == op ? OW : narrow + (k == 0 || k == 8 ? SL * 0.55f : 0.0f);
                edges[(size_t) k + 1] = x;
            }
        }

        void show (int k)
        {
            if (leaving() || k == shown) return;
            shown = k;
            fromAmount = amount;
            fromEdge = edge;
            moveStart = now();
            startTimerHz (60);
        }

        int sliceAt (juce::Point<float> p) const
        {
            if (p.y < 0.0f || p.y >= BH || p.x < 0.0f || p.x >= 980.0f) return -1;
            const float x = p.x + SL * p.y / BH;                              // where this slant meets the top edge
            Nine a; Ten goal;
            target (shown, a, goal);                                          // the open slice keeps the pointer while it grows
            if (x >= goal[(size_t) shown] && x < goal[(size_t) shown + 1]) return shown;
            for (int k = 0; k < kSlices; ++k)
                if (x >= edge[(size_t) k] && x < edge[(size_t) k + 1]) return k;
            return -1;
        }

        void timerCallback() override
        {
            if (leaving())
            {
                const float t = (float) ((now() - leaveStart) / 300.0);
                const float u = ease (t);
                const int c = shown;
                for (int k = 0; k <= kSlices; ++k) edge[(size_t) k] = lerp (fromEdge[(size_t) k], k <= c ? 0.0f : 980.0f + SL, u);
                for (int k = 0; k < kSlices; ++k) amount[(size_t) k] = lerp (fromAmount[(size_t) k], k == c ? 1.0f : 0.0f, u);
                setAlpha (juce::jlimit (0.0f, 1.0f, (1.0f - t) / 0.4f));
                if (t >= 1.0f)
                {
                    stopTimer();
                    if (onClose) onClose();
                    return;
                }
                compose ({ 0, 0, kW, kH });
                repaint();
                return;
            }
            const float t = (float) ((now() - moveStart) / 260.0);
            Nine a; Ten goal;
            target (shown, a, goal);
            const float u = ease (t);
            for (int k = 0; k <= kSlices; ++k) edge[(size_t) k] = lerp (fromEdge[(size_t) k], goal[(size_t) k], u);
            for (int k = 0; k < kSlices; ++k) amount[(size_t) k] = lerp (fromAmount[(size_t) k], a[(size_t) k], u);
            if (t >= 1.0f) stopTimer();
            drawnState = stateNow();
            compose ({ 0, 0, kW, kH });
            repaint();
        }

        int stateNow() const
        {
            return (TE::flyer ? 1 : 0) | (TE::shake ? 2 : 0) | (TE::background ? 4 : 0) | (TE::assistant ? 8 : 0) | (TE::monster << 4);
        }

        // ------------------------------------------------------------ geometry of one slice
        struct Place { float a, b, o, ey, hd, m, z, ix, iy; };
        Place place (int k) const
        {
            Place p;
            p.a = edge[(size_t) k];
            p.b = edge[(size_t) k + 1];
            p.o = juce::jlimit (0.0f, 1.0f, amount[(size_t) k]);
            const float closedEy = 232.0f + (float) ((k * 37) % 5) * 16.0f;
            p.ey = lerp (closedEy, 250.0f, p.o);
            p.hd = lerp (closedEy - 64.0f, 168.0f, p.o);
            const float middle = (p.a + p.b) * 0.5f - SL * p.ey / BH;
            float closed = middle;                                            // the two end slices are cut by the window
            if (k == 0) closed = (p.b - SL * p.ey / BH) * 0.5f + 4.0f;
            if (k == 8) closed = (p.a - SL * p.ey / BH + 980.0f) * 0.5f - 4.0f;
            p.m = lerp (closed, middle, p.o);
            p.z = lerp (0.98f, 1.25f, p.o);
            p.ix = p.m - (209.75f + centre[(size_t) k] - 367.0f) * p.z;
            p.iy = p.ey - 265.75f * p.z;
            return p;
        }

        juce::Point<float> wantedLook (int k, const Place& p) const
        {
            auto step = [] (float v) { return std::round (juce::jlimit (-1.0f, 1.0f, v) * 5.0f) / 5.0f; };
            if (leaving()) return {};
            if (k != shown) return { k < shown ? 1.0f : -1.0f, 0.0f };        // the others look towards the open one
            if (pointer.x < 0.0f) return {};
            return { step ((pointer.x - p.m) / 220.0f), step ((pointer.y - p.ey) / 200.0f) };
        }

        // eyes follow the pointer: only the slices whose eyes changed are drawn again
        void lookAround()
        {
            for (int k = 0; k < kSlices; ++k)
            {
                const auto p = place (k);
                const auto want = wantedLook (k, p);
                auto& spr = sprite[p.o > 0.5f ? 1 : 0][(size_t) k];
                if (spr == nullptr || (spr->lookX == want.x && spr->lookY == want.y) || spr->eyeBottom <= spr->eyeTop) continue;
                const int top = juce::jmax (0, (int) (p.iy * 2.0f) + spr->eyeTop - 2), bottom = juce::jmin ((int) BH * 2, (int) (p.iy * 2.0f) + spr->eyeBottom + 4);
                const int x0 = juce::jmax (0, (int) ((p.a - SL * (p.ey + 60.0f) / BH) * 2.0f) - 4), x1 = juce::jmin (kW, (int) ((p.b - SL * (p.ey - 60.0f) / BH) * 2.0f) + 4);
                if (bottom <= top || x1 <= x0) continue;
                const Rect area (x0, top, x1 - x0, bottom - top);
                compose (area);
                repaint (Rect (area.getX() / 2, area.getY() / 2, area.getWidth() / 2 + 2, area.getHeight() / 2 + 2));
            }
        }

        // ------------------------------------------------------------ the heads
        Sprite& headSprite (int k, bool open, juce::Point<float> look)
        {
            auto& slot = sprite[open ? 1 : 0][(size_t) k];
            auto& data = *head[(size_t) k];
            const bool fresh = slot == nullptr;
            if (! fresh && slot->lookX == look.x && slot->lookY == look.y) return *slot;
            const float z = scaleOf (open);
            data.fx = 40.0f;  data.fy = 0.0f;
            data.fw = std::round (839.0f * z);  data.fh = std::round (1101.0f * z);
            face.setCharacter (&data);
            if (fresh)
            {
                if (open) forgetOpenHeads (k);
                slot = std::make_unique<Sprite>();
                slot->colour.resize ((int) data.fw + 80, juce::jmin (kH, (int) data.fh), 0u);
                slot->cover.resize (slot->colour.w, slot->colour.h, (uint8_t) 0);
                data.pose (0, 0);
                if (! data.spots[0].empty())
                {
                    float top = 1.0e6f, bottom = 0.0f;
                    for (const auto& s : data.spots[0]) { top = juce::jmin (top, s.y); bottom = juce::jmax (bottom, s.y + s.h); }
                    const float sy = data.fh / (float) data.h;
                    slot->eyeTop = juce::jmax (0, (int) (top * sy) - 8);
                    slot->eyeBottom = juce::jmin (slot->colour.h, (int) (bottom * sy) + 10);
                }
            }
            FaceState f;
            f.lookX = look.x;  f.lookY = look.y;
            const int top = fresh ? 0 : slot->eyeTop, bottom = fresh ? slot->colour.h : slot->eyeBottom;
            face.prepare (f, line, top, bottom, 0, 0, kW);
            face.keep (slot->colour, slot->cover, 0, top, bottom);
            slot->lookX = look.x;  slot->lookY = look.y;
            return *slot;
        }

        // the big pictures are only kept for the slices used last
        void forgetOpenHeads (int keep)
        {
            openOrder.erase (std::remove (openOrder.begin(), openOrder.end(), keep), openOrder.end());
            openOrder.push_back (keep);
            while (openOrder.size() > 3)
            {
                sprite[1][(size_t) openOrder.front()].reset();
                openOrder.erase (openOrder.begin());
            }
        }

        // ------------------------------------------------------------ drawing, into `region` of the picture only
        void compose (Rect region)
        {
            region = region.getIntersection ({ 0, 0, kW, kH });
            if (region.isEmpty()) return;
            juce::Image::BitmapData bits (picture, juce::Image::BitmapData::readWrite);
            auto row = [&] (int y) { return reinterpret_cast<uint32_t*> (bits.getLinePointer (y)); };

            const int bh = (int) BH * 2;
            const int sliceBottom = juce::jmin (region.getBottom(), bh);
            auto span = [&] (const Place& p, int Y, int& x0, int& x1)
            {
                const float lean = SL * 2.0f * ((float) Y + 0.5f) / (float) bh;
                x0 = juce::jmax (region.getX(), juce::roundToInt (p.a * 2.0f - lean));
                x1 = juce::jmin (region.getRight(), juce::roundToInt (p.b * 2.0f - lean));
            };

            std::array<uint8_t, (size_t) kW> light;
            for (int k = 0; k < kSlices; ++k)
            {
                const auto p = place (k);
                if (p.b - p.a < 0.5f || p.b * 2.0f <= (float) region.getX() || (p.a - SL) * 2.0f >= (float) region.getRight()) continue;
                const auto& pal = head[(size_t) k]->pal;
                const int head0 = (int) (p.hd * 2.0f);

                for (int Y = region.getY(); Y < sliceBottom; ++Y)             // the block of colour, black under it
                {
                    int x0, x1; span (p, Y, x0, x1);
                    if (x1 > x0) std::fill (row (Y) + x0, row (Y) + x1, opaque (Y < head0 ? pal.c : kBlack));
                }
                const Rect below = Rect (0, head0, kW, bh - head0).getIntersection (region);
                if (! below.isEmpty())                                        // rays from between the eyes
                {
                    juce::Path rays;
                    for (int r = 0; r < 16; ++r)
                    {
                        if (r % 5 == 4) continue;
                        const float an = ((float) r + 0.5f) * juce::MathConstants<float>::pi / 8.0f;
                        rays.addTriangle (p.m, p.ey, p.m + 900.0f * std::sin (an - 0.115f), p.ey - 900.0f * std::cos (an - 0.115f),
                                          p.m + 900.0f * std::sin (an + 0.115f), p.ey - 900.0f * std::cos (an + 0.115f));
                    }
                    const uint32_t deep = opaque (pal.d);
                    scanPath (rays, juce::AffineTransform::scale (2.0f), below, [&] (int y, int x, int n, int a)
                    {
                        int x0, x1; span (p, y, x0, x1);
                        x0 = juce::jmax (x0, x); x1 = juce::jmin (x1, x + n);
                        uint32_t* d = row (y);
                        for (int X = x0; X < x1; ++X) d[X] = a >= 255 ? deep : mix (d[X], deep, (float) a / 255.0f);
                    });
                }

                const auto look = wantedLook (k, p);
                const bool big = p.o > 0.02f;
                const Sprite& spr = headSprite (k, big, look);
                const float zs = scaleOf (big), ratio = zs / p.z;             // (1 except while a slice opens or shuts)
                const int du = juce::roundToInt (65536.0f * ratio);
                const int left = juce::roundToInt (p.ix * 2.0f), top = juce::roundToInt (p.iy * 2.0f);
                const float shade0 = (p.hd) * 2.0f, shadeRange = (float) bh - shade0;
                const float fade0 = (float) top + 0.52f * 1101.0f * p.z, fade1 = (float) top + 0.86f * 1101.0f * p.z;

                for (int Y = region.getY(); Y < sliceBottom; ++Y)
                {
                    int x0, x1; span (p, Y, x0, x1);
                    if (x1 <= x0) continue;
                    float back = 255.0f;                                      // the light: full, then falling away downwards
                    if ((float) Y >= shade0)
                    {
                        const float t = ((float) Y - shade0) / juce::jmax (1.0f, shadeRange);
                        back = t < 0.45f ? lerp (255.0f, 235.0f, t / 0.45f) : lerp (235.0f, 70.0f, (t - 0.45f) / 0.55f);
                    }
                    const auto bg = (uint32_t) juce::roundToInt (back);
                    const auto fg = (uint32_t) juce::roundToInt (255.0f * juce::jlimit (0.0f, 1.0f, (fade1 - (float) Y) / juce::jmax (1.0f, fade1 - fade0)));
                    std::memset (light.data() + x0, (int) bg, (size_t) (x1 - x0));
                    const int v = (int) ((float) (Y - top) * ratio);
                    uint32_t* d = row (Y);
                    if (v >= 0 && v < spr.colour.h)
                    {
                        const uint32_t* c = spr.colour.row (v);
                        const uint8_t* a = spr.cover.row (v);
                        int u = (40 << 16) + (x0 - left) * du;
                        for (int X = x0; X < x1; ++X, u += du)
                        {
                            const int iu = u >> 16;
                            if (iu < 0 || iu >= spr.colour.w || a[iu] == 0) continue;
                            d[X] = over (d[X], c[iu]);
                            light[(size_t) X] = (uint8_t) div255 (bg * (255u - a[iu]) + fg * a[iu]);
                        }
                    }
                    inkRow (d + x0, light.data() + x0, line.row (Y) + x0, x1 - x0);
                }
            }

            auto fill = [&] (const juce::Path& path, const juce::AffineTransform& t, uint32_t colour)          // colour is premultiplied
            {
                scanPath (path, t, region, [&] (int y, int x, int n, int a)
                {
                    uint32_t* d = row (y) + x;
                    const uint32_t c = a >= 255 ? colour : scale (colour, (uint32_t) a);
                    for (int i = 0; i < n; ++i) d[i] = over (d[i], c);
                });
            };
            const auto x2 = juce::AffineTransform::scale (2.0f);
            const auto& letters = Letters::get();
            std::vector<uint8_t> coverage, holes;
            auto word = [&] (const juce::String& s, float h, float gap, const juce::AffineTransform& place2, uint32_t colour)
            {
                const float k = h / 100.0f;
                const auto t = juce::AffineTransform::scale (k).followedBy (place2).scaled (2.0f);
                const float units = letters.displayWidth (s, 100.0f, gap);
                const auto box = juce::Rectangle<float> (-4.0f, -4.0f, units + 8.0f, 108.0f).transformedBy (t).getSmallestIntegerContainer().getIntersection (region);
                if (box.isEmpty()) return;
                letters.renderDisplay (s, gap, t, box, coverage, holes);
                for (int y = 0; y < box.getHeight(); ++y)
                {
                    const uint8_t* c = coverage.data() + (size_t) y * (size_t) box.getWidth();
                    uint32_t* d = row (box.getY() + y) + box.getX();
                    for (int x = 0; x < box.getWidth(); ++x)
                        if (c[x] != 0) d[x] = over (d[x], scale (colour, c[x]));
                }
            };

            // the edges and the names; the open one last, on top
            std::array<int, kSlices> order;
            for (int k = 0; k < kSlices; ++k) order[(size_t) k] = k;
            std::stable_sort (order.begin(), order.end(), [&] (int i, int j) { return amount[(size_t) i] < amount[(size_t) j]; });
            for (const int k : order)
            {
                const auto p = place (k);
                const auto& pal = head[(size_t) k]->pal;
                auto edgeLine = [&] (float x, float width, uint32_t colour)
                {
                    juce::Path l, stroked;
                    l.startNewSubPath (x, 0.0f);
                    l.lineTo (x - SL, BH);
                    juce::PathStrokeType (width).createStrokedPath (stroked, l);
                    fill (stroked, x2, colour);
                };
                edgeLine (p.a, lerp (4.0f, 6.0f, p.o), mix (opaque (kBlack), opaque (pal.s), p.o));
                if (p.o > 0.01f) edgeLine (p.b, 6.0f, premult (pal.s, p.o));

                const juce::String name = Monsters::kThemes[(size_t) k].name;
                auto fit = [&] (float h) { while (letters.displayWidth (name, h, 7.0f) > 262.0f) h -= 1.0f; return h; };
                const float closedH = fit (36.0f), openH = fit (64.0f);
                const float yb = BH - 22.0f;
                float mx = (p.a + p.b) * 0.5f - SL * yb / BH;
                if (k == 0) mx = (p.b - SL * yb / BH) * 0.5f;
                if (k == 8) mx = (p.a - SL * yb / BH + 980.0f) * 0.5f;
                const float h = lerp (closedH, openH, p.o);
                const float angle = lerp (-juce::MathConstants<float>::halfPi + std::atan2 (SL, BH), 0.0f, p.o);
                const float x = lerp (mx - closedH * 0.5f - 4.0f, p.a - SL * (BH - 44.0f) / BH + 30.0f, p.o);
                const float y = lerp (yb, BH - 34.0f - openH, p.o);
                word (name, h, 7.0f, juce::AffineTransform::rotation (angle).translated (x, y), opaque (pal.c));
            }

            // the bar at the bottom: title and the four switches
            const Rect bar = Rect (0, bh, kW, kH - bh).getIntersection (region);
            for (int Y = bar.getY(); Y < bar.getBottom(); ++Y)
                std::fill_n (row (Y) + bar.getX(), bar.getWidth(), opaque (kBlack));
            {
                const auto& pal = head[(size_t) juce::jlimit (0, kSlices - 1, TE::monster)]->pal;
                word ("PICK YOUR CHARACTER", 13.0f, 8.0f, juce::AffineTransform::translation (18.0f, 697.0f), opaque (pal.c));
                const bool titan = TE::monster >= Monsters::kFirstGiant;
                const juce::String labels[4] { TE::flyer ? "FLY: ON" : "FLY: OFF", TE::shake ? "SHAKE: ON" : "SHAKE: OFF", TE::background ? "BG: ON" : "BG: OFF",
                                               titan ? "TOO BIG TO EXIT" : (TE::assistant ? "YOU LIL' FUCKER" : "PLEASE LET ME OUT") };
                const bool on[4] { TE::flyer, TE::shake, TE::background, true };
                float bx = 392.0f;
                for (int i = 0; i < 4; ++i)
                {
                    const float tw = letters.textWidth (labels[i], 8.8f), w = tw + 18.0f;
                    buttons[(size_t) i] = juce::Rectangle<float> (bx, 692.0f, w, 19.0f).getSmallestIntegerContainer();
                    const float dim = i == 3 && titan ? 0.4f : 1.0f;
                    juce::Path box;
                    box.addRectangle (bx, 692.0f, w, 19.0f);
                    if (on[i] && ! (i == 3 && titan)) fill (box, x2, opaque (pal.c));
                    else
                    {
                        juce::Path outline;
                        juce::PathStrokeType (1.6f).createStrokedPath (outline, box);
                        fill (outline, x2, premult (pal.c, dim));
                    }
                    const float k = 8.8f / 100.0f;
                    const auto t = juce::AffineTransform::scale (k * 2.0f).translated ((bx + 9.0f) * 2.0f, (692.0f + 5.3f) * 2.0f);
                    juce::Path pen;
                    juce::PathStrokeType (16.5f * k * 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt).createStrokedPath (pen, letters.textSkeleton (labels[i]), t, 1.0f);
                    fill (pen, {}, on[i] && ! (i == 3 && titan) ? opaque (kBlack) : premult (pal.c, dim));
                    bx += tw + 30.0f;
                }
            }

            const auto& grain = Scene::grainTable();
            for (int Y = region.getY(); Y < region.getBottom(); ++Y)
                grainRow (row (Y) + region.getX(), grain.data() + (size_t) Y * kW + region.getX(), region.getWidth());
        }

        std::array<std::unique_ptr<CharacterData>, kSlices> head;
        std::array<std::unique_ptr<Sprite>, kSlices> sprite[2];
        std::vector<int> openOrder;
        Nine centre {}, amount {}, fromAmount {};
        Ten edge {}, fromEdge {};
        std::array<juce::Rectangle<int>, 4> buttons;
        Face face;
        Plane<uint8_t> line;
        juce::Image picture;
        juce::Point<float> pointer { -1.0f, -1.0f };
        int openedWith = 0, shown = 0, drawnState = -1;
        double moveStart = 0, leaveStart = -1.0;
    };
}
