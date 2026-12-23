#pragma once
// The effects rack: four slots, each one of 23 effects (or OFF). Every effect has a MIX control and three
// parameters (0..1) whose meaning depends on the effect; fx::paramLabel() gives the names for the interface.
// No JUCE dependency.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Filters.h"
#include "CommonParams.h"

namespace dsp { namespace fx {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

enum Type { OFF = 0, CHORUS, FLANGER, PHASER, TREMOLO, AUTOPAN, REVERB, BITCRUSH, COMPRESS, EQ, DJFILTER, RINGMOD, FREQSHIFT,
            WIDENER, STUTTER, TRANCEGATE, TAPE, DUBECHO, PITCH, WAVESHAPE, LOFI, TRANSIENT, COMB, PUMP, EROSION, COUNT };

// names of the three parameters for each effect
inline const char* paramLabel (int type, int k)
{
    static const char* L[COUNT][3] = {
        { "", "", "" },
        { "RATE", "DEPTH", "SPREAD" },      { "RATE", "DEPTH", "FEEDBK" },     { "RATE", "DEPTH", "FEEDBK" },
        { "RATE", "DEPTH", "SHAPE" },       { "RATE", "DEPTH", "SHAPE" },      { "SIZE", "DAMP", "WIDTH" },
        { "BITS", "RATE", "TONE" },         { "THRESH", "RATIO", "RELEASE" },  { "LOW", "MID", "HIGH" },
        { "SWEEP", "RESO", "DRIVE" },       { "FREQ", "SHAPE", "TONE" },       { "SHIFT", "FINE", "TONE" },
        { "WIDTH", "HAAS", "BASS MONO" },   { "LENGTH", "CHANCE", "DECAY" },   { "PATTERN", "DEPTH", "SMOOTH" },
        { "WOW", "DRIVE", "TONE" },         { "TIME", "FEEDBK", "TONE" },      { "PITCH", "GRAIN", "FEEDBK" },
        { "DRIVE", "FOLD", "BIAS" },        { "BAND", "NOISE", "WOBBLE" },     { "ATTACK", "SUSTAIN", "SPEED" },
        { "PITCH", "FEEDBK", "TONE" },      { "DEPTH", "RELEASE", "RATE" },
        { "AMOUNT", "FREQ", "WIDTH" } };
    return L[std::clamp (type, 0, (int) COUNT - 1)][std::clamp (k, 0, 2)];
}

struct Ctx { float sr = 44100.0f; double ppq = 0.0; double qps = 2.0; };     // qps = quarter notes per second

// ---------------------------------------------------------------- small helpers
struct DelayLine
{
    std::vector<float> b;
    int size = 0, pos = 0;
    void init (int n) { size = std::max (8, n); b.assign ((size_t) size, 0.0f); pos = 0; }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); pos = 0; }
    void write (float x) { b[(size_t) pos] = x; if (++pos >= size) pos = 0; }
    float read (float d) const                      // d samples back from the most recent write
    {
        d = std::clamp (d, 1.0f, (float) (size - 2));
        float rp = (float) pos - d;
        if (rp < 0.0f) rp += (float) size;
        if (rp >= (float) size) rp = 0.0f;           // (the sum can round up to the length itself)
        const int i0 = (int) rp;
        const int i1 = i0 + 1 >= size ? 0 : i0 + 1;
        const float f = rp - (float) i0;
        return b[(size_t) i0] * (1.0f - f) + b[(size_t) i1] * f;
    }
};

struct OnePole
{
    float z = 0.0f;
    float lp (float x, float coef) { z += coef * (x - z); return z; }
    void reset() { z = 0.0f; }
};
inline float coefFor (float hz, float sr) { return 1.0f - std::exp (-kTwoPi * std::clamp (hz, 5.0f, 0.45f * sr) / sr); }

struct Svf
{
    float ic1 = 0, ic2 = 0, lp = 0, bp = 0, hp = 0;
    void reset() { ic1 = ic2 = lp = bp = hp = 0.0f; }
    void run (float x, float fc, float q, float sr)
    {
        const float g = std::tan (kPi * std::min (fc, 0.45f * sr) / sr);
        const float k = 1.0f / std::max (q, 0.05f);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0.0f; }
    float run (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (float B0, float B1, float B2, float A0, float A1, float A2)
    { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }

    void peak (float f, float dB, float q, float sr)
    {
        const float A = std::pow (10.0f, dB / 40.0f), w = kTwoPi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0f * q);
        set (1.0f + al * A, -2.0f * c, 1.0f - al * A, 1.0f + al / A, -2.0f * c, 1.0f - al / A);
    }
    void lowShelf (float f, float dB, float sr)
    {
        const float A = std::pow (10.0f, dB / 40.0f), w = kTwoPi * f / sr, c = std::cos (w);
        const float al = std::sin (w) / 2.0f * 1.41421356f, sa = 2.0f * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
             (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void highShelf (float f, float dB, float sr)
    {
        const float A = std::pow (10.0f, dB / 40.0f), w = kTwoPi * f / sr, c = std::cos (w);
        const float al = std::sin (w) / 2.0f * 1.41421356f, sa = 2.0f * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
             (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
};

struct Rng
{
    uint32_t s = 22222u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int32_t) s / 2147483648.0f; }     // -1..1
    float uni() { return 0.5f + 0.5f * next(); }
};

inline float wrap01 (float x) { return x - std::floor (x); }

// ---------------------------------------------------------------- the effects
// Each one turns the dry stereo sample into its WET signal; the slot's MIX blends it with the dry sound.

struct Chorus
{
    DelayLine d[2]; float ph = 0.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; d[0].init ((int) (0.06f * s)); d[1].init ((int) (0.06f * s)); }
    void reset() { d[0].clear(); d[1].clear(); ph = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        ph = wrap01 (ph + 0.1f * std::pow (40.0f, p1) / sr);
        const float m0 = std::sin (kTwoPi * ph), m1 = std::sin (kTwoPi * (ph + 0.25f + 0.25f * p3));
        const float depth = (0.5f + 6.0f * p2) * 0.001f * sr, base = 0.012f * sr;
        d[0].write (l); d[1].write (r);
        l = d[0].read (base + depth * m0);
        r = d[1].read (base + depth * m1);
    }
};

struct Flanger
{
    DelayLine d[2]; float ph = 0.0f, sr = 44100.0f, fbz[2] = { 0, 0 };
    void prepare (float s) { sr = s; d[0].init ((int) (0.02f * s)); d[1].init ((int) (0.02f * s)); }
    void reset() { d[0].clear(); d[1].clear(); ph = 0.0f; fbz[0] = fbz[1] = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        ph = wrap01 (ph + 0.05f * std::pow (100.0f, p1) / sr);
        const float m0 = 0.5f + 0.5f * std::sin (kTwoPi * ph), m1 = 0.5f + 0.5f * std::sin (kTwoPi * (ph + 0.25f));
        const float depthMs = 1.0f + 5.0f * p2, fb = std::clamp ((p3 - 0.5f) * 1.8f, -0.9f, 0.9f);
        const float in[2] = { l, r }, mod[2] = { m0, m1 };
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            const float del = (0.25f + depthMs * mod[c]) * 0.001f * sr;
            out[c] = d[c].read (del);
            d[c].write (std::tanh (in[c] + fb * fbz[c]));
            fbz[c] = out[c];
        }
        l = out[0]; r = out[1];
    }
};

struct Phaser
{
    float z[2][6] = {}; float fbz[2] = { 0, 0 }, ph = 0.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { for (auto& c : z) for (auto& v : c) v = 0.0f; fbz[0] = fbz[1] = 0.0f; ph = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        ph = wrap01 (ph + 0.05f * std::pow (60.0f, p1) / sr);
        const float depth = 0.2f + 0.8f * p2, fb = std::clamp (p3, 0.0f, 1.0f) * 0.85f;
        const float in[2] = { l, r };
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            const float m = std::clamp (0.5f + 0.5f * depth * std::sin (kTwoPi * (ph + 0.125f * (float) c)), 0.0f, 1.0f);
            const float f = 200.0f * std::pow (15.0f, m);
            const float t = std::tan (kPi * std::min (f, 0.45f * sr) / sr), a = (t - 1.0f) / (t + 1.0f);
            float x = std::tanh (in[c] + fb * fbz[c]);
            for (int s = 0; s < 6; ++s) { const float y = a * x + z[c][s]; z[c][s] = x - a * y; x = y; }
            fbz[c] = x;
            out[c] = x;
        }
        l = out[0]; r = out[1];
    }
};

struct Tremolo
{
    float ph = 0.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { ph = 0.0f; }
    static float shaped (float s, float shape) { return (1.0f - shape) * s + shape * std::tanh (4.0f * s) / std::tanh (4.0f); }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        ph = wrap01 (ph + 0.5f * std::pow (40.0f, p1) / sr);
        const float g = 1.0f - p2 * 0.5f * (1.0f + shaped (std::sin (kTwoPi * ph), p3));
        l *= g; r *= g;
    }
};

struct Autopan
{
    float ph = 0.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { ph = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        ph = wrap01 (ph + 0.2f * std::pow (50.0f, p1) / sr);
        const float pan = p2 * Tremolo::shaped (std::sin (kTwoPi * ph), p3);       // -1 .. +1
        const float a = (pan + 1.0f) * kPi * 0.25f;
        l *= std::cos (a) * 1.41421356f;
        r *= std::sin (a) * 1.41421356f;
    }
};

struct Reverb      // Freeverb
{
    struct Comb { std::vector<float> b; int i = 0; float store = 0.0f;
        float run (float in, float fb, float damp) { const float o = b[(size_t) i]; store = o * (1.0f - damp) + store * damp; b[(size_t) i] = in + store * fb; if (++i >= (int) b.size()) i = 0; return o; } };
    struct Allpass { std::vector<float> b; int i = 0;
        float run (float in) { const float bo = b[(size_t) i]; const float o = -in + bo; b[(size_t) i] = in + bo * 0.5f; if (++i >= (int) b.size()) i = 0; return o; } };
    Comb comb[2][8]; Allpass ap[2][4];

    void prepare (float sr)
    {
        static const int ct[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, at[4] = { 556, 441, 341, 225 };
        const float k = sr / 44100.0f;
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < 8; ++i) comb[c][i].b.assign ((size_t) std::max (8, (int) ((ct[i] + 23 * c) * k)), 0.0f);
            for (int i = 0; i < 4; ++i) ap[c][i].b.assign ((size_t) std::max (8, (int) ((at[i] + 23 * c) * k)), 0.0f);
        }
    }
    void reset() { for (auto& c : comb) for (auto& x : c) { std::fill (x.b.begin(), x.b.end(), 0.0f); x.store = 0.0f; x.i = 0; }
                   for (auto& c : ap) for (auto& x : c) { std::fill (x.b.begin(), x.b.end(), 0.0f); x.i = 0; } }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float fb = 0.70f + 0.285f * p1, damp = 0.05f + 0.75f * p2, w = std::clamp (p3, 0.0f, 1.0f);
        const float in = (l + r) * 0.015f;
        float o[2] = { 0, 0 };
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < 8; ++i) o[c] += comb[c][i].run (in, fb, damp);
            for (int i = 0; i < 4; ++i) o[c] = ap[c][i].run (o[c]);
        }
        l = 3.0f * (o[0] * 0.5f * (1.0f + w) + o[1] * 0.5f * (1.0f - w));
        r = 3.0f * (o[1] * 0.5f * (1.0f + w) + o[0] * 0.5f * (1.0f - w));
    }
};

struct Bitcrush
{
    float hold[2] = { 0, 0 }, cnt = 0.0f, sr = 44100.0f; OnePole lp[2];
    void prepare (float s) { sr = s; }
    void reset() { hold[0] = hold[1] = 0.0f; cnt = 0.0f; lp[0].reset(); lp[1].reset(); }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float levels = std::exp2 (15.0f - 14.0f * p1);                      // 15 bits .. 1 bit
        const float factor = 1.0f + 39.0f * p2 * p2;
        cnt += 1.0f;
        if (cnt >= factor)
        {
            cnt -= factor;
            hold[0] = std::round (std::clamp (l, -1.0f, 1.0f) * levels) / levels;
            hold[1] = std::round (std::clamp (r, -1.0f, 1.0f) * levels) / levels;
        }
        const float c = coefFor (800.0f * std::pow (22.0f, p3), sr);
        l = lp[0].lp (hold[0], c); r = lp[1].lp (hold[1], c);
    }
};

struct Compressor
{
    float env = 0.0f, grs = 0.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { env = grs = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float thr = -4.0f - 32.0f * p1, ratio = 1.5f * std::pow (13.0f, p2);
        const float level = std::max (std::fabs (l), std::fabs (r));
        env += (level - env) * (level > env ? 0.2f : 0.002f);
        const float db = 20.0f * std::log10 (env + 1.0e-6f);
        const float gr = db > thr ? (db - thr) * (1.0f - 1.0f / ratio) : 0.0f;
        const float rel = 1.0f - std::exp (-1.0f / (sr * (0.04f + 0.56f * p3)));
        const float att = 1.0f - std::exp (-1.0f / (sr * 0.004f));
        grs += (gr - grs) * (gr > grs ? att : rel);
        const float makeup = std::fabs (thr) * (1.0f - 1.0f / ratio) * 0.5f;
        const float g = std::pow (10.0f, (makeup - grs) / 20.0f);
        l *= g; r *= g;
    }
};

struct Eq3
{
    Biquad f[2][3]; int counter = 0; float sr = 44100.0f;
    void prepare (float s) { sr = s; counter = 0; }
    void reset() { for (auto& c : f) for (auto& b : c) b.reset(); counter = 0; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        if ((counter++ & 31) == 0)
            for (int c = 0; c < 2; ++c)
            {
                f[c][0].lowShelf (150.0f, (p1 - 0.5f) * 24.0f, sr);
                f[c][1].peak (1200.0f, (p2 - 0.5f) * 24.0f, 0.7f, sr);
                f[c][2].highShelf (5000.0f, (p3 - 0.5f) * 24.0f, sr);
            }
        float x[2] = { l, r };
        for (int c = 0; c < 2; ++c) for (int b = 0; b < 3; ++b) x[c] = f[c][b].run (x[c]);
        l = x[0]; r = x[1];
    }
};

struct DjFilter
{
    Svf s[2]; float sr = 44100.0f;
    void prepare (float v) { sr = v; }
    void reset() { s[0].reset(); s[1].reset(); }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float q = 0.7f + p2 * 5.5f, g = 1.0f + p3 * 6.0f, trim = 1.0f - 0.4f * p2;
        const bool low = p1 < 0.5f;
        const float fc = low ? 20000.0f * std::pow (0.005f, std::clamp ((0.47f - p1) / 0.47f, 0.0f, 1.0f))
                             : 20.0f * std::pow (400.0f, std::clamp ((p1 - 0.53f) / 0.47f, 0.0f, 1.0f));
        float x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            const float in = std::tanh (x[c] * g) / std::tanh (g);
            s[c].run (in, fc, q, sr);
            x[c] = (low ? s[c].lp : s[c].hp) * trim;
        }
        l = x[0]; r = x[1];
    }
};

struct RingMod
{
    float ph = 0.0f, sr = 44100.0f; OnePole lp[2];
    void prepare (float s) { sr = s; }
    void reset() { ph = 0.0f; lp[0].reset(); lp[1].reset(); }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        ph = wrap01 (ph + 20.0f * std::pow (200.0f, p1) / sr);
        const float s = std::sin (kTwoPi * ph), car = (1.0f - p2) * s + p2 * std::tanh (6.0f * s);
        const float c = coefFor (1000.0f * std::pow (20.0f, p3), sr);
        l = lp[0].lp (l * car * 1.2f, c); r = lp[1].lp (r * car * 1.2f, c);
    }
};

struct Widener
{
    DelayLine hr; OnePole sh; float sr = 44100.0f;
    void prepare (float s) { sr = s; hr.init ((int) (0.03f * s)); }
    void reset() { hr.clear(); sh.reset(); }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float m = 0.5f * (l + r);
        float s = 0.5f * (l - r);
        s -= sh.lp (s, coefFor (20.0f + 380.0f * p3, sr));                  // keep the lows in the middle
        const float w = p1 * 2.0f;
        float L = m + s * w, R = m - s * w;
        hr.write (R);
        R = p2 > 0.001f ? hr.read (p2 * 0.012f * sr + 1.0f) : R;
        l = L; r = R;
    }
};

struct Stutter
{
    std::vector<float> ring[2], loop[2];
    int wpos = 0, lpos = 0, loopLen = 0; bool active = false; float gain = 1.0f, sr = 44100.0f; long long lastQ = -999999;
    Rng rng;
    void prepare (float s)
    {
        sr = s;
        for (auto& r : ring) r.assign ((size_t) (2.0f * s), 0.0f);
        for (auto& r : loop) r.assign ((size_t) (2.0f * s), 0.0f);
    }
    void reset() { for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f); active = false; wpos = 0; lastQ = -999999; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx& c)
    {
        const int n = (int) ring[0].size();
        ring[0][(size_t) wpos] = l; ring[1][(size_t) wpos] = r;
        if (++wpos >= n) wpos = 0;

        const long long q = (long long) std::floor (c.ppq);
        if (q != lastQ)
        {
            lastQ = q;
            if (rng.uni() < p2)
            {
                static const double div[4] = { 0.5, 0.25, 0.125, 0.0625 };
                const double qps = std::max (c.qps, 0.3);
                loopLen = std::clamp ((int) (div[std::min (3, (int) (p1 * 4.0f))] / qps * sr), 64, n - 1);
                for (int i = 0; i < loopLen; ++i)
                {
                    const int src = ((wpos - loopLen + i) % n + n) % n;
                    loop[0][(size_t) i] = ring[0][(size_t) src];
                    loop[1][(size_t) i] = ring[1][(size_t) src];
                }
                lpos = 0; gain = 1.0f; active = true;
            }
            else active = false;
        }
        if (active)
        {
            l = loop[0][(size_t) lpos] * gain; r = loop[1][(size_t) lpos] * gain;
            if (++lpos >= loopLen) lpos = 0;
            gain *= std::pow (0.001f, p3 / (float) std::max (1.0, sr / std::max (c.qps, 0.3)));
        }
    }
};

struct TranceGate
{
    float g = 1.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { g = 1.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx& c)
    {
        static const char* pat[8] = { "1010101010101010", "1101110111011101", "1001001010010010", "1110111011101011",
                                      "1000100010001000", "1011001110110011", "1100110011001100", "1010110010101100" };
        const int step = (int) (((long long) std::floor (c.ppq * 4.0) % 16 + 16) % 16);
        const float target = pat[std::min (7, (int) (p1 * 8.0f))][step] == '1' ? 1.0f : 1.0f - p2;
        const float t = 0.0005f + 0.02f * p3 * p3;
        g += (target - g) * (1.0f - std::exp (-1.0f / (sr * t)));
        l *= g; r *= g;
    }
};

struct Tape
{
    DelayLine d[2]; float t = 0.0f, sr = 44100.0f; OnePole lp[2][2];
    Rng rng; float flut = 0.0f;
    void prepare (float s) { sr = s; d[0].init ((int) (0.03f * s)); d[1].init ((int) (0.03f * s)); }
    void reset() { d[0].clear(); d[1].clear(); for (auto& a : lp) for (auto& b : a) b.reset(); t = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        t += 1.0f / sr;
        flut += (rng.next() * 0.2f - flut) * 0.001f;
        const float wow = std::sin (kTwoPi * 0.55f * t) * 0.003f + (std::sin (kTwoPi * 7.3f * t) * 0.0004f + flut * 0.001f);
        const float del = (0.004f + p1 * wow) * sr;
        const float g = 1.0f + p2 * 6.0f, cf = coefFor (2500.0f * std::pow (7.0f, p3), sr);
        float x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            d[c].write (x[c]);
            float y = d[c].read (del);
            y = std::tanh (y * g) / std::tanh (g);
            y = lp[c][1].lp (lp[c][0].lp (y, cf), cf);
            x[c] = y;
        }
        l = x[0]; r = x[1];
    }
};

struct DubEcho
{
    DelayLine d[2]; float cur = 0.0f; OnePole lp[2], hp[2]; float sr = 44100.0f; bool init = false;
    void prepare (float s) { sr = s; d[0].init ((int) (4.2f * s)); d[1].init ((int) (4.2f * s)); init = false; }
    void reset() { d[0].clear(); d[1].clear(); lp[0].reset(); lp[1].reset(); hp[0].reset(); hp[1].reset(); init = false; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx& c)
    {
        static const double div[6] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
        const float target = (float) std::min (3.9, div[std::min (5, (int) (p1 * 6.0f))] / std::max (c.qps, 0.3)) * sr;
        if (! init) { cur = target; init = true; }
        cur += (target - cur) * 0.0003f;
        const float yl = d[0].read (cur), yr = d[1].read (cur);
        const float fb = p2 * 0.95f, cf = coefFor (500.0f * std::pow (30.0f, p3), sr), hf = coefFor (120.0f, sr);
        float fl = lp[0].lp (yl, cf), fr = lp[1].lp (yr, cf);
        fl -= hp[0].lp (fl, hf); fr -= hp[1].lp (fr, hf);
        const float in = 0.5f * (l + r);
        d[0].write (in + fb * std::tanh (fr));         // ping-pong: the right echo feeds the left line
        d[1].write (std::tanh (fl) * fb + 0.0f);
        l = yl; r = yr;
    }
};

struct PitchShift
{
    DelayLine d[2]; float ph = 0.0f, sr = 44100.0f, fbz[2] = { 0, 0 };
    void prepare (float s) { sr = s; d[0].init ((int) (0.2f * s)); d[1].init ((int) (0.2f * s)); }
    void reset() { d[0].clear(); d[1].clear(); ph = 0.0f; fbz[0] = fbz[1] = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float st = std::round ((p1 - 0.5f) * 24.0f);
        if (st == 0.0f) return;
        const float ratio = std::pow (2.0f, st / 12.0f), win = (0.02f + 0.1f * p2) * sr, fb = p3 * 0.7f;
        ph += (1.0f - ratio) / win;
        ph -= std::floor (ph);
        const float ph2 = wrap01 (ph + 0.5f);
        const float w1 = 0.5f - 0.5f * std::cos (kTwoPi * ph), w2 = 0.5f - 0.5f * std::cos (kTwoPi * ph2);
        float x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            d[c].write (std::tanh (x[c] + fb * fbz[c]));
            const float y = d[c].read (2.0f + ph * win) * w1 + d[c].read (2.0f + ph2 * win) * w2;
            fbz[c] = y;
            x[c] = y;
        }
        l = x[0]; r = x[1];
    }
};

struct Waveshape
{
    float dcx[2] = { 0, 0 }, dcy[2] = { 0, 0 };
    void prepare (float) {}
    void reset() { dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float g = 1.0f + p1 * 15.0f, bias = (p3 - 0.5f) * 0.8f, f = p2;
        float x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            const float v = g * x[c] + bias;
            const float y = ((1.0f - f) * std::tanh (v) + f * std::sin (1.2f * v * (1.0f + 2.0f * f)) * 0.9f) * 0.7f;
            const float o = y - dcx[c] + 0.995f * dcy[c];
            dcx[c] = y; dcy[c] = o;
            x[c] = o;
        }
        l = x[0]; r = x[1];
    }
};

struct LoFi
{
    DelayLine d[2]; Svf f[2]; Rng rng; float t = 0.0f, sr = 44100.0f;
    float quiet = 0.0f;                   // seconds since anything came in
    // the hiss and crackle are the only sound in the rack that makes itself: they stop when nothing has been played for
    // a while (longer than any echo gap), or an idle instrument would never fall silent
    static constexpr float kNoiseHold = 5.0f, kNoiseFade = 3.0f;
    void prepare (float s) { sr = s; d[0].init ((int) (0.02f * s)); d[1].init ((int) (0.02f * s)); }
    void reset() { d[0].clear(); d[1].clear(); f[0].reset(); f[1].reset(); t = 0.0f; quiet = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        t += 1.0f / sr;
        const float hz = 150.0f * std::pow (5.3f, p1), lz = 8000.0f * std::pow (0.25f, p1);
        const float wob = (std::sin (kTwoPi * 0.7f * t) + 0.5f * std::sin (kTwoPi * 2.9f * t)) * p3 * 0.002f * sr;
        float x[2] = { l, r };
        const float crackle = rng.uni() < p2 * 0.0004f ? rng.next() * 0.3f : 0.0f;
        quiet = std::fabs (l) + std::fabs (r) > 1.0e-3f ? 0.0f : std::min (quiet + 1.0f / sr, kNoiseHold + kNoiseFade);
        const float noise = quiet <= kNoiseHold ? 1.0f : 1.0f - (quiet - kNoiseHold) / kNoiseFade;
        for (int c = 0; c < 2; ++c)
        {
            d[c].write (x[c]);
            float y = d[c].read (0.006f * sr + wob);
            f[c].run (y, hz, 0.7f, sr);
            const float hp = f[c].hp;
            f[c].run (hp, lz, 0.7f, sr);
            if (noise >= 1.0f) y = f[c].lp + rng.next() * 0.02f * p2 * p2 + crackle;       // (exactly as it always was)
            else               y = f[c].lp + (rng.next() * 0.02f * p2 * p2 + crackle) * noise;
            x[c] = std::tanh (y * 1.3f);
        }
        l = x[0]; r = x[1];
    }
};

struct Transient
{
    float fast = 0.0f, slow = 0.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { fast = slow = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float sc = 0.4f + 1.2f * p3;
        const float lv = std::max (std::fabs (l), std::fabs (r));
        auto follow = [&] (float& e, float att, float rel) { const float t = lv > e ? att : rel; e += (lv - e) * (1.0f - std::exp (-1.0f / (sr * t * sc))); };
        follow (fast, 0.001f, 0.03f);
        follow (slow, 0.025f, 0.25f);
        const float ratio = fast / (slow + 1.0e-4f);
        const float a = (p1 - 0.5f) * 2.0f, s = (p2 - 0.5f) * 2.0f;
        float g = 1.0f;
        if (ratio > 1.0f) g += a * std::min (ratio - 1.0f, 2.0f) * 0.75f;
        else              g += s * std::min (1.0f - ratio, 1.0f) * 0.9f;
        g = std::clamp (g, 0.1f, 4.0f);
        l *= g; r *= g;
    }
};

struct CombRes
{
    DelayLine d[2]; OnePole lp[2]; float sr = 44100.0f;
    void prepare (float s) { sr = s; d[0].init ((int) (s / 40.0f) + 8); d[1].init ((int) (s / 40.0f) + 8); }
    void reset() { d[0].clear(); d[1].clear(); lp[0].reset(); lp[1].reset(); }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float f = 50.0f * std::pow (40.0f, p1), fb = p2 * 0.97f, cf = coefFor (800.0f * std::pow (25.0f, p3), sr);
        float x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            const float y = d[c].read (sr / f - 1.0f);
            d[c].write (std::tanh (x[c] * 0.5f + fb * lp[c].lp (y, cf)));
            x[c] = y * (1.2f - 0.5f * fb);
        }
        l = x[0]; r = x[1];
    }
};

struct Pump
{
    float g = 1.0f, sr = 44100.0f;
    void prepare (float s) { sr = s; }
    void reset() { g = 1.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx& c)
    {
        static const double q[4] = { 1.0, 0.5, 2.0, 0.25 };
        const double iv = q[std::min (3, (int) (p3 * 4.0f))];
        const float phase = (float) (c.ppq / iv - std::floor (c.ppq / iv));
        const float rel = 0.15f + 0.7f * p2, x = std::min (1.0f, phase / rel);
        const float target = 1.0f - p1 * (1.0f - x * x * (3.0f - 2.0f * x));
        g += (target - g) * (1.0f - std::exp (-1.0f / (sr * 0.0006f)));
        l *= g; r *= g;
    }
};


// EROSION (after Ableton's effect): a very short delay whose time is wobbled by band-passed noise or a sine, read
// WITHOUT interpolation, so the sound picks up gritty digital aliasing. WIDTH 0 = sine, rising = broader noise band.
struct Erosion
{
    DelayLine d[2]; Svf bp[2]; Rng rng[2]; float sr = 44100.0f, ph = 0.0f;
    void prepare (float s) { sr = s; d[0].init ((int) (s * 0.02f) + 8); d[1].init ((int) (s * 0.02f) + 8); rng[0].s = 12345u; rng[1].s = 98765u; }
    void reset() { d[0].clear(); d[1].clear(); bp[0].reset(); bp[1].reset(); ph = 0.0f; }
    void process (float& l, float& r, float p1, float p2, float p3, const Ctx&)
    {
        const float depth = p1 * sr * 0.0035f;                       // up to ~3.5 ms of wobble
        const float freq = 40.0f * std::pow (250.0f, p2);            // 40 Hz .. 10 kHz
        const float q = 0.5f + 40.0f * std::pow (1.0f - p3, 3.0f);   // narrow band at WIDTH 0, broad at WIDTH 1
        float x[2] = { l, r };
        ph += freq / sr; ph -= std::floor (ph);
        for (int c = 0; c < 2; ++c)
        {
            float mod;
            if (p3 < 0.02f) mod = std::sin (kTwoPi * (ph + 0.25f * (float) c));
            else
            {
                bp[c].run (rng[c].next(), freq, q, sr);
                // a narrow band-pass of noise is quiet, so level it by the bandwidth
                mod = std::clamp (bp[c].bp * (1.0f + 0.9f * std::sqrt (q)), -1.0f, 1.0f);
            }
            d[c].write (x[c]);
            const int back = std::max (1, (int) (depth * (1.0f + mod) + 1.0f));    // whole samples only: no interpolation
            x[c] = d[c].b[(size_t) (((d[c].pos - 1 - back) % d[c].size + d[c].size) % d[c].size)];
        }
        l = x[0]; r = x[1];
    }
};

// ---------------------------------------------------------------- one slot, and the rack
class Slot
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        chorus.prepare (sr); flanger.prepare (sr); phaser.prepare (sr); tremolo.prepare (sr); autopan.prepare (sr); reverb.prepare (sr);
        crush.prepare (sr); comp.prepare (sr); eq.prepare (sr); dj.prepare (sr); ring.prepare (sr); widener.prepare (sr);
        stutter.prepare (sr); gate.prepare (sr); tape.prepare (sr); dub.prepare (sr); pitch.prepare (sr); shape.prepare (sr);
        lofi.prepare (sr); trans.prepare (sr); comb.prepare (sr); pump.prepare (sr); erosion.prepare (sr);
        shifter.prepare (sampleRate);
        cur = OFF;
    }

    void reset() { resetType (cur); }

    void process (float& l, float& r, const FxSlotParams& p, const Ctx& c)
    {
        const int type = std::clamp (p.type, 0, (int) COUNT - 1);
        if (type != cur) { cur = type; resetType (type); smMix = 0.0f; }
        if (type == OFF) return;

        const float k = 0.004f;
        smMix += (p.mix - smMix) * k;
        s1 += (p.p1 - s1) * k; s2 += (p.p2 - s2) * k; s3 += (p.p3 - s3) * k;

        float wl = l, wr = r;
        run (type, wl, wr, c);
        const float outL = l + (wl - l) * smMix, outR = r + (wr - r) * smMix;

        // last resort: the effect has become non-finite. Clear it and let the dry signal through for this sample.
        if (! std::isfinite (outL + outR))
        {
            resetType (type);
            s1 = p.p1; s2 = p.p2; s3 = p.p3; smMix = 0.0f;
            if (! std::isfinite (l + r)) l = r = 0.0f;
            return;
        }
        l = outL;
        r = outR;
    }

private:
    void run (int type, float& l, float& r, const Ctx& c)
    {
        switch (type)
        {
            case CHORUS:    chorus.process (l, r, s1, s2, s3, c); break;
            case FLANGER:   flanger.process (l, r, s1, s2, s3, c); break;
            case PHASER:    phaser.process (l, r, s1, s2, s3, c); break;
            case TREMOLO:   tremolo.process (l, r, s1, s2, s3, c); break;
            case AUTOPAN:   autopan.process (l, r, s1, s2, s3, c); break;
            case REVERB:    reverb.process (l, r, s1, s2, s3, c); break;
            case BITCRUSH:  crush.process (l, r, s1, s2, s3, c); break;
            case COMPRESS:  comp.process (l, r, s1, s2, s3, c); break;
            case EQ:        eq.process (l, r, s1, s2, s3, c); break;
            case DJFILTER:  dj.process (l, r, s1, s2, s3, c); break;
            case RINGMOD:   ring.process (l, r, s1, s2, s3, c); break;
            case FREQSHIFT:
            {
                const float amount = std::fabs (s1 - 0.5f) * 2.0f;
                const float hz = 5.0f * std::pow (160.0f, amount) * (0.9f + 0.2f * s2);
                shifter.process (l, r, s1 >= 0.5f ? FT::SHIFT_UP : FT::SHIFT_DN, hz * 4.0f, 1.0f);
                const float cf = coefFor (1500.0f * std::pow (13.0f, s3), sr);
                l = shiftLp[0].lp (l, cf); r = shiftLp[1].lp (r, cf);
                break;
            }
            case WIDENER:   widener.process (l, r, s1, s2, s3, c); break;
            case STUTTER:   stutter.process (l, r, s1, s2, s3, c); break;
            case TRANCEGATE:gate.process (l, r, s1, s2, s3, c); break;
            case TAPE:      tape.process (l, r, s1, s2, s3, c); break;
            case DUBECHO:   dub.process (l, r, s1, s2, s3, c); break;
            case PITCH:     pitch.process (l, r, s1, s2, s3, c); break;
            case WAVESHAPE: shape.process (l, r, s1, s2, s3, c); break;
            case LOFI:      lofi.process (l, r, s1, s2, s3, c); break;
            case TRANSIENT: trans.process (l, r, s1, s2, s3, c); break;
            case COMB:      comb.process (l, r, s1, s2, s3, c); break;
            case PUMP:      pump.process (l, r, s1, s2, s3, c); break;
            case EROSION:   erosion.process (l, r, s1, s2, s3, c); break;
            default: break;
        }
    }

    void resetType (int type)
    {
        switch (type)
        {
            case CHORUS: chorus.reset(); break;      case FLANGER: flanger.reset(); break;   case PHASER: phaser.reset(); break;
            case TREMOLO: tremolo.reset(); break;    case AUTOPAN: autopan.reset(); break;   case REVERB: reverb.reset(); break;
            case BITCRUSH: crush.reset(); break;     case COMPRESS: comp.reset(); break;     case EQ: eq.reset(); break;
            case DJFILTER: dj.reset(); break;        case RINGMOD: ring.reset(); break;
            case FREQSHIFT: shifter.reset(); shiftLp[0].reset(); shiftLp[1].reset(); break;
            case WIDENER: widener.reset(); break;    case STUTTER: stutter.reset(); break;   case TRANCEGATE: gate.reset(); break;
            case TAPE: tape.reset(); break;          case DUBECHO: dub.reset(); break;       case PITCH: pitch.reset(); break;
            case WAVESHAPE: shape.reset(); break;    case LOFI: lofi.reset(); break;         case TRANSIENT: trans.reset(); break;
            case COMB: comb.reset(); break;          case PUMP: pump.reset(); break;
            case EROSION: erosion.reset(); break;
            default: break;
        }
    }

    float sr = 44100.0f, smMix = 0.0f, s1 = 0.5f, s2 = 0.5f, s3 = 0.5f;
    int cur = OFF;

    Chorus chorus; Flanger flanger; Phaser phaser; Tremolo tremolo; Autopan autopan; Reverb reverb; Bitcrush crush; Compressor comp;
    Eq3 eq; DjFilter dj; RingMod ring; Widener widener; Stutter stutter; TranceGate gate; Tape tape; DubEcho dub; PitchShift pitch;
    Waveshape shape; LoFi lofi; Transient trans; CombRes comb; Pump pump; Erosion erosion;
    FilterUnit shifter; OnePole shiftLp[2];
};

class Rack
{
public:
    void prepare (double sr) { for (auto& s : slots) s.prepare (sr); }
    void reset() { for (auto& s : slots) s.reset(); }

    void process (float& l, float& r, const FxSlotParams* params, const Ctx& c)
    {
        for (int i = 0; i < kNumFxSlots; ++i) slots[(size_t) i].process (l, r, params[i], c);
    }

private:
    std::array<Slot, kNumFxSlots> slots;
};

}} // namespace dsp::fx
