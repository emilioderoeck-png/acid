#pragma once
#include <map>
#include "../Assistant.h"

// KRAKEN is too big to climb out, so only his arms come in: three of them over the window's edge. Each takes a knob,
// turns it and lets go. The same rules as for the characters that get out: only what mayTouch() allows, every value
// remembered and put back when he is sent away or the window closes, and hands off while the player is dragging.
namespace Look
{
    class Arms : public juce::Component
    {
    public:
        static constexpr int kArms = 3, kBalls = 46;

        // ---- hooks (set by the editor, the same ones the assistant has)
        std::function<std::vector<Assistant::Target>()> findTargets;
        std::function<float (int)> getNorm, getReal;
        std::function<void (int, float)> setNorm;
        std::function<void (int, bool)> gesture;

        Arms()
        {
            setInterceptsMouseClicks (false, false);
            setOpaque (false);
        }

        bool isOut() const { return wanted; }
        bool isBusy() const { if (wanted) return true; for (const auto& a : arm) if (a.stage != Arm::Gone) return true; return ! restoring.empty(); }

        void setColours (juce::Colour black, juce::Colour main, juce::Colour pale, juce::Colour signal)
        {
            k = black; c = main; p = pale; s = signal;
        }

        // the switch: on, the arms come; off, they leave and every knob they turned goes back
        void setWanted (bool w)
        {
            if (w == wanted) return;
            wanted = w;
            if (w)
            {
                finishRestore();
                for (int i = 0; i < kArms; ++i) { arm[(size_t) i] = {}; arm[(size_t) i].wait = 0.15f + 0.55f * (float) i; }
            }
            else
            {
                for (auto& a : arm) withdraw (a);
                for (const auto& kv : touched)
                    if (std::abs (getNorm (kv.first) - kv.second.last) < 0.003f)          // (not if it was changed since)
                    {
                        restoring.push_back ({ kv.first, getNorm (kv.first), kv.second.orig });
                        gesture (kv.first, true);
                    }
                touched.clear();
                restoreT = 0.0f;
            }
        }

        // the window is closing, or another character was picked: all of it at once
        void restoreNow()
        {
            for (auto& a : arm) { withdraw (a); a = {}; }
            finishRestore();
            for (const auto& kv : touched)
                if (std::abs (getNorm (kv.first) - kv.second.last) < 0.003f)
                {
                    gesture (kv.first, true);
                    setNorm (kv.first, kv.second.orig);
                    gesture (kv.first, false);
                }
            touched.clear();
            wanted = false;
            repaint();
        }

        // another page: whatever was in an arm's grip is gone
        void pageChanged() { for (auto& a : arm) withdraw (a); }

        // ~30 times a second
        void update (bool playerDragging)
        {
            if (! isBusy()) return;
            constexpr float dt = 1.0f / 30.0f;
            time += dt;

            if (! restoring.empty())
            {
                restoreT += dt;
                const float u = juce::jmin (1.0f, restoreT), e = u * u * (3.0f - 2.0f * u);
                for (const auto& r : restoring) setNorm (r.param, r.from + (r.to - r.from) * e);
                if (u >= 1.0f) { for (const auto& r : restoring) gesture (r.param, false); restoring.clear(); }
            }

            if (playerDragging)
                for (auto& a : arm) { withdraw (a); a.wait = juce::jmax (a.wait, 1.2f); }

            for (int i = 0; i < kArms; ++i)
            {
                auto& a = arm[(size_t) i];
                a.t += dt;
                switch (a.stage)
                {
                    case Arm::Gone:
                        if (wanted && ! playerDragging && (a.wait -= dt) <= 0.0f) take (i);
                        break;
                    case Arm::Reach:
                        a.out = ease (a.t / 0.85f);
                        if (a.t >= 0.85f)
                        {
                            a.stage = Arm::Turn; a.t = 0.0f;
                            a.from = getNorm (a.param);
                            if (touched.find (a.param) == touched.end()) touched[a.param] = { a.from, a.from };
                            gesture (a.param, true);
                            a.holding = true;
                        }
                        break;
                    case Arm::Turn:
                    {
                        const float u = ease (a.t / 1.0f), v = a.from + (a.to - a.from) * u;
                        setNorm (a.param, v);
                        touched[a.param].last = getNorm (a.param);
                        a.twist = (a.to - a.from) * u * 4.7f;
                        if (a.t >= 1.0f) { release (a); a.stage = Arm::Hold; a.t = 0.0f; }
                        break;
                    }
                    case Arm::Hold:
                        if (a.t >= 0.35f) { a.stage = Arm::Back; a.t = 0.0f; a.start = a.out; }
                        break;
                    case Arm::Back:
                        a.out = a.start * (1.0f - ease (a.t / 0.7f));
                        if (a.t >= 0.7f) { a.stage = Arm::Gone; a.out = 0.0f; a.wait = 0.8f + rnd.nextFloat() * 2.2f; a.param = -1; }
                        break;
                }
            }

            juce::RectangleList<int> dirty (painted);
            painted.clear();
            for (int i = 0; i < kArms; ++i)
                if (arm[(size_t) i].out > 0.01f)
                {
                    draw (i);
                    painted.add (arm[(size_t) i].area);
                }
            dirty.add (painted);
            for (const auto& r : dirty) repaint (r);
        }

        void paint (juce::Graphics& g) override
        {
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            for (const auto& a : arm)
                if (a.out > 0.01f && a.image.isValid())
                    g.drawImage (a.image, a.area.getX(), a.area.getY(), a.area.getWidth(), a.area.getHeight(),
                                 0, 0, a.area.getWidth() * 2, a.area.getHeight() * 2);
        }

    private:
        struct Arm
        {
            enum Stage { Gone, Reach, Turn, Hold, Back };
            Stage stage = Gone;
            float t = 0, wait = 0, out = 0, start = 1, from = 0, to = 0, twist = 0, knobR = 20, bend = 1, grip = 0;
            int param = -1;
            bool holding = false;
            juce::Point<float> root, knob;
            juce::Image image;                  // twice the size of its area
            juce::Rectangle<int> area;
        };
        struct Touched { float orig, last; };
        struct Return { int param; float from, to; };
        struct Cell { float d, nx, ny, r, along; };              // a pixel of an arm being drawn

        static float ease (float u) { u = juce::jlimit (0.0f, 1.0f, u); return u * u * (3.0f - 2.0f * u); }

        void release (Arm& a)
        {
            if (a.holding) gesture (a.param, false);
            a.holding = false;
        }
        void withdraw (Arm& a)
        {
            if (a.stage == Arm::Gone || a.stage == Arm::Back) return;
            release (a);
            a.stage = Arm::Back; a.t = 0.0f; a.start = a.out;
        }
        void finishRestore()
        {
            for (const auto& r : restoring) { setNorm (r.param, r.to); gesture (r.param, false); }
            restoring.clear();
        }

        void take (int index)
        {
            auto& a = arm[(size_t) index];
            a.wait = 0.5f;
            if (! findTargets) return;
            std::vector<Assistant::Target> knobs;
            for (const auto& t : findTargets())
            {
                if (t.param < 0 || t.kind != Assistant::kKnob || ! Assistant::mayTouch (t.param, getReal)) continue;
                bool taken = false;
                for (const auto& o : arm) taken = taken || (o.stage != Arm::Gone && o.param == t.param);
                for (const auto& r : restoring) taken = taken || r.param == t.param;
                if (! taken) knobs.push_back (t);
            }
            if (knobs.empty()) return;
            const auto t = knobs[(size_t) rnd.nextInt ((int) knobs.size())];

            const float cur = getNorm (t.param), lo = t.param == AE_S ? 0.35f : 0.04f, hi = 0.96f;
            float to = cur + (0.3f + 0.4f * rnd.nextFloat()) * (rnd.nextBool() ? 1.0f : -1.0f);
            if (to < lo || to > hi) to = cur + (cur - to);
            a.to = juce::jlimit (lo, hi, to);
            if (std::abs (a.to - cur) < 0.15f) a.to = juce::jlimit (lo, hi, cur < 0.5f ? cur + 0.3f : cur - 0.3f);

            a.param = t.param;
            a.knob = t.aim.toFloat();
            a.knobR = juce::jlimit (10.0f, 46.0f, (float) juce::jmin (t.b.getWidth(), t.b.getHeight()) * 0.42f);
            // over the nearest of the left, right and lower edges (each arm from its own, when it is not too far)
            const float w = (float) getWidth(), h = (float) getHeight();
            const float far[3] { a.knob.x, w - a.knob.x, h - a.knob.y };
            int side = index == 0 ? 0 : index == 1 ? 1 : 2;
            const int nearest = far[0] < far[1] ? (far[0] < far[2] ? 0 : 2) : (far[1] < far[2] ? 1 : 2);
            if (far[side] > 520.0f) side = nearest;
            const float slide = (rnd.nextFloat() - 0.5f) * 220.0f;
            a.root = side == 0 ? juce::Point<float> (-44.0f, juce::jlimit (60.0f, h - 20.0f, a.knob.y + slide))
                   : side == 1 ? juce::Point<float> (w + 44.0f, juce::jlimit (60.0f, h - 20.0f, a.knob.y + slide))
                               : juce::Point<float> (juce::jlimit (20.0f, w - 20.0f, a.knob.x + slide), h + 44.0f);
            a.bend = rnd.nextBool() ? 1.0f : -1.0f;
            a.twist = 0.0f;
            a.stage = Arm::Reach; a.t = 0.0f; a.out = 0.0f;
        }

        // the arm as a chain of balls: a swinging reach to the knob, then a curl round it
        void chain (int index, std::array<juce::Point<float>, kBalls>& at, std::array<float, kBalls>& radius) const
        {
            const auto& a = arm[(size_t) index];
            const float grip = a.knobR + 7.0f;
            auto dir = a.knob - a.root;
            const float length = juce::jmax (1.0f, dir.getDistanceFromOrigin());
            dir /= length;
            const juce::Point<float> side (-dir.y * a.bend, dir.x * a.bend);
            const float enter = std::atan2 (side.y, side.x);                        // where it meets the knob's rim
            const auto meet = a.knob + side * grip;
            const auto c1 = a.root + dir * (length * 0.35f) + side * (length * 0.30f + 30.0f);
            const auto c2 = meet - juce::Point<float> (-side.y * a.bend, side.x * a.bend) * (length * 0.28f);
            const float curl = 4.2f * grip, reach = length * 1.12f, total = reach + curl;

            for (int i = 0; i < kBalls; ++i)
            {
                const float u = (float) i / (float) (kBalls - 1), d = u * a.out * total;
                juce::Point<float> q;
                if (d <= reach)
                {
                    const float v = d / reach, w = 1.0f - v;
                    q = a.root * (w * w * w) + c1 * (3 * w * w * v) + c2 * (3 * w * v * v) + meet * (v * v * v);
                    q += side * (std::sin (v * 9.0f - time * 3.2f + (float) index * 2.1f) * 7.0f * std::sin (v * juce::MathConstants<float>::pi));
                }
                else
                {
                    const float turn = (d - reach) / grip, along = turn / 4.2f;
                    const float angle = enter + a.bend * turn + a.twist;
                    const float out = grip * (1.0f - 0.18f * along);
                    q = a.knob + juce::Point<float> (std::cos (angle), std::sin (angle)) * out;
                }
                at[(size_t) i] = q;
                radius[(size_t) i] = 2.4f + 23.0f * std::pow (1.0f - u * a.out, 1.35f);
            }
        }

        // drawn like the rest of him: one light from above left, and the tone cut into engraved lines
        void draw (int index)
        {
            auto& a = arm[(size_t) index];
            std::array<juce::Point<float>, kBalls> at;
            std::array<float, kBalls> rad;
            chain (index, at, rad);

            juce::Rectangle<float> box (at[0].x, at[0].y, 0.0f, 0.0f);
            for (int i = 0; i < kBalls; ++i) box = box.getUnion ({ at[(size_t) i].x - rad[(size_t) i] - 9, at[(size_t) i].y - rad[(size_t) i] - 9,
                                                                   2 * rad[(size_t) i] + 18, 2 * rad[(size_t) i] + 18 });
            a.area = box.getSmallestIntegerContainer().getIntersection (getLocalBounds());
            const int W = a.area.getWidth() * 2, H = a.area.getHeight() * 2;
            if (W <= 0 || H <= 0) { a.image = {}; return; }
            if (! a.image.isValid() || a.image.getWidth() < W || a.image.getHeight() < H)
                a.image = juce::Image (juce::Image::ARGB, juce::jmax (W, a.image.getWidth()), juce::jmax (H, a.image.getHeight()), true);
            else
                a.image.clear ({ 0, 0, W, H });

            // nearest distance to the chain for every pixel of it, with the way out from the spine and the radius there
            cells.assign ((size_t) (W * H), Cell { 100.0f, 0.0f, 0.0f, 1.0f, 0.0f });
            const juce::Point<float> org ((float) a.area.getX(), (float) a.area.getY());
            for (int i = 0; i + 1 < kBalls; ++i)
            {
                const auto p0 = (at[(size_t) i] - org) * 2.0f, p1 = (at[(size_t) i + 1] - org) * 2.0f;
                const float r0 = rad[(size_t) i] * 2.0f, r1 = rad[(size_t) i + 1] * 2.0f, grow = juce::jmax (r0, r1) + 4.0f;
                const int x0 = juce::jmax (0, (int) (juce::jmin (p0.x, p1.x) - grow)), x1 = juce::jmin (W, (int) (juce::jmax (p0.x, p1.x) + grow) + 1);
                const int y0 = juce::jmax (0, (int) (juce::jmin (p0.y, p1.y) - grow)), y1 = juce::jmin (H, (int) (juce::jmax (p0.y, p1.y) + grow) + 1);
                const auto seg = p1 - p0;
                const float len2 = juce::jmax (0.001f, seg.x * seg.x + seg.y * seg.y);
                for (int y = y0; y < y1; ++y)
                    for (int x = x0; x < x1; ++x)
                    {
                        const float px = (float) x + 0.5f - p0.x, py = (float) y + 0.5f - p0.y;
                        const float h = juce::jlimit (0.0f, 1.0f, (px * seg.x + py * seg.y) / len2);
                        const float ex = px - seg.x * h, ey = py - seg.y * h, r = r0 + (r1 - r0) * h;
                        const float dist = std::sqrt (ex * ex + ey * ey), d = dist - r;
                        auto& cell = cells[(size_t) (y * W + x)];
                        if (d < cell.d) cell = { d, ex / juce::jmax (0.001f, r), ey / juce::jmax (0.001f, r), r, ((float) i + h) / (float) (kBalls - 1) };
                    }
            }

            juce::Image::BitmapData out (a.image, juce::Image::BitmapData::readWrite);
            auto blend = [] (juce::Colour from, juce::Colour to, float t) { return from.interpolatedWith (to, juce::jlimit (0.0f, 1.0f, t)); };
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    const auto& q = cells[(size_t) (y * W + x)];
                    if (q.d >= 5.0f) continue;
                    const float cover = juce::jlimit (0.0f, 1.0f, 5.0f - q.d);          // a black skin round it all
                    auto colour = k;
                    if (q.d < 0.5f)
                    {
                        const float nz = std::sqrt (juce::jmax (0.0f, 1.0f - q.nx * q.nx - q.ny * q.ny));
                        const float light = juce::jlimit (0.0f, 1.0f, -0.55f * q.nx - 0.62f * q.ny + 0.56f * nz);
                        const float shade = juce::jlimit (0.0f, 1.0f, light * 1.15f - 0.05f);
                        // lines 3.2 points apart that bend with the surface
                        const float wave = std::fmod ((float) (x + a.area.getX() * 2) * 0.28f + (float) (y + a.area.getY() * 2) * 0.96f + q.nx * q.r * 0.35f + 6400.0f, 6.4f) / 6.4f;
                        const float screen = std::abs (wave * 2.0f - 1.0f);
                        colour = blend (k, c, (shade - screen) * 3.0f + 0.5f);
                        if (light > 0.9f) colour = blend (colour, p, (light - 0.9f) * 14.0f);
                        colour = blend (k, colour, -q.d);
                        if (q.d > -3.0f && q.nx * 0.8f + q.ny * 0.55f > 0.25f) colour = blend (colour, c, (q.d + 3.0f));     // rim light below
                        if (q.d > -2.6f && -q.nx * 0.55f - q.ny * 0.62f > 0.35f) colour = p;                              // pale edge to the light
                        // suckers along the underside
                        const float su = std::fmod (q.along * 17.0f, 1.0f) - 0.5f, sv = q.ny - 0.52f;
                        const float ring = std::sqrt (su * su * 3.2f + (sv * sv + (q.nx * q.nx) * 0.15f) * 9.0f);
                        if (ring < 1.0f && q.r > 7.0f) colour = ring > 0.6f ? p : (ring < 0.28f ? s : k);
                    }
                    {
                        auto* px = reinterpret_cast<juce::PixelARGB*> (out.getPixelPointer (x, y));
                        px->setARGB ((juce::uint8) juce::roundToInt (cover * 255.0f), colour.getRed(), colour.getGreen(), colour.getBlue());
                        px->premultiply();
                    }
                }
        }

        std::array<Arm, kArms> arm;
        std::map<int, Touched> touched;
        std::vector<Return> restoring;
        std::vector<Cell> cells;
        juce::RectangleList<int> painted;
        juce::Colour k, c, p, s;
        juce::Random rnd;
        float time = 0, restoreT = 0;
        bool wanted = false;
    };
}
