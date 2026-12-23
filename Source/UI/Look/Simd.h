#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
 #define ACID_SSE 1
#elif defined (__ARM_NEON) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define ACID_NEON 1
#endif

// The three row loops that most of a frame goes through, each written twice: with the processor's four-at-a-time
// instructions, and plainly. Both must give the same bytes. That is checked once per process before the fast ones are
// trusted (and thoroughly by tests/test_simd_rows.cpp); if they ever differ, the plain loops are used instead.
// Nothing here needs JUCE, so the test builds by itself.
namespace Look
{
    inline constexpr uint32_t kBlack = 0xff060607;

    inline uint32_t div255 (uint32_t v) { v += 128; return (v + (v >> 8)) >> 8; }

    inline uint32_t scale (uint32_t c, uint32_t a)        // every channel times a/255
    {
        uint32_t rb = (c & 0x00ff00ffu) * a + 0x00800080u;
        rb = ((rb + ((rb >> 8) & 0x00ff00ffu)) >> 8) & 0x00ff00ffu;
        uint32_t ag = ((c >> 8) & 0x00ff00ffu) * a + 0x00800080u;
        ag = (ag + ((ag >> 8) & 0x00ff00ffu)) & 0xff00ff00u;
        return rb | ag;
    }

    namespace rows
    {
        // ---- src (premultiplied) over dst
        inline void overPlain (uint32_t* d, const uint32_t* src, int n, int from = 0)
        {
            for (int x = from; x < n; ++x) d[x] = src[x] + scale (d[x], 255u - (src[x] >> 24));
        }

        inline void overFast (uint32_t* d, const uint32_t* src, int n)
        {
            int x = 0;
           #if ACID_SSE
        const auto zero = _mm_setzero_si128(), full = _mm_set1_epi16 (255), half = _mm_set1_epi16 (128);
            for (; x + 4 <= n; x += 4)
            {
                const auto s = _mm_loadu_si128 (reinterpret_cast<const __m128i*> (src + x));
                const auto t = _mm_loadu_si128 (reinterpret_cast<const __m128i*> (d + x));
                auto part = [&] (__m128i c, __m128i sc)
                {
                    const auto a = _mm_shufflehi_epi16 (_mm_shufflelo_epi16 (sc, 0xff), 0xff);
                    const auto v = _mm_add_epi16 (_mm_mullo_epi16 (c, _mm_sub_epi16 (full, a)), half);
                    return _mm_srli_epi16 (_mm_add_epi16 (v, _mm_srli_epi16 (v, 8)), 8);
                };
                const auto kept = _mm_packus_epi16 (part (_mm_unpacklo_epi8 (t, zero), _mm_unpacklo_epi8 (s, zero)),
                                                    part (_mm_unpackhi_epi8 (t, zero), _mm_unpackhi_epi8 (s, zero)));
                _mm_storeu_si128 (reinterpret_cast<__m128i*> (d + x), _mm_add_epi8 (s, kept));
            }
           #elif ACID_NEON
        static const uint8_t pick[8] = { 3, 3, 3, 3, 7, 7, 7, 7 };
            for (; x + 2 <= n; x += 2)
            {
                const auto s = vld1_u8 (reinterpret_cast<const uint8_t*> (src + x));
                const auto t = vld1_u8 (reinterpret_cast<const uint8_t*> (d + x));
                const auto v = vmull_u8 (t, vmvn_u8 (vtbl1_u8 (s, vld1_u8 (pick))));
                const auto q = vraddhn_u16 (v, vrshrq_n_u16 (v, 8));
                vst1_u8 (reinterpret_cast<uint8_t*> (d + x), vadd_u8 (s, q));
            }
           #endif
            overPlain (d, src, n, x);
        }

        // ---- the line screen: how much ink a pixel of light `s` takes where the screen is `l`, and the ink laid on
        inline void inkPlain (uint32_t* d, const uint8_t* s, const uint8_t* l, int n, int from = 0)
        {
            for (int x = from; x < n; ++x)
            {
                const int ink = std::clamp ((((255 - (int) s[x]) * 287) >> 8) - 13, 0, 255);
                if (ink == 0) continue;
                auto k = (uint32_t) std::clamp ((ink - (int) l[x]) * 4 + 128, 0, 255);
                k = ink > 237 ? 255u : div255 (k * (uint32_t) std::min (255, ink * 14));
                d[x] = scale (d[x], 255u - k) + scale (kBlack, k);
            }
        }

        inline void inkFast (uint32_t* d, const uint8_t* s, const uint8_t* l, int n)
        {
            int x = 0;
           #if ACID_SSE        // (on ARM the plain loop does this one)
        const auto zero = _mm_setzero_si128(), full = _mm_set1_epi16 (255), half = _mm_set1_epi16 (128);
            auto by255 = [&] (__m128i v) { v = _mm_add_epi16 (v, half); return _mm_srli_epi16 (_mm_add_epi16 (v, _mm_srli_epi16 (v, 8)), 8); };
            const auto black = _mm_unpacklo_epi8 (_mm_set1_epi32 ((int) kBlack), zero);
            for (; x + 4 <= n; x += 4)
            {
                int sv, lv;
                std::memcpy (&sv, s + x, 4);
                std::memcpy (&lv, l + x, 4);
                const auto light = _mm_unpacklo_epi8 (_mm_cvtsi32_si128 (sv), zero);
                const auto screen = _mm_unpacklo_epi8 (_mm_cvtsi32_si128 (lv), zero);
                const auto ink = _mm_min_epi16 (full, _mm_subs_epu16 (_mm_mulhi_epu16 (_mm_slli_epi16 (_mm_sub_epi16 (full, light), 8), _mm_set1_epi16 (287)), _mm_set1_epi16 (13)));
                auto k = _mm_add_epi16 (_mm_slli_epi16 (_mm_sub_epi16 (ink, screen), 2), half);
                k = _mm_max_epi16 (zero, _mm_min_epi16 (full, k));
                k = by255 (_mm_mullo_epi16 (k, _mm_min_epi16 (full, _mm_mullo_epi16 (ink, _mm_set1_epi16 (14)))));
                k = _mm_or_si128 (k, _mm_and_si128 (full, _mm_cmpgt_epi16 (ink, _mm_set1_epi16 (237))));
                const auto kk = _mm_unpacklo_epi16 (k, k);                                        // k0 x4 ... as four lanes each
                const auto klo = _mm_unpacklo_epi32 (kk, kk), khi = _mm_unpackhi_epi32 (kk, kk);
                const auto t = _mm_loadu_si128 (reinterpret_cast<const __m128i*> (d + x));
                auto part = [&] (__m128i c, __m128i q) { return _mm_add_epi16 (by255 (_mm_mullo_epi16 (c, _mm_sub_epi16 (full, q))), by255 (_mm_mullo_epi16 (black, q))); };
                _mm_storeu_si128 (reinterpret_cast<__m128i*> (d + x), _mm_packus_epi16 (part (_mm_unpacklo_epi8 (t, zero), klo), part (_mm_unpackhi_epi8 (t, zero), khi)));
            }
           #endif
            inkPlain (d, s, l, n, x);
        }

        // ---- the print grain: c + noise * (c * 10 + 486 - peak * 488 / 256) / 8192 on every channel, in sixteen-bit steps
        inline void grainPlain (uint32_t* pixels, const int8_t* g, int n, int from = 0)
        {
            for (int x = from; x < n; ++x)
            {
                const uint32_t px = pixels[x];
                const int r = (int) ((px >> 16) & 255u), gr = (int) ((px >> 8) & 255u), bl = (int) (px & 255u);
                const int base = 486 - ((std::max ({ r, gr, bl }) * 122) >> 6), nz = g[x];
                auto one = [&] (int c) { return (uint32_t) std::clamp (c + ((nz * ((c * 10 + base) >> 4) + 256) >> 9), 0, 255); };
                pixels[x] = 0xff000000u | (one (r) << 16) | (one (gr) << 8) | one (bl);
            }
        }

        inline void grainFast (uint32_t* pixels, const int8_t* g, int n)
        {
            int x = 0;
           #if ACID_SSE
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
           #elif ACID_NEON
        for (; x + 2 <= n; x += 2)
        {
            const auto p = vld1_u8 (reinterpret_cast<const uint8_t*> (pixels + x));
            const auto c = vreinterpretq_s16_u16 (vmovl_u8 (p));
            int16_t b[8], nz[8];
            for (int i = 0; i < 2; ++i)
            {
                const uint32_t px = pixels[x + i];
                const int peak = std::max ({ (int) (px & 255u), (int) ((px >> 8) & 255u), (int) ((px >> 16) & 255u) });
                for (int k = 0; k < 4; ++k) { b[i * 4 + k] = (int16_t) (486 - ((peak * 122) >> 6)); nz[i * 4 + k] = g[x + i]; }
            }
            const auto m = vshrq_n_s16 (vaddq_s16 (vmulq_n_s16 (c, 10), vld1q_s16 (b)), 4);
            const auto v = vaddq_s16 (c, vshrq_n_s16 (vaddq_s16 (vmulq_s16 (vld1q_s16 (nz), m), vdupq_n_s16 (256)), 9));
            vst1_u8 (reinterpret_cast<uint8_t*> (pixels + x), vqmovun_s16 (v));
            pixels[x] |= 0xff000000u;
            pixels[x + 1] |= 0xff000000u;
        }
           #endif
            grainPlain (pixels, g, n, x);
        }

        // ---- the check: the same pseudo-random rows through both, lengths of every remainder, compared byte for byte
        inline bool agree (uint32_t seed, int count)
        {
            uint32_t r = seed | 1u;
            auto next = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; };
            constexpr int kMax = 48;
            uint32_t a[kMax], b[kMax], src[kMax];
            uint8_t light[kMax], screen[kMax];
            int8_t noise[kMax];
            bool same = true;
            for (int round = 0; round < count; ++round)
            {
                const int n = 1 + round % (kMax - 1);
                for (int i = 0; i < n; ++i)
                {
                    a[i] = b[i] = next() | 0xff000000u;
                    const uint32_t pick = next() % 4u, alpha = pick == 0 ? 0u : pick == 1 ? 255u : next() & 255u;
                    src[i] = (alpha << 24) | (scale (next(), alpha) & 0x00ffffffu);        // premultiplied
                    light[i] = (uint8_t) (next() % 5u == 0 ? 255 : next() % 5u == 0 ? 0 : next());
                    screen[i] = (uint8_t) (next() % 5u == 0 ? 255 : next() % 5u == 0 ? 0 : next());
                    noise[i] = (int8_t) ((int) (next() % 255u) - 127);
                }
                auto compare = [&] { same = same && std::memcmp (a, b, (size_t) n * 4) == 0; std::memcpy (b, a, (size_t) n * 4); };
                overFast (a, src, n);             overPlain (b, src, n);             compare();
                inkFast (a, light, screen, n);    inkPlain (b, light, screen, n);    compare();
                grainFast (a, noise, n);          grainPlain (b, noise, n);          compare();
            }
            return same;
        }

        // asked once per process, well under a millisecond
        inline bool fastIsSound()
        {
            static const bool sound = agree (0x2463534bu, 96);
            return sound;
        }
    }

    inline void overRow (uint32_t* d, const uint32_t* src, int n)
    {
        if (rows::fastIsSound()) rows::overFast (d, src, n); else rows::overPlain (d, src, n);
    }

    inline void inkRow (uint32_t* d, const uint8_t* s, const uint8_t* l, int n)
    {
        if (rows::fastIsSound()) rows::inkFast (d, s, l, n); else rows::inkPlain (d, s, l, n);
    }

    inline void grainRow (uint32_t* pixels, const int8_t* g, int n)
    {
        if (rows::fastIsSound()) rows::grainFast (pixels, g, n); else rows::grainPlain (pixels, g, n);
    }
}
