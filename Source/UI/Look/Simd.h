#pragma once
#include "Raster.h"
#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
 #define ACID_SSE 1
#elif defined (__ARM_NEON) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define ACID_NEON 1
#endif

// The three row loops that most of a frame goes through, four pixels at a time (the plain loop after each does the same sum).
namespace Look
{
    // src (premultiplied) over dst
    inline void overRow (uint32_t* d, const uint32_t* src, int n)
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
        for (; x < n; ++x) d[x] = src[x] + scale (d[x], 255u - (src[x] >> 24));
    }

    // the line screen: how much ink a pixel of light `s` takes where the screen is `l`, and the ink laid on
    inline void inkRow (uint32_t* d, const uint8_t* s, const uint8_t* l, int n)
    {
        int x = 0;
       #if ACID_SSE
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
        for (; x < n; ++x)
        {
            const int ink = juce::jlimit (0, 255, (((255 - (int) s[x]) * 287) >> 8) - 13);
            if (ink == 0) continue;
            auto k = (uint32_t) juce::jlimit (0, 255, (ink - (int) l[x]) * 4 + 128);
            k = ink > 237 ? 255u : div255 (k * (uint32_t) juce::jmin (255, ink * 14));
            d[x] = scale (d[x], 255u - k) + scale (kBlack, k);
        }
    }
}
