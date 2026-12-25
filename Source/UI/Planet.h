// The planet: a wire globe whose 32 latitude rings are the 32 vocoder bands.
// Plain C++. Strokes are written straight into an ARGB pixel buffer at the size it is shown at.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace visor
{
class Planet
{
public:
    static constexpr int NB = 32;

    /** Everything the planet has to keep clear of, in canvas units. */
    struct Scene
    {
        float width = 1200.f, top = 188.f, bottom = 470.f;      // the strip that is drawn
        float ceiling = 191.f;                                  // no peak rises above this
        float lensX = 158.f, lensY = 512.f, lensR = 131.f;      // hole around the Talk lens
        float dialInk = 460.f, faderInk = 428.f, faderX = 958.f; // where the lines have faded out
    };

    /** Builds the static geometry for one pixel size. */
    void prepare (const Scene& sc, float pixelScale)
    {
        scene = sc;
        S = pixelScale;
        W = (int) std::lround (scene.width * S);
        H = (int) std::lround ((scene.bottom - scene.top) * S);
        buildBasis();
        if (relief.empty()) buildRelief();
        buildRings();
        buildMeridians();
        buildLimb();
        buildMask();
        hz.assign ((size_t) W, 0.f);
    }

    int pixelWidth() const  { return W; }
    int pixelHeight() const { return H; }

    /** Draws one frame. pixels is premultiplied ARGB (B, G, R, A in memory), lineStride in bytes. */
    void render (uint8_t* pixels, int lineStride, const float band[NB], float yawDegrees, double time)
    {
        px = pixels;
        stride = lineStride;
        for (int y = 0; y < H; ++y)
        {
            auto* row = reinterpret_cast<uint32_t*> (px + (size_t) y * (size_t) stride);
            std::fill (row, row + W, 0xff000000u | (13u << 16) | (14u << 8) | 15u);
        }
        std::fill (hz.begin(), hz.end(), 1.0e9f);
        heights (band, yawDegrees, time);
        globe (yawDegrees);
        limb();
    }

private:
    static constexpr int NL = 1080;                 // longitude samples of the relief
    static constexpr int ringN = 720;               // ring vertices per full turn
    static constexpr int meridians = 26;
    static constexpr float PI = 3.14159265358979f, D = PI / 180.f;
    static constexpr float R = 1045.f, cx = 610.f, cy = 1300.f, pitch = -12.f, roll = 17.f;
    static constexpr float latTop = 76.f, latBot = 30.f, amp = 165.f;
    static constexpr float ringW = 1.8f, meridW = 1.3f, limbW = 2.4f;
    static constexpr float dlat = (latTop - latBot) / (float) (NB - 1);

    struct V3 { float x, y, z; };
    static float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static V3 cross (V3 a, V3 b)  { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    static float clamp01 (float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }

    Scene scene;
    float S = 1.f;
    int W = 0, H = 0, stride = 0;
    uint8_t* px = nullptr;
    V3 A {}, E1 {}, E2 {};
    std::vector<uint8_t> mask;
    std::vector<float> hz;                          // per pixel column: the highest ridge so far (pixels, y down)
    float hg[NB][NL] = {};                          // this frame's relief, in the viewer's frame
    float loudest = 0.f;

    void buildBasis()
    {
        const float p = pitch * D, r = roll * D;
        A = { std::cos (p) * std::sin (r), std::cos (p) * std::cos (r), std::sin (p) };
        const float d = A.z;                        // E1: nearest to the viewer, square to the axis
        V3 f { -d * A.x, -d * A.y, 1.f - d * A.z };
        const float n = std::sqrt (dot (f, f));
        E1 = { f.x / n, f.y / n, f.z / n };
        E2 = cross (A, E1);
    }

    V3 direction (float lat, float lon) const
    {
        const float cl = std::cos (lat), sl = std::sin (lat), a = cl * std::cos (lon), b = cl * std::sin (lon);
        return { E1.x * a + E2.x * b + A.x * sl, E1.y * a + E2.y * b + A.y * sl, E1.z * a + E2.z * b + A.z * sl };
    }

    // ------------------------------------------------------------ the fixed summits on the sphere
    std::vector<float> relief;                      // NB rows of NL

    static float hash (int n)
    {
        uint32_t x = (uint32_t) n * 2654435761u;
        x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
        return (float) (x & 0xffffff) / 16777216.f;
    }

    void buildRelief()
    {
        struct Bump { float lat, lon, slat, slon, w; };
        std::vector<Bump> bumps;
        constexpr int rows = 9, cols = 15;
        for (int i = 0; i < rows; ++i)
            for (int j = 0; j < cols; ++j)
            {
                const int k = i * cols + j;
                const float lonStep = 360.f / cols;
                bumps.push_back ({ 6.f + (float) i * 9.4f + (hash (k * 5 + 1) - .5f) * 7.f,
                                   -180.f + (float) j * lonStep + (float) (i & 1) * lonStep * .5f + (hash (k * 5 + 2) - .5f) * 14.f,
                                   5.f + 3.f * hash (k * 5 + 4), 4.5f + 4.f * hash (k * 5 + 5),
                                   .12f + .52f * std::pow (hash (k * 5 + 3), 1.8f) });
            }
        // seven massifs placed by eye (screen position of their foot), repeated every 72 degrees of longitude
        // so that the skyline keeps its composition while the globe turns
        static const float massif[7][4] = {         // x, y, width in degrees, weight
            { 310, 345, 3.9f, 1.20f }, { 850, 314, 3.9f, 1.20f }, { 600, 296, 4.2f, .88f }, { 455, 405, 3.6f, 1.05f },
            { 1030, 410, 3.6f, 1.05f }, { 120, 440, 3.4f, .95f }, { 745, 390, 3.4f, .90f } };
        for (const auto& m : massif)
        {
            const float ux = (m[0] - cx) / R, uy = (cy - m[1]) / R;
            const V3 u { ux, uy, std::sqrt (std::max (0.f, 1.f - ux * ux - uy * uy)) };
            const float lat = std::asin (std::max (-1.f, std::min (1.f, dot (u, A)))) / D;
            const float lon = std::atan2 (dot (u, E2), dot (u, E1)) / D;
            for (int k = 0; k < 5; ++k)
                bumps.push_back ({ lat, std::remainder (lon + 72.f * (float) k, 360.f), 7.f, m[2], m[3] });
        }

        relief.assign ((size_t) (NB * NL), 0.f);
        for (int ri = 0; ri < NB; ++ri)
        {
            const float lat = latTop - (float) ri * dlat;
            float* row = relief.data() + ri * NL;
            const float coslat = std::max (.2f, std::cos (lat * D));
            for (const auto& u : bumps)
            {
                const float dy = (lat - u.lat) / u.slat;
                if (std::fabs (dy) > 2.4f) continue;
                const float sl = u.slon / std::sqrt (coslat);       // summits keep a similar size on small rings
                const float span = sl * 2.6f;
                const int j0 = (int) std::floor ((u.lon - span + 180.f) * NL / 360.f), j1 = (int) std::ceil ((u.lon + span + 180.f) * NL / 360.f);
                for (int j = j0; j <= j1; ++j)
                {
                    const float dx = ((float) j * 360.f / NL - 180.f - u.lon) / sl;
                    const float d2 = dx * dx + dy * dy;
                    const float v = u.w * std::exp (-1.35f * (std::sqrt (d2 + .10f) - .316f) - .10f * d2 * d2);   // rounded cone
                    float& t = row[((j % NL) + NL) % NL];
                    t = std::cbrt (t * t * t + v * v * v);          // soft maximum, so summits stay distinct
                }
            }
        }
    }

    // ------------------------------------------------------------ static geometry
    struct Point { float ux, uy, bright, seen; };   // screen direction, depth light, visibility at the back
    static Point point (V3 u)
    {
        const float nz = clamp01 (u.z);
        return { u.x, u.y, .52f + .48f * std::sqrt (std::min (1.f, nz * 1.7f)), clamp01 ((u.z + .09f) / .07f) };
    }
    bool nearScreen (const Point& p) const
    {
        const float x = cx + p.ux * R, y = cy - p.uy * R;
        return p.seen > 0.f && x > -260.f && x < scene.width + 260.f && y < scene.bottom + 60.f;
    }

    float headroom (const Point& p) const            // how far a point may rise before it meets the ceiling
    {
        return std::max (3.f, (cy - p.uy * R - scene.ceiling) / std::max (.25f, p.uy));
    }

    struct Ring
    {
        std::vector<Point> p;
        std::vector<int> j;                          // relief sample of each vertex
        std::vector<float> t, room;                  // interpolation, headroom under the ceiling
        std::vector<float> fallRight, fallLeft;      // steepest allowed descent per relief sample
        int first = 0, last = 0;                     // relief samples on screen
    };
    Ring ring[NB];

    void buildRings()
    {
        for (int ri = 0; ri < NB; ++ri)
        {
            auto& g = ring[ri];
            g = {};
            const float lat = (latTop - (float) ri * dlat) * D;
            int lo = NL, hi = -1;
            for (int i = 0; i <= ringN; ++i)
            {
                const float lon = -PI + 2.f * PI * (float) i / ringN;
                const Point p = point (direction (lat, lon));
                if (! nearScreen (p)) continue;
                const float fl = (lon + PI) * (NL / (2.f * PI));
                const int j = (int) fl;
                g.p.push_back (p);
                g.j.push_back (j % NL);
                g.t.push_back (fl - (float) j);
                g.room.push_back (headroom (p));
                lo = std::min (lo, j);
                hi = std::max (hi, j + 1);
            }
            g.first = std::max (0, lo - 1);
            g.last = std::min (NL - 1, hi + 1);
            // a flank may stand at most 60 degrees from level on screen, so no peak drops like a cliff
            g.fallRight.assign (NL, 0.f);
            g.fallLeft.assign (NL, 0.f);
            const float ds = R * std::cos (lat) * 2.f * PI / NL;
            for (int j = g.first; j <= g.last; ++j)
            {
                const float lon = -PI + 2.f * PI * (float) j / NL;
                const V3 a = direction (lat, lon), b = direction (lat, lon + .02f);
                const float tilt = std::atan2 (a.y - b.y, b.x - a.x) / D;     // positive: surface runs down to the right
                g.fallRight[(size_t) j] = ds * std::tan (std::max (14.f, std::min (72.f, 64.f - tilt)) * D);
                g.fallLeft[(size_t) j]  = ds * std::tan (std::max (14.f, std::min (72.f, 64.f + tilt)) * D);
            }
        }
    }

    /** Where a meridian sample falls between the rings (cubic in latitude, so the lines flow over summits). */
    struct Lat
    {
        int i; float w0, w1, w2, w3;
    };
    static Lat latRow (float lat)                    // radians
    {
        const float fr = std::min ((float) NB + 1.f, std::max (-3.f, (latTop - lat / D) / dlat));
        const int i = (int) std::floor (fr);
        const float t = fr - (float) i, t2 = t * t, t3 = t2 * t;
        return { i, .5f * (-t3 + 2 * t2 - t), .5f * (3 * t3 - 5 * t2 + 2), .5f * (-3 * t3 + 4 * t2 + t), .5f * (t3 - t2) };
    }
    float heightAt (const Lat& L, int j, float t) const
    {
        auto row = [&] (int r) { return (r < 0 || r >= NB) ? 0.f : hg[r][j] + (hg[r][j + 1 < NL ? j + 1 : 0] - hg[r][j]) * t; };
        return std::max (0.f, L.w0 * row (L.i - 1) + L.w1 * row (L.i) + L.w2 * row (L.i + 1) + L.w3 * row (L.i + 2));
    }

    static constexpr int below = 16, perRing = 4;    // meridian samples under ring 31 and between two rings
    static constexpr int mSamples = below + (NB - 1) * perRing + 1;
    std::vector<Lat> mLat;
    std::vector<float> mCos, mSin;

    void buildMeridians()
    {
        mLat.clear(); mCos.clear(); mSin.clear();
        for (int k = 0; k < mSamples; ++k)
        {
            const float lat = (latBot + (float) (k - below) * dlat / perRing) * D;
            mLat.push_back (latRow (lat));
            mCos.push_back (std::cos (lat));
            mSin.push_back (std::sin (lat));
        }
    }

    // the skyline: along each screen angle, the outermost point of the relief near the limb
    static constexpr int limbN = 320, limbK = 31;
    struct Probe { Lat lat; int j; float t, cp; };
    std::vector<Probe> probes;

    void buildLimb()
    {
        probes.clear();
        for (int i = 0; i <= limbN; ++i)
        {
            const float th = limbAngle (i), c = std::cos (th), s = std::sin (th);
            for (int k = 0; k < limbK; ++k)
            {
                const float phi = (float) (k - limbK / 2) * 1.2f * D, cp = std::cos (phi);
                const V3 u { cp * c, cp * s, std::sin (phi) };
                const float sl = std::max (-1.f, std::min (1.f, dot (u, A)));
                float lon = std::atan2 (dot (u, E2), dot (u, E1));
                const float fl = (lon + PI) * (NL / (2.f * PI));
                const int j = (int) fl;
                probes.push_back ({ latRow (std::asin (sl)), j % NL, fl - (float) j, cp });
            }
        }
    }
    static float limbAngle (int i) { return PI * (.14f + .72f * (float) i / limbN); }

    void buildMask()
    {
        mask.assign ((size_t) W * (size_t) H, 0);
        auto smooth = [] (float a) { a = clamp01 (a); return a * a * (3.f - 2.f * a); };
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const float ux = ((float) x + .5f) / S, uy = scene.top + ((float) y + .5f) / S;
                const float end = scene.dialInk + (scene.faderInk - scene.dialInk) * smooth ((ux - (scene.faderX - 100.f)) / 100.f);
                float a = smooth ((end - uy) / 56.f);
                const float d = std::sqrt ((ux - scene.lensX) * (ux - scene.lensX) + (uy - scene.lensY) * (uy - scene.lensY));
                a *= clamp01 ((d - scene.lensR) * S + .5f);
                mask[(size_t) y * (size_t) W + (size_t) x] = (uint8_t) std::lround (a * 255.f);
            }
    }

    // ------------------------------------------------------------ one frame
    void heights (const float band[NB], float yaw, double time)
    {
        loudest = 0.f;
        const float turn = yaw * (NL / 360.f);
        for (int b = 0; b < NB; ++b)
        {
            const auto& g = ring[b];                 // band 0 is the far ring, band 31 the near one
            const float v = clamp01 (band[b]);
            const float level = amp * v * std::sqrt (v);
            const float shift = turn + (float) std::sin (time * .7 + b * .21) * NL / 160.f;
            const int k = (int) std::floor (shift);
            const float t = shift - (float) k;
            const float* src = relief.data() + b * NL;
            float* h = hg[b];
            std::fill (h, h + NL, 0.f);
            if (level <= 0.f) continue;
            int i = ((g.first - k - 1) % NL + NL) % NL;
            for (int j = g.first; j <= g.last; ++j)
            {
                const int i2 = i + 1 < NL ? i + 1 : 0;
                h[j] = level * (src[i2] + (src[i] - src[i2]) * t);
                i = i2;
            }
            for (int j = g.first + 1; j <= g.last; ++j)  h[j] = std::max (h[j], h[j - 1] - g.fallRight[(size_t) j]);
            for (int j = g.last - 1; j >= g.first; --j)  h[j] = std::max (h[j], h[j + 1] - g.fallLeft[(size_t) j]);
            loudest = std::max (loudest, level);
        }
    }

    struct Vtx { float x, y, r, g, b, heat, a; };    // pixels, colour 0..255, stroke strength

    static void ramp (float t, float* c)
    {
        static const float st[][4] = {
            { 0.00f, 217, 219, 220 }, { 0.13f, 217, 219, 220 }, { 0.29f, 240, 70, 126 }, { 0.45f, 255, 106, 77 },
            { 0.66f, 255, 154, 60 }, { 0.86f, 255, 216, 74 }, { 1.00f, 255, 236, 160 } };
        int i = 0;
        while (i < 5 && t > st[i + 1][0]) ++i;
        const float u = clamp01 ((t - st[i][0]) / (st[i + 1][0] - st[i][0]));
        for (int k = 0; k < 3; ++k) c[k] = st[i][k + 1] + (st[i + 1][k + 1] - st[i][k + 1]) * u;
    }

    Vtx vertex (const Point& p, float h, float heatScale, float dim) const
    {
        const float heat = h * heatScale / (amp * .80f);
        float c[3];
        ramp (heat, c);
        const float lift = clamp01 (heat * 4.f);              // loud things do not fade with depth
        const float fade = std::min (1.f, p.bright * 2.2f);
        const float k = (p.bright + (1.f - p.bright) * lift * fade) * (dim + (1.f - dim) * clamp01 (heat * 2.2f - .7f));
        return { (cx + p.ux * (R + h)) * S, (cy - p.uy * (R + h) - scene.top) * S,
                 13.f + (c[0] - 13.f) * k, 14.f + (c[1] - 14.f) * k, 15.f + (c[2] - 15.f) * k, clamp01 (heat * 2.f), p.seen };
    }

    inline void plot (int x, int y, float cover, float r, float g, float b)
    {
        const int a = (int) (cover * (float) mask[(size_t) y * (size_t) W + (size_t) x] * (256.f / 255.f));
        if (a <= 0) return;
        uint8_t* p = px + (size_t) y * (size_t) stride + (size_t) x * 4;
        // lightest wins: lines join and cross without doubling up
        const int nb = 15 + (((int) b - 15) * a >> 8), ng = 14 + (((int) g - 14) * a >> 8), nr = 13 + (((int) r - 13) * a >> 8);
        if (nb > p[0]) p[0] = (uint8_t) nb;
        if (ng > p[1]) p[1] = (uint8_t) ng;
        if (nr > p[2]) p[2] = (uint8_t) nr;
    }

    // how much of a line at this height shows above the ridges already drawn (soft, so nothing pops)
    float above (int column, float y) const { return clamp01 ((hz[(size_t) column] - y) / (2.2f * S) + .25f); }

    // An antialiased segment walked along its longer axis, with round caps at its two ends.
    void stroke (const Vtx& a, const Vtx& b, float width)
    {
        if (a.a <= 0.f && b.a <= 0.f) return;
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float len2 = dx * dx + dy * dy;
        if (len2 < 1.0e-6f) return;
        const bool flat = std::fabs (dx) >= std::fabs (dy);
        if (flat && std::min (a.y, b.y) > std::max (hz[(size_t) std::max (0, std::min (W - 1, (int) a.x))],
                                                    hz[(size_t) std::max (0, std::min (W - 1, (int) b.x))]) + 2.f * S)
            return;                                          // wholly behind a ridge
        const float reach = width * S * .5f * (1.f + .28f * (a.heat + b.heat) * .5f) + .5f;
        const float inv = 1.f / std::sqrt (len2);
        const float from = flat ? a.x : a.y, delta = flat ? dx : dy, step = 1.f / delta;
        const int limit = flat ? W : H, across = flat ? H : W;
        const float lean = std::fabs (delta) * inv;          // turns an offset across the walk into a distance
        const float thick = reach / lean;
        const int i0 = std::max (0, (int) (std::min (from, from + delta) - reach + 1.f) - 1);
        const int i1 = std::min (limit - 1, (int) (std::max (from, from + delta) + reach));
        const float c0 = flat ? a.y : a.x, cd = flat ? dy : dx;
        for (int i = i0; i <= i1; ++i)
        {
            const float at = ((float) i + .5f - from) * step, t = clamp01 (at);
            const float c = c0 + cd * at;
            float vis = a.a + (b.a - a.a) * t;
            if (flat) { vis *= above (i, a.y + dy * t); if (vis <= 0.f) continue; }
            const bool inside = at > 0.f && at < 1.f;
            const int j0 = std::max (0, (int) (c - thick)), j1 = std::min (across - 1, (int) (c + thick));
            const float r = a.r + (b.r - a.r) * t, g = a.g + (b.g - a.g) * t, bl = a.b + (b.b - a.b) * t;
            const float shade = vis * (flat ? 1.f : above ((int) std::max (0.f, std::min ((float) W - 1.f, c)), (float) i + .5f));
            if (shade <= 0.f) continue;
            for (int j = j0; j <= j1; ++j)
            {
                float d;
                if (inside)
                    d = std::fabs ((float) j + .5f - c) * lean;
                else
                {
                    const float qx = (float) (flat ? i : j) + .5f - (at < 0.f ? a.x : b.x);
                    const float qy = (float) (flat ? j : i) + .5f - (at < 0.f ? a.y : b.y);
                    d = std::sqrt (qx * qx + qy * qy);
                }
                const float cover = reach - d;
                if (cover <= 0.f) continue;
                if (flat) plot (i, j, std::min (1.f, cover) * shade, r, g, bl);
                else      plot (j, i, std::min (1.f, cover) * shade, r, g, bl);
            }
        }
    }

    void raise (const Vtx& a, const Vtx& b)
    {
        if (a.a < .5f || b.a < .5f) return;
        const Vtx& l = a.x <= b.x ? a : b;
        const Vtx& r = a.x <= b.x ? b : a;
        const int i0 = std::max (0, (int) std::ceil (l.x - .5f)), i1 = std::min (W - 1, (int) std::floor (r.x - .5f));
        for (int i = i0; i <= i1; ++i)
        {
            const float t = r.x - l.x < 1.0e-4f ? 0.f : ((float) i + .5f - l.x) / (r.x - l.x);
            hz[(size_t) i] = std::min (hz[(size_t) i], l.y + (r.y - l.y) * t);
        }
    }

    std::vector<Vtx> path, merid;

    // Hidden lines by floating horizon: rings are laid down nearest first; anything farther shows only above
    // the lines already there, so every hidden stretch ends on the ridge that covers it.
    void globe (float yaw)
    {
        const float quiet = .80f - .34f * clamp01 (loudest / (amp * .5f));
        const float lonTurn = std::remainder (yaw, 360.f / meridians) * D;

        merid.clear();
        int count = 0;
        for (int m = 0; m < meridians; ++m)
        {
            const float lon = -PI + 2.f * PI * ((float) m + .5f) / meridians + lonTurn;
            const float cl = std::cos (lon), sl = std::sin (lon);
            const V3 e { E1.x * cl + E2.x * sl, E1.y * cl + E2.y * sl, E1.z * cl + E2.z * sl };
            const Point mid = point (direction (52.f * D, lon)), low = point (direction (33.f * D, lon));
            if (! nearScreen (mid) && ! nearScreen (low)) continue;
            const float fl = (lon + PI) * (NL / (2.f * PI));
            const int j = ((int) std::floor (fl) % NL + NL) % NL;
            const float t = fl - std::floor (fl);
            for (int k = 0; k < mSamples; ++k)
            {
                const float c = mCos[(size_t) k], s = mSin[(size_t) k];
                const Point p = point ({ e.x * c + A.x * s, e.y * c + A.y * s, e.z * c + A.z * s });
                float h = loudest > 0.f ? heightAt (mLat[(size_t) k], j, t) : 0.f;
                h = soft (h, headroom (p));
                merid.push_back (vertex (p, h, .55f, quiet));
            }
            ++count;
        }

        for (int ri = NB - 1; ri >= 0; --ri)
        {
            const int from = ri == NB - 1 ? 0 : below + (NB - 2 - ri) * perRing;
            const int to = below + (NB - 1 - ri) * perRing;
            for (int m = 0; m < count; ++m)
                for (int k = from; k < to; ++k)
                    stroke (merid[(size_t) (m * mSamples + k)], merid[(size_t) (m * mSamples + k + 1)], meridW);

            const auto& g = ring[ri];
            path.clear();
            for (size_t i = 0; i < g.p.size(); ++i)
            {
                const int j = g.j[i];
                float h = hg[ri][j] + (hg[ri][j + 1 < NL ? j + 1 : 0] - hg[ri][j]) * g.t[i];
                h = soft (h, g.room[i]);
                path.push_back (vertex (g.p[i], h, 1.f, 1.f));
            }
            for (size_t k = 0; k + 1 < path.size(); ++k) stroke (path[k], path[k + 1], ringW);
            for (size_t k = 0; k + 1 < path.size(); ++k) raise (path[k], path[k + 1]);
        }
    }

    static float soft (float h, float room)          // untouched up to nearly half the room, then eases into it
    {
        const float knee = .45f * room;
        if (h <= knee) return h;
        const float x = (h - knee) / (room - knee);
        return knee + (room - knee) * x / std::sqrt (1.f + x * x);
    }

    void limb()
    {
        float radius[limbN + 1];
        for (int i = 0; i <= limbN; ++i)
        {
            float best = R;
            const Probe* p = probes.data() + i * limbK;
            for (int k = 0; k < limbK; ++k)
            {
                const float h = loudest > 0.f ? heightAt (p[k].lat, p[k].j, p[k].t) : 0.f;
                best = std::max (best, (R + h) * p[k].cp);
            }
            radius[i] = best;
        }
        const float ds = R * (limbAngle (1) - limbAngle (0));
        auto fall = [&] (int i, float dir) { return ds * std::tan (std::max (14.f, std::min (72.f, 64.f - dir * (90.f - limbAngle (i) / D))) * D); };
        for (int i = limbN - 1; i >= 0; --i) radius[i] = std::max (radius[i], radius[i + 1] - fall (i, 1.f));   // angle grows leftwards
        for (int i = 1; i <= limbN; ++i)     radius[i] = std::max (radius[i], radius[i - 1] - fall (i, -1.f));

        for (auto& y : hz) y += 1.6f * S;            // the rim may run along the line that made the horizon
        path.clear();
        for (int i = 0; i <= limbN; ++i)
        {
            const float th = limbAngle (i);
            const Point p { std::cos (th), std::sin (th), 1.f, 1.f };
            path.push_back (vertex (p, soft (radius[i] - R, headroom (p)), 1.f, 1.f));
        }
        for (int i = 0; i < limbN; ++i) stroke (path[(size_t) i], path[(size_t) i + 1], limbW);
    }
};
} // namespace visor
