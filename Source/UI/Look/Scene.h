#pragma once
#include "Display.h"
#include "Character.h"
#include "Floor.h"
#include <deque>
#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
#elif defined (__ARM_NEON) || defined (_M_ARM64)
 #include <arm_neon.h>
#endif

// The whole window, painted by one renderer into its own buffers at 2x:
//   art    colour
//   shade  how lit each pixel is (255 = no ink); the line screen, fixed to the window, turns it into ink
//   text   lettering and flat marks, premultiplied
// final pixel = text over (art inked by the line screen from shade), plus an even, fine print grain.
// Stacking: sky with rays, character, header band, character again in front of it, floor, then the page's list.
// Plain memory and plain loops: no fonts, no native images, no calls back into the message thread.
namespace Look
{
    // what the message thread says about this moment
    struct Snapshot
    {
        const void* characterData = nullptr;
        size_t characterSize = 0;
        std::shared_ptr<const List> page;

        // the sixteen steps round the character's head, and what is playing
        std::array<bool, 16> gate {}, accent {};
        std::array<int, 16> offset {};
        int step = -1;                          // the step being played on the bar in view, or -1
        unsigned triggers = 0;
        float velocity = 0, peak = 0, bpm = 0, filterEnv = 0, ampEnv = 0;
        bool active = false;                    // something sounds, or a hand is on a control

        FloorView floor;
        // the filter page's floor follows the sound: cutoff, how far the envelope opens it, resonance and type
        float cutoff = 330, envAmt = 0, reso = 0.6f;
        int response = 0;
        std::shared_ptr<const std::vector<float>> floorSamples;    // the other pages' cross-section
        int floorId = 1;                        // which page's floor: its past is forgotten when the page changes
        float floorLo = 0.0f, floorHi = 1.0f;   // the stretch of q the samples cover

        // where the envelopes are now (the filter page)
        bool envLines = false;
        float fx0 = 606, fw = 374, fy0 = 424, fh = 102, fPeak = 0.03f, fDecay = 0.56f, fSustain = 0;
        float ay0 = 652, ah = 78, aPeak = 0.03f, aHold = 0.60f;
    };

    class Scene
    {
    public:
        static constexpr int kTile = 40, kTilesX = (kW + kTile - 1) / kTile, kTilesY = (kH + kTile - 1) / kTile;
        static constexpr int kTiles = kTilesX * kTilesY;
        static constexpr int kDynamicRows = 980;        // below this there is nothing behind the page's list but black
        using Mask = std::vector<uint8_t>;

        Scene()
        {
            for (auto& b : baseArt) b.resize (kW, kH, kBlack);
            for (auto& b : baseShade) b.resize (kW, kH, 255);
            frontArt.resize (kW, kH, 0);
            frontShade.resize (kW, kH, 0);
            frontAlpha.resize (kW, kH, 0);
            textLayer.resize (kW, kH, 0);
            out.resize (kW, kH, kBlack);
            line.resize (kW, kH, 0);
            for (int y = 0; y < kH; ++y)
                for (int x = 0; x < kW; ++x)
                {
                    float ph = ((float) x * 0.5f + (float) y * 0.87f) / 8.0f;
                    ph -= std::floor (ph);
                    line.row (y)[x] = (uint8_t) juce::roundToInt (std::abs (ph - 0.5f) * 2.0f * 255.0f);
                }
            // the first light level that takes no ink at all
            firstClean = 0;
            while (firstClean < 255 && (((255 - firstClean) * 287) >> 8) - 13 > 0) ++firstClean;
            makeGrain();
            // (a shadow thrown 8 px down, blurred by 12: the edge of the band seen through a normal curve)
            for (int y = 0; y < 92; ++y)
            {
                const float t = ((float) (y + kHeader) + 0.5f - 224.0f) / 24.0f;
                headerShadow[(size_t) y] = (uint16_t) juce::roundToInt ((1.0f - 0.6f * 0.5f * std::erfc (t / std::sqrt (2.0f))) * 256.0f);
            }
        }

        // one frame, `seconds` after the last. Returns the tiles of out() that changed.
        const Mask& render (const Snapshot& s, double seconds)
        {
            changed.assign (kTiles, 0);
            if (s.characterData != characterKey) setCharacter (s);
            if (character == nullptr) return changed;

            const int before = tick;
            clock += seconds;
            for (int n = (int) (clock * 30.0) - tick; n > 0; --n)
            {
                if (n > 4) { tick += n - 4; n = 4; }
                advance (s);
                ++tick;
            }

            const bool listChanged = s.page != nullptr && (s.page != page || everything);
            if (listChanged) updateLayers (*s.page);

            if (tick != before || everything || listChanged || lastActive != s.active)
                drawBase (s);
            lastActive = s.active;

            updateMarks (s);

            if (everything) std::fill (changed.begin(), changed.end(), (uint8_t) 1);
            // neighbouring tiles are put together as one stretch, so that memory is read in long straight lines
            for (int t = 0; t < kTiles;)
            {
                if (changed[(size_t) t] == 0) { ++t; continue; }
                int end = t + 1;
                while (end % kTilesX != 0 && changed[(size_t) end] != 0) ++end;
                compose (t, end - t);
                t = end;
            }
            everything = false;
            return changed;
        }

        const Plane<uint32_t>& image() const { return out; }

        static Rect tileRect (int t)
        {
            return Rect ((t % kTilesX) * kTile, (t / kTilesX) * kTile, kTile, kTile).getIntersection ({ 0, 0, kW, kH });
        }

    private:
        // ------------------------------------------------------------ state that moves with time
        struct Mark { Rect r; };

        std::unique_ptr<CharacterData> character;
        const void* characterKey = nullptr;
        Face face;
        std::shared_ptr<const List> page;
        std::vector<Prim> drawn;
        std::map<uint64_t, std::shared_ptr<const SolidImage>> solids;

        Plane<uint32_t> baseArt[2], frontArt, textLayer, out, skyArt;
        Plane<uint8_t> baseShade[2], frontShade, frontAlpha, skyShade, line;
        int current = 0;
        std::vector<int8_t> grain;
        int firstClean = 255;
        Mask changed;
        bool everything = true, lastActive = false;

        double clock = 0;
        int tick = 0, age = 1000, lastStep = -2;
        unsigned lastTrigger = 0;
        float fx = -1, accentLevel = 0, hit = 0, lookX = 0, lookY = 0, beat = 0, env = 0;
        std::deque<std::pair<FloorShape, float>> history;      // cross-section and the line's extra width, newest first
        int floorShown = 0;
        uint64_t skyKey = 0, faceKey = 0;
        int faceTick = 0;
        float faceJaw = 0;
        int faceSlip = 0;
        int slipFrames = 0, barTicks = 1000;     // the torn picture; time since the bar began
        float lastAccent = 0;
        bool headerDrawn[2] {};
        uint64_t headerFace[2] {};
        std::array<uint16_t, 92> headerShadow {};
        static constexpr int kHeader = 208;
        std::vector<Rect> marks;

        void setCharacter (const Snapshot& s)
        {
            characterKey = s.characterData;
            character = CharacterData::parse (s.characterData, s.characterSize);
            face.setCharacter (character.get());
            skyKey = 0;
            faceKey = 0;
            headerDrawn[0] = headerDrawn[1] = false;
            headerFace[0] = headerFace[1] = 0;
            solids.clear();
            page.reset(); drawn.clear();
            frontArt.fill ({ 0, 0, kW, kH }, 0); frontShade.fill ({ 0, 0, kW, kH }, 0); frontAlpha.fill ({ 0, 0, kW, kH }, 0); textLayer.fill ({ 0, 0, kW, kH }, 0);
            everything = true;
            if (character == nullptr) return;
            skyShade.resize (kW, 660, 255);
            skyArt.resize (kW, 660, kBlack);
            const float ex = character->skyX, ey = character->skyY;
            for (int y = 0; y < 660; ++y)
                for (int x = 0; x < kW; ++x)
                {
                    const float d = std::hypot ((float) x * 0.5f - ex, (float) y * 0.5f - ey);
                    const float v = d <= 245.0f ? 1.0f : d >= 700.0f ? 0.47f : 1.0f - 0.53f * (d - 245.0f) / 455.0f;
                    skyShade.row (y)[x] = (uint8_t) juce::roundToInt (v * 255.0f);
                }
        }

        void advance (const Snapshot& s)
        {
            const bool newStep = s.step != lastStep;
            const bool newTrigger = s.triggers != lastTrigger;
            if (s.step >= 0 && newStep && s.gate[(size_t) (s.step % 16)])
            {
                hit = 1.0f;
                accentLevel = s.accent[(size_t) (s.step % 16)] ? 1.0f : accentLevel * 0.3f;
            }
            else if (s.step < 0 && newTrigger)
            {
                hit = 1.0f;
                accentLevel = s.velocity > 0.85f ? 1.0f : accentLevel * 0.3f;
            }
            lastStep = s.step;
            if (newTrigger) age = 0; else ++age;
            lastTrigger = s.triggers;

            // where the eyes look: where the note is
            float tx = 0.0f, ty = 0.0f;
            if (s.step >= 0)
            {
                const auto i = (size_t) (s.step % 16);
                tx = ((float) (s.step % 16) - 7.5f) / 7.5f;
                ty = s.gate[i] ? -((float) s.offset[i] - 6.0f) / 12.0f : 0.4f;
                ty = juce::jlimit (-1.0f, 1.0f, ty);
            }
            lookX += (tx - lookX) * 0.35f;
            lookY += (ty - lookY) * 0.35f;

            const float bpm = s.bpm > 1.0f ? s.bpm : 120.0f;
            beat += (s.active ? bpm / 60.0f : 0.5f) / 30.0f;

            // the filter as the floor shows it
            const float v = std::log2 (juce::jmax (20.0f, s.cutoff)) + s.filterEnv * 5.0f * s.envAmt;
            fx = fx < 0 || v > fx ? v : fx + (v - fx) * 0.34f;
            fx = juce::jmin (fx, std::log2 (9000.0f));

            FloorShape shape;
            if (s.floorSamples != nullptr) { shape.kind = FloorShape::sampled; shape.samples = s.floorSamples; shape.lo = s.floorLo; shape.hi = s.floorHi; }
            else
            {
                shape.centre = (90.0f + 240.0f * (fx - std::log2 (100.0f)) / std::log2 (10.0f) - 330.0f) / 1519.0f + 0.36f;
                shape.reso = s.reso;
                shape.amp = 52.0f + 70.0f * s.reso + 16.0f * accentLevel;
                shape.response = s.response;
            }
            if (s.floorId != floorShown) { history.clear(); floorShown = s.floorId; }
            history.push_front ({ shape, accentLevel });
            if (history.size() > 34) history.pop_back();

            // (an accent has just landed)
            if (accentLevel > 0.9f && lastAccent <= 0.9f) slipFrames = 4;
            else if (slipFrames > 0) --slipFrames;
            lastAccent = accentLevel;
            if (s.step >= 0 && newStep && s.step % 16 == 0) barTicks = 0; else ++barTicks;

            accentLevel *= 0.80f;
            hit *= 0.72f;
            env = s.filterEnv;
        }

        // the face is the dearest thing to make: it is made again only when it would look different, and at most
        // every third frame (an accent opening the mouth does not wait)
        void prepareFace (const FaceState& f)
        {
            auto q = [] (float v, float steps) { return (int64_t) juce::roundToInt (v * steps) + 512; };
            uint64_t key = (uint64_t) f.phase;
            for (auto part : { q (f.jaw, 12), q (f.gain, 24), q (f.lookX, 16), q (f.lookY, 6), q (f.bob, 1), q (f.scale, 200), q (f.blink, 3), q (f.drift, 1), (int64_t) f.slip, q (f.runner, 24) })
                key = key * 1031 + (uint64_t) part;
            if (key == faceKey) return;
            if (faceKey != 0 && tick - faceTick < 3 && f.jaw < faceJaw + 0.3f && f.slip == faceSlip) return;
            faceKey = key; faceTick = tick; faceJaw = f.jaw; faceSlip = f.slip;
            face.prepare (f, line, 0, 660, kHeader, character->behindX0 * 2, character->behindX1 * 2);
            face.slipRows (f.slip);
        }

        // ------------------------------------------------------------ the sky, the character, the header and the floor
        void drawSky (const Snapshot& s)
        {
            const auto& pal = character->pal;
            const float ac = std::round (accentLevel * 8.0f) / 8.0f, hh = std::round (hit * 2.0f) / 2.0f;
            uint64_t key = 0x10000;
            for (int i = 0; i < 16; ++i) key = key * 5 + (s.gate[(size_t) i] ? (s.accent[(size_t) i] ? 2u : 1u) : 0u);
            key = key * 31 + (uint64_t) (s.step + 2);
            key = key * 31 + (uint64_t) (ac * 8.0f);
            key = key * 31 + (uint64_t) (hh * 2.0f) + 1;
            if (key == skyKey) return;
            skyKey = key;
            skyArt.fill ({ 0, 0, kW, 660 }, kBlack);
            const float ex = character->skyX, ey = character->skyY;
            for (int q = 0; q < 16; ++q)
            {
                const bool gated = s.gate[(size_t) q];
                float w = gated ? (s.accent[(size_t) q] ? 0.25f : 0.17f) : 0.018f;
                const bool on = s.step >= 0 && q == s.step % 16 && gated;
                if (on) w += 0.05f * hh;
                const uint32_t c = opaque (on ? pal.s : mix (pal.d, pal.c, 0.12f * ac));
                const float m = ((float) q + 0.5f) * juce::MathConstants<float>::pi / 8.0f;
                // (never more than 60% of its sixteenth of the circle, or neighbouring rays close up and the sky loses its black)
                const float half = juce::jmin (w / (gated && ! s.accent[(size_t) q] ? 1.7f : 1.45f), 0.3f * juce::MathConstants<float>::pi / 8.0f);
                juce::Path p;
                p.startNewSubPath (ex, ey);
                p.lineTo (List::polar (ex, ey, 1200.0f, m - half));
                p.lineTo (List::polar (ex, ey, 1200.0f, m + half));
                p.closeSubPath();
                scanPath (p, x2(), { 0, 0, kW, 660 }, [&] (int y, int x, int n, int a)
                {
                    uint32_t* d = skyArt.row (y) + x;
                    if (a >= 255) std::fill_n (d, n, c);
                    else for (int i = 0; i < n; ++i) d[i] = over (d[i], scale (c, (uint32_t) a));
                });
            }
        }

        void drawBase (const Snapshot& s)
        {
            current ^= 1;
            auto& art = baseArt[current];
            auto& shade = baseShade[current];
            const auto& pal = character->pal;

            drawSky (s);
            // (the header band covers the top of the window: only the strip where the character passes behind it changes there)
            const int bx0 = character->behindX0 * 2, bx1 = character->behindX1 * 2;
            for (int y = kHeader; y < 660; ++y)
            {
                std::memcpy (art.row (y), skyArt.row (y), (size_t) kW * 4);
                std::memcpy (shade.row (y), skyShade.row (y), (size_t) kW);
            }
            art.fill ({ 0, 660, kW, kDynamicRows - 660 }, kBlack);
            shade.fill ({ 0, 660, kW, kDynamicRows - 660 }, 255);

            // the character
            using Move = CharacterData::Move;
            const auto move = character->move;
            FaceState f;
            const int phases = character->phases;
            f.phase = phases > 1 ? ((int) (beat * 16.0f / (move == Move::slow ? 16.0f : 8.0f))) % phases : 0;
            f.jaw = juce::jmin (1.0f, accentLevel * 1.05f);
            f.gain = 0.86f + 0.16f * juce::jmin (1.0f, s.peak * 3.5f) + 0.42f * accentLevel;
            const bool resting = s.step >= 0 && ! s.gate[(size_t) (s.step % 16)];
            f.bob = (resting ? 6.0f * (1.0f - hit) : 0.0f) - 3.0f * hit;
            if (! s.active) { f.bob = 2.0f * std::sin (beat * 1.3f); f.gain = 0.92f; }
            f.scale = 1.0f + 0.022f * accentLevel;
            f.lookX = lookX; f.lookY = lookY;
            f.blink = juce::jmax (0.0f, 1.0f - std::abs ((float) (tick % 97) - 50.0f) / 2.5f);
            if (move == Move::still && accentLevel < 0.2f) { f.phase = 0; f.bob = 0.0f; f.gain = 0.92f; f.jaw = 0.0f; f.scale = 1.0f; }
            if (move == Move::drift) f.drift = 10.0f * std::sin (beat * juce::MathConstants<float>::pi / 8.0f);
            if (move == Move::slices) f.slip = slipFrames > 2 ? 1 : slipFrames > 0 ? 2 : 0;
            if (move == Move::visor)
            {
                const float t = s.step >= 0 ? (float) barTicks / 20.0f : s.active ? std::fmod (beat, 4.0f) / 1.3f : 2.0f;
                f.runner = t <= 1.0f ? t : -1.0f;
            }
            prepareFace (f);
            face.put (art, shade, { 0, kHeader, kW, 660 - kHeader });

            // the header band and its shade on what is below it
            const uint32_t C = opaque (pal.c);
            if (! headerDrawn[current])
            {
                art.fill ({ 0, 0, kW, kHeader }, C);
                shade.fill ({ 0, 0, kW, kHeader }, 255);
                headerDrawn[current] = true;
            }
            for (int y = kHeader; y < kHeader + 92; ++y)
            {
                const auto keep = headerShadow[(size_t) (y - kHeader)];
                uint8_t* d = shade.row (y);
                for (int x = 0; x < kW; ++x) d[x] = (uint8_t) (((uint16_t) d[x] * keep) >> 8);
            }
            // (above the band's lower edge a buffer keeps what it was given until the face is made again)
            if (headerFace[current] != faceKey)
            {
                headerFace[current] = faceKey;
                art.fill ({ bx0, 0, bx1 - bx0, kHeader }, C);
                shade.fill ({ bx0, 0, bx1 - bx0, kHeader }, 255);
                face.put (art, shade, { bx0, 0, bx1 - bx0, kHeader });
            }
            face.put (art, shade, { bx0, kHeader, bx1 - bx0, 660 - kHeader });
            if (move == Move::drool && s.active) drawDrool (f, art, shade);
            drawFloor (s, art, shade);

            // which tiles differ from the frame before
            for (int ty = 0; ty * kTile < kDynamicRows; ++ty)
                for (int tx = 0; tx < kTilesX; ++tx)
                {
                    const auto r = tileRect (ty * kTilesX + tx);
                    if (r.getBottom() <= kHeader && (r.getRight() <= bx0 || r.getX() >= bx1)) continue;
                    for (int y = r.getY(); y < juce::jmin (kDynamicRows, r.getBottom()); ++y)
                        if (std::memcmp (art.row (y) + r.getX(), baseArt[current ^ 1].row (y) + r.getX(), (size_t) r.getWidth() * 4) != 0
                            || std::memcmp (shade.row (y) + r.getX(), baseShade[current ^ 1].row (y) + r.getX(), (size_t) r.getWidth()) != 0)
                        {
                            changed[(size_t) (ty * kTilesX + tx)] = 1;
                            break;
                        }
                }
        }

        // a few drops falling from the jaws, each on its own count
        void drawDrool (const FaceState& f, Plane<uint32_t>& art, Plane<uint8_t>& shade)
        {
            const float x = character->fx * 0.5f + character->mouthX / (float) character->w * character->fw * 0.5f;
            const float y = character->fy * 0.5f + character->mouthY / (float) character->h * character->fh * 0.5f + f.bob * 0.5f;
            for (int i = 0; i < 3; ++i)
            {
                float t = (float) tick / (38.0f + 9.0f * (float) i) + 0.37f * (float) i;
                t -= std::floor (t);
                const float dx = (float) (i - 1) * 26.0f, fall = 52.0f * t * t, r = 2.2f + 1.6f * juce::jmin (1.0f, t * 3.0f);
                juce::Path drop;
                drop.addEllipse (x + dx - r, y + fall - r, r * 2.0f, r * 2.0f);
                drop.addTriangle (x + dx - r * 0.85f, y + fall - r * 0.4f, x + dx + r * 0.85f, y + fall - r * 0.4f, x + dx, y + fall - r * (2.2f + 2.0f * t));
                juce::Path rim;
                juce::PathStrokeType (2.0f).createStrokedPath (rim, drop);
                for (auto part : { std::make_pair (&rim, kBlack), std::make_pair (&drop, opaque (character->pal.p)) })
                    scanPath (*part.first, x2(), { 0, 0, kW, 660 }, [&] (int py, int px, int n, int a)
                    {
                        uint32_t* d = art.row (py) + px;
                        uint8_t* v = shade.row (py) + px;
                        for (int k = 0; k < n; ++k)
                        {
                            d[k] = scale (d[k], 255u - (uint32_t) juce::jmin (a, 255)) + scale (part.second, (uint32_t) juce::jmin (a, 255));
                            if (a > 127) v[k] = 255;
                        }
                    });
            }
        }

        void drawFloor (const Snapshot& s, Plane<uint32_t>& art, Plane<uint8_t>& shade)
        {
            if (history.empty()) return;
            const auto& pal = character->pal;
            const auto& view = s.floor;
            const int N = view.rows, M = view.columns;
            const float secondsNow = (float) tick;
            const float travel = secondsNow * 0.5f, ph = travel - std::floor (travel);
            const int scroll = (int) travel;
            const Rect clip (0, (int) view.clipTop * 2, kW, kDynamicRows - (int) view.clipTop * 2);

            std::vector<juce::Point<float>> grid ((size_t) ((N + 1) * (M * 2 + 1)));
            for (int row = 0; row <= N; ++row)
            {
                float k = row > 0 ? (float) row + ph : 0.0f;
                k = juce::jmin (k, (float) N);
                const auto& shape = history[(size_t) juce::jlimit (0, (int) history.size() - 1, (int) (k * 2.0f))].first;
                for (int m = 0; m <= M * 2; ++m)
                {
                    const float q = view.firstQ() + (view.lastQ() - view.firstQ()) * (float) m / (float) (M * 2);
                    grid[(size_t) (row * (M * 2 + 1) + m)] = view.point (q, k, shape.height (q));
                }
            }
            auto at = [&] (int row, int m) { return grid[(size_t) (row * (M * 2 + 1) + m)]; };

            // the floor as one mass: its shade on the sky behind it, then black under the squares
            juce::Path mass;
            mass.startNewSubPath (at (N, 0));
            for (int m = 1; m <= M * 2; ++m) mass.lineTo (at (N, m));
            mass.lineTo (1600.0f, view.front + 54.0f);
            mass.lineTo (-400.0f, view.front + 54.0f);
            mass.closeSubPath();
            {
                float top = 1000.0f, low = 0.0f;
                for (int m = 0; m <= M * 2; ++m) { top = juce::jmin (top, at (N, m).y); low = juce::jmax (low, at (N, m).y); }
                const Rect area (0, juce::jmax (0, (int) (top * 2.0f) - 96), kW, 0);
                const Rect region = area.withBottom (juce::jmin (kDynamicRows, (int) (low * 2.0f) + 4));      // lower down the floor covers it
                if (! region.isEmpty())
                {
                    Soft soft;
                    soft.make (mass, -16.0f, region, x2());
                    soft.darken (shade, region, 0.68f);
                }
                scanPath (mass, x2(), { 0, 0, kW, kDynamicRows }, [&] (int y, int x, int n, int a)
                {
                    uint32_t* d = art.row (y) + x;
                    uint8_t* v = shade.row (y) + x;
                    if (a >= 255) { std::fill_n (d, n, kBlack); std::memset (v, 255, (size_t) n); }
                    else for (int i = 0; i < n; ++i) { d[i] = scale (d[i], 255u - (uint32_t) a) + scale (kBlack, (uint32_t) a); v[i] = (uint8_t) div255 ((uint32_t) v[i] * (255u - (uint32_t) a) + 255u * (uint32_t) a); }
                });
            }

            // the squares, farthest first
            const uint32_t C = opaque (pal.c);
            for (int row = N - 1; row >= 0; --row)
                for (int c = 0; c < M; ++c)
                {
                    const juce::Point<float> p[6] = { at (row, 2 * c), at (row, 2 * c + 1), at (row, 2 * c + 2), at (row + 1, 2 * c + 2), at (row + 1, 2 * c + 1), at (row + 1, 2 * c) };
                    if (juce::jmax (p[0].x, p[2].x, p[3].x) < -5.0f || juce::jmin (p[0].x, p[5].x) > 985.0f) continue;
                    const bool dark = ((c + row - scroll) % 2 + 2) % 2 != 0;
                    const float slope = (p[2].y - p[0].y) / (p[2].x - p[0].x + 1.0e-6f), kk = (float) row / (float) N;
                    const float v = juce::jlimit (40.0f, 255.0f, 255.0f * (1.04f - 0.62f * kk * kk - 0.12f * kk - (slope < 0 ? 0.0f : juce::jmin (0.45f, slope * 0.32f))));
                    juce::Point<float> q[6];
                    for (int i = 0; i < 6; ++i) q[i] = { p[i].x * 2.0f, p[i].y * 2.0f };
                    fillHard (art, shade, q, 6, dark ? kBlack : C, (uint8_t) v, clip);
                }

            // the front line: the page's sound as it is now
            const auto& now = history.front().first;
            std::vector<float> qs;
            const int samples = now.kind == FloorShape::sampled ? M * 24 : 160;
            qs.reserve ((size_t) samples + 2);
            for (int i = 0; i <= samples; ++i) qs.push_back (view.firstQ() + (view.lastQ() - view.firstQ()) * (float) i / (float) samples);
            if (now.kind == FloorShape::filter && now.centre > view.firstQ() && now.centre < view.lastQ())
                qs.insert (std::upper_bound (qs.begin(), qs.end(), now.centre), now.centre);
            juce::Path front;
            for (size_t i = 0; i < qs.size(); ++i)
            {
                const float q = qs[i];
                const juce::Point<float> p = view.filterPage ? juce::Point<float> (330.0f + (q - 0.36f) * 980.0f * 1.55f, view.front - now.height (q))
                                                             : view.point (q, 0.0f, now.height (q));
                if (i == 0) front.startNewSubPath (p); else front.lineTo (p);
            }
            juce::Path below (front);
            below.lineTo (1600.0f, view.front + 104.0f);
            below.lineTo (-600.0f, view.front + 104.0f);
            below.closeSubPath();
            auto paint = [&] (const juce::Path& p, uint32_t colour)
            {
                scanPath (p, x2(), clip, [&] (int y, int x, int n, int a)
                {
                    uint32_t* d = art.row (y) + x;
                    uint8_t* v = shade.row (y) + x;
                    if (a >= 255) { std::fill_n (d, n, colour); std::memset (v, 255, (size_t) n); }
                    else for (int i = 0; i < n; ++i) { d[i] = scale (d[i], 255u - (uint32_t) a) + scale (colour, (uint32_t) a); v[i] = (uint8_t) div255 ((uint32_t) v[i] * (255u - (uint32_t) a) + 255u * (uint32_t) a); }
                });
            };
            paint (below, kBlack);
            const float width = (10.0f + std::floor (3.0f * history.front().second / 0.80f)) * 0.5f;
            juce::Path thick;
            juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (thick, front, {}, 4.0f);
            paint (thick, opaque (pal.s));
        }

        // ------------------------------------------------------------ the page's list: only what changed is painted again
        void updateLayers (const List& list)
        {
            std::vector<Rect> dirty;
            if (everything) dirty.push_back ({ 0, 0, kW, kH });
            else
            {
                std::multiset<uint64_t> old, now;
                for (const auto& p : drawn) old.insert (p.hash);
                for (const auto& p : list.prims) now.insert (p.hash);
                for (const auto& p : list.prims) { auto it = old.find (p.hash); if (it != old.end()) old.erase (it); else dirty.push_back (p.bounds); }
                for (const auto& p : drawn) { auto it = now.find (p.hash); if (it != now.end()) now.erase (it); else dirty.push_back (p.bounds); }
            }
            drawn = list.prims;
            page = nullptr;

            // join rectangles that overlap, so nothing is painted twice (translucent things would darken)
            for (size_t i = 0; i < dirty.size(); ++i)
                for (size_t j = i + 1; j < dirty.size();)
                {
                    if (dirty[i].intersects (dirty[j])) { dirty[i] = dirty[i].getUnion (dirty[j]); dirty.erase (dirty.begin() + (long) j); j = i + 1; }
                    else ++j;
                }

            for (const auto& r : dirty)
            {
                if (r.isEmpty()) continue;
                frontArt.fill (r, 0); frontShade.fill (r, 0); frontAlpha.fill (r, 0); textLayer.fill (r, 0);
                for (const auto& p : drawn)
                    if (p.bounds.intersects (r))
                        draw (p, p.bounds.getIntersection (r));
                markTiles (r);
            }
        }

        void draw (const Prim& p, Rect clip)
        {
            switch (p.type)
            {
                case Prim::mass:
                case Prim::shadowOnly:
                {
                    if (p.shadow > 0.0f)
                    {
                        Soft soft;
                        soft.make (p.path, p.type == Prim::mass ? -16.0f : p.y * 2.0f, clip, x2());
                        soft.apply (clip, p.type == Prim::mass ? 0.62f * p.shadow : p.shadow, [&] (int y, int x, int a)
                        {
                            const auto keep = 255u - (uint32_t) a;
                            auto& v = frontShade.row (y)[x];
                            auto& al = frontAlpha.row (y)[x];
                            v = (uint8_t) div255 ((uint32_t) v * keep);
                            al = (uint8_t) ((uint32_t) a + div255 ((uint32_t) al * keep));
                        });
                    }
                    if (p.type == Prim::shadowOnly) break;
                    scanPath (p.path, x2(), clip, [&] (int y, int x, int n, int a)
                    {
                        uint32_t* d = frontArt.row (y) + x;
                        uint8_t* v = frontShade.row (y) + x;
                        uint8_t* al = frontAlpha.row (y) + x;
                        if (a >= 255) { std::fill_n (d, n, p.colour); std::memset (v, p.level, (size_t) n); std::memset (al, 255, (size_t) n); return; }
                        const auto cov = (uint32_t) a, keep = 255u - cov;
                        const uint32_t c = scale (p.colour, cov);
                        const uint32_t lv = div255 ((uint32_t) p.level * cov);
                        for (int i = 0; i < n; ++i)
                        {
                            d[i] = c + scale (d[i], keep);
                            v[i] = (uint8_t) (lv + div255 ((uint32_t) v[i] * keep));
                            al[i] = (uint8_t) (cov + div255 ((uint32_t) al[i] * keep));
                        }
                    });
                    break;
                }
                case Prim::object:
                {
                    auto& img = solids[p.hash];
                    if (img == nullptr)
                    {
                        if (solids.size() > 160) { const auto h = p.hash; solids.clear(); return draw (p, clip); juce::ignoreUnused (h); }
                        img = Solids::render (p.solid, p.n, p.value, p.fg, p.dark);
                    }
                    const Rect box ((int) (p.x * 2.0f - (float) p.n * 0.5f), (int) (p.y * 2.0f - (float) p.n * 0.5f), p.n, p.n);
                    const auto r = box.getIntersection (clip);
                    for (int y = r.getY(); y < r.getBottom(); ++y)
                        for (int x = r.getX(); x < r.getRight(); ++x)
                        {
                            const size_t i = (size_t) ((y - box.getY()) * p.n + (x - box.getX()));
                            const uint32_t a = img->alpha[i];
                            if (a == 0) continue;
                            const auto keep = 255u - a;
                            frontArt.row (y)[x] = img->premult[i] + scale (frontArt.row (y)[x], keep);
                            frontShade.row (y)[x] = (uint8_t) (div255 ((uint32_t) img->light[i] * a) + div255 ((uint32_t) frontShade.row (y)[x] * keep));
                            frontAlpha.row (y)[x] = (uint8_t) (a + div255 ((uint32_t) frontAlpha.row (y)[x] * keep));
                        }
                    break;
                }
                case Prim::fill: fillText (p.path, x2(), p.colour, clip); break;
                case Prim::cut:
                {
                    const float k = p.h / 100.0f;
                    const auto t = juce::AffineTransform::scale (k * 2.0f).translated (p.x * 2.0f, (p.y - p.h) * 2.0f);
                    juce::Path pen;
                    juce::PathStrokeType ((p.h < 9.0f ? 16.5f : 19.0f) * k * 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt)
                        .createStrokedPath (pen, Letters::get().textSkeleton (p.text), t, 1.0f);
                    fillText (pen, {}, p.colour, clip);
                    break;
                }
                case Prim::word:
                {
                    const float k = p.h / 100.0f * 2.0f;
                    const auto t = juce::AffineTransform::scale (k).translated (p.x * 2.0f, p.y * 2.0f);
                    std::vector<uint8_t> cov, holes;
                    const auto area = p.bounds.getIntersection (clip);
                    if (area.isEmpty()) break;
                    Letters::get().renderDisplay (p.text, p.gap, t, area, cov, holes);
                    for (int y = 0; y < area.getHeight(); ++y)
                    {
                        const uint8_t* c = cov.data() + (size_t) y * (size_t) area.getWidth();
                        uint32_t* d = textLayer.row (area.getY() + y) + area.getX();
                        for (int x = 0; x < area.getWidth(); ++x)
                            if (c[x] != 0) d[x] = over (d[x], scale (p.colour, c[x]));
                    }
                    break;
                }
            }
        }

        void fillText (const juce::Path& path, const juce::AffineTransform& t, uint32_t colour, Rect clip)
        {
            scanPath (path, t, clip, [&] (int y, int x, int n, int a)
            {
                uint32_t* d = textLayer.row (y) + x;
                if (a >= 255 && (colour >> 24) == 255u) { std::fill_n (d, n, colour); return; }
                const uint32_t c = a >= 255 ? colour : scale (colour, (uint32_t) a);
                for (int i = 0; i < n; ++i) d[i] = over (d[i], c);
            });
        }

        // ------------------------------------------------------------ the envelope positions, over everything
        void updateMarks (const Snapshot& s)
        {
            std::vector<Rect> now;
            if (s.envLines)
            {
                const float fe = juce::jlimit (0.0f, 1.0f, s.filterEnv), S = s.fSustain;
                if (fe > 0.045f && fe > S + 0.02f)
                {
                    const float rel = juce::jlimit (0.0f, 1.0f, (fe - S) / juce::jmax (0.01f, 1.0f - S));
                    const float u = rel < 0.985f ? juce::jmin (1.0f, 1.0f - std::pow (rel, 1.0f / 2.6f)) : 0.0f;
                    const float px = s.fx0 + (s.fPeak + u * s.fDecay) * s.fw;
                    const float level = S + (1.0f - S) * std::pow (1.0f - u, 2.6f), top = s.fy0 - level * s.fh;
                    now.push_back (Rect ((int) (px * 2.0f) - 4, (int) (top * 2.0f), 9, juce::jmax (1, (int) (s.fy0 * 2.0f) - (int) (top * 2.0f))));
                }
                const float ae = juce::jmin (1.0f, s.ampEnv);
                if (ae > 0.02f)
                {
                    const float x = s.fx0 + (s.aPeak + (s.aHold - s.aPeak) * juce::jmin (1.0f, (float) age / 6.0f)) * s.fw;
                    const float top = s.ay0 - s.ah * ae;
                    now.push_back (Rect ((int) (x * 2.0f) - 4, (int) (top * 2.0f), 9, juce::jmax (1, (int) (s.ay0 * 2.0f) - (int) (top * 2.0f))));
                }
            }
            if (now != marks)
            {
                for (auto& r : marks) markTiles (r);
                for (auto& r : now) markTiles (r);
                marks = now;
            }
        }

        void markTiles (Rect r)
        {
            r = r.getIntersection ({ 0, 0, kW, kH });
            if (r.isEmpty()) return;
            for (int ty = r.getY() / kTile; ty <= (r.getBottom() - 1) / kTile; ++ty)
                for (int tx = r.getX() / kTile; tx <= (r.getRight() - 1) / kTile; ++tx)
                    changed[(size_t) (ty * kTilesX + tx)] = 1;
        }

        // ------------------------------------------------------------ putting a tile together
        void compose (int t, int tiles)
        {
            const auto r = tileRect (t).getUnion (tileRect (t + tiles - 1));
            const uint32_t markColour = opaque (character->pal.s);
            uint8_t light[kTile];
            for (int y = r.getY(); y < r.getBottom(); ++y)
            {
                for (int x0 = r.getX(); x0 < r.getRight(); x0 += kTile)
                {
                    const int n = juce::jmin (kTile, r.getRight() - x0);
                    uint32_t* d = out.row (y) + x0;
                    const uint8_t* bs = baseShade[current].row (y) + x0;      // (below the dynamic rows: plain black)
                    const uint8_t* fv = frontShade.row (y) + x0;
                    const uint8_t* fl = frontAlpha.row (y) + x0;
                    const uint32_t* tx = textLayer.row (y) + x0;
                    std::memcpy (d, baseArt[current].row (y) + x0, (size_t) n * 4);

                    // most rows of most tiles have nothing of the page over them and are fully lit
                    uint32_t anyFront = 0, anyText = 0;
                    for (int x = 0; x < n; ++x) { anyFront |= fl[x]; anyText |= tx[x]; }
                    const uint8_t* s = bs;
                    if (anyFront != 0)
                    {
                        overRow (d, frontArt.row (y) + x0, n);
                        for (int x = 0; x < n; ++x) light[x] = (uint8_t) (fv[x] + (uint8_t) div255 ((uint32_t) bs[x] * (255u - fl[x])));
                        s = light;
                    }
                    uint8_t darkest = 255;
                    for (int x = 0; x < n; ++x) darkest = juce::jmin (darkest, s[x]);
                    if ((int) darkest < firstClean) inkRow (d, s, line.row (y) + x0, n);
                    if (anyText != 0) overRow (d, tx, n);
                }
                for (const auto& m : marks)
                    if (y >= m.getY() && y < m.getBottom())
                        for (int x = juce::jmax (r.getX(), m.getX()); x < juce::jmin (r.getRight(), m.getRight()); ++x)
                            out.row (y)[x] = markColour;

                addGrain (out.row (y) + r.getX(), grain.data() + (size_t) y * kW + r.getX(), r.getWidth());
            }
        }

        // the grain: c + noise * (c * 10 + 486 - peak * 488 / 256) / 8192 on every channel, in sixteen-bit steps so that
        // four pixels go at once (the scalar loop does the same sum)
        static void addGrain (uint32_t* pixels, const int8_t* g, int n)
        {
            int x = 0;
           #if defined (__SSE2__) || defined (_M_X64)
            const auto zero = _mm_setzero_si128();
            const auto low = _mm_set1_epi32 (255);
            for (; x + 4 <= n; x += 4)
            {
                const auto p = _mm_loadu_si128 (reinterpret_cast<const __m128i*> (pixels + x));
                auto peak = _mm_max_epu8 (p, _mm_max_epu8 (_mm_srli_epi32 (p, 8), _mm_srli_epi32 (p, 16)));
                peak = _mm_and_si128 (peak, low);                                  // one value per pixel, in 32 bits
                peak = _mm_packs_epi32 (peak, peak);                               // p0 p1 p2 p3 p0 p1 p2 p3 (16 bit)
                auto base = _mm_sub_epi16 (_mm_set1_epi16 (486), _mm_srli_epi16 (_mm_mullo_epi16 (peak, _mm_set1_epi16 (122)), 6));
                base = _mm_unpacklo_epi16 (base, base);                            // p0 p0 p1 p1 p2 p2 p3 p3
                int packed;
                std::memcpy (&packed, g + x, 4);
                auto noise = _mm_cvtsi32_si128 (packed);
                noise = _mm_srai_epi16 (_mm_unpacklo_epi8 (noise, noise), 8);     // signed, 16 bit
                noise = _mm_unpacklo_epi16 (noise, noise);                         // n0 n0 n1 n1 n2 n2 n3 n3
                auto half = [&] (__m128i c, __m128i b, __m128i nz)
                {
                    const auto m = _mm_srai_epi16 (_mm_add_epi16 (_mm_mullo_epi16 (c, _mm_set1_epi16 (10)), b), 4);
                    return _mm_add_epi16 (c, _mm_srai_epi16 (_mm_add_epi16 (_mm_mullo_epi16 (nz, m), _mm_set1_epi16 (256)), 9));
                };
                const auto lo = half (_mm_unpacklo_epi8 (p, zero), _mm_unpacklo_epi32 (base, base), _mm_unpacklo_epi32 (noise, noise));
                const auto hi = half (_mm_unpackhi_epi8 (p, zero), _mm_unpackhi_epi32 (base, base), _mm_unpackhi_epi32 (noise, noise));
                _mm_storeu_si128 (reinterpret_cast<__m128i*> (pixels + x), _mm_or_si128 (_mm_packus_epi16 (lo, hi), _mm_set1_epi32 ((int) 0xff000000u)));
            }
           #elif defined (__ARM_NEON) || defined (_M_ARM64)
            for (; x + 2 <= n; x += 2)
            {
                const auto p = vld1_u8 (reinterpret_cast<const uint8_t*> (pixels + x));
                const auto c = vreinterpretq_s16_u16 (vmovl_u8 (p));
                int16_t b[8], nz[8];
                for (int i = 0; i < 2; ++i)
                {
                    const uint32_t px = pixels[x + i];
                    const int peak = juce::jmax ((int) (px & 255u), (int) ((px >> 8) & 255u), (int) ((px >> 16) & 255u));
                    for (int k = 0; k < 4; ++k) { b[i * 4 + k] = (int16_t) (486 - ((peak * 122) >> 6)); nz[i * 4 + k] = g[x + i]; }
                }
                const auto m = vshrq_n_s16 (vaddq_s16 (vmulq_n_s16 (c, 10), vld1q_s16 (b)), 4);
                const auto v = vaddq_s16 (c, vshrq_n_s16 (vaddq_s16 (vmulq_s16 (vld1q_s16 (nz), m), vdupq_n_s16 (256)), 9));
                vst1_u8 (reinterpret_cast<uint8_t*> (pixels + x), vqmovun_s16 (v));
                pixels[x] |= 0xff000000u;
                pixels[x + 1] |= 0xff000000u;
            }
           #endif
            for (; x < n; ++x)
            {
                const uint32_t px = pixels[x];
                const int r = (int) ((px >> 16) & 255u), gr = (int) ((px >> 8) & 255u), bl = (int) (px & 255u);
                const int base = 486 - ((juce::jmax (r, gr, bl) * 122) >> 6), nz = g[x];
                auto one = [&] (int c) { return (uint32_t) juce::jlimit (0, 255, c + ((nz * ((c * 10 + base) >> 4) + 256) >> 9)); };
                pixels[x] = 0xff000000u | (one (r) << 16) | (one (gr) << 8) | one (bl);
            }
        }

        // the print grain: two blurs of noise, fixed to the window, in steps of 1/32 of its own strength
        void makeGrain()
        {
            static const auto shared = []
            {
                auto noise = [] (float sigma, uint32_t seed)
                {
                    const int radius = (int) std::ceil (sigma * 3.0f);
                    std::vector<float> k;
                    for (int i = -radius; i <= radius; ++i) k.push_back (std::exp (-(float) (i * i) / (2.0f * sigma * sigma)));
                    std::vector<float> a ((size_t) kW * kH), b ((size_t) kW * kH);
                    uint32_t s = seed;
                    auto uni = [&s] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); };
                    for (auto& v : a) v = uni() + uni() + uni() + uni() - 2.0f;
                    for (int y = 0; y < kH; ++y)
                        for (int x = 0; x < kW; ++x)
                        {
                            float sum = 0;
                            for (int i = -radius; i <= radius; ++i) sum += k[(size_t) (i + radius)] * a[(size_t) y * kW + (size_t) ((x + i + kW) % kW)];
                            b[(size_t) y * kW + (size_t) x] = sum;
                        }
                    for (int y = 0; y < kH; ++y)
                        for (int x = 0; x < kW; ++x)
                        {
                            float sum = 0;
                            for (int i = -radius; i <= radius; ++i) sum += k[(size_t) (i + radius)] * b[(size_t) ((y + i + kH) % kH) * kW + (size_t) x];
                            a[(size_t) y * kW + (size_t) x] = sum;
                        }
                    double sq = 0;
                    for (float v : a) sq += (double) v * v;
                    const float norm = (float) (1.0 / std::sqrt (sq / (double) a.size()));
                    for (auto& v : a) v *= norm;
                    return a;
                };
                const auto fine = noise (0.75f, 0x1234567u), coarse = noise (2.2f, 0x7654321u);
                std::vector<int8_t> g ((size_t) kW * kH);
                for (size_t i = 0; i < g.size(); ++i)
                    g[i] = (int8_t) juce::jlimit (-127, 127, juce::roundToInt ((fine[i] * 0.95f + coarse[i] * 0.16f) * 32.0f));
                return g;
            }();
            grain = shared;
        }
    };
}
