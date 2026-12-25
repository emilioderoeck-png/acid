// The live heat fluid inside the visor. No JUCE, no dependencies.
//
//   HeatField heat;
//   heat.render (rgba, w, h, strideBytes, bands, seconds);   // opaque pixels, bytes R,G,B,A (or B,G,R,A)
//
// x is frequency (bass left, treble right). bands[32] are 0..1 levels. A 180 x 56 field of two smooth
// scalars (heat, stream) is computed per frame; colour is looked up per output pixel after a bicubic
// upscale, so the contour lines stay fine at any output size. Use about 968 x 272 for the plugin.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

class HeatField
{
public:
    static constexpr int gw = 180, gh = 56;
    static constexpr float aspect = 3.55f;   // width / height of the area it fills

    HeatField() : noise (kN * kN), lut (kH * kP * 3), fHeat (gw * gh), fPsi (gw * gh) { fFine.resize (gw * gh); buildNoise(); buildLut(); }

    void reset() { started = false; phase = 0.0; loud = 0.f; for (auto& b : smooth) b = 0.f; }

    void render (uint8_t* rgba, int w, int h, int strideBytes, const float band[32], double time, bool bgra = false)
    {
        advance (band, time);
        field();
        paint (rgba, w, h, strideBytes, bgra);
    }

private:
    static constexpr int kN = 256, kH = 256, kP = 1024;
    std::vector<float> noise;
    std::vector<uint8_t> lut;
    std::vector<float> fHeat, fPsi;
    float smooth[32] = {}, loud = 0.f;
    double phase = 0.0, last = 0.0;
    bool started = false;

    static float clamp01 (float x) { return std::min (1.f, std::max (0.f, x)); }
    static float step (float a, float b, float x) { const float t = clamp01 ((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }

    void buildNoise()
    {
        auto hash = [] (int x, int y) { uint32_t n = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + 9176u;
                                        n = (n ^ (n >> 13)) * 1274126177u; return (float) ((n ^ (n >> 16)) & 0xffff) / 65535.f * 2.f - 1.f; };
        std::fill (noise.begin(), noise.end(), 0.f);
        float amp = 0.66f;
        for (int cell = 32; cell >= 8; cell /= 2, amp *= 0.42f)   // tileable value noise, 3 octaves
        {
            const int per = kN / cell;
            for (int y = 0; y < kN; ++y)
                for (int x = 0; x < kN; ++x)
                {
                    const int i = x / cell, j = y / cell;
                    float fx = (float) (x % cell) / cell, fy = (float) (y % cell) / cell;
                    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
                    const int i1 = (i + 1) % per, j1 = (j + 1) % per, o = cell * 131;
                    const float a = hash (i + o, j), b = hash (i1 + o, j), c = hash (i + o, j1), d = hash (i1 + o, j1);
                    noise[(size_t) y * kN + x] += amp * ((a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy);
                }
        }
    }

    // one noise unit = one large blob (32 table cells)
    float n2 (float x, float y) const
    {
        x *= 32.f; y *= 32.f;
        const float xf = std::floor (x), yf = std::floor (y);
        const int i = (int) xf & (kN - 1), j = (int) yf & (kN - 1), i1 = (i + 1) & (kN - 1), j1 = (j + 1) & (kN - 1);
        const float fx = x - xf, fy = y - yf;
        const float a = noise[(size_t) j * kN + i], b = noise[(size_t) j * kN + i1], c = noise[(size_t) j1 * kN + i], d = noise[(size_t) j1 * kN + i1];
        return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
    }

    // colour for (heat, stream): an oil film whose layers sit a few steps apart on the heat ramp.
    // The fine threads are not in the table: paint() draws them antialiased from distance tables.
    void buildLut()
    {
        struct Stop { float t; int r, g, b; };
        static const Stop ramp[] = { { 0.00f, 4, 6, 9 }, { 0.10f, 6, 17, 24 }, { 0.22f, 0x0E, 0x34, 0x42 }, { 0.34f, 0x1F, 0x6E, 0x8C }, { 0.42f, 0x14, 0x2A, 0x58 },
                                     { 0.48f, 0xA8, 0x1E, 0x68 }, { 0.55f, 0xF0, 0x2F, 0x78 }, { 0.62f, 0xF0, 0x46, 0x7E }, { 0.70f, 0xFF, 0x60, 0x48 },
                                     { 0.78f, 0xFF, 0x86, 0x2C }, { 0.83f, 0xFF, 0x9A, 0x30 }, { 0.90f, 0xFF, 0xD8, 0x4A }, { 1.00f, 0xFF, 0xD8, 0x4A } };
        // irregular layers across one stream period: { end, heat offset }
        static const float layers[][2] = { { .085f, .00f }, { .135f, -.20f }, { .215f, .08f }, { .240f, -.34f }, { .340f, .02f }, { .395f, .15f },
                                           { .470f, -.10f }, { .500f, .19f }, { .610f, -.02f }, { .650f, -.27f }, { .745f, .11f }, { .815f, -.07f },
                                           { .840f, .20f }, { .925f, -.14f }, { 1.00f, .04f } };
        constexpr int nl = (int) (sizeof (layers) / sizeof (layers[0]));
        for (int ih = 0; ih < kH; ++ih)
            for (int ip = 0; ip < kP; ++ip)
            {
                const float H = (float) ih / (kH - 1), p = (float) ip / kP;
                int l = 0; while (l < nl - 1 && p >= layers[l][0]) ++l;
                const float start = l ? layers[l - 1][0] : 0.f, prev = layers[(l + nl - 1) % nl][1];
                const float off = prev + (layers[l][1] - prev) * step (0.f, 0.022f, p - start);
                const float contrast = 0.20f + 0.80f * step (0.08f, 0.55f, H);
                const float t = clamp01 (H + off * contrast + 0.025f * std::sin (p * 6.28318f * 3.f));
                int s = 1; while (s < (int) (sizeof (ramp) / sizeof (ramp[0])) - 1 && t > ramp[s].t) ++s;
                const float k = clamp01 ((t - ramp[s - 1].t) / (ramp[s].t - ramp[s - 1].t));
                uint8_t* c = &lut[((size_t) ih * kP + ip) * 3];
                c[0] = (uint8_t) (ramp[s - 1].r + (ramp[s].r - ramp[s - 1].r) * k + 0.5f);
                c[1] = (uint8_t) (ramp[s - 1].g + (ramp[s].g - ramp[s - 1].g) * k + 0.5f);
                c[2] = (uint8_t) (ramp[s - 1].b + (ramp[s].b - ramp[s - 1].b) * k + 0.5f);
            }
        auto distanceTo = [] (std::vector<float>& table, std::initializer_list<float> at)
        {
            table.assign (kP, 1.f);
            for (int i = 0; i < kP; ++i)
                for (float a : at) { const float d = std::fabs ((float) i / kP - a); table[(size_t) i] = std::min (table[(size_t) i], std::min (d, 1.f - d)); }
        };
        distanceTo (paleAt, { .215f, .300f, .470f, .745f });
        distanceTo (darkAt, { .135f, .650f, .880f });
    }

    void advance (const float band[32], double time)
    {
        const float dt = started ? (float) std::min (0.1, std::max (0.0, time - last)) : 0.f;
        const float up = started ? 1.f - std::exp (-dt / 0.045f) : 1.f, down = started ? 1.f - std::exp (-dt / 0.24f) : 1.f;
        float sum = 0.f, peak = 0.f;
        for (int i = 0; i < 32; ++i)
        {
            float v = band[i]; v = v >= 0.f ? std::min (v, 1.f) : 0.f;          // also swallows NaN
            smooth[i] += (v - smooth[i]) * (v > smooth[i] ? up : down);
            sum += smooth[i]; peak = std::max (peak, smooth[i]);
        }
        loud = clamp01 (sum / 32.f * 1.1f + peak * 0.55f);
        if (! started) { phase = time * 0.05; started = true; }
        phase += dt * (0.045 + 0.30 * loud);
        last = time;
    }

    void field()
    {
        float column[gw];
        for (int x = 0; x < gw; ++x)        // Catmull-Rom through the bands
        {
            const float f = (float) x / (gw - 1) * 31.f; const int i = std::min (30, (int) f); const float t = f - i;
            const float p0 = smooth[std::max (0, i - 1)], p1 = smooth[i], p2 = smooth[i + 1], p3 = smooth[std::min (31, i + 2)];
            column[x] = clamp01 (p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0))));
        }
        const float T = (float) std::fmod (phase, 512.0);

        struct Eddy { float x, y, r2, turn; };
        Eddy eddy[7];
        for (int k = 0; k < 7; ++k)        // whirls that drift to the right and wrap round
        {
            const float fk = (float) k, span = aspect + 1.0f;
            const float x = std::fmod (fk * 0.71f + 0.23f * std::sin (fk * 7.3f) + T * (0.22f + 0.03f * (float) (k % 3)), span) - 0.5f;
            const float y = 0.50f + ((k & 1) ? -0.20f : 0.21f) + 0.13f * n2 (fk * 3.7f, T * 0.6f);
            const float r = 0.20f + 0.05f * (float) (k % 3);
            const float fade = step (-0.5f, -0.1f, x) * (1.f - step (aspect + 0.1f, aspect + 0.5f, x));
            eddy[k] = { x, y, 1.f / (r * r), ((k % 3 == 1) ? -1.f : 1.f) * (1.0f + 2.0f * loud) * fade };
        }

        float sum = 0.f, sq = 0.f;
        for (int y = 0; y < gh; ++y)
        {
            const float v = (float) y / (gh - 1);
            for (int x = 0; x < gw; ++x)
            {
                const float u = (float) x / (gw - 1), X = u * aspect;
                const size_t at = (size_t) y * gw + x;
                // fold the coordinates: slow warp on both axes, then the whirls, then fine curl
                const float ax = n2 (X * 0.90f - T * 0.9f, v * 1.60f), ay = n2 (X * 0.95f - T * 0.7f + 9.3f, v * 1.30f + T * 0.25f);
                float px = X + ax * 0.50f, py = v + ay * (0.22f + 0.16f * loud);
                for (const auto& e : eddy)
                {
                    const float dx = px - e.x, dy = py - e.y, q = (dx * dx * 0.55f + dy * dy) * e.r2;
                    if (q > 4.f) continue;
                    const float fall = (1.f - q * 0.25f), ang = e.turn * fall * fall * fall, c = std::cos (ang), sn = std::sin (ang);
                    px = e.x + dx * c - dy * sn * 1.35f;
                    py = e.y + dx * sn * 0.74f + dy * c;
                }
                const float bx = n2 (px * 1.9f - T * 1.4f + 3.1f, py * 2.6f + 5.2f), by = n2 (px * 2.0f - T + 17.7f, py * 2.3f - T * 0.3f);
                const float qx = px + bx * 0.26f, qy = py + by * (0.09f + 0.07f * loud);
                // the band under this drop of oil, wherever the flow has carried it
                const float fc = clamp01 ((qx + 0.22f * bx) / aspect) * (gw - 1);
                const int ic = std::min (gw - 2, (int) fc);
                const float E = column[ic] + (column[ic + 1] - column[ic]) * (fc - ic);
                const float mid = 0.50f + 0.24f * n2 (X * 0.55f - T * 0.8f + 31.f, 0.37f);
                const float d = (qy - mid) / (0.22f + 0.24f * E), ribbon = std::exp (-d * d);
                const float blob = n2 (qx * 1.35f - T * 0.6f + 11.f, qy * 2.3f);
                const float H = 0.36f * E + 0.32f * ribbon * (0.4f + E) + 0.34f * blob + 0.04f * n2 (qx * 3.1f + 63.f, qy * 4.0f);
                fHeat[at] = H; sum += H; sq += H * H;
                fPsi[at] = qy * 1.35f + 0.50f * n2 (qx * 0.95f + 40.f, qy * 1.5f) + 0.06f * qx + 4.f;
                fFine[at] = step (0.02f, 0.34f, n2 (qx * 0.9f + 90.f - T * 0.5f, qy * 1.6f));
            }
        }

        // hold the colour balance at every loudness: silence is dark teal, voice is mostly pink and orange
        const float inv = 1.f / (gw * gh), mean = sum * inv, dev = std::sqrt (std::max (1.0e-6f, sq * inv - mean * mean));
        const float g = step (0.0f, 0.70f, loud);
        const float wantMean = 0.20f + 0.435f * g + 0.02f * loud, wantDev = 0.065f + 0.105f * g;
        for (int y = 0; y < gh; ++y)
        {
            const float v = (float) y / (gh - 1), ey = step (-0.08f, 0.26f, v) * step (-0.08f, 0.22f, 1.f - v);
            for (int x = 0; x < gw; ++x)
            {
                const float u = (float) x / (gw - 1);
                const float ex = step (0.0f, 0.09f, u) * (1.f - 0.30f * step (0.88f, 1.0f, u));
                const size_t at = (size_t) y * gw + x;
                const float H = wantMean + (fHeat[at] - mean) * (wantDev / dev);
                fHeat[at] = std::min (1.0f, std::max (0.0f, H)) * (0.55f + 0.45f * ex) * (0.55f + 0.45f * ey);
            }
        }
    }

    static void bspline (float t, float w[4])
    {
        const float a = 1.f - t, t2 = t * t, t3 = t2 * t;
        w[0] = a * a * a / 6.f; w[1] = (3 * t3 - 6 * t2 + 4) / 6.f; w[2] = (-3 * t3 + 3 * t2 + 3 * t + 1) / 6.f; w[3] = t3 / 6.f;
    }

    // one grid row of a field: B-spline down the grid, then doubled (quadratic subdivision, no facets)
    void subdivide (const std::vector<float>& f, int j, const float wy[4], float scale, float* fine) const
    {
        float c[gw + 2];
        const float* r[4];
        for (int k = 0; k < 4; ++k) r[k] = &f[(size_t) std::min (gh - 1, std::max (0, j - 1 + k)) * gw];
        for (int x = 0; x < gw; ++x) c[x + 1] = (r[0][x] * wy[0] + r[1][x] * wy[1] + r[2][x] * wy[2] + r[3][x] * wy[3]) * scale;
        c[0] = c[1]; c[gw + 1] = c[gw];
        for (int x = 0; x < gw; ++x)
        {
            fine[2 * x]     = 0.25f * c[x] + 0.75f * c[x + 1];
            fine[2 * x + 1] = 0.75f * c[x + 1] + 0.25f * c[x + 2];
        }
    }

    void paint (uint8_t* out, int w, int h, int stride, bool bgra)
    {
        if (w <= 0 || h <= 0) return;
        above.resize ((size_t) w);
        if ((int) xIndex.size() != w)          // where each output column falls on the doubled grid
        {
            xIndex.resize ((size_t) w); xFrac.resize ((size_t) w);
            for (int x = 0; x < w; ++x)
            {
                const float at = (x + 0.5f) * (float) (2 * gw) / w - 0.5f;
                const int i = std::min (2 * gw - 2, std::max (0, (int) at));
                xIndex[(size_t) x] = i; xFrac[(size_t) x] = clamp01 (at - (float) i);
            }
        }
        const int rIx = bgra ? 2 : 0, bIx = bgra ? 0 : 2;
        for (int y = 0; y < h; ++y)
        {
            const float f = (y + 0.5f) * gh / h - 0.5f; const int j = (int) std::floor (f);
            float wy[4]; bspline (f - j, wy);
            float hs[2 * gw], ps[2 * gw], fs[2 * gw];
            subdivide (fHeat, j, wy, (float) (kH - 1), hs);
            subdivide (fPsi,  j, wy, (float) kP,       ps);
            subdivide (fFine, j, wy, 1.f,              fs);
            uint8_t* px = out + (size_t) y * (size_t) stride;
            float left = 0.f;
            for (int x = 0; x < w; ++x, px += 4)
            {
                const int i = xIndex[(size_t) x]; const float t = xFrac[(size_t) x];
                const float H = hs[i] + (hs[i + 1] - hs[i]) * t, P = ps[i] + (ps[i + 1] - ps[i]) * t, F = fs[i] + (fs[i + 1] - fs[i]) * t;
                if (x == 0) left = P;
                if (y == 0) above[(size_t) x] = P;
                const int ih = std::min (kH - 1, std::max (0, (int) H)), ip = (int) P & (kP - 1);
                const uint8_t* c = &lut[((size_t) ih * kP + (size_t) ip) * 3];

                // slope of the stream per output pixel (in table steps), for line coverage
                const float gx = std::fabs (P - left), gy = std::fabs (P - above[(size_t) x]);
                left = P; above[(size_t) x] = P;
                const float per = 1.f / std::max (std::max (gx, gy) + 0.4f * std::min (gx, gy), 0.35f);   // pixels per table step
                const float per1 = per * (float) kP;                                                       // pixels per stream period
                const float dark = 1.45f - darkAt[(size_t) ip] * per1, pale = 1.25f - paleAt[(size_t) ip] * per1;
                if (dark <= 0.f && pale <= 0.f && F <= 0.08f)
                {
                    px[rIx] = c[0]; px[1] = c[1]; px[bIx] = c[2]; px[3] = 255;
                    continue;
                }
                float r = c[0], g = c[1], bl = c[2];
                const float heat = H * (1.f / (kH - 1)), lit = clamp01 (heat * 2.4f - 0.25f);
                auto blend = [&] (float cr, float cg, float cb, float k) { r += (cr - r) * k; g += (cg - g) * k; bl += (cb - bl) * k; };
                if (dark > 0.f) blend (10.f, 20.f, 52.f, std::min (1.f, dark) * 0.80f * lit);
                if (pale > 0.f)
                {
                    const float k = std::min (1.f, pale) * (0.25f + 0.75f * F);
                    if (heat > 0.55f) blend (255.f, 205.f, 150.f, k * 0.9f);
                    else              blend (90.f, 180.f, 205.f, k * (0.30f + 0.5f * lit));
                }
                if (F > 0.08f)       // patches of tight contouring, calm elsewhere
                {
                    float s9 = P * (11.f / kP); s9 -= (float) (int) s9;
                    const float step9 = per * ((float) kP / 11.f);                              // pixels per contour
                    const float fine = clamp01 (1.15f - std::fabs (s9 - 0.5f) * step9) * clamp01 ((step9 - 2.5f) * 0.4f) * F * lit;
                    blend (r * 0.40f, g * 0.25f, bl * 0.55f + 20.f, fine * 0.85f);
                }
                px[rIx] = (uint8_t) r; px[1] = (uint8_t) g; px[bIx] = (uint8_t) bl; px[3] = 255;
            }
        }
    }

    std::vector<int> xIndex;
    std::vector<float> xFrac, above, fFine, paleAt, darkAt;
};
