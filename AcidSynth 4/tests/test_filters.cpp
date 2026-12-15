// Offline tests for the filter library (no JUCE needed):
//   g++ -std=c++17 -O2 -Wall -Wextra -I../Source/DSP test_filters.cpp -o test_filters && ./test_filters
#include <cmath>
#include <complex>
#include <cstdio>
#include <random>
#include <string>
#include <vector>
#include "Filters.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

static const float SR = 48000.0f;
static const char* kNames[] = { "LP18","LP24","BP","HP","LP12","LP36","LP MS20","LP6","HP12","HP24","BP12","BP24","NOTCH","NOTCH 2","PEAK",
                                "LSHELF","HSHELF","DJ","PHASER 4","PHASER 8","COMB +","COMB -","FLANGE +","FLANGE -","STRING","VOWEL","RINGMOD",
                                "SCREAM","SHIFT +","SHIFT -" };

// ---- small FFT for power spectra
static void fft (std::vector<std::complex<float>>& a)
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
        const float ang = -2.0f * 3.14159265f / (float) len;
        const std::complex<float> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<float> w (1.0f, 0.0f);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
            }
        }
    }
}

// averaged power spectrum (Welch, Hann window), N = 4096
static std::vector<float> psd (const std::vector<float>& x, size_t from)
{
    const size_t N = 4096;
    std::vector<float> acc (N / 2 + 1, 0.0f);
    int count = 0;
    for (size_t pos = from; pos + N <= x.size(); pos += N / 2, ++count)
    {
        std::vector<std::complex<float>> a (N);
        for (size_t i = 0; i < N; ++i) a[i] = x[pos + i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N));
        fft (a);
        for (size_t i = 0; i <= N / 2; ++i) acc[i] += std::norm (a[i]);
    }
    for (auto& v : acc) v /= (float) std::max (count, 1);
    return acc;
}
static float binOf (float f) { return f / SR * 4096.0f; }
static float powerAt (const std::vector<float>& p, float f, int width = 2)
{
    const int c = (int) std::lround (binOf (f));
    float s = 0; int n = 0;
    for (int i = std::max (1, c - width); i <= std::min ((int) p.size() - 1, c + width); ++i) { s += p[(size_t) i]; ++n; }
    return s / (float) std::max (n, 1);
}
static float db (float x) { return 10.0f * std::log10 (std::max (x, 1.0e-20f)); }

static std::vector<float> whiteNoise (size_t n, unsigned seed = 7)
{
    std::mt19937 g (seed); std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    std::vector<float> v (n); for (auto& x : v) x = d (g); return v;
}

struct Run { std::vector<float> l, r; };

static Run run (int type, float fc, float res, const std::vector<float>& input)
{
    dsp::FilterUnit u; u.prepare (SR);
    Run o; o.l.resize (input.size()); o.r.resize (input.size());
    for (size_t i = 0; i < input.size(); ++i) { float l = input[i], r = input[i]; u.process (l, r, type, fc, res); o.l[i] = l; o.r[i] = r; }
    return o;
}

int main()
{
    // ---------------------------------------------------------------- stability for every type
    {
        bool allOk = true;
        for (int t = 0; t < dsp::FT::COUNT; ++t)
        {
            float worst = 0.0f; bool finite = true;
            for (float res : { 0.0f, 0.5f, 1.0f })
                for (float fc : { 20.0f, 150.0f, 1500.0f, 9000.0f, 21000.0f })
                {
                    auto in = whiteNoise (SR); for (auto& x : in) x *= 2.0f;        // +/-1 hot noise
                    auto o = run (t, fc, res, in);
                    for (size_t i = 0; i < o.l.size(); ++i)
                    {
                        if (! std::isfinite (o.l[i]) || ! std::isfinite (o.r[i])) finite = false;
                        worst = std::max ({ worst, std::fabs (o.l[i]), std::fabs (o.r[i]) });
                    }
                }
            // fast random cutoff modulation (the filter envelope and LFOs do this per sample)
            {
                dsp::FilterUnit u; u.prepare (SR); std::mt19937 g (3); std::uniform_real_distribution<float> d (-1, 1);
                for (int i = 0; i < 96000; ++i)
                {
                    float l = d (g) * 0.5f, r = l; const float fc = 20.0f * std::pow (800.0f, 0.5f + 0.5f * d (g));
                    u.process (l, r, t, fc, 0.9f);
                    if (! std::isfinite (l) || ! std::isfinite (r)) finite = false;
                    worst = std::max ({ worst, std::fabs (l), std::fabs (r) });
                }
            }
            const bool ok = finite && worst < 40.0f;
            if (! ok) std::printf ("   %s: finite %d, worst %.1f\n", kNames[t], finite, worst);
            allOk = allOk && ok;
        }
        CHECK (allOk, "all 30 filter types are stable at every cutoff/resonance, even with per-sample cutoff jumps");
    }

    // ---------------------------------------------------------------- measured response vs the display model
    {
        const int linearTypes[] = { dsp::FT::LP12, dsp::FT::LP36, dsp::FT::HP12, dsp::FT::HP24, dsp::FT::BP12, dsp::FT::BP24, dsp::FT::NOTCH, dsp::FT::NOTCH2,
                                    dsp::FT::PEAK, dsp::FT::LSHELF, dsp::FT::HSHELF, dsp::FT::DJ, dsp::FT::PHASER4, dsp::FT::PHASER8, dsp::FT::COMB_P,
                                    dsp::FT::COMB_N, dsp::FT::VOWEL, dsp::FT::LP6 };
        auto in = whiteNoise ((size_t) SR * 4);
        const auto inPsd = psd (in, 8192);
        for (int t : linearTypes)
        {
            const float fc = (t == dsp::FT::COMB_P || t == dsp::FT::COMB_N) ? 400.0f : 1200.0f;
            const float res = (t == dsp::FT::VOWEL) ? 0.5f : 0.5f;
            const auto outPsd = psd (run (t, fc, res, in).l, 8192);
            double err = 0, worst = 0; int n = 0;
            for (float f = 120.0f; f < 12000.0f; f *= 1.09f)
            {
                const float model = dsp::filterResponse (t, f, fc, res, SR);
                const float meas = std::sqrt (powerAt (outPsd, f) / powerAt (inPsd, f));
                const bool narrow = (t == dsp::FT::PHASER4 || t == dsp::FT::PHASER8 || t == dsp::FT::COMB_P || t == dsp::FT::COMB_N);
                if (model < (narrow ? 0.3f : 0.05f)) continue;          // skip deep nulls, a spectrum average smears them
                const double e = std::fabs (20.0 * std::log10 (meas / model));
                err += e; worst = std::max (worst, e); ++n;
            }
            err /= std::max (n, 1);
            std::printf ("   response %-8s mean error %.2f dB, worst %.2f dB\n", kNames[t], err, worst);
            const bool ok = err < 1.5 && worst < 6.0;
            CHECK (ok, (std::string ("display response matches the real filter: ") + kNames[t]).c_str());
        }
    }

    // ---------------------------------------------------------------- character checks
    {
        auto in = whiteNoise ((size_t) SR * 4);
        const auto inPsd = psd (in, 8192);
        auto rel = [&] (int t, float fc, float res, float f) { auto p = psd (run (t, fc, res, in).l, 8192); return db (powerAt (p, f, 1) / powerAt (inPsd, f, 1)); };

        CHECK (rel (dsp::FT::NOTCH, 1000, 0.5f, 1000) < -15.0f, "NOTCH removes the cutoff frequency");
        CHECK (rel (dsp::FT::NOTCH2, 1000, 0.8f, 800) < -12.0f && rel (dsp::FT::NOTCH2, 1000, 0.8f, 1250) < -12.0f, "NOTCH 2 cuts either side of the cutoff");
        CHECK (rel (dsp::FT::PEAK, 1000, 1.0f, 1000) > 8.0f, "PEAK boosts around the cutoff");
        CHECK (rel (dsp::FT::LSHELF, 1000, 1.0f, 150) > 6.0f && rel (dsp::FT::LSHELF, 1000, 0.0f, 150) < -6.0f, "LSHELF boosts or cuts the lows with resonance");
        CHECK (rel (dsp::FT::HSHELF, 1000, 1.0f, 8000) > 6.0f && rel (dsp::FT::HSHELF, 1000, 0.0f, 8000) < -6.0f, "HSHELF boosts or cuts the highs with resonance");
        CHECK (rel (dsp::FT::LP36, 1000, 0.3f, 8000) < rel (dsp::FT::LP12, 1000, 0.3f, 8000) - 15.0f, "LP36 is steeper than LP12");
        CHECK (rel (dsp::FT::DJ, 300, 0.3f, 3000) > rel (dsp::FT::DJ, 300, 0.3f, 100) + 3.0f || rel (dsp::FT::DJ, 300, 0.3f, 100) < 0.0f, "DJ low half acts as a low-pass");
        CHECK (rel (dsp::FT::DJ, 6000, 0.3f, 100) < -20.0f, "DJ high half acts as a high-pass");

        // comb: peaks at multiples of the cutoff, valleys between
        {
            auto p = psd (run (dsp::FT::COMB_P, 500, 0.9f, in).l, 8192);
            const float peak = powerAt (p, 1000, 1), valley = powerAt (p, 750, 1);
            std::printf ("   comb +: peak/valley %.1f dB\n", db (peak / valley));
            CHECK (db (peak / valley) > 12.0f, "COMB + has peaks at multiples of the cutoff");
            auto q = psd (run (dsp::FT::COMB_N, 500, 0.9f, in).l, 8192);
            CHECK (db (powerAt (q, 750, 1) / powerAt (q, 500, 1)) > 12.0f, "COMB - has valleys at multiples of the cutoff (hollow, odd harmonics)");
        }

        // phaser: notches exist and move with the cutoff
        {
            auto p = psd (run (dsp::FT::PHASER4, 1000, 0.5f, in).l, 8192);
            float lo = 1e9f;
            for (float f = 150; f < 10000; f *= 1.07f) lo = std::min (lo, powerAt (p, f) / powerAt (inPsd, f));
            CHECK (db (lo) < -6.0f, "PHASER has notches");
        }

        // vowel: low cutoff = A (first formant near 800 Hz), high cutoff = U (first formant near 325 Hz)
        {
            auto a = psd (run (dsp::FT::VOWEL, 100, 0.6f, in).l, 8192);
            auto u = psd (run (dsp::FT::VOWEL, 7000, 0.6f, in).l, 8192);
            CHECK (powerAt (a, 800) > powerAt (a, 330) * 2.0f, "VOWEL at the bottom of the range is an A (formant near 800 Hz)");
            CHECK (powerAt (u, 330) > powerAt (u, 800) * 2.0f, "VOWEL at the top of the range is a U (formant near 330 Hz)");
        }
    }

    // ---------------------------------------------------------------- ring modulator and frequency shifter on a sine
    {
        std::vector<float> sine ((size_t) SR * 2);
        for (size_t i = 0; i < sine.size(); ++i) sine[i] = 0.5f * std::sin (6.2831853f * 1000.0f * (float) i / SR);

        auto ring = psd (run (dsp::FT::RINGMOD, 300, 1.0f, sine).l, 8192);
        std::printf ("   ringmod: 700 %.1f dB, 1000 %.1f dB, 1300 %.1f dB\n", db (powerAt (ring, 700, 1)), db (powerAt (ring, 1000, 1)), db (powerAt (ring, 1300, 1)));
        CHECK (powerAt (ring, 700, 1) > powerAt (ring, 1000, 1) * 100.0f && powerAt (ring, 1300, 1) > powerAt (ring, 1000, 1) * 100.0f, "RINGMOD replaces a 1 kHz sine with sidebands at 700 and 1300 Hz");

        // SHIFT: shift amount = cutoff * 0.25  ->  fc 1200 shifts by 300 Hz
        auto up = psd (run (dsp::FT::SHIFT_UP, 1200, 1.0f, sine).l, 8192);
        auto dn = psd (run (dsp::FT::SHIFT_DN, 1200, 1.0f, sine).l, 8192);
        std::printf ("   shift up: 700 %.1f, 1300 %.1f dB | shift down: 700 %.1f, 1300 %.1f dB\n", db (powerAt (up, 700, 1)), db (powerAt (up, 1300, 1)), db (powerAt (dn, 700, 1)), db (powerAt (dn, 1300, 1)));
        CHECK (powerAt (up, 1300, 1) > powerAt (up, 700, 1) * 30.0f, "SHIFT + moves a 1 kHz sine up (to 1300 Hz) and rejects the image");
        CHECK (powerAt (dn, 700, 1) > powerAt (dn, 1300, 1) * 30.0f, "SHIFT - moves a 1 kHz sine down (to 700 Hz) and rejects the image");
    }

    // ---------------------------------------------------------------- loudness of every type on a saw (guard against huge level jumps)
    {
        std::vector<float> saw ((size_t) SR * 2);
        float ph = 0; const float inc = 110.0f / SR;
        for (auto& x : saw) { x = 0.5f * (2.0f * ph - 1.0f); ph += inc; if (ph >= 1.0f) ph -= 1.0f; }
        auto rms = [&] (int t, float fc, float res) { auto o = run (t, fc, res, saw).l; double s = 0; for (size_t i = 24000; i < o.size(); ++i) s += o[i] * o[i]; return (float) std::sqrt (s / (double) (o.size() - 24000)); };
        const float ref = rms (dsp::FT::LP24, 1200, 0.4f);
        bool ok = true;
        for (int t = 0; t < dsp::FT::COUNT; ++t)
        {
            const float lo = 20.0f * std::log10 (rms (t, 1200, 0.1f) / ref), mid = 20.0f * std::log10 (rms (t, 1200, 0.5f) / ref), hi = 20.0f * std::log10 (rms (t, 1200, 0.9f) / ref);
            std::printf ("   level %-8s res 0.1: %+5.1f dB   0.5: %+5.1f dB   0.9: %+5.1f dB\n", kNames[t], lo, mid, hi);
            if (mid < -22.0f || mid > 9.0f || hi > 14.0f || hi < -26.0f) ok = false;
        }
        CHECK (ok, "every filter type keeps a usable level relative to LP24 at moderate resonance");
    }

    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "SOME FAILED");
    return failures == 0 ? 0 : 1;
}
