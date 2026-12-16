// Offline tests for the effects rack. Build: g++ -std=c++17 -O2 -I../Source/DSP test_fx.cpp
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <cstring>
#include "Fx.h"
#include "SpecCommon.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (cond) std::printf ("ok:   " __VA_ARGS__), std::printf ("\n"); else { ++failures; std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

constexpr float SR = 44100.0f;

struct Result { std::vector<float> l, r; };

// run one slot over `n` samples; input(i, l, r)
static Result run (int type, float mix, float p1, float p2, float p3, int n, const std::function<void(int, float&, float&)>& in, double bpm = 120.0)
{
    dsp::fx::Slot slot;
    slot.prepare (SR);
    FxSlotParams p { type, mix, p1, p2, p3 };
    Result out; out.l.resize ((size_t) n); out.r.resize ((size_t) n);
    dsp::fx::Ctx c; c.sr = SR; c.qps = bpm / 60.0;
    // let the smoothers settle on the target values before measuring
    for (int i = 0; i < n; ++i)
    {
        c.ppq = (double) i / SR * c.qps;
        float l = 0, r = 0; in (i, l, r);
        slot.process (l, r, p, c);
        out.l[(size_t) i] = l; out.r[(size_t) i] = r;
    }
    return out;
}

static double rms (const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += v[(size_t) i] * v[(size_t) i]; return std::sqrt (s / std::max (1, b - a)); }
static double peak (const std::vector<float>& v) { double p = 0; for (float x : v) p = std::max (p, (double) std::fabs (x)); return p; }
static bool finite (const std::vector<float>& v) { for (float x : v) if (! std::isfinite (x)) return false; return true; }

// rough dominant frequency of a mono buffer via zero crossings
static double zcHz (const std::vector<float>& v, int a, int b) { int z = 0; for (int i = a + 1; i < b; ++i) if ((v[(size_t) i] > 0) != (v[(size_t) i - 1] > 0)) ++z; return z / (2.0 * (b - a) / SR); }

// one-bin DFT magnitude
static double mag (const std::vector<float>& v, int a, int b, double hz)
{
    double re = 0, im = 0;
    for (int i = a; i < b; ++i) { const double ph = 2.0 * 3.14159265358979 * hz * i / SR; re += v[(size_t) i] * std::cos (ph); im += v[(size_t) i] * std::sin (ph); }
    return std::sqrt (re * re + im * im) / (b - a);
}

int main()
{
    const int N = (int) (SR * 1.5f);
    dsp::fx::Rng noise;
    auto noiseIn = [&] (int, float& l, float& r) { l = noise.next() * 0.3f; r = noise.next() * 0.3f; };
    auto sineIn  = [] (int i, float& l, float& r) { l = r = 0.5f * std::sin (6.2831853f * 220.0f * i / SR); };
    auto kickIn  = [] (int i, float& l, float& r)      // a decaying 60 Hz thump on every quarter note at 120 bpm
    { const int p = i % 22050; const float t = p / SR; l = r = 0.9f * std::sin (6.2831853f * 60.0f * t) * std::exp (-t * 12.0f); };

    // --- 1. every effect, several settings: finite, bounded, and (at mix 1) not silent on noise
    const float settings[5][3] = { { 0.5f, 0.5f, 0.5f }, { 0, 0, 0 }, { 1, 1, 1 }, { 0.2f, 0.9f, 0.7f }, { 0.8f, 0.1f, 0.3f } };
    for (int t = 1; t < dsp::fx::COUNT; ++t)
    {
        bool fin = true, bounded = true, audible = true; double worst = 0;
        for (const auto& s : settings)
        {
            auto o = run (t, 1.0f, s[0], s[1], s[2], N, noiseIn);
            fin = fin && finite (o.l) && finite (o.r);
            const double pk = std::max (peak (o.l), peak (o.r)); worst = std::max (worst, pk);
            bounded = bounded && pk < 6.0;
            if (rms (o.l, N / 2, N) < 1.0e-4 && rms (o.r, N / 2, N) < 1.0e-4) audible = false;
        }
        CHECK (fin && bounded, "effect %2d finite and bounded (worst peak %.2f)", t, worst);
        if (t != dsp::fx::STUTTER && t != dsp::fx::TRANCEGATE) CHECK (audible, "effect %2d is audible at full mix", t);
    }

    // --- 2. OFF and mix 0 leave the signal alone
    {
        auto o = run (dsp::fx::OFF, 1.0f, 0.5f, 0.5f, 0.5f, 4000, sineIn);
        auto ref = run (dsp::fx::OFF, 1.0f, 0.5f, 0.5f, 0.5f, 4000, sineIn);
        CHECK (o.l == ref.l && std::fabs (rms (o.l, 0, 4000) - 0.3535) < 0.01, "OFF passes the input through unchanged");
        auto z = run (dsp::fx::CHORUS, 0.0f, 0.5f, 0.5f, 0.5f, 20000, sineIn);
        CHECK (std::fabs (rms (z.l, 10000, 20000) - 0.3535) < 0.01, "mix 0 leaves the dry signal alone");
    }

    // --- 3. specific behaviours
    {   // reverb: a click rings on after the input stops, then dies away
        auto click = [] (int i, float& l, float& r) { l = r = i == 0 ? 1.0f : 0.0f; };
        auto big = run (dsp::fx::REVERB, 1.0f, 1.0f, 0.3f, 1.0f, (int) (SR * 4), click);
        auto small = run (dsp::fx::REVERB, 1.0f, 0.1f, 0.3f, 1.0f, (int) (SR * 4), click);
        const double earlyBig = rms (big.l, 4410, 22050), lateBig = rms (big.l, (int) (SR * 3), (int) (SR * 4));
        const double lateSmall = rms (small.l, (int) (SR * 3), (int) (SR * 4));
        std::printf ("      reverb tail: early %.4f, late (big) %.5f, late (small) %.6f\n", earlyBig, lateBig, lateSmall);
        CHECK (earlyBig > 1.0e-3, "reverb produces a tail");
        CHECK (lateBig > lateSmall * 3.0, "bigger SIZE rings longer");
        CHECK (peak (big.l) < 3.0, "reverb impulse stays bounded");
    }
    {   // compressor: loud input comes out relatively quieter than quiet input
        auto loud = run (dsp::fx::COMPRESS, 1.0f, 0.6f, 0.8f, 0.3f, N, [] (int i, float& l, float& r) { l = r = 0.8f * std::sin (6.2831853f * 220.0f * i / SR); });
        auto quiet = run (dsp::fx::COMPRESS, 1.0f, 0.6f, 0.8f, 0.3f, N, [] (int i, float& l, float& r) { l = r = 0.08f * std::sin (6.2831853f * 220.0f * i / SR); });
        const double ratioIn = 10.0, ratioOut = rms (loud.l, N / 2, N) / rms (quiet.l, N / 2, N);
        CHECK (ratioOut < ratioIn * 0.7, "compressor narrows the dynamic range (10:1 in, %.1f:1 out)", ratioOut);
    }
    {   // EQ: low boost raises a 60 Hz tone, low cut lowers it
        auto tone60 = [] (int i, float& l, float& r) { l = r = 0.3f * std::sin (6.2831853f * 60.0f * i / SR); };
        auto up = run (dsp::fx::EQ, 1.0f, 1.0f, 0.5f, 0.5f, N, tone60), dn = run (dsp::fx::EQ, 1.0f, 0.0f, 0.5f, 0.5f, N, tone60), flat = run (dsp::fx::EQ, 1.0f, 0.5f, 0.5f, 0.5f, N, tone60);
        CHECK (rms (up.l, N / 2, N) > rms (flat.l, N / 2, N) * 2.0 && rms (dn.l, N / 2, N) < rms (flat.l, N / 2, N) * 0.5, "EQ low band boosts and cuts");
        CHECK (std::fabs (rms (flat.l, N / 2, N) / (0.3 * 0.7071) - 1.0) < 0.1, "EQ at centre is flat");
    }
    {   // DJ filter: low sweep removes highs, high sweep removes lows, centre passes
        auto hi = [] (int i, float& l, float& r) { l = r = 0.3f * std::sin (6.2831853f * 8000.0f * i / SR); };
        auto lo = [] (int i, float& l, float& r) { l = r = 0.3f * std::sin (6.2831853f * 80.0f * i / SR); };
        auto a = run (dsp::fx::DJFILTER, 1.0f, 0.1f, 0.1f, 0.0f, N, hi), b = run (dsp::fx::DJFILTER, 1.0f, 0.9f, 0.1f, 0.0f, N, lo), c = run (dsp::fx::DJFILTER, 1.0f, 0.5f, 0.1f, 0.0f, N, hi);
        CHECK (rms (a.l, N / 2, N) < 0.03, "DJ filter low sweep removes highs");
        CHECK (rms (b.l, N / 2, N) < 0.03, "DJ filter high sweep removes lows");
        CHECK (rms (c.l, N / 2, N) > 0.15, "DJ filter centre passes the signal");
    }
    {   // pitch shifter: +12 semitones doubles the frequency, -12 halves it
        auto up = run (dsp::fx::PITCH, 1.0f, 1.0f, 0.5f, 0.0f, N, sineIn), dn = run (dsp::fx::PITCH, 1.0f, 0.0f, 0.5f, 0.0f, N, sineIn);
        std::printf ("      pitch: +12 -> %.0f Hz, -12 -> %.0f Hz (input 220)\n", zcHz (up.l, N / 2, N), zcHz (dn.l, N / 2, N));
        const double fu = zcHz (up.l, N / 2, N), fd = zcHz (dn.l, N / 2, N);
        CHECK (std::fabs (fu - 440.0) < 40.0, "pitch shift +12 gives an octave up");
        CHECK (std::fabs (fd - 110.0) < 20.0, "pitch shift -12 gives an octave down");
    }
    {   // frequency shifter moves a 1 kHz tone up and down
        auto up = run (dsp::fx::FREQSHIFT, 1.0f, 0.85f, 0.5f, 1.0f, N, [] (int i, float& l, float& r) { l = r = 0.4f * std::sin (6.2831853f * 1000.0f * i / SR); });
        auto dn = run (dsp::fx::FREQSHIFT, 1.0f, 0.15f, 0.5f, 1.0f, N, [] (int i, float& l, float& r) { l = r = 0.4f * std::sin (6.2831853f * 1000.0f * i / SR); });
        const double s = 5.0 * std::pow (160.0, 0.7);
        CHECK (mag (up.l, N / 2, N, 1000.0 + s) > mag (up.l, N / 2, N, 1000.0 - s) * 2.0, "frequency shifter moves up (shift %.0f Hz)", s);
        CHECK (mag (dn.l, N / 2, N, 1000.0 - s) > mag (dn.l, N / 2, N, 1000.0 + s) * 2.0, "frequency shifter moves down");
    }
    {   // ring modulator: a 1 kHz tone through a 300 Hz carrier gives sum and difference tones
        const float p1 = std::log (300.0f / 20.0f) / std::log (200.0f);
        auto o = run (dsp::fx::RINGMOD, 1.0f, p1, 0.0f, 1.0f, N, [] (int i, float& l, float& r) { l = r = 0.4f * std::sin (6.2831853f * 1000.0f * i / SR); });
        CHECK (mag (o.l, N / 2, N, 1300.0) > mag (o.l, N / 2, N, 1000.0) * 3.0 && mag (o.l, N / 2, N, 700.0) > mag (o.l, N / 2, N, 1000.0) * 3.0, "ring mod makes sum and difference tones");
    }
    {   // trance gate: steady tone is chopped into on and off steps
        auto o = run (dsp::fx::TRANCEGATE, 1.0f, 0.0f, 1.0f, 0.0f, (int) (SR * 2), sineIn);
        int quiet = 0, loud = 0;
        for (int w = 0; w + 1024 < (int) (SR * 2); w += 1024) (rms (o.l, w, w + 1024) < 0.05 ? quiet : loud)++;
        CHECK (quiet > 10 && loud > 10, "trance gate chops the tone (%d loud / %d silent windows)", loud, quiet);
    }
    {   // pump: the level dips right after each beat and recovers before the next
        auto o = run (dsp::fx::PUMP, 1.0f, 1.0f, 0.5f, 0.0f, (int) (SR * 2), sineIn);
        const double dip = rms (o.l, 22050 + 200, 22050 + 1200), rec = rms (o.l, 22050 + 16000, 22050 + 17000);
        CHECK (dip < rec * 0.4, "pump ducks after the beat and recovers (%.3f -> %.3f)", dip, rec);
    }
    {   // erosion: amount 0 is a clean (almost) pass-through, more amount adds aliasing grit
        auto clean = run (dsp::fx::EROSION, 1.0f, 0.0f, 0.5f, 0.5f, (int) (SR * 1), sineIn);
        auto dirty = run (dsp::fx::EROSION, 1.0f, 0.8f, 0.6f, 0.4f, (int) (SR * 1), sineIn);
        auto sine  = run (dsp::fx::EROSION, 1.0f, 0.8f, 0.4f, 0.0f, (int) (SR * 1), sineIn);
        // distortion measure: energy of the first difference relative to the signal (high for gritty output)
        auto grit = [] (const std::vector<float>& v) { double d = 0, e = 1e-9; for (size_t i = 3000; i + 1 < v.size(); ++i) { const double x = v[i + 1] - 2 * v[i] + (i ? v[i - 1] : 0); d += x * x; e += v[i] * v[i]; } return d / e; };
        bool fin = true; for (float x : dirty.l) fin = fin && std::isfinite (x);
        CHECK (fin && rms (dirty.l, 3000, (int) SR) > 0.05, "erosion stays finite and audible");
        CHECK (grit (dirty.l) > grit (clean.l) * 5.0 && grit (sine.l) > grit (clean.l) * 3.0, "erosion adds grit (noise %.3f, sine %.3f, clean %.4f)", grit (dirty.l), grit (sine.l), grit (clean.l));
    }
    {   // dub echo: a click comes back one beat later at 120 bpm (22050 samples) with feedback
        auto click = [] (int i, float& l, float& r) { l = r = i == 100 ? 1.0f : 0.0f; };
        auto o = run (dsp::fx::DUBECHO, 1.0f, 0.55f, 0.6f, 1.0f, (int) (SR * 3), click);      // zone 3 = one quarter note
        int best = 0; double bv = 0;
        for (int i = 5000; i < 40000; ++i) { const double v = std::fabs (o.l[(size_t) i]) + std::fabs (o.r[(size_t) i]); if (v > bv) { bv = v; best = i; } }
        std::printf ("      dub echo: first echo at %d samples (expected about 22150), level %.3f\n", best, bv);
        CHECK (std::abs (best - 22150) < 1500 && bv > 0.05, "dub echo repeats on the beat");
    }
    {   // stutter: with chance 1 the output is periodic on a repeat length
        auto o = run (dsp::fx::STUTTER, 1.0f, 0.5f, 1.0f, 0.0f, (int) (SR * 3), noiseIn);
        // after the first quarter note the same chunk repeats every 1/16 note = 5512 samples
        double diff = 0, ref = 0;
        for (int i = 30000; i < 33000; ++i) { diff += std::fabs (o.l[(size_t) i] - o.l[(size_t) i + 5512]); ref += std::fabs (o.l[(size_t) i]); }
        CHECK (ref > 1.0 && diff / ref < 0.05, "stutter repeats a slice (difference %.3f)", diff / std::max (ref, 1e-9));
    }
    {   // transient shaper: attack up makes a kick's first beat louder relative to its tail
        auto flat = run (dsp::fx::TRANSIENT, 1.0f, 0.5f, 0.5f, 0.5f, (int) (SR * 1), kickIn);
        auto att  = run (dsp::fx::TRANSIENT, 1.0f, 1.0f, 0.5f, 0.5f, (int) (SR * 1), kickIn);
        CHECK (peak (att.l) > peak (flat.l) * 1.15, "transient shaper boosts the attack (%.2f vs %.2f)", peak (att.l), peak (flat.l));
    }
    {   // widener: width 0 collapses to mono, width 1 (p=0.5) keeps stereo
        auto st = [] (int i, float& l, float& r) { l = 0.4f * std::sin (6.2831853f * 500.0f * i / SR); r = 0.4f * std::sin (6.2831853f * 700.0f * i / SR); };
        auto mono = run (dsp::fx::WIDENER, 1.0f, 0.0f, 0.0f, 0.0f, N, st);
        double d = 0; for (int i = N / 2; i < N; ++i) d += std::fabs (mono.l[(size_t) i] - mono.r[(size_t) i]);
        CHECK (d / (N / 2) < 1.0e-3, "widener at width 0 is mono");
    }
    {   // bitcrush: fewer bits adds distortion (output no longer a clean sine)
        auto clean = run (dsp::fx::BITCRUSH, 1.0f, 0.0f, 0.0f, 1.0f, N, sineIn), crushed = run (dsp::fx::BITCRUSH, 1.0f, 0.9f, 0.0f, 1.0f, N, sineIn);
        auto thd = [&] (const Result& o) { const double f = mag (o.l, N / 2, N, 220.0); double e = 0; for (int i = N / 2; i < N; ++i) e += o.l[(size_t) i] * o.l[(size_t) i]; e /= (N / 2); return std::sqrt (std::max (0.0, e - 2.0 * f * f)) / (std::sqrt (2.0) * f); };
        CHECK (thd (crushed) > thd (clean) * 5.0, "bitcrush adds distortion (%.3f vs %.3f)", thd (crushed), thd (clean));
    }

    // --- 4. switching the type while running stays clean, and the rack works as a whole
    {
        dsp::fx::Rack rack; rack.prepare (SR);
        FxSlotParams fx[kNumFxSlots] = {};
        bool fin = true; double worst = 0;
        dsp::fx::Ctx c; c.sr = SR; c.qps = 2.0;
        for (int i = 0; i < (int) (SR * 8); ++i)
        {
            if (i % 11025 == 0) for (int k = 0; k < kNumFxSlots; ++k) { fx[k].type = (i / 11025 * 3 + k * 5) % dsp::fx::COUNT; fx[k].mix = 0.7f; fx[k].p1 = 0.2f + 0.1f * k; fx[k].p2 = 0.8f - 0.1f * k; fx[k].p3 = 0.5f; }
            c.ppq = (double) i / SR * c.qps;
            float l = 0.3f * std::sin (i * 0.05f) + noise.next() * 0.1f, r = l;
            rack.process (l, r, fx, c);
            fin = fin && std::isfinite (l) && std::isfinite (r); worst = std::max (worst, (double) std::max (std::fabs (l), std::fabs (r)));
        }
        CHECK (fin && worst < 10.0, "four-slot rack with constantly changing types stays finite (worst %.2f)", worst);
    }
    CHECK (std::strlen (dsp::fx::paramLabel (dsp::fx::REVERB, 0)) > 0 && countChoices ("OFF|CHORUS|FLANGER|PHASER|TREMOLO|AUTOPAN|REVERB|BITCRUSH|COMPRESS|EQ|DJ FILTER|RINGMOD|FREQ SHIFT|WIDENER|STUTTER|TRANCE GATE|TAPE|DUB ECHO|PITCH|WAVESHAPE|LO-FI|TRANSIENT|COMB|PUMP|EROSION") == dsp::fx::COUNT,
           "effect list in ParamSpec has %d names, matching the engine", dsp::fx::COUNT);

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
