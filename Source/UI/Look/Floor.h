#pragma once
#include "Raster.h"
#include <memory>

// The checker floor: its front edge is the page's own sound, and every row behind it is the same cross-section as it was a
// little earlier, so about the last second rolls back towards the horizon.
namespace Look
{
    struct FloorShape              // one moment's cross-section
    {
        enum Kind { filter, sampled };
        Kind kind = filter;
        // filter: the peak at the cutoff (0..1 across the window), its height, the resonance and the kind of filter
        float centre = 0.36f, amp = 60.0f, reso = 0.6f;
        int response = 0;          // 0 low pass, 1 high pass, 2 band pass, 3 notch
        std::shared_ptr<const std::vector<float>> samples;       // sampled: heights in px, evenly over q = lo..hi
        float lo = 0.0f, hi = 1.0f;

        float height (float q) const            // pixels above the floor's base line
        {
            if (kind == sampled)
            {
                if (samples == nullptr || samples->empty()) return 0.0f;
                const float at = juce::jlimit (0.0f, 1.0f, (q - lo) / (hi - lo)) * (float) (samples->size() - 1);
                const auto i = (size_t) at;
                const float a = (*samples)[i], b = (*samples)[juce::jmin (samples->size() - 1, i + 1)];
                return a + (b - a) * (at - (float) i);
            }
            const float z = (q - centre) * 10.0f, peak = std::exp (-std::abs (z) * (1.1f + 0.6f * reso));
            const float fall = juce::jmin (16.0f, std::abs (z) * 9.0f);
            switch (response)
            {
                case 1:  return amp * peak - (z < 0.0f ? fall : 0.0f);
                case 2:  return amp * peak - fall;
                case 3:  return -0.3f * amp * peak;
                default: return amp * peak - (z > 0.0f ? fall : 0.0f);
            }
        }
    };

    struct FloorView               // how it is seen (logical px)
    {
        bool filterPage = true;
        float front = 436.0f, horizon = 292.0f;
        int rows = 15, columns = 40;
        float clipTop = 240.0f;
        float wide = 1.55f;          // how much wider the front row is than the back one

        // q across, n rows back: the point on screen
        juce::Point<float> point (float q, float n, float height) const
        {
            const float k = std::pow (juce::jmax (0.0f, n) / (float) rows, 0.66f);
            if (filterPage)
                return { 330.0f + (q - 0.36f) * 980.0f * (1.55f - k * 0.62f), front - k * (front - horizon) - height * (1.0f - 0.62f * k) };
            const float spread = 1.0f + (1.0f / wide - 1.0f) * k * 1.05f;
            return { 980.0f * (0.5f + (q - 0.5f) * spread), front - k * (front - horizon) - height * (1.0f - 0.62f * k) };
        }
        float firstQ() const { return filterPage ? 0.0f : -0.4f; }
        float lastQ() const  { return filterPage ? 1.0f : 1.4f; }
        float frontSpread() const { return filterPage ? 1.55f : 1.0f; }
    };

    // a hard-edged convex-or-not polygon (even-odd, pixel centres), painted into art and shade at once
    inline void fillHard (Plane<uint32_t>& art, Plane<uint8_t>& shade, const juce::Point<float>* p, int n, uint32_t colour, uint8_t level, Rect clip)
    {
        float top = p[0].y, bottom = p[0].y;
        for (int i = 1; i < n; ++i) { top = juce::jmin (top, p[i].y); bottom = juce::jmax (bottom, p[i].y); }
        const int y0 = juce::jmax (clip.getY(), (int) std::ceil (top - 0.5f)), y1 = juce::jmin (clip.getBottom(), (int) std::floor (bottom - 0.5f) + 1);
        float xs[16];
        for (int y = y0; y < y1; ++y)
        {
            const float yc = (float) y + 0.5f;
            int m = 0;
            for (int i = 0, j = n - 1; i < n; j = i++)
                if ((p[i].y <= yc) != (p[j].y <= yc) && m < 16)
                    xs[m++] = p[i].x + (yc - p[i].y) / (p[j].y - p[i].y) * (p[j].x - p[i].x);
            std::sort (xs, xs + m);
            for (int k = 0; k + 1 < m; k += 2)
            {
                const int a = juce::jmax (clip.getX(), (int) std::ceil (xs[k] - 0.5f)), b = juce::jmin (clip.getRight(), (int) std::ceil (xs[k + 1] - 0.5f));
                if (b <= a) continue;
                std::fill_n (art.row (y) + a, b - a, colour);
                std::fill_n (shade.row (y) + a, b - a, level);
            }
        }
    }
}
