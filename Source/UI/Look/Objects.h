#pragma once
#include "Raster.h"
#include <map>
#include <memory>
#include <mutex>

// The one knob family: five patterned solids for the main controls and a plain ball for the rest. They are ray-marched once
// per size (the shading never changes: only the pattern turns with the value), on whichever thread first asks, and shared by
// every window of the plugin. Then the pattern for any value is worked out from the stored object coordinates.
namespace Look
{
    enum class Solid { ball, burst, torus, globe, ctorus, spiral };

    struct SolidImage                    // what the scene composites: colour, coverage, light
    {
        int n = 0;
        std::vector<uint32_t> premult;   // the two-tone print, premultiplied by coverage
        std::vector<uint8_t> light, alpha;
    };

    class Solids
    {
    public:
        static std::shared_ptr<const SolidImage> render (Solid kind, int n, float value, uint32_t fg, uint32_t dark)
        {
            const auto g = geometry (kind, n);
            auto out = std::make_shared<SolidImage>();
            out->n = n;
            out->premult.resize ((size_t) (n * n));
            out->light = g->light;
            out->alpha = g->alpha;

            const float a = -(-135.0f + 270.0f * value) * juce::MathConstants<float>::pi / 180.0f;
            const float ca = std::cos (a), sa = std::sin (a);
            const int m = n * kSuper;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                {
                    int hits = 0, on = 0;
                    for (int j = 0; j < kSuper; ++j)
                        for (int i = 0; i < kSuper; ++i)
                        {
                            const auto& s = g->samples[(size_t) ((y * kSuper + j) * m + x * kSuper + i)];
                            if (! s.hit) continue;
                            ++hits;
                            on += pattern (kind, s, a, ca, sa) ? 1 : 0;
                        }
                    const float t = hits > 0 ? (float) on / (float) hits : 0.0f;
                    out->premult[(size_t) (y * n + x)] = scale (opaque (mix (dark, fg, t)), out->alpha[(size_t) (y * n + x)]);
                }
            return out;
        }

    private:
        static constexpr int kSuper = 3;
        struct Sample { float x, y, z, az, other; bool hit; };
        struct Geometry { std::vector<Sample> samples; std::vector<uint8_t> light, alpha; };

        static bool wave (float phase) { return std::sin (phase) > 0.0f; }

        static bool pattern (Solid kind, const Sample& s, float a, float ca, float sa)
        {
            switch (kind)
            {
                case Solid::ball:   return true;
                case Solid::burst:  { const bool t = wave ((s.az + a) * 10.0f); return s.z < -0.2f ? ! t : t; }
                case Solid::torus:  return wave (s.other * 7.0f + 0.4f);
                case Solid::ctorus: return wave ((s.az + a) * 10.0f) != wave (s.other * 5.0f);
                case Solid::spiral: return wave ((s.az + a) * 5.0f + s.other * 4.2f);
                case Solid::globe:
                {
                    const float x = s.x * ca + s.y * sa, y = -s.x * sa + s.y * ca;
                    const float la = std::asin (juce::jlimit (-1.0f, 1.0f, y)), lo = std::atan2 (x, s.z);
                    auto line = [] (float v) { const float f = v + 0.5f; return std::abs (f - std::floor (f) - 0.5f); };
                    const float w = 0.13f;
                    return ! (line (la / 0.37f) < w * 1.05f || line (lo / 0.392f) < juce::jlimit (0.0f, 0.45f, w / juce::jmax (0.25f, std::cos (la))));
                }
            }
            return true;
        }

        static std::shared_ptr<const Geometry> geometry (Solid kind, int n)
        {
            static std::mutex lock;
            static std::map<std::pair<int, int>, std::shared_ptr<const Geometry>> cache;
            const std::pair<int, int> key { (int) kind, n };
            {
                const std::lock_guard<std::mutex> g (lock);
                if (auto it = cache.find (key); it != cache.end()) return it->second;
            }
            auto made = build (kind, n);
            const std::lock_guard<std::mutex> g (lock);
            return cache.emplace (key, made).first->second;
        }

        struct V { float x, y, z; };
        static V rot (V p, int axis, float c, float s)
        {
            if (axis == 0) return { p.x, p.y * c - p.z * s, p.y * s + p.z * c };
            return { p.x * c + p.z * s, p.y, -p.x * s + p.z * c };
        }

        static std::shared_ptr<const Geometry> build (Solid kind, int n)
        {
            const bool ring = kind == Solid::torus || kind == Solid::ctorus;
            float tx = 0.0f, ty = 0.0f;
            switch (kind)
            {
                case Solid::ball:   tx = -0.35f; ty = 0.25f; break;
                case Solid::burst:  tx = -0.35f; ty = 0.25f; break;
                case Solid::torus:  tx = -0.62f; ty = 0.30f; break;
                case Solid::globe:  tx = -0.45f; ty = 0.35f; break;
                case Solid::ctorus: tx = -0.55f; ty = -0.32f; break;
                case Solid::spiral: tx = -0.35f; ty = -0.25f; break;
            }
            const float cx = std::cos (tx), sx = std::sin (tx), cy = std::cos (ty), sy = std::sin (ty);
            const float tube = kind == Solid::torus ? 0.34f : 0.32f;
            auto toObject = [&] (V p) { return rot (rot (p, 1, cy, sy), 0, cx, sx); };   // (before the turn by the value)
            auto sdf = [&] (V p)
            {
                const V q = toObject (p);
                if (ring) { const float d = std::sqrt (q.x * q.x + q.y * q.y) - 0.66f; return std::sqrt (d * d + q.z * q.z) - tube; }
                return std::sqrt (q.x * q.x + q.y * q.y + q.z * q.z) - 1.0f;
            };

            const float kx = -0.50f, ky = 0.62f, kz = 0.60f, kl = std::sqrt (kx * kx + ky * ky + kz * kz);
            const V key { kx / kl, ky / kl, kz / kl };

            auto g = std::make_shared<Geometry>();
            const int m = n * kSuper;
            g->samples.assign ((size_t) (m * m), {});
            std::vector<float> lum ((size_t) (m * m), 0.0f);
            for (int j = 0; j < m; ++j)
                for (int i = 0; i < m; ++i)
                {
                    const float X = ((float) i + 0.5f) / (float) m * 2.16f - 1.08f, Y = -(((float) j + 0.5f) / (float) m * 2.16f - 1.08f);
                    if (X * X + Y * Y > 1.02f) continue;                              // nothing is wider than the unit sphere
                    float Z = 1.3f;
                    if (! ring) Z = std::sqrt (juce::jmax (0.0f, 1.0f - X * X - Y * Y));
                    else for (int k = 0; k < 46; ++k) Z -= sdf ({ X, Y, Z }) * 0.92f;
                    if (ring ? ! (sdf ({ X, Y, Z }) < 0.01f) : X * X + Y * Y > 1.0f) continue;

                    const float e = 0.004f;
                    V nv { sdf ({ X + e, Y, Z }) - sdf ({ X - e, Y, Z }), sdf ({ X, Y + e, Z }) - sdf ({ X, Y - e, Z }), sdf ({ X, Y, Z + e }) - sdf ({ X, Y, Z - e }) };
                    const float len = std::sqrt (nv.x * nv.x + nv.y * nv.y + nv.z * nv.z) + 1.0e-6f;
                    nv = { nv.x / len, nv.y / len, nv.z / len };

                    const float d = juce::jlimit (0.0f, 1.0f, nv.x * key.x + nv.y * key.y + nv.z * key.z);
                    float sh = 1.0f;
                    if (ring)
                    {
                        float t = 0.05f;
                        for (int k = 0; k < 26; ++k)
                        {
                            const float q = sdf ({ X + key.x * t, Y + key.y * t, Z + key.z * t });
                            sh = juce::jmin (sh, juce::jlimit (0.0f, 1.0f, 9.0f * q / t));
                            t += juce::jlimit (0.03f, 0.15f, q);
                        }
                    }
                    const float rim = std::pow (juce::jlimit (0.0f, 1.0f, 1.0f - nv.z), 2.5f);
                    const size_t at = (size_t) (j * m + i);
                    lum[at] = juce::jlimit (0.0f, 1.0f, 0.26f + 1.12f * d * (0.5f + 0.5f * sh) + 0.40f * rim * (nv.x > 0.0f ? 1.0f : 0.0f));

                    const V q = toObject ({ X, Y, Z });
                    auto& s = g->samples[at];
                    s.hit = true;
                    s.x = q.x; s.y = q.y; s.z = q.z;
                    s.az = std::atan2 (q.x, q.y);
                    s.other = ring ? std::atan2 (q.z, std::sqrt (q.x * q.x + q.y * q.y) - 0.66f)
                                   : std::acos (juce::jlimit (-1.0f, 1.0f, q.z));
                }

            g->light.assign ((size_t) (n * n), 0);
            g->alpha.assign ((size_t) (n * n), 0);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                {
                    int hits = 0;
                    float l = 0.0f;
                    for (int j = 0; j < kSuper; ++j)
                        for (int i = 0; i < kSuper; ++i)
                        {
                            const size_t at = (size_t) ((y * kSuper + j) * m + x * kSuper + i);
                            if (g->samples[at].hit) { ++hits; l += lum[at]; }
                        }
                    g->alpha[(size_t) (y * n + x)] = (uint8_t) ((hits * 255 + (kSuper * kSuper) / 2) / (kSuper * kSuper));
                    g->light[(size_t) (y * n + x)] = (uint8_t) juce::roundToInt (hits > 0 ? l / (float) hits * 255.0f : 0.0f);
                }
            return g;
        }
    };
}
