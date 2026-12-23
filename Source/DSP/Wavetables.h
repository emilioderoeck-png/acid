#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "WaveFamilies.h"

// The wavetable library: 890 single-cycle waves in 58 families (pulses, resonant saws, organs, vowels, FM, sync, folds, phase distortion,
// ring mods, bells, random spectra, plucks ...), after the four classic waves. Each wave is built once from its harmonic spectrum and stored
// as a set of band-limited tables, one per octave of pitch, so no note aliases. The pulse-width knob of an oscillator bends the phase of a
// table wave (WARP): at 50% it is the wave as it is, anywhere else it squeezes one half of the cycle.
//
// The list of families lives in WaveFamilies.h (generated, together with the names, by tools/gen_wavenames.py).

namespace wt
{
    constexpr int kRaw      = 4096;     // samples of the time-domain recipes before they are analysed
    constexpr int kMaxH     = 512;      // harmonics in the richest table
    constexpr int kMips     = 9;        // 512, 256 ... 2 harmonics
    constexpr int kFirstTable = 4;      // choice index of the first library wave (0..3 are SINE, TRI, SAW, SQR)
    constexpr double kPi    = 3.14159265358979323846;
    constexpr double kTwoPi = 6.28318530717958647692;

    enum Fam
    {
#define WT_ENUM(id, g, p, n) F_##id,
        ACID_WT_FAMILIES (WT_ENUM)
#undef WT_ENUM
        kNumFamilies
    };

    constexpr int kNumTables = 0
#define WT_SUM(id, g, p, n) + n
        ACID_WT_FAMILIES (WT_SUM)
#undef WT_SUM
        ;

    struct Family { const char* group; const char* prefix; int count; int first; };

    inline const std::array<Family, kNumFamilies>& families()
    {
        static const std::array<Family, kNumFamilies> f = []
        {
            std::array<Family, kNumFamilies> a {};
            int i = 0, first = 0;
#define WT_ROW(id, g, p, n) a[(size_t) i++] = { g, p, n, first }; first += n;
            ACID_WT_FAMILIES (WT_ROW)
#undef WT_ROW
            return a;
        }();
        return f;
    }

    inline int familyOf (int table)
    {
        const auto& f = families();
        for (int i = kNumFamilies - 1; i >= 0; --i)
            if (table >= f[(size_t) i].first) return i;
        return 0;
    }

    // "SOFT SAW 05" for the fifth wave of that family
    inline std::string name (int table)
    {
        const auto& f = families()[(size_t) familyOf (table)];
        const int k = table - f.first + 1;
        return std::string (f.prefix) + " " + (k < 10 ? "0" : "") + std::to_string (k);
    }

    constexpr int mipLen (int m) { return std::max (64, 2048 >> m); }

    // ------------------------------------------------------------------------------------------------- recipes
    using Cx = std::complex<double>;
    struct Harm { std::array<Cx, kMaxH + 1> c {}; };         // wave(p) = sum over h of Re (c[h] * e^(i 2 pi h p))

    namespace detail
    {
        inline double frac (double x) { return x - std::floor (x); }
        inline double S (double x) { return std::sin (kTwoPi * x); }
        inline double sawf (double p) { return 2.0 * frac (p) - 1.0; }
        inline double trif (double p) { p = frac (p); return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }
        inline double sqrf (double p, double d = 0.5) { return frac (p) < d ? 1.0 : -1.0; }
        inline double bend (double p, double d) { p = frac (p); return p < d ? 0.5 * p / d : 0.5 + 0.5 * (p - d) / (1.0 - d); }
        inline double fold (double x) { double y = std::fmod (x + 1.0, 4.0); if (y < 0) y += 4.0; return y < 2.0 ? y - 1.0 : 3.0 - y; }

        inline uint32_t hash (uint32_t a) { a ^= a >> 16; a *= 0x7feb352dU; a ^= a >> 15; a *= 0x846ca68bU; a ^= a >> 16; return a; }
        inline double rnd (uint32_t seed, int i) { return (double) hash (seed * 7919U + (uint32_t) i * 104729U + 12345U) / 4294967296.0; }

        inline void fft (std::vector<Cx>& a, bool inverse)
        {
            const size_t n = a.size();
            for (size_t i = 1, j = 0; i < n; ++i)
            {
                size_t bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap (a[i], a[j]);
            }
            for (size_t len = 2; len <= n; len <<= 1)
            {
                const double ang = kTwoPi / (double) len * (inverse ? 1.0 : -1.0);
                const Cx wl (std::cos (ang), std::sin (ang));
                for (size_t i = 0; i < n; i += len)
                {
                    Cx w (1.0, 0.0);
                    for (size_t j = 0; j < len / 2; ++j)
                    {
                        const Cx u = a[i + j], v = a[i + j + len / 2] * w;
                        a[i + j] = u + v;
                        a[i + j + len / 2] = u - v;
                        w *= wl;
                    }
                }
            }
        }

        // a sine of amplitude a at harmonic h (phase 0 = sine, pi/2 = cosine)
        inline void addSin (Harm& H, int h, double a, double phase = 0.0)
        {
            if (h < 1 || h > kMaxH) return;
            H.c[(size_t) h] += a * Cx (std::cos (phase - kPi / 2.0), std::sin (phase - kPi / 2.0));
        }

        // analyse a time-domain recipe
        template <typename F>
        inline void fromTime (Harm& H, F&& f)
        {
            std::vector<Cx> x ((size_t) kRaw);
            for (int i = 0; i < kRaw; ++i) x[(size_t) i] = Cx (f ((double) i / (double) kRaw), 0.0);
            fft (x, false);
            for (int h = 1; h <= kMaxH; ++h) H.c[(size_t) h] = 2.0 * x[(size_t) h] / (double) kRaw;
        }

        // ---- the 303 shapes: a curved ramp with a soft flyback, seen through a coupling capacitor
        // curve: how far the ramp bows (0 = straight). The ramp rises over `rise` of the cycle and swings back over the rest.
        inline double ramp303 (double p, double curve, double rise)
        {
            p = frac (p);
            if (p < rise) return 2.0 * (1.0 - std::exp (-curve * p / rise)) / (1.0 - std::exp (-curve)) - 1.0;
            return std::cos (kPi * (p - rise) / (1.0 - rise));
        }

        // first-order highpass (corner in harmonics of the note): tilts and leans the flats. lowpass: rounds the corners.
        inline void capacitor (Harm& H, double highpass, double lowpass)
        {
            for (int h = 1; h <= kMaxH; ++h)
            {
                const Cx s (0.0, (double) h);
                H.c[(size_t) h] *= (s / (s + highpass)) / (1.0 + s / lowpass);
            }
        }

        inline double gauss (double x, double w) { return std::exp (-(x * x) / (w * w)); }
    }

    // the recipe of one wave: family, variant k of n
    inline void makeHarmonics (int fam, int k, int n, Harm& H)
    {
        using namespace detail;
        const double t = n > 1 ? (double) k / (double) (n - 1) : 0.0;
        const uint32_t seed = (uint32_t) (fam * 1000 + k + 1);

        switch (fam)
        {
            // ----------------------------------------------------------------------------- pulse & morph
            case F_PULSE:   { const double d = 0.03 + 0.47 * t;  fromTime (H, [&] (double p) { return sqrf (p, d); }); break; }
            case F_SAWSQR:  fromTime (H, [&] (double p) { return (1 - t) * sawf (p) + t * sqrf (p); }); break;
            case F_SAWTRI:  fromTime (H, [&] (double p) { return (1 - t) * sawf (p) + t * trif (p); }); break;
            case F_SQRTRI:  fromTime (H, [&] (double p) { return (1 - t) * sqrf (p) + t * trif (p); }); break;
            case F_STAIR:   { const int L = k + 2;  fromTime (H, [&] (double p) { return std::floor (frac (p) * L) / (L - 1.0) * 2.0 - 1.0; }); break; }
            case F_TWIN:    { const double s = 0.08 + 0.035 * k;  fromTime (H, [&] (double p) { return sqrf (p, 0.25) + sqrf (p + s, 0.25); }); break; }

            // ----------------------------------------------------------------------------- soft & resonant
            case F_SOFTSAW: case F_SOFTSQR:
            {
                const double hc = 2.2 * std::pow (1.38, k);
                for (int h = 1; h <= kMaxH; ++h)
                {
                    if (fam == F_SOFTSQR && (h % 2) == 0) continue;
                    addSin (H, h, -(1.0 / h) / (1.0 + std::pow (h / hc, 4.0)));
                }
                break;
            }
            case F_RESSAW: case F_RESSQR:
            {
                const double hp = 1.5 + (fam == F_RESSAW ? 1.4 : 2.6) * k;
                for (int h = 1; h <= kMaxH; ++h)
                {
                    if (fam == F_RESSQR && (h % 2) == 0) continue;
                    const double peak = 1.0 + 7.0 * gauss (h - hp, 0.7 + 0.04 * hp);
                    addSin (H, h, -(1.0 / h) * peak / (1.0 + std::pow (h / (hp * 2.2 + 4.0), 4.0)));
                }
                break;
            }
            case F_BPSAW:
            {
                const double hp = 2.0 + 3.0 * k, w = 1.0 + 0.25 * hp;
                for (int h = 1; h <= kMaxH; ++h) addSin (H, h, -(1.0 / h) * gauss (h - hp, w));
                break;
            }

            // ----------------------------------------------------------------------------- organ & additive
            case F_DRAWBAR:
            {
                static const int bars[] = { 1, 2, 3, 4, 5, 6, 8 };
                for (int i = 0; i < 7; ++i) addSin (H, bars[i], std::floor (rnd (seed, i) * 9.0) / 8.0 + (i == 0 ? 0.4 : 0.0));
                break;
            }
            case F_ODD:     for (int h = 1; h <= kMaxH; h += 2) addSin (H, h, std::pow ((double) h, -0.25 * k)); break;
            case F_EVEN:    addSin (H, 1, 1.0); for (int h = 2; h <= kMaxH; h += 2) addSin (H, h, std::pow ((double) h, -(0.1 + 0.3 * k))); break;
            case F_BUZZ:    for (int h = 1; h <= k + 2; ++h) addSin (H, h, 1.0, kPi / 2.0); break;
            case F_COMB:    { const int step = k + 2; addSin (H, 1, 1.0); for (int h = step; h <= kMaxH; h += step) addSin (H, h, 1.0 / h * 2.0); break; }

            // ----------------------------------------------------------------------------- spectral
            case F_TILT:    for (int h = 1; h <= kMaxH; ++h) addSin (H, h, -std::pow ((double) h, -(0.25 + 0.2 * k))); break;
            case F_DISPERSE: for (int h = 1; h <= kMaxH; ++h) addSin (H, h, 1.0 / h, 0.02 * (k + 1) * h * h); break;

            // ----------------------------------------------------------------------------- vocal & wind
            case F_VOWEL: case F_CHOIR:
            {
                static const double fm[10][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 },
                                                  { 650, 1700, 2600 }, { 400, 1000, 2500 }, { 300, 1500, 2500 }, { 600, 1200, 2500 }, { 550, 1750, 2600 } };
                static const double sc[3] = { 0.55, 0.8, 1.15 };
                const int v = fam == F_VOWEL ? k / 3 : k % 6;
                const double s = fam == F_VOWEL ? sc[k % 3] : (k < 6 ? 0.8 : 1.1);
                for (int h = 1; h <= kMaxH; ++h)
                {
                    double a = 0.0;
                    for (int f = 0; f < 3; ++f)
                    {
                        const double fh = fm[v][f] * s / 100.0;
                        a += (f == 0 ? 1.0 : (f == 1 ? 0.7 : 0.35)) * gauss (h - fh, 0.6 + 0.12 * fh);
                    }
                    a = (a + (h == 1 ? 0.6 : 0.0)) / std::pow ((double) h, 0.4);
                    const double jitter = fam == F_CHOIR ? 0.6 * (rnd (seed, h) - 0.5) * 2.0 : 0.0;
                    addSin (H, h, a, jitter);
                }
                break;
            }
            case F_REED:
            {
                const double hp = 3.0 + k;
                for (int h = 1; h <= kMaxH; ++h)
                {
                    const double l = std::log2 ((double) h) - std::log2 (hp);
                    addSin (H, h, ((h & 1) ? 1.0 : 0.35) * (gauss (l, 0.8) + 0.25 / h));
                }
                break;
            }
            case F_BRASS:   for (int h = 1; h <= kMaxH; ++h) addSin (H, h, std::pow ((double) h, 0.8) * std::exp (-h / (3.0 + 0.8 * k))); break;
            case F_FLUTE:   for (int h = 1; h <= kMaxH; ++h) addSin (H, h, std::pow ((double) h, -(1.5 + 0.5 * k))); break;

            // ----------------------------------------------------------------------------- FM & sync
            case F_FM:      { const double r = 1.0 + k / 8, I = 0.5 + (k % 8) * 0.9;  fromTime (H, [&] (double p) { return std::sin (kTwoPi * p + I * S (r * p)); }); break; }
            case F_FM2:     { const double c = 1.0 + k / 8, m = 1.0 + k % 8;  fromTime (H, [&] (double p) { return std::sin (kTwoPi * c * p + 2.2 * S (m * p)); }); break; }
            case F_SYNCSAW: { const double r = 1.0 + 0.35 * k;  fromTime (H, [&] (double p) { return sawf (r * p); }); break; }
            case F_SYNCSQR: { const double r = 1.0 + 0.5 * k;   fromTime (H, [&] (double p) { return sqrf (r * p); }); break; }
            case F_SYNCSIN: { const double r = 1.25 + 0.5 * k;  fromTime (H, [&] (double p) { return S (r * p); }); break; }

            // ----------------------------------------------------------------------------- fold & drive
            case F_FOLDSIN: { const double g = 1.0 + 0.5 * k;  fromTime (H, [&] (double p) { return fold (g * S (p)); }); break; }
            case F_FOLDTRI: { const double g = 1.0 + 0.6 * k;  fromTime (H, [&] (double p) { return fold (g * trif (p)); }); break; }
            case F_FOLDSAW: { const double g = 1.0 + 0.6 * k;  fromTime (H, [&] (double p) { return fold (g * sawf (p)); }); break; }
            case F_DRIVESIN: { const double g = 1.0 + 1.2 * k; fromTime (H, [&] (double p) { return std::tanh (g * S (p)); }); break; }
            case F_DRIVESAW: { const double g = 1.0 + 1.5 * k; fromTime (H, [&] (double p) { return std::tanh (g * sawf (p)); }); break; }
            case F_POWER:   { const double e = 0.3 + 0.28 * k;  fromTime (H, [&] (double p) { const double s = S (p); return (s < 0 ? -1.0 : 1.0) * std::pow (std::fabs (s), e); }); break; }
            case F_CRUSH:   { const double L = k + 1.0;         fromTime (H, [&] (double p) { return std::round (S (p) * L) / L; }); break; }

            // ----------------------------------------------------------------------------- phase distortion
            case F_PDSIN:   { const double d = 0.04 + 0.46 * t;  fromTime (H, [&] (double p) { return S (bend (p, d)); }); break; }
            case F_PDSAW:   { const double d = 0.05 + 0.45 * t;  fromTime (H, [&] (double p) { return sawf (bend (p, d)); }); break; }
            case F_PDTRI:   { const double d = 0.06 + 0.44 * t;  fromTime (H, [&] (double p) { return trif (bend (p, d)); }); break; }
            case F_CZRES:   { const double r = k + 1.0;          fromTime (H, [&] (double p) { return (1.0 - frac (p)) * S (r * p); }); break; }

            // ----------------------------------------------------------------------------- ring & chords
            case F_RING:    { const double a = 1 + k / 6, b = a + 1 + k % 6;  fromTime (H, [&] (double p) { return S (a * p) * S (b * p); }); break; }
            case F_BEAT:    { const int m = 2 + k % 8;  const double w = k < 8 ? 0.5 : 1.0;  addSin (H, 1, 1.0); addSin (H, m, w); break; }
            case F_CHORD:
            {
                static const int sets[16][5] = { { 1, 2, 3, 0, 0 }, { 1, 2, 4, 0, 0 }, { 1, 3, 5, 0, 0 }, { 1, 2, 3, 4, 5 }, { 1, 3, 4, 0, 0 }, { 1, 4, 7, 0, 0 },
                                                 { 2, 3, 4, 5, 0 }, { 1, 5, 9, 0, 0 }, { 1, 2, 5, 8, 0 }, { 3, 4, 5, 6, 0 }, { 1, 3, 7, 0, 0 }, { 1, 2, 6, 0, 0 },
                                                 { 1, 4, 5, 6, 0 }, { 2, 5, 7, 0, 0 }, { 1, 6, 11, 0, 0 }, { 1, 3, 5, 7, 9 } };
                for (int i = 0; i < 5; ++i) if (sets[k][i] > 0) addSin (H, sets[k][i], 1.0 / std::sqrt ((double) sets[k][i]));
                break;
            }

            // ----------------------------------------------------------------------------- bells & metal
            case F_BELL:    { addSin (H, 1, 0.8); for (int j = 0; j < 12; ++j) addSin (H, 1 + (int) std::floor (rnd (seed, j) * 40.0), std::exp (-j * 0.15) * (0.5 + rnd (seed, j + 50)), rnd (seed, j + 99) * kTwoPi); break; }
            case F_METAL:   { addSin (H, 1, 0.3); for (int j = 0; j < 24; ++j) addSin (H, 8 + (int) std::floor (rnd (seed, j) * 52.0), 0.3 + rnd (seed, j + 50), rnd (seed, j + 99) * kTwoPi); break; }
            case F_GLASS:
            {
                static const int pr[] = { 1, 2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43 };
                for (int i = 0; i < k + 3 && i < 15; ++i) addSin (H, pr[i], std::pow ((double) pr[i], -0.7));
                break;
            }

            // ----------------------------------------------------------------------------- random & noise
            case F_RNDHARM: { const int num = 6 + k; for (int h = 1; h <= num; ++h) addSin (H, h, rnd (seed, h) / std::pow ((double) h, 0.7), rnd (seed, h + 400) * kTwoPi); break; }
            case F_RNDSMOOTH: { const int hc = 3 + (int) std::lround (k * 1.6); for (int h = 1; h <= hc; ++h) addSin (H, h, 0.3 + rnd (seed, h) / std::pow ((double) h, 0.3), rnd (seed, h + 400) * kTwoPi); break; }
            case F_NOISE:   { const int hc = (int) std::min (450.0, 10.0 * std::pow (1.28, k)); for (int h = 1; h <= hc; ++h) addSin (H, h, 0.5 + rnd (seed, h), rnd (seed, h + 700) * kTwoPi); break; }
            case F_SPIKES:  { const int sp = 1 + k / 4;  const double w = 0.01 * (1.0 + (k % 4) * 1.5);
                              fromTime (H, [&] (double p) { double v = 0; for (int j = 0; j < sp; ++j) { double d = std::fabs (frac (p - (double) j / sp + 0.5) - 0.5); v += gauss (d, w); } return v; }); break; }

            // ----------------------------------------------------------------------------- pluck & shapes
            case F_PLUCK:   { const double x = 1.0 / (k + 2.0);  for (int h = 1; h <= kMaxH; ++h) addSin (H, h, -(1.0 / h) * std::fabs (std::sin (kPi * h * x))); break; }
            case F_PLUCK2:  { const double x = 1.0 / (k + 2.0);  for (int h = 1; h <= kMaxH; ++h) addSin (H, h, (1.0 / ((double) h * h)) * std::fabs (std::sin (kPi * h * x)), kPi / 2.0); break; }
            case F_SPLIT:   { const double d = 0.25 + 0.15 * (k / 3);  const int shape = k % 3;
                              fromTime (H, [&] (double p) { p = frac (p); if (p < d) return S (p / d); const double q = (p - d) / (1.0 - d); return shape == 0 ? sawf (q) : (shape == 1 ? sqrf (q) : trif (q)); }); break; }
            case F_CHOP:    { const double m = k + 2.0;  fromTime (H, [&] (double p) { return S (p) * sqrf (m * p); }); break; }
            case F_CHIRP:   { const double c = 0.5 + 0.5 * k;  fromTime (H, [&] (double p) { return S (p + c * p * p); }); break; }
            case F_OCTSTACK: { const int L = 3 + k % 4;  const double r = 0.5 + 0.15 * (k / 4);
                               fromTime (H, [&] (double p) { double v = 0, a = 1; for (int j = 0; j < L; ++j) { v += a * sawf (std::pow (2.0, j) * p); a *= r; } return v; }); break; }
            case F_BITS:    { fromTime (H, [&] (double p) { return rnd (seed, (int) std::floor (frac (p) * 16.0)) * 2.0 - 1.0; }); break; }

            // ----------------------------------------------------------------------------- 303 (gentle to extreme)
            case F_ACIDSAW:
            {
                fromTime (H, [&] (double p) { return ramp303 (p, 0.4 + 2.6 * t, 0.985 - 0.07 * t); });
                capacitor (H, 0.25 + 1.0 * t, 90.0 - 50.0 * t);
                break;
            }
            case F_ACIDSQR:          // the saw pushed through a saturating shaper: uneven halves, sagging tops
            {
                const double drive = 3.5 + 9.0 * t, bias = 0.08 + 0.34 * t;
                fromTime (H, [&] (double p) { return std::tanh (drive * (ramp303 (p, 0.8 + 1.4 * t, 0.97) - bias)); });
                capacitor (H, 0.2 + 0.9 * t, 120.0 - 60.0 * t);
                break;
            }

            default: addSin (H, 1, 1.0); break;
        }
    }

    // ------------------------------------------------------------------------------------------------- the bank
    class Bank
    {
    public:
        Bank()
        {
            int off = 0;
            for (int m = 0; m < kMips; ++m) { offset[(size_t) m] = off; off += mipLen (m); }
            perTable = off;
            data.assign ((size_t) perTable * (size_t) kNumTables, 0.0f);

            for (int t = 0; t < kNumTables; ++t) build (t);
        }

        // One sample of table wave t at phase p (0..1), with phase increment dt per sample and warp pw (0.5 = none)
        float read (int t, float p, float dt, float pw) const
        {
            t = std::clamp (t, 0, kNumTables - 1);
            float dEff = dt;
            if (std::fabs (pw - 0.5f) > 0.002f)
            {
                pw = std::clamp (pw, 0.02f, 0.98f);
                dEff = dt * 0.5f / std::min (pw, 1.0f - pw);                    // the squeezed half runs faster: pick a table for that
                p = p < pw ? 0.5f * p / pw : 0.5f + 0.5f * (p - pw) / (1.0f - pw);
            }

            int m = 0;
            while (m < kMips - 1 && dEff > 0.5f / (float) (kMaxH >> m)) ++m;

            const float* tb = data.data() + (size_t) t * (size_t) perTable + offset[(size_t) m];
            const int len = mipLen (m), mask = len - 1;
            const float x = p * (float) len;
            const int   ix = (int) x;
            const float f = x - (float) ix;
            const int   i = ix & mask;

            const float y0 = tb[(i - 1) & mask], y1 = tb[i], y2 = tb[(i + 1) & mask], y3 = tb[(i + 2) & mask];
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        }

        const float* table (int t, int mip) const { return data.data() + (size_t) t * (size_t) perTable + offset[(size_t) mip]; }

    private:
        void build (int t)
        {
            const int fam = familyOf (t);
            const auto& fm = families()[(size_t) fam];
            auto H = std::make_unique<Harm>();
            makeHarmonics (fam, t - fm.first, fm.count, *H);

            std::vector<Cx> z;
            for (int m = 0; m < kMips; ++m)
            {
                const int L = kMaxH >> m, len = mipLen (m);
                z.assign ((size_t) len, Cx (0.0, 0.0));
                for (int h = 1; h <= L; ++h)
                {
                    const double edge = 0.85 * L;
                    const double w = h > edge ? 0.5 * (1.0 + std::cos (kPi * (h - edge) / (L - edge))) : 1.0;     // soft top edge: less ringing
                    const Cx v = H->c[(size_t) h] * (0.5 * w);
                    z[(size_t) h] = v;
                    z[(size_t) (len - h)] = std::conj (v);
                }
                detail::fft (z, true);
                float* out = data.data() + (size_t) t * (size_t) perTable + offset[(size_t) m];
                for (int i = 0; i < len; ++i) out[i] = (float) z[(size_t) i].real();
            }

            // loudness: about the level of a saw, but never past a peak of 1.2
            float* o0 = data.data() + (size_t) t * (size_t) perTable + offset[0];
            double sq = 0.0, pk = 1.0e-9;
            for (int i = 0; i < mipLen (0); ++i) { sq += (double) o0[i] * o0[i]; pk = std::max (pk, (double) std::fabs (o0[i])); }
            const double rms = std::sqrt (sq / mipLen (0));
            double g = rms > 1.0e-9 ? 0.577 / rms : 1.0;
            g = std::min (g, 1.2 / pk);
            for (int m = 0; m < kMips; ++m)
            {
                float* out = data.data() + (size_t) t * (size_t) perTable + offset[(size_t) m];
                for (int i = 0; i < mipLen (m); ++i) out[i] = (float) (out[i] * g);
            }
        }

        std::array<int, kMips> offset {};
        int perTable = 0;
        std::vector<float> data;
    };

    // built on first use (about half a second): the plugin calls prepare() when it is created so the audio thread never has to
    inline const Bank& bank() { static const Bank b; return b; }
    inline void prepare() { (void) bank(); }
}
