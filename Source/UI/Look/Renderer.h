#pragma once
#include "PickerArt.h"
#include <juce_events/juce_events.h>
#include <atomic>

// The scene on a thread of its own, into three images. The message thread posts a snapshot and blits the newest image;
// nothing here ever calls back into it, takes its lock, or goes near the audio thread. The destructor waits for the thread
// to finish whatever it is doing (never kills it), so the window can be closed at any moment.
namespace Look
{
    class Renderer : private juce::Thread
    {
    public:
        // `ahead`: the picker's heads, made in the gaps between frames so that THEME answers at once
        Renderer (bool hiResolution, std::shared_ptr<PickerArt> ahead) : juce::Thread ("ACIDsquared screen"), hi (hiResolution), art (std::move (ahead))
        {
            for (auto& s : stale) s.assign (Scene::kTiles, 1);
            repaintTiles.assign (Scene::kTiles, 0);
            startThread (juce::Thread::Priority::normal);
        }

        ~Renderer() override
        {
            signalThreadShouldExit();
            notify();
            stopThread (-1);
        }

        bool isHiResolution() const { return hi; }

        // message thread
        void post (Snapshot&& s)
        {
            {
                const juce::ScopedLock sl (inLock);
                pending = std::move (s);
                hasPending = true;
                ++posted;
            }
            notify();
        }

        // message thread: swaps in the newest picture if there is one and says which parts of the window changed
        bool take (juce::RectangleList<int>& areas)
        {
            Scene::Mask tiles;
            {
                const juce::ScopedLock sl (outLock);
                if (! fresh) return false;
                std::swap (frontIndex, middleIndex);
                fresh = false;
                tiles = repaintTiles;
                std::fill (repaintTiles.begin(), repaintTiles.end(), (uint8_t) 0);
            }
            const int size = Scene::kTile / 2;
            for (int ty = 0; ty < Scene::kTilesY; ++ty)
                for (int tx = 0; tx < Scene::kTilesX;)
                {
                    if (tiles[(size_t) (ty * Scene::kTilesX + tx)] == 0) { ++tx; continue; }
                    int end = tx;
                    while (end < Scene::kTilesX && tiles[(size_t) (ty * Scene::kTilesX + end)] != 0) ++end;
                    areas.add (juce::Rectangle<int> (tx * size, ty * size, (end - tx) * size, size).getIntersection ({ 0, 0, kLogicalW, kLogicalH }));
                    tx = end;
                }
            return true;
        }

        // message thread: the picture to show (null before the first one is ready)
        const juce::Image& front() const { return images[frontIndex]; }

        // for tests: has everything that was posted been drawn?
        bool caughtUp() const { return done.load() == postedCount(); }
        float lastFrameMs() const { return frameMs.load(); }

    private:
        void run() override
        {
            Scene scene;
            juce::Image made[3];
            uint32_t* pixels[3] {};
            int strides[3] {};
            double last = juce::Time::getMillisecondCounterHiRes();
            int frames = 0;
            while (! threadShouldExit())
            {
                Snapshot s;
                int serial = 0;
                {
                    const juce::ScopedLock sl (inLock);
                    if (hasPending) { s = std::move (pending); hasPending = false; serial = posted; }
                }
                if (serial == 0)
                {
                    // nothing to draw: one head for the picker (once the window has been up for a moment), else sleep
                    if (art != nullptr && frames > 4 && art->prepareNext()) continue;
                    wait (art != nullptr && ! art->ready.load() ? 40 : -1);
                    if (art != nullptr && ! art->ready.load()) ++frames;
                    continue;
                }
                ++frames;

                const double now = juce::Time::getMillisecondCounterHiRes();
                const double seconds = juce::jlimit (0.0, 0.25, (now - last) * 0.001);
                last = now;
                const auto& changed = scene.render (s, seconds);
                if (threadShouldExit()) break;

                bool any = false;
                for (auto c : changed) any = any || c != 0;
                if (any)
                {
                    for (auto& st : stale)
                        for (size_t t = 0; t < st.size(); ++t) st[t] |= changed[t];
                    int b;
                    { const juce::ScopedLock sl (outLock); b = backIndex; }
                    if (made[b].isNull())
                    {
                        // a plain memory image, its pixel address taken once: writing to it later touches nothing shared
                        made[b] = juce::Image (juce::Image::ARGB, hi ? kW : kLogicalW, hi ? kH : kLogicalH, true, juce::SoftwareImageType());
                        juce::Image::BitmapData d (made[b], juce::Image::BitmapData::readWrite);
                        pixels[b] = reinterpret_cast<uint32_t*> (d.data);
                        strides[b] = d.lineStride / 4;
                        std::fill (stale[b].begin(), stale[b].end(), (uint8_t) 1);
                    }
                    copy (scene.image(), stale[b], pixels[b], strides[b]);
                    std::fill (stale[b].begin(), stale[b].end(), (uint8_t) 0);
                    {
                        const juce::ScopedLock sl (outLock);
                        images[b] = made[b];
                        std::swap (backIndex, middleIndex);
                        fresh = true;
                        for (size_t t = 0; t < changed.size(); ++t) repaintTiles[t] |= changed[t];
                    }
                }
                frameMs.store ((float) (juce::Time::getMillisecondCounterHiRes() - now));
                done.store (serial);
            }
        }

        void copy (const Plane<uint32_t>& from, const Scene::Mask& tiles, uint32_t* to, int stride) const
        {
            for (int t = 0; t < Scene::kTiles;)
            {
                if (tiles[(size_t) t] == 0) { ++t; continue; }
                int end = t + 1;                        // neighbours go as one stretch: long straight reads are far cheaper
                while (end % Scene::kTilesX != 0 && tiles[(size_t) end] != 0) ++end;
                const auto r = Scene::tileRect (t).getUnion (Scene::tileRect (end - 1));
                t = end;
                if (hi)
                    for (int y = r.getY(); y < r.getBottom(); ++y)
                        std::memcpy (to + (size_t) y * (size_t) stride + r.getX(), from.row (y) + r.getX(), (size_t) r.getWidth() * 4);
                else
                    for (int y = r.getY() / 2; y < r.getBottom() / 2; ++y)
                    {
                        const uint32_t* a = from.row (y * 2);
                        const uint32_t* b = from.row (y * 2 + 1);
                        uint32_t* d = to + (size_t) y * (size_t) stride;
                        auto half = [] (uint32_t p, uint32_t q) { return (p & q) + (((p ^ q) & 0xfefefefeu) >> 1); };
                        for (int x = r.getX() / 2; x < r.getRight() / 2; ++x)
                            d[x] = half (half (a[x * 2], a[x * 2 + 1]), half (b[x * 2], b[x * 2 + 1]));
                    }
            }
        }

        int postedCount() const { const juce::ScopedLock sl (inLock); return posted; }

        const bool hi;
        const std::shared_ptr<PickerArt> art;
        juce::CriticalSection inLock, outLock;
        Snapshot pending;
        bool hasPending = false;
        int posted = 0;
        std::atomic<int> done { 0 };
        std::atomic<float> frameMs { 0 };

        juce::Image images[3];
        Scene::Mask stale[3], repaintTiles;
        int frontIndex = 0, middleIndex = 1, backIndex = 2;
        bool fresh = false;
    };
}
