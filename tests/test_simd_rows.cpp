// The window's pixel row loops exist twice: with SSE2 / NEON instructions and plainly. Both must give the same bytes.
// Run on the processor being checked (an Apple-silicon Mac for the NEON side).
//   g++ -std=c++17 -O2 -I../Source/UI/Look test_simd_rows.cpp -o test_simd_rows && ./test_simd_rows
#include <chrono>
#include <cstdio>
#include <vector>
#include "Simd.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

int main()
{
    using namespace Look;
   #if ACID_SSE
    std::printf ("SSE2 rows\n");
   #elif ACID_NEON
    std::printf ("NEON rows\n");
   #else
    std::printf ("no fast rows on this processor: nothing to compare\n");
   #endif

    // the check the plugin itself makes at first use, and what it costs
    const auto t0 = std::chrono::steady_clock::now();
    const bool quick = rows::agree (0x2463534bu, 96);
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("start-up check took %.3f ms\n", ms);
    CHECK (quick, "start-up check");
    CHECK (ms < 1.0, "start-up check is well under a millisecond");

    bool all = true;
    for (uint32_t seed = 1; seed <= 400; ++seed) all = rows::agree (seed * 2654435761u, 470) && all;
    CHECK (all, "random rows, every length 1..47");

    // every light level against every screen level
    {
        bool same = true;
        std::vector<uint8_t> s (256), l (256);
        std::vector<uint32_t> a (256), b (256);
        for (int level = 0; level < 256; ++level)
            for (uint32_t colour : { 0xffffffffu, 0xff000000u, 0xfff0382bu, 0xff060607u })
            {
                for (int i = 0; i < 256; ++i) { s[(size_t) i] = (uint8_t) level; l[(size_t) i] = (uint8_t) i; a[(size_t) i] = b[(size_t) i] = colour; }
                rows::inkFast (a.data(), s.data(), l.data(), 256);
                rows::inkPlain (b.data(), s.data(), l.data(), 256);
                same = same && a == b;
            }
        CHECK (same, "ink: all light and screen levels");
    }
    // every grey and primary against every noise value
    {
        bool same = true;
        std::vector<int8_t> g (255);
        std::vector<uint32_t> a (255), b (255);
        for (int i = 0; i < 255; ++i) g[(size_t) i] = (int8_t) (i - 127);
        for (uint32_t v = 0; v < 256; ++v)
            for (uint32_t unit : { 0x010101u, 0x010000u, 0x000100u, 0x000001u, 0x010100u })
            {
                for (int i = 0; i < 255; ++i) a[(size_t) i] = b[(size_t) i] = 0xff000000u | (v * unit);
                rows::grainFast (a.data(), g.data(), 255);
                rows::grainPlain (b.data(), g.data(), 255);
                same = same && a == b;
            }
        CHECK (same, "grain: all levels and noise values");
    }
    // every alpha of the source over every level underneath
    {
        bool same = true;
        std::vector<uint32_t> a (256), b (256), src (256);
        for (uint32_t alpha = 0; alpha < 256; ++alpha)
            for (uint32_t colour : { 0xffffffu, 0x000000u, 0xf0382bu })
            {
                for (uint32_t i = 0; i < 256; ++i) { src[i] = (alpha << 24) | (scale (colour, alpha) & 0xffffffu); a[i] = b[i] = 0xff000000u | (i * 0x010101u); }
                rows::overFast (a.data(), src.data(), 256);
                rows::overPlain (b.data(), src.data(), 256);
                same = same && a == b;
            }
        CHECK (same, "over: all alphas and levels");
    }

    std::printf (failures == 0 ? "all pixel rows agree\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
